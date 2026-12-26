// src/js/impl/cssom_norm/color_shape.cp
// Display, Color4/5, Gradients, Positions, and Basic Shapes CSSOM specified normalization.
// Integrates cap:css color4.cp (`CssColor4`), shapes.cp (`normalizeBasicShape`),
// and mathAstCore.cp (`parseCssMathAst`).

import { OwnedBytes, ManagedVec } from "cap:col";
import { CssColor4, normalizeBasicShape, parseCssMathAst } from "cap:css";

import {
    EMPTY_STR_LIST,
    NormCtx,
    isCssWs,
    isHexDigit,
    trimCss,
    toLowerAlloc,
    eqlIgnoreCase,
    startsWithIgnoreCase,
    endsWithIgnoreCase,
    containsIgnoreCase,
    indexOfChar,
    indexOfStrIgnoreCase,
    isAlphaAscii,
    isZeroToken,
    isPureAlphaHyphen,
    hasWordPrefixCI,
    dupeStr,
    callGlobalStr1,
    joinSlices,
    joinNonEmpty,
    splitCssTokens,
    splitTopLevelComma,
    splitTopLevelSlash,
    collapse4Join,
    ParsedNum,
    parseNumberPrefix,
    parseFullNumber,
    formatJsNumber,
    formatFixedTrim,
    addLeadingZeroStr,
    findClosingParen,
    isCalcLikePrefix,
    isCalcMinMaxClampPrefix,
} from "./common.cp";

import { canonicalizeCalcToken } from "./math.cp";

// ============================================================================
// Display Canonicalization
// ============================================================================

fn isDisplaySingle(t: []const u8): bool {
    const kws: [33][]const u8 = [
        "none", "contents", "inline-block", "inline-table", "inline-flex", "inline-grid",
        "table-row-group", "table-header-group", "table-footer-group", "table-row",
        "table-cell", "table-column-group", "table-column", "table-caption",
        "ruby-base", "ruby-text", "ruby-base-container", "ruby-text-container",
        "math", "inline", "block", "run-in", "flow", "flow-root", "table", "flex",
        "grid", "grid-lanes", "inline-grid-lanes", "ruby", "list-item",
        "-webkit-box", "-webkit-inline-box",
    ];
    for (kw of kws) if (std.mem.eql(u8, t, kw)) return true;
    return false;
}

fn isDisplayOutside(t: []const u8): bool {
    return std.mem.eql(u8, t, "block") || std.mem.eql(u8, t, "inline") || std.mem.eql(u8, t, "run-in");
}

fn isDisplayInside(t: []const u8): bool {
    return std.mem.eql(u8, t, "flow") || std.mem.eql(u8, t, "flow-root") ||
        std.mem.eql(u8, t, "table") || std.mem.eql(u8, t, "flex") ||
        std.mem.eql(u8, t, "grid") || std.mem.eql(u8, t, "grid-lanes") ||
        std.mem.eql(u8, t, "ruby") || std.mem.eql(u8, t, "math");
}

pub fn canonicalizeDisplayValue(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const low = toLowerAlloc(alloc, trimCss(raw));
    const toks = splitCssTokens(alloc, low);
    if (toks.len == 0) return "";
    if (toks.len == 1) {
        const t = toks[0];
        if (std.mem.eql(u8, t, "-webkit-flex")) return "flex";
        if (std.mem.eql(u8, t, "-webkit-inline-flex")) return "inline-flex";
        if (!isDisplaySingle(t)) return "";
        return if (std.mem.eql(u8, t, "flow")) "block" else t;
    }
    let outer: ([]const u8)? = null;
    let inner: ([]const u8)? = null;
    let list_item = false;
    for (t of toks) {
        if (isDisplayOutside(t)) {
            if (outer != null) return "";
            outer = t;
        } else if (isDisplayInside(t)) {
            if (inner != null) return "";
            inner = t;
        } else if (std.mem.eql(u8, t, "list-item")) {
            if (list_item) return "";
            list_item = true;
        } else {
            return "";
        }
    }
    if (list_item && inner != null && !std.mem.eql(u8, inner.?, "flow") && !std.mem.eql(u8, inner.?, "flow-root")) {
        return "";
    }
    const out_kw = outer ?? (if (inner != null && std.mem.eql(u8, inner.?, "ruby") && !list_item) "inline" else "block");
    const in_kw = inner ?? "flow";
    if (std.mem.eql(u8, out_kw, "block")) {
        if (std.mem.eql(u8, in_kw, "flow")) return if (list_item) "list-item" else "block";
        if (std.mem.eql(u8, in_kw, "flow-root")) return if (list_item) "flow-root list-item" else "flow-root";
        if (std.mem.eql(u8, in_kw, "ruby")) return "block ruby";
        if (std.mem.eql(u8, in_kw, "math")) return "block math";
        return in_kw;
    }
    if (std.mem.eql(u8, out_kw, "inline")) {
        if (list_item) return if (std.mem.eql(u8, in_kw, "flow-root")) "inline flow-root list-item" else "inline list-item";
        if (std.mem.eql(u8, in_kw, "flow")) return "inline";
        if (std.mem.eql(u8, in_kw, "flow-root")) return "inline-block";
        if (std.mem.eql(u8, in_kw, "ruby")) return "ruby";
        if (std.mem.eql(u8, in_kw, "math")) return "inline math";
        if (std.mem.eql(u8, in_kw, "grid-lanes")) return "inline grid-lanes";
        return std.fmt.allocPrint(alloc, "inline-{s}", .{ in_kw }) catch in_kw;
    }
    if (list_item) return if (std.mem.eql(u8, in_kw, "flow-root")) "run-in flow-root list-item" else "run-in list-item";
    return if (std.mem.eql(u8, in_kw, "flow")) "run-in" else (std.fmt.allocPrint(alloc, "run-in {s}", .{ in_kw }) catch in_kw);
}

// ============================================================================
// Color Channel Expressions & CSS Color 4/5 Normalization (cap:css color4.cp)
// ============================================================================

fn clamp255(x: f64): u8 {
    if (std.math.isNan(x)) return 0;
    if (std.math.isInf(x)) return if (x < 0.0) 0 else 255;
    const r = @round(x);
    if (r <= 0.0) return 0;
    if (r >= 255.0) return 255;
    return @as(u8, @intFromFloat(r));
}

fn fmtRgbAlloc(alloc: std.mem.Allocator, r: f64, g: f64, b: f64, a_opt: f64?): []const u8 {
    const rr = clamp255(r);
    const gg = clamp255(g);
    const bb = clamp255(b);
    if (a_opt == null || a_opt.? >= 1.0) {
        return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ rr, gg, bb }) catch "";
    }
    const a_raw = a_opt.?;
    const aa = if (std.math.isNan(a_raw) || a_raw <= 0.0) 0.0 else if (a_raw >= 1.0) 1.0 else a_raw;
    return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {s})", .{ rr, gg, bb, formatFixedTrim(alloc, aa, 6) }) catch "";
}

/// Evaluates a color channel `calc(...)` expression via `cap:css` `parseCssMathAst`
/// (with lightweight `/ 0` -> `Infinity`/`NaN` handling for WPT calc-infinity-nan tests).
fn evalColorCalcAst(alloc: std.mem.Allocator, tok: []const u8, preserve_nan: bool): []const u8 {
    const t = toLowerAlloc(alloc, trimCss(tok));
    if (!startsWithIgnoreCase(t, "calc(") || t.len < 6 || t[t.len - 1] != ')') return t;
    const inner = trimCss(t[5 .. t.len - 1]);
    if (ast := parseCssMathAst(alloc, inner) catch null) {
        if (term := ast.getSingleTerm()) {
            const u = term.unit.asStr();
            if (std.math.isNan(term.value)) {
                return if (preserve_nan)
                    (std.fmt.allocPrint(alloc, "NaN{s}", .{ u }) catch t)
                else
                    (std.fmt.allocPrint(alloc, "0{s}", .{ u }) catch t);
            }
            return std.fmt.allocPrint(alloc, "{s}{s}", .{ formatJsNumber(alloc, term.value), u }) catch t;
        }
    }
    // Lightweight fallback for `calc(N / 0)` where parseCssMathAst raises DivisionByZero.
    if (sl := indexOfChar(inner, '/')) {
        const lhs_s = trimCss(inner[0..sl]);
        const rhs_s = trimCss(inner[sl + 1 ..]);
        if (rv := parseFullNumber(rhs_s)) {
            if (rv == 0.0) {
                if (pn := parseNumberPrefix(lhs_s)) {
                    const u = trimCss(lhs_s[pn.end..]);
                    const q = pn.val / rv;
                    if (std.math.isNan(q)) {
                        return if (preserve_nan)
                            (std.fmt.allocPrint(alloc, "NaN{s}", .{ u }) catch t)
                        else
                            (std.fmt.allocPrint(alloc, "0{s}", .{ u }) catch t);
                    }
                    return std.fmt.allocPrint(alloc, "{s}{s}", .{ formatJsNumber(alloc, q), u }) catch t;
                }
            }
        }
    }
    return t;
}

fn evalColorExpr(alloc: std.mem.Allocator, tok: []const u8): []const u8 {
    return evalColorCalcAst(alloc, tok, false);
}

fn evalColorExprPreserveNan(alloc: std.mem.Allocator, tok: []const u8): []const u8 {
    return evalColorCalcAst(alloc, tok, true);
}

fn parseEvalColorNumPrefix(s: []const u8): ParsedNum? {
    if (s.len >= 9 && eqlIgnoreCase(s[0..9], "-infinity")) {
        return ParsedNum{ val: -std.math.inf(f64), end: 9 };
    }
    if (s.len >= 9 && eqlIgnoreCase(s[0..9], "+infinity")) {
        return ParsedNum{ val: std.math.inf(f64), end: 9 };
    }
    if (s.len >= 8 && eqlIgnoreCase(s[0..8], "infinity")) {
        return ParsedNum{ val: std.math.inf(f64), end: 8 };
    }
    return parseNumberPrefix(s);
}

fn parseEvalColorAlpha(a_str: []const u8): f64 {
    if (a_str.len == 0) return 1.0;
    if (eqlIgnoreCase(a_str, "infinity") || eqlIgnoreCase(a_str, "+infinity") ||
        eqlIgnoreCase(a_str, "infinity%") || eqlIgnoreCase(a_str, "+infinity%")) {
        return std.math.inf(f64);
    }
    if (eqlIgnoreCase(a_str, "-infinity") || eqlIgnoreCase(a_str, "-infinity%")) {
        return -std.math.inf(f64);
    }
    return parseColorAlpha(a_str);
}

fn parseColorAlpha(a_str: []const u8): f64 {
    if (a_str.len == 0) return 1.0;
    if (endsWithIgnoreCase(a_str, "%")) {
        const nv = parseFullNumber(a_str[0 .. a_str.len - 1]) ?? return std.math.nan(f64);
        return nv / 100.0;
    }
    return parseFullNumber(a_str) ?? std.math.nan(f64);
}

fn parseColorChannel255(t: []const u8): f64 {
    if (eqlIgnoreCase(t, "infinity") || eqlIgnoreCase(t, "+infinity") ||
        eqlIgnoreCase(t, "infinity%") || eqlIgnoreCase(t, "+infinity%")) {
        return std.math.inf(f64);
    }
    if (eqlIgnoreCase(t, "-infinity") || eqlIgnoreCase(t, "-infinity%")) {
        return -std.math.inf(f64);
    }
    if (endsWithIgnoreCase(t, "%")) {
        const nv = parseFullNumber(t[0 .. t.len - 1]) ?? return std.math.nan(f64);
        return (nv / 100.0) * 255.0;
    }
    return parseFullNumber(t) ?? std.math.nan(f64);
}

fn stripCssCommentsAndUnescapeNormAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const trimmed = trimCss(raw);
    if (std.mem.indexOf(u8, trimmed, "/*") == null && std.mem.indexOfScalar(u8, trimmed, '\\') == null) {
        return null;
    }
    let no_comments = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < trimmed.len) {
        if (trimmed[i] == '/' && i + 1 < trimmed.len && trimmed[i + 1] == '*') {
            if (end_rel := std.mem.indexOf(u8, trimmed[i + 2 ..], "*/")) {
                no_comments.appendByte(' ') catch return null;
                i = i + 2 + end_rel + 2;
                continue;
            }
        }
        no_comments.appendByte(trimmed[i]) catch return null;
        i += 1;
    }
    const clean = trimCss(no_comments.items);
    if (std.mem.indexOfScalar(u8, clean, '\\') == null) {
        let ob = OwnedBytes.fromSlice(alloc, clean) catch return null;
        return ob.toOwnedSlice() catch null;
    }
    let out = OwnedBytes.init(alloc);
    let j: usize = 0;
    while (j < clean.len) {
        if (clean[j] == '\\' && j + 1 < clean.len) {
            j += 1;
            if (isHexDigit(clean[j])) {
                let cp: u32 = 0;
                let count: usize = 0;
                while (j < clean.len && count < 6 && isHexDigit(clean[j])) : (j += 1) {
                    const d: u32 = if (clean[j] >= '0' && clean[j] <= '9') (clean[j] - '0')
                        else if (clean[j] >= 'a' && clean[j] <= 'f') (clean[j] - 'a' + 10)
                        else (clean[j] - 'A' + 10);
                    cp = cp * 16 + d;
                    count += 1;
                }
                if (j < clean.len && isCssWs(clean[j])) j += 1;
                if (cp > 0 && cp <= 0x10FFFF) {
                    let utf8_buf: [4]u8 = undefined;
                    const n = std.unicode.utf8Encode(@intCast(cp), &utf8_buf) catch 0;
                    if (n > 0) out.appendSlice(utf8_buf[0..n]) catch return null
                    else out.appendSlice("\xEF\xBF\xBD") catch return null;
                } else {
                    out.appendSlice("\xEF\xBF\xBD") catch return null;
                }
            } else {
                out.appendByte(clean[j]) catch return null;
                j += 1;
            }
        } else {
            out.appendByte(clean[j]) catch return null;
            j += 1;
        }
    }
    return out.toOwnedSlice() catch null;
}

fn fmtRgbModernCh(alloc: std.mem.Allocator, ev: []const u8): []const u8 {
    if (eqlIgnoreCase(ev, "none")) return "none";
    if (startsWithIgnoreCase(ev, "calc(")) return normCanonRelCalc(alloc, ev);
    const v = parseColorChannel255(ev);
    if (!std.math.isNan(v)) {
        const clamped = @max(0.0, @min(255.0, v));
        const rounded: i64 = @intFromFloat(@round(clamped));
        return std.fmt.allocPrint(alloc, "{d}", .{ rounded }) catch ev;
    }
    return ev;
}

fn isCanonSrgbNone8(s: []const u8): bool {
    if (!std.mem.startsWith(u8, s, "color(srgb ") || s[s.len - 1] != ')' ||
        std.mem.indexOf(u8, s, "none") == null ||
        std.mem.indexOfScalar(u8, s, '%') != null ||
        std.mem.indexOf(u8, s, "calc(") != null ||
        std.mem.indexOf(u8, s, "var(") != null ||
        std.mem.indexOf(u8, s, "currentcolor") != null) {
        return false;
    }
    let ci: usize = 11;
    while (ci < s.len - 1) : (ci += 1) {
        if (s[ci] == '.') {
            let cj = ci + 1;
            while (cj < s.len - 1 && s[cj] >= '0' && s[cj] <= '9') : (cj += 1) {}
            const frac_len = cj - (ci + 1);
            if ((frac_len == 7 || frac_len == 8) && s[cj - 1] != '0') return true;
            ci = cj;
        }
    }
    return false;
}

fn normColorChannelTok(alloc: std.mem.Allocator, tok: []const u8): []const u8 {
    if (startsWithIgnoreCase(tok, "calc(")) {
        const ev = evalColorExprPreserveNan(alloc, tok);
        if (!startsWithIgnoreCase(ev, "calc(")) {
            if (std.mem.eql(u8, ev, "Infinity")) return "calc(infinity)";
            if (std.mem.eql(u8, ev, "-Infinity")) return "calc(-infinity)";
            return std.fmt.allocPrint(alloc, "calc({s})", .{ ev }) catch tok;
        }
        return canonicalizeCalcToken(alloc, ev);
    }
    if (tok.len >= 2 && tok[tok.len - 1] == '%') {
        if (nv := parseFullNumber(tok[0 .. tok.len - 1])) {
            return formatFixedTrim(alloc, nv / 100.0, 6);
        }
    }
    return toLowerAlloc(alloc, tok);
}

fn stripHslHwbPctForNone(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const s = trimCss(raw);
    if (s.len < 6 || s[s.len - 1] != ')') return raw;
    if (!startsWithIgnoreCase(s, "hsl(") && !startsWithIgnoreCase(s, "hwb(")) return raw;
    const open = indexOfChar(s, '(') ?? return raw;
    const body = trimCss(s[open + 1 .. s.len - 1]);
    const slash = splitTopLevelSlash(alloc, body);
    if (slash.len > 2 || indexOfChar(slash[0], ',') != null) return raw;
    const ch = splitCssTokens(alloc, slash[0]);
    if (ch.len != 3) return raw;
    const c1 = if (ch[1].len >= 2 && ch[1][ch[1].len - 1] == '%') ch[1][0 .. ch[1].len - 1] else ch[1];
    const c2 = if (ch[2].len >= 2 && ch[2][ch[2].len - 1] == '%') ch[2][0 .. ch[2].len - 1] else ch[2];
    const fn_name = toLowerAlloc(alloc, s[0..open]);
    if (slash.len == 2) {
        return std.fmt.allocPrint(alloc, "{s}({s} {s} {s} / {s})", .{ fn_name, ch[0], c1, c2, trimCss(slash[1]) }) catch raw;
    }
    return std.fmt.allocPrint(alloc, "{s}({s} {s} {s})", .{ fn_name, ch[0], c1, c2 }) catch raw;
}

fn callNormHslHwb(nctx: NormCtx, s: []const u8, has_none: bool): ([]const u8)? {
    const raw_res = callGlobalStr1(nctx, "__capsurf_normalizeSingleColor", s) ?? return null;
    if (has_none && indexOfStrIgnoreCase(raw_res, "calc(") == null) {
        return dupeStr(nctx.alloc, stripHslHwbPctForNone(nctx.alloc, raw_res));
    }
    return dupeStr(nctx.alloc, raw_res);
}

fn callNormLabColor(nctx: NormCtx, s: []const u8): ([]const u8)? {
    const raw_res = callGlobalStr1(nctx, "__capsurf_normalizeCssColor", s) ?? return null;
    if (indexOfStrIgnoreCase(s, "calc(") != null) {
        const open_s = indexOfChar(s, '(') ?? return dupeStr(nctx.alloc, raw_res);
        const slash_s = splitTopLevelSlash(nctx.alloc, trimCss(s[open_s + 1 .. s.len - 1]));
        if (slash_s.len == 2) {
            const orig_a = trimCss(slash_s[1]);
            if (startsWithIgnoreCase(orig_a, "calc(") && raw_res.len > 2 && raw_res[raw_res.len - 1] == ')') {
                if (open_n := indexOfChar(raw_res, '(')) {
                    const slash_n = splitTopLevelSlash(nctx.alloc, trimCss(raw_res[open_n + 1 .. raw_res.len - 1]));
                    if (slash_n.len == 2 && !startsWithIgnoreCase(trimCss(slash_n[1]), "calc(")) {
                        const fn_n = raw_res[0..open_n];
                        const a_tok = normLabChannelTok(nctx.alloc, orig_a);
                        return std.fmt.allocPrint(nctx.alloc, "{s}({s} / {s})", .{ fn_n, trimCss(slash_n[0]), a_tok }) catch null;
                    }
                }
            }
        }
    }
    return dupeStr(nctx.alloc, raw_res);
}

fn normLabChannelTok(alloc: std.mem.Allocator, tok: []const u8): []const u8 {
    if (startsWithIgnoreCase(tok, "calc(")) {
        const ev = evalColorExpr(alloc, tok);
        if (!startsWithIgnoreCase(ev, "calc(")) {
            if (std.mem.eql(u8, ev, "Infinity")) return "calc(infinity)";
            if (std.mem.eql(u8, ev, "-Infinity")) return "calc(-infinity)";
            return std.fmt.allocPrint(alloc, "calc({s})", .{ ev }) catch tok;
        }
        return canonicalizeCalcToken(alloc, ev);
    }
    return toLowerAlloc(alloc, tok);
}

