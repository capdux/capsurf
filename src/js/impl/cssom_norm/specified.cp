// src/js/impl/cssom_norm/specified.cp
// CSSOM Specified Value Normalization Dispatcher (`normalizeCssSpecifiedValue`).
// Delegates math, color4, basic-shape, ray, grid-template, and ident helpers to sibling modules & cap:css.

import { OwnedBytes, ManagedVec } from "cap:col";
import { isCssWideKeyword } from "cap:css";

import {
    EMPTY_STR_LIST,
    NormCtx,
    isCssWs,
    trimCss,
    trimEndCss,
    toLowerAlloc,
    eqlIgnoreCase,
    startsWithIgnoreCase,
    endsWithIgnoreCase,
    indexOfChar,
    indexOfStrIgnoreCase,
    isAlphaAscii,
    isPureAlphaHyphen,
    isZeroToken,
    isZeroDecimalToken,
    isCssWideKw5,
    hasWordPrefixCI,
    callGlobalStr1,
    joinSlices,
    joinNonEmpty,
    splitCssTokens,
    splitTopLevelComma,
    splitTopLevelSlash,
    collapse4Join,
    parseNumberPrefix,
    parseFullNumber,
    formatJsNumber,
    formatFixedTrim,
    normZeroPx,
    normZeroDeg,
    addLeadingZeroStr,
    addLeadingZeroEverywhere,
    decodeCssEscapes,
    escapeCssQuotedInner,
    stripComments,
    findClosingParen,
    startsWithNumOrDot,
    filterOrderedKeywords,
    normAlignPart,
    isCalcLikePrefix,
    isCalcMinMaxClampPrefix,
    hasUnitOutsideUnitlessFuncsNorm,
    isGenericFontFamily,
    isSimpleFontIdent,
} from "./common.cp";

import {
    evalSimpleArith,
    cssMinF64,
    cssMaxF64,
    canonicalizeCalcToken,
    reorderSignMulInCalc,
    normalizeRandomCallsInValue,
    normalizeAnchorExpr,
    normalizeCalcSizeExpr,
} from "./math.cp";

import {
    canonicalizeDisplayValue,
    normalizeSingleColor,
    normalizeSpecifiedColor,
    isColorFuncToken,
    normalizeGradientFn,
    normalizePositionLayer,
    normalizeBasicShapeBody,
    matchShapeFnPrefix,
    normalizeBasicShapeTok,
    isCoordBoxKw,
    normalizeRayToken,
    normalizePositionArea,
    normalizePositionTryFallbacks,
} from "./color_shape.cp";

import {
    parseGridLine,
    normalizeGridTemplateAreasValue,
    normalizeGridTrackListValue,
    normalizeGridAutoTrackValue,
    parseGridLanesShorthand,
    parseGridTemplateShorthand,
    parseGridShorthand,
    parseSingleIntrinsic,
    parseContainIntrinsicSize,
    parseNormalizeImageSet,
    parseAndNormalizeFontShorthand,
} from "./grid_font.cp";

fn isNumNormProp(key: []const u8): bool {
    const props: [12][]const u8 = [
        "flex-grow", "flex-shrink", "opacity", "fill-opacity", "stroke-opacity",
        "stroke-miterlimit", "z-index", "order", "orphans", "widows", "column-count", "font-weight",
    ];
    for (p of props) if (std.mem.eql(u8, key, p)) return true;
    return false;
}

fn isZeroPxProp(key: []const u8): bool {
    const props: [63][]const u8 = [
        "margin-top", "margin-right", "margin-bottom", "margin-left",
        "margin-block-start", "margin-block-end", "margin-inline-start", "margin-inline-end",
        "padding-top", "padding-right", "padding-bottom", "padding-left",
        "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end",
        "top", "right", "bottom", "left",
        "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end",
        "width", "height", "min-width", "min-height", "max-width", "max-height",
        "block-size", "inline-size", "min-block-size", "min-inline-size", "max-block-size", "max-inline-size",
        "row-gap", "column-gap", "grid-row-gap", "grid-column-gap",
        "border-top-width", "border-right-width", "border-bottom-width", "border-left-width",
        "outline-width", "outline-offset", "column-rule-width", "letter-spacing", "word-spacing",
        "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius",
        "perspective", "column-width", "column-height", "flex-basis", "translate",
        "font-size", "text-underline-offset", "text-decoration-thickness", "baseline-shift", "offset-distance",
    ];
    for (p of props) if (std.mem.eql(u8, key, p)) return true;
    return false;
}

fn isTwoSideProp(key: []const u8): bool {
    const props: [9][]const u8 = [
        "inset-block", "inset-inline", "margin-block", "margin-inline",
        "padding-block", "padding-inline", "overflow", "gap", "grid-gap",
    ];
    for (p of props) if (std.mem.eql(u8, key, p)) return true;
    return false;
}

fn fvaRank(alloc: std.mem.Allocator, ord: []const []const u8, tk: []const u8): usize {
    const key_part = if (op := indexOfChar(tk, '(')) toLowerAlloc(alloc, tk[0..op]) else toLowerAlloc(alloc, tk);
    let i: usize = 0;
    while (i < ord.len) : (i += 1) {
        if (std.mem.eql(u8, key_part, ord[i])) return i;
    }
    return ord.len;
}

fn escAnimIdent(alloc: std.mem.Allocator, str: []const u8): []const u8 {
    let buf = OwnedBytes.init(alloc);
    for (ch of str) {
        const is_ident_char = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch >= 0x80;
        if (!is_ident_char) buf.appendByte('\\') catch {};
        buf.appendByte(ch) catch {};
    }
    const owned = buf.toOwnedSlice() catch return str;
    return owned;
}

fn normOverscrollToks(alloc: std.mem.Allocator, toks: []const []const u8): []const u8 {
    if (toks.len == 2 && std.mem.eql(u8, toks[0], toks[1])) { const t0 = toks[0]; return t0; }
    return joinSlices(alloc, toks, " ");
}

fn normBoxShadowColor1(nctx: NormCtx, t: []const u8): []const u8 {
    const tl = toLowerAlloc(nctx.alloc, t);
    let only_alpha = tl.len > 0;
    for (ch of tl) if (!isAlphaAscii(ch)) { only_alpha = false; break; }
    if (std.mem.eql(u8, tl, "currentcolor") || std.mem.eql(u8, tl, "transparent") || only_alpha) return tl;
    return normalizeSingleColor(nctx, t);
}

fn normBoxShadowColor(nctx: NormCtx, s: []const u8): []const u8 {
    const layers = splitTopLevelComma(nctx.alloc, s);
    if (layers.len == 1) {
        return normBoxShadowColor1(nctx, trimCss(layers[0]));
    }
    let out = ManagedVec<[]const u8>.init(nctx.alloc);
    let li: usize = 0;
    while (li < layers.len) : (li += 1) {
        const t = trimCss(layers[li]);
        if (eqlIgnoreCase(t, "currentcolor")) out.push("currentcolor") catch {}
        else out.push(normalizeSingleColor(nctx, t)) catch {};
    }
    return joinSlices(nctx.alloc, out.items, ", ");
}

fn normOutlineColorProp(nctx: NormCtx, cs: []const u8): []const u8 {
    const trimmed = trimCss(cs);
    if (trimmed.len > 0 && trimmed[0] == '#') {
        return normalizeSingleColor(nctx, trimmed);
    }
    return normColorListProp(nctx, cs);
}

fn normColorListProp(nctx: NormCtx, cs: []const u8): []const u8 {
    if (hasWordPrefixCI(cs, "light-dark(")) return toLowerAlloc(nctx.alloc, cs);
    const toks = splitCssTokens(nctx.alloc, cs);
    if (toks.len == 1 && (startsWithIgnoreCase(cs, "rgb(") || startsWithIgnoreCase(cs, "rgba(") ||
        startsWithIgnoreCase(cs, "hsl(") || startsWithIgnoreCase(cs, "hsla(") || startsWithIgnoreCase(cs, "hwb(") ||
        startsWithIgnoreCase(cs, "lab(") || startsWithIgnoreCase(cs, "lch(") || startsWithIgnoreCase(cs, "oklab(") ||
        startsWithIgnoreCase(cs, "oklch(") || startsWithIgnoreCase(cs, "color(") || startsWithIgnoreCase(cs, "color-mix(") ||
        startsWithIgnoreCase(cs, "color-layers(") || startsWithIgnoreCase(cs, "contrast-color(") || startsWithIgnoreCase(cs, "alpha("))) {
        return normalizeSpecifiedColor(nctx, cs);
    }
    let out = ManagedVec<[]const u8>.init(nctx.alloc);
    for (t of toks) {
        const tl = toLowerAlloc(nctx.alloc, t);
        if (std.mem.eql(u8, tl, "auto") || std.mem.eql(u8, tl, "currentcolor") || std.mem.eql(u8, tl, "transparent")) {
            out.push(tl) catch {};
        } else if (isColorFuncToken(tl)) {
            out.push(normalizeSpecifiedColor(nctx, t)) catch {};
        } else {
            out.push(tl) catch {};
        }
    }
    return joinSlices(nctx.alloc, out.items, " ");
}

fn normPlaceProp(alloc: std.mem.Allocator, key: []const u8, s: []const u8): []const u8 {
    const p_low = toLowerAlloc(alloc, s);
    const p = splitCssTokens(alloc, p_low);
    if (p.len >= 2) {
        const split_at: usize = if (std.mem.eql(u8, p[0], "first") || std.mem.eql(u8, p[0], "last") || std.mem.eql(u8, p[0], "safe") || std.mem.eql(u8, p[0], "unsafe") || std.mem.eql(u8, p[0], "legacy")) 2 else 1;
        if (split_at < p.len) {
            const a = normAlignPart(alloc, p[0..split_at]);
            const b = normAlignPart(alloc, p[split_at..]);
            return if (std.mem.eql(u8, a, b)) a else (std.fmt.allocPrint(alloc, "{s} {s}", .{ a, b }) catch a);
        }
    }
    const single = normAlignPart(alloc, p);
    if (std.mem.eql(u8, key, "place-content") && (std.mem.eql(u8, single, "baseline") || std.mem.eql(u8, single, "last baseline"))) {
        return std.fmt.allocPrint(alloc, "{s} start", .{ single }) catch single;
    }
    return single;
}

fn normAlignJustify(alloc: std.mem.Allocator, key: []const u8, s: []const u8): []const u8 {
    const p_low = toLowerAlloc(alloc, s);
    const p = splitCssTokens(alloc, p_low);
    if (p.len == 2 && std.mem.eql(u8, p[0], "first") && std.mem.eql(u8, p[1], "baseline")) return "baseline";
    if (std.mem.eql(u8, key, "justify-items") && p.len == 2 && std.mem.eql(u8, p[1], "legacy")) {
        return std.fmt.allocPrint(alloc, "legacy {s}", .{ p[0] }) catch s;
    }
    return joinSlices(alloc, p, " ");
}

fn normTextEmphasisPos(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    const p_low = toLowerAlloc(alloc, s);
    const p = splitCssTokens(alloc, p_low);
    let o0 = if (p.len > 0) p[0] else "";
    let o1 = if (p.len > 1) p[1] else "";
    if (p.len == 2 && (std.mem.eql(u8, p[0], "left") || std.mem.eql(u8, p[0], "right"))) {
        o0 = p[1];
        o1 = p[0];
    }
    if (p.len == 2 && std.mem.eql(u8, o1, "right")) return o0;
    if (p.len == 2) return std.fmt.allocPrint(alloc, "{s} {s}", .{ o0, o1 }) catch s;
    return joinSlices(alloc, p, " ");
}

fn normObjectFit(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    const p_low = toLowerAlloc(alloc, s);
    const p = splitCssTokens(alloc, p_low);
    if (p.len == 2 && (std.mem.eql(u8, p[0], "contain") || std.mem.eql(u8, p[1], "contain"))) return "scale-down";
    if (p.len == 2 && std.mem.eql(u8, p[0], "scale-down")) return std.fmt.allocPrint(alloc, "{s} scale-down", .{ p[1] }) catch s;
    return joinSlices(alloc, p, " ");
}

fn normPairEq2(alloc: std.mem.Allocator, s: []const u8, eq2_val: []const u8): []const u8 {
    const p_low = toLowerAlloc(alloc, s);
    const p = splitCssTokens(alloc, p_low);
    if (p.len == 2) return eq2_val;
    return joinSlices(alloc, p, " ");
}

fn normTextDecInset(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    const raw_p_low = toLowerAlloc(alloc, s);
    const raw_p = splitCssTokens(alloc, raw_p_low);
    let list = ManagedVec<[]const u8>.init(alloc);
    for (pt of raw_p) {
        let val = pt;
        if (isZeroDecimalToken(val)) {
            val = "0px";
        } else if (startsWithIgnoreCase(val, "calc(") && val[val.len - 1] == ')') {
            const inn = trimCss(val[5 .. val.len - 1]);
            if (sl := indexOfChar(inn, '/')) {
                const lhs = trimCss(inn[0..sl]);
                const rhs = trimCss(inn[sl + 1 ..]);
                if (lpn := parseNumberPrefix(lhs)) {
                    const unit = lhs[lpn.end..];
                    if (unit.len > 0) {
                        if (rv := parseFullNumber(rhs)) {
                            if (rv != 0.0) {
                                val = std.fmt.allocPrint(alloc, "calc({s}{s})", .{ formatFixedTrim(alloc, lpn.val / rv, 6), unit }) catch val;
                            }
                        }
                    }
                }
            }
        }
        list.push(val) catch {};
    }
    if (list.items.len == 2 && std.mem.eql(u8, list.items[0], list.items[1])) return list.items[0];
    return joinSlices(alloc, list.items, " ");
}

fn normTextUnderlinePos(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    const p_low = toLowerAlloc(alloc, s);
    const p = splitCssTokens(alloc, p_low);
    if (p.len == 2 && (std.mem.eql(u8, p[0], "left") || std.mem.eql(u8, p[0], "right"))) {
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ p[1], p[0] }) catch s;
    }
    return joinSlices(alloc, p, " ");
}

fn normRepeat2(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    const p_low = toLowerAlloc(alloc, s);
    const p = splitCssTokens(alloc, p_low);
    if (p.len == 2 && std.mem.eql(u8, p[0], p[1])) return p[0];
    return joinSlices(alloc, p, " ");
}

fn normMarginTrim(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    const p_low = toLowerAlloc(alloc, s);
    const p = splitCssTokens(alloc, p_low);
    if (p.len == 2 && ((std.mem.eql(u8, p[0], "block-start") && std.mem.eql(u8, p[1], "block-end")) || (std.mem.eql(u8, p[0], "block-end") && std.mem.eql(u8, p[1], "block-start")))) {
        return "block";
    }
    return joinSlices(alloc, p, " ");
}

fn normLenTokens(alloc: std.mem.Allocator, s: []const u8, do_len: bool): []const []const u8 {
    const raw_parts = splitCssTokens(alloc, s);
    let plist = ManagedVec<[]const u8>.init(alloc);
    for (pt of raw_parts) {
        let v = pt;
        if (do_len) {
            if (isZeroToken(pt)) v = "0px"
            else if (startsWithIgnoreCase(pt, "calc(")) v = canonicalizeCalcToken(alloc, pt);
        }
        plist.push(v) catch {};
    }
    return plist.toOwnedSlice() catch [];
}

fn normScaleTokens(alloc: std.mem.Allocator, s: []const u8): []const []const u8 {
    const raw_parts = splitCssTokens(alloc, s);
    let plist = ManagedVec<[]const u8>.init(alloc);
    for (pt of raw_parts) {
        let v = pt;
        if (n := parseFullNumber(pt)) {
            if (std.math.isFinite(n)) v = formatJsNumber(alloc, n);
        } else if (pt.len > 1 && pt[pt.len - 1] == '%') {
            if (pv := parseFullNumber(pt[0 .. pt.len - 1])) {
                v = formatJsNumber(alloc, pv / 100.0);
            }
        } else if (isCalcLikePrefix(pt)) {
            v = canonicalizeCalcToken(alloc, pt);
        }
        plist.push(v) catch {};
    }
    return plist.toOwnedSlice() catch [];
}


pub fn normalizeCssSpecifiedValue(nctx: NormCtx, key: []const u8, raw: []const u8): []const u8 {
    if (raw.len == 0 || startsWithIgnoreCase(key, "--")) return raw;
    let s = trimCss(raw);
    if (!std.mem.eql(u8, key, "content") && indexOfChar(s, '"') == null && indexOfChar(s, '\'') == null && indexOfStrIgnoreCase(s, "url(") == null && indexOfStrIgnoreCase(s, "var(") == null && indexOfStrIgnoreCase(s, "inherit(") == null && indexOfStrIgnoreCase(s, "random-item(") == null && indexOfStrIgnoreCase(s, "random(") == null) {
        s = addLeadingZeroEverywhere(nctx.alloc, s);
    }
    if (isCssWideKw5(s)) return toLowerAlloc(nctx.alloc, s);
    if (indexOfStrIgnoreCase(s, "anchor(") != null || indexOfStrIgnoreCase(s, "anchor-size(") != null) {
        return normalizeAnchorExpr(nctx.alloc, s);
    }
    if (startsWithIgnoreCase(s, "calc-size(")) {
        return normalizeCalcSizeExpr(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "display")) {
        const d = canonicalizeDisplayValue(nctx.alloc, s);
        return if (d.len > 0) d else toLowerAlloc(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "text-orientation") && eqlIgnoreCase(s, "sideways-right")) return "sideways";
    if (std.mem.eql(u8, key, "writing-mode")) {
        const wl = toLowerAlloc(nctx.alloc, s);
        if (std.mem.eql(u8, wl, "lr") || std.mem.eql(u8, wl, "lr-tb") || std.mem.eql(u8, wl, "rl") || std.mem.eql(u8, wl, "rl-tb")) return "horizontal-tb";
        if (std.mem.eql(u8, wl, "tb") || std.mem.eql(u8, wl, "tb-rl")) return "vertical-rl";
    }
    if (std.mem.eql(u8, key, "text-combine-upright")) {
        const tl = toLowerAlloc(nctx.alloc, s);
        if (std.mem.eql(u8, tl, "digits")) return "digits 2";
        if (startsWithIgnoreCase(tl, "digits")) {
            let rest = trimCss(tl[6..]);
            if (rest.len > 0 && rest[0] == '+') rest = rest[1..];
            if (rest.len == 1 && rest[0] >= '2' && rest[0] <= '4') {
                return std.fmt.allocPrint(nctx.alloc, "digits {s}", .{ rest }) catch s;
            }
            if (startsWithIgnoreCase(rest, "calc(") && rest[rest.len - 1] == ')') {
                if (v := evalSimpleArith(nctx.alloc, rest[5 .. rest.len - 1])) {
                    if (v >= 2.0 && v <= 4.0 && @floor(v) == v) {
                        return std.fmt.allocPrint(nctx.alloc, "digits {d}", .{ @as(i32, @intFromFloat(v)) }) catch s;
                    }
                }
            }
        }
    }
    if (std.mem.eql(u8, key, "overscroll-behavior")) {
        return normOverscrollToks(nctx.alloc, splitCssTokens(nctx.alloc, toLowerAlloc(nctx.alloc, s)));
    }
    if (hasWordPrefixCI(s, "random(") && !hasWordPrefixCI(s, "var(") && !hasWordPrefixCI(s, "inherit(") && !hasWordPrefixCI(s, "random-item(")) {
        return normalizeRandomCallsInValue(nctx.alloc, key, s);
    }
    if (std.mem.eql(u8, key, "animation-duration") || std.mem.eql(u8, key, "transition-duration") || std.mem.eql(u8, key, "animation-delay") || std.mem.eql(u8, key, "transition-delay") || std.mem.eql(u8, key, "interest-delay-start") || std.mem.eql(u8, key, "interest-delay-end")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const t = trimCss(layers[li]);
            out.push(if (isCalcLikePrefix(t)) canonicalizeCalcToken(nctx.alloc, t) else t) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "font")) {
        return parseAndNormalizeFontShorthand(nctx, s) ?? s;
    }
    if (std.mem.eql(u8, key, "grid-template")) {
        const gt_p = parseGridTemplateShorthand(nctx, s);
        return if (pv := gt_p) pv.canonical else s;
    }
    if (std.mem.eql(u8, key, "grid-lanes")) {
        const gl_p = parseGridLanesShorthand(nctx, s);
        return if (pv := gl_p) pv.canonical else s;
    }
    if (std.mem.eql(u8, key, "grid")) {
        const gr_p = parseGridShorthand(nctx, s);
        return if (pv := gr_p) pv.canonical else s;
    }
    if (hasWordPrefixCI(s, "var(") || hasWordPrefixCI(s, "inherit(") || hasWordPrefixCI(s, "random-item(")) return s;

    if (std.mem.eql(u8, key, "font-weight") || std.mem.eql(u8, key, "font-width") || std.mem.eql(u8, key, "font-stretch")) {
        if (startsWithIgnoreCase(s, "calc(")) {
            return reorderSignMulInCalc(nctx.alloc, canonicalizeCalcToken(nctx.alloc, s));
        }
    }
    if (std.mem.eql(u8, key, "opacity")) {
        if (endsWithIgnoreCase(s, "%")) {
            if (pv := parseFullNumber(s[0 .. s.len - 1])) {
                const n = pv / 100.0;
                if (std.math.isFinite(n)) return formatJsNumber(nctx.alloc, n);
            }
        }
        if (isCalcLikePrefix(s) && !startsWithIgnoreCase(s, "min(") && !startsWithIgnoreCase(s, "max(") && !startsWithIgnoreCase(s, "clamp(")) {
            return canonicalizeCalcToken(nctx.alloc, s);
        }
        if ((startsWithIgnoreCase(s, "min(") || startsWithIgnoreCase(s, "max(") || startsWithIgnoreCase(s, "clamp(")) && s[s.len - 1] == ')') {
            const open = indexOfChar(s, '(').?;
            const fn_name = toLowerAlloc(nctx.alloc, s[0..open]);
            const args = splitTopLevelComma(nctx.alloc, s[open + 1 .. s.len - 1]);
            let unit: ([]const u8)? = null;
            let vals = ManagedVec<f64>.init(nctx.alloc);
            let ok = true;
            for (a of args) {
                const tr = trimCss(a);
                const has_pct = tr.len > 0 && tr[tr.len - 1] == '%';
                const num_s = if (has_pct) tr[0 .. tr.len - 1] else tr;
                const nv = parseFullNumber(num_s) ?? 0.0;
                if (parseFullNumber(num_s) == null) { ok = false; break; }
                const u: []const u8 = if (has_pct) "%" else "";
                if (cu := unit) {
                    if (!std.mem.eql(u8, cu, u)) { ok = false; break; }
                } else unit = u;
                vals.push(nv) catch {};
            }
            if (ok && vals.items.len > 0) {
                let r: f64? = null;
                if (std.mem.eql(u8, fn_name, "clamp")) {
                    if (vals.items.len == 3) r = cssMaxF64(vals.items[0], cssMinF64(vals.items[1], vals.items[2]));
                } else {
                    let best = vals.items[0];
                    for (v of vals.items[1..]) {
                        best = if (std.mem.eql(u8, fn_name, "min")) cssMinF64(best, v) else cssMaxF64(best, v);
                    }
                    r = best;
                }
                if (rv := r) {
                    if (std.math.isFinite(rv)) {
                        return std.fmt.allocPrint(nctx.alloc, "calc({s}{s})", .{ formatJsNumber(nctx.alloc, rv), unit ?? "" }) catch s;
                    }
                }
            }
        }
    }
    if (isNumNormProp(key)) {
        if (isCalcLikePrefix(s)) {
            return canonicalizeCalcToken(nctx.alloc, s);
        }
        if (n := parseFullNumber(s)) {
            if (std.math.isFinite(n)) return formatJsNumber(nctx.alloc, n);
        }
    }
    if (std.mem.eql(u8, key, "font-style")) {
        if (startsWithIgnoreCase(s, "oblique")) {
            const rest = trimCss(s[7..]);
            if (std.mem.eql(u8, rest, "0") || eqlIgnoreCase(rest, "0deg") || eqlIgnoreCase(rest, "0rad") || eqlIgnoreCase(rest, "0grad") || eqlIgnoreCase(rest, "0turn")) {
                return "normal";
            }
            if (startsWithIgnoreCase(rest, "calc(")) {
                const folded = reorderSignMulInCalc(nctx.alloc, canonicalizeCalcToken(nctx.alloc, rest));
                return std.fmt.allocPrint(nctx.alloc, "oblique {s}", .{ folded }) catch s;
            }
        }
    }
    if (std.mem.eql(u8, key, "text-size-adjust") && isCalcMinMaxClampPrefix(s)) {
        return canonicalizeCalcToken(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "font-size-adjust")) {
        const fsa_toks = splitCssTokens(nctx.alloc, s);
        let fsa_i: usize = 0;
        if (fsa_toks.len == 2 && eqlIgnoreCase(fsa_toks[0], "ex-height")) {
            fsa_i = 1;
        }
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        while (fsa_i < fsa_toks.len) : (fsa_i += 1) {
            const tk = fsa_toks[fsa_i];
            if (startsWithIgnoreCase(tk, "calc(")) {
                out.push(reorderSignMulInCalc(nctx.alloc, canonicalizeCalcToken(nctx.alloc, tk))) catch {};
            } else if (isPureAlphaHyphen(tk)) {
                out.push(toLowerAlloc(nctx.alloc, tk)) catch {};
            } else {
                out.push(tk) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "zoom") && isCalcLikePrefix(s)) {
        return canonicalizeCalcToken(nctx.alloc, s);
    }
    if (isZeroPxProp(key)) {
        if (isZeroToken(s)) return "0px";
        if (isCalcLikePrefix(s)) return canonicalizeCalcToken(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "background-position")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (l of layers) out.push(normalizePositionLayer(nctx.alloc, trimCss(l), false)) catch {};
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "background-position-x") || std.mem.eql(u8, key, "background-position-y")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (l of layers) {
            const toks = splitCssTokens(nctx.alloc, l);
            let lt = ManagedVec<[]const u8>.init(nctx.alloc);
            for (tk of toks) {
                if (isZeroToken(tk)) lt.push("0px") catch {}
                else if (startsWithIgnoreCase(tk, "calc(")) lt.push(canonicalizeCalcToken(nctx.alloc, tk)) catch {}
                else lt.push(tk) catch {};
            }
            out.push(joinSlices(nctx.alloc, lt.items, " ")) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "font-family")) {
        const items = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (it of items) {
            const tr = trimCss(it);
            if (isGenericFontFamily(tr)) { out.push(toLowerAlloc(nctx.alloc, tr)) catch {}; continue; }
            if (tr.len >= 2 && ((tr[0] == '"' && tr[tr.len - 1] == '"') || (tr[0] == '\'' && tr[tr.len - 1] == '\''))) {
                const inner = tr[1 .. tr.len - 1];
                const words = splitCssTokens(nctx.alloc, trimCss(inner));
                let all_simple = words.len > 0;
                for (w of words) if (!isSimpleFontIdent(w)) { all_simple = false; break; }
                if (all_simple) {
                    out.push(joinSlices(nctx.alloc, words, " ")) catch {};
                } else {
                    out.push(escapeCssQuotedInner(nctx.alloc, inner)) catch {};
                }
            } else {
                out.push(tr) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "transform")) {
        const toks = splitCssTokens(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (tk of toks) {
            const open_opt = indexOfChar(tk, '(');
            if (open_opt == null || tk[tk.len - 1] != ')') { out.push(tk) catch {}; continue; }
            const open = open_opt.?;
            const fn_low = toLowerAlloc(nctx.alloc, tk[0..open]);
            const fn_out = if (std.mem.eql(u8, fn_low, "translatex")) "translateX"
                else if (std.mem.eql(u8, fn_low, "translatey")) "translateY"
                else if (std.mem.eql(u8, fn_low, "translatez")) "translateZ"
                else fn_low;
            const args = splitTopLevelComma(nctx.alloc, tk[open + 1 .. tk.len - 1]);
            let norm_args = ManagedVec<[]const u8>.init(nctx.alloc);
            const is_scale = startsWithIgnoreCase(fn_low, "scale");
            const is_rot_skew = std.mem.eql(u8, fn_low, "rotate") || std.mem.eql(u8, fn_low, "rotatez") ||
                std.mem.eql(u8, fn_low, "rotatex") || std.mem.eql(u8, fn_low, "rotatey") ||
                std.mem.eql(u8, fn_low, "skew") || std.mem.eql(u8, fn_low, "skewx") || std.mem.eql(u8, fn_low, "skewy");
            for (a of args) {
                const ta = trimCss(a);
                if (is_scale && ta.len > 1 && ta[ta.len - 1] == '%') {
                    if (pv := parseFullNumber(ta[0 .. ta.len - 1])) {
                        norm_args.push(formatJsNumber(nctx.alloc, pv / 100.0)) catch {};
                        continue;
                    }
                }
                const ca = canonicalizeCalcToken(nctx.alloc, ta);
                if (is_rot_skew && isZeroToken(ca)) {
                    norm_args.push("0deg") catch {};
                } else {
                    norm_args.push(ca) catch {};
                }
            }
            out.push(std.fmt.allocPrint(nctx.alloc, "{s}({s})", .{ fn_out, joinSlices(nctx.alloc, norm_args.items, ", ") }) catch "") catch {};
        }
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "clip-path") || std.mem.eql(u8, key, "shape-outside")) {
        if (startsWithIgnoreCase(s, "shape(") && s[s.len - 1] == ')') {
            if (ns := callGlobalStr1(nctx, "__capsurf_parseAndNormalizeShape", trimCss(s[6 .. s.len - 1]))) {
                return ns;
            }
        }
        const gboxes: [7][]const u8 = [ "content-box", "padding-box", "border-box", "margin-box", "fill-box", "stroke-box", "view-box" ];
        let lead_box: []const u8 = "";
        let shape_src = s;
        for (gb of gboxes) {
            if (startsWithIgnoreCase(s, gb) && s.len > gb.len && isCssWs(s[gb.len])) {
                lead_box = gb;
                shape_src = trimCss(s[gb.len..]);
                break;
            }
        }
        if (fn_len := matchShapeFnPrefix(shape_src)) {
            if (end_idx := findClosingParen(shape_src, fn_len + 1)) {
                const tail_box = toLowerAlloc(nctx.alloc, trimCss(shape_src[end_idx..]));
                let box = if (lead_box.len > 0) lead_box else tail_box;
                if ((std.mem.eql(u8, key, "clip-path") && std.mem.eql(u8, box, "border-box")) ||
                    (std.mem.eql(u8, key, "shape-outside") && std.mem.eql(u8, box, "margin-box"))) {
                    box = "";
                }
                const norm_body = normalizeBasicShapeBody(nctx.alloc, toLowerAlloc(nctx.alloc, shape_src[0..fn_len]), trimCss(shape_src[fn_len + 1 .. end_idx - 1]));
                if (box.len > 0) return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ norm_body, box }) catch norm_body;
                return norm_body;
            }
        }
    }
    if (std.mem.eql(u8, key, "font-feature-settings")) {
        if (eqlIgnoreCase(s, "normal")) return "normal";
        const items = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (it of items) {
            const toks = splitCssTokens(nctx.alloc, trimCss(it));
            if (toks.len == 0 || toks.len > 2) return s;
            let tag = toks[0];
            if (tag.len >= 2 && ((tag[0] == '"' && tag[tag.len - 1] == '"') || (tag[0] == '\'' && tag[tag.len - 1] == '\''))) {
                tag = escapeCssQuotedInner(nctx.alloc, decodeCssEscapes(nctx.alloc, tag[1 .. tag.len - 1]));
            }
            if (toks.len == 1) {
                out.push(tag) catch {};
            } else {
                const vl = toLowerAlloc(nctx.alloc, toks[1]);
                if (std.mem.eql(u8, vl, "1") || std.mem.eql(u8, vl, "on")) out.push(tag) catch {}
                else if (std.mem.eql(u8, vl, "off")) out.push(std.fmt.allocPrint(nctx.alloc, "{s} 0", .{ tag }) catch tag) catch {}
                else out.push(std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ tag, toks[1] }) catch tag) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "flow-tolerance")) {
        const low = toLowerAlloc(nctx.alloc, s);
        if (std.mem.eql(u8, low, "normal") || std.mem.eql(u8, low, "infinite")) return low;
        if (isZeroDecimalToken(low)) return "0px";
        return canonicalizeCalcToken(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "grid-lanes-direction")) {
        const toks_low = toLowerAlloc(nctx.alloc, s);
        const toks = splitCssTokens(nctx.alloc, toks_low);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "normal")) return "normal";
        let axis: []const u8 = "";
        let has_fill_rev = false;
        let has_track_rev = false;
        let fill_first = false;
        for (tk of toks) {
            if (std.mem.eql(u8, tk, "row")) axis = "row"
            else if (std.mem.eql(u8, tk, "column")) axis = "column"
            else if (std.mem.eql(u8, tk, "fill-reverse")) {
                if (!has_fill_rev && !has_track_rev) fill_first = true;
                has_fill_rev = true;
            } else if (std.mem.eql(u8, tk, "track-reverse")) {
                has_track_rev = true;
            }
        }
        let all = ManagedVec<[]const u8>.init(nctx.alloc);
        if (axis.len > 0) all.push(axis) catch {};
        if (has_fill_rev && has_track_rev) {
            if (fill_first) {
                all.push("fill-reverse") catch {};
                all.push("track-reverse") catch {};
            } else {
                all.push("track-reverse") catch {};
                all.push("fill-reverse") catch {};
            }
        } else if (has_fill_rev) {
            all.push("fill-reverse") catch {};
        } else if (has_track_rev) {
            all.push("track-reverse") catch {};
        }
        return joinSlices(nctx.alloc, all.items, " ");
    }
    if (std.mem.eql(u8, key, "font-variation-settings")) {
        if (eqlIgnoreCase(s, "normal")) return "normal";
        const items = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (it of items) {
            const toks = splitCssTokens(nctx.alloc, trimCss(it));
            if (toks.len != 2) return s;
            let tag = toks[0];
            if (tag.len >= 2 && ((tag[0] == '"' && tag[tag.len - 1] == '"') || (tag[0] == '\'' && tag[tag.len - 1] == '\''))) {
                tag = escapeCssQuotedInner(nctx.alloc, tag[1 .. tag.len - 1]);
            }
            let num = toks[1];
            if (nv := parseFullNumber(num)) {
                if (std.math.isFinite(nv)) num = formatJsNumber(nctx.alloc, nv);
            }
            out.push(std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ tag, num }) catch tag) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "font-variant-alternates")) {
        const order: [7][]const u8 = [ "stylistic", "historical-forms", "styleset", "character-variant", "swash", "ornaments", "annotation" ];
        const raw_toks = splitCssTokens(nctx.alloc, s);
        let fva_list = ManagedVec<[]const u8>.init(nctx.alloc);
        let idx: usize = 0;
        while (idx < raw_toks.len) : (idx += 1) {
            const v = if (isPureAlphaHyphen(raw_toks[idx])) toLowerAlloc(nctx.alloc, raw_toks[idx]) else raw_toks[idx];
            fva_list.push(v) catch {};
        }
        let i: usize = 0;
        while (i < fva_list.items.len) : (i += 1) {
            let j: usize = i + 1;
            while (j < fva_list.items.len) : (j += 1) {
                if (fvaRank(nctx.alloc, order[0..], fva_list.items[j]) < fvaRank(nctx.alloc, order[0..], fva_list.items[i])) {
                    const tmp = fva_list.items[i];
                    fva_list.items[i] = fva_list.items[j];
                    fva_list.items[j] = tmp;
                }
            }
        }
        return joinSlices(nctx.alloc, fva_list.items, " ");
    }
    if (std.mem.eql(u8, key, "margin-trim")) {
        return normMarginTrim(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "background-clip")) {
        const layers = splitTopLevelComma(nctx.alloc, toLowerAlloc(nctx.alloc, s));
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const p = splitCssTokens(nctx.alloc, trimCss(layers[li]));
            if (p.len == 2 && ((std.mem.eql(u8, p[0], "border-area") && std.mem.eql(u8, p[1], "text")) || (std.mem.eql(u8, p[0], "text") && std.mem.eql(u8, p[1], "border-area")))) {
                out.push("border-area text") catch {};
            } else {
                out.push(joinSlices(nctx.alloc, p, " ")) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (isTwoSideProp(key)) {
        const is_len_prop = !startsWithIgnoreCase(key, "overflow") && !startsWithIgnoreCase(key, "place-");
        const parts = normLenTokens(nctx.alloc, s, is_len_prop);
        if (parts.len == 2 && std.mem.eql(u8, parts[0], parts[1])) return unsafe { nctx.alloc.dupe(u8, parts[0]) } catch "";
        return joinSlices(nctx.alloc, parts, " ");
    }
    if (std.mem.eql(u8, key, "margin") || std.mem.eql(u8, key, "padding") || std.mem.eql(u8, key, "inset") || std.mem.eql(u8, key, "border-width")) {
        const parts = normLenTokens(nctx.alloc, s, true);
        return collapse4Join(nctx.alloc, parts);
    }
    if (std.mem.eql(u8, key, "border-image-repeat") || std.mem.eql(u8, key, "mask-border-repeat")) {
        return normRepeat2(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "border-image-slice") || std.mem.eql(u8, key, "mask-border-slice")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        let has_fill = false;
        let nums = ManagedVec<[]const u8>.init(nctx.alloc);
        for (t of p) {
            if (std.mem.eql(u8, t, "fill")) has_fill = true
            else nums.push(t) catch {};
        }
        const col_str = collapse4Join(nctx.alloc, nums.items);
        if (!has_fill) return col_str;
        return std.fmt.allocPrint(nctx.alloc, "{s} fill", .{ col_str }) catch col_str;
    }
    if (std.mem.eql(u8, key, "border-image-outset") || std.mem.eql(u8, key, "border-image-width") || std.mem.eql(u8, key, "mask-border-outset") || std.mem.eql(u8, key, "mask-border-width")) {
        const raw_bi_low = toLowerAlloc(nctx.alloc, s);
        const raw_bi = splitCssTokens(nctx.alloc, raw_bi_low);
        let bi_list = ManagedVec<[]const u8>.init(nctx.alloc);
        for (pt of raw_bi) {
            bi_list.push(if (startsWithIgnoreCase(pt, "calc(")) canonicalizeCalcToken(nctx.alloc, pt) else pt) catch {};
        }
        return collapse4Join(nctx.alloc, bi_list.items);
    }
    if (std.mem.eql(u8, key, "border-style")) {
        const parts_low = toLowerAlloc(nctx.alloc, s);
        const parts = splitCssTokens(nctx.alloc, parts_low);
        return collapse4Join(nctx.alloc, parts);
    }
    if (std.mem.eql(u8, key, "scale")) {
        const parts = normScaleTokens(nctx.alloc, s);
        let n = parts.len;
        if (n == 3 && std.mem.eql(u8, parts[2], "1")) n = 2;
        if (n == 2 && std.mem.eql(u8, parts[1], parts[0])) n = 1;
        return joinSlices(nctx.alloc, parts[0..n], " ");
    }
    if (std.mem.eql(u8, key, "translate")) {
        const parts = normLenTokens(nctx.alloc, s, true);
        if (parts.len == 1 && eqlIgnoreCase(parts[0], "none")) return "none";
        let n = parts.len;
        if (n == 3 && std.mem.eql(u8, parts[2], "0px")) n = 2;
        if (n == 2 && std.mem.eql(u8, parts[1], "0px")) n = 1;
        return joinSlices(nctx.alloc, parts[0..n], " ");
    }
    if (std.mem.eql(u8, key, "rotate")) {
        const parts = splitCssTokens(nctx.alloc, s);
        if (parts.len == 1 && eqlIgnoreCase(parts[0], "none")) return "none";
        if (parts.len == 1 && isCalcLikePrefix(parts[0])) return canonicalizeCalcToken(nctx.alloc, parts[0]);
        if (parts.len == 2) {
            const p0 = toLowerAlloc(nctx.alloc, parts[0]);
            const p1 = toLowerAlloc(nctx.alloc, parts[1]);
            if (std.mem.eql(u8, p0, "z")) return unsafe { nctx.alloc.dupe(u8, parts[1]) } catch "";
            if (std.mem.eql(u8, p1, "z")) return unsafe { nctx.alloc.dupe(u8, parts[0]) } catch "";
            if (std.mem.eql(u8, p1, "x") || std.mem.eql(u8, p1, "y")) {
                return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ p1, parts[0] }) catch s;
            }
        }
        if (parts.len == 4) {
            let p0 = parts[0];
            let p1 = parts[1];
            let p2 = parts[2];
            let p3 = parts[3];
            if (parseFullNumber(p0) == null && parseFullNumber(p1) != null && parseFullNumber(p2) != null && parseFullNumber(p3) != null) {
                p0 = parts[1]; p1 = parts[2]; p2 = parts[3]; p3 = parts[0];
            }
            const x = parseFullNumber(p0);
            const y = parseFullNumber(p1);
            const z = parseFullNumber(p2);
            if (x != null && y != null && z != null) {
                let neg_p3 = p3;
                if (p3.len > 0 && p3[0] == '-') neg_p3 = p3[1..]
                else if (p3.len > 0 && p3[0] == '+') neg_p3 = std.fmt.allocPrint(nctx.alloc, "-{s}", .{ p3[1..] }) catch p3
                else neg_p3 = std.fmt.allocPrint(nctx.alloc, "-{s}", .{ p3 }) catch p3;
                if (y.? == 0.0 && z.? == 0.0 && x.? != 0.0) {
                    return std.fmt.allocPrint(nctx.alloc, "x {s}", .{ if (x.? < 0.0) neg_p3 else p3 }) catch s;
                }
                if (x.? == 0.0 && z.? == 0.0 && y.? != 0.0) {
                    return std.fmt.allocPrint(nctx.alloc, "y {s}", .{ if (y.? < 0.0) neg_p3 else p3 }) catch s;
                }
                if (x.? == 0.0 && y.? == 0.0 && z.? != 0.0) {
                    return if (z.? < 0.0) neg_p3 else p3;
                }
            }
            return std.fmt.allocPrint(nctx.alloc, "{s} {s} {s} {s}", .{ p0, p1, p2, p3 }) catch s;
        }
        return joinSlices(nctx.alloc, parts, " ");
    }
    if (std.mem.eql(u8, key, "border-radius") || std.mem.eql(u8, key, "-webkit-border-radius")) {
        if (si := indexOfChar(s, '/')) {
            const raw_pl = splitCssTokens(nctx.alloc, s[0..si]);
            let pl_list = ManagedVec<[]const u8>.init(nctx.alloc);
            for (pt of raw_pl) pl_list.push(if (isZeroToken(pt)) "0px" else pt) catch {};
            const raw_pr = splitCssTokens(nctx.alloc, s[si + 1 ..]);
            let pr_list = ManagedVec<[]const u8>.init(nctx.alloc);
            for (pt of raw_pr) pr_list.push(if (isZeroToken(pt)) "0px" else pt) catch {};
            const l = collapse4Join(nctx.alloc, pl_list.items);
            const r = collapse4Join(nctx.alloc, pr_list.items);
            return if (std.mem.eql(u8, l, r)) l else (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ l, r }) catch l);
        }
        const raw_br = splitCssTokens(nctx.alloc, s);
        let br_list = ManagedVec<[]const u8>.init(nctx.alloc);
        for (pt of raw_br) br_list.push(if (isZeroToken(pt)) "0px" else pt) catch {};
        return collapse4Join(nctx.alloc, br_list.items);
    }
    if (std.mem.eql(u8, key, "flex-flow")) {
        const parts_low = toLowerAlloc(nctx.alloc, s);
        const parts = splitCssTokens(nctx.alloc, parts_low);
        let d: []const u8 = "";
        let w: []const u8 = "";
        for (pt of parts) {
            if (std.mem.eql(u8, pt, "row") || std.mem.eql(u8, pt, "row-reverse") || std.mem.eql(u8, pt, "column") || std.mem.eql(u8, pt, "column-reverse")) d = pt
            else w = pt;
        }
        if (d.len > 0 && w.len > 0) return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ d, w }) catch s;
        if (d.len > 0) return d;
        if (w.len > 0) return w;
        return s;
    }
    if (std.mem.eql(u8, key, "outline") || std.mem.eql(u8, key, "border") || std.mem.eql(u8, key, "column-rule") || std.mem.eql(u8, key, "row-rule") || std.mem.eql(u8, key, "rule") ||
        std.mem.eql(u8, key, "border-top") || std.mem.eql(u8, key, "border-right") || std.mem.eql(u8, key, "border-bottom") || std.mem.eql(u8, key, "border-left")) {
        const parts = splitCssTokens(nctx.alloc, s);
        let w: []const u8 = "";
        let st: []const u8 = "";
        let c: []const u8 = "";
        let pi: usize = 0;
        while (pi < parts.len) : (pi += 1) {
            const tl = toLowerAlloc(nctx.alloc, parts[pi]);
            if (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "hidden") || std.mem.eql(u8, tl, "dotted") || std.mem.eql(u8, tl, "dashed") || std.mem.eql(u8, tl, "solid") || std.mem.eql(u8, tl, "double") || std.mem.eql(u8, tl, "groove") || std.mem.eql(u8, tl, "ridge") || std.mem.eql(u8, tl, "inset") || std.mem.eql(u8, tl, "outset") || std.mem.eql(u8, tl, "auto")) {
                st = tl;
            } else if (std.mem.eql(u8, tl, "thin") || std.mem.eql(u8, tl, "medium") || std.mem.eql(u8, tl, "thick") || std.mem.eql(u8, tl, "hairline") || startsWithNumOrDot(tl) || isCalcMinMaxClampPrefix(tl)) {
                w = if (isZeroToken(tl)) "0px" else if (isCalcMinMaxClampPrefix(parts[pi])) canonicalizeCalcToken(nctx.alloc, parts[pi]) else parts[pi];
            } else {
                c = if (std.mem.eql(u8, key, "outline") && std.mem.eql(u8, tl, "invert")) "invert" else parts[pi];
            }
        }
        if (std.mem.eql(u8, key, "outline")) {
            const oc = if (eqlIgnoreCase(c, "currentcolor") || eqlIgnoreCase(c, "invert")) "" else c;
            const ost = if (std.mem.eql(u8, st, "none")) "" else st;
            const ow = if (std.mem.eql(u8, w, "medium")) "" else w;
            let items: [3][]const u8 = [oc, ost, ow];
            const res = joinNonEmpty(nctx.alloc, items[0..], " ");
            return if (res.len > 0) res else "none";
        }
        let items: [3][]const u8 = [w, st, c];
        return joinNonEmpty(nctx.alloc, items[0..], " ");
    }
    if (std.mem.eql(u8, key, "flex")) {
        const raw_parts = splitCssTokens(nctx.alloc, s);
        let plist = ManagedVec<[]const u8>.init(nctx.alloc);
        for (pt of raw_parts) {
            if (startsWithIgnoreCase(pt, "calc(") && pt[pt.len - 1] == ')') {
                const reordered = reorderSignMulInCalc(nctx.alloc, pt);
                const inn = trimCss(reordered[5 .. reordered.len - 1]);
                if (v := evalSimpleArith(nctx.alloc, inn)) {
                    if (std.math.isFinite(v)) {
                        plist.push(std.fmt.allocPrint(nctx.alloc, "calc({s})", .{ formatFixedTrim(nctx.alloc, v, 6) }) catch reordered) catch {};
                        continue;
                    }
                }
                plist.push(reordered) catch {};
            } else {
                plist.push(pt) catch {};
            }
        }
        const parts = plist.items;
        if (parts.len == 1) {
            const p0 = toLowerAlloc(nctx.alloc, parts[0]);
            if (std.mem.eql(u8, p0, "none")) return "0 0 auto";
            if (std.mem.eql(u8, p0, "auto")) return "1 1 auto";
            if (p0.len > 0 && p0[0] != '-') {
                if (nv := parseFullNumber(p0)) {
                    return std.fmt.allocPrint(nctx.alloc, "{s} 1 0%", .{ formatJsNumber(nctx.alloc, nv) }) catch s;
                }
            }
            if (isCalcMinMaxClampPrefix(p0) && !hasUnitOutsideUnitlessFuncsNorm(p0)) {
                return std.fmt.allocPrint(nctx.alloc, "{s} 1 0%", .{ parts[0] }) catch s;
            }
            return std.fmt.allocPrint(nctx.alloc, "1 1 {s}", .{ if (std.mem.eql(u8, p0, "0")) "0px" else parts[0] }) catch s;
        }
        let grow: []const u8 = "1";
        let shrink: []const u8 = "1";
        let basis: []const u8 = "0%";
        let nums = ManagedVec<[]const u8>.init(nctx.alloc);
        let b_raw: []const u8 = "";
        for (pt of parts) {
            let is_flex_num = (pt.len > 0 && pt[0] != '-' && parseFullNumber(pt) != null);
            if (!is_flex_num && isCalcMinMaxClampPrefix(pt)) {
                is_flex_num = !hasUnitOutsideUnitlessFuncsNorm(pt);
            }
            if (is_flex_num && nums.items.len < 2) {
                if (isCalcMinMaxClampPrefix(pt)) {
                    nums.push(pt) catch {};
                } else {
                    const nv = parseFullNumber(pt) ?? 0.0;
                    nums.push(formatJsNumber(nctx.alloc, nv)) catch {};
                }
            } else {
                b_raw = pt;
            }
        }
        if (nums.items.len >= 1) grow = nums.items[0];
        if (nums.items.len >= 2) shrink = nums.items[1];
        if (b_raw.len > 0) basis = normZeroPx(b_raw);
        return std.fmt.allocPrint(nctx.alloc, "{s} {s} {s}", .{ grow, shrink, basis }) catch s;
    }
    if (std.mem.eql(u8, key, "text-indent")) {
        const parts = splitCssTokens(nctx.alloc, s);
        let len_v: []const u8 = "";
        let hang = false;
        let each = false;
        let pi: usize = 0;
        while (pi < parts.len) : (pi += 1) {
            const pl = toLowerAlloc(nctx.alloc, parts[pi]);
            if (std.mem.eql(u8, pl, "hanging")) hang = true
            else if (std.mem.eql(u8, pl, "each-line")) each = true
            else len_v = if (isCalcLikePrefix(parts[pi])) canonicalizeCalcToken(nctx.alloc, parts[pi]) else normZeroPx(parts[pi]);
        }
        let out = OwnedBytes.init(nctx.alloc);
        out.appendSlice(len_v) catch {};
        if (hang) out.appendSlice(" hanging") catch {};
        if (each) out.appendSlice(" each-line") catch {};
        const owned = out.toOwnedSlice() catch return raw;
        return owned;
    }
    if (std.mem.eql(u8, key, "text-decoration")) {
        const parts = splitCssTokens(nctx.alloc, s);
        const line_order: [4][]const u8 = [ "underline", "overline", "line-through", "blink" ];
        let lines = ManagedVec<[]const u8>.init(nctx.alloc);
        let st: []const u8 = "";
        let th: []const u8 = "";
        let col: []const u8 = "";
        let pi: usize = 0;
        while (pi < parts.len) : (pi += 1) {
            const tl = toLowerAlloc(nctx.alloc, parts[pi]);
            if (std.mem.eql(u8, tl, "none")) continue;
            if (std.mem.eql(u8, tl, "spelling-error") || std.mem.eql(u8, tl, "grammar-error") ||
                std.mem.eql(u8, tl, "underline") || std.mem.eql(u8, tl, "overline") || std.mem.eql(u8, tl, "line-through") || std.mem.eql(u8, tl, "blink")) {
                lines.push(tl) catch {};
            } else if (std.mem.eql(u8, tl, "solid") || std.mem.eql(u8, tl, "double") || std.mem.eql(u8, tl, "dotted") || std.mem.eql(u8, tl, "dashed") || std.mem.eql(u8, tl, "wavy")) {
                st = tl;
            } else if (std.mem.eql(u8, tl, "auto") || std.mem.eql(u8, tl, "from-font") || startsWithNumOrDot(tl) || isCalcMinMaxClampPrefix(tl)) {
                th = normZeroPx(parts[pi]);
            } else {
                col = parts[pi];
            }
        }
        const sorted_lines = if (lines.items.len == 1 && (std.mem.eql(u8, lines.items[0], "spelling-error") || std.mem.eql(u8, lines.items[0], "grammar-error")))
            lines.items[0]
        else
            filterOrderedKeywords(nctx.alloc, lines.items, line_order[0..]);
        let out_items: [4][]const u8 = [
            sorted_lines,
            if (std.mem.eql(u8, st, "solid")) "" else st,
            if (std.mem.eql(u8, th, "auto")) "" else th,
            if (eqlIgnoreCase(col, "currentcolor")) "" else col,
        ];
        const res = joinNonEmpty(nctx.alloc, out_items[0..], " ");
        return if (res.len > 0) res else "none";
    }
    if (std.mem.eql(u8, key, "-webkit-perspective")) {
        if (s.len > 0 && s[0] != '-') {
            if (nv := parseFullNumber(s)) {
                return std.fmt.allocPrint(nctx.alloc, "{s}px", .{ formatJsNumber(nctx.alloc, nv) }) catch s;
            }
        }
        return s;
    }
    if (std.mem.eql(u8, key, "-webkit-transform")) {
        if (pi := indexOfStrIgnoreCase(s, "perspective(")) {
            if (pe := findClosingParen(s, pi + 12)) {
                const inner = trimCss(s[pi + 12 .. pe - 1]);
                if (inner.len > 0 && inner[0] != '-') {
                    if (nv := parseFullNumber(inner)) {
                        return std.fmt.allocPrint(nctx.alloc, "{s}perspective({s}px){s}", .{ s[0..pi], formatJsNumber(nctx.alloc, nv), s[pe..] }) catch s;
                    }
                }
            }
        }
        return s;
    }
    if (std.mem.eql(u8, key, "color-scheme")) {
        const toks = splitCssTokens(nctx.alloc, s);
        if (toks.len == 1 && eqlIgnoreCase(toks[0], "normal")) return "normal";
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        if (toks.len > 1 && eqlIgnoreCase(toks[0], "only")) {
            for (tk of toks[1..]) out.push(if (eqlIgnoreCase(tk, "light") || eqlIgnoreCase(tk, "dark")) toLowerAlloc(nctx.alloc, tk) else tk) catch {};
            out.push("only") catch {};
        } else if (toks.len > 1 && eqlIgnoreCase(toks[toks.len - 1], "only")) {
            for (tk of toks[0 .. toks.len - 1]) out.push(if (eqlIgnoreCase(tk, "light") || eqlIgnoreCase(tk, "dark")) toLowerAlloc(nctx.alloc, tk) else tk) catch {};
            out.push("only") catch {};
        } else {
            for (tk of toks) out.push(if (eqlIgnoreCase(tk, "light") || eqlIgnoreCase(tk, "dark")) toLowerAlloc(nctx.alloc, tk) else tk) catch {};
        }
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "mask-position")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (l of layers) out.push(normalizePositionLayer(nctx.alloc, trimCss(l), false)) catch {};
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "initial-letter")) {
        const toks = splitCssTokens(nctx.alloc, s);
        if (toks.len == 1 && eqlIgnoreCase(toks[0], "normal")) return "normal";
        if (toks.len == 2) {
            const l0 = toLowerAlloc(nctx.alloc, toks[0]);
            const l1 = toLowerAlloc(nctx.alloc, toks[1]);
            if (std.mem.eql(u8, l0, "drop") || std.mem.eql(u8, l0, "raise")) return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ toks[1], l0 }) catch s;
            if (std.mem.eql(u8, l1, "drop") || std.mem.eql(u8, l1, "raise")) return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ toks[0], l1 }) catch s;
        }
        return s;
    }
    if (std.mem.eql(u8, key, "perspective-origin") || std.mem.eql(u8, key, "transform-origin") || std.mem.eql(u8, key, "object-position")) {
        return normalizePositionLayer(nctx.alloc, s, std.mem.eql(u8, key, "transform-origin"));
    }
    if (std.mem.eql(u8, key, "vertical-align")) {
        const toks = splitCssTokens(nctx.alloc, s);
        let bs: []const u8 = "";
        let ab: []const u8 = "";
        let bsh: []const u8 = "";
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            const tl = toLowerAlloc(nctx.alloc, toks[ti]);
            if (isZeroToken(tl) || std.mem.eql(u8, tl, "0px") || std.mem.eql(u8, tl, "baseline")) continue;
            if (std.mem.eql(u8, tl, "first")) bs = "first"
            else if (std.mem.eql(u8, tl, "last")) bs = "last"
            else if (std.mem.eql(u8, tl, "sub") || std.mem.eql(u8, tl, "super") || !isPureAlphaHyphen(tl) || isCalcMinMaxClampPrefix(tl)) {
                bsh = if (isCalcMinMaxClampPrefix(tl)) canonicalizeCalcToken(nctx.alloc, toks[ti]) else tl;
            } else {
                ab = tl;
            }
        }
        let items: [3][]const u8 = [bs, ab, bsh];
        const res = joinNonEmpty(nctx.alloc, items[0..], " ");
        return if (res.len > 0) res else "baseline";
    }
    if (std.mem.eql(u8, key, "offset-position") || std.mem.eql(u8, key, "offset-anchor")) {
        const sl = toLowerAlloc(nctx.alloc, s);
        if (std.mem.eql(u8, sl, "auto") || (std.mem.eql(u8, key, "offset-position") && std.mem.eql(u8, sl, "normal"))) return sl;
        return normalizePositionLayer(nctx.alloc, s, false);
    }
    if (std.mem.eql(u8, key, "offset-rotate")) {
        const toks = splitCssTokens(nctx.alloc, s);
        let kw: []const u8 = "";
        let ang: []const u8 = "";
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            const tl = toLowerAlloc(nctx.alloc, toks[ti]);
            if (std.mem.eql(u8, tl, "auto")) kw = "auto"
            else if (std.mem.eql(u8, tl, "reverse")) kw = "reverse"
            else if (isCalcMinMaxClampPrefix(tl)) ang = canonicalizeCalcToken(nctx.alloc, toks[ti])
            else if (isZeroToken(tl)) ang = "0deg"
            else ang = tl;
        }
        if (kw.len > 0 && ang.len > 0) return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ kw, ang }) catch s;
        if (kw.len > 0) return kw;
        if (ang.len > 0) return ang;
        return s;
    }
    if (std.mem.eql(u8, key, "border-shape")) {
        if (eqlIgnoreCase(s, "none")) return "none";
        const toks = splitCssTokens(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (t of toks) {
            if (matchShapeFnPrefix(t) != null) out.push(normalizeBasicShapeTok(nctx.alloc, t)) catch {}
            else out.push(toLowerAlloc(nctx.alloc, t)) catch {};
        }
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "offset-path")) {
        const toks = splitCssTokens(nctx.alloc, s);
        let box: []const u8 = "";
        let main_tok: []const u8 = "";
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            const tl = toLowerAlloc(nctx.alloc, toks[ti]);
            if (isCoordBoxKw(tl)) box = tl
            else main_tok = toks[ti];
        }
        if (startsWithIgnoreCase(main_tok, "ray(") && main_tok.len > 4 && main_tok[main_tok.len - 1] == ')') {
            const ray_str = normalizeRayToken(nctx.alloc, main_tok);
            return if (box.len > 0) (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ ray_str, box }) catch ray_str) else ray_str;
        }
        if (main_tok.len > 0 && matchShapeFnPrefix(main_tok) != null) {
            const norm_s = normalizeBasicShapeTok(nctx.alloc, main_tok);
            return if (box.len > 0) (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ norm_s, box }) catch norm_s) else norm_s;
        }
        if (main_tok.len > 0) return if (box.len > 0) (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ main_tok, box }) catch main_tok) else main_tok;
        return if (box.len > 0) box else s;
    }
    if (std.mem.eql(u8, key, "border-spacing")) {
        const parts = normLenTokens(nctx.alloc, s, true);
        if (parts.len == 2 && std.mem.eql(u8, parts[0], parts[1])) return unsafe { nctx.alloc.dupe(u8, parts[0]) } catch "";
        return joinSlices(nctx.alloc, parts, " ");
    }
    if (std.mem.eql(u8, key, "background-size") || std.mem.eql(u8, key, "mask-size")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const p = normLenTokens(nctx.alloc, trimCss(layers[li]), true);
            if (p.len == 2 && eqlIgnoreCase(p[0], "auto") && eqlIgnoreCase(p[1], "auto")) {
                out.push(p[0]) catch {};
            } else if (p.len == 1 && !eqlIgnoreCase(p[0], "auto") && !eqlIgnoreCase(p[0], "contain") && !eqlIgnoreCase(p[0], "cover") && !isCssWideKw5(p[0])) {
                out.push(std.fmt.allocPrint(nctx.alloc, "{s} auto", .{ p[0] }) catch p[0]) catch {};
            } else {
                out.push(joinSlices(nctx.alloc, p, " ")) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "border-image")) {
        const slashes = splitTopLevelSlash(nctx.alloc, s);
        if (slashes.len > 0) {
            const seg0 = splitCssTokens(nctx.alloc, slashes[0]);
            let fill_idx: usize? = null;
            let si: usize = 0;
            while (si < seg0.len) : (si += 1) {
                if (eqlIgnoreCase(seg0[si], "fill")) { fill_idx = si; break; }
            }
            if (fi := fill_idx) {
                let reordered = ManagedVec<[]const u8>.init(nctx.alloc);
                let sj: usize = 0;
                while (sj < seg0.len) : (sj += 1) {
                    if (sj != fi) reordered.push(seg0[sj]) catch {};
                }
                reordered.push("fill") catch {};
                let new_slashes = ManagedVec<[]const u8>.init(nctx.alloc);
                new_slashes.push(joinSlices(nctx.alloc, reordered.items, " ")) catch {};
                let nsi: usize = 1;
                while (nsi < slashes.len) : (nsi += 1) new_slashes.push(slashes[nsi]) catch {};
                return joinSlices(nctx.alloc, new_slashes.items, " / ");
            }
        }
    }
    if (std.mem.eql(u8, key, "background-repeat") || std.mem.eql(u8, key, "mask-repeat")) {
        const layers = splitTopLevelComma(nctx.alloc, toLowerAlloc(nctx.alloc, s));
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const p = splitCssTokens(nctx.alloc, trimCss(layers[li]));
            if (p.len == 2) {
                if (std.mem.eql(u8, p[0], "repeat") && std.mem.eql(u8, p[1], "no-repeat")) out.push("repeat-x") catch {}
                else if (std.mem.eql(u8, p[0], "no-repeat") && std.mem.eql(u8, p[1], "repeat")) out.push("repeat-y") catch {}
                else if (std.mem.eql(u8, p[0], p[1])) out.push(p[0]) catch {}
                else out.push(joinSlices(nctx.alloc, p, " ")) catch {};
            } else {
                out.push(joinSlices(nctx.alloc, p, " ")) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "align-content") || std.mem.eql(u8, key, "justify-content") ||
        std.mem.eql(u8, key, "align-items") || std.mem.eql(u8, key, "justify-items") ||
        std.mem.eql(u8, key, "align-self") || std.mem.eql(u8, key, "justify-self")) {
        return normAlignJustify(nctx.alloc, key, s);
    }
    if (std.mem.eql(u8, key, "place-content") || std.mem.eql(u8, key, "place-items") || std.mem.eql(u8, key, "place-self")) {
        return normPlaceProp(nctx.alloc, key, s);
    }
    if (std.mem.eql(u8, key, "line-height") && s.len > 0 && s[0] != '-') {
        if (nv := parseFullNumber(s)) {
            if (std.math.isFinite(nv)) return formatJsNumber(nctx.alloc, nv);
        }
    }
    if (std.mem.eql(u8, key, "aspect-ratio")) {
        let spaced = OwnedBytes.init(nctx.alloc);
        for (ch of s) {
            if (ch == '/') spaced.appendSlice(" / ") catch {}
            else spaced.appendByte(std.ascii.toLower(ch)) catch {};
        }
        const p = splitCssTokens(nctx.alloc, spaced.items);
        if (p.len == 1 && std.mem.eql(u8, p[0], "auto")) return "auto";
        let has_auto = false;
        let rem = ManagedVec<[]const u8>.init(nctx.alloc);
        for (t of p) {
            if (std.mem.eql(u8, t, "auto")) has_auto = true
            else rem.push(t) catch {};
        }
        if (rem.items.len == 1) {
            rem.push("/") catch {};
            rem.push("1") catch {};
        }
        const out_s = joinSlices(nctx.alloc, rem.items, " ");
        return if (has_auto) (std.fmt.allocPrint(nctx.alloc, "auto {s}", .{ out_s }) catch out_s) else out_s;
    }
    if (std.mem.eql(u8, key, "text-emphasis-position")) {
        return normTextEmphasisPos(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "text-emphasis-style")) {
        const p = splitCssTokens(nctx.alloc, s);
        if (p.len == 1) {
            if (p[0].len >= 2 && p[0][0] == '\'' && p[0][p[0].len - 1] == '\'') {
                return std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ p[0][1 .. p[0].len - 1] }) catch p[0];
            }
            if (p[0].len >= 2 && p[0][0] == '"' && p[0][p[0].len - 1] == '"') return p[0];
            return toLowerAlloc(nctx.alloc, p[0]);
        }
        if (p.len == 2) {
            const a = toLowerAlloc(nctx.alloc, p[0]);
            const b = toLowerAlloc(nctx.alloc, p[1]);
            const is_a_fill = std.mem.eql(u8, a, "filled") || std.mem.eql(u8, a, "open");
            const fill = if (is_a_fill) a else b;
            const shape = if (is_a_fill) b else a;
            return if (std.mem.eql(u8, fill, "filled")) shape else (std.fmt.allocPrint(nctx.alloc, "open {s}", .{ shape }) catch shape);
        }
        return s;
    }
    if (std.mem.eql(u8, key, "object-fit")) {
        return normObjectFit(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "ruby-overhang")) {
        const low = toLowerAlloc(nctx.alloc, s);
        return if (std.mem.eql(u8, low, "none")) "spaces" else low;
    }
    if (std.mem.eql(u8, key, "position-visibility")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && std.mem.eql(u8, p[0], "always")) return "always";
        const order: [3][]const u8 = [ "anchors-valid", "anchors-visible", "no-overflow" ];
        return filterOrderedKeywords(nctx.alloc, p, order[0..]);
    }
    if (std.mem.eql(u8, key, "font-language-override")) {
        if (eqlIgnoreCase(s, "normal")) return "normal";
        if (s.len >= 2 && ((s[0] == '"' && s[s.len - 1] == '"') || (s[0] == '\'' && s[s.len - 1] == '\''))) {
            return std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ trimEndCss(s[1 .. s.len - 1]) }) catch s;
        }
        return s;
    }
    if (std.mem.eql(u8, key, "filter") || std.mem.eql(u8, key, "backdrop-filter")) {
        if (eqlIgnoreCase(s, "none")) return "none";
        const toks = splitCssTokens(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (tk of toks) {
            const open_opt = indexOfChar(tk, '(');
            if (open_opt == null || tk[tk.len - 1] != ')') { out.push(tk) catch {}; continue; }
            const open = open_opt.?;
            const fn_name = toLowerAlloc(nctx.alloc, tk[0..open]);
            const body = trimCss(tk[open + 1 .. tk.len - 1]);
            if (std.mem.eql(u8, fn_name, "url")) {
                out.push(std.fmt.allocPrint(nctx.alloc, "url({s})", .{ body }) catch "") catch {};
                continue;
            }
            const args = if (body.len > 0) splitCssTokens(nctx.alloc, body) else EMPTY_STR_LIST[0..0];
            if (std.mem.eql(u8, fn_name, "blur")) {
                let na = ManagedVec<[]const u8>.init(nctx.alloc);
                for (a of args) na.push(normZeroPx(a)) catch {};
                out.push(std.fmt.allocPrint(nctx.alloc, "blur({s})", .{ joinSlices(nctx.alloc, na.items, " ") }) catch "") catch {};
            } else if (std.mem.eql(u8, fn_name, "hue-rotate")) {
                let na = ManagedVec<[]const u8>.init(nctx.alloc);
                for (a of args) na.push(normZeroDeg(a)) catch {};
                out.push(std.fmt.allocPrint(nctx.alloc, "hue-rotate({s})", .{ joinSlices(nctx.alloc, na.items, " ") }) catch "") catch {};
            } else if (std.mem.eql(u8, fn_name, "drop-shadow")) {
                let cols = ManagedVec<[]const u8>.init(nctx.alloc);
                let lens = ManagedVec<[]const u8>.init(nctx.alloc);
                for (a of args) {
                    if (isZeroToken(a)) lens.push("0px") catch {}
                    else if (startsWithNumOrDot(a) || isCalcMinMaxClampPrefix(a)) lens.push(a) catch {}
                    else if (a[0] == '#' || startsWithIgnoreCase(a, "rgb(") || startsWithIgnoreCase(a, "rgba(") || startsWithIgnoreCase(a, "hsl(") || startsWithIgnoreCase(a, "hsla(")) {
                        cols.push(normalizeSingleColor(nctx, a)) catch {};
                    } else {
                        cols.push(toLowerAlloc(nctx.alloc, a)) catch {};
                    }
                }
                for (l of lens.items) cols.push(l) catch {};
                out.push(std.fmt.allocPrint(nctx.alloc, "drop-shadow({s})", .{ joinSlices(nctx.alloc, cols.items, " ") }) catch "") catch {};
            } else if (std.mem.eql(u8, fn_name, "grayscale") || std.mem.eql(u8, fn_name, "invert") || std.mem.eql(u8, fn_name, "opacity") || std.mem.eql(u8, fn_name, "sepia")) {
                let na = ManagedVec<[]const u8>.init(nctx.alloc);
                for (a of args) {
                    const is_pct = a.len > 0 && a[a.len - 1] == '%';
                    const num_s = if (is_pct) a[0 .. a.len - 1] else a;
                    if (v := parseFullNumber(num_s)) {
                        if (is_pct) {
                            const cv = @min(100.0, @max(0.0, v));
                            na.push(std.fmt.allocPrint(nctx.alloc, "{s}%", .{ formatJsNumber(nctx.alloc, cv) }) catch a) catch {};
                        } else {
                            const cv = @min(1.0, @max(0.0, v));
                            na.push(formatJsNumber(nctx.alloc, cv)) catch {};
                        }
                    } else {
                        na.push(a) catch {};
                    }
                }
                out.push(std.fmt.allocPrint(nctx.alloc, "{s}({s})", .{ fn_name, joinSlices(nctx.alloc, na.items, " ") }) catch "") catch {};
            } else {
                out.push(std.fmt.allocPrint(nctx.alloc, "{s}({s})", .{ fn_name, joinSlices(nctx.alloc, args, " ") }) catch "") catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "color-interpolation-filters")) {
        return toLowerAlloc(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "outline-color") || std.mem.eql(u8, key, "text-decoration-color")) {
        return normOutlineColorProp(nctx, decodeCssEscapes(nctx.alloc, stripComments(nctx.alloc, s)));
    }
    if (std.mem.eql(u8, key, "color") || std.mem.eql(u8, key, "background-color") || std.mem.eql(u8, key, "accent-color") ||
        std.mem.eql(u8, key, "scrollbar-color") || std.mem.eql(u8, key, "flood-color") || std.mem.eql(u8, key, "lighting-color") ||
        std.mem.eql(u8, key, "border-color") || std.mem.eql(u8, key, "border-top-color") || std.mem.eql(u8, key, "border-right-color") ||
        std.mem.eql(u8, key, "border-bottom-color") || std.mem.eql(u8, key, "border-left-color")) {
        return normColorListProp(nctx, decodeCssEscapes(nctx.alloc, stripComments(nctx.alloc, s)));
    }
    if (std.mem.eql(u8, key, "content")) {
        if (startsWithIgnoreCase(s, "image-set(") || startsWithIgnoreCase(s, "-webkit-image-set(")) {
            if (ns := parseNormalizeImageSet(nctx, s)) return ns;
        }
        const toks = splitCssTokens(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (tk of toks) {
            const is_c = startsWithIgnoreCase(tk, "counter(") && tk[tk.len - 1] == ')';
            const is_cs = startsWithIgnoreCase(tk, "counters(") && tk[tk.len - 1] == ')';
            if (!is_c && !is_cs) { out.push(tk) catch {}; continue; }
            const open = indexOfChar(tk, '(').?;
            const fn_name = if (is_cs) "counters" else "counter";
            const parts = splitTopLevelComma(nctx.alloc, tk[open + 1 .. tk.len - 1]);
            if (is_c && parts.len == 2) {
                let ns = parts[1];
                if (eqlIgnoreCase(ns, "decimal")) ns = ""
                else if (startsWithIgnoreCase(ns, "symbols(")) {
                    const body = trimCss(ns[8..]);
                    if (startsWithIgnoreCase(body, "symbolic") && body.len > 8 && isCssWs(body[8])) {
                        ns = std.fmt.allocPrint(nctx.alloc, "symbols({s}", .{ trimCss(body[8..]) }) catch ns;
                    }
                }
                if (ns.len > 0) out.push(std.fmt.allocPrint(nctx.alloc, "counter({s}, {s})", .{ parts[0], ns }) catch "") catch {}
                else out.push(std.fmt.allocPrint(nctx.alloc, "counter({s})", .{ parts[0] }) catch "") catch {};
            } else if (is_cs && parts.len == 3) {
                let ns = parts[2];
                if (eqlIgnoreCase(ns, "decimal")) ns = ""
                else if (startsWithIgnoreCase(ns, "symbols(")) {
                    const body = trimCss(ns[8..]);
                    if (startsWithIgnoreCase(body, "symbolic") && body.len > 8 && isCssWs(body[8])) {
                        ns = std.fmt.allocPrint(nctx.alloc, "symbols({s}", .{ trimCss(body[8..]) }) catch ns;
                    }
                }
                if (ns.len > 0) out.push(std.fmt.allocPrint(nctx.alloc, "counters({s}, {s}, {s})", .{ parts[0], parts[1], ns }) catch "") catch {}
                else out.push(std.fmt.allocPrint(nctx.alloc, "counters({s}, {s})", .{ parts[0], parts[1] }) catch "") catch {};
            } else {
                out.push(std.fmt.allocPrint(nctx.alloc, "{s}({s})", .{ fn_name, joinSlices(nctx.alloc, parts, ", ") }) catch "") catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "text-transform")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && (std.mem.eql(u8, p[0], "none") || std.mem.eql(u8, p[0], "math-auto"))) return p[0];
        let c: []const u8 = "";
        let fw = false;
        let fsk = false;
        for (t of p) {
            if (std.mem.eql(u8, t, "capitalize") || std.mem.eql(u8, t, "uppercase") || std.mem.eql(u8, t, "lowercase")) c = t
            else if (std.mem.eql(u8, t, "full-width")) fw = true
            else if (std.mem.eql(u8, t, "full-size-kana")) fsk = true;
        }
        let tt_out = ManagedVec<[]const u8>.init(nctx.alloc);
        if (c.len > 0) tt_out.push(c) catch {};
        if (fw) tt_out.push("full-width") catch {};
        if (fsk) tt_out.push("full-size-kana") catch {};
        return joinSlices(nctx.alloc, tt_out.items, " ");
    }
    if (std.mem.eql(u8, key, "white-space")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        let col: []const u8 = "collapse";
        let wr: []const u8 = "wrap";
        if (p.len == 1) {
            const p0 = p[0];
            if (std.mem.eql(u8, p0, "pre")) { col = "preserve"; wr = "nowrap"; }
            else if (std.mem.eql(u8, p0, "nowrap")) { col = "collapse"; wr = "nowrap"; }
            else if (std.mem.eql(u8, p0, "pre-wrap") || std.mem.eql(u8, p0, "preserve")) { col = "preserve"; wr = "wrap"; }
            else if (std.mem.eql(u8, p0, "break-spaces")) { col = "break-spaces"; wr = "wrap"; }
            else if (std.mem.eql(u8, p0, "pre-line") || std.mem.eql(u8, p0, "preserve-breaks")) { col = "preserve-breaks"; wr = "wrap"; }
            else if (std.mem.eql(u8, p0, "preserve-spaces")) { col = "preserve-spaces"; wr = "wrap"; }
        } else if (p.len == 2) {
            if (std.mem.eql(u8, p[0], "wrap") || std.mem.eql(u8, p[0], "nowrap")) { wr = p[0]; col = p[1]; }
            else { col = p[0]; wr = p[1]; }
        }
        if (std.mem.eql(u8, col, "collapse") && std.mem.eql(u8, wr, "wrap")) return "normal";
        if (std.mem.eql(u8, col, "preserve") && std.mem.eql(u8, wr, "nowrap")) return "pre";
        if (std.mem.eql(u8, col, "collapse") && std.mem.eql(u8, wr, "nowrap")) return "nowrap";
        if (std.mem.eql(u8, col, "preserve") && std.mem.eql(u8, wr, "wrap")) return "pre-wrap";
        if (std.mem.eql(u8, col, "break-spaces") && std.mem.eql(u8, wr, "wrap")) return "break-spaces";
        if (std.mem.eql(u8, col, "preserve-breaks") && std.mem.eql(u8, wr, "wrap")) return "pre-line";
        return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ col, wr }) catch s;
    }
    if (std.mem.eql(u8, key, "text-wrap")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        let m: []const u8 = "";
        let st: []const u8 = "";
        for (t of p) {
            if (std.mem.eql(u8, t, "wrap") || std.mem.eql(u8, t, "nowrap")) m = t
            else st = t;
        }
        if (std.mem.eql(u8, m, "wrap") && st.len > 0) return st;
        if (std.mem.eql(u8, st, "auto") && m.len > 0) return m;
        let items: [2][]const u8 = [m, st];
        const res = joinNonEmpty(nctx.alloc, items[0..], " ");
        return if (res.len > 0) res else "wrap";
    }
    if (std.mem.eql(u8, key, "text-decoration-skip-spaces")) {
        return normPairEq2(nctx.alloc, s, "start end");
    }
    if (std.mem.eql(u8, key, "text-decoration-inset")) {
        return normTextDecInset(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "text-underline-position")) {
        return normTextUnderlinePos(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "grid-auto-flow")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        let ax: []const u8 = "";
        let den = false;
        for (t of p) {
            if (std.mem.eql(u8, t, "dense")) den = true
            else ax = t;
        }
        if (ax.len > 0 && den) {
            return if (std.mem.eql(u8, ax, "row")) "dense" else (std.fmt.allocPrint(nctx.alloc, "{s} dense", .{ ax }) catch s);
        }
        if (ax.len > 0) return ax;
        return if (den) "dense" else s;
    }
    if (std.mem.eql(u8, key, "container")) {
        if (si := indexOfChar(s, '/')) {
            const left = trimCss(s[0..si]);
            const right = trimCss(s[si + 1 ..]);
            if (indexOfChar(right, '/') == null && eqlIgnoreCase(right, "normal")) return left;
        }
        return s;
    }
    if (std.mem.eql(u8, key, "grid-template-areas")) {
        return normalizeGridTemplateAreasValue(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "grid-template-columns") || std.mem.eql(u8, key, "grid-template-rows")) {
        return normalizeGridTrackListValue(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "font-synthesis")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && std.mem.eql(u8, p[0], "none")) return "none";
        const order: [5][]const u8 = [ "weight", "style", "oblique-only", "small-caps", "position" ];
        return filterOrderedKeywords(nctx.alloc, p, order[0..]);
    }
    if (std.mem.eql(u8, key, "font-variant-numeric")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && std.mem.eql(u8, p[0], "normal")) return "normal";
        const order: [8][]const u8 = [ "lining-nums", "oldstyle-nums", "proportional-nums", "tabular-nums", "diagonal-fractions", "stacked-fractions", "ordinal", "slashed-zero" ];
        return filterOrderedKeywords(nctx.alloc, p, order[0..]);
    }
    if (std.mem.eql(u8, key, "font-variant-east-asian")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && std.mem.eql(u8, p[0], "normal")) return "normal";
        const order: [9][]const u8 = [ "jis78", "jis83", "jis90", "jis04", "simplified", "traditional", "full-width", "proportional-width", "ruby" ];
        return filterOrderedKeywords(nctx.alloc, p, order[0..]);
    }
    if (std.mem.eql(u8, key, "font-variant-ligatures")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && (std.mem.eql(u8, p[0], "normal") || std.mem.eql(u8, p[0], "none"))) return p[0];
        const order: [8][]const u8 = [ "common-ligatures", "no-common-ligatures", "discretionary-ligatures", "no-discretionary-ligatures", "historical-ligatures", "no-historical-ligatures", "contextual", "no-contextual" ];
        return filterOrderedKeywords(nctx.alloc, p, order[0..]);
    }
    if (std.mem.eql(u8, key, "animation")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const p = splitCssTokens(nctx.alloc, layers[li]);
            let du: []const u8 = "";
            let tf: []const u8 = "";
            let dl: []const u8 = "";
            let it: []const u8 = "";
            let dr: []const u8 = "";
            let fl: []const u8 = "";
            let pl: []const u8 = "";
            let nm: []const u8 = "";
            let seen_time: i32 = 0;
            for (t of p) {
                const tl = toLowerAlloc(nctx.alloc, t);
                if (tf.len == 0 && (std.mem.eql(u8, tl, "linear") || std.mem.eql(u8, tl, "ease") || std.mem.eql(u8, tl, "ease-in") || std.mem.eql(u8, tl, "ease-out") || std.mem.eql(u8, tl, "ease-in-out") || std.mem.eql(u8, tl, "step-start") || std.mem.eql(u8, tl, "step-end"))) {
                    tf = tl;
                } else if (tf.len == 0 && (startsWithIgnoreCase(tl, "cubic-bezier(") || startsWithIgnoreCase(tl, "steps(") || startsWithIgnoreCase(tl, "linear("))) {
                    tf = t;
                } else if (seen_time < 2 && (endsWithIgnoreCase(tl, "ms") || endsWithIgnoreCase(tl, "s")) && parseNumberPrefix(tl) != null) {
                    if (seen_time == 0) du = tl else dl = tl;
                    seen_time += 1;
                } else if (it.len == 0 && (std.mem.eql(u8, tl, "infinite") || (tl[0] != '-' && parseFullNumber(tl) != null))) {
                    it = tl;
                } else if (dr.len == 0 && (std.mem.eql(u8, tl, "normal") || std.mem.eql(u8, tl, "reverse") || std.mem.eql(u8, tl, "alternate") || std.mem.eql(u8, tl, "alternate-reverse"))) {
                    dr = tl;
                } else if (fl.len == 0 && (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "forwards") || std.mem.eql(u8, tl, "backwards") || std.mem.eql(u8, tl, "both"))) {
                    fl = tl;
                } else if (pl.len == 0 && (std.mem.eql(u8, tl, "running") || std.mem.eql(u8, tl, "paused"))) {
                    pl = tl;
                } else if (nm.len == 0) {
                    nm = if (std.mem.eql(u8, tl, "none")) "none" else t;
                }
            }
            let items: [8][]const u8 = [du, tf, dl, it, dr, fl, pl, nm];
            const res = joinNonEmpty(nctx.alloc, items[0..], " ");
            out.push(if (res.len > 0) res else "none") catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "animation-name")) {
        const items = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let ii: usize = 0;
        while (ii < items.len) : (ii += 1) {
            if (items[ii].len >= 2 && ((items[ii][0] == '"' && items[ii][items[ii].len - 1] == '"') || (items[ii][0] == '\'' && items[ii][items[ii].len - 1] == '\''))) {
                const inner = decodeCssEscapes(nctx.alloc, items[ii][1 .. items[ii].len - 1]);
                if (eqlIgnoreCase(inner, "none") || isCssWideKeyword(inner)) {
                    out.push(std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ inner }) catch items[ii]) catch {};
                } else {
                    out.push(escAnimIdent(nctx.alloc, inner)) catch {};
                }
            } else if (eqlIgnoreCase(items[ii], "none")) {
                out.push("none") catch {};
            } else {
                const unesc = decodeCssEscapes(nctx.alloc, items[ii]);
                out.push(escAnimIdent(nctx.alloc, unesc)) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "animation-range-start") || std.mem.eql(u8, key, "animation-range-end")) {
        const is_end = std.mem.eql(u8, key, "animation-range-end");
        const items = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let ii: usize = 0;
        while (ii < items.len) : (ii += 1) {
            const toks = splitCssTokens(nctx.alloc, items[ii]);
            if (toks.len == 1) {
                const tl = toLowerAlloc(nctx.alloc, toks[0]);
                if (std.mem.eql(u8, tl, "normal") || std.mem.eql(u8, tl, "cover") || std.mem.eql(u8, tl, "contain") || std.mem.eql(u8, tl, "entry") || std.mem.eql(u8, tl, "exit") || std.mem.eql(u8, tl, "entry-crossing") || std.mem.eql(u8, tl, "exit-crossing")) {
                    out.push(tl) catch {};
                } else {
                    out.push(if (isZeroDecimalToken(toks[0])) "0px" else canonicalizeCalcToken(nctx.alloc, toks[0])) catch {};
                }
            } else if (toks.len == 2) {
                const name = toLowerAlloc(nctx.alloc, toks[0]);
                const off = if (isZeroDecimalToken(toks[1])) "0px" else canonicalizeCalcToken(nctx.alloc, toks[1]);
                let is_def_pct = false;
                if (off.len > 1 && off[off.len - 1] == '%') {
                    if (pv := parseFullNumber(off[0 .. off.len - 1])) {
                        is_def_pct = if (is_end) (pv == 100.0) else (pv == 0.0);
                    }
                }
                if (is_def_pct) out.push(name) catch {}
                else out.push(std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ name, off }) catch items[ii]) catch {};
            } else {
                out.push(items[ii]) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "transition-timing-function") || std.mem.eql(u8, key, "animation-timing-function")) {
        const items = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let ii: usize = 0;
        while (ii < items.len) : (ii += 1) {
            const p = trimCss(items[ii]);
            const pl = toLowerAlloc(nctx.alloc, p);
            if (std.mem.eql(u8, pl, "step-start")) { out.push("steps(1, start)") catch {}; continue; }
            if (std.mem.eql(u8, pl, "step-end")) { out.push("steps(1)") catch {}; continue; }
            if (startsWithIgnoreCase(pl, "steps(") && pl[pl.len - 1] == ')') {
                const args = splitTopLevelComma(nctx.alloc, p[6 .. p.len - 1]);
                if (args.len >= 1 && args.len <= 2) {
                    const n0 = trimCss(args[0]);
                    let n_arg = n0;
                    if (startsWithIgnoreCase(n0, "calc(")) n_arg = canonicalizeCalcToken(nctx.alloc, n0)
                    else if (iv := std.fmt.parseInt(i64, n0, 10) catch null) {
                        n_arg = std.fmt.allocPrint(nctx.alloc, "{d}", .{ iv }) catch n0;
                    }
                    const pos = if (args.len == 2) toLowerAlloc(nctx.alloc, trimCss(args[1])) else "";
                    if (pos.len == 0 || std.mem.eql(u8, pos, "end") || std.mem.eql(u8, pos, "jump-end")) {
                        out.push(std.fmt.allocPrint(nctx.alloc, "steps({s})", .{ n_arg }) catch p) catch {};
                    } else {
                        out.push(std.fmt.allocPrint(nctx.alloc, "steps({s}, {s})", .{ n_arg, pos }) catch p) catch {};
                    }
                    continue;
                }
            }
            if (startsWithIgnoreCase(pl, "cubic-bezier(") && pl[pl.len - 1] == ')') {
                const args = splitTopLevelComma(nctx.alloc, p[13 .. p.len - 1]);
                if (args.len == 4) {
                    let na: [4][]const u8 = undefined;
                    let idx: usize = 0;
                    while (idx < 4) : (idx += 1) {
                        const ta = trimCss(args[idx]);
                        if (startsWithIgnoreCase(ta, "calc(")) na[idx] = canonicalizeCalcToken(nctx.alloc, ta)
                        else if (nv := parseFullNumber(ta)) na[idx] = formatJsNumber(nctx.alloc, nv)
                        else na[idx] = ta;
                    }
                    out.push(std.fmt.allocPrint(nctx.alloc, "cubic-bezier({s})", .{ joinSlices(nctx.alloc, na[0..], ", ") }) catch p) catch {};
                    continue;
                }
            }
            if (startsWithIgnoreCase(pl, "linear(") && pl[pl.len - 1] == ')') {
                const stops = splitTopLevelComma(nctx.alloc, trimCss(p[7 .. p.len - 1]));
                let has_zero_div = false;
                let norm_stops = ManagedVec<[]const u8>.init(nctx.alloc);
                for (st of stops) {
                    const toks = splitCssTokens(nctx.alloc, st);
                    let nt = ManagedVec<[]const u8>.init(nctx.alloc);
                    let idx: usize = 0;
                    while (idx < toks.len) : (idx += 1) {
                        const tk = toks[idx];
                        if (idx == 0) {
                            if (startsWithIgnoreCase(tk, "calc(") && tk[tk.len - 1] == ')') {
                                const inn = trimCss(tk[5 .. tk.len - 1]);
                                if (v := evalSimpleArith(nctx.alloc, inn)) {
                                    if (!std.math.isFinite(v)) {
                                        has_zero_div = true;
                                        nt.push("0") catch {};
                                        continue;
                                    }
                                }
                                nt.push(canonicalizeCalcToken(nctx.alloc, tk)) catch {};
                            } else if (nv := parseFullNumber(tk)) {
                                nt.push(formatJsNumber(nctx.alloc, nv)) catch {};
                            } else {
                                nt.push(toLowerAlloc(nctx.alloc, tk)) catch {};
                            }
                        } else {
                            nt.push(toLowerAlloc(nctx.alloc, tk)) catch {};
                        }
                    }
                    norm_stops.push(joinSlices(nctx.alloc, nt.items, " ")) catch {};
                }
                if (has_zero_div && norm_stops.items.len == 2 && std.mem.eql(u8, norm_stops.items[0], "0") && std.mem.eql(u8, norm_stops.items[1], "1")) {
                    out.push("linear(0 0%, 1 100%)") catch {};
                } else {
                    out.push(std.fmt.allocPrint(nctx.alloc, "linear({s})", .{ joinSlices(nctx.alloc, norm_stops.items, ", ") }) catch p) catch {};
                }
                continue;
            }
            out.push(pl) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "transition-property")) {
        const parts = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let pi: usize = 0;
        while (pi < parts.len) : (pi += 1) {
            const t = trimCss(parts[pi]);
            if (eqlIgnoreCase(t, "all")) out.push("all") catch {}
            else if (eqlIgnoreCase(t, "none")) out.push("none") catch {}
            else out.push(t) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "letter-spacing") || std.mem.eql(u8, key, "word-spacing")) {
        let sl = toLowerAlloc(nctx.alloc, s);
        if (isCalcMinMaxClampPrefix(sl)) {
            let bal: i32 = 0;
            for (ch of sl) {
                if (ch == '(') bal += 1
                else if (ch == ')') bal -= 1;
            }
            if (bal > 0) {
                let buf = OwnedBytes.init(nctx.alloc);
                buf.appendSlice(sl) catch {};
                let k: i32 = 0;
                while (k < bal) : (k += 1) buf.appendByte(')') catch {};
                sl = buf.toOwnedSlice() catch "";
            }
        }
        return sl;
    }
    if (std.mem.eql(u8, key, "hyphenate-character")) {
        const toks = splitCssTokens(nctx.alloc, s);
        if (toks.len == 1) {
            const t = toks[0];
            if (eqlIgnoreCase(t, "auto")) return "auto";
            if (t.len >= 2 && ((t[0] == '"' && t[t.len - 1] == '"') || (t[0] == '\'' && t[t.len - 1] == '\''))) {
                return escapeCssQuotedInner(nctx.alloc, decodeCssEscapes(nctx.alloc, t[1 .. t.len - 1]));
            }
        }
        return s;
    }
    if (std.mem.eql(u8, key, "hyphenate-limit-chars")) {
        const raw_p_low = toLowerAlloc(nctx.alloc, s);
        const raw_p = splitCssTokens(nctx.alloc, raw_p_low);
        let hlc_list = ManagedVec<[]const u8>.init(nctx.alloc);
        let idx: usize = 0;
        while (idx < raw_p.len) : (idx += 1) {
            const t = raw_p[idx];
            if (std.mem.eql(u8, t, "auto")) hlc_list.push("auto") catch {}
            else if (iv := std.fmt.parseInt(i64, t, 10) catch null) {
                hlc_list.push(std.fmt.allocPrint(nctx.alloc, "{d}", .{ iv }) catch t) catch {};
            } else {
                hlc_list.push(t) catch {};
            }
        }
        const hlc = hlc_list.items;
        let n = hlc.len;
        if (n == 3 && std.mem.eql(u8, hlc[2], hlc[1])) n = 2;
        if (n == 2 && std.mem.eql(u8, hlc[0], "auto") && std.mem.eql(u8, hlc[1], "auto")) return "auto";
        return joinSlices(nctx.alloc, hlc[0..n], " ");
    }
    if (std.mem.eql(u8, key, "word-space-transform")) {
        return joinSlices(nctx.alloc, splitCssTokens(nctx.alloc, toLowerAlloc(nctx.alloc, s)), " ");
    }
    if (std.mem.eql(u8, key, "grid-auto-columns") || std.mem.eql(u8, key, "grid-auto-rows")) {
        return normalizeGridAutoTrackValue(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "position-try-fallbacks")) {
        return normalizePositionTryFallbacks(nctx.alloc, s) ?? s;
    }
    if (std.mem.eql(u8, key, "position-area")) {
        return normalizePositionArea(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "container-type")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len <= 1) return if (p.len == 1) p[0] else "normal";
        let sz_kw: []const u8 = "";
        let has_ss = false;
        let has_anc = false;
        for (t of p) {
            if (std.mem.eql(u8, t, "size") || std.mem.eql(u8, t, "inline-size")) sz_kw = t
            else if (std.mem.eql(u8, t, "scroll-state")) has_ss = true
            else if (std.mem.eql(u8, t, "anchored")) has_anc = true;
        }
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        if (sz_kw.len > 0) out.push(sz_kw) catch {};
        if (has_ss) out.push("scroll-state") catch {};
        if (has_anc) out.push("anchored") catch {};
        if (out.items.len > 0) return joinSlices(nctx.alloc, out.items, " ");
        return toLowerAlloc(nctx.alloc, s);
    }
    if (std.mem.eql(u8, key, "text-autospace")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && (std.mem.eql(u8, p[0], "normal") || std.mem.eql(u8, p[0], "no-autospace") || std.mem.eql(u8, p[0], "auto"))) return p[0];
        let has_ia = false;
        let has_in = false;
        let has_punc = false;
        let has_ins = false;
        let has_rep = false;
        for (t of p) {
            if (std.mem.eql(u8, t, "ideograph-alpha")) has_ia = true
            else if (std.mem.eql(u8, t, "ideograph-numeric")) has_in = true
            else if (std.mem.eql(u8, t, "punctuation")) has_punc = true
            else if (std.mem.eql(u8, t, "insert")) has_ins = true
            else if (std.mem.eql(u8, t, "replace")) has_rep = true;
        }
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        if (has_ia) out.push("ideograph-alpha") catch {};
        if (has_in) out.push("ideograph-numeric") catch {};
        if (has_punc) out.push("punctuation") catch {};
        if (has_ins) out.push("insert") catch {}
        else if (has_rep) out.push("replace") catch {};
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "text-spacing")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && (std.mem.eql(u8, p[0], "none") || std.mem.eql(u8, p[0], "auto") || std.mem.eql(u8, p[0], "normal"))) return p[0];
        if (p.len == 2 && std.mem.eql(u8, p[0], "auto") && std.mem.eql(u8, p[1], "auto")) return "auto";
        let trim_v: []const u8 = "normal";
        let auto_toks = ManagedVec<[]const u8>.init(nctx.alloc);
        for (t of p) {
            if (std.mem.eql(u8, t, "space-all") || std.mem.eql(u8, t, "trim-both") || std.mem.eql(u8, t, "trim-all") || std.mem.eql(u8, t, "trim-start") || std.mem.eql(u8, t, "space-first")) {
                trim_v = t;
            } else if (!std.mem.eql(u8, t, "normal")) {
                auto_toks.push(t) catch {};
            }
        }
        const auto_v = if (auto_toks.items.len > 0) normalizeCssSpecifiedValue(nctx, "text-autospace", joinSlices(nctx.alloc, auto_toks.items, " ")) else "normal";
        if (std.mem.eql(u8, trim_v, "space-all") && std.mem.eql(u8, auto_v, "no-autospace")) return "none";
        if (std.mem.eql(u8, trim_v, "auto") && std.mem.eql(u8, auto_v, "auto")) return "auto";
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        if (!std.mem.eql(u8, trim_v, "normal")) out.push(trim_v) catch {};
        if (!std.mem.eql(u8, auto_v, "normal")) out.push(auto_v) catch {};
        return if (out.items.len > 0) joinSlices(nctx.alloc, out.items, " ") else "normal";
    }
    if (std.mem.eql(u8, key, "hanging-punctuation")) {
        return joinSlices(nctx.alloc, splitCssTokens(nctx.alloc, toLowerAlloc(nctx.alloc, s)), " ");
    }
    if (std.mem.eql(u8, key, "scrollbar-gutter")) {
        return normPairEq2(nctx.alloc, s, "stable both-edges");
    }
    if (std.mem.eql(u8, key, "line-clamp")) {
        const toks = splitCssTokens(nctx.alloc, s);
        if (toks.len == 1 && eqlIgnoreCase(toks[0], "none")) return "none";
        let has_legacy = false;
        let items = toks;
        if (toks.len > 0 && eqlIgnoreCase(toks[toks.len - 1], "-webkit-legacy")) {
            has_legacy = true;
            items = toks[0 .. toks.len - 1];
        }
        let count: []const u8 = "";
        let ellipsis: []const u8 = "";
        if (items.len == 1) {
            const iv0 = std.fmt.parseInt(i64, items[0], 10) catch 0;
            if (iv0 > 0 || isCalcMinMaxClampPrefix(items[0]) || eqlIgnoreCase(items[0], "auto")) count = items[0]
            else if (eqlIgnoreCase(items[0], "ellipsis")) count = "auto"
            else { count = "auto"; ellipsis = items[0]; }
        } else if (items.len == 2) {
            const iv0 = std.fmt.parseInt(i64, items[0], 10) catch 0;
            const iv1 = std.fmt.parseInt(i64, items[1], 10) catch 0;
            if (iv0 > 0 || isCalcMinMaxClampPrefix(items[0])) {
                count = items[0];
                ellipsis = if (eqlIgnoreCase(items[1], "ellipsis")) "" else items[1];
            } else if (iv1 > 0 || isCalcMinMaxClampPrefix(items[1])) {
                count = items[1];
                ellipsis = if (eqlIgnoreCase(items[0], "ellipsis")) "" else items[0];
            } else {
                count = "auto";
                ellipsis = if (eqlIgnoreCase(items[1], "ellipsis")) "" else items[1];
            }
        }
        let parts = ManagedVec<[]const u8>.init(nctx.alloc);
        if (count.len > 0) parts.push(count) catch {};
        if (ellipsis.len > 0) parts.push(ellipsis) catch {};
        if (has_legacy) parts.push("-webkit-legacy") catch {};
        return joinSlices(nctx.alloc, parts.items, " ");
    }
    if (std.mem.eql(u8, key, "max-lines")) {
        const toks_low = toLowerAlloc(nctx.alloc, s);
        const toks = splitCssTokens(nctx.alloc, toks_low);
        if (toks.len == 2 && std.mem.eql(u8, toks[0], "auto")) {
            return std.fmt.allocPrint(nctx.alloc, "{s} auto", .{ toks[1] }) catch s;
        }
        return joinSlices(nctx.alloc, toks, " ");
    }
    if (std.mem.eql(u8, key, "overflow-clip-margin")) {
        const toks = splitCssTokens(nctx.alloc, s);
        let box: []const u8 = "";
        let len_v: []const u8 = "";
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            const tl = toLowerAlloc(nctx.alloc, toks[ti]);
            if (std.mem.eql(u8, tl, "content-box")) box = "content-box"
            else if (std.mem.eql(u8, tl, "padding-box")) box = "padding-box"
            else if (std.mem.eql(u8, tl, "border-box")) box = "border-box"
            else len_v = toks[ti];
        }
        if (len_v.len > 0 && startsWithIgnoreCase(len_v, "calc(")) {
            len_v = canonicalizeCalcToken(nctx.alloc, len_v);
        }
        if (box.len == 0 || std.mem.eql(u8, box, "padding-box")) return if (len_v.len > 0) len_v else "0px";
        if (len_v.len == 0 || std.mem.eql(u8, len_v, "0px") || std.mem.eql(u8, len_v, "calc(0px)")) return box;
        return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ box, len_v }) catch box;
    }
    if (std.mem.eql(u8, key, "contain")) {
        const toks = splitCssTokens(nctx.alloc, s);
        if (toks.len == 1) {
            const t0 = toLowerAlloc(nctx.alloc, toks[0]);
            if (std.mem.eql(u8, t0, "none") || std.mem.eql(u8, t0, "strict") || std.mem.eql(u8, t0, "content")) return t0;
        }
        let has_size = false;
        let has_inline_size = false;
        let has_layout = false;
        let has_style = false;
        let has_paint = false;
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            const t = toLowerAlloc(nctx.alloc, toks[ti]);
            if (std.mem.eql(u8, t, "size")) has_size = true
            else if (std.mem.eql(u8, t, "inline-size")) has_inline_size = true
            else if (std.mem.eql(u8, t, "layout")) has_layout = true
            else if (std.mem.eql(u8, t, "style")) has_style = true
            else if (std.mem.eql(u8, t, "paint")) has_paint = true;
        }
        let parts = ManagedVec<[]const u8>.init(nctx.alloc);
        if (has_size) parts.push("size") catch {}
        else if (has_inline_size) parts.push("inline-size") catch {};
        if (has_layout) parts.push("layout") catch {};
        if (has_style) parts.push("style") catch {};
        if (has_paint) parts.push("paint") catch {};
        return if (parts.items.len > 0) joinSlices(nctx.alloc, parts.items, " ") else s;
    }
    if (std.mem.eql(u8, key, "contain-intrinsic-size")) {
        const cis_pair = parseContainIntrinsicSize(nctx.alloc, s) ?? return s;
        const c0 = cis_pair[0];
        const c1 = cis_pair[1];
        return if (std.mem.eql(u8, c0, c1)) c0 else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ c0, c1 }) catch c0);
    }
    if (std.mem.eql(u8, key, "contain-intrinsic-width") || std.mem.eql(u8, key, "contain-intrinsic-height") ||
        std.mem.eql(u8, key, "contain-intrinsic-inline-size") || std.mem.eql(u8, key, "contain-intrinsic-block-size")) {
        return parseSingleIntrinsic(nctx.alloc, splitCssTokens(nctx.alloc, s)) ?? s;
    }
    if (std.mem.eql(u8, key, "shape-image-threshold")) {
        const tl = toLowerAlloc(nctx.alloc, s);
        if (tl.len > 1 && tl[tl.len - 1] == '%') {
            if (num := parseFullNumber(tl[0 .. tl.len - 1])) {
                if (std.math.isFinite(num)) return formatFixedTrim(nctx.alloc, num / 100.0, 6);
            }
        }
        if (num := parseFullNumber(tl)) {
            return formatJsNumber(nctx.alloc, num);
        }
        return s;
    }
    if (std.mem.eql(u8, key, "shape-margin")) {
        if (std.mem.eql(u8, s, "0") || std.mem.eql(u8, s, "+0")) return "0px";
        if (isCalcMinMaxClampPrefix(s)) return canonicalizeCalcToken(nctx.alloc, s);
        return addLeadingZeroStr(nctx.alloc, if (s.len > 0 && s[0] == '+') s[1..] else s);
    }
    if (std.mem.eql(u8, key, "scroll-snap-type")) {
        const toks_low = toLowerAlloc(nctx.alloc, s);
        const toks = splitCssTokens(nctx.alloc, toks_low);
        if (toks.len == 1) { const t0 = toks[0]; return t0; }
        if (toks.len == 2) {
            if (std.mem.eql(u8, toks[1], "proximity")) { const t0 = toks[0]; return t0; }
            return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ toks[0], toks[1] }) catch s;
        }
        return s;
    }
    if (std.mem.eql(u8, key, "scroll-snap-align")) {
        const toks_low = toLowerAlloc(nctx.alloc, s);
        const toks = splitCssTokens(nctx.alloc, toks_low);
        if (toks.len == 1) { const t0 = toks[0]; return t0; }
        if (toks.len == 2) {
            if (std.mem.eql(u8, toks[0], toks[1])) { const t0 = toks[0]; return t0; }
            return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ toks[0], toks[1] }) catch s;
        }
        return s;
    }
    if (startsWithIgnoreCase(key, "scroll-margin") || startsWithIgnoreCase(key, "scroll-padding") ||
        std.mem.eql(u8, key, "inset-block-start") || std.mem.eql(u8, key, "inset-block-end") || std.mem.eql(u8, key, "inset-inline-start") || std.mem.eql(u8, key, "inset-inline-end") ||
        std.mem.eql(u8, key, "margin-block-start") || std.mem.eql(u8, key, "margin-block-end") || std.mem.eql(u8, key, "margin-inline-start") || std.mem.eql(u8, key, "margin-inline-end") ||
        std.mem.eql(u8, key, "padding-block-start") || std.mem.eql(u8, key, "padding-block-end") || std.mem.eql(u8, key, "padding-inline-start") || std.mem.eql(u8, key, "padding-inline-end") ||
        std.mem.eql(u8, key, "border-block-width") || std.mem.eql(u8, key, "border-inline-width") || std.mem.eql(u8, key, "border-block-start-width") || std.mem.eql(u8, key, "border-block-end-width") || std.mem.eql(u8, key, "border-inline-start-width") || std.mem.eql(u8, key, "border-inline-end-width")) {
        const raw_toks = splitCssTokens(nctx.alloc, s);
        let tok_list = ManagedVec<[]const u8>.init(nctx.alloc);
        let i: usize = 0;
        while (i < raw_toks.len) : (i += 1) tok_list.push(canonicalizeCalcToken(nctx.alloc, normZeroPx(raw_toks[i]))) catch {};
        return collapse4Join(nctx.alloc, tok_list.items);
    }
    if (std.mem.eql(u8, key, "border-block-style") || std.mem.eql(u8, key, "border-inline-style")) {
        const toks_low = toLowerAlloc(nctx.alloc, s);
        const toks = splitCssTokens(nctx.alloc, toks_low);
        return collapse4Join(nctx.alloc, toks);
    }
    if (std.mem.eql(u8, key, "border-block-color") || std.mem.eql(u8, key, "border-inline-color") ||
        std.mem.eql(u8, key, "border-block-start-color") || std.mem.eql(u8, key, "border-block-end-color") ||
        std.mem.eql(u8, key, "border-inline-start-color") || std.mem.eql(u8, key, "border-inline-end-color")) {
        const raw_toks = splitCssTokens(nctx.alloc, s);
        let tok_list = ManagedVec<[]const u8>.init(nctx.alloc);
        let i: usize = 0;
        while (i < raw_toks.len) : (i += 1) {
            const tk = raw_toks[i];
            const v = if (tk.len > 0 && tk[0] == '#') normalizeSingleColor(nctx, tk) else toLowerAlloc(nctx.alloc, tk);
            tok_list.push(v) catch {};
        }
        return collapse4Join(nctx.alloc, tok_list.items);
    }
    if (std.mem.eql(u8, key, "border-block") || std.mem.eql(u8, key, "border-block-start") || std.mem.eql(u8, key, "border-block-end") ||
        std.mem.eql(u8, key, "border-inline") || std.mem.eql(u8, key, "border-inline-start") || std.mem.eql(u8, key, "border-inline-end")) {
        const toks = splitCssTokens(nctx.alloc, s);
        let w: []const u8 = "";
        let st: []const u8 = "";
        let c: []const u8 = "";
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            const tl = toLowerAlloc(nctx.alloc, toks[ti]);
            if (st.len == 0 && (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "hidden") || std.mem.eql(u8, tl, "dotted") || std.mem.eql(u8, tl, "dashed") || std.mem.eql(u8, tl, "solid") || std.mem.eql(u8, tl, "double") || std.mem.eql(u8, tl, "groove") || std.mem.eql(u8, tl, "ridge") || std.mem.eql(u8, tl, "inset") || std.mem.eql(u8, tl, "outset"))) {
                st = tl;
            } else if (w.len == 0 && (std.mem.eql(u8, tl, "thin") || std.mem.eql(u8, tl, "medium") || std.mem.eql(u8, tl, "thick") || startsWithNumOrDot(tl) || isCalcMinMaxClampPrefix(tl))) {
                w = canonicalizeCalcToken(nctx.alloc, normZeroPx(toks[ti]));
            } else {
                c = if (toks[ti].len > 0 && toks[ti][0] == '#') normalizeSingleColor(nctx, toks[ti]) else tl;
            }
        }
        let items: [3][]const u8 = [w, st, c];
        return joinNonEmpty(nctx.alloc, items[0..], " ");
    }
    if (std.mem.eql(u8, key, "text-decoration-line")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && (std.mem.eql(u8, p[0], "none") || std.mem.eql(u8, p[0], "spelling-error") || std.mem.eql(u8, p[0], "grammar-error"))) return p[0];
        const order: [4][]const u8 = [ "underline", "overline", "line-through", "blink" ];
        return filterOrderedKeywords(nctx.alloc, p, order[0..]);
    }
    if (std.mem.eql(u8, key, "text-shadow")) {
        if (eqlIgnoreCase(s, "none")) return "none";
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const toks = splitCssTokens(nctx.alloc, layers[li]);
            let col: []const u8 = "";
            let items = ManagedVec<[]const u8>.init(nctx.alloc);
            let ti: usize = 0;
            while (ti < toks.len) : (ti += 1) {
                if (isZeroToken(toks[ti])) items.push("0px") catch {}
                else if (startsWithIgnoreCase(toks[ti], "calc(")) items.push(canonicalizeCalcToken(nctx.alloc, toks[ti])) catch {}
                else if (startsWithNumOrDot(toks[ti]) && toks[ti][0] != '#') items.push(toks[ti]) catch {}
                else col = toks[ti];
            }
            if (col.len > 0) {
                let with_col = ManagedVec<[]const u8>.init(nctx.alloc);
                with_col.push(col) catch {};
                for (it of items.items) with_col.push(it) catch {};
                out.push(joinSlices(nctx.alloc, with_col.items, " ")) catch {};
            } else {
                out.push(joinSlices(nctx.alloc, items.items, " ")) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "box-shadow")) {
        if (eqlIgnoreCase(s, "none")) return "none";
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const toks = splitCssTokens(nctx.alloc, layers[li]);
            let col: []const u8 = "";
            let is_inset = false;
            let lens = ManagedVec<[]const u8>.init(nctx.alloc);
            let ti: usize = 0;
            while (ti < toks.len) : (ti += 1) {
                const tl = toLowerAlloc(nctx.alloc, toks[ti]);
                if (std.mem.eql(u8, tl, "inset")) is_inset = true
                else if (isZeroToken(toks[ti])) lens.push("0px") catch {}
                else if (startsWithIgnoreCase(toks[ti], "calc(")) lens.push(canonicalizeCalcToken(nctx.alloc, toks[ti])) catch {}
                else if (startsWithNumOrDot(toks[ti]) && toks[ti][0] != '#') lens.push(toks[ti]) catch {}
                else col = if (tl[0] == '#' || startsWithIgnoreCase(tl, "rgb(") || startsWithIgnoreCase(tl, "rgba(")) normalizeSingleColor(nctx, toks[ti]) else tl;
            }
            let items = ManagedVec<[]const u8>.init(nctx.alloc);
            if (col.len > 0) items.push(col) catch {};
            for (l of lens.items) items.push(l) catch {};
            if (is_inset) items.push("inset") catch {};
            out.push(joinSlices(nctx.alloc, items.items, " ")) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "box-shadow-blur") || std.mem.eql(u8, key, "box-shadow-spread")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const t = trimCss(layers[li]);
            out.push(if (startsWithIgnoreCase(t, "calc(")) canonicalizeCalcToken(nctx.alloc, t) else t) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "box-shadow-color")) {
        return normBoxShadowColor(nctx, s);
    }
    if (std.mem.eql(u8, key, "box-shadow-offset")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (l of layers) {
            const toks = splitCssTokens(nctx.alloc, l);
            let lt = ManagedVec<[]const u8>.init(nctx.alloc);
            for (t of toks) lt.push(if (startsWithIgnoreCase(t, "calc(")) canonicalizeCalcToken(nctx.alloc, t) else t) catch {};
            out.push(joinSlices(nctx.alloc, lt.items, " ")) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "box-shadow-position")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (l of layers) out.push(toLowerAlloc(nctx.alloc, trimCss(l))) catch {};
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "border-clip")) {
        if (eqlIgnoreCase(s, "normal")) return "normal";
        const toks = splitCssTokens(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (t of toks) out.push(if (startsWithIgnoreCase(t, "calc(")) canonicalizeCalcToken(nctx.alloc, t) else toLowerAlloc(nctx.alloc, t)) catch {};
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "cursor")) {
        const items = splitTopLevelComma(nctx.alloc, s);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let idx: usize = 0;
        while (idx < items.len) : (idx += 1) {
            if (idx + 1 == items.len) {
                out.push(toLowerAlloc(nctx.alloc, trimCss(items[idx]))) catch {};
                continue;
            }
            const toks = splitCssTokens(nctx.alloc, items[idx]);
            if (toks.len == 1 || toks.len == 3) {
                let img_tok = toks[0];
                if (startsWithIgnoreCase(img_tok, "image-set(") || startsWithIgnoreCase(img_tok, "-webkit-image-set(")) {
                    if (ns := parseNormalizeImageSet(nctx, img_tok)) img_tok = ns;
                } else if (startsWithIgnoreCase(img_tok, "light-dark(") && img_tok.len > 12 && img_tok[img_tok.len - 1] == ')') {
                    const ld_parts = splitTopLevelComma(nctx.alloc, trimCss(img_tok[11 .. img_tok.len - 1]));
                    if (ld_parts.len == 2) {
                        let p0 = trimCss(ld_parts[0]);
                        let p1 = trimCss(ld_parts[1]);
                        if (startsWithIgnoreCase(p0, "image-set(") || startsWithIgnoreCase(p0, "-webkit-image-set(")) {
                            if (ns0 := parseNormalizeImageSet(nctx, p0)) p0 = ns0;
                        }
                        if (startsWithIgnoreCase(p1, "image-set(") || startsWithIgnoreCase(p1, "-webkit-image-set(")) {
                            if (ns1 := parseNormalizeImageSet(nctx, p1)) p1 = ns1;
                        }
                        img_tok = std.fmt.allocPrint(nctx.alloc, "light-dark({s}, {s})", .{ p0, p1 }) catch img_tok;
                    }
                }
                if (toks.len == 1) out.push(img_tok) catch {}
                else {
                    let t1 = toks[1];
                    let t2 = toks[2];
                    if (startsWithIgnoreCase(t1, "calc(") && t1[t1.len - 1] == ')') {
                        if (v := evalSimpleArith(nctx.alloc, trimCss(t1[5 .. t1.len - 1]))) {
                            if (std.math.isFinite(v)) t1 = std.fmt.allocPrint(nctx.alloc, "calc({s})", .{ formatFixedTrim(nctx.alloc, v, 6) }) catch t1;
                        }
                    }
                    if (startsWithIgnoreCase(t2, "calc(") && t2[t2.len - 1] == ')') {
                        if (v := evalSimpleArith(nctx.alloc, trimCss(t2[5 .. t2.len - 1]))) {
                            if (std.math.isFinite(v)) t2 = std.fmt.allocPrint(nctx.alloc, "calc({s})", .{ formatFixedTrim(nctx.alloc, v, 6) }) catch t2;
                        }
                    }
                    out.push(std.fmt.allocPrint(nctx.alloc, "{s} {s} {s}", .{ img_tok, t1, t2 }) catch items[idx]) catch {};
                }
            } else {
                out.push(items[idx]) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "list-style-image") || std.mem.eql(u8, key, "background-image") ||
        std.mem.eql(u8, key, "border-image-source") || std.mem.eql(u8, key, "mask-image") || std.mem.eql(u8, key, "mask-border-source")) {
        let open_cnt: i32 = 0;
        let close_cnt: i32 = 0;
        for (ch of s) {
            if (ch == '(') open_cnt += 1
            else if (ch == ')') close_cnt += 1;
        }
        let res = s;
        if (open_cnt > close_cnt) {
            let buf = OwnedBytes.init(nctx.alloc);
            buf.appendSlice(s) catch {};
            let k: i32 = 0;
            while (k < open_cnt - close_cnt) : (k += 1) buf.appendByte(')') catch {};
            res = buf.toOwnedSlice() catch "";
        }
        const layers = splitTopLevelComma(nctx.alloc, res);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const lt = trimCss(layers[li]);
            if (startsWithIgnoreCase(lt, "image-set(") || startsWithIgnoreCase(lt, "-webkit-image-set(")) {
                if (ns := parseNormalizeImageSet(nctx, lt)) { out.push(ns) catch {}; continue; }
            }
            if (startsWithIgnoreCase(lt, "url(") && lt[lt.len - 1] == ')') {
                let u_in = trimCss(lt[4 .. lt.len - 1]);
                if (u_in.len >= 2 && ((u_in[0] == '"' && u_in[u_in.len - 1] == '"') || (u_in[0] == '\'' && u_in[u_in.len - 1] == '\''))) {
                    u_in = trimCss(u_in[1 .. u_in.len - 1]);
                }
                out.push(std.fmt.allocPrint(nctx.alloc, "url(\"{s}\")", .{ u_in }) catch lt) catch {};
                continue;
            }
            if (startsWithIgnoreCase(lt, "cross-fade(") && lt[lt.len - 1] == ')') {
                const cf_items = splitTopLevelComma(nctx.alloc, lt[11 .. lt.len - 1]);
                let cf_out = ManagedVec<[]const u8>.init(nctx.alloc);
                for (it of cf_items) {
                    const ct = splitCssTokens(nctx.alloc, trimCss(it));
                    if (ct.len == 2 && (endsWithIgnoreCase(ct[0], "%") || (isCalcMinMaxClampPrefix(ct[0]) && indexOfChar(ct[0], '%') != null))) {
                        cf_out.push(std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ ct[1], ct[0] }) catch it) catch {};
                    } else {
                        cf_out.push(joinSlices(nctx.alloc, ct, " ")) catch {};
                    }
                }
                out.push(std.fmt.allocPrint(nctx.alloc, "cross-fade({s})", .{ joinSlices(nctx.alloc, cf_out.items, ", ") }) catch lt) catch {};
                continue;
            }
            if ((std.mem.eql(u8, key, "list-style-image") || std.mem.eql(u8, key, "background-image") || std.mem.eql(u8, key, "mask-image")) &&
                (startsWithIgnoreCase(lt, "linear-gradient(") || startsWithIgnoreCase(lt, "radial-gradient(") ||
                 startsWithIgnoreCase(lt, "conic-gradient(") || startsWithIgnoreCase(lt, "repeating-linear-gradient(") ||
                 startsWithIgnoreCase(lt, "repeating-radial-gradient(") || startsWithIgnoreCase(lt, "repeating-conic-gradient("))) {
                out.push(normalizeGradientFn(nctx, lt)) catch {};
                continue;
            }
            const lt_out: []const u8 = lt;
            out.push(lt_out) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "list-style-type")) {
        if (startsWithIgnoreCase(s, "symbols(")) {
            const body = trimCss(s[8..]);
            if (startsWithIgnoreCase(body, "symbolic") && body.len > 8 && isCssWs(body[8])) {
                return std.fmt.allocPrint(nctx.alloc, "symbols({s}", .{ trimCss(body[8..]) }) catch s;
            }
        }
        return s;
    }
    if (std.mem.eql(u8, key, "counter-reset") || std.mem.eql(u8, key, "counter-increment") || std.mem.eql(u8, key, "counter-set")) {
        const p = splitCssTokens(nctx.alloc, s);
        if (p.len == 1 && eqlIgnoreCase(p[0], "none")) return "none";
        const def_val = if (std.mem.eql(u8, key, "counter-increment")) "1" else "0";
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let i: usize = 0;
        while (i < p.len) {
            out.push(p[i]) catch {};
            const is_rev = startsWithIgnoreCase(p[i], "reversed(");
            if (i + 1 < p.len) {
                const next_t = p[i + 1];
                if (iv := std.fmt.parseInt(i64, next_t, 10) catch null) {
                    out.push(std.fmt.allocPrint(nctx.alloc, "{d}", .{ iv }) catch next_t) catch {};
                    i += 2;
                    continue;
                }
                if (isCalcMinMaxClampPrefix(next_t) || startsWithIgnoreCase(next_t, "sign(")) {
                    out.push(next_t) catch {};
                    i += 2;
                    continue;
                }
            }
            if (!is_rev) out.push(def_val) catch {};
            i += 1;
        }
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "grid-row-start") || std.mem.eql(u8, key, "grid-row-end") ||
        std.mem.eql(u8, key, "grid-column-start") || std.mem.eql(u8, key, "grid-column-end")) {
        if (gl := parseGridLine(nctx.alloc, s)) return gl.canon;
    }
    return s;
}

// ============================================================================
// Shorthand Longhands Tables
// ============================================================================