/// Normalizes a single CSS color token, delegating hex, rgb/rgba, hsl/hsla, hwb,
/// lab/oklab/lch/oklch, and color() parsing/serialization to `cap:css` `CssColor4`.
pub fn normalizeSingleColor(nctx: NormCtx, val: []const u8): []const u8 {
    if (val.len == 0) return val;
    const clean_val = stripCssCommentsAndUnescapeNormAlloc(nctx.alloc, val) ?? trimCss(val);
    const s = toLowerAlloc(nctx.alloc, clean_val);
    if (startsWithIgnoreCase(s, "alpha(") || (indexOfStrIgnoreCase(s, "from ") != null && indexOfStrIgnoreCase(s, "currentcolor") != null)) {
        if (nc := callGlobalStr1(nctx, "__capsurf_normalizeSingleColor", s)) return nc;
    }
    if (named := callGlobalStr1(nctx, "__capsurf_named_color_rgb", s)) return named;
    if (isCanonSrgbNone8(s)) return dupeStr(nctx.alloc, s);

    const has_from = hasWordPrefixCI(s, "from ");
    const has_none = hasWordPrefixCI(s, "none");
    const has_calc = indexOfStrIgnoreCase(s, "calc(") != null;
    const is_rgb = (startsWithIgnoreCase(s, "rgb(") || startsWithIgnoreCase(s, "rgba(")) && s[s.len - 1] == ')';
    const is_hsl = (startsWithIgnoreCase(s, "hsl(") || startsWithIgnoreCase(s, "hsla(")) && s[s.len - 1] == ')';
    const is_hwb = startsWithIgnoreCase(s, "hwb(") && s[s.len - 1] == ')';
    const is_legacy_fn = is_rgb || is_hsl || is_hwb;

    // Fast native path via `cap:css` `CssColor4.parse` + `serializeSpecified`:
    // Handles #hex (3/4/6/8), rgb/rgba, hsl/hsla, hwb (no `none`/`calc`), and lab/oklab/lch/oklch/color (no `calc`).
    const can_use_color4 = !has_from && !has_calc &&
        !startsWithIgnoreCase(s, "color-mix(") &&
        !startsWithIgnoreCase(s, "light-dark(") &&
        !(is_legacy_fn && has_none);
    if (can_use_color4) {
        if (c4 := CssColor4.parse(s) catch null) {
            if (c4.space != .System && c4.space != .CurrentColor) {
                if (ser := c4.serializeSpecified(nctx.alloc) catch null) {
                    return dupeStr(nctx.alloc, ser.asSlice());
                }
            }
        }
    }

    // Special CSSOM specified-value paths for `none` / `calc()` inside color functions.
    const is_rgb_none = is_rgb && has_none;
    const is_color_calc = startsWithIgnoreCase(s, "color(") && has_calc;
    if (!is_rgb_none && !is_color_calc) {
        if (native_col := callGlobalStr1(nctx, "__capsurf_parse_color_css4", s)) return native_col;
    }

    if (is_legacy_fn && !has_from) {
        const open = indexOfChar(s, '(').?;
        const body = trimCss(s[open + 1 .. s.len - 1]);
        if (indexOfStrIgnoreCase(body, "from ") == null) {
            const slash = splitTopLevelSlash(nctx.alloc, body);
            const is_comma = indexOfChar(slash[0], ',') != null;
            const ch_parts = if (is_comma) splitTopLevelComma(nctx.alloc, slash[0]) else splitCssTokens(nctx.alloc, slash[0]);
            if (ch_parts.len == 3 || (ch_parts.len == 4 && slash.len == 1)) {
                const ev0 = evalColorExpr(nctx.alloc, ch_parts[0]);
                const ev1 = evalColorExpr(nctx.alloc, ch_parts[1]);
                const ev2 = evalColorExpr(nctx.alloc, ch_parts[2]);
                const raw_a = if (slash.len == 2) slash[1] else if (ch_parts.len == 4) ch_parts[3] else "";
                const ev_a = if (raw_a.len > 0) evalColorExpr(nctx.alloc, raw_a) else "";
                if (is_rgb) {
                    const allow_none = !is_comma && ch_parts.len == 3;
                    const has_none_ch = allow_none && (eqlIgnoreCase(ev0, "none") || eqlIgnoreCase(ev1, "none") || eqlIgnoreCase(ev2, "none") || (ev_a.len > 0 && eqlIgnoreCase(ev_a, "none")));
                    const has_calc_ch = startsWithIgnoreCase(ev0, "calc(") || startsWithIgnoreCase(ev1, "calc(") || startsWithIgnoreCase(ev2, "calc(") || startsWithIgnoreCase(ev_a, "calc(");
                    if (has_none_ch || has_calc_ch) {
                        const c0 = fmtRgbModernCh(nctx.alloc, ev0);
                        const c1 = fmtRgbModernCh(nctx.alloc, ev1);
                        const c2 = fmtRgbModernCh(nctx.alloc, ev2);
                        let a_out: []const u8 = "";
                        if (ev_a.len > 0) {
                            if (eqlIgnoreCase(ev_a, "none")) {
                                a_out = " / none";
                            } else if (startsWithIgnoreCase(ev_a, "calc(")) {
                                a_out = std.fmt.allocPrint(nctx.alloc, " / {s}", .{ normCanonRelCalc(nctx.alloc, ev_a) }) catch "";
                            } else {
                                const av = parseEvalColorAlpha(ev_a);
                                if (!std.math.isNan(av)) {
                                    const ac = @max(0.0, @min(1.0, av));
                                    if (ac < 1.0) a_out = std.fmt.allocPrint(nctx.alloc, " / {s}", .{ formatFixedTrim(nctx.alloc, ac, 6) }) catch "";
                                }
                            }
                        }
                        return std.fmt.allocPrint(nctx.alloc, "rgb({s} {s} {s}{s})", .{ c0, c1, c2, a_out }) catch val;
                    }
                    const r = parseColorChannel255(ev0);
                    const g = parseColorChannel255(ev1);
                    const b = parseColorChannel255(ev2);
                    const a = parseEvalColorAlpha(ev_a);
                    if (!std.math.isNan(r) && !std.math.isNan(g) && !std.math.isNan(b) && !std.math.isNan(a)) {
                        return fmtRgbAlloc(nctx.alloc, r, g, b, a);
                    }
                } else if (is_hwb) {
                    if (!is_comma && ch_parts.len == 3 && !startsWithIgnoreCase(ev0, "calc(") && !startsWithIgnoreCase(ev1, "calc(") && !startsWithIgnoreCase(ev2, "calc(") && !startsWithIgnoreCase(ev_a, "calc(") && !hasWordPrefixCI(body, "none")) {
                        if (hn := parseEvalColorNumPrefix(ev0)) {
                            let h = hn.val;
                            const hu = ev0[hn.end..];
                            if (eqlIgnoreCase(hu, "rad")) h = h * 180.0 / std.math.pi
                            else if (eqlIgnoreCase(hu, "grad")) h = h * 0.9
                            else if (eqlIgnoreCase(hu, "turn")) h = h * 360.0;
                            if (std.math.isFinite(h)) h = @mod(@mod(h, 360.0) + 360.0, 360.0) else h = 0.0;
                            const w_p = parseNumberPrefix(ev1);
                            const b_p = parseNumberPrefix(ev2);
                            if (w_p != null && b_p != null) {
                                const w = @max(0.0, w_p.?.val / 100.0);
                                const bk = @max(0.0, b_p.?.val / 100.0);
                                const a = parseEvalColorAlpha(ev_a);
                                if (!std.math.isNan(a)) {
                                    if (w + bk >= 1.0) {
                                        const g = (@round((w / (w + bk)) * 1.0e10) / 1.0e10) * 255.0;
                                        return fmtRgbAlloc(nctx.alloc, g, g, g, a);
                                    }
                                    const x = 1.0 - @abs(@mod(h / 60.0, 2.0) - 1.0);
                                    let r1: f64 = 0.0;
                                    let g1: f64 = 0.0;
                                    let b1: f64 = 0.0;
                                    if (h < 60.0) { r1 = 1.0; g1 = x; }
                                    else if (h < 120.0) { r1 = x; g1 = 1.0; }
                                    else if (h < 180.0) { g1 = 1.0; b1 = x; }
                                    else if (h < 240.0) { g1 = x; b1 = 1.0; }
                                    else if (h < 300.0) { r1 = x; b1 = 1.0; }
                                    else { r1 = 1.0; b1 = x; }
                                    const f = 1.0 - w - bk;
                                    const rr = (@round((r1 * f + w) * 1.0e10) / 1.0e10) * 255.0;
                                    const gg = (@round((g1 * f + w) * 1.0e10) / 1.0e10) * 255.0;
                                    const bb = (@round((b1 * f + w) * 1.0e10) / 1.0e10) * 255.0;
                                    return fmtRgbAlloc(nctx.alloc, rr, gg, bb, a);
                                }
                            }
                        }
                    } else if (has_none || startsWithIgnoreCase(ev0, "calc(") || startsWithIgnoreCase(ev1, "calc(") || startsWithIgnoreCase(ev2, "calc(") || startsWithIgnoreCase(ev_a, "calc(")) {
                        if (nc := callNormHslHwb(nctx, s, has_none)) return nc;
                    }
                } else {
                    // hsl / hsla with `none` or `calc(...)`
                    if (nc := callNormHslHwb(nctx, s, has_none)) return nc;
                    if (is_hsl && !is_comma && ch_parts.len == 3 && has_none && startsWithIgnoreCase(s, "hsla(")) {
                        return std.fmt.allocPrint(nctx.alloc, "hsl({s}", .{ s[5..] }) catch val;
                    }
                }
            }
        }
    }

    const is_lab_family = (startsWithIgnoreCase(s, "lab(") || startsWithIgnoreCase(s, "oklab(") ||
        startsWithIgnoreCase(s, "lch(") || startsWithIgnoreCase(s, "oklch(")) && s[s.len - 1] == ')';
    if (is_lab_family && !has_from) {
        if (nc := callNormLabColor(nctx, s)) return nc;
        const open = indexOfChar(s, '(').?;
        const fn_name = toLowerAlloc(nctx.alloc, s[0..open]);
        const body = trimCss(s[open + 1 .. s.len - 1]);
        if (indexOfStrIgnoreCase(body, "from ") == null) {
            const slash = splitTopLevelSlash(nctx.alloc, body);
            if (slash.len <= 2) {
                const ch_parts = splitCssTokens(nctx.alloc, slash[0]);
                if (ch_parts.len == 3) {
                    const c0 = normLabChannelTok(nctx.alloc, ch_parts[0]);
                    const c1 = normLabChannelTok(nctx.alloc, ch_parts[1]);
                    const c2 = normLabChannelTok(nctx.alloc, ch_parts[2]);
                    let a_out: []const u8 = "";
                    if (slash.len == 2) {
                        const a_tok = normLabChannelTok(nctx.alloc, trimCss(slash[1]));
                        a_out = std.fmt.allocPrint(nctx.alloc, " / {s}", .{ a_tok }) catch "";
                    }
                    return std.fmt.allocPrint(nctx.alloc, "{s}({s} {s} {s}{s})", .{ fn_name, c0, c1, c2, a_out }) catch val;
                }
            }
        }
    }

    if (startsWithIgnoreCase(s, "color(") && s[s.len - 1] == ')' && !has_from) {
        if (!has_calc) {
            if (nc := callGlobalStr1(nctx, "__capsurf_normalizeCssColor", s)) return nc;
        }
        const body = trimCss(s[6 .. s.len - 1]);
        const slash = splitTopLevelSlash(nctx.alloc, body);
        if (slash.len <= 2) {
            const ch_parts = splitCssTokens(nctx.alloc, slash[0]);
            if (ch_parts.len == 4) {
                let sp = toLowerAlloc(nctx.alloc, ch_parts[0]);
                if (std.mem.eql(u8, sp, "xyz")) sp = "xyz-d65";
                const c0 = normColorChannelTok(nctx.alloc, ch_parts[1]);
                const c1 = normColorChannelTok(nctx.alloc, ch_parts[2]);
                const c2 = normColorChannelTok(nctx.alloc, ch_parts[3]);
                let a_out: []const u8 = "";
                if (slash.len == 2) {
                    const a_raw = trimCss(slash[1]);
                    if (startsWithIgnoreCase(a_raw, "calc(")) {
                        const a_tok = normLabChannelTok(nctx.alloc, a_raw);
                        a_out = std.fmt.allocPrint(nctx.alloc, " / {s}", .{ a_tok }) catch "";
                    } else if (eqlIgnoreCase(a_raw, "none")) {
                        a_out = " / none";
                    } else {
                        const a_val = parseColorAlpha(a_raw);
                        if (std.math.isFinite(a_val)) {
                            const clamped = @max(0.0, @min(1.0, a_val));
                            if (clamped < 1.0) {
                                a_out = std.fmt.allocPrint(nctx.alloc, " / {s}", .{ formatFixedTrim(nctx.alloc, clamped, 6) }) catch "";
                            }
                        } else {
                            a_out = std.fmt.allocPrint(nctx.alloc, " / {s}", .{ addLeadingZeroStr(nctx.alloc, toLowerAlloc(nctx.alloc, a_raw)) }) catch "";
                        }
                    }
                }
                return std.fmt.allocPrint(nctx.alloc, "color({s} {s} {s} {s}{s})", .{ sp, c0, c1, c2, a_out }) catch val;
            }
        }
    }

    return val;
}

// ============================================================================
// Specified Color Normalization (color-mix, light-dark, relative color syntax)
// ============================================================================

struct ColorMixItem {
    col: []const u8,
    pct: ([]const u8)?,
    pct_num: f64?,
}

fn isColorMixPctTok(x: []const u8): bool {
    if (x.len > 1 && x[x.len - 1] == '%' && parseFullNumber(x[0 .. x.len - 1]) != null) return true;
    return isCalcMinMaxClampPrefix(x);
}

fn parseColorMixPctLit(x: []const u8): f64? {
    if (x.len > 1 && x[x.len - 1] == '%') {
        if (nv := parseFullNumber(x[0 .. x.len - 1])) return @round(nv * 1000000.0) / 1000000.0;
    }
    return null;
}

fn parseSpecMixItem(alloc: std.mem.Allocator, it: []const u8): ColorMixItem {
    const tks = splitCssTokens(alloc, trimCss(it));
    if (tks.len == 1) return ColorMixItem{ col: tks[0], pct: null, pct_num: null };
    if (tks.len == 2) {
        if (isColorMixPctTok(tks[0])) return ColorMixItem{ col: tks[1], pct: tks[0], pct_num: parseColorMixPctLit(tks[0]) };
        if (isColorMixPctTok(tks[1])) return ColorMixItem{ col: tks[0], pct: tks[1], pct_num: parseColorMixPctLit(tks[1]) };
    }
    return ColorMixItem{ col: trimCss(it), pct: null, pct_num: null };
}

pub fn isColorFuncToken(tl: []const u8): bool {
    return (tl.len > 0 && tl[0] == '#') || startsWithIgnoreCase(tl, "rgb(") || startsWithIgnoreCase(tl, "rgba(") ||
        startsWithIgnoreCase(tl, "hsl(") || startsWithIgnoreCase(tl, "hsla(") || startsWithIgnoreCase(tl, "hwb(") ||
        startsWithIgnoreCase(tl, "lab(") || startsWithIgnoreCase(tl, "lch(") || startsWithIgnoreCase(tl, "oklab(") ||
        startsWithIgnoreCase(tl, "oklch(") || startsWithIgnoreCase(tl, "color(") || startsWithIgnoreCase(tl, "color-mix(") ||
        startsWithIgnoreCase(tl, "color-layers(") || startsWithIgnoreCase(tl, "contrast-color(") || startsWithIgnoreCase(tl, "alpha(");
}

fn normIsStrictNum(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[0] == '+' || s[0] == '-') i += 1;
    if (i >= s.len) return false;
    let has_digit = false;
    let has_dot = false;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c >= '0' && c <= '9') {
            has_digit = true;
        } else if (c == '.' && !has_dot) {
            has_dot = true;
        } else if ((c == 'e' || c == 'E') && has_digit) {
            i += 1;
            if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
            if (i >= s.len) return false;
            while (i < s.len) : (i += 1) {
                if (s[i] < '0' || s[i] > '9') return false;
            }
            return true;
        } else {
            return false;
        }
    }
    return has_digit;
}

fn normIsRelCalcNumLiteral(t: []const u8): bool {
    const s = trimCss(t);
    if (s.len == 0) return false;
    if (endsWithIgnoreCase(s, "%")) return normIsStrictNum(s[0 .. s.len - 1]);
    return normIsStrictNum(s);
}

fn normHasTopLevelMulDiv(s: []const u8): bool {
    let d: i32 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') d += 1;
        else if (c == ')' && d > 0) d -= 1;
        else if (d == 0 && (c == '*' || c == '/')) return true;
    }
    return false;
}

fn normCanonRelCalcInner(alloc: std.mem.Allocator, expr: []const u8): []const u8 {
    const t = trimCss(expr);
    if (t.len == 0) return t;
    if (t[0] == '(' && t[t.len - 1] == ')') {
        let depth_p: i32 = 0;
        let wraps = true;
        let idx: usize = 0;
        while (idx < t.len) : (idx += 1) {
            if (t[idx] == '(') depth_p += 1;
            else if (t[idx] == ')') {
                depth_p -= 1;
                if (depth_p == 0 && idx + 1 < t.len) { wraps = false; break; }
            }
        }
        if (wraps) return std.fmt.allocPrint(alloc, "({s})", .{ normCanonRelCalcInner(alloc, t[1 .. t.len - 1]) }) catch t;
    }

    let d: i32 = 0;
    let i: usize = 0;
    let split_idx: usize? = null;
    let split_op: u8 = 0;
    while (i < t.len) : (i += 1) {
        const c = t[i];
        if (c == '(') d += 1;
        else if (c == ')' && d > 0) d -= 1;
        else if (d == 0 && (c == '+' || c == '-') && i > 0 && isCssWs(t[i - 1]) && i + 1 < t.len && isCssWs(t[i + 1])) {
            split_idx = i;
            split_op = c;
        }
    }
    if (split_idx == null) {
        d = 0;
        i = 0;
        while (i < t.len) : (i += 1) {
            const c = t[i];
            if (c == '(') d += 1;
            else if (c == ')' && d > 0) d -= 1;
            else if (d == 0 && (c == '*' || c == '/')) {
                split_idx = i;
                split_op = c;
            }
        }
    }

    if (si := split_idx) {
        let lhs = normCanonRelCalcInner(alloc, trimCss(t[0..si]));
        let rhs = normCanonRelCalcInner(alloc, trimCss(t[si + 1 ..]));
        if (split_op == '/' && normIsStrictNum(rhs)) {
            if (v := std.fmt.parseFloat(f64, rhs) catch null) {
                if (std.math.isFinite(v) && v != 0.0) {
                    const inv_str = formatFixedTrim(alloc, 1.0 / v, 6);
                    rhs = lhs;
                    lhs = inv_str;
                    split_op = '*';
                }
            }
        }
        if (split_op == '-' && normIsRelCalcNumLiteral(rhs)) {
            if (normIsStrictNum(rhs)) {
                if (v := std.fmt.parseFloat(f64, rhs) catch null) {
                    if (std.math.isFinite(v)) {
                        rhs = formatFixedTrim(alloc, if (v == 0.0) 0.0 else -v, 6);
                        split_op = '+';
                    }
                }
            } else if (endsWithIgnoreCase(rhs, "%") && normIsStrictNum(rhs[0 .. rhs.len - 1])) {
                if (v := std.fmt.parseFloat(f64, rhs[0 .. rhs.len - 1]) catch null) {
                    if (std.math.isFinite(v)) {
                        rhs = std.fmt.allocPrint(alloc, "{s}%", .{ formatFixedTrim(alloc, if (v == 0.0) 0.0 else -v, 6) }) catch rhs;
                        split_op = '+';
                    }
                }
            }
        }
        if (split_op == '*' || split_op == '+') {
            if (normIsRelCalcNumLiteral(rhs) && !normIsRelCalcNumLiteral(lhs)) {
                const tmp = lhs;
                lhs = rhs;
                rhs = tmp;
            }
        }
        if (split_op == '+' || split_op == '-') {
            if (normHasTopLevelMulDiv(lhs)) lhs = std.fmt.allocPrint(alloc, "({s})", .{ lhs }) catch lhs;
            if (normHasTopLevelMulDiv(rhs)) rhs = std.fmt.allocPrint(alloc, "({s})", .{ rhs }) catch rhs;
        }
        return std.fmt.allocPrint(alloc, "{s} {c} {s}", .{ lhs, split_op, rhs }) catch t;
    }

    if (normIsStrictNum(t)) {
        const v = std.fmt.parseFloat(f64, t) catch return addLeadingZeroStr(alloc, t);
        if (std.math.isFinite(v)) return formatFixedTrim(alloc, v, 6);
    }
    if (endsWithIgnoreCase(t, "%") && normIsStrictNum(t[0 .. t.len - 1])) {
        return addLeadingZeroStr(alloc, t);
    }
    return toLowerAlloc(alloc, t);
}

pub fn normCanonRelCalc(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const t = trimCss(raw);
    if (!startsWithIgnoreCase(t, "calc(") || t[t.len - 1] != ')') return toLowerAlloc(alloc, t);
    const inner = normCanonRelCalcInner(alloc, t[5 .. t.len - 1]);
    return std.fmt.allocPrint(alloc, "calc({s})", .{ inner }) catch toLowerAlloc(alloc, t);
}

pub fn normalizeSpecifiedColor(nctx: NormCtx, raw_col: []const u8): []const u8 {
    const c = trimCss(raw_col);
    if (c.len == 0) return c;
    const cl = toLowerAlloc(nctx.alloc, c);
    if (isPureAlphaHyphen(cl)) return cl;
    if (startsWithIgnoreCase(c, "contrast-color(") && c[c.len - 1] == ')') {
        return std.fmt.allocPrint(nctx.alloc, "contrast-color({s})", .{ normalizeSpecifiedColor(nctx, c[15 .. c.len - 1]) }) catch c;
    }
    if (startsWithIgnoreCase(c, "color-layers(") && c[c.len - 1] == ')') {
        const parts = splitTopLevelComma(nctx.alloc, c[13 .. c.len - 1]);
        if (parts.len >= 1) {
            const blend_modes: [16][]const u8 = [
                "normal", "multiply", "screen", "overlay", "darken", "lighten",
                "color-dodge", "color-burn", "hard-light", "soft-light",
                "difference", "exclusion", "hue", "saturation", "color", "luminosity",
            ];
            let out_items = ManagedVec<[]const u8>.init(nctx.alloc);
            let start_idx: usize = 0;
            const p0l = toLowerAlloc(nctx.alloc, trimCss(parts[0]));
            let is_bm = false;
            for (bm of blend_modes) if (std.mem.eql(u8, p0l, bm)) { is_bm = true; break; }
            if (is_bm && parts.len >= 2) {
                if (!std.mem.eql(u8, p0l, "normal")) out_items.push(p0l) catch {};
                start_idx = 1;
            }
            let idx: usize = start_idx;
            while (idx < parts.len) : (idx += 1) {
                out_items.push(normalizeSpecifiedColor(nctx, parts[idx])) catch {};
            }
            return std.fmt.allocPrint(nctx.alloc, "color-layers({s})", .{ joinSlices(nctx.alloc, out_items.items, ", ") }) catch c;
        }
    }
    if (startsWithIgnoreCase(c, "color-mix(") && c[c.len - 1] == ')') {
        const parts = splitTopLevelComma(nctx.alloc, c[10 .. c.len - 1]);
        let method_str: ([]const u8)? = null;
        let start_idx: usize = 0;
        if (parts.len >= 2 && startsWithIgnoreCase(parts[0], "in") && parts[0].len > 2 && isCssWs(parts[0][2])) {
            const sp_toks = splitCssTokens(nctx.alloc, toLowerAlloc(nctx.alloc, trimCss(parts[0][2..])));
            const sp0 = if (sp_toks.len >= 1 && std.mem.eql(u8, sp_toks[0], "xyz")) "xyz-d65" else if (sp_toks.len >= 1) sp_toks[0] else "";
            if (sp_toks.len == 1 && std.mem.eql(u8, sp0, "oklab")) {
                method_str = null;
            } else if (sp_toks.len == 3 && std.mem.eql(u8, sp_toks[1], "shorter") && std.mem.eql(u8, sp_toks[2], "hue")) {
                method_str = std.fmt.allocPrint(nctx.alloc, "in {s}", .{ sp0 }) catch null;
            } else if (sp_toks.len >= 1 && std.mem.eql(u8, sp_toks[0], "xyz")) {
                const rest_m = if (sp_toks.len > 1) std.fmt.allocPrint(nctx.alloc, " {s}", .{ joinSlices(nctx.alloc, sp_toks[1..], " ") }) catch "" else "";
                method_str = std.fmt.allocPrint(nctx.alloc, "in xyz-d65{s}", .{ rest_m }) catch null;
            } else {
                method_str = std.fmt.allocPrint(nctx.alloc, "in {s}", .{ joinSlices(nctx.alloc, sp_toks, " ") }) catch null;
            }
            start_idx = 1;
        }
        const n_items = if (parts.len > start_idx) parts.len - start_idx else 0;
        if (n_items >= 1 && parts.len >= 2) {
            let items_list = ManagedVec<ColorMixItem>.init(nctx.alloc);
            let idx: usize = start_idx;
            let all_pct_null = true;
            let all_spec_lit = true;
            let spec_sum: f64 = 0.0;
            let unspec_cnt: usize = 0;
            while (idx < parts.len) : (idx += 1) {
                const mi = parseSpecMixItem(nctx.alloc, parts[idx]);
                items_list.push(mi) catch break;
                if (mi.pct != null) {
                    all_pct_null = false;
                    if (pn := mi.pct_num) spec_sum += pn else all_spec_lit = false;
                } else {
                    unspec_cnt += 1;
                }
            }
            const items = items_list.items;
            let pct_outs = ManagedVec<[]const u8>.init(nctx.alloc);
            let resolved_nums = ManagedVec<f64?>.init(nctx.alloc);
            for (mi of items) {
                if (pn := mi.pct_num) {
                    resolved_nums.push(pn) catch {};
                } else if (mi.pct == null && !all_pct_null && all_spec_lit && unspec_cnt > 0 && items.len >= 2) {
                    const fill_v = @round(((100.0 - spec_sum) / @as(f64, @floatFromInt(unspec_cnt))) * 1000000.0) / 1000000.0;
                    resolved_nums.push(fill_v) catch {};
                } else {
                    resolved_nums.push(null) catch {};
                }
            }
            const omit_both_50 = items.len == 2 && resolved_nums.items.len == 2 &&
                resolved_nums.items[0] != null && resolved_nums.items[1] != null &&
                resolved_nums.items[0].? == 50.0 && resolved_nums.items[1].? == 50.0;
            let i_out: usize = 0;
            while (i_out < items.len) : (i_out += 1) {
                const mi = items[i_out];
                let pout: []const u8 = "";
                if (all_pct_null || omit_both_50) {
                    pout = "";
                } else if (items.len == 1) {
                    if (pn := mi.pct_num) {
                        if (pn != 100.0) pout = std.fmt.allocPrint(nctx.alloc, " {s}%", .{ formatFixedTrim(nctx.alloc, pn, 6) }) catch "";
                    } else if (p := mi.pct) {
                        pout = std.fmt.allocPrint(nctx.alloc, " {s}", .{ p }) catch "";
                    }
                } else if (rn := resolved_nums.items[i_out]) {
                    pout = std.fmt.allocPrint(nctx.alloc, " {s}%", .{ formatFixedTrim(nctx.alloc, rn, 6) }) catch "";
                } else if (p := mi.pct) {
                    pout = std.fmt.allocPrint(nctx.alloc, " {s}", .{ p }) catch "";
                }
                pct_outs.push(pout) catch {};
            }
            let out_items = ManagedVec<[]const u8>.init(nctx.alloc);
            let oi: usize = 0;
            while (oi < items.len) : (oi += 1) {
                const s_item = std.fmt.allocPrint(nctx.alloc, "{s}{s}", .{ normalizeSpecifiedColor(nctx, items[oi].col), pct_outs.items[oi] }) catch items[oi].col;
                out_items.push(s_item) catch {};
            }
            const m_pfx = if (ms := method_str) (std.fmt.allocPrint(nctx.alloc, "{s}, ", .{ ms }) catch "") else "";
            return std.fmt.allocPrint(nctx.alloc, "color-mix({s}{s})", .{ m_pfx, joinSlices(nctx.alloc, out_items.items, ", ") }) catch c;
        }
    }
    const rel_fns: [10][]const u8 = [ "rgba", "rgb", "hsla", "hsl", "hwb", "lab", "lch", "oklab", "oklch", "color" ];
    for (rf of rel_fns) {
        if (startsWithIgnoreCase(c, rf) && c.len > rf.len + 2 && c[rf.len] == '(' && c[c.len - 1] == ')') {
            const inner = trimCss(c[rf.len + 1 .. c.len - 1]);
            if (startsWithIgnoreCase(inner, "from") && inner.len > 4 && isCssWs(inner[4])) {
                if (indexOfStrIgnoreCase(c, "var(") != null) return c;
                const fn_out = if (std.mem.eql(u8, rf, "rgba")) "rgb" else if (std.mem.eql(u8, rf, "hsla")) "hsl" else rf;
                const body = trimCss(inner[4..]);
                const slash = splitTopLevelSlash(nctx.alloc, body);
                const r_toks = splitCssTokens(nctx.alloc, slash[0]);
                if (r_toks.len >= 4) {
                    const norm_orig = normalizeSpecifiedColor(nctx, r_toks[0]);
                    let rest_norm = ManagedVec<[]const u8>.init(nctx.alloc);
                    let r_idx: usize = 0;
                    for (rt of r_toks[1..]) {
                        if (r_idx == 0 && std.mem.eql(u8, fn_out, "color") && r_toks.len >= 5 && std.ascii.eqlIgnoreCase(rt, "xyz")) {
                            rest_norm.push("xyz-d65") catch {};
                        } else if (startsWithIgnoreCase(rt, "calc(") && rt[rt.len - 1] == ')') {
                            rest_norm.push(normCanonRelCalc(nctx.alloc, rt)) catch {};
                        } else {
                            rest_norm.push(addLeadingZeroStr(nctx.alloc, toLowerAlloc(nctx.alloc, rt))) catch {};
                        }
                        r_idx += 1;
                    }
                    const rest_str = joinSlices(nctx.alloc, rest_norm.items, " ");
                    let a_str: []const u8 = "";
                    if (slash.len >= 2) {
                        const a_raw = trimCss(slash[1]);
                        const a_norm = if (startsWithIgnoreCase(a_raw, "calc(") && a_raw[a_raw.len - 1] == ')')
                            normCanonRelCalc(nctx.alloc, a_raw)
                        else
                            addLeadingZeroStr(nctx.alloc, toLowerAlloc(nctx.alloc, a_raw));
                        a_str = std.fmt.allocPrint(nctx.alloc, " / {s}", .{ a_norm }) catch "";
                    }
                    return std.fmt.allocPrint(nctx.alloc, "{s}(from {s} {s}{s})", .{ fn_out, norm_orig, rest_str, a_str }) catch c;
                }
            }
            break;
        }
    }
    if (isColorFuncToken(cl)) return normalizeSingleColor(nctx, c);
    return cl;
}

// ============================================================================
// Gradients
// ============================================================================

fn isGradNonLegacyColorTok(tk: []const u8): bool {
    return startsWithIgnoreCase(tk, "color(") || startsWithIgnoreCase(tk, "lab(") ||
        startsWithIgnoreCase(tk, "lch(") || startsWithIgnoreCase(tk, "oklab(") ||
        startsWithIgnoreCase(tk, "oklch(") || startsWithIgnoreCase(tk, "hwb(") ||
        startsWithIgnoreCase(tk, "color-mix(");
}

fn isGradPreludeStart(fn_lower: []const u8, first_toks: []const []const u8): bool {
    if (first_toks.len == 0) return false;
    const f0 = first_toks[0];
    if (eqlIgnoreCase(f0, "in") || eqlIgnoreCase(f0, "to") || eqlIgnoreCase(f0, "at") || eqlIgnoreCase(f0, "from") ||
        eqlIgnoreCase(f0, "circle") || eqlIgnoreCase(f0, "ellipse") ||
        eqlIgnoreCase(f0, "closest-side") || eqlIgnoreCase(f0, "farthest-side") ||
        eqlIgnoreCase(f0, "closest-corner") || eqlIgnoreCase(f0, "farthest-corner")) {
        return true;
    }
    if (std.mem.eql(u8, fn_lower, "linear-gradient") || std.mem.eql(u8, fn_lower, "repeating-linear-gradient") ||
        std.mem.eql(u8, fn_lower, "radial-gradient") || std.mem.eql(u8, fn_lower, "repeating-radial-gradient")) {
        if (f0.len > 0 && ((f0[0] >= '0' && f0[0] <= '9') || f0[0] == '-' || f0[0] == '+' || f0[0] == '.')) return true;
        if (startsWithIgnoreCase(f0, "calc(")) return true;
    }
    return false;
}

pub fn normalizeGradientFn(nctx: NormCtx, s: []const u8): []const u8 {
    if (s.len == 0 || s[s.len - 1] != ')') return s;
    const lp = indexOfChar(s, '(') ?? return s;
    if (lp == 0) return s;
    const fn_lower = toLowerAlloc(nctx.alloc, s[0..lp]);
    if (!std.mem.eql(u8, fn_lower, "linear-gradient") &&
        !std.mem.eql(u8, fn_lower, "radial-gradient") &&
        !std.mem.eql(u8, fn_lower, "conic-gradient") &&
        !std.mem.eql(u8, fn_lower, "repeating-linear-gradient") &&
        !std.mem.eql(u8, fn_lower, "repeating-radial-gradient") &&
        !std.mem.eql(u8, fn_lower, "repeating-conic-gradient")) return s;
    const is_radial = std.mem.eql(u8, fn_lower, "radial-gradient") || std.mem.eql(u8, fn_lower, "repeating-radial-gradient");
    const inner = trimCss(s[lp + 1 .. s.len - 1]);
    const parts = splitTopLevelComma(nctx.alloc, inner);
    if (parts.len == 0) return s;

    const first_toks = splitCssTokens(nctx.alloc, trimCss(parts[0]));
    const has_prelude = isGradPreludeStart(fn_lower, first_toks);
    const stop_start: usize = if (has_prelude) 1 else 0;

    let has_non_legacy = false;
    let si: usize = stop_start;
    while (si < parts.len) : (si += 1) {
        const stoks = splitCssTokens(nctx.alloc, trimCss(parts[si]));
        for (stk of stoks) {
            if (isGradNonLegacyColorTok(stk)) { has_non_legacy = true; break; }
        }
        if (has_non_legacy) break;
    }

    let p_out = ManagedVec<[]const u8>.init(nctx.alloc);
    if (has_prelude) {
        let spec_toks = ManagedVec<[]const u8>.init(nctx.alloc);
        let in_cs: []const u8 = "";
        let in_hue: []const u8 = "";
        let at_toks = ManagedVec<[]const u8>.init(nctx.alloc);
        let in_at = false;
        let ti: usize = 0;
        while (ti < first_toks.len) {
            const tk = first_toks[ti];
            if (eqlIgnoreCase(tk, "in")) {
                in_at = false;
                if (ti + 1 < first_toks.len) {
                    in_cs = toLowerAlloc(nctx.alloc, first_toks[ti + 1]);
                    if (std.mem.eql(u8, in_cs, "xyz")) in_cs = "xyz-d65";
                    ti += 2;
                    if (ti + 1 < first_toks.len && eqlIgnoreCase(first_toks[ti + 1], "hue")) {
                        const hm = toLowerAlloc(nctx.alloc, first_toks[ti]);
                        if (!std.mem.eql(u8, hm, "shorter")) in_hue = hm;
                        ti += 2;
                    }
                    continue;
                }
            }
            if (eqlIgnoreCase(tk, "at") && (is_radial || std.mem.eql(u8, fn_lower, "conic-gradient") || std.mem.eql(u8, fn_lower, "repeating-conic-gradient"))) {
                in_at = true;
                ti += 1;
                continue;
            }
            if (in_at) at_toks.push(toLowerAlloc(nctx.alloc, tk)) catch {}
            else if (isCalcLikePrefix(tk)) spec_toks.push(canonicalizeCalcToken(nctx.alloc, tk)) catch {}
            else spec_toks.push(toLowerAlloc(nctx.alloc, tk)) catch {};
            ti += 1;
        }
        if (is_radial && spec_toks.items.len == 3 && std.mem.eql(u8, spec_toks.items[0], "ellipse")) {
            spec_toks.items = spec_toks.items[1..];
        }
        let prelude_out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (st of spec_toks.items) prelude_out.push(st) catch {};
        if (at_toks.items.len > 0) {
            prelude_out.push("at") catch {};
            prelude_out.push(normalizePositionLayer(nctx.alloc, joinSlices(nctx.alloc, at_toks.items, " "), false)) catch {};
        }
        let emit_in = in_cs.len > 0;
        if (emit_in && in_hue.len == 0) {
            if (!has_non_legacy && std.mem.eql(u8, in_cs, "srgb")) emit_in = false;
            if (has_non_legacy && std.mem.eql(u8, in_cs, "oklab")) emit_in = false;
        }
        if (emit_in) {
            prelude_out.push("in") catch {};
            prelude_out.push(in_cs) catch {};
            if (in_hue.len > 0) {
                prelude_out.push(in_hue) catch {};
                prelude_out.push("hue") catch {};
            }
        }
        if (prelude_out.items.len > 0) p_out.push(joinSlices(nctx.alloc, prelude_out.items, " ")) catch {};
    }

    let pi: usize = stop_start;
    while (pi < parts.len) : (pi += 1) {
        const toks = splitCssTokens(nctx.alloc, trimCss(parts[pi]));
        let t_out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (tk of toks) {
            if (tk.len > 0 && (tk[0] == '#' ||
                startsWithIgnoreCase(tk, "rgb(") || startsWithIgnoreCase(tk, "rgba(") ||
                startsWithIgnoreCase(tk, "hsl(") || startsWithIgnoreCase(tk, "hsla(") ||
                startsWithIgnoreCase(tk, "hwb("))) {
                t_out.push(normalizeSingleColor(nctx, tk)) catch {};
            } else if (isCalcLikePrefix(tk)) {
                t_out.push(canonicalizeCalcToken(nctx.alloc, tk)) catch {};
            } else if (startsWithIgnoreCase(tk, "var(")) {
                t_out.push(tk) catch {};
            } else {
                t_out.push(toLowerAlloc(nctx.alloc, tk)) catch {};
            }
        }
        p_out.push(joinSlices(nctx.alloc, t_out.items, " ")) catch {};
    }
    return std.fmt.allocPrint(nctx.alloc, "{s}({s})", .{ fn_lower, joinSlices(nctx.alloc, p_out.items, ", ") }) catch s;
}

// ============================================================================
// Position, Position-Area, Position-Try-Fallbacks & Basic Shapes (cap:css shapes.cp)
// ============================================================================

fn isPosY(x: []const u8): bool {
    return eqlIgnoreCase(x, "top") || eqlIgnoreCase(x, "bottom") || eqlIgnoreCase(x, "y-start") || eqlIgnoreCase(x, "y-end");
}

fn isPosX(x: []const u8): bool {
    return eqlIgnoreCase(x, "left") || eqlIgnoreCase(x, "right") || eqlIgnoreCase(x, "x-start") || eqlIgnoreCase(x, "x-end");
}

pub fn normalizePositionLayer(alloc: std.mem.Allocator, layer_str: []const u8, allow_z: bool): []const u8 {
    const raw_parts = splitCssTokens(alloc, layer_str);
    if (raw_parts.len == 0) return "";
    let np = ManagedVec<[]const u8>.init(alloc);
    for (pt of raw_parts) {
        if (isZeroToken(pt)) np.push("0px") catch {}
        else if (startsWithIgnoreCase(pt, "calc(")) np.push(canonicalizeCalcToken(alloc, pt)) catch {}
        else np.push(addLeadingZeroStr(alloc, pt)) catch {};
    }
    if (np.items.len == 1) {
        if (isPosY(np.items[0])) {
            return std.fmt.allocPrint(alloc, "center {s}", .{ toLowerAlloc(alloc, np.items[0]) }) catch layer_str;
        }
        return std.fmt.allocPrint(alloc, "{s} center", .{ np.items[0] }) catch layer_str;
    }
    if (np.items.len == 2 || (allow_z && np.items.len == 3)) {
        if (isPosY(np.items[0]) || (eqlIgnoreCase(np.items[0], "center") && isPosX(np.items[1]))) {
            std.mem.swap([]const u8, &np.items[0], &np.items[1]);
        }
    }
    if (!allow_z && np.items.len == 3) {
        if (isPosY(np.items[0]) && !isPosX(np.items[1])) {
            return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ np.items[2], np.items[0], np.items[1] }) catch layer_str;
        }
        if ((isPosY(np.items[0]) || eqlIgnoreCase(np.items[0], "center")) && isPosX(np.items[1])) {
            return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ np.items[1], np.items[2], np.items[0] }) catch layer_str;
        }
    }
    if (np.items.len == 4) {
        if (isPosY(np.items[0])) {
            return std.fmt.allocPrint(alloc, "{s} {s} {s} {s}", .{ np.items[2], np.items[3], np.items[0], np.items[1] }) catch layer_str;
        }
    }
    return joinSlices(alloc, np.items, " ");
}

fn normShapeLenTok(alloc: std.mem.Allocator, t: []const u8): []const u8 {
    if (startsWithIgnoreCase(t, "calc(")) return canonicalizeCalcToken(alloc, t);
    if (pn := parseNumberPrefix(t)) {
        const rest = t[pn.end..];
        let is_unit = true;
        for (c of rest) {
            if (!isAlphaAscii(c) && c != '%') { is_unit = false; break; }
        }
        if (is_unit && std.math.isFinite(pn.val)) {
            const u = if (rest.len > 0) toLowerAlloc(alloc, rest) else "px";
            const nstr = if (pn.val == 0.0) "0" else formatJsNumber(alloc, pn.val);
            return std.fmt.allocPrint(alloc, "{s}{s}", .{ nstr, u }) catch t;
        }
    }
    return t;
}

fn splitShapeSegTokens(alloc: std.mem.Allocator, seg: []const u8): []const []const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    const raw = splitCssTokens(alloc, seg);
    for (tk of raw) {
        let depth: i32 = 0;
        let start: usize = 0;
        let i: usize = 0;
        while (i < tk.len) : (i += 1) {
            const c = tk[i];
            if (c == '(') depth += 1
            else if (c == ')' && depth > 0) depth -= 1
            else if (c == '/' && depth == 0) {
                if (i > start) out.push(tk[start..i]) catch {};
                out.push("/") catch {};
                start = i + 1;
            }
        }
        if (start < tk.len) out.push(tk[start..]) catch {};
    }
    return out.toOwnedSlice() catch [];
}

fn normShapeToken(alloc: std.mem.Allocator, t: []const u8): []const u8 {
    if (startsWithIgnoreCase(t, "calc(") || parseNumberPrefix(t) != null) return normShapeLenTok(alloc, t);
    return toLowerAlloc(alloc, t);
}

fn normShapeControlPoint(alloc: std.mem.Allocator, toks: []const []const u8, is_by: bool): []const u8 {
    let from_idx: usize? = null;
    let i: usize = 0;
    while (i < toks.len) : (i += 1) {
        if (std.mem.eql(u8, toks[i], "from")) { from_idx = i; break; }
    }
    let coord_toks = toks;
    let origin: []const u8 = "";
    if (fi := from_idx) {
        coord_toks = toks[0..fi];
        if (fi + 1 < toks.len) origin = toks[fi + 1];
    }
    const default_origin: []const u8 = if (is_by) "start" else "origin";
    const eff_origin = if (origin.len > 0) origin else default_origin;
    const coord_str = if (std.mem.eql(u8, eff_origin, "origin"))
        normalizePositionLayer(alloc, joinSlices(alloc, coord_toks, " "), false)
    else
        joinSlices(alloc, coord_toks, " ");
    if (origin.len > 0 && !std.mem.eql(u8, origin, default_origin)) {
        return std.fmt.allocPrint(alloc, "{s} from {s}", .{ coord_str, origin }) catch coord_str;
    }
    return coord_str;
}

fn normalizeShapeCommandSeg(alloc: std.mem.Allocator, seg: []const u8, seg_idx: usize): []const u8 {
    const raw = splitShapeSegTokens(alloc, seg);
    if (raw.len == 0) return "";
    let st_vec = ManagedVec<[]const u8>.init(alloc);
    for (rt of raw) st_vec.push(normShapeToken(alloc, rt)) catch {};
    let st = st_vec.items;
    if (seg_idx == 0 && st.len > 0 && std.mem.eql(u8, st[0], "nonzero")) {
        st = st[1..];
        if (st.len == 0) return "";
    }
    const cmd = st[0];
    if (std.mem.eql(u8, cmd, "from") && st.len >= 2) {
        const pos = normalizePositionLayer(alloc, joinSlices(alloc, st[1..], " "), false);
        return std.fmt.allocPrint(alloc, "from {s}", .{ pos }) catch "";
    }
    if ((std.mem.eql(u8, cmd, "move") || std.mem.eql(u8, cmd, "line")) && st.len >= 3) {
        const mode = st[1];
        const end_str = if (std.mem.eql(u8, mode, "to"))
            normalizePositionLayer(alloc, joinSlices(alloc, st[2..], " "), false)
        else
            joinSlices(alloc, st[2..], " ");
        return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ cmd, mode, end_str }) catch "";
    }
    if ((std.mem.eql(u8, cmd, "curve") || std.mem.eql(u8, cmd, "smooth")) && st.len >= 3) {
        const mode = st[1];
        const is_by = std.mem.eql(u8, mode, "by");
        let with_idx: usize? = null;
        let ti: usize = 2;
        while (ti < st.len) : (ti += 1) {
            if (std.mem.eql(u8, st[ti], "with")) { with_idx = ti; break; }
        }
        const end_toks = st[2 .. with_idx ?? st.len];
        const end_str = if (is_by)
            joinSlices(alloc, end_toks, " ")
        else
            normalizePositionLayer(alloc, joinSlices(alloc, end_toks, " "), false);
        if (wi := with_idx) {
            const w_toks = st[wi + 1 ..];
            let slash_idx: usize? = null;
            let si: usize = 0;
            while (si < w_toks.len) : (si += 1) {
                if (std.mem.eql(u8, w_toks[si], "/")) { slash_idx = si; break; }
            }
            if (sli := slash_idx) {
                const c1 = normShapeControlPoint(alloc, w_toks[0..sli], is_by);
                const c2 = normShapeControlPoint(alloc, w_toks[sli + 1 ..], is_by);
                return std.fmt.allocPrint(alloc, "{s} {s} {s} with {s} / {s}", .{ cmd, mode, end_str, c1, c2 }) catch "";
            }
            const c1 = normShapeControlPoint(alloc, w_toks, is_by);
            return std.fmt.allocPrint(alloc, "{s} {s} {s} with {s}", .{ cmd, mode, end_str, c1 }) catch "";
        }
        return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ cmd, mode, end_str }) catch "";
    }
    if (std.mem.eql(u8, cmd, "arc") && st.len >= 4) {
        const mode = st[1];
        const is_by = std.mem.eql(u8, mode, "by");
        let of_idx: usize? = null;
        let ti: usize = 2;
        while (ti < st.len) : (ti += 1) {
            if (std.mem.eql(u8, st[ti], "of")) { of_idx = ti; break; }
        }
        if (oi := of_idx) {
            const end_toks = st[2..oi];
            const end_str = if (is_by)
                joinSlices(alloc, end_toks, " ")
            else
                normalizePositionLayer(alloc, joinSlices(alloc, end_toks, " "), false);
            let radii = ManagedVec<[]const u8>.init(alloc);
            let has_cw = false;
            let has_large = false;
            let rot_tok: []const u8 = "";
            let ai: usize = oi + 1;
            while (ai < st.len) : (ai += 1) {
                const t = st[ai];
                if (std.mem.eql(u8, t, "cw")) { has_cw = true; }
                else if (std.mem.eql(u8, t, "ccw") || std.mem.eql(u8, t, "small")) { continue; }
                else if (std.mem.eql(u8, t, "large")) { has_large = true; }
                else if (std.mem.eql(u8, t, "rotate") && ai + 1 < st.len) {
                    const nxt = st[ai + 1];
                    let is_zero_rot = false;
                    if (pn := parseNumberPrefix(nxt)) {
                        if (pn.val == 0.0) {
                            const rest = nxt[pn.end..];
                            if (rest.len == 0 || std.mem.eql(u8, rest, "deg") || std.mem.eql(u8, rest, "rad") || std.mem.eql(u8, rest, "grad") || std.mem.eql(u8, rest, "turn")) {
                                is_zero_rot = true;
                            }
                        }
                    }
                    if (!is_zero_rot) rot_tok = nxt;
                    ai += 1;
                } else {
                    radii.push(t) catch {};
                }
            }
            let out = ManagedVec<[]const u8>.init(alloc);
            out.push("arc") catch {};
            out.push(mode) catch {};
            out.push(end_str) catch {};
            out.push("of") catch {};
            for (r of radii.items) out.push(r) catch {};
            if (has_cw) out.push("cw") catch {};
            if (has_large) out.push("large") catch {};
            if (rot_tok.len > 0) { out.push("rotate") catch {}; out.push(rot_tok) catch {}; }
            return joinSlices(alloc, out.items, " ");
        }
    }
    return joinSlices(alloc, st, " ");
}

/// Normalizes `<basic-shape>` bodies, delegating `inset()`, `rect()`, `xywh()`, `path()`,
/// `polygon()`, and position-less `circle()`/`ellipse()` to `cap:css` `normalizeBasicShape`.
pub fn normalizeBasicShapeBody(alloc: std.mem.Allocator, fn_name: []const u8, inner: []const u8): []const u8 {
    // 1. `path(...)`: direct delegation to `cap:css` `normalizeBasicShape` (SVG path tokenizer + fill-rule).
    if (std.mem.eql(u8, fn_name, "path")) {
        const rebuilt = std.fmt.allocPrint(alloc, "path({s})", .{ inner }) catch return "";
        if (norm := normalizeBasicShape(alloc, rebuilt) catch null) {
            return dupeStr(alloc, norm.asSlice());
        }
        return rebuilt;
    }

    // 2. `inset(...)`, `rect(...)`, `xywh(...)`: pre-normalize numbers/calc then delegate to `cap:css` `normalizeBasicShape`.
    if (std.mem.eql(u8, fn_name, "inset") || std.mem.eql(u8, fn_name, "xywh") || std.mem.eql(u8, fn_name, "rect")) {
        const raw_toks = splitShapeSegTokens(alloc, inner);
        let toks = ManagedVec<[]const u8>.init(alloc);
        for (rt of raw_toks) toks.push(normShapeLenTok(alloc, rt)) catch {};
        const rebuilt = std.fmt.allocPrint(alloc, "{s}({s})", .{ fn_name, joinSlices(alloc, toks.items, " ") }) catch "";
        if (norm := normalizeBasicShape(alloc, rebuilt) catch null) {
            return dupeStr(alloc, norm.asSlice());
        }
        // Fallback if non-standard tokens (e.g. calc() inside round or exotic units) caused strict parse rejection.
        let r_idx: usize? = null;
        let ti: usize = 0;
        while (ti < toks.items.len) : (ti += 1) {
            if (eqlIgnoreCase(toks.items[ti], "round")) { r_idx = ti; break; }
        }
        const head_toks = toks.items[0 .. r_idx ?? toks.items.len];
        const pre_str = if (std.mem.eql(u8, fn_name, "inset")) collapse4Join(alloc, head_toks) else joinSlices(alloc, head_toks, " ");
        if (ri := r_idx) {
            const r_toks = toks.items[ri + 1 ..];
            let all_zero = r_toks.len > 0;
            for (t of r_toks) {
                if (!std.mem.eql(u8, t, "0px") && !std.mem.eql(u8, t, "0%") && !std.mem.eql(u8, t, "/")) { all_zero = false; break; }
            }
            if (!all_zero && r_toks.len > 0) {
                let sl_idx: usize? = null;
                let si: usize = 0;
                while (si < r_toks.len) : (si += 1) if (std.mem.eql(u8, r_toks[si], "/")) { sl_idx = si; break; }
                const post = if (sl_idx == null)
                    (std.fmt.allocPrint(alloc, " round {s}", .{ collapse4Join(alloc, r_toks) }) catch "")
                else blk: {
                    const rx = collapse4Join(alloc, r_toks[0..sl_idx.?]);
                    const ry = collapse4Join(alloc, r_toks[sl_idx.? + 1 ..]);
                    break :blk if (std.mem.eql(u8, rx, ry))
                        (std.fmt.allocPrint(alloc, " round {s}", .{ rx }) catch "")
                    else
                        (std.fmt.allocPrint(alloc, " round {s} / {s}", .{ rx, ry }) catch "");
                };
                return std.fmt.allocPrint(alloc, "{s}({s}{s})", .{ fn_name, pre_str, post }) catch "";
            }
        }
        return std.fmt.allocPrint(alloc, "{s}({s})", .{ fn_name, pre_str }) catch "";
    }

    // 3. `circle(...)`, `ellipse(...)`: delegate radius canonicalization to `cap:css` `normalizeBasicShape`;
    //    preserve CSSOM specified `<position>` keywords (`center`/`left`/`top`) via `normalizePositionLayer`.
    if (std.mem.eql(u8, fn_name, "circle") || std.mem.eql(u8, fn_name, "ellipse")) {
        const toks = splitCssTokens(alloc, inner);
        let at_idx: usize? = null;
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            if (eqlIgnoreCase(toks[ti], "at")) { at_idx = ti; break; }
        }
        const pre_end = at_idx ?? toks.len;
        let norm_pre = ManagedVec<[]const u8>.init(alloc);
        for (pt of toks[0..pre_end]) norm_pre.push(normShapeLenTok(alloc, pt)) catch {};
        const pre_rebuilt = std.fmt.allocPrint(alloc, "{s}({s})", .{ fn_name, joinSlices(alloc, norm_pre.items, " ") }) catch "";
        if (at_idx == null) {
            if (norm := normalizeBasicShape(alloc, pre_rebuilt) catch null) {
                return dupeStr(alloc, norm.asSlice());
            }
        }
        // Extract canonical radius prefix (closest-side omitted).
        let pre_toks = norm_pre.items;
        if (std.mem.eql(u8, fn_name, "circle") && pre_toks.len == 1 && eqlIgnoreCase(pre_toks[0], "closest-side")) {
            pre_toks = EMPTY_STR_LIST[0..0];
        } else if (std.mem.eql(u8, fn_name, "ellipse") && pre_toks.len == 2 && eqlIgnoreCase(pre_toks[0], "closest-side") && eqlIgnoreCase(pre_toks[1], "closest-side")) {
            pre_toks = EMPTY_STR_LIST[0..0];
        }
        const pre_str = joinSlices(alloc, pre_toks, " ");
        if (ai := at_idx) {
            if (ai + 1 < toks.len) {
                let pos_toks = ManagedVec<[]const u8>.init(alloc);
                for (pt of toks[ai + 1 ..]) pos_toks.push(normShapeLenTok(alloc, pt)) catch {};
                const pos = normalizePositionLayer(alloc, joinSlices(alloc, pos_toks.items, " "), false);
                if (pre_str.len > 0) return std.fmt.allocPrint(alloc, "{s}({s} at {s})", .{ fn_name, pre_str, pos }) catch "";
                return std.fmt.allocPrint(alloc, "{s}(at {s})", .{ fn_name, pos }) catch "";
            }
        }
        return std.fmt.allocPrint(alloc, "{s}({s})", .{ fn_name, pre_str }) catch "";
    }

    // 4. `polygon(...)`: pre-normalize numbers/calc & optional CSS Shapes 2 `round 0px`, then delegate to `cap:css`.
    if (std.mem.eql(u8, fn_name, "polygon")) {
        const raw_segs = splitTopLevelComma(alloc, inner);
        let seg_strs = ManagedVec<[]const u8>.init(alloc);
        let s_idx: usize = 0;
        while (s_idx < raw_segs.len) : (s_idx += 1) {
            const st = splitCssTokens(alloc, raw_segs[s_idx]);
            let nt = ManagedVec<[]const u8>.init(alloc);
            let skip_next = false;
            let k: usize = 0;
            while (k < st.len) : (k += 1) {
                if (skip_next) { skip_next = false; continue; }
                const tk = normShapeLenTok(alloc, st[k]);
                if (s_idx == 0 && raw_segs.len > 1 && eqlIgnoreCase(tk, "nonzero")) {
                    continue;
                }
                if (s_idx == 0 && raw_segs.len > 1 && eqlIgnoreCase(tk, "round") && k + 1 < st.len && std.mem.eql(u8, normShapeLenTok(alloc, st[k + 1]), "0px")) {
                    skip_next = true;
                    continue;
                }
                nt.push(tk) catch {};
            }
            if (nt.items.len > 0) seg_strs.push(joinSlices(alloc, nt.items, " ")) catch {};
        }
        const rebuilt = std.fmt.allocPrint(alloc, "polygon({s})", .{ joinSlices(alloc, seg_strs.items, ", ") }) catch "";
        if (norm := normalizeBasicShape(alloc, rebuilt) catch null) {
            return dupeStr(alloc, norm.asSlice());
        }
        // Strip leading `nonzero` on fallback
        if (seg_strs.items.len > 1 && eqlIgnoreCase(seg_strs.items[0], "nonzero")) {
            return std.fmt.allocPrint(alloc, "polygon({s})", .{ joinSlices(alloc, seg_strs.items[1..], ", ") }) catch "";
        }
        return rebuilt;
    }

    // 5. `shape(...)`: CSS Shapes Level 2 commands (preserves specified `<position>` keywords & `from origin`).
    const raw_segs = splitTopLevelComma(alloc, inner);
    let seg_strs = ManagedVec<[]const u8>.init(alloc);
    let seg_idx: usize = 0;
    while (seg_idx < raw_segs.len) : (seg_idx += 1) {
        const norm_seg = normalizeShapeCommandSeg(alloc, raw_segs[seg_idx], seg_idx);
        if (norm_seg.len > 0) seg_strs.push(norm_seg) catch {};
    }
    return std.fmt.allocPrint(alloc, "shape({s})", .{ joinSlices(alloc, seg_strs.items, ", ") }) catch "";
}

const SHAPE_FN_NAMES: [8][]const u8 = [ "circle", "ellipse", "shape", "path", "inset", "xywh", "rect", "polygon" ];

pub fn matchShapeFnPrefix(s: []const u8): usize? {
    for (f of SHAPE_FN_NAMES) {
        if (startsWithIgnoreCase(s, f) && s.len > f.len && s[f.len] == '(') return f.len;
    }
    return null;
}

pub fn normalizeBasicShapeTok(alloc: std.mem.Allocator, shape_src: []const u8): []const u8 {
    if (fn_len := matchShapeFnPrefix(shape_src)) {
        if (end_idx := findClosingParen(shape_src, fn_len + 1)) {
            return normalizeBasicShapeBody(alloc, toLowerAlloc(alloc, shape_src[0..fn_len]), trimCss(shape_src[fn_len + 1 .. end_idx - 1]));
        }
    }
    return shape_src;
}

pub fn isRaySizeKw(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "closest-side") || std.mem.eql(u8, tl, "closest-corner") ||
        std.mem.eql(u8, tl, "farthest-side") || std.mem.eql(u8, tl, "farthest-corner") || std.mem.eql(u8, tl, "sides");
}

pub fn isCoordBoxKw(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "content-box") || std.mem.eql(u8, tl, "padding-box") || std.mem.eql(u8, tl, "border-box") ||
        std.mem.eql(u8, tl, "margin-box") || std.mem.eql(u8, tl, "fill-box") || std.mem.eql(u8, tl, "stroke-box") || std.mem.eql(u8, tl, "view-box");
}

/// Normalizes CSS Motion Path `ray(...)`, delegating position-less/non-calc rays to `cap:css` `normalizeBasicShape`.
pub fn normalizeRayToken(alloc: std.mem.Allocator, main_tok: []const u8): []const u8 {
    if (!startsWithIgnoreCase(main_tok, "ray(") || main_tok.len <= 4 || main_tok[main_tok.len - 1] != ')') return main_tok;
    const inner = trimCss(main_tok[4 .. main_tok.len - 1]);
    if (!hasWordPrefixCI(inner, "at") && !hasWordPrefixCI(inner, "calc(") &&
        !hasWordPrefixCI(inner, "min(") && !hasWordPrefixCI(inner, "max(") && !hasWordPrefixCI(inner, "clamp(")) {
        if (norm := normalizeBasicShape(alloc, main_tok) catch null) {
            return dupeStr(alloc, norm.asSlice());
        }
    }
    const r_toks = splitCssTokens(alloc, inner);
    let at_idx: usize? = null;
    let rti: usize = 0;
    while (rti < r_toks.len) : (rti += 1) {
        if (eqlIgnoreCase(r_toks[rti], "at")) { at_idx = rti; break; }
    }
    let main_ray = ManagedVec<[]const u8>.init(alloc);
    let pos_ray: []const []const u8 = EMPTY_STR_LIST[0..0];
    if (ai := at_idx) {
        let pos_end = r_toks.len;
        while (pos_end > ai + 1) {
            const last_l = toLowerAlloc(alloc, r_toks[pos_end - 1]);
            if (isRaySizeKw(last_l) || std.mem.eql(u8, last_l, "contain")) pos_end -= 1
            else break;
        }
        pos_ray = r_toks[ai + 1 .. pos_end];
        for (rt of r_toks[0..ai]) main_ray.push(rt) catch {};
        for (rt of r_toks[pos_end..]) main_ray.push(rt) catch {};
    } else {
        for (rt of r_toks) main_ray.push(rt) catch {};
    }
    let ang: []const u8 = "";
    let sz: []const u8 = "";
    let cont: []const u8 = "";
    for (rt of main_ray.items) {
        const rtl = toLowerAlloc(alloc, rt);
        if (std.mem.eql(u8, rtl, "contain")) cont = "contain"
        else if (isRaySizeKw(rtl)) {
            if (!std.mem.eql(u8, rtl, "closest-side")) sz = rtl;
        } else {
            ang = if (isCalcMinMaxClampPrefix(rtl)) canonicalizeCalcToken(alloc, rt) else rtl;
        }
    }
    const at_part = if (pos_ray.len > 0)
        (std.fmt.allocPrint(alloc, "at {s}", .{ normalizePositionLayer(alloc, joinSlices(alloc, pos_ray, " "), false) }) catch "")
    else
        "";
    let ray_items: [4][]const u8 = [ ang, sz, cont, at_part ];
    return std.fmt.allocPrint(alloc, "ray({s})", .{ joinNonEmpty(alloc, ray_items[0..], " ") }) catch main_tok;
}

// ============================================================================
// Anchor Positioning: position-area & position-try-fallbacks
// ============================================================================

fn normPosAreaGroup(t: []const u8): u8 {
    if (std.mem.eql(u8, t, "none")) return 11;
    if (std.mem.eql(u8, t, "center")) return 9;
    if (std.mem.eql(u8, t, "span-all")) return 10;
    if (std.mem.eql(u8, t, "left") || std.mem.eql(u8, t, "right") ||
        std.mem.eql(u8, t, "span-left") || std.mem.eql(u8, t, "span-right") ||
        std.mem.eql(u8, t, "x-start") || std.mem.eql(u8, t, "x-end") ||
        std.mem.eql(u8, t, "span-x-start") || std.mem.eql(u8, t, "span-x-end") ||
        std.mem.eql(u8, t, "self-x-start") || std.mem.eql(u8, t, "self-x-end") ||
        std.mem.eql(u8, t, "span-self-x-start") || std.mem.eql(u8, t, "span-self-x-end")) return 1;
    if (std.mem.eql(u8, t, "top") || std.mem.eql(u8, t, "bottom") ||
        std.mem.eql(u8, t, "span-top") || std.mem.eql(u8, t, "span-bottom") ||
        std.mem.eql(u8, t, "y-start") || std.mem.eql(u8, t, "y-end") ||
        std.mem.eql(u8, t, "span-y-start") || std.mem.eql(u8, t, "span-y-end") ||
        std.mem.eql(u8, t, "self-y-start") || std.mem.eql(u8, t, "self-y-end") ||
        std.mem.eql(u8, t, "span-self-y-start") || std.mem.eql(u8, t, "span-self-y-end")) return 2;
    if (std.mem.eql(u8, t, "block-start") || std.mem.eql(u8, t, "block-end") ||
        std.mem.eql(u8, t, "span-block-start") || std.mem.eql(u8, t, "span-block-end")) return 3;
    if (std.mem.eql(u8, t, "inline-start") || std.mem.eql(u8, t, "inline-end") ||
        std.mem.eql(u8, t, "span-inline-start") || std.mem.eql(u8, t, "span-inline-end")) return 4;
    if (std.mem.eql(u8, t, "self-block-start") || std.mem.eql(u8, t, "self-block-end") ||
        std.mem.eql(u8, t, "span-self-block-start") || std.mem.eql(u8, t, "span-self-block-end")) return 5;
    if (std.mem.eql(u8, t, "self-inline-start") || std.mem.eql(u8, t, "self-inline-end") ||
        std.mem.eql(u8, t, "span-self-inline-start") || std.mem.eql(u8, t, "span-self-inline-end")) return 6;
    if (std.mem.eql(u8, t, "start") || std.mem.eql(u8, t, "end") ||
        std.mem.eql(u8, t, "span-start") || std.mem.eql(u8, t, "span-end")) return 7;
    if (std.mem.eql(u8, t, "self-start") || std.mem.eql(u8, t, "self-end") ||
        std.mem.eql(u8, t, "span-self-start") || std.mem.eql(u8, t, "span-self-end")) return 8;
    return 0;
}

pub fn normalizePositionArea(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const low = toLowerAlloc(alloc, raw);
    const toks = splitCssTokens(alloc, low);
    if (toks.len == 0) return low;
    if (toks.len == 1) return toks[0];
    if (toks.len != 2) return joinSlices(alloc, toks, " ");
    const k1 = toks[0];
    const k2 = toks[1];
    const g1 = normPosAreaGroup(k1);
    const g2 = normPosAreaGroup(k2);
    if (std.mem.eql(u8, k1, k2)) return k1;
    if (g1 == 10 && g2 >= 1 && g2 <= 6) return k2;
    if (g2 == 10 && g1 >= 1 && g1 <= 6) return k1;
    if ((g1 == 2 && g2 == 1) || (g1 == 4 && g2 == 3) || (g1 == 6 && g2 == 5)) {
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ k2, k1 }) catch low;
    }
    if (g1 == 9 && (g2 == 1 || g2 == 3 || g2 == 5)) {
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ k2, k1 }) catch low;
    }
    if (g2 == 9 && (g1 == 2 || g1 == 4 || g1 == 6)) {
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ k2, k1 }) catch low;
    }
    return std.fmt.allocPrint(alloc, "{s} {s}", .{ k1, k2 }) catch low;
}

fn isTryTactic(t: []const u8): bool {
    return std.mem.eql(u8, t, "flip-block") || std.mem.eql(u8, t, "flip-inline") ||
        std.mem.eql(u8, t, "flip-start") || std.mem.eql(u8, t, "flip-x") || std.mem.eql(u8, t, "flip-y");
}

fn isAreaH(t: []const u8): bool {
    const kws: [12][]const u8 = [
        "left", "right", "x-start", "x-end", "x-self-start", "x-self-end",
        "span-left", "span-right", "span-x-start", "span-x-end", "span-x-self-start", "span-x-self-end",
    ];
    for (kw of kws) if (std.mem.eql(u8, t, kw)) return true;
    return false;
}

fn isAreaV(t: []const u8): bool {
    const kws: [12][]const u8 = [
        "top", "bottom", "y-start", "y-end", "y-self-start", "y-self-end",
        "span-top", "span-bottom", "span-y-start", "span-y-end", "span-y-self-start", "span-y-self-end",
    ];
    for (kw of kws) if (std.mem.eql(u8, t, kw)) return true;
    return false;
}

fn isAreaBoth(t: []const u8): bool {
    const kws: [10][]const u8 = [
        "center", "start", "end", "self-start", "self-end",
        "span-start", "span-end", "span-self-start", "span-self-end", "span-all",
    ];
    for (kw of kws) if (std.mem.eql(u8, t, kw)) return true;
    return false;
}

fn isTryArea(t: []const u8): bool {
    return isAreaH(t) || isAreaV(t) || isAreaBoth(t);
}

pub fn normalizePositionTryFallbacks(alloc: std.mem.Allocator, val: []const u8): ([]const u8)? {
    const s = trimCss(val);
    if (s.len == 0) return null;
    if (eqlIgnoreCase(s, "none")) return "none";
    const items = splitTopLevelComma(alloc, s);
    if (items.len == 0) return null;
    let out = ManagedVec<[]const u8>.init(alloc);
    for (item of items) {
        const toks = splitCssTokens(alloc, item);
        if (toks.len == 0) return null;
        const t0l = toLowerAlloc(alloc, toks[0]);
        if (isTryArea(t0l)) {
            if (toks.len == 1) { out.push(t0l) catch {}; continue; }
            if (toks.len == 2) {
                const t1l = toLowerAlloc(alloc, toks[1]);
                if (!isTryArea(t1l)) return null;
                if ((isAreaH(t0l) && isAreaH(t1l)) || (isAreaV(t0l) && isAreaV(t1l))) return null;
                if (std.mem.eql(u8, t0l, t1l) && isAreaBoth(t0l)) { out.push(t0l) catch {}; continue; }
                if (isAreaV(t0l) || isAreaH(t1l)) {
                    out.push(std.fmt.allocPrint(alloc, "{s} {s}", .{ t1l, t0l }) catch t0l) catch {};
                } else {
                    out.push(std.fmt.allocPrint(alloc, "{s} {s}", .{ t0l, t1l }) catch t0l) catch {};
                }
                continue;
            }
            return null;
        }
        let dashed: ([]const u8)? = null;
        let tactics = ManagedVec<[]const u8>.init(alloc);
        let j: usize = 0;
        while (j < toks.len) : (j += 1) {
            if (toks[j].len > 2 && toks[j][0] == '-' && toks[j][1] == '-') {
                if (dashed != null || (j > 0 && j < toks.len - 1)) return null;
                dashed = toks[j];
            } else {
                const tkl = toLowerAlloc(alloc, toks[j]);
                if (isTryTactic(tkl)) {
                    for (prev of tactics.items) if (std.mem.eql(u8, prev, tkl)) return null;
                    tactics.push(tkl) catch {};
                } else {
                    return null;
                }
            }
        }
        if (dashed == null && tactics.items.len == 0) return null;
        let parts = ManagedVec<[]const u8>.init(alloc);
        if (d := dashed) parts.push(d) catch {};
        for (tac of tactics.items) parts.push(tac) catch {};
        out.push(joinSlices(alloc, parts.items, " ")) catch {};
    }
    return joinSlices(alloc, out.items, ", ");
}
