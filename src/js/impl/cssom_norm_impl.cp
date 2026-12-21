// src/js/impl/cssom_norm_impl.cp
// Pure CP native implementation of CSS specified value normalization, shorthand expansion,
// and shorthand serialization (migrated from src/js/shim/cssom.js lines 5676-10134).

import {
    JSContext,
    JSRuntime,
    JSValue,
    JS_TAG_STRING,
    JS_TAG_UNDEFINED,
    JS_TAG_NULL,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyUint32,
    JS_NewArray,
    JS_IsFunction,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    jsNull,
    jsUndefined,
    jsNewString,
    jsToBool,
    defineMethod,
} from "../qjs_engine.cp";

const EMPTY_STR_LIST: [0][]const u8 = [];

struct NormCtx {
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
}

// ============================================================================
// Basic String & JS Helpers
// ============================================================================

fn isCssWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C;
}

fn isHexDigit(c: u8): bool {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

fn trimCss(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && isCssWs(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && isCssWs(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn trimEndCss(s: []const u8): []const u8 {
    let end: usize = s.len;
    while (end > 0 && isCssWs(s[end - 1])) : (end -= 1) {}
    return s[0..end];
}

fn toLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let buf = alloc.alloc(u8, s.len) catch return "";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        buf[i] = std.ascii.toLower(s[i]);
    }
    return buf;
}

fn eqlIgnoreCase(a: []const u8, b: []const u8): bool {
    return std.ascii.eqlIgnoreCase(a, b);
}

fn startsWithIgnoreCase(s: []const u8, pfx: []const u8): bool {
    if (s.len < pfx.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..pfx.len], pfx);
}

fn endsWithIgnoreCase(s: []const u8, sfx: []const u8): bool {
    if (s.len < sfx.len) return false;
    return std.ascii.eqlIgnoreCase(s[s.len - sfx.len ..], sfx);
}

fn containsIgnoreCase(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn indexOfChar(s: []const u8, ch: u8): usize? {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == ch) return i;
    }
    return null;
}

fn indexOfStr(hay: []const u8, needle: []const u8): usize? {
    return std.mem.indexOf(u8, hay, needle);
}

fn indexOfStrIgnoreCase(hay: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (hay.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return i;
    }
    return null;
}

fn isAlphaAscii(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn isDigitAscii(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn isIdentChar(c: u8): bool {
    return isAlphaAscii(c) || isDigitAscii(c) || c == '-' || c == '_';
}

fn isPureAlphaHyphen(s: []const u8): bool {
    if (s.len == 0) return false;
    for (c of s) {
        if (!isAlphaAscii(c) && c != '-') return false;
    }
    return true;
}

fn isZeroToken(s: []const u8): bool {
    return std.mem.eql(u8, s, "0") || std.mem.eql(u8, s, "+0") || std.mem.eql(u8, s, "-0");
}

fn isZeroDecimalToken(s: []const u8): bool {
    let i: usize = 0;
    if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
    if (i >= s.len) return false;
    if (s[i] == '.') {
        i += 1;
        if (i >= s.len) return false;
        while (i < s.len) : (i += 1) {
            if (s[i] != '0') return false;
        }
        return true;
    }
    if (s[i] != '0') return false;
    while (i < s.len && s[i] == '0') : (i += 1) {}
    if (i == s.len) return true;
    if (s[i] != '.') return false;
    i += 1;
    if (i >= s.len) return false;
    while (i < s.len) : (i += 1) {
        if (s[i] != '0') return false;
    }
    return true;
}

fn isCssWideKeyword(s: []const u8): bool {
    return eqlIgnoreCase(s, "inherit") ||
        eqlIgnoreCase(s, "initial") ||
        eqlIgnoreCase(s, "unset") ||
        eqlIgnoreCase(s, "revert") ||
        eqlIgnoreCase(s, "revert-layer");
}

fn hasWordPrefixCI(s: []const u8, word_lparen: []const u8): bool {
    if (s.len < word_lparen.len) return false;
    let i: usize = 0;
    while (i + word_lparen.len <= s.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(s[i .. i + word_lparen.len], word_lparen)) {
            if (i == 0 || !isIdentChar(s[i - 1])) return true;
        }
    }
    return false;
}

fn jsValToAllocSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return alloc.dupe(u8, s) catch null;
}

fn callGlobalBool1(nctx: NormCtx, fn_name: [*c]const u8, arg0: []const u8): bool {
    const f = JS_GetPropertyStr(nctx.ctx, nctx.global_obj, fn_name);
    defer JS_FreeValue(nctx.ctx, f);
    if (!JS_IsFunction(nctx.ctx, f)) return false;
    const a0 = jsNewString(nctx.ctx, arg0);
    defer JS_FreeValue(nctx.ctx, a0);
    let args: [1]JSValue = [a0];
    const res = JS_Call(nctx.ctx, f, nctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(nctx.ctx, res);
    return jsToBool(nctx.ctx, res);
}

fn callGlobalBool2(nctx: NormCtx, fn_name: [*c]const u8, arg0: []const u8, arg1: []const u8): bool {
    const f = JS_GetPropertyStr(nctx.ctx, nctx.global_obj, fn_name);
    defer JS_FreeValue(nctx.ctx, f);
    if (!JS_IsFunction(nctx.ctx, f)) return false;
    const a0 = jsNewString(nctx.ctx, arg0);
    defer JS_FreeValue(nctx.ctx, a0);
    const a1 = jsNewString(nctx.ctx, arg1);
    defer JS_FreeValue(nctx.ctx, a1);
    let args: [2]JSValue = [a0, a1];
    const res = JS_Call(nctx.ctx, f, nctx.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(nctx.ctx, res);
    return jsToBool(nctx.ctx, res);
}

fn callGlobalStr1(nctx: NormCtx, fn_name: [*c]const u8, arg0: []const u8): ([]const u8)? {
    const f = JS_GetPropertyStr(nctx.ctx, nctx.global_obj, fn_name);
    defer JS_FreeValue(nctx.ctx, f);
    if (!JS_IsFunction(nctx.ctx, f)) return null;
    const a0 = jsNewString(nctx.ctx, arg0);
    defer JS_FreeValue(nctx.ctx, a0);
    let args: [1]JSValue = [a0];
    const res = JS_Call(nctx.ctx, f, nctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(nctx.ctx, res);
    if (res.tag != JS_TAG_STRING) return null;
    return jsValToAllocSlice(nctx.ctx, res, nctx.alloc);
}

fn callIsValidCssValue(nctx: NormCtx, prop: []const u8, val: []const u8): bool {
    return callGlobalBool2(nctx, "__capsurf_isValidCssValue", prop, val);
}

fn callIsValidColor(nctx: NormCtx, val: []const u8): bool {
    return callGlobalBool1(nctx, "__capsurf_isValidColor", val);
}

fn joinSlices(alloc: std.mem.Allocator, items: []const []const u8, sep: []const u8): []const u8 {
    if (items.len == 0) return "";
    let total: usize = sep.len * (items.len - 1);
    for (it of items) total += it.len;
    let buf = alloc.alloc(u8, total) catch return "";
    let pos: usize = 0;
    let idx: usize = 0;
    while (idx < items.len) : (idx += 1) {
        const it = items[idx];
        if (idx > 0) {
            std.mem.copyForwards(u8, buf[pos .. pos + sep.len], sep);
            pos += sep.len;
        }
        std.mem.copyForwards(u8, buf[pos .. pos + it.len], it);
        pos += it.len;
    }
    return buf;
}

fn joinNonEmpty(alloc: std.mem.Allocator, items: []const []const u8, sep: []const u8): []const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    for (it of items) {
        if (it.len > 0) list.append(alloc, it) catch {}
    }
    return joinSlices(alloc, list.items, sep);
}

fn splitCssTokens(alloc: std.mem.Allocator, s: []const u8): []const []const u8 {
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    let cur: std.ArrayListUnmanaged(u8) = .empty;
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            cur.append(alloc, ch) catch {};
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                cur.append(alloc, s[i]) catch {};
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            cur.append(alloc, ch) catch {};
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            cur.append(alloc, ch) catch {};
            if (isHexDigit(s[i + 1])) {
                let hex_count: usize = 0;
                while (i + 1 < s.len && hex_count < 6 && isHexDigit(s[i + 1])) {
                    i += 1;
                    cur.append(alloc, s[i]) catch {};
                    hex_count += 1;
                }
                if (i + 1 < s.len && isCssWs(s[i + 1])) {
                    i += 1;
                    cur.append(alloc, s[i]) catch {};
                }
            } else {
                i += 1;
                cur.append(alloc, s[i]) catch {};
            }
            continue;
        }
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')' && depth > 0) {
            depth -= 1;
        }
        if (depth == 0 && isCssWs(ch)) {
            if (cur.items.len > 0) {
                out.append(alloc, cur.items) catch {};
                cur = .empty;
            }
        } else {
            cur.append(alloc, ch) catch {};
        }
    }
    if (cur.items.len > 0) {
        out.append(alloc, cur.items) catch {};
    }
    return out.items;
}

fn splitTopLevelComma(alloc: std.mem.Allocator, s: []const u8): []const []const u8 {
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    let start: usize = 0;
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) { i += 1; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '\\' && i + 1 < s.len) { i += 1; continue; }
        if (ch == '(' || ch == '[' || ch == '{') depth += 1
        else if ((ch == ')' || ch == ']' || ch == '}') && depth > 0) depth -= 1
        else if (ch == ',' && depth == 0) {
            out.append(alloc, trimCss(s[start..i])) catch {};
            start = i + 1;
        }
    }
    out.append(alloc, trimCss(s[start..])) catch {};
    return out.items;
}

fn splitTopLevelSlash(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    let start: usize = 0;
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) { i += 1; continue; }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; continue; }
        if (ch == '\\' && i + 1 < s.len) { i += 1; continue; }
        if (ch == '(') depth += 1
        else if (ch == ')' && depth > 0) depth -= 1
        else if (ch == '/' && depth == 0) {
            out.append(alloc, trimCss(s[start..i])) catch {};
            start = i + 1;
        }
    }
    out.append(alloc, trimCss(s[start..])) catch {};
    return out.items;
}

fn collapse4Join(alloc: std.mem.Allocator, in_toks: []const []const u8): []const u8 {
    let n = in_toks.len;
    if (n == 4 && std.mem.eql(u8, in_toks[1], in_toks[3])) n = 3;
    if (n == 3 && std.mem.eql(u8, in_toks[0], in_toks[2])) n = 2;
    if (n == 2 && std.mem.eql(u8, in_toks[0], in_toks[1])) n = 1;
    let buf: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < n) : (i += 1) {
        if (i > 0) buf.append(alloc, ' ') catch {};
        buf.appendSlice(alloc, in_toks[i]) catch {};
    }
    return buf.items;
}

// ============================================================================
// Number Parsing & Formatting (JS-compatible)
// ============================================================================

struct ParsedNum {
    val: f64,
    end: usize,
}

fn parseNumberPrefix(s: []const u8): ParsedNum? {
    if (s.len == 0) return null;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digits = false;
    while (i < s.len && isDigitAscii(s[i])) : (i += 1) has_digits = true;
    if (i < s.len && s[i] == '.') {
        if (i + 1 < s.len && isDigitAscii(s[i + 1])) {
            i += 1;
            while (i < s.len && isDigitAscii(s[i])) : (i += 1) has_digits = true;
        } else if (has_digits) {
            i += 1;
        }
    }
    if (!has_digits) return null;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        let ei = i + 1;
        if (ei < s.len && (s[ei] == '+' || s[ei] == '-')) ei += 1;
        let exp_digits = false;
        while (ei < s.len && isDigitAscii(s[ei])) : (ei += 1) exp_digits = true;
        if (exp_digits) i = ei;
    }
    const v = std.fmt.parseFloat(f64, s[0..i]) catch return null;
    return ParsedNum{ val: v, end: i };
}

fn parseFullNumber(s: []const u8): f64? {
    if (pn := parseNumberPrefix(s)) {
        if (pn.end != s.len) return null;
        return pn.val;
    }
    return null;
}

fn formatJsNumber(alloc: std.mem.Allocator, raw_v: f64): []const u8 {
    let v = raw_v;
    if (v == 0.0) v = 0.0;
    if (std.math.isNan(v)) return "NaN";
    if (std.math.isInf(v)) return if (v < 0.0) "-Infinity" else "Infinity";
    const rounded = @round(v);
    if (@abs(v - rounded) < 1e-12 && @abs(rounded) < 9.0e15) {
        const iv = @as(i64, @intFromFloat(rounded));
        return std.fmt.allocPrint(alloc, "{d}", .{ iv }) catch "0";
    }
    return std.fmt.allocPrint(alloc, "{d}", .{ v }) catch "0";
}

fn formatFixedTrim(alloc: std.mem.Allocator, raw_v: f64, decimals: usize): []const u8 {
    const v = raw_v;
    if (std.math.isNan(v)) return "NaN";
    if (std.math.isInf(v)) return if (v < 0.0) "-Infinity" else "Infinity";
    let scale: f64 = 1.0;
    let k: usize = 0;
    while (k < decimals) : (k += 1) scale *= 10.0;
    let r = @round(v * scale) / scale;
    if (r == 0.0) r = 0.0;
    const raw = if (decimals == 8)
        (std.fmt.allocPrint(alloc, "{d:.8}", .{ r }) catch return "0")
    else if (decimals == 3)
        (std.fmt.allocPrint(alloc, "{d:.3}", .{ r }) catch return "0")
    else
        (std.fmt.allocPrint(alloc, "{d:.6}", .{ r }) catch return "0");
    if (indexOfChar(raw, '.') != null) {
        let end = raw.len;
        while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && raw[end - 1] == '.') end -= 1;
        const trimmed = raw[0..end];
        if (std.mem.eql(u8, trimmed, "-0")) return "0";
        return trimmed;
    }
    return raw;
}

struct SimpleArithParser {
    src: []const u8,
    pos: usize,

    fn skipWs(*_) {
        while (_.pos < _.src.len && isCssWs(_.src[_.pos])) _.pos += 1;
    }

    fn parseExpr(*_): f64? {
        let left = _.parseTerm() ?? return null;
        while (true) {
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const op = _.src[_.pos];
            if (op != '+' && op != '-') break;
            _.pos += 1;
            const rv = _.parseTerm();
            if (rv == null) return null;
            left = if (op == '+') (left + rv.?) else (left - rv.?);
        }
        return left;
    }

    fn parseTerm(*_): f64? {
        let left = _.parseFactor() ?? return null;
        while (true) {
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const op = _.src[_.pos];
            if (op != '*' && op != '/') break;
            _.pos += 1;
            const rv = _.parseFactor();
            if (rv == null) return null;
            left = if (op == '*') (left * rv.?) else (left / rv.?);
        }
        return left;
    }

    fn parseFactor(*_): f64? {
        _.skipWs();
        if (_.pos >= _.src.len) return null;
        if (_.src[_.pos] == '+' || _.src[_.pos] == '-') {
            const sgn: f64 = if (_.src[_.pos] == '-') -1.0 else 1.0;
            _.pos += 1;
            const inner = _.parseFactor() ?? return null;
            return sgn * inner;
        }
        if (_.src[_.pos] == '(') {
            _.pos += 1;
            const inner = _.parseExpr() ?? return null;
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
            _.pos += 1;
            return inner;
        }
        if (pn := parseNumberPrefix(_.src[_.pos..])) {
            _.pos += pn.end;
            return pn.val;
        }
        return null;
    }
}

fn evalSimpleArith(s: []const u8): f64? {
    let p = SimpleArithParser{ src: s, pos: 0 };
    const res = p.parseExpr() ?? return null;
    p.skipWs();
    if (p.pos != s.len) return null;
    return res;
}

// ============================================================================
// canonicalizeCalcToken (lines 5676-6009)
// ============================================================================

struct UnitEntry {
    unit: []const u8,
    val: f64,
}

struct LinearMap {
    items: []const UnitEntry,
}

struct UnitScaleInfo {
    canon: []const u8,
    factor: f64,
}

fn lookupUnitScale(u: []const u8): UnitScaleInfo? {
    if (std.mem.eql(u8, u, "px")) return UnitScaleInfo{ canon: "px", factor: 1.0 };
    if (std.mem.eql(u8, u, "in")) return UnitScaleInfo{ canon: "px", factor: 96.0 };
    if (std.mem.eql(u8, u, "cm")) return UnitScaleInfo{ canon: "px", factor: 96.0 / 2.54 };
    if (std.mem.eql(u8, u, "mm")) return UnitScaleInfo{ canon: "px", factor: 96.0 / 25.4 };
    if (std.mem.eql(u8, u, "q")) return UnitScaleInfo{ canon: "px", factor: 96.0 / 101.6 };
    if (std.mem.eql(u8, u, "pt")) return UnitScaleInfo{ canon: "px", factor: 96.0 / 72.0 };
    if (std.mem.eql(u8, u, "pc")) return UnitScaleInfo{ canon: "px", factor: 16.0 };
    if (std.mem.eql(u8, u, "deg")) return UnitScaleInfo{ canon: "deg", factor: 1.0 };
    if (std.mem.eql(u8, u, "rad")) return UnitScaleInfo{ canon: "deg", factor: 180.0 / std.math.pi };
    if (std.mem.eql(u8, u, "grad")) return UnitScaleInfo{ canon: "deg", factor: 0.9 };
    if (std.mem.eql(u8, u, "turn")) return UnitScaleInfo{ canon: "deg", factor: 360.0 };
    if (std.mem.eql(u8, u, "s")) return UnitScaleInfo{ canon: "s", factor: 1.0 };
    if (std.mem.eql(u8, u, "ms")) return UnitScaleInfo{ canon: "s", factor: 0.001 };
    if (std.mem.eql(u8, u, "hz")) return UnitScaleInfo{ canon: "hz", factor: 1.0 };
    if (std.mem.eql(u8, u, "khz")) return UnitScaleInfo{ canon: "hz", factor: 1000.0 };
    if (std.mem.eql(u8, u, "dppx")) return UnitScaleInfo{ canon: "dppx", factor: 1.0 };
    if (std.mem.eql(u8, u, "x")) return UnitScaleInfo{ canon: "dppx", factor: 1.0 };
    if (std.mem.eql(u8, u, "dpi")) return UnitScaleInfo{ canon: "dppx", factor: 1.0 / 96.0 };
    if (std.mem.eql(u8, u, "dpcm")) return UnitScaleInfo{ canon: "dppx", factor: 2.54 / 96.0 };
    return null;
}

const MATH_FN_NAMES: [21][]const u8 = [
    "calc", "min", "max", "clamp", "abs", "sign", "round", "mod", "rem",
    "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt", "hypot", "log", "exp",
];

fn matchMathFnPrefix(s: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < MATH_FN_NAMES.len) : (i += 1) {
        if (startsWithIgnoreCase(s, MATH_FN_NAMES[i])) {
            let p = MATH_FN_NAMES[i].len;
            while (p < s.len && isCssWs(s[p])) : (p += 1) {}
            if (p < s.len && s[p] == '(') return MATH_FN_NAMES[i];
        }
    }
    return null;
}

fn isMathTopPrefix(s: []const u8): bool {
    for (fn_name of MATH_FN_NAMES) {
        if (startsWithIgnoreCase(s, fn_name) && s.len > fn_name.len && s[fn_name.len] == '(') return true;
    }
    return false;
}

fn addLinearMaps(alloc: std.mem.Allocator, a: []const UnitEntry, b: []const UnitEntry, sgn: f64): []const UnitEntry {
    let res: std.ArrayListUnmanaged(UnitEntry) = .empty;
    for (ea of a) res.append(alloc, ea) catch {};
    for (eb of b) {
        let found = false;
        for (*er of res.items) {
            if (std.mem.eql(u8, er.unit, eb.unit)) {
                er.val += sgn * eb.val;
                found = true;
                break;
            }
        }
        if (!found) {
            res.append(alloc, UnitEntry{ unit: eb.unit, val: sgn * eb.val }) catch {};
        }
    }
    return res.items;
}

fn scaleLinearMap(alloc: std.mem.Allocator, m: []const UnitEntry, k: f64): []const UnitEntry {
    let res: std.ArrayListUnmanaged(UnitEntry) = .empty;
    for (e of m) {
        res.append(alloc, UnitEntry{ unit: e.unit, val: e.val * k }) catch {};
    }
    return res.items;
}

fn mulLinearMaps(alloc: std.mem.Allocator, a: []const UnitEntry, b: []const UnitEntry): ([]const UnitEntry)? {
    if (a.len == 1 && a[0].unit.len == 0) return scaleLinearMap(alloc, b, a[0].val);
    if (b.len == 1 && b[0].unit.len == 0) return scaleLinearMap(alloc, a, b[0].val);
    return null;
}

fn getSingleUnitEntry(m: []const UnitEntry): UnitEntry? {
    if (m.len != 1) return null;
    return m[0];
}

fn makeSingleUnitList(alloc: std.mem.Allocator, u: []const u8, v: f64): ([]const UnitEntry)? {
    let arr = alloc.alloc(UnitEntry, 1) catch return null;
    arr[0] = UnitEntry{ unit: u, val: v };
    return arr;
}

fn formatNonFiniteUnit(alloc: std.mem.Allocator, v: f64, unit: []const u8): []const u8 {
    const sym = if (std.math.isNan(v)) "NaN" else if (v < 0.0) "-infinity" else "infinity";
    if (unit.len > 0) return std.fmt.allocPrint(alloc, "{s} * 1{s}", .{ sym, unit }) catch sym;
    return sym;
}

struct FmtEntry {
    unit: []const u8,
    val: f64,
    non_finite: bool,
}

fn formatLinearMap(alloc: std.mem.Allocator, combined: []const UnitEntry, wrap_calc: bool): []const u8 {
    let entries: std.ArrayListUnmanaged(FmtEntry) = .empty;
    let has_px = false;
    for (e of combined) {
        if (std.mem.eql(u8, e.unit, "px")) has_px = true;
        if (!std.math.isFinite(e.val)) {
            entries.append(alloc, FmtEntry{ unit: e.unit, val: e.val, non_finite: true }) catch {};
        } else {
            let r = @round(e.val * 1000000.0) / 1000000.0;
            if (r == 0.0) r = 0.0;
            if (r != 0.0 || combined.len == 1 || std.mem.eql(u8, e.unit, "%") || std.mem.eql(u8, e.unit, "px") || std.mem.eql(u8, e.unit, "deg")) {
                entries.append(alloc, FmtEntry{ unit: e.unit, val: r, non_finite: false }) catch {};
            }
        }
    }
    if (entries.items.len == 0) {
        entries.append(alloc, FmtEntry{ unit: if (has_px) "px" else "", val: 0.0, non_finite: false }) catch {};
    }
    let i: usize = 0;
    while (i < entries.items.len) : (i += 1) {
        let j: usize = i + 1;
        while (j < entries.items.len) : (j += 1) {
            const a = entries.items[i];
            const b = entries.items[j];
            const ra: i32 = if (a.unit.len == 0) 0 else if (std.mem.eql(u8, a.unit, "%")) 1 else 2;
            const rb: i32 = if (b.unit.len == 0) 0 else if (std.mem.eql(u8, b.unit, "%")) 1 else 2;
            const swap = if (ra != rb) (rb < ra) else (std.mem.order(u8, b.unit, a.unit) == .lt);
            if (swap) {
                entries.items[i] = b;
                entries.items[j] = a;
            }
        }
    }
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let idx: usize = 0;
    while (idx < entries.items.len) : (idx += 1) {
        const e = entries.items[idx];
        if (e.non_finite) {
            const nf = formatNonFiniteUnit(alloc, e.val, e.unit);
            if (idx == 0) {
                out.appendSlice(alloc, nf) catch {};
            } else if (nf.len > 0 && nf[0] == '-') {
                out.appendSlice(alloc, " - ") catch {};
                out.appendSlice(alloc, nf[1..]) catch {};
            } else {
                out.appendSlice(alloc, " + ") catch {};
                out.appendSlice(alloc, nf) catch {};
            }
        } else {
            const abs_str = formatFixedTrim(alloc, @abs(e.val), 6);
            if (idx == 0) {
                if (e.val < 0.0) out.append(alloc, '-') catch {};
                out.appendSlice(alloc, abs_str) catch {};
                out.appendSlice(alloc, e.unit) catch {};
            } else {
                out.appendSlice(alloc, if (e.val < 0.0) " - " else " + ") catch {};
                out.appendSlice(alloc, abs_str) catch {};
                out.appendSlice(alloc, e.unit) catch {};
            }
        }
    }
    if (wrap_calc) {
        return std.fmt.allocPrint(alloc, "calc({s})", .{ out.items }) catch out.items;
    }
    return out.items;
}

struct CalcParser {
    alloc: std.mem.Allocator,
    src: []const u8,
    pos: usize,

    fn skipWs(*_) {
        while (_.pos < _.src.len && isCssWs(_.src[_.pos])) _.pos += 1;
    }

    fn parseExpr(*_): LinearMap? {
        let left = (_.parseTerm() ?? return null).items;
        let empty_ue: [0]UnitEntry = [];
        let right: []const UnitEntry = empty_ue[0..0];
        while (true) {
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const op = _.src[_.pos];
            if (op != '+' && op != '-') break;
            _.pos += 1;
            right = (_.parseTerm() ?? return null).items;
            left = addLinearMaps(_.alloc, left, right, if (op == '-') -1.0 else 1.0);
        }
        return LinearMap{ items: left };
    }

    fn parseTerm(*_): LinearMap? {
        let left = (_.parseFactor() ?? return null).items;
        let empty_ue: [0]UnitEntry = [];
        let right: []const UnitEntry = empty_ue[0..0];
        while (true) {
            _.skipWs();
            if (_.pos >= _.src.len) break;
            const op = _.src[_.pos];
            if (op != '*' && op != '/') break;
            _.pos += 1;
            right = (_.parseFactor() ?? return null).items;
            if (op == '*') {
                left = mulLinearMaps(_.alloc, left, right) ?? return null;
            } else {
                if (right.len != 1 || right[0].unit.len != 0) return null;
                left = scaleLinearMap(_.alloc, left, 1.0 / right[0].val);
            }
        }
        return LinearMap{ items: left };
    }

    fn parseFactor(*_): LinearMap? {
        _.skipWs();
        if (_.pos >= _.src.len) return null;
        if (_.src[_.pos] == '+' || _.src[_.pos] == '-') {
            const next_is_num = (_.pos + 1 < _.src.len) && (isDigitAscii(_.src[_.pos + 1]) || _.src[_.pos + 1] == '.');
            if (!next_is_num) {
                const sgn: f64 = if (_.src[_.pos] == '-') -1.0 else 1.0;
                _.pos += 1;
                const inner = (_.parseFactor() ?? return null).items;
                return LinearMap{ items: scaleLinearMap(_.alloc, inner, sgn) };
            }
        }
        if (fn_name := matchMathFnPrefix(_.src[_.pos..])) {
            _.pos += fn_name.len;
            _.skipWs();
            if (_.pos < _.src.len && _.src[_.pos] == '(') _.pos += 1;
            let round_strat: u8 = 0; // 0=nearest, 1=up, 2=down, 3=to-zero
            if (std.mem.eql(u8, fn_name, "round")) {
                _.skipWs();
                const strat_rest = _.src[_.pos..];
                const strats: [4][]const u8 = [ "nearest", "up", "down", "to-zero" ];
                let si: usize = 0;
                while (si < strats.len) : (si += 1) {
                    const sk = strats[si];
                    if (startsWithIgnoreCase(strat_rest, sk)) {
                        let after = _.pos + sk.len;
                        while (after < _.src.len && isCssWs(_.src[after])) : (after += 1) {}
                        if (after < _.src.len && _.src[after] == ',') {
                            round_strat = @as(u8, @intCast(si));
                            _.pos = after + 1;
                            break;
                        }
                    }
                }
            }
            let args: std.ArrayListUnmanaged([]const UnitEntry) = .empty;
            while (_.pos < _.src.len) {
                const arg = (_.parseExpr() ?? return null).items;
                args.append(_.alloc, arg) catch {};
                _.skipWs();
                if (_.pos < _.src.len && _.src[_.pos] == ',') { _.pos += 1; continue; }
                if (_.pos < _.src.len && _.src[_.pos] == ')') { _.pos += 1; break; }
                return null;
            }
            if (std.mem.eql(u8, fn_name, "calc")) {
                return if (args.items.len == 1) LinearMap{ items: args.items[0] } else null;
            }
            if (std.mem.eql(u8, fn_name, "abs")) {
                if (args.items.len != 1) return null;
                const su = getSingleUnitEntry(args.items[0]) ?? return null;
                return LinearMap{ items: makeSingleUnitList(_.alloc, su.unit, @abs(su.val)) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "sign")) {
                if (args.items.len != 1) return null;
                const su = getSingleUnitEntry(args.items[0]) ?? return null;
                const sv: f64 = if (std.math.isNan(su.val)) std.math.nan(f64) else if (su.val > 0.0) 1.0 else if (su.val < 0.0) -1.0 else if (std.math.signbit(su.val)) @as(f64, -0.0) else 0.0;
                return LinearMap{ items: makeSingleUnitList(_.alloc, "", sv) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "sin") || std.mem.eql(u8, fn_name, "cos") || std.mem.eql(u8, fn_name, "tan")) {
                if (args.items.len != 1) return null;
                const su = getSingleUnitEntry(args.items[0]) ?? return null;
                if (su.unit.len != 0 && !std.mem.eql(u8, su.unit, "deg")) return null;
                const rad = if (std.mem.eql(u8, su.unit, "deg")) (su.val * std.math.pi / 180.0) else su.val;
                const r = if (std.mem.eql(u8, fn_name, "sin")) @sin(rad) else if (std.mem.eql(u8, fn_name, "cos")) @cos(rad) else @tan(rad);
                return LinearMap{ items: makeSingleUnitList(_.alloc, "", r) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "asin") || std.mem.eql(u8, fn_name, "acos") || std.mem.eql(u8, fn_name, "atan")) {
                if (args.items.len != 1) return null;
                const su = getSingleUnitEntry(args.items[0]) ?? return null;
                if (su.unit.len != 0) return null;
                const rad = if (std.mem.eql(u8, fn_name, "asin")) std.math.asin(su.val) else if (std.mem.eql(u8, fn_name, "acos")) std.math.acos(su.val) else std.math.atan(su.val);
                return LinearMap{ items: makeSingleUnitList(_.alloc, "deg", rad * 180.0 / std.math.pi) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "atan2")) {
                if (args.items.len != 2) return null;
                const y = getSingleUnitEntry(args.items[0]) ?? return null;
                const x = getSingleUnitEntry(args.items[1]) ?? return null;
                if (!std.mem.eql(u8, y.unit, x.unit)) return null;
                return LinearMap{ items: makeSingleUnitList(_.alloc, "deg", std.math.atan2(y.val, x.val) * 180.0 / std.math.pi) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "pow")) {
                if (args.items.len != 2) return null;
                const a = getSingleUnitEntry(args.items[0]) ?? return null;
                const b = getSingleUnitEntry(args.items[1]) ?? return null;
                if (a.unit.len != 0 || b.unit.len != 0) return null;
                return LinearMap{ items: makeSingleUnitList(_.alloc, "", std.math.pow(f64, a.val, b.val)) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "sqrt") || std.mem.eql(u8, fn_name, "exp")) {
                if (args.items.len != 1) return null;
                const su = getSingleUnitEntry(args.items[0]) ?? return null;
                if (su.unit.len != 0) return null;
                const r = if (std.mem.eql(u8, fn_name, "sqrt")) @sqrt(su.val) else @exp(su.val);
                return LinearMap{ items: makeSingleUnitList(_.alloc, "", r) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "log")) {
                if (args.items.len < 1 || args.items.len > 2) return null;
                const a = getSingleUnitEntry(args.items[0]) ?? return null;
                if (a.unit.len != 0) return null;
                if (args.items.len == 1) return LinearMap{ items: makeSingleUnitList(_.alloc, "", @log(a.val)) ?? return null };
                const b = getSingleUnitEntry(args.items[1]) ?? return null;
                if (b.unit.len != 0) return null;
                return LinearMap{ items: makeSingleUnitList(_.alloc, "", @log(a.val) / @log(b.val)) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "hypot")) {
                if (args.items.len == 0) return null;
                const first = getSingleUnitEntry(args.items[0]) ?? return null;
                let sum_sq: f64 = first.val * first.val;
                let ai: usize = 1;
                while (ai < args.items.len) : (ai += 1) {
                    const s = getSingleUnitEntry(args.items[ai]) ?? return null;
                    if (!std.mem.eql(u8, s.unit, first.unit)) return null;
                    sum_sq += s.val * s.val;
                }
                return LinearMap{ items: makeSingleUnitList(_.alloc, first.unit, @sqrt(sum_sq)) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "min") || std.mem.eql(u8, fn_name, "max") || std.mem.eql(u8, fn_name, "clamp")) {
                if (args.items.len == 0) return null;
                if (std.mem.eql(u8, fn_name, "clamp") && args.items.len != 3) return null;
                const first = getSingleUnitEntry(args.items[0]) ?? return null;
                if (std.mem.eql(u8, fn_name, "clamp")) {
                    const v1 = getSingleUnitEntry(args.items[1]) ?? return null;
                    const v2 = getSingleUnitEntry(args.items[2]) ?? return null;
                    if (!std.mem.eql(u8, v1.unit, first.unit) || !std.mem.eql(u8, v2.unit, first.unit)) return null;
                    const clamped = cssMaxF64(first.val, cssMinF64(v1.val, v2.val));
                    return LinearMap{ items: makeSingleUnitList(_.alloc, first.unit, clamped) ?? return null };
                }
                let r = first.val;
                let ai: usize = 1;
                while (ai < args.items.len) : (ai += 1) {
                    const s = getSingleUnitEntry(args.items[ai]) ?? return null;
                    if (!std.mem.eql(u8, s.unit, first.unit)) return null;
                    if (args.items.len > 1 && std.mem.eql(u8, first.unit, "%")) return null;
                    r = if (std.mem.eql(u8, fn_name, "min")) cssMinF64(r, s.val) else cssMaxF64(r, s.val);
                }
                return LinearMap{ items: makeSingleUnitList(_.alloc, first.unit, r) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "round")) {
                if (args.items.len < 1 || args.items.len > 2) return null;
                const a = getSingleUnitEntry(args.items[0]) ?? return null;
                let step_val: f64 = 1.0;
                if (args.items.len == 2) {
                    const b = getSingleUnitEntry(args.items[1]) ?? return null;
                    if (!std.mem.eql(u8, a.unit, b.unit)) return null;
                    step_val = b.val;
                } else {
                    if (a.unit.len != 0) return null;
                }
                const step = @abs(step_val);
                let r: f64 = 0.0;
                if (step == 0.0 || std.math.isNan(a.val) || std.math.isNan(step)) {
                    r = std.math.nan(f64);
                } else if (std.math.isInf(a.val) && std.math.isInf(step)) {
                    r = std.math.nan(f64);
                } else if (std.math.isInf(a.val)) {
                    r = a.val;
                } else if (std.math.isInf(step)) {
                    const neg_zero = @as(f64, -0.0);
                    r = if (round_strat == 1) (if (a.val > 0.0) std.math.inf(f64) else if (a.val < 0.0 || std.math.signbit(a.val)) neg_zero else 0.0)
                        else if (round_strat == 2) (if (a.val < 0.0) -std.math.inf(f64) else if (std.math.signbit(a.val)) neg_zero else 0.0)
                        else (if (a.val < 0.0 || std.math.signbit(a.val)) neg_zero else 0.0);
                } else {
                    const q = a.val / step;
                    r = switch (round_strat) {
                        1 => @ceil(q) * step,
                        2 => @floor(q) * step,
                        3 => @trunc(q) * step,
                        else => @floor(q + 0.5) * step,
                    };
                }
                return LinearMap{ items: makeSingleUnitList(_.alloc, a.unit, r) ?? return null };
            }
            if (std.mem.eql(u8, fn_name, "mod") || std.mem.eql(u8, fn_name, "rem")) {
                if (args.items.len != 2) return null;
                const a = getSingleUnitEntry(args.items[0]) ?? return null;
                const b = getSingleUnitEntry(args.items[1]) ?? return null;
                if (!std.mem.eql(u8, a.unit, b.unit)) return null;
                let r: f64 = 0.0;
                if (b.val == 0.0 || !std.math.isFinite(a.val) || std.math.isNan(b.val)) {
                    r = std.math.nan(f64);
                } else if (std.mem.eql(u8, fn_name, "mod")) {
                    r = a.val - b.val * @floor(a.val / b.val);
                    if (r == 0.0) r = if (std.math.signbit(b.val)) -0.0 else 0.0;
                } else {
                    r = a.val - b.val * @trunc(a.val / b.val);
                    if (r == 0.0) r = if (std.math.signbit(a.val)) -0.0 else 0.0;
                }
                return LinearMap{ items: makeSingleUnitList(_.alloc, a.unit, r) ?? return null };
            }
            return null;
        }
        if (_.src[_.pos] == '(') {
            _.pos += 1;
            const inner = _.parseExpr() ?? return null;
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
            _.pos += 1;
            return inner;
        }
        const rest = _.src[_.pos..];
        const consts: [4][]const u8 = [ "infinity", "nan", "pi", "e" ];
        for (ck of consts) {
            if (startsWithIgnoreCase(rest, ck)) {
                if (rest.len == ck.len || !isIdentChar(rest[ck.len])) {
                    _.pos += ck.len;
                    const cv: f64 = if (std.mem.eql(u8, ck, "pi")) std.math.pi
                        else if (std.mem.eql(u8, ck, "e")) std.math.e
                        else if (std.mem.eql(u8, ck, "infinity")) std.math.inf(f64)
                        else std.math.nan(f64);
                    return LinearMap{ items: makeSingleUnitList(_.alloc, "", cv) ?? return null };
                }
            }
        }
        const pn = parseNumberPrefix(rest) ?? return null;
        _.pos += pn.end;
        let u_end = _.pos;
        while (u_end < _.src.len && (isAlphaAscii(_.src[u_end]) || _.src[u_end] == '%')) : (u_end += 1) {}
        let unit = toLowerAlloc(_.alloc, _.src[_.pos..u_end]);
        _.pos = u_end;
        let scaled = pn.val;
        if (info := lookupUnitScale(unit)) {
            unit = info.canon;
            scaled = pn.val * info.factor;
        }
        return LinearMap{ items: makeSingleUnitList(_.alloc, unit, scaled) ?? return null };
    }
}

fn parseLinearSrc(alloc: std.mem.Allocator, src: []const u8): LinearMap? {
    let p = CalcParser{ alloc: alloc, src: src, pos: 0 };
    const combined = p.parseExpr() ?? return null;
    p.skipWs();
    if (p.pos != src.len) return null;
    return combined;
}

fn padCalcClosingParens(alloc: std.mem.Allocator, raw_t: []const u8): []const u8 {
    if (!isMathTopPrefix(raw_t)) return raw_t;
    let bal: i32 = 0;
    for (ch of raw_t) {
        if (ch == '(') bal += 1
        else if (ch == ')') bal -= 1;
    }
    if (bal <= 0) return raw_t;
    const extra = @as(usize, @intCast(bal));
    let buf = alloc.alloc(u8, raw_t.len + extra) catch return raw_t;
    std.mem.copyForwards(u8, buf[0..raw_t.len], raw_t);
    let k: usize = 0;
    while (k < extra) : (k += 1) buf[raw_t.len + k] = ')';
    return buf;
}

struct CalcSumTerm {
    neg: bool,
    src: []const u8,
}

struct CalcProdFactor {
    is_div: bool,
    src: []const u8,
}

fn stripOuterCalcParens(raw: []const u8): []const u8 {
    let s = trimCss(raw);
    while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
        let d: i32 = 0;
        let i: usize = 0;
        let enclosed = true;
        while (i < s.len) : (i += 1) {
            if (s[i] == '(') d += 1
            else if (s[i] == ')') {
                d -= 1;
                if (d == 0 && i + 1 < s.len) {
                    enclosed = false;
                    break;
                }
            }
        }
        if (!enclosed || d != 0) break;
        s = trimCss(s[1 .. s.len - 1]);
    }
    return s;
}

fn hasTopLevelAddSub(s: []const u8): bool {
    let d: i32 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') d += 1
        else if (s[i] == ')' && d > 0) d -= 1
        else if (d == 0 && (s[i] == '+' || s[i] == '-') && i > 0 && isCssWs(s[i - 1]) && i + 1 < s.len && isCssWs(s[i + 1])) {
            return true;
        }
    }
    return false;
}

fn splitTopLevelAddSub(alloc: std.mem.Allocator, s: []const u8): []const CalcSumTerm {
    let out: std.ArrayListUnmanaged(CalcSumTerm) = .empty;
    let d: i32 = 0;
    let start: usize = 0;
    let cur_neg = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') d += 1
        else if (s[i] == ')' && d > 0) d -= 1
        else if (d == 0 && (s[i] == '+' || s[i] == '-') && i > 0 && isCssWs(s[i - 1]) && i + 1 < s.len && isCssWs(s[i + 1])) {
            const part = trimCss(s[start..i]);
            if (part.len > 0) out.append(alloc, CalcSumTerm{ neg: cur_neg, src: part }) catch {};
            cur_neg = s[i] == '-';
            start = i + 1;
        }
    }
    const last = trimCss(s[start..]);
    if (last.len > 0) out.append(alloc, CalcSumTerm{ neg: cur_neg, src: last }) catch {};
    return out.items;
}

fn splitTopLevelMulDiv(alloc: std.mem.Allocator, s: []const u8): []const CalcProdFactor {
    let out: std.ArrayListUnmanaged(CalcProdFactor) = .empty;
    let d: i32 = 0;
    let start: usize = 0;
    let cur_div = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') d += 1
        else if (s[i] == ')' && d > 0) d -= 1
        else if (d == 0 && (s[i] == '*' || s[i] == '/')) {
            const part = trimCss(s[start..i]);
            if (part.len > 0) out.append(alloc, CalcProdFactor{ is_div: cur_div, src: part }) catch {};
            cur_div = s[i] == '/';
            start = i + 1;
        }
    }
    const last = trimCss(s[start..]);
    if (last.len > 0) out.append(alloc, CalcProdFactor{ is_div: cur_div, src: last }) catch {};
    return out.items;
}

fn cssMinF64(a: f64, b: f64): f64 {
    if (std.math.isNan(a) || std.math.isNan(b)) return std.math.nan(f64);
    if (a == 0.0 && b == 0.0) return if (std.math.signbit(a) || std.math.signbit(b)) -0.0 else 0.0;
    return if (a < b) a else b;
}

fn cssMaxF64(a: f64, b: f64): f64 {
    if (std.math.isNan(a) || std.math.isNan(b)) return std.math.nan(f64);
    if (a == 0.0 && b == 0.0) return if (std.math.signbit(a) && std.math.signbit(b)) -0.0 else 0.0;
    return if (a > b) a else b;
}

fn isSingleTopLevelMathCall(s: []const u8): bool {
    if (!isMathTopPrefix(s)) return false;
    const open_opt = indexOfChar(s, '(');
    if (open_opt == null || s[s.len - 1] != ')') return false;
    let d: i32 = 0;
    let i: usize = open_opt.?;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') d += 1
        else if (s[i] == ')') {
            d -= 1;
            if (d == 0) return i == s.len - 1;
        }
    }
    return false;
}

fn normalizeSiblingFnCall(s: []const u8): ([]const u8)? {
    const t = trimCss(s);
    if (t.len < 14 || t[t.len - 1] != ')') return null;
    if (startsWithIgnoreCase(t, "sibling-index(")) {
        if (trimCss(t[14 .. t.len - 1]).len == 0) return "sibling-index()";
    } else if (startsWithIgnoreCase(t, "sibling-count(")) {
        if (trimCss(t[14 .. t.len - 1]).len == 0) return "sibling-count()";
    }
    return null;
}

fn collectProdFactors(alloc: std.mem.Allocator, raw: []const u8, coeff: *f64, has_num_factor: *bool, unit_factors: *std.ArrayListUnmanaged(UnitEntry), non_num: *std.ArrayListUnmanaged([]const u8), ok: *bool) {
    if (!ok.*) return;
    const factors = splitTopLevelMulDiv(alloc, trimCss(raw));
    if (factors.len == 0) {
        ok.* = false;
        return;
    }
    for (fac of factors) {
        if (fac.is_div) {
            const stripped = stripOuterCalcParens(fac.src);
            if (pm := parseLinearSrc(alloc, stripped)) {
                if (su := getSingleUnitEntry(pm.items)) {
                    if (su.unit.len == 0 && su.val != 0.0) {
                        coeff.* /= su.val;
                        has_num_factor.* = true;
                        continue;
                    }
                }
            }
            ok.* = false;
            return;
        }
        const tr = trimCss(fac.src);
        const stripped = stripOuterCalcParens(tr);
        if (sib := normalizeSiblingFnCall(stripped)) {
            non_num.append(alloc, sib) catch {};
            continue;
        }
        if (pm := parseLinearSrc(alloc, stripped)) {
            if (su := getSingleUnitEntry(pm.items)) {
                if (su.unit.len == 0) {
                    coeff.* *= su.val;
                    has_num_factor.* = true;
                    continue;
                }
                unit_factors.append(alloc, su) catch {};
                continue;
            }
        }
        if (tr.len >= 2 && tr[0] == '(' && tr[tr.len - 1] == ')' && stripped.len < tr.len) {
            if (!hasTopLevelAddSub(stripped)) {
                collectProdFactors(alloc, stripped, coeff, has_num_factor, unit_factors, non_num, ok);
                continue;
            }
            const wrapped = std.fmt.allocPrint(alloc, "calc({s})", .{ stripped }) catch stripped;
            const norm = canonicalizeCalcToken(alloc, wrapped);
            if (startsWithIgnoreCase(norm, "calc(") && norm.len > 6 && norm[norm.len - 1] == ')') {
                const inner = trimCss(norm[5 .. norm.len - 1]);
                non_num.append(alloc, std.fmt.allocPrint(alloc, "({s})", .{ inner }) catch tr) catch {};
            } else {
                non_num.append(alloc, tr) catch {};
            }
            continue;
        }
        if (isMathTopPrefix(stripped)) {
            const sub = canonicalizeCalcToken(alloc, stripped);
            if (startsWithIgnoreCase(sub, "calc(") && sub.len > 6 && sub[sub.len - 1] == ')') {
                const inner = trimCss(sub[5 .. sub.len - 1]);
                if (hasTopLevelAddSub(inner)) {
                    non_num.append(alloc, std.fmt.allocPrint(alloc, "({s})", .{ inner }) catch sub) catch {};
                } else {
                    non_num.append(alloc, inner) catch {};
                }
            } else {
                non_num.append(alloc, sub) catch {};
            }
        } else {
            non_num.append(alloc, stripped) catch {};
        }
    }
}

fn mergeLinearSum(alloc: std.mem.Allocator, sum_list: *std.ArrayListUnmanaged(UnitEntry), items: []const UnitEntry, sgn: f64) {
    const merged = addLinearMaps(alloc, sum_list.items, items, sgn);
    sum_list.clearRetainingCapacity();
    sum_list.appendSlice(alloc, merged) catch {};
}

fn hasTopLevelMul(s: []const u8): bool {
    let depth: i32 = 0;
    for (ch of s) {
        if (ch == '(') depth += 1
        else if (ch == ')' && depth > 0) depth -= 1
        else if (depth == 0 && ch == '*') return true;
    }
    return false;
}

fn simplifyCalcProduct(alloc: std.mem.Allocator, raw: []const u8): ([]const u8)? {
    let coeff: f64 = 1.0;
    let has_num_factor = false;
    let unit_factors: std.ArrayListUnmanaged(UnitEntry) = .empty;
    let non_num: std.ArrayListUnmanaged([]const u8) = .empty;
    let ok = true;
    collectProdFactors(alloc, raw, &coeff, &has_num_factor, &unit_factors, &non_num, &ok);
    if (!ok || (unit_factors.items.len == 0 && non_num.items.len == 0)) return null;
    if (unit_factors.items.len == 1 && (has_num_factor || @abs(coeff - 1.0) > 1e-12 || std.math.isNan(coeff) || std.math.isInf(coeff))) {
        unit_factors.items[0].val *= coeff;
        coeff = 1.0;
        has_num_factor = false;
    }
    let buf: std.ArrayListUnmanaged(u8) = .empty;
    const preserve_one = has_num_factor && hasTopLevelMul(stripOuterCalcParens(raw)) && unit_factors.items.len == 0 && non_num.items.len > 0;
    const has_coeff = @abs(coeff - 1.0) > 1e-12 || std.math.isNan(coeff) || std.math.isInf(coeff) || preserve_one;
    let wrote = false;
    if (has_coeff) {
        buf.appendSlice(alloc, formatFixedTrim(alloc, coeff, 6)) catch {};
        wrote = true;
    }
    for (uf of unit_factors.items) {
        if (wrote) buf.appendSlice(alloc, " * ") catch {};
        let one_entry: [1]UnitEntry = [ uf ];
        buf.appendSlice(alloc, formatLinearMap(alloc, one_entry[0..], false)) catch {};
        wrote = true;
    }
    for (nn of non_num.items) {
        if (wrote) buf.appendSlice(alloc, " * ") catch {};
        buf.appendSlice(alloc, nn) catch {};
        wrote = true;
    }
    return buf.items;
}

fn isRandomOptToken(raw_tok: []const u8): bool {
    const t = trimCss(raw_tok);
    if (t.len == 0) return false;
    if (startsWithIgnoreCase(t, "fixed") && t.len > 5 && isCssWs(t[5])) return true;
    let i: usize = 0;
    while (i < t.len && !isCssWs(t[i])) : (i += 1) {
        if (t[i] == '\\' && i + 1 < t.len) i += 1;
    }
    const first = t[0..i];
    if (first.len >= 2 && first[0] == '-' && first[1] == '-') return true;
    if (first.len >= 3 && startsWithIgnoreCase(first, "ua-")) return true;
    return eqlIgnoreCase(first, "auto") ||
        eqlIgnoreCase(first, "element-scoped") ||
        eqlIgnoreCase(first, "property-scoped") ||
        eqlIgnoreCase(first, "property-index-scoped");
}

fn normRandomArgExpr(alloc: std.mem.Allocator, raw_arg: []const u8): []const u8 {
    const s = trimCss(raw_arg);
    if (s.len == 0) return s;
    if (hasWordPrefixCI(s, "random(") || hasWordPrefixCI(s, "var(") || hasWordPrefixCI(s, "inherit(")) {
        return s;
    }
    let has_op = false;
    let has_angle_or_time = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '*' || s[i] == '/' || (s[i] == '+' && i > 0) || (s[i] == '-' && i > 0 && isCssWs(s[i - 1]))) {
            has_op = true;
            break;
        }
    }
    const sl = toLowerAlloc(alloc, s);
    if (std.mem.endsWith(u8, sl, "turn") || std.mem.endsWith(u8, sl, "grad") || std.mem.endsWith(u8, sl, "rad") || std.mem.endsWith(u8, sl, "ms")) {
        has_angle_or_time = true;
    }
    if (!has_op && !has_angle_or_time) return s;
    const wrapped = std.fmt.allocPrint(alloc, "calc({s})", .{s}) catch return s;
    const norm = canonicalizeCalcToken(alloc, wrapped);
    if (startsWithIgnoreCase(norm, "calc(") && norm.len > 6 && norm[norm.len - 1] == ')') {
        const inner = trimCss(norm[5 .. norm.len - 1]);
        if (inner.len > 0) return inner;
    }
    return s;
}

fn normalizeSingleRandomCall(alloc: std.mem.Allocator, prop: []const u8, inside: []const u8, rand_idx: *usize): []const u8 {
    let parts: std.ArrayListUnmanaged([]const u8) = .empty;
    let p_depth: i32 = 0;
    let b_depth: i32 = 0;
    let in_q: u8 = 0;
    let seg_start: usize = 0;
    let i: usize = 0;
    while (i < inside.len) : (i += 1) {
        const ch = inside[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < inside.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '\\' && i + 1 < inside.len) { i += 1; continue; }
        if (ch == '"' || ch == '\'') { in_q = ch; }
        else if (ch == '(') { p_depth += 1; }
        else if (ch == ')') { if (p_depth > 0) p_depth -= 1; }
        else if (ch == '{') { b_depth += 1; }
        else if (ch == '}') { if (b_depth > 0) b_depth -= 1; }
        else if (ch == ',' && p_depth == 0 && b_depth == 0) {
            parts.append(alloc, inside[seg_start..i]) catch {};
            seg_start = i + 1;
        }
    }
    parts.append(alloc, inside[seg_start..]) catch {};
    if (parts.items.len < 2 || parts.items.len > 4) {
        return std.fmt.allocPrint(alloc, "random({s})", .{inside}) catch inside;
    }

    let has_opt = false;
    let opt_raw: []const u8 = "";
    let min_raw: []const u8 = "";
    let max_raw: []const u8 = "";
    let has_step = false;
    let step_raw: []const u8 = "";
    if (parts.items.len == 2) {
        min_raw = trimCss(parts.items[0]);
        max_raw = trimCss(parts.items[1]);
    } else if (parts.items.len == 4) {
        has_opt = true;
        opt_raw = trimCss(parts.items[0]);
        min_raw = trimCss(parts.items[1]);
        max_raw = trimCss(parts.items[2]);
        has_step = true;
        step_raw = trimCss(parts.items[3]);
    } else {
        if (isRandomOptToken(parts.items[0])) {
            has_opt = true;
            opt_raw = trimCss(parts.items[0]);
            min_raw = trimCss(parts.items[1]);
            max_raw = trimCss(parts.items[2]);
        } else {
            min_raw = trimCss(parts.items[0]);
            max_raw = trimCss(parts.items[1]);
            has_step = true;
            step_raw = trimCss(parts.items[2]);
        }
    }

    let opt_out: []const u8 = "";
    if (!has_opt) {
        rand_idx.* += 1;
        opt_out = std.fmt.allocPrint(alloc, "element-scoped ua-{s}-{d}", .{ prop, rand_idx.* }) catch "element-scoped";
    } else if (opt_raw.len > 6 && startsWithIgnoreCase(opt_raw, "fixed") && isCssWs(opt_raw[5])) {
        const fx = trimCss(opt_raw[5..]);
        const fx_norm = if (startsWithIgnoreCase(fx, "calc(")) canonicalizeCalcToken(alloc, fx) else fx;
        opt_out = std.fmt.allocPrint(alloc, "fixed {s}", .{fx_norm}) catch opt_raw;
    } else {
        let dashed: []const u8 = "";
        let ua: []const u8 = "";
        let has_el = false;
        let has_prop = false;
        let has_idx = false;
        let ti: usize = 0;
        while (ti < opt_raw.len) {
            while (ti < opt_raw.len && isCssWs(opt_raw[ti])) : (ti += 1) {}
            if (ti >= opt_raw.len) break;
            const ts = ti;
            while (ti < opt_raw.len && !isCssWs(opt_raw[ti])) : (ti += 1) {
                if (opt_raw[ti] == '\\' && ti + 1 < opt_raw.len) ti += 1;
            }
            const tok = opt_raw[ts..ti];
            if (eqlIgnoreCase(tok, "auto")) {
                has_el = true; has_prop = true; has_idx = true;
            } else if (eqlIgnoreCase(tok, "element-scoped")) {
                has_el = true;
            } else if (eqlIgnoreCase(tok, "property-scoped")) {
                has_prop = true;
            } else if (eqlIgnoreCase(tok, "property-index-scoped")) {
                has_prop = true; has_idx = true;
            } else if (tok.len >= 2 && tok[0] == '-' && tok[1] == '-') {
                dashed = tok;
            } else if (tok.len >= 3 && startsWithIgnoreCase(tok, "ua-")) {
                ua = tok;
            }
        }
        let ob: std.ArrayListUnmanaged(u8) = .empty;
        if (dashed.len > 0) {
            ob.appendSlice(alloc, dashed) catch {};
        }
        if (has_el) {
            if (ob.items.len > 0) ob.append(alloc, ' ') catch {};
            ob.appendSlice(alloc, "element-scoped") catch {};
        }
        if (ua.len > 0) {
            if (ob.items.len > 0) ob.append(alloc, ' ') catch {};
            ob.appendSlice(alloc, ua) catch {};
        } else if (has_idx) {
            rand_idx.* += 1;
            if (ob.items.len > 0) ob.append(alloc, ' ') catch {};
            ob.appendSlice(alloc, std.fmt.allocPrint(alloc, "ua-{s}-{d}", .{ prop, rand_idx.* }) catch "") catch {};
        } else if (has_prop) {
            if (ob.items.len > 0) ob.append(alloc, ' ') catch {};
            ob.appendSlice(alloc, std.fmt.allocPrint(alloc, "ua-{s}", .{prop}) catch "") catch {};
        }
        opt_out = ob.items;
    }

    const min_n = normRandomArgExpr(alloc, min_raw);
    const max_n = normRandomArgExpr(alloc, max_raw);
    if (has_step) {
        const step_n = normRandomArgExpr(alloc, step_raw);
        return std.fmt.allocPrint(alloc, "random({s}, {s}, {s}, {s})", .{ opt_out, min_n, max_n, step_n }) catch inside;
    }
    return std.fmt.allocPrint(alloc, "random({s}, {s}, {s})", .{ opt_out, min_n, max_n }) catch inside;
}

fn normalizeRandomCallsInValue(alloc: std.mem.Allocator, prop: []const u8, s: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let rand_idx: usize = 0;
    let i: usize = 0;
    let in_q: u8 = 0;
    while (i < s.len) {
        const ch = s[i];
        if (in_q != 0) {
            out.append(alloc, ch) catch {};
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                out.append(alloc, s[i]) catch {};
            } else if (ch == in_q) {
                in_q = 0;
            }
            i += 1;
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            out.append(alloc, ch) catch {};
            out.append(alloc, s[i + 1]) catch {};
            i += 2;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_q = ch;
            out.append(alloc, ch) catch {};
            i += 1;
            continue;
        }
        const at_word_start = (i == 0) || (!std.ascii.isAlphanumeric(s[i - 1]) && s[i - 1] != '-' && s[i - 1] != '_');
        if (at_word_start && i + 7 <= s.len && eqlIgnoreCase(s[i .. i + 7], "random(")) {
            let d: i32 = 1;
            let q2: u8 = 0;
            let j: usize = i + 7;
            while (j < s.len && d > 0) : (j += 1) {
                const c2 = s[j];
                if (q2 != 0) {
                    if (c2 == '\\' && j + 1 < s.len) { j += 1; } else if (c2 == q2) { q2 = 0; }
                    continue;
                }
                if (c2 == '\\' && j + 1 < s.len) { j += 1; continue; }
                if (c2 == '"' || c2 == '\'') { q2 = c2; }
                else if (c2 == '(') { d += 1; }
                else if (c2 == ')') { d -= 1; }
            }
            if (d == 0) {
                const inner = s[i + 7 .. j - 1];
                out.appendSlice(alloc, normalizeSingleRandomCall(alloc, prop, inner, &rand_idx)) catch {};
                i = j;
                continue;
            }
        }
        out.append(alloc, ch) catch {};
        i += 1;
    }
    return out.items;
}

fn canonicalizeCalcToken(alloc: std.mem.Allocator, raw_t: []const u8): []const u8 {
    const clean_t = stripComments(alloc, raw_t);
    if (hasWordPrefixCI(clean_t, "inherit(") || hasWordPrefixCI(clean_t, "random-item(") || hasWordPrefixCI(clean_t, "random(")) return clean_t;
    return canonicalizeCalcTokenInner(alloc, padCalcClosingParens(alloc, clean_t));
}

fn canonicalizeCalcTokenInner(alloc: std.mem.Allocator, t: []const u8): []const u8 {
    const open_opt = indexOfChar(t, '(');
    if (open_opt == null || t.len == 0 || t[t.len - 1] != ')') return t;
    const open = open_opt.?;
    const top_fn_raw = t[0..open];
    let matched_fn = false;
    for (fn_name of MATH_FN_NAMES) {
        if (eqlIgnoreCase(top_fn_raw, fn_name)) { matched_fn = true; break; }
    }
    if (!matched_fn) return t;
    const top_fn = toLowerAlloc(alloc, top_fn_raw);
    const top_src = trimCss(t[open + 1 .. t.len - 1]);
    if (top_src.len == 0) return t;

    if (!std.mem.eql(u8, top_fn, "min") && !std.mem.eql(u8, top_fn, "max") && !std.mem.eql(u8, top_fn, "clamp")) {
        const combined_opt = if (std.mem.eql(u8, top_fn, "calc")) parseLinearSrc(alloc, top_src) else parseLinearSrc(alloc, t);
        if (combined := combined_opt) {
            return formatLinearMap(alloc, combined.items, true);
        }
        if (std.mem.eql(u8, top_fn, "calc")) {
            if (sib := normalizeSiblingFnCall(top_src)) {
                return sib;
            }
            if (isSingleTopLevelMathCall(top_src) &&
                (startsWithIgnoreCase(top_src, "calc(") || startsWithIgnoreCase(top_src, "min(") ||
                 startsWithIgnoreCase(top_src, "max(") || startsWithIgnoreCase(top_src, "clamp("))) {
                const sub_res = canonicalizeCalcTokenInner(alloc, top_src);
                return std.fmt.allocPrint(alloc, "{s}", .{ sub_res }) catch t;
            }
            const sum_terms = splitTopLevelAddSub(alloc, top_src);
            if (sum_terms.len > 0) {
                let linear_sum: std.ArrayListUnmanaged(UnitEntry) = .empty;
                let has_linear = false;
                let other_terms: std.ArrayListUnmanaged(CalcSumTerm) = .empty;
                let changed = false;
                for (term of sum_terms) {
                    if (pm := parseLinearSrc(alloc, term.src)) {
                        mergeLinearSum(alloc, &linear_sum, pm.items, if (term.neg) -1.0 else 1.0);
                        has_linear = true;
                        if (sum_terms.len > 1 || term.neg) changed = true;
                    } else {
                        let norm_term = term.src;
                        if (simp := simplifyCalcProduct(alloc, term.src)) {
                            if (sum_terms.len > 1 && hasTopLevelMul(simp)) {
                                norm_term = std.fmt.allocPrint(alloc, "({s})", .{ simp }) catch simp;
                            } else {
                                norm_term = simp;
                            }
                            if (!std.mem.eql(u8, norm_term, term.src)) changed = true;
                        } else if (isMathTopPrefix(term.src)) {
                            const sub = canonicalizeCalcToken(alloc, term.src);
                            if (startsWithIgnoreCase(sub, "calc(") && sub.len > 6 && sub[sub.len - 1] == ')') {
                                norm_term = trimCss(sub[5 .. sub.len - 1]);
                            } else {
                                norm_term = sub;
                            }
                            if (!std.mem.eql(u8, norm_term, term.src)) changed = true;
                        }
                        other_terms.append(alloc, CalcSumTerm{ neg: term.neg, src: norm_term }) catch {};
                    }
                }
                if (changed && (has_linear || other_terms.items.len > 0)) {
                    if (other_terms.items.len == 0 && has_linear) {
                        return formatLinearMap(alloc, linear_sum.items, true);
                    }
                    let out: std.ArrayListUnmanaged(u8) = .empty;
                    let wrote_first = false;
                    if (has_linear && linear_sum.items.len > 0) {
                        const lin_str = formatLinearMap(alloc, linear_sum.items, false);
                        if (lin_str.len > 0) {
                            out.appendSlice(alloc, lin_str) catch {};
                            wrote_first = true;
                        }
                    }
                    for (ot of other_terms.items) {
                        if (!wrote_first) {
                            if (ot.neg) out.append(alloc, '-') catch {};
                            out.appendSlice(alloc, ot.src) catch {};
                            wrote_first = true;
                        } else {
                            out.appendSlice(alloc, if (ot.neg) " - " else " + ") catch {};
                            out.appendSlice(alloc, ot.src) catch {};
                        }
                    }
                    if (out.items.len > 0) {
                        return std.fmt.allocPrint(alloc, "calc({s})", .{ out.items }) catch t;
                    }
                }
            }
            if (top_src.len > 0 && top_src[0] == '(') {
                let d: i32 = 0;
                let i: usize = 0;
                while (i < top_src.len) : (i += 1) {
                    if (top_src[i] == '(') d += 1
                    else if (top_src[i] == ')') {
                        d -= 1;
                        if (d == 0) break;
                    }
                }
                if (d == 0 && i + 1 < top_src.len) {
                    const left_expr = top_src[0 .. i + 1];
                    const right_rest = trimCss(top_src[i + 1 ..]);
                    if (right_rest.len > 1 && right_rest[0] == '*') {
                        const num_str = trimCss(right_rest[1..]);
                        if (rv := parseFullNumber(num_str)) {
                            return std.fmt.allocPrint(alloc, "calc({s} * {s})", .{ formatJsNumber(alloc, rv), left_expr }) catch t;
                        }
                    }
                }
            }
        }
        return t;
    }

    const args = splitTopLevelComma(alloc, top_src);
    if (args.len == 0 || (std.mem.eql(u8, top_fn, "clamp") && args.len != 3)) return t;
    if (std.mem.eql(u8, top_fn, "clamp")) {
        const a0_none = eqlIgnoreCase(trimCss(args[0]), "none");
        const a2_none = eqlIgnoreCase(trimCss(args[2]), "none");
        if (a0_none && a2_none) {
            const sub_expr = std.fmt.allocPrint(alloc, "calc({s})", .{ trimCss(args[1]) }) catch return t;
            const sub_res = canonicalizeCalcTokenInner(alloc, sub_expr);
            return std.fmt.allocPrint(alloc, "{s}", .{ sub_res }) catch t;
        }
        if (a0_none) {
            const sub_expr = std.fmt.allocPrint(alloc, "min({s}, {s})", .{ trimCss(args[1]), trimCss(args[2]) }) catch return t;
            const sub_res = canonicalizeCalcTokenInner(alloc, sub_expr);
            return std.fmt.allocPrint(alloc, "{s}", .{ sub_res }) catch t;
        }
        if (a2_none) {
            const sub_expr = std.fmt.allocPrint(alloc, "max({s}, {s})", .{ trimCss(args[0]), trimCss(args[1]) }) catch return t;
            const sub_res = canonicalizeCalcTokenInner(alloc, sub_expr);
            return std.fmt.allocPrint(alloc, "{s}", .{ sub_res }) catch t;
        }
    }
    let parsed_args = alloc.alloc(([]const UnitEntry)?, args.len) catch return t;
    let all_same_single = true;
    let common_unit: ([]const u8)? = null;
    let ai: usize = 0;
    while (ai < args.len) : (ai += 1) {
        const pm_opt = parseLinearSrc(alloc, trimCss(args[ai]));
        if (pm_val := pm_opt) {
            parsed_args[ai] = pm_val.items;
            if (su := getSingleUnitEntry(pm_val.items)) {
                if (cu := common_unit) {
                    if (!std.mem.eql(u8, su.unit, cu)) all_same_single = false;
                } else {
                    common_unit = su.unit;
                }
            } else {
                all_same_single = false;
            }
        } else {
            parsed_args[ai] = null;
            all_same_single = false;
        }
    }
    if (all_same_single && common_unit != null && (args.len == 1 || !std.mem.eql(u8, common_unit.?, "%"))) {
        const cu = common_unit.?;
        let r: f64 = 0.0;
        if (std.mem.eql(u8, top_fn, "clamp")) {
            const v0 = getSingleUnitEntry(parsed_args[0].?).?.val;
            const v1 = getSingleUnitEntry(parsed_args[1].?).?.val;
            const v2 = getSingleUnitEntry(parsed_args[2].?).?.val;
            r = cssMaxF64(v0, cssMinF64(v1, v2));
        } else {
            r = getSingleUnitEntry(parsed_args[0].?).?.val;
            let bi: usize = 1;
            while (bi < parsed_args.len) : (bi += 1) {
                const v = getSingleUnitEntry(parsed_args[bi].?).?.val;
                r = if (std.mem.eql(u8, top_fn, "min")) cssMinF64(r, v) else cssMaxF64(r, v);
            }
        }
        let res_arr: [1]UnitEntry = [UnitEntry{ unit: cu, val: r }];
        return formatLinearMap(alloc, res_arr[0..], true);
    }
    let norm_args = alloc.alloc([]const u8, args.len) catch return t;
    let idx: usize = 0;
    while (idx < args.len) : (idx += 1) {
        const tr = trimCss(args[idx]);
        if (pm := parsed_args[idx]) {
            norm_args[idx] = formatLinearMap(alloc, pm, false);
        } else if (startsWithIgnoreCase(tr, "calc(") || startsWithIgnoreCase(tr, "min(") || startsWithIgnoreCase(tr, "max(") || startsWithIgnoreCase(tr, "clamp(")) {
            const sub = canonicalizeCalcToken(alloc, tr);
            if (startsWithIgnoreCase(sub, "calc(") && sub.len > 6 && sub[sub.len - 1] == ')') {
                norm_args[idx] = trimCss(sub[5 .. sub.len - 1]);
            } else {
                norm_args[idx] = sub;
            }
        } else {
            const wrapped = std.fmt.allocPrint(alloc, "calc({s})", .{ tr }) catch tr;
            const sub = canonicalizeCalcToken(alloc, wrapped);
            if (startsWithIgnoreCase(sub, "calc(") && sub.len > 6 && sub[sub.len - 1] == ')') {
                norm_args[idx] = trimCss(sub[5 .. sub.len - 1]);
            } else {
                norm_args[idx] = tr;
            }
        }
    }
    const out_fn = if (args.len == 1 && (std.mem.eql(u8, top_fn, "min") || std.mem.eql(u8, top_fn, "max"))) "calc" else top_fn;
    return std.fmt.allocPrint(alloc, "{s}({s})", .{ out_fn, joinSlices(alloc, norm_args, ", ") }) catch t;
}

// ============================================================================
// canonicalizeDisplayValue (lines 6011-6060)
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

fn canonicalizeDisplayValue(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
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
// Color Normalization (normalizeSingleColor)
// ============================================================================

fn parseHexByte(a: u8, b: u8): u8? {
    const hi = std.fmt.charToDigit(a, 16) catch return null;
    const lo = std.fmt.charToDigit(b, 16) catch return null;
    return (hi << 4) | lo;
}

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

struct ColorExprVal {
    val: f64,
    unit: []const u8,
}

struct ColorExprParser {
    body: []const u8,
    pos: usize,

    fn skipWs(*_) {
        while (_.pos < _.body.len && isCssWs(_.body[_.pos])) _.pos += 1;
    }

    fn parseExpr(*_): ColorExprVal? {
        let left = _.parseTerm() ?? return null;
        let right = ColorExprVal{ val: 0.0, unit: "" };
        while (true) {
            _.skipWs();
            if (_.pos >= _.body.len) break;
            const op = _.body[_.pos];
            if (op != '+' && op != '-') break;
            _.pos += 1;
            right = _.parseTerm() ?? return null;
            left = ColorExprVal{
                val: if (op == '+') (left.val + right.val) else (left.val - right.val),
                unit: if (left.unit.len > 0) left.unit else (std.heap.c_allocator.dupe(u8, right.unit) catch ""),
            };
        }
        const out_res = left;
        return out_res;
    }

    fn parseTerm(*_): ColorExprVal? {
        let left = _.parseFactor() ?? return null;
        let right = ColorExprVal{ val: 0.0, unit: "" };
        while (true) {
            _.skipWs();
            if (_.pos >= _.body.len) break;
            const op = _.body[_.pos];
            if (op != '*' && op != '/') break;
            _.pos += 1;
            right = _.parseFactor() ?? return null;
            if (op == '*') {
                left = ColorExprVal{ val: left.val * right.val, unit: if (left.unit.len > 0) left.unit else (std.heap.c_allocator.dupe(u8, right.unit) catch "") };
            } else {
                left = ColorExprVal{ val: left.val / right.val, unit: left.unit };
            }
        }
        const out_res = left;
        return out_res;
    }

    fn parseFactor(*_): ColorExprVal? {
        _.skipWs();
        if (_.pos >= _.body.len) return null;
        if (_.body[_.pos] == '+' || _.body[_.pos] == '-') {
            const sgn: f64 = if (_.body[_.pos] == '-') -1.0 else 1.0;
            _.pos += 1;
            const inner = _.parseFactor() ?? return null;
            return ColorExprVal{ val: sgn * inner.val, unit: inner.unit };
        }
        if (_.body[_.pos] == '(') {
            _.pos += 1;
            const inner = _.parseExpr() ?? return null;
            _.skipWs();
            if (_.pos >= _.body.len || _.body[_.pos] != ')') return null;
            _.pos += 1;
            return inner;
        }
        const rest = _.body[_.pos..];
        const kws: [4][]const u8 = [ "infinity", "nan", "pi", "e" ];
        for (kw of kws) {
            if (startsWithIgnoreCase(rest, kw) && (rest.len == kw.len || !isIdentChar(rest[kw.len]))) {
                _.pos += kw.len;
                const v: f64 = if (std.mem.eql(u8, kw, "infinity")) std.math.inf(f64)
                    else if (std.mem.eql(u8, kw, "nan")) std.math.nan(f64)
                    else if (std.mem.eql(u8, kw, "pi")) std.math.pi
                    else std.math.e;
                return ColorExprVal{ val: v, unit: "" };
            }
        }
        const pn = parseNumberPrefix(rest) ?? return null;
        _.pos += pn.end;
        let u: []const u8 = "";
        const u_rest = _.body[_.pos..];
        const units: [5][]const u8 = [ "%", "deg", "rad", "grad", "turn" ];
        for (cand of units) {
            if (startsWithIgnoreCase(u_rest, cand)) {
                u = cand;
                _.pos += cand.len;
                break;
            }
        }
        return ColorExprVal{ val: pn.val, unit: u };
    }
}

fn evalColorExpr(alloc: std.mem.Allocator, tok: []const u8): []const u8 {
    return evalColorExprInner(alloc, toLowerAlloc(alloc, trimCss(tok)));
}

fn evalColorExprInner(alloc: std.mem.Allocator, t: []const u8): []const u8 {
    if (!startsWithIgnoreCase(t, "calc(") || t.len < 6 || t[t.len - 1] != ')') return t;
    const body = t[4..];
    let p = ColorExprParser{ body: body, pos: 0 };
    const res = p.parseExpr() ?? return t;
    p.skipWs();
    if (p.pos != body.len) return t;
    if (std.math.isNan(res.val)) return std.fmt.allocPrint(alloc, "0{s}", .{ res.unit }) catch t;
    return std.fmt.allocPrint(alloc, "{s}{s}", .{ formatJsNumber(alloc, res.val), res.unit }) catch t;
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
    if (eqlIgnoreCase(a_str, "infinity") ||
        eqlIgnoreCase(a_str, "+infinity") ||
        eqlIgnoreCase(a_str, "infinity%") ||
        eqlIgnoreCase(a_str, "+infinity%"))
    {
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
    if (eqlIgnoreCase(t, "infinity") || eqlIgnoreCase(t, "+infinity") || eqlIgnoreCase(t, "infinity%") || eqlIgnoreCase(t, "+infinity%")) {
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

fn hslToRgb(h_deg: f64, s_val: f64, l_val: f64): [3]f64 {
    const c = (1.0 - @abs(2.0 * l_val - 1.0)) * s_val;
    const hp = h_deg / 60.0;
    const x = c * (1.0 - @abs(@mod(hp, 2.0) - 1.0));
    let r1: f64 = 0.0;
    let g1: f64 = 0.0;
    let b1: f64 = 0.0;
    if (hp < 1.0) { r1 = c; g1 = x; }
    else if (hp < 2.0) { r1 = x; g1 = c; }
    else if (hp < 3.0) { g1 = c; b1 = x; }
    else if (hp < 4.0) { g1 = x; b1 = c; }
    else if (hp < 5.0) { r1 = x; b1 = c; }
    else { r1 = c; b1 = x; }
    const m = l_val - c / 2.0;
    const r_unit = @round((r1 + m) * 1.0e10) / 1.0e10;
    const g_unit = @round((g1 + m) * 1.0e10) / 1.0e10;
    const b_unit = @round((b1 + m) * 1.0e10) / 1.0e10;
    const out: [3]f64 = [ r_unit * 255.0, g_unit * 255.0, b_unit * 255.0 ];
    return out;
}

fn stripCssCommentsAndUnescapeNormAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const trimmed = trimCss(raw);
    if (std.mem.indexOf(u8, trimmed, "/*") == null && std.mem.indexOfScalar(u8, trimmed, '\\') == null) {
        return null;
    }
    let no_comments: std.ArrayListUnmanaged(u8) = .empty;
    defer no_comments.deinit(alloc);
    let i: usize = 0;
    while (i < trimmed.len) {
        if (trimmed[i] == '/' && i + 1 < trimmed.len && trimmed[i + 1] == '*') {
            if (end_rel := std.mem.indexOf(u8, trimmed[i + 2 ..], "*/")) {
                no_comments.append(alloc, ' ') catch return null;
                i = i + 2 + end_rel + 2;
                continue;
            }
        }
        no_comments.append(alloc, trimmed[i]) catch return null;
        i += 1;
    }
    const clean = trimCss(no_comments.items);
    if (std.mem.indexOfScalar(u8, clean, '\\') == null) {
        return alloc.dupe(u8, clean) catch null;
    }
    let out: std.ArrayListUnmanaged(u8) = .empty;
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
                    if (n > 0) {
                        out.appendSlice(alloc, utf8_buf[0..n]) catch {
                            out.deinit(alloc);
                            return null;
                        };
                    } else {
                        out.appendSlice(alloc, "\xEF\xBF\xBD") catch {
                            out.deinit(alloc);
                            return null;
                        };
                    }
                } else {
                    out.appendSlice(alloc, "\xEF\xBF\xBD") catch {
                        out.deinit(alloc);
                        return null;
                    };
                }
            } else {
                out.append(alloc, clean[j]) catch {
                    out.deinit(alloc);
                    return null;
                };
                j += 1;
            }
        } else {
            out.append(alloc, clean[j]) catch {
                out.deinit(alloc);
                return null;
            };
            j += 1;
        }
    }
    return out.toOwnedSlice(alloc) catch null;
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

fn normalizeSingleColor(nctx: NormCtx, val: []const u8): []const u8 {
    if (val.len == 0) return val;
    const clean_val = stripCssCommentsAndUnescapeNormAlloc(nctx.alloc, val) ?? trimCss(val);
    const s = toLowerAlloc(nctx.alloc, clean_val);
    if (startsWithIgnoreCase(s, "alpha(") || (indexOfStrIgnoreCase(s, "from ") != null && indexOfStrIgnoreCase(s, "currentcolor") != null)) {
        if (nc := callGlobalStr1(nctx, "__capsurf_normalizeSingleColor", s)) return nc;
    }
    if (named := callGlobalStr1(nctx, "__capsurf_named_color_rgb", s)) return named;
    const is_rgb_none = (startsWithIgnoreCase(s, "rgb(") || startsWithIgnoreCase(s, "rgba(")) && indexOfStrIgnoreCase(s, "none") != null;
    const is_color_calc = startsWithIgnoreCase(s, "color(") && indexOfStrIgnoreCase(s, "calc(") != null;
    let is_canon_srgb_none8 = false;
    if (std.mem.startsWith(u8, s, "color(srgb ") && s[s.len - 1] == ')' &&
        std.mem.indexOf(u8, s, "none") != null &&
        std.mem.indexOfScalar(u8, s, '%') == null &&
        std.mem.indexOf(u8, s, "calc(") == null &&
        std.mem.indexOf(u8, s, "var(") == null &&
        std.mem.indexOf(u8, s, "currentcolor") == null)
    {
        let ci: usize = 11;
        while (ci < s.len - 1) : (ci += 1) {
            if (s[ci] == '.') {
                let cj = ci + 1;
                while (cj < s.len - 1 && s[cj] >= '0' && s[cj] <= '9') : (cj += 1) {}
                const frac_len = cj - (ci + 1);
                if ((frac_len == 7 || frac_len == 8) && s[cj - 1] != '0') {
                    is_canon_srgb_none8 = true;
                    break;
                }
                ci = cj;
            }
        }
    }
    if (is_canon_srgb_none8) return nctx.alloc.dupe(u8, s) catch val;
    if (!is_rgb_none && !is_color_calc) {
        if (native_col := callGlobalStr1(nctx, "__capsurf_parse_color_css4", s)) return native_col;
    }
    if (s.len > 1 && s[0] == '#') {
        const hex = s[1..];
        if (hex.len == 3) {
            const r_opt = parseHexByte(hex[0], hex[0]);
            const g_opt = parseHexByte(hex[1], hex[1]);
            const b_opt = parseHexByte(hex[2], hex[2]);
            if (r_opt != null && g_opt != null && b_opt != null) {
                return std.fmt.allocPrint(nctx.alloc, "rgb({d}, {d}, {d})", .{ r_opt.?, g_opt.?, b_opt.? }) catch val;
            }
        } else if (hex.len == 4) {
            const r_opt = parseHexByte(hex[0], hex[0]);
            const g_opt = parseHexByte(hex[1], hex[1]);
            const b_opt = parseHexByte(hex[2], hex[2]);
            const a_opt = parseHexByte(hex[3], hex[3]);
            if (r_opt != null && g_opt != null && b_opt != null && a_opt != null) {
                const a = @as(f64, @floatFromInt(a_opt.?)) / 255.0;
                if (a >= 1.0) return std.fmt.allocPrint(nctx.alloc, "rgb({d}, {d}, {d})", .{ r_opt.?, g_opt.?, b_opt.? }) catch val;
                return std.fmt.allocPrint(nctx.alloc, "rgba({d}, {d}, {d}, {s})", .{ r_opt.?, g_opt.?, b_opt.?, formatFixedTrim(nctx.alloc, a, 3) }) catch val;
            }
        } else if (hex.len == 6) {
            const r_opt = parseHexByte(hex[0], hex[1]);
            const g_opt = parseHexByte(hex[2], hex[3]);
            const b_opt = parseHexByte(hex[4], hex[5]);
            if (r_opt != null && g_opt != null && b_opt != null) {
                return std.fmt.allocPrint(nctx.alloc, "rgb({d}, {d}, {d})", .{ r_opt.?, g_opt.?, b_opt.? }) catch val;
            }
        } else if (hex.len == 8) {
            const r_opt = parseHexByte(hex[0], hex[1]);
            const g_opt = parseHexByte(hex[2], hex[3]);
            const b_opt = parseHexByte(hex[4], hex[5]);
            const a_opt = parseHexByte(hex[6], hex[7]);
            if (r_opt != null && g_opt != null && b_opt != null && a_opt != null) {
                const a = @as(f64, @floatFromInt(a_opt.?)) / 255.0;
                if (a >= 1.0) return std.fmt.allocPrint(nctx.alloc, "rgb({d}, {d}, {d})", .{ r_opt.?, g_opt.?, b_opt.? }) catch val;
                return std.fmt.allocPrint(nctx.alloc, "rgba({d}, {d}, {d}, {s})", .{ r_opt.?, g_opt.?, b_opt.?, formatFixedTrim(nctx.alloc, a, 3) }) catch val;
            }
        }
    }

    const is_rgb = (startsWithIgnoreCase(s, "rgb(") || startsWithIgnoreCase(s, "rgba(")) && s[s.len - 1] == ')';
    const is_hsl = (startsWithIgnoreCase(s, "hsl(") || startsWithIgnoreCase(s, "hsla(")) && s[s.len - 1] == ')';
    const is_hwb = startsWithIgnoreCase(s, "hwb(") && s[s.len - 1] == ')';
    if ((is_rgb || is_hsl || is_hwb) && !hasWordPrefixCI(s, "from ")) {
        const open = indexOfChar(s, '(').?;
        const body = trimCss(s[open + 1 .. s.len - 1]);
        if (indexOfStrIgnoreCase(body, "from ") == null) {
            const slash = splitTopLevelSlash(nctx.alloc, body);
            const is_comma = indexOfChar(slash[0], ',') != null;
            const ch_parts = if (is_comma)
                splitTopLevelComma(nctx.alloc, slash[0])
            else
                splitCssTokens(nctx.alloc, slash[0]);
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
                                    if (ac < 1.0) {
                                        a_out = std.fmt.allocPrint(nctx.alloc, " / {s}", .{ formatFixedTrim(nctx.alloc, ac, 6) }) catch "";
                                    }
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
                    } else if (hasWordPrefixCI(body, "none") || startsWithIgnoreCase(ev0, "calc(") || startsWithIgnoreCase(ev1, "calc(") || startsWithIgnoreCase(ev2, "calc(") || startsWithIgnoreCase(ev_a, "calc(")) {
                        if (nc := callNormHslHwb(nctx, s, hasWordPrefixCI(body, "none"))) return nc;
                    }
                } else {
                    if (!startsWithIgnoreCase(ev0, "calc(") && !startsWithIgnoreCase(ev1, "calc(") && !startsWithIgnoreCase(ev2, "calc(") && !startsWithIgnoreCase(ev_a, "calc(") && !hasWordPrefixCI(body, "none")) {
                        if (hn := parseEvalColorNumPrefix(ev0)) {
                            let h = hn.val;
                            const hu = ev0[hn.end..];
                            if (eqlIgnoreCase(hu, "rad")) h = h * 180.0 / std.math.pi
                            else if (eqlIgnoreCase(hu, "grad")) h = h * 0.9
                            else if (eqlIgnoreCase(hu, "turn")) h = h * 360.0;
                            if (std.math.isFinite(h)) h = @mod(@mod(h, 360.0) + 360.0, 360.0) else h = 0.0;
                            const sat_p = parseNumberPrefix(ev1);
                            const lit_p = parseNumberPrefix(ev2);
                            if (sat_p != null && lit_p != null) {
                                const sat = @max(0.0, @min(1.0, sat_p.?.val / 100.0));
                                const lit = @max(0.0, @min(1.0, lit_p.?.val / 100.0));
                                const rgb = hslToRgb(h, sat, lit);
                                const a = parseEvalColorAlpha(ev_a);
                                if (!std.math.isNan(a)) {
                                    return fmtRgbAlloc(nctx.alloc, rgb[0], rgb[1], rgb[2], a);
                                }
                            }
                        }
                    } else if (hasWordPrefixCI(body, "none") || startsWithIgnoreCase(ev0, "calc(") || startsWithIgnoreCase(ev1, "calc(") || startsWithIgnoreCase(ev2, "calc(") || startsWithIgnoreCase(ev_a, "calc(")) {
                        if (nc := callNormHslHwb(nctx, s, hasWordPrefixCI(body, "none"))) return nc;
                        if (!is_comma && ch_parts.len == 3 && hasWordPrefixCI(body, "none") && startsWithIgnoreCase(s, "hsla(")) {
                            return std.fmt.allocPrint(nctx.alloc, "hsl({s}", .{ s[5..] }) catch val;
                        }
                    }
                }
            }
        }
    }
    const is_lab_family = (startsWithIgnoreCase(s, "lab(") ||
        startsWithIgnoreCase(s, "oklab(") ||
        startsWithIgnoreCase(s, "lch(") ||
        startsWithIgnoreCase(s, "oklch(")) && s[s.len - 1] == ')';
    if (is_lab_family && !hasWordPrefixCI(s, "from ")) {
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
    if (startsWithIgnoreCase(s, "color(") && s[s.len - 1] == ')' && !hasWordPrefixCI(s, "from ")) {
        if (std.mem.startsWith(u8, s, "color(srgb ") &&
            std.mem.indexOf(u8, s, "none") != null &&
            std.mem.indexOfScalar(u8, s, '%') == null &&
            std.mem.indexOf(u8, s, "calc(") == null &&
            std.mem.indexOf(u8, s, "var(") == null &&
            std.mem.indexOf(u8, s, "currentcolor") == null)
        {
            let ci: usize = 11;
            while (ci < s.len - 1) : (ci += 1) {
                if (s[ci] == '.') {
                    let cj = ci + 1;
                    while (cj < s.len - 1 && s[cj] >= '0' && s[cj] <= '9') : (cj += 1) {}
                    const frac_len = cj - (ci + 1);
                    if ((frac_len == 7 || frac_len == 8) && s[cj - 1] != '0') return nctx.alloc.dupe(u8, s) catch val;
                    ci = cj;
                }
            }
        }
        if (nc := callNormColorNoCalc(nctx, s)) return nc;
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

fn evalColorExprPreserveNan(alloc: std.mem.Allocator, tok: []const u8): []const u8 {
    const t = toLowerAlloc(alloc, trimCss(tok));
    if (!startsWithIgnoreCase(t, "calc(") || t.len < 6 || t[t.len - 1] != ')') return t;
    const body = t[4..];
    let p = ColorExprParser{ body: body, pos: 0 };
    const res = p.parseExpr() ?? return t;
    p.skipWs();
    if (p.pos != body.len) return t;
    if (std.math.isNan(res.val)) return std.fmt.allocPrint(alloc, "NaN{s}", .{ res.unit }) catch t;
    return std.fmt.allocPrint(alloc, "{s}{s}", .{ formatJsNumber(alloc, res.val), res.unit }) catch t;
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

fn callNormHslHwb(nctx: NormCtx, s: []const u8, has_none: bool): ([]const u8)? {
    const raw_res = callGlobalStr1(nctx, "__capsurf_normalizeSingleColor", s) ?? return null;
    if (has_none && indexOfStrIgnoreCase(raw_res, "calc(") == null) {
        const stripped = stripHslHwbPctForNone(nctx.alloc, raw_res);
        const out = std.fmt.allocPrint(nctx.alloc, "{s}", .{ stripped }) catch return null;
        return out;
    }
    const out2 = std.fmt.allocPrint(nctx.alloc, "{s}", .{ raw_res }) catch return null;
    return out2;
}

fn callNormLabColor(nctx: NormCtx, s: []const u8): ([]const u8)? {
    const raw_res = callGlobalStr1(nctx, "__capsurf_normalizeCssColor", s) ?? return null;
    if (indexOfStrIgnoreCase(s, "calc(") != null) {
        const open_s = indexOfChar(s, '(') ?? return (std.fmt.allocPrint(nctx.alloc, "{s}", .{ raw_res }) catch null);
        const slash_s = splitTopLevelSlash(nctx.alloc, trimCss(s[open_s + 1 .. s.len - 1]));
        if (slash_s.len == 2) {
            const orig_a = trimCss(slash_s[1]);
            if (startsWithIgnoreCase(orig_a, "calc(") && raw_res.len > 2 && raw_res[raw_res.len - 1] == ')') {
                if (open_n := indexOfChar(raw_res, '(')) {
                    const slash_n = splitTopLevelSlash(nctx.alloc, trimCss(raw_res[open_n + 1 .. raw_res.len - 1]));
                    if (slash_n.len == 2 && !startsWithIgnoreCase(trimCss(slash_n[1]), "calc(")) {
                        const fn_n = raw_res[0..open_n];
                        const a_tok = normLabChannelTok(nctx.alloc, orig_a);
                        const out = std.fmt.allocPrint(nctx.alloc, "{s}({s} / {s})", .{ fn_n, trimCss(slash_n[0]), a_tok }) catch return null;
                        return out;
                    }
                }
            }
        }
    }
    const out2 = std.fmt.allocPrint(nctx.alloc, "{s}", .{ raw_res }) catch return null;
    return out2;
}

fn callNormColorNoCalc(nctx: NormCtx, s: []const u8): ([]const u8)? {
    if (indexOfStrIgnoreCase(s, "calc(") != null) return null;
    return callGlobalStr1(nctx, "__capsurf_normalizeCssColor", s);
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

// ============================================================================
// Position & Shape & Grid & Font & Layer Helpers
// ============================================================================

fn normZeroPx(t: []const u8): []const u8 {
    return if (isZeroToken(t)) "0px" else t;
}

fn normZeroDeg(t: []const u8): []const u8 {
    return if (isZeroToken(t)) "0deg" else t;
}

fn addLeadingZeroStr(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (s.len >= 2 && s[0] == '.' && isDigitAscii(s[1])) {
        return std.fmt.allocPrint(alloc, "0{s}", .{ s }) catch s;
    }
    if (s.len >= 3 && (s[0] == '+' || s[0] == '-') && s[1] == '.' && isDigitAscii(s[2])) {
        return std.fmt.allocPrint(alloc, "{c}0{s}", .{ s[0], s[1..] }) catch s;
    }
    return s;
}

fn isPosY(x: []const u8): bool {
    return eqlIgnoreCase(x, "top") || eqlIgnoreCase(x, "bottom") || eqlIgnoreCase(x, "y-start") || eqlIgnoreCase(x, "y-end");
}

fn isPosX(x: []const u8): bool {
    return eqlIgnoreCase(x, "left") || eqlIgnoreCase(x, "right") || eqlIgnoreCase(x, "x-start") || eqlIgnoreCase(x, "x-end");
}

fn normalizePositionLayer(alloc: std.mem.Allocator, layer_str: []const u8, allow_z: bool): []const u8 {
    const raw_parts = splitCssTokens(alloc, layer_str);
    if (raw_parts.len == 0) return "";
    let np: std.ArrayListUnmanaged([]const u8) = .empty;
    for (pt of raw_parts) {
        if (isZeroToken(pt)) np.append(alloc, "0px") catch {}
        else if (startsWithIgnoreCase(pt, "calc(")) np.append(alloc, canonicalizeCalcToken(alloc, pt)) catch {}
        else np.append(alloc, addLeadingZeroStr(alloc, pt)) catch {};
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
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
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
                if (i > start) out.append(alloc, tk[start..i]) catch {};
                out.append(alloc, "/") catch {};
                start = i + 1;
            }
        }
        if (start < tk.len) out.append(alloc, tk[start..]) catch {};
    }
    return out.items;
}

fn normShapeToken(alloc: std.mem.Allocator, t: []const u8): []const u8 {
    if (startsWithIgnoreCase(t, "calc(") || parseNumberPrefix(t) != null) {
        return normShapeLenTok(alloc, t);
    }
    return toLowerAlloc(alloc, t);
}

fn normShapeControlPoint(alloc: std.mem.Allocator, toks: []const []const u8, is_by: bool): []const u8 {
    let from_idx: usize? = null;
    let i: usize = 0;
    while (i < toks.len) : (i += 1) {
        if (std.mem.eql(u8, toks[i], "from")) {
            from_idx = i;
            break;
        }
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

fn normShapeTokens(alloc: std.mem.Allocator, raw: []const []const u8): []const []const u8 {
    let toks: std.ArrayListUnmanaged([]const u8) = .empty;
    for (rt of raw) toks.append(alloc, normShapeToken(alloc, rt)) catch {};
    return toks.items;
}

fn normalizeShapeCommandSeg(alloc: std.mem.Allocator, seg: []const u8, seg_idx: usize): []const u8 {
    const raw = splitShapeSegTokens(alloc, seg);
    if (raw.len == 0) return "";
    const st = normShapeTokens(alloc, raw);
    if (seg_idx == 0 && st.len == 1 && std.mem.eql(u8, st[0], "nonzero")) return "";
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
            if (std.mem.eql(u8, st[ti], "with")) {
                with_idx = ti;
                break;
            }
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
                if (std.mem.eql(u8, w_toks[si], "/")) {
                    slash_idx = si;
                    break;
                }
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
            if (std.mem.eql(u8, st[ti], "of")) {
                of_idx = ti;
                break;
            }
        }
        if (oi := of_idx) {
            const end_toks = st[2..oi];
            const end_str = if (is_by)
                joinSlices(alloc, end_toks, " ")
            else
                normalizePositionLayer(alloc, joinSlices(alloc, end_toks, " "), false);
            let radii: std.ArrayListUnmanaged([]const u8) = .empty;
            let has_cw = false;
            let has_large = false;
            let rot_tok: []const u8 = "";
            let ai: usize = oi + 1;
            while (ai < st.len) : (ai += 1) {
                const t = st[ai];
                if (std.mem.eql(u8, t, "cw")) {
                    has_cw = true;
                } else if (std.mem.eql(u8, t, "ccw")) {
                    continue;
                } else if (std.mem.eql(u8, t, "large")) {
                    has_large = true;
                } else if (std.mem.eql(u8, t, "small")) {
                    continue;
                } else if (std.mem.eql(u8, t, "rotate") && ai + 1 < st.len) {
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
                    radii.append(alloc, t) catch {};
                }
            }
            let out: std.ArrayListUnmanaged([]const u8) = .empty;
            out.append(alloc, "arc") catch {};
            out.append(alloc, mode) catch {};
            out.append(alloc, end_str) catch {};
            out.append(alloc, "of") catch {};
            for (r of radii.items) out.append(alloc, r) catch {};
            if (has_cw) out.append(alloc, "cw") catch {};
            if (has_large) out.append(alloc, "large") catch {};
            if (rot_tok.len > 0) {
                out.append(alloc, "rotate") catch {};
                out.append(alloc, rot_tok) catch {};
            }
            return joinSlices(alloc, out.items, " ");
        }
    }
    return joinSlices(alloc, st, " ");
}

fn normalizeBasicShapeBody(alloc: std.mem.Allocator, fn_name: []const u8, inner: []const u8): []const u8 {
    if (std.mem.eql(u8, fn_name, "circle") || std.mem.eql(u8, fn_name, "ellipse")) {
        const toks = splitCssTokens(alloc, inner);
        let at_idx: usize? = null;
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            if (eqlIgnoreCase(toks[ti], "at")) { at_idx = ti; break; }
        }
        const pre_end = at_idx ?? toks.len;
        let pre_toks = toks[0..pre_end];
        if (std.mem.eql(u8, fn_name, "circle") && pre_toks.len == 1 && eqlIgnoreCase(pre_toks[0], "closest-side")) {
            pre_toks = EMPTY_STR_LIST[0..0];
        } else if (std.mem.eql(u8, fn_name, "ellipse") && pre_toks.len == 2 && eqlIgnoreCase(pre_toks[0], "closest-side") && eqlIgnoreCase(pre_toks[1], "closest-side")) {
            pre_toks = EMPTY_STR_LIST[0..0];
        }
        let norm_pre: std.ArrayListUnmanaged([]const u8) = .empty;
        for (pt of pre_toks) norm_pre.append(alloc, normShapeLenTok(alloc, pt)) catch {};
        const pre_str = joinSlices(alloc, norm_pre.items, " ");
        if (at_idx != null && at_idx.? + 1 < toks.len) {
            let pos_toks: std.ArrayListUnmanaged([]const u8) = .empty;
            for (pt of toks[at_idx.? + 1 ..]) pos_toks.append(alloc, normShapeLenTok(alloc, pt)) catch {};
            const pos = normalizePositionLayer(alloc, joinSlices(alloc, pos_toks.items, " "), false);
            if (pre_str.len > 0) return std.fmt.allocPrint(alloc, "{s}({s} at {s})", .{ fn_name, pre_str, pos }) catch "";
            return std.fmt.allocPrint(alloc, "{s}(at {s})", .{ fn_name, pos }) catch "";
        }
        return std.fmt.allocPrint(alloc, "{s}({s})", .{ fn_name, pre_str }) catch "";
    }
    if (std.mem.eql(u8, fn_name, "inset") || std.mem.eql(u8, fn_name, "xywh") || std.mem.eql(u8, fn_name, "rect")) {
        const raw_toks = splitCssTokens(alloc, inner);
        let toks: std.ArrayListUnmanaged([]const u8) = .empty;
        for (rt of raw_toks) toks.append(alloc, normShapeLenTok(alloc, rt)) catch {};
        let r_idx: usize? = null;
        let ti: usize = 0;
        while (ti < toks.items.len) : (ti += 1) {
            if (eqlIgnoreCase(toks.items[ti], "round")) { r_idx = ti; break; }
        }
        let eff_len = toks.items.len;
        if (ri := r_idx) {
            const r_post = toks.items[ri + 1 ..];
            if (r_post.len > 0) {
                let all_zero = true;
                for (t of r_post) {
                    if (!std.mem.eql(u8, t, "0px") && !std.mem.eql(u8, t, "0%") && !std.mem.eql(u8, t, "/")) {
                        all_zero = false;
                        break;
                    }
                }
                if (all_zero) eff_len = ri;
            }
        }
        const eff_toks = toks.items[0..eff_len];
        let ri2: usize? = null;
        let k: usize = 0;
        while (k < eff_toks.len) : (k += 1) {
            if (eqlIgnoreCase(eff_toks[k], "round")) { ri2 = k; break; }
        }
        const head_toks = eff_toks[0 .. ri2 ?? eff_toks.len];
        const pre_str = if (std.mem.eql(u8, fn_name, "inset"))
            collapse4Join(alloc, head_toks)
        else
            joinSlices(alloc, head_toks, " ");
        let post_str: []const u8 = "";
        if (r_i := ri2) {
            const r_toks = eff_toks[r_i + 1 ..];
            let sl_idx: usize? = null;
            let si: usize = 0;
            while (si < r_toks.len) : (si += 1) {
                if (std.mem.eql(u8, r_toks[si], "/")) { sl_idx = si; break; }
            }
            if (sl_idx == null) {
                post_str = std.fmt.allocPrint(alloc, " round {s}", .{ collapse4Join(alloc, r_toks) }) catch "";
            } else {
                const rx = collapse4Join(alloc, r_toks[0..sl_idx.?]);
                const ry = collapse4Join(alloc, r_toks[sl_idx.? + 1 ..]);
                post_str = if (std.mem.eql(u8, rx, ry))
                    (std.fmt.allocPrint(alloc, " round {s}", .{ rx }) catch "")
                else
                    (std.fmt.allocPrint(alloc, " round {s} / {s}", .{ rx, ry }) catch "");
            }
        }
        return std.fmt.allocPrint(alloc, "{s}({s}{s})", .{ fn_name, pre_str, post_str }) catch "";
    }
    if (std.mem.eql(u8, fn_name, "polygon")) {
        const raw_segs = splitTopLevelComma(alloc, inner);
        let segs: std.ArrayListUnmanaged([]const []const u8) = .empty;
        for (seg of raw_segs) {
            const st = splitCssTokens(alloc, seg);
            let nt: std.ArrayListUnmanaged([]const u8) = .empty;
            for (t of st) nt.append(alloc, normShapeLenTok(alloc, t)) catch {};
            segs.append(alloc, nt.items) catch {};
        }
        if (segs.items.len > 1) {
            let s0: std.ArrayListUnmanaged([]const u8) = .empty;
            let skip_next = false;
            let i: usize = 0;
            while (i < segs.items[0].len) : (i += 1) {
                const t = segs.items[0][i];
                if (skip_next) { skip_next = false; continue; }
                if (eqlIgnoreCase(t, "nonzero")) continue;
                if (eqlIgnoreCase(t, "round") && i + 1 < segs.items[0].len && std.mem.eql(u8, segs.items[0][i + 1], "0px")) {
                    skip_next = true;
                    continue;
                }
                s0.append(alloc, t) catch {};
            }
            if (s0.items.len == 0) {
                segs.items = segs.items[1..];
            } else {
                segs.items[0] = s0.items;
            }
        }
        let seg_strs: std.ArrayListUnmanaged([]const u8) = .empty;
        for (sg of segs.items) seg_strs.append(alloc, joinSlices(alloc, sg, " ")) catch {};
        return std.fmt.allocPrint(alloc, "polygon({s})", .{ joinSlices(alloc, seg_strs.items, ", ") }) catch "";
    }
    if (std.mem.eql(u8, fn_name, "path")) {
        const parts = splitTopLevelComma(alloc, inner);
        let fr: []const u8 = "";
        let str_tok = if (parts.len > 0) trimCss(parts[0]) else "";
        if (parts.len == 2) {
            fr = toLowerAlloc(alloc, trimCss(parts[0]));
            str_tok = trimCss(parts[1]);
        }
        const raw_path = if (str_tok.len >= 2) trimCss(str_tok[1 .. str_tok.len - 1]) else "";
        let p_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        let i: usize = 0;
        while (i < raw_path.len) {
            const ch = raw_path[i];
            const is_cmd = switch (ch) {
                'M', 'm', 'L', 'l', 'H', 'h', 'V', 'v', 'C', 'c', 'S', 's', 'Q', 'q', 'T', 't', 'A', 'a', 'Z', 'z' => true,
                else => false,
            };
            if (is_cmd) {
                p_toks.append(alloc, if (ch == 'z') "Z" else raw_path[i .. i + 1]) catch {};
                i += 1;
                continue;
            }
            if (pn := parseNumberPrefix(raw_path[i..])) {
                p_toks.append(alloc, raw_path[i .. i + pn.end]) catch {};
                i += pn.end;
                continue;
            }
            i += 1;
        }
        const norm_path = joinSlices(alloc, p_toks.items, " ");
        const fr_pfx = if (std.mem.eql(u8, fr, "evenodd")) "evenodd, " else "";
        return std.fmt.allocPrint(alloc, "path({s}\"{s}\")", .{ fr_pfx, norm_path }) catch "";
    }
    const raw_segs = splitTopLevelComma(alloc, inner);
    let seg_strs: std.ArrayListUnmanaged([]const u8) = .empty;
    let seg_idx: usize = 0;
    while (seg_idx < raw_segs.len) : (seg_idx += 1) {
        const norm_seg = normalizeShapeCommandSeg(alloc, raw_segs[seg_idx], seg_idx);
        if (norm_seg.len > 0) seg_strs.append(alloc, norm_seg) catch {};
    }
    return std.fmt.allocPrint(alloc, "shape({s})", .{ joinSlices(alloc, seg_strs.items, ", ") }) catch "";
}

const SHAPE_FN_NAMES: [8][]const u8 = [ "circle", "ellipse", "shape", "path", "inset", "xywh", "rect", "polygon" ];

fn matchShapeFnPrefix(s: []const u8): usize? {
    for (f of SHAPE_FN_NAMES) {
        if (startsWithIgnoreCase(s, f) && s.len > f.len && s[f.len] == '(') return f.len;
    }
    return null;
}

fn findClosingParen(s: []const u8, start_after_open: usize): usize? {
    let depth: i32 = 1;
    let i = start_after_open;
    let q: u8 = 0;
    while (i < s.len && depth > 0) : (i += 1) {
        const ch = s[i];
        if (q != 0) {
            if (ch == '\\' && i + 1 < s.len) { i += 1; continue; }
            if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { q = ch; continue; }
        if (ch == '(') depth += 1
        else if (ch == ')') depth -= 1;
    }
    if (depth != 0) return null;
    return i;
}

fn normalizeBasicShapeTok(alloc: std.mem.Allocator, shape_src: []const u8): []const u8 {
    if (fn_len := matchShapeFnPrefix(shape_src)) {
        if (end_idx := findClosingParen(shape_src, fn_len + 1)) {
            return normalizeBasicShapeBody(alloc, toLowerAlloc(alloc, shape_src[0..fn_len]), trimCss(shape_src[fn_len + 1 .. end_idx - 1]));
        }
    }
    return shape_src;
}

// ============================================================================
// Grid Line & Grid Template Areas & Intrinsic Size & ImageSet & Font & Grid
// ============================================================================

struct GridLineRes {
    canon: []const u8,
    is_pure_ident: bool,
}

fn serializeCssIdent(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    const hex_chars = "0123456789abcdef";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const b = s[i];
        if (b >= 0x80) {
            out.append(alloc, b) catch {};
            continue;
        }
        if (b == 0) {
            out.appendSlice(alloc, "\u{FFFD}") catch {};
            continue;
        }
        if ((b >= 0x01 && b <= 0x1f) || b == 0x7f || (i == 0 && b >= '0' && b <= '9') || (i == 1 && b >= '0' && b <= '9' && s[0] == '-')) {
            out.append(alloc, '\\') catch {};
            if (b >= 16) out.append(alloc, hex_chars[b >> 4]) catch {};
            out.append(alloc, hex_chars[b & 0x0f]) catch {};
            out.append(alloc, ' ') catch {};
            continue;
        }
        if (i == 0 && b == '-' && s.len == 1) {
            out.appendSlice(alloc, "\\-") catch {};
            continue;
        }
        if (b == '-' || b == '_' || (b >= '0' && b <= '9') || (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z')) {
            out.append(alloc, b) catch {};
        } else {
            out.append(alloc, '\\') catch {};
            out.append(alloc, b) catch {};
        }
    }
    return out.items;
}

fn normalizeGridIdent(alloc: std.mem.Allocator, raw_ident: []const u8): []const u8 {
    const decoded = decodeCssEscapes(alloc, raw_ident);
    return serializeCssIdent(alloc, decoded);
}

fn isGridIdent(t: []const u8): bool {
    if (indexOfChar(t, ',') != null) return false;
    if (eqlIgnoreCase(t, "auto") || eqlIgnoreCase(t, "span") || isCssWideKeyword(t) || eqlIgnoreCase(t, "default")) return false;
    if (t.len == 0) return false;
    if (isDigitAscii(t[0]) || ((t[0] == '+' || t[0] == '-') && t.len > 1 && isDigitAscii(t[1])) || (t[0] == '.' && t.len > 1 && isDigitAscii(t[1])) || ((t[0] == '+' || t[0] == '-') && t.len > 2 && t[1] == '.' && isDigitAscii(t[2]))) return false;
    if (indexOfChar(t, '(') != null) return false;
    return true;
}

fn parseGridInt(alloc: std.mem.Allocator, t: []const u8, positive_only: bool): ([]const u8)? {
    let i: usize = 0;
    if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
    let all_digits = i < t.len;
    while (i < t.len) : (i += 1) {
        if (!isDigitAscii(t[i])) { all_digits = false; break; }
    }
    if (all_digits) {
        const n = std.fmt.parseInt(i64, t, 10) catch return null;
        if (n == 0) return null;
        if (positive_only && n <= 0) return null;
        return std.fmt.allocPrint(alloc, "{d}", .{ n }) catch null;
    }
    const g_fns: [9][]const u8 = [ "calc", "min", "max", "clamp", "round", "mod", "rem", "abs", "sign" ];
    for (gf of g_fns) {
        if (startsWithIgnoreCase(t, gf) && t.len > gf.len + 1 && t[gf.len] == '(' && t[t.len - 1] == ')') {
            const inner = trimCss(t[gf.len + 1 .. t.len - 1]);
            if (std.mem.eql(u8, gf, "min") || std.mem.eql(u8, gf, "max")) {
                const parts = splitTopLevelComma(alloc, inner);
                if (parts.len >= 2) {
                    let ok = true;
                    let best: i64 = 0;
                    let pi: usize = 0;
                    while (pi < parts.len) : (pi += 1) {
                        const v = std.fmt.parseInt(i64, trimCss(parts[pi]), 10) catch { ok = false; break; };
                        if (pi == 0) best = v
                        else if (std.mem.eql(u8, gf, "min")) best = @min(best, v)
                        else best = @max(best, v);
                    }
                    if (ok) return std.fmt.allocPrint(alloc, "calc({d})", .{ best }) catch t;
                }
            }
            if (std.mem.eql(u8, gf, "calc")) {
                if (p_idx := indexOfStr(inner, "()")) {
                    const after = trimCss(inner[p_idx + 2 ..]);
                    if (after.len >= 2 && after[0] == '-') {
                        const num_part = trimCss(after[1..]);
                        if (nv := std.fmt.parseInt(i64, num_part, 10) catch null) {
                            return std.fmt.allocPrint(alloc, "calc(-{d} + {s})", .{ nv, trimCss(inner[0 .. p_idx + 2]) }) catch t;
                        }
                    }
                }
            }
            return t;
        }
    }
    return null;
}

fn parseGridLine(alloc: std.mem.Allocator, raw: []const u8): GridLineRes? {
    const s = trimCss(raw);
    if (s.len == 0) return null;
    if (indexOfChar(s, '"') != null || indexOfChar(s, '\'') != null || indexOfChar(s, '/') != null) return null;
    const toks = splitCssTokens(alloc, s);
    if (toks.len == 0 || toks.len > 3) return null;
    if (toks.len == 1 && eqlIgnoreCase(toks[0], "auto")) {
        return GridLineRes{ canon: "auto", is_pure_ident: false };
    }
    let span_idx: usize? = null;
    let i: usize = 0;
    while (i < toks.len) : (i += 1) {
        if (eqlIgnoreCase(toks[i], "span")) {
            if (span_idx != null) return null;
            span_idx = i;
        }
    }
    if (si := span_idx) {
        if (si != 0 && si != toks.len - 1) return null;
        let rest: std.ArrayListUnmanaged([]const u8) = .empty;
        let j: usize = 0;
        while (j < toks.len) : (j += 1) {
            if (j != si) rest.append(alloc, toks[j]) catch {};
        }
        if (rest.items.len == 0 || rest.items.len > 2) return null;
        let int_str: ([]const u8)? = null;
        let ident_str: ([]const u8)? = null;
        for (rt of rest.items) {
            if (int_str == null) {
                if (pi := parseGridInt(alloc, rt, true)) {
                    int_str = pi;
                    continue;
                }
            }
            if (ident_str == null && isGridIdent(rt)) {
                ident_str = normalizeGridIdent(alloc, rt);
                continue;
            }
            return null;
        }
        if (int_str != null && std.mem.eql(u8, int_str.?, "1") && ident_str != null) {
            int_str = null;
        }
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        out.append(alloc, "span") catch {};
        if (is := int_str) out.append(alloc, is) catch {};
        if (ids := ident_str) out.append(alloc, ids) catch {};
        return GridLineRes{ canon: joinSlices(alloc, out.items, " "), is_pure_ident: false };
    }
    if (toks.len == 1) {
        if (pi := parseGridInt(alloc, toks[0], false)) {
            return GridLineRes{ canon: pi, is_pure_ident: false };
        }
        if (isGridIdent(toks[0])) {
            const t0 = normalizeGridIdent(alloc, toks[0]);
            return GridLineRes{ canon: t0, is_pure_ident: true };
        }
        return null;
    }
    if (toks.len == 2) {
        let int_str: ([]const u8)? = null;
        let ident_str: ([]const u8)? = null;
        for (t of toks) {
            if (int_str == null) {
                if (pi := parseGridInt(alloc, t, false)) {
                    int_str = pi;
                    continue;
                }
            }
            if (ident_str == null && isGridIdent(t)) {
                ident_str = normalizeGridIdent(alloc, t);
                continue;
            }
            return null;
        }
        if (int_str != null && ident_str != null) {
            const c = std.fmt.allocPrint(alloc, "{s} {s}", .{ int_str.?, ident_str.? }) catch return null;
            return GridLineRes{ canon: c, is_pure_ident: false };
        }
    }
    return null;
}

fn splitGridSlashParts(alloc: std.mem.Allocator, str: []const u8, parts: *std.ArrayListUnmanaged([]const u8)): bool {
    let cur: std.ArrayListUnmanaged(u8) = .empty;
    let paren: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < str.len) : (i += 1) {
        const ch = str[i];
        if (quote != 0) {
            cur.append(alloc, ch) catch {};
            if (ch == '\\' && i + 1 < str.len) { i += 1; cur.append(alloc, str[i]) catch {}; }
            else if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { quote = ch; cur.append(alloc, ch) catch {}; continue; }
        if (ch == '(') { paren += 1; cur.append(alloc, ch) catch {}; continue; }
        if (ch == ')') { if (paren > 0) paren -= 1; cur.append(alloc, ch) catch {}; continue; }
        if (ch == '/' && paren == 0) {
            const t = trimCss(cur.items);
            if (t.len == 0) return false;
            parts.append(alloc, t) catch {};
            cur = .empty;
            continue;
        }
        cur.append(alloc, ch) catch {};
    }
    const tail = trimCss(cur.items);
    if (tail.len == 0) return false;
    parts.append(alloc, tail) catch {};
    return true;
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

fn normalizePositionTryFallbacks(alloc: std.mem.Allocator, val: []const u8): ([]const u8)? {
    const s = trimCss(val);
    if (s.len == 0) return null;
    if (eqlIgnoreCase(s, "none")) return "none";
    const items = splitTopLevelComma(alloc, s);
    if (items.len == 0) return null;
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    for (item of items) {
        const toks = splitCssTokens(alloc, item);
        if (toks.len == 0) return null;
        const t0l = toLowerAlloc(alloc, toks[0]);
        if (isTryArea(t0l)) {
            if (toks.len == 1) { out.append(alloc, t0l) catch {}; continue; }
            if (toks.len == 2) {
                const t1l = toLowerAlloc(alloc, toks[1]);
                if (!isTryArea(t1l)) return null;
                if ((isAreaH(t0l) && isAreaH(t1l)) || (isAreaV(t0l) && isAreaV(t1l))) return null;
                if (std.mem.eql(u8, t0l, t1l) && isAreaBoth(t0l)) { out.append(alloc, t0l) catch {}; continue; }
                if (isAreaV(t0l) || isAreaH(t1l)) {
                    out.append(alloc, std.fmt.allocPrint(alloc, "{s} {s}", .{ t1l, t0l }) catch t0l) catch {};
                } else {
                    out.append(alloc, std.fmt.allocPrint(alloc, "{s} {s}", .{ t0l, t1l }) catch t0l) catch {};
                }
                continue;
            }
            return null;
        }
        let dashed: ([]const u8)? = null;
        let tactics: std.ArrayListUnmanaged([]const u8) = .empty;
        let j: usize = 0;
        while (j < toks.len) : (j += 1) {
            if (toks[j].len > 2 && toks[j][0] == '-' && toks[j][1] == '-') {
                if (dashed != null || (j > 0 && j < toks.len - 1)) return null;
                dashed = toks[j];
            } else {
                const tkl = toLowerAlloc(alloc, toks[j]);
                if (isTryTactic(tkl)) {
                    for (prev of tactics.items) {
                        if (std.mem.eql(u8, prev, tkl)) return null;
                    }
                    tactics.append(alloc, tkl) catch {};
                } else {
                    return null;
                }
            }
        }
        if (dashed == null && tactics.items.len == 0) return null;
        let parts: std.ArrayListUnmanaged([]const u8) = .empty;
        if (d := dashed) parts.append(alloc, d) catch {};
        for (tac of tactics.items) parts.append(alloc, tac) catch {};
        out.append(alloc, joinSlices(alloc, parts.items, " ")) catch {};
    }
    return joinSlices(alloc, out.items, ", ");
}

struct GridAreaInfo {
    name: []const u8,
    min_r: usize,
    max_r: usize,
    min_c: usize,
    max_c: usize,
    count: usize,
}

fn parseGridTemplateAreasRows(alloc: std.mem.Allocator, str: []const u8, rows: *std.ArrayListUnmanaged([][]const u8)): bool {
    const s = trimCss(str);
    if (s.len == 0) return false;
    if (eqlIgnoreCase(s, "none")) return true;
    let str_toks: std.ArrayListUnmanaged([]const u8) = .empty;
    let idx: usize = 0;
    while (idx < s.len) {
        while (idx < s.len && isCssWs(s[idx])) idx += 1;
        if (idx >= s.len) break;
        const q = s[idx];
        if (q != '"' && q != '\'') return false;
        idx += 1;
        let inner: std.ArrayListUnmanaged(u8) = .empty;
        let closed = false;
        while (idx < s.len) {
            const ch = s[idx];
            idx += 1;
            if (ch == '\\' && idx < s.len) { inner.append(alloc, s[idx]) catch {}; idx += 1; continue; }
            if (ch == q) { closed = true; break; }
            inner.append(alloc, ch) catch {};
        }
        if (!closed) return false;
        str_toks.append(alloc, inner.items) catch {};
    }
    if (str_toks.items.len == 0) return false;
    let cols: usize? = null;
    let areas: std.ArrayListUnmanaged(GridAreaInfo) = .empty;
    let r: usize = 0;
    while (r < str_toks.items.len) : (r += 1) {
        const inner = str_toks.items[r];
        let cells: std.ArrayListUnmanaged([]const u8) = .empty;
        let ci: usize = 0;
        while (ci < inner.len) {
            while (ci < inner.len && isCssWs(inner[ci])) ci += 1;
            if (ci >= inner.len) break;
            if (inner[ci] == '.') {
                while (ci < inner.len && inner[ci] == '.') ci += 1;
                cells.append(alloc, ".") catch {};
            } else if (isIdentChar(inner[ci]) || inner[ci] >= 0x80) {
                const start = ci;
                while (ci < inner.len && (isIdentChar(inner[ci]) || inner[ci] >= 0x80)) ci += 1;
                cells.append(alloc, inner[start..ci]) catch {};
            } else {
                return false;
            }
        }
        if (cells.items.len == 0) return false;
        if (c_len := cols) {
            if (cells.items.len != c_len) return false;
        } else {
            cols = cells.items.len;
        }
        let c: usize = 0;
        while (c < cells.items.len) : (c += 1) {
            const cell = cells.items[c];
            if (std.mem.eql(u8, cell, ".")) continue;
            let found = false;
            for (*info of areas.items) {
                if (std.mem.eql(u8, info.name, cell)) {
                    if (r < info.min_r) info.min_r = r;
                    if (r > info.max_r) info.max_r = r;
                    if (c < info.min_c) info.min_c = c;
                    if (c > info.max_c) info.max_c = c;
                    info.count += 1;
                    found = true;
                    break;
                }
            }
            if (!found) {
                areas.append(alloc, GridAreaInfo{ name: cell, min_r: r, max_r: r, min_c: c, max_c: c, count: 1 }) catch {};
            }
        }
        rows.append(alloc, cells.items) catch {};
    }
    for (info of areas.items) {
        const rect_sz = (info.max_r - info.min_r + 1) * (info.max_c - info.min_c + 1);
        if (rect_sz != info.count) return false;
        let rr = info.min_r;
        while (rr <= info.max_r) : (rr += 1) {
            let cc = info.min_c;
            while (cc <= info.max_c) : (cc += 1) {
                if (!std.mem.eql(u8, rows.items[rr][cc], info.name)) return false;
            }
        }
    }
    return true;
}

fn isIntrinsicLength(t: []const u8): bool {
    if (t.len == 0) return false;
    if (indexOfChar(t, '%') != null) return false;
    if (t.len >= 2 && t[0] == '-' && isDigitAscii(t[1])) return false;
    if (startsWithIgnoreCase(t, "calc(") || startsWithIgnoreCase(t, "min(") || startsWithIgnoreCase(t, "max(") || startsWithIgnoreCase(t, "clamp(")) return true;
    if (std.mem.eql(u8, t, "0") || std.mem.eql(u8, t, "+0")) return true;
    let s = t;
    if (s[0] == '+') s = s[1..];
    const pn = parseNumberPrefix(s) ?? return false;
    const u = s[pn.end..];
    if (u.len == 0) return false;
    const units: [21][]const u8 = [
        "px", "em", "rem", "vw", "vh", "vmin", "vmax", "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
        "ex", "ch", "pt", "pc", "in", "cm", "mm", "q",
    ];
    for (cand of units) if (eqlIgnoreCase(u, cand)) return true;
    return false;
}

fn parseSingleIntrinsic(alloc: std.mem.Allocator, toks: []const []const u8): ([]const u8)? {
    if (toks.len == 0) return null;
    if (toks.len == 1) {
        if (eqlIgnoreCase(toks[0], "none")) return "none";
        if (isIntrinsicLength(toks[0])) { const t0 = toks[0]; return t0; }
        return null;
    }
    if (toks.len == 2) {
        if (eqlIgnoreCase(toks[0], "auto")) {
            if (eqlIgnoreCase(toks[1], "none")) return "auto none";
            if (isIntrinsicLength(toks[1])) return std.fmt.allocPrint(alloc, "auto {s}", .{ toks[1] }) catch null;
        }
        return null;
    }
    return null;
}

fn parseContainIntrinsicSize(alloc: std.mem.Allocator, str: []const u8): ([2][]const u8)? {
    const toks = splitCssTokens(alloc, trimCss(str));
    if (toks.len == 0) return null;
    if (toks.len == 1) {
        const it = parseSingleIntrinsic(alloc, toks[0..1]) ?? return null;
        const p: [2][]const u8 = [it, it];
        return p;
    }
    if (toks.len == 2) {
        if (eqlIgnoreCase(toks[0], "auto")) {
            const it = parseSingleIntrinsic(alloc, toks[0..2]) ?? return null;
            const p: [2][]const u8 = [it, it];
            return p;
        }
        const it1 = parseSingleIntrinsic(alloc, toks[0..1]) ?? return null;
        const it2 = parseSingleIntrinsic(alloc, toks[1..2]) ?? return null;
        const p: [2][]const u8 = [it1, it2];
        return p;
    }
    if (toks.len == 3) {
        if (eqlIgnoreCase(toks[0], "auto")) {
            const it1 = parseSingleIntrinsic(alloc, toks[0..2]) ?? return null;
            const it2 = parseSingleIntrinsic(alloc, toks[2..3]) ?? return null;
            const p: [2][]const u8 = [it1, it2];
            return p;
        } else if (eqlIgnoreCase(toks[1], "auto")) {
            const it1 = parseSingleIntrinsic(alloc, toks[0..1]) ?? return null;
            const it2 = parseSingleIntrinsic(alloc, toks[1..3]) ?? return null;
            const p: [2][]const u8 = [it1, it2];
            return p;
        }
        return null;
    }
    if (toks.len == 4) {
        if (eqlIgnoreCase(toks[0], "auto") && eqlIgnoreCase(toks[2], "auto")) {
            const it1 = parseSingleIntrinsic(alloc, toks[0..2]) ?? return null;
            const it2 = parseSingleIntrinsic(alloc, toks[2..4]) ?? return null;
            const p: [2][]const u8 = [it1, it2];
            return p;
        }
        return null;
    }
    return null;
}

fn parseNormalizeImageSet(nctx: NormCtx, raw: []const u8): ([]const u8)? {
    const s = trimCss(raw);
    let body_start: usize = 0;
    if (startsWithIgnoreCase(s, "image-set(")) body_start = 10
    else if (startsWithIgnoreCase(s, "-webkit-image-set(")) body_start = 18
    else return null;
    if (s.len == 0 || s[s.len - 1] != ')') return null;
    const inner_raw = trimCss(s[body_start .. s.len - 1]);
    if (inner_raw.len == 0) return null;
    const items = splitTopLevelComma(nctx.alloc, inner_raw);
    if (items.len == 0) return null;

    let out_items: std.ArrayListUnmanaged([]const u8) = .empty;
    for (it_raw of items) {
        const it = trimCss(it_raw);
        if (it.len == 0) return null;
        const toks = splitCssTokens(nctx.alloc, it);
        if (toks.len < 1 || toks.len > 3) return null;
        const img_tk = toks[0];
        let img_norm: []const u8 = "";
        if (img_tk.len >= 2 && ((img_tk[0] == '"' && img_tk[img_tk.len - 1] == '"') || (img_tk[0] == '\'' && img_tk[img_tk.len - 1] == '\''))) {
            img_norm = std.fmt.allocPrint(nctx.alloc, "url(\"{s}\")", .{ img_tk[1 .. img_tk.len - 1] }) catch return null;
        } else if (startsWithIgnoreCase(img_tk, "url(") && img_tk[img_tk.len - 1] == ')') {
            let u_in = trimCss(img_tk[4 .. img_tk.len - 1]);
            if (u_in.len >= 2 && ((u_in[0] == '"' && u_in[u_in.len - 1] == '"') || (u_in[0] == '\'' && u_in[u_in.len - 1] == '\''))) {
                u_in = trimCss(u_in[1 .. u_in.len - 1]);
            }
            img_norm = std.fmt.allocPrint(nctx.alloc, "url(\"{s}\")", .{ u_in }) catch return null;
        } else if (startsWithIgnoreCase(img_tk, "linear-gradient(") || startsWithIgnoreCase(img_tk, "radial-gradient(") || startsWithIgnoreCase(img_tk, "conic-gradient(") || startsWithIgnoreCase(img_tk, "repeating-linear-gradient(") || startsWithIgnoreCase(img_tk, "repeating-radial-gradient(") || startsWithIgnoreCase(img_tk, "repeating-conic-gradient(")) {
            img_norm = img_tk;
        } else if (startsWithIgnoreCase(img_tk, "image(") && img_tk[img_tk.len - 1] == ')') {
            const im_in = trimCss(img_tk[6 .. img_tk.len - 1]);
            if (im_in.len == 0 || !callIsValidColor(nctx, im_in)) return null;
            img_norm = img_tk;
        } else {
            return null;
        }

        let res_norm: []const u8 = "";
        let type_norm: []const u8 = "";
        let ti: usize = 1;
        while (ti < toks.len) : (ti += 1) {
            const tkl = toLowerAlloc(nctx.alloc, toks[ti]);
            if (endsWithIgnoreCase(tkl, "x") || endsWithIgnoreCase(tkl, "dppx") || endsWithIgnoreCase(tkl, "dpi") || endsWithIgnoreCase(tkl, "dpcm")) {
                if (pn := parseNumberPrefix(tkl)) {
                    const u = tkl[pn.end..];
                    if (std.mem.eql(u8, u, "x") || std.mem.eql(u8, u, "dppx") || std.mem.eql(u8, u, "dpi") || std.mem.eql(u8, u, "dpcm")) {
                        if (res_norm.len > 0) return null;
                        res_norm = tkl;
                        continue;
                    }
                }
            }
            if (startsWithIgnoreCase(tkl, "calc(") || startsWithIgnoreCase(tkl, "min(") || startsWithIgnoreCase(tkl, "max(") || startsWithIgnoreCase(tkl, "clamp(")) {
                if (res_norm.len > 0) return null;
                res_norm = canonicalizeCalcToken(nctx.alloc, toks[ti]);
                continue;
            }
            if (startsWithIgnoreCase(toks[ti], "type(") && toks[ti][toks[ti].len - 1] == ')') {
                if (type_norm.len > 0) return null;
                const t_in = trimCss(toks[ti][5 .. toks[ti].len - 1]);
                if (t_in.len >= 2 && ((t_in[0] == '"' && t_in[t_in.len - 1] == '"') || (t_in[0] == '\'' && t_in[t_in.len - 1] == '\''))) {
                    type_norm = std.fmt.allocPrint(nctx.alloc, "type(\"{s}\")", .{ t_in[1 .. t_in.len - 1] }) catch return null;
                    continue;
                }
                return null;
            }
            return null;
        }
        let parts: std.ArrayListUnmanaged([]const u8) = .empty;
        parts.append(nctx.alloc, img_norm) catch {};
        parts.append(nctx.alloc, if (res_norm.len > 0) res_norm else "1x") catch {};
        if (type_norm.len > 0) parts.append(nctx.alloc, type_norm) catch {};
        out_items.append(nctx.alloc, joinSlices(nctx.alloc, parts.items, " ")) catch {};
    }
    return std.fmt.allocPrint(nctx.alloc, "image-set({s})", .{ joinSlices(nctx.alloc, out_items.items, ", ") }) catch null;
}

fn isFontStretchKw(t: []const u8): bool {
    const kws: [8][]const u8 = [
        "ultra-condensed", "extra-condensed", "condensed", "semi-condensed",
        "semi-expanded", "expanded", "extra-expanded", "ultra-expanded",
    ];
    for (kw of kws) if (eqlIgnoreCase(t, kw)) return true;
    return false;
}

fn isFontSizeKw(t: []const u8): bool {
    const kws: [10][]const u8 = [
        "xx-small", "x-small", "small", "medium", "large", "x-large", "xx-large", "xxx-large", "smaller", "larger",
    ];
    for (kw of kws) if (eqlIgnoreCase(t, kw)) return true;
    return false;
}

fn isFontLenPctTok(t: []const u8): bool {
    if (startsWithIgnoreCase(t, "calc(") || startsWithIgnoreCase(t, "min(") || startsWithIgnoreCase(t, "max(") || startsWithIgnoreCase(t, "clamp(")) return true;
    if (std.mem.eql(u8, t, "0") || std.mem.eql(u8, t, "+0")) return true;
    let s = t;
    if (s.len > 0 && s[0] == '+') s = s[1..];
    const pn = parseNumberPrefix(s) ?? return false;
    const u = s[pn.end..];
    return u.len > 0;
}

fn parseObliqueAngleDeg(t: []const u8): f64? {
    const pn = parseNumberPrefix(t) ?? return null;
    const u = t[pn.end..];
    if (eqlIgnoreCase(u, "deg")) return pn.val;
    if (eqlIgnoreCase(u, "turn")) return pn.val * 360.0;
    if (eqlIgnoreCase(u, "grad")) return pn.val * 0.9;
    if (eqlIgnoreCase(u, "rad")) return pn.val * 180.0 / std.math.pi;
    return null;
}

fn parseAndNormalizeFontShorthand(nctx: NormCtx, trimmed: []const u8): ([]const u8)? {
    const low = toLowerAlloc(nctx.alloc, trimmed);
    if (hasWordPrefixCI(low, "var(")) return trimmed;
    const sys_fonts: [6][]const u8 = [ "caption", "icon", "menu", "message-box", "small-caption", "status-bar" ];
    for (sf of sys_fonts) {
        if (std.mem.eql(u8, low, sf)) return sf;
    }
    let toks: std.ArrayListUnmanaged([]const u8) = .empty;
    let cur: std.ArrayListUnmanaged(u8) = .empty;
    let d: i32 = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        const ch = trimmed[i];
        if (q != 0) {
            cur.append(nctx.alloc, ch) catch {};
            if (ch == '\\' && i + 1 < trimmed.len) { i += 1; cur.append(nctx.alloc, trimmed[i]) catch {}; }
            else if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { q = ch; cur.append(nctx.alloc, ch) catch {}; continue; }
        if (ch == '(') { d += 1; cur.append(nctx.alloc, ch) catch {}; continue; }
        if (ch == ')' && d > 0) { d -= 1; cur.append(nctx.alloc, ch) catch {}; continue; }
        if (d == 0 && isCssWs(ch)) {
            if (cur.items.len > 0) { toks.append(nctx.alloc, cur.items) catch {}; cur = .empty; }
            continue;
        }
        if (d == 0 && ch == '/') {
            if (cur.items.len > 0) { toks.append(nctx.alloc, cur.items) catch {}; cur = .empty; }
            toks.append(nctx.alloc, "/") catch {};
            continue;
        }
        cur.append(nctx.alloc, ch) catch {};
    }
    if (cur.items.len > 0) toks.append(nctx.alloc, cur.items) catch {};
    if (q != 0 || d != 0 || toks.items.len < 2) return null;

    let idx: usize = 0;
    let style_val: []const u8 = "";
    let variant_val: []const u8 = "";
    let weight_val: []const u8 = "";
    let stretch_val: []const u8 = "";
    let has_style = false;
    let has_variant = false;
    let has_weight = false;
    let has_stretch = false;
    let normal_count: i32 = 0;
    let t: []const u8 = "";
    let tl: []const u8 = "";
    while (idx < toks.items.len) {
        t = toks.items[idx];
        tl = toLowerAlloc(nctx.alloc, t);
        if (std.mem.eql(u8, tl, "normal")) {
            normal_count += 1;
            const total = (if (has_style) @as(i32, 1) else 0) + (if (has_variant) @as(i32, 1) else 0) + (if (has_weight) @as(i32, 1) else 0) + (if (has_stretch) @as(i32, 1) else 0) + normal_count;
            if (total > 4) return null;
            idx += 1;
            continue;
        }
        if (std.mem.eql(u8, tl, "italic") || std.mem.eql(u8, tl, "oblique")) {
            if (has_style) return null;
            has_style = true;
            style_val = tl;
            idx += 1;
            if (std.mem.eql(u8, tl, "oblique") && idx < toks.items.len) {
                if (adeg := parseObliqueAngleDeg(toks.items[idx])) {
                    if (adeg < -90.0 || adeg > 90.0) return null;
                    if (adeg == 0.0) {
                        style_val = "normal";
                    } else {
                        style_val = std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ style_val, toLowerAlloc(nctx.alloc, toks.items[idx]) }) catch style_val;
                    }
                    idx += 1;
                }
            }
            continue;
        }
        if (std.mem.eql(u8, tl, "small-caps")) {
            if (has_variant) return null;
            has_variant = true;
            variant_val = "small-caps";
            idx += 1;
            continue;
        }
        let is_wt = std.mem.eql(u8, tl, "bold") || std.mem.eql(u8, tl, "bolder") || std.mem.eql(u8, tl, "lighter");
        if (!is_wt) {
            if (nv := parseFullNumber(tl)) {
                if (nv >= 1.0 && nv <= 1000.0 && tl[0] != '+' && tl[0] != '-') is_wt = true;
            }
        }
        if (!is_wt && (startsWithIgnoreCase(tl, "calc(") || startsWithIgnoreCase(tl, "min(") || startsWithIgnoreCase(tl, "max(") || startsWithIgnoreCase(tl, "clamp("))) {
            if (callIsValidCssValue(nctx, "font-weight", t)) is_wt = true;
        }
        if (is_wt) {
            if (has_weight) return null;
            has_weight = true;
            weight_val = if (startsWithIgnoreCase(tl, "calc(") || startsWithIgnoreCase(tl, "min(") || startsWithIgnoreCase(tl, "max(") || startsWithIgnoreCase(tl, "clamp("))
                canonicalizeCalcToken(nctx.alloc, t)
            else
                tl;
            idx += 1;
            continue;
        }
        if (isFontStretchKw(tl)) {
            if (has_stretch) return null;
            has_stretch = true;
            stretch_val = tl;
            idx += 1;
            continue;
        }
        break;
    }

    const total = (if (has_style) @as(i32, 1) else 0) + (if (has_variant) @as(i32, 1) else 0) + (if (has_weight) @as(i32, 1) else 0) + (if (has_stretch) @as(i32, 1) else 0) + normal_count;
    if (total > 4) return null;
    if (idx >= toks.items.len || (!isFontSizeKw(toks.items[idx]) && !isFontLenPctTok(toks.items[idx]))) return null;
    const size_tok = toks.items[idx];
    idx += 1;
    let lh_tok: []const u8 = "";
    if (idx < toks.items.len && std.mem.eql(u8, toks.items[idx], "/")) {
        idx += 1;
        if (idx >= toks.items.len) return null;
        const raw_lh = toks.items[idx];
        let is_lh = eqlIgnoreCase(raw_lh, "normal") || isFontLenPctTok(raw_lh);
        if (!is_lh) {
            if (nv := parseFullNumber(raw_lh)) {
                if (nv >= 0.0) is_lh = true;
            }
        }
        if (!is_lh) return null;
        idx += 1;
        if (!eqlIgnoreCase(raw_lh, "normal")) lh_tok = raw_lh;
    }
    if (idx >= toks.items.len) return null;
    for (tk of toks.items[idx..]) {
        if (std.mem.eql(u8, tk, "/")) return null;
    }
    const fam_str = joinSlices(nctx.alloc, toks.items[idx..], " ");
    if (!callIsValidCssValue(nctx, "font-family", fam_str)) return null;
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    if (style_val.len > 0) out.append(nctx.alloc, style_val) catch {};
    if (variant_val.len > 0) out.append(nctx.alloc, variant_val) catch {};
    if (weight_val.len > 0) out.append(nctx.alloc, weight_val) catch {};
    if (stretch_val.len > 0) out.append(nctx.alloc, stretch_val) catch {};
    out.append(nctx.alloc, if (startsWithIgnoreCase(size_tok, "calc(")) canonicalizeCalcToken(nctx.alloc, size_tok) else toLowerAlloc(nctx.alloc, size_tok)) catch {};
    if (lh_tok.len > 0) {
        out.append(nctx.alloc, "/") catch {};
        out.append(nctx.alloc, if (startsWithIgnoreCase(lh_tok, "calc(")) canonicalizeCalcToken(nctx.alloc, lh_tok) else toLowerAlloc(nctx.alloc, lh_tok)) catch {};
    }
    for (tk of toks.items[idx..]) {
        if (tk.len >= 2 && ((tk[0] == '"' && tk[tk.len - 1] == '"') || (tk[0] == '\'' && tk[tk.len - 1] == '\''))) {
            out.append(nctx.alloc, escapeCssQuotedInner(nctx.alloc, tk[1 .. tk.len - 1])) catch {};
        } else {
            out.append(nctx.alloc, tk) catch {};
        }
    }
    return joinSlices(nctx.alloc, out.items, " ");
}

struct GridTemplateRes {
    rows: []const u8,
    columns: []const u8,
    areas: []const u8,
    canonical: []const u8,
}

struct GridLanesRes {
    rows: []const u8,
    columns: []const u8,
    areas: []const u8,
    direction: []const u8,
    canonical: []const u8,
}

struct GridRes {
    rows: []const u8,
    columns: []const u8,
    areas: []const u8,
    auto_flow: []const u8,
    auto_rows: []const u8,
    auto_columns: []const u8,
    canonical: []const u8,
}

fn tokGridTemplate(alloc: std.mem.Allocator, str: []const u8): []const []const u8 {
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    let c: std.ArrayListUnmanaged(u8) = .empty;
    let p: i32 = 0;
    let b: i32 = 0;
    let qt: u8 = 0;
    let i: usize = 0;
    while (i < str.len) : (i += 1) {
        const ch = str[i];
        if (qt != 0) {
            c.append(alloc, ch) catch {};
            if (ch == '\\' && i + 1 < str.len) { i += 1; c.append(alloc, str[i]) catch {}; }
            else if (ch == qt) { qt = 0; out.append(alloc, c.items) catch {}; c = .empty; }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            if (c.items.len > 0) { out.append(alloc, c.items) catch {}; c = .empty; }
            qt = ch;
            c.append(alloc, ch) catch {};
            continue;
        }
        if (ch == '(') p += 1
        else if (ch == ')' && p > 0) p -= 1
        else if (ch == '[' && p == 0) {
            if (c.items.len > 0) { out.append(alloc, c.items) catch {}; c = .empty; }
            b += 1;
        } else if (ch == ']' && p == 0 && b > 0) {
            b -= 1;
            c.append(alloc, ch) catch {};
            if (b == 0) { out.append(alloc, c.items) catch {}; c = .empty; }
            continue;
        }
        if (p == 0 && b == 0 && isCssWs(ch)) {
            if (c.items.len > 0) { out.append(alloc, c.items) catch {}; c = .empty; }
        } else {
            c.append(alloc, ch) catch {};
        }
    }
    if (c.items.len > 0) out.append(alloc, c.items) catch {};
    return out.items;
}

fn splitGridBracketSlash(alloc: std.mem.Allocator, trimmed: []const u8, parts: *std.ArrayListUnmanaged([]const u8)): bool {
    let cur: std.ArrayListUnmanaged(u8) = .empty;
    let pd: i32 = 0;
    let bd: i32 = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        const ch = trimmed[i];
        if (q != 0) {
            cur.append(alloc, ch) catch {};
            if (ch == '\\' && i + 1 < trimmed.len) { i += 1; cur.append(alloc, trimmed[i]) catch {}; }
            else if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { q = ch; cur.append(alloc, ch) catch {}; continue; }
        if (ch == '(') pd += 1
        else if (ch == ')' && pd > 0) pd -= 1
        else if (ch == '[' && pd == 0) bd += 1
        else if (ch == ']' && pd == 0 && bd > 0) bd -= 1;
        if (pd == 0 && bd == 0 && ch == '/') {
            parts.append(alloc, trimCss(cur.items)) catch {};
            cur = .empty;
        } else {
            cur.append(alloc, ch) catch {};
        }
    }
    parts.append(alloc, trimCss(cur.items)) catch {};
    return q == 0 && pd == 0 && bd == 0;
}

fn isGridLineTok(t: []const u8): bool {
    return t.len >= 2 && t[0] == '[' && t[t.len - 1] == ']';
}

fn parseGridLanesShorthand(nctx: NormCtx, trimmed: []const u8): GridLanesRes? {
    const low = toLowerAlloc(nctx.alloc, trimmed);
    if (hasWordPrefixCI(low, "var(")) {
        return GridLanesRes{ rows: trimmed, columns: trimmed, areas: trimmed, direction: trimmed, canonical: trimmed };
    }
    if (std.mem.eql(u8, low, "none")) {
        return GridLanesRes{ rows: "none", columns: "none", areas: "none", direction: "column", canonical: "none" };
    }
    const toks = tokGridTemplate(nctx.alloc, trimmed);
    if (toks.len == 0) return null;
    let area_raw: []const u8 = "";
    let has_area = false;
    let has_normal = false;
    let axis: []const u8 = "";
    let has_fill_rev = false;
    let has_track_rev = false;
    let first_rev_fill = false;
    let dir_done = false;
    let in_dir = false;
    let track_toks: std.ArrayListUnmanaged([]const u8) = .empty;
    for (tk of toks) {
        const tl = toLowerAlloc(nctx.alloc, tk);
        if (isGridStrTok(tk)) {
            if (has_area) return null;
            const inner_area = trimCss(tk[1 .. tk.len - 1]);
            if (inner_area.len == 0) return null;
            area_raw = inner_area;
            has_area = true;
            if (in_dir) { dir_done = true; in_dir = false; }
        } else if (std.mem.eql(u8, tl, "normal")) {
            if (has_normal || axis.len > 0 || has_fill_rev || has_track_rev || dir_done) return null;
            has_normal = true;
            dir_done = true;
        } else if (std.mem.eql(u8, tl, "row") || std.mem.eql(u8, tl, "column")) {
            if (has_normal || axis.len > 0 || dir_done) return null;
            axis = tl;
            in_dir = true;
        } else if (std.mem.eql(u8, tl, "fill-reverse")) {
            if (has_normal || axis.len == 0 || has_fill_rev || dir_done) return null;
            if (!has_track_rev) first_rev_fill = true;
            has_fill_rev = true;
            in_dir = true;
        } else if (std.mem.eql(u8, tl, "track-reverse")) {
            if (has_normal || axis.len == 0 || has_track_rev || dir_done) return null;
            has_track_rev = true;
            in_dir = true;
        } else {
            if (in_dir) { dir_done = true; in_dir = false; }
            track_toks.append(nctx.alloc, tk) catch return null;
        }
    }
    let dir: []const u8 = "column";
    if (has_normal) {
        dir = "normal";
    } else if (axis.len > 0) {
        let d_parts: std.ArrayListUnmanaged([]const u8) = .empty;
        d_parts.append(nctx.alloc, axis) catch {};
        if (has_fill_rev && has_track_rev) {
            if (first_rev_fill) {
                d_parts.append(nctx.alloc, "fill-reverse") catch {};
                d_parts.append(nctx.alloc, "track-reverse") catch {};
            } else {
                d_parts.append(nctx.alloc, "track-reverse") catch {};
                d_parts.append(nctx.alloc, "fill-reverse") catch {};
            }
        } else if (has_fill_rev) {
            d_parts.append(nctx.alloc, "fill-reverse") catch {};
        } else if (has_track_rev) {
            d_parts.append(nctx.alloc, "track-reverse") catch {};
        }
        dir = joinSlices(nctx.alloc, d_parts.items, " ");
    }
    const is_row = std.mem.eql(u8, axis, "row");
    let tracks_raw: []const u8 = "";
    if (track_toks.items.len > 0) {
        tracks_raw = joinSlices(nctx.alloc, track_toks.items, " ");
    }
    let tracks_n: []const u8 = "none";
    if (tracks_raw.len > 0) {
        if (is_row) {
            if (!callIsValidCssValue(nctx, "grid-template-rows", tracks_raw)) return null;
            tracks_n = normalizeCssSpecifiedValue(nctx, "grid-template-rows", tracks_raw);
        } else {
            if (!callIsValidCssValue(nctx, "grid-template-columns", tracks_raw)) return null;
            tracks_n = normalizeCssSpecifiedValue(nctx, "grid-template-columns", tracks_raw);
        }
    }
    let areas_n: []const u8 = "none";
    let area_canon: []const u8 = "";
    if (has_area) {
        const cells = splitCssTokens(nctx.alloc, area_raw);
        let norm_cells: std.ArrayListUnmanaged([]const u8) = .empty;
        let row_areas: std.ArrayListUnmanaged([]const u8) = .empty;
        for (c of cells) {
            let all_dots = c.len > 0;
            for (ch of c) if (ch != '.') { all_dots = false; break; }
            const nc = if (all_dots) "." else c;
            norm_cells.append(nctx.alloc, nc) catch {};
            row_areas.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ nc }) catch nc) catch {};
        }
        area_canon = std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ joinSlices(nctx.alloc, norm_cells.items, " ") }) catch "";
        areas_n = if (is_row) joinSlices(nctx.alloc, row_areas.items, " ") else area_canon;
    }
    let canon_parts: std.ArrayListUnmanaged([]const u8) = .empty;
    if (area_canon.len > 0) canon_parts.append(nctx.alloc, area_canon) catch {};
    if (!std.mem.eql(u8, tracks_n, "none")) canon_parts.append(nctx.alloc, tracks_n) catch {};
    canon_parts.append(nctx.alloc, dir) catch {};
    return GridLanesRes{
        rows: if (is_row) tracks_n else "none",
        columns: if (is_row) "none" else tracks_n,
        areas: areas_n,
        direction: dir,
        canonical: joinSlices(nctx.alloc, canon_parts.items, " "),
    };
}

fn serializeGridLanesFromLonghands(alloc: std.mem.Allocator, r: []const u8, c: []const u8, a: []const u8, d: []const u8): []const u8 {
    const is_row = std.mem.eql(u8, d, "row") || std.mem.startsWith(u8, d, "row ");
    const tracks = if (is_row) r else c;
    let parts: std.ArrayListUnmanaged([]const u8) = .empty;
    if (a.len > 0 && !std.mem.eql(u8, a, "none")) {
        const a_toks = tokGridTemplate(alloc, a);
        let cells: std.ArrayListUnmanaged([]const u8) = .empty;
        for (at of a_toks) {
            if (isGridStrTok(at)) {
                const inner = trimCss(at[1 .. at.len - 1]);
                for (cell of splitCssTokens(alloc, inner)) {
                    cells.append(alloc, cell) catch {};
                }
            }
        }
        if (cells.items.len > 0) {
            parts.append(alloc, std.fmt.allocPrint(alloc, "\"{s}\"", .{ joinSlices(alloc, cells.items, " ") }) catch a) catch {};
        }
    }
    if (tracks.len > 0 && !std.mem.eql(u8, tracks, "none")) {
        parts.append(alloc, tracks) catch {};
    }
    if (d.len > 0) parts.append(alloc, d) catch {};
    return joinSlices(alloc, parts.items, " ");
}

fn isGridStrTok(t: []const u8): bool {
    return t.len >= 2 && ((t[0] == '"' && t[t.len - 1] == '"') || (t[0] == '\'' && t[t.len - 1] == '\''));
}

fn parseGridTemplateShorthand(nctx: NormCtx, trimmed: []const u8): GridTemplateRes? {
    const low = toLowerAlloc(nctx.alloc, trimmed);
    if (hasWordPrefixCI(low, "var(")) {
        return GridTemplateRes{ rows: trimmed, columns: trimmed, areas: trimmed, canonical: trimmed };
    }
    if (std.mem.eql(u8, low, "none")) {
        return GridTemplateRes{ rows: "none", columns: "none", areas: "none", canonical: "none" };
    }
    let slash_list: std.ArrayListUnmanaged([]const u8) = .empty;
    if (!splitGridBracketSlash(nctx.alloc, trimmed, &slash_list)) return null;
    const slash_parts = slash_list.items;
    if (slash_parts.len > 2) return null;
    const has_quotes = indexOfChar(slash_parts[0], '"') != null || indexOfChar(slash_parts[0], '\'') != null;
    if (!has_quotes) {
        if (slash_parts.len != 2 || slash_parts[0].len == 0 || slash_parts[1].len == 0) return null;
        if (!callIsValidCssValue(nctx, "grid-template-rows", slash_parts[0])) return null;
        if (!callIsValidCssValue(nctx, "grid-template-columns", slash_parts[1])) return null;
        const rows_n = normalizeCssSpecifiedValue(nctx, "grid-template-rows", slash_parts[0]);
        const cols_n = normalizeCssSpecifiedValue(nctx, "grid-template-columns", slash_parts[1]);
        if (std.mem.eql(u8, rows_n, "none") && std.mem.eql(u8, cols_n, "none")) {
            return GridTemplateRes{ rows: "none", columns: "none", areas: "none", canonical: "none" };
        }
        return GridTemplateRes{
            rows: rows_n,
            columns: cols_n,
            areas: "none",
            canonical: std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ rows_n, cols_n }) catch rows_n,
        };
    }

    let cols_n: []const u8 = "none";
    if (slash_parts.len == 2) {
        const col_str = slash_parts[1];
        if (col_str.len == 0 || eqlIgnoreCase(col_str, "none") || containsIgnoreCase(col_str, "repeat(")) return null;
        if (!callIsValidCssValue(nctx, "grid-template-columns", col_str)) return null;
        cols_n = normZeroPx(normalizeCssSpecifiedValue(nctx, "grid-template-columns", col_str));
    }
    const toks = tokGridTemplate(nctx.alloc, slash_parts[0]);
    if (toks.len == 0) return null;
    let area_toks: std.ArrayListUnmanaged([]const u8) = .empty;
    let row_out: std.ArrayListUnmanaged([]const u8) = .empty;
    let canon_out: std.ArrayListUnmanaged([]const u8) = .empty;
    let ti: usize = 0;
    let prev_trailing: []const []const u8 = EMPTY_STR_LIST[0..0];
    while (ti < toks.len) {
        let leading: []const []const u8 = EMPTY_STR_LIST[0..0];
        if (ti < toks.len && isGridLineTok(toks[ti])) {
            const probe = std.fmt.allocPrint(nctx.alloc, "{s} 10px", .{ toks[ti] }) catch "";
            if (!callIsValidCssValue(nctx, "grid-template-rows", probe)) return null;
            leading = splitCssTokens(nctx.alloc, trimCss(toks[ti][1 .. toks[ti].len - 1]));
            ti += 1;
        }
        if (ti >= toks.len || !isGridStrTok(toks[ti])) return null;
        let merged: std.ArrayListUnmanaged([]const u8) = .empty;
        for (pt of prev_trailing) merged.append(nctx.alloc, pt) catch {};
        for (lt of leading) merged.append(nctx.alloc, lt) catch {};
        prev_trailing = EMPTY_STR_LIST[0..0];
        if (merged.items.len > 0) {
            const ln_str = std.fmt.allocPrint(nctx.alloc, "[{s}]", .{ joinSlices(nctx.alloc, merged.items, " ") }) catch "";
            row_out.append(nctx.alloc, ln_str) catch {};
            canon_out.append(nctx.alloc, ln_str) catch {};
        }
        const str_raw = toks[ti];
        ti += 1;
        const inner_area = trimCss(str_raw[1 .. str_raw.len - 1]);
        if (inner_area.len == 0) return null;
        const cells = splitCssTokens(nctx.alloc, inner_area);
        let norm_cells: std.ArrayListUnmanaged([]const u8) = .empty;
        for (c of cells) {
            let all_dots = c.len > 0;
            for (ch of c) if (ch != '.') { all_dots = false; break; }
            norm_cells.append(nctx.alloc, if (all_dots) "." else c) catch {};
        }
        const norm_area = std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ joinSlices(nctx.alloc, norm_cells.items, " ") }) catch "";
        area_toks.append(nctx.alloc, norm_area) catch {};

        let track_sz: []const u8 = "auto";
        if (ti < toks.len && !isGridLineTok(toks[ti]) && !isGridStrTok(toks[ti])) {
            const cand = toks[ti];
            ti += 1;
            if (eqlIgnoreCase(cand, "none") || startsWithIgnoreCase(cand, "repeat(")) return null;
            if (!callIsValidCssValue(nctx, "grid-template-rows", cand)) return null;
            track_sz = if (isZeroToken(cand)) "0px" else if (startsWithIgnoreCase(cand, "calc(")) canonicalizeCalcToken(nctx.alloc, cand) else cand;
        }
        row_out.append(nctx.alloc, track_sz) catch {};
        canon_out.append(nctx.alloc, norm_area) catch {};
        if (!eqlIgnoreCase(track_sz, "auto")) canon_out.append(nctx.alloc, track_sz) catch {};

        if (ti < toks.len && isGridLineTok(toks[ti])) {
            const probe = std.fmt.allocPrint(nctx.alloc, "{s} 10px", .{ toks[ti] }) catch "";
            if (!callIsValidCssValue(nctx, "grid-template-rows", probe)) return null;
            prev_trailing = splitCssTokens(nctx.alloc, trimCss(toks[ti][1 .. toks[ti].len - 1]));
            ti += 1;
        }
    }
    if (area_toks.items.len == 0) return null;
    if (prev_trailing.len > 0) {
        const ln_str = std.fmt.allocPrint(nctx.alloc, "[{s}]", .{ joinSlices(nctx.alloc, prev_trailing, " ") }) catch "";
        row_out.append(nctx.alloc, ln_str) catch {};
        canon_out.append(nctx.alloc, ln_str) catch {};
    }
    const areas_str = joinSlices(nctx.alloc, area_toks.items, " ");
    const rows_str = joinSlices(nctx.alloc, row_out.items, " ");
    const canon_base = joinSlices(nctx.alloc, canon_out.items, " ");
    const canon_str = if (!std.mem.eql(u8, cols_n, "none"))
        (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ canon_base, cols_n }) catch canon_base)
    else
        canon_base;
    return GridTemplateRes{ rows: rows_str, columns: cols_n, areas: areas_str, canonical: canon_str };
}

struct GridAutoSideRes {
    dense: bool,
    track: []const u8,
}

fn parseGridAutoSide(nctx: NormCtx, side_str: []const u8): GridAutoSideRes? {
    const toks = splitCssTokens(nctx.alloc, side_str);
    let has_af = false;
    let has_dense = false;
    let idx: usize = 0;
    while (idx < toks.len && idx < 2) {
        if (eqlIgnoreCase(toks[idx], "auto-flow") && !has_af) { has_af = true; idx += 1; continue; }
        if (eqlIgnoreCase(toks[idx], "dense") && !has_dense) { has_dense = true; idx += 1; continue; }
        break;
    }
    if (!has_af) return null;
    const rest = joinSlices(nctx.alloc, toks[idx..], " ");
    if (rest.len > 0 && !callIsValidCssValue(nctx, "grid-auto-rows", rest)) return null;
    const rest_n = if (rest.len > 0) normalizeCssSpecifiedValue(nctx, "grid-auto-rows", rest) else "";
    return GridAutoSideRes{ dense: has_dense, track: rest_n };
}

fn parseGridShorthand(nctx: NormCtx, trimmed: []const u8): GridRes? {
    const low = toLowerAlloc(nctx.alloc, trimmed);
    if (hasWordPrefixCI(low, "var(")) {
        return GridRes{ rows: trimmed, columns: trimmed, areas: trimmed, auto_flow: trimmed, auto_rows: trimmed, auto_columns: trimmed, canonical: trimmed };
    }
    if (containsIgnoreCase(low, "auto-flow")) {
        let slash_list: std.ArrayListUnmanaged([]const u8) = .empty;
    if (!splitGridBracketSlash(nctx.alloc, trimmed, &slash_list)) return null;
    const slash_parts = slash_list.items;
        if (slash_parts.len != 2 || slash_parts[0].len == 0 || slash_parts[1].len == 0) return null;
        const left_af = containsIgnoreCase(slash_parts[0], "auto-flow");
        const right_af = containsIgnoreCase(slash_parts[1], "auto-flow");
        if (left_af && right_af) return null;
        if (left_af) {
            const af = parseGridAutoSide(nctx, slash_parts[0]) ?? return null;
            if (!callIsValidCssValue(nctx, "grid-template-columns", slash_parts[1])) return null;
            const cols_n = normalizeCssSpecifiedValue(nctx, "grid-template-columns", slash_parts[1]);
            const flow = if (af.dense) "dense" else "row";
            const auto_r = if (af.track.len > 0) af.track else "auto";
            const canon = std.fmt.allocPrint(nctx.alloc, "auto-flow{s}{s}{s} / {s}", .{
                if (af.dense) " dense" else "",
                if (af.track.len > 0) " " else "",
                af.track,
                cols_n,
            }) catch "";
            return GridRes{ rows: "none", columns: cols_n, areas: "none", auto_flow: flow, auto_rows: auto_r, auto_columns: "auto", canonical: canon };
        } else {
            const af = parseGridAutoSide(nctx, slash_parts[1]) ?? return null;
            if (!callIsValidCssValue(nctx, "grid-template-rows", slash_parts[0])) return null;
            const rows_n = normalizeCssSpecifiedValue(nctx, "grid-template-rows", slash_parts[0]);
            const flow = if (af.dense) "column dense" else "column";
            const auto_c = if (af.track.len > 0) af.track else "auto";
            const canon = std.fmt.allocPrint(nctx.alloc, "{s} / auto-flow{s}{s}{s}", .{
                rows_n,
                if (af.dense) " dense" else "",
                if (af.track.len > 0) " " else "",
                af.track,
            }) catch "";
            return GridRes{ rows: rows_n, columns: "none", areas: "none", auto_flow: flow, auto_rows: "auto", auto_columns: auto_c, canonical: canon };
        }
    }
    const gt = parseGridTemplateShorthand(nctx, trimmed) ?? return null;
    return GridRes{ rows: gt.rows, columns: gt.columns, areas: gt.areas, auto_flow: "row", auto_rows: "auto", auto_columns: "auto", canonical: gt.canonical };
}

struct MaskLayer {
    img: []const u8,
    pos: []const u8,
    size: []const u8,
    rep: []const u8,
    origin: []const u8,
    clip: []const u8,
    comp: []const u8,
    mode: []const u8,
}

struct BgLayer {
    img: []const u8,
    pos: []const u8,
    size: []const u8,
    rep: []const u8,
    att: []const u8,
    origin: []const u8,
    clip: []const u8,
    color: []const u8,
}

fn isImgFuncPrefix(t: []const u8): bool {
    return startsWithIgnoreCase(t, "url(") ||
        startsWithIgnoreCase(t, "image(") ||
        startsWithIgnoreCase(t, "image-set(") ||
        startsWithIgnoreCase(t, "-webkit-image-set(") ||
        startsWithIgnoreCase(t, "cross-fade(") ||
        startsWithIgnoreCase(t, "linear-gradient(") ||
        startsWithIgnoreCase(t, "radial-gradient(") ||
        startsWithIgnoreCase(t, "conic-gradient(") ||
        startsWithIgnoreCase(t, "repeating-linear-gradient(") ||
        startsWithIgnoreCase(t, "repeating-radial-gradient(") ||
        startsWithIgnoreCase(t, "repeating-conic-gradient(");
}

fn isMaskPosTok(nc: NormCtx, t: []const u8): bool {
    return eqlIgnoreCase(t, "left") || eqlIgnoreCase(t, "center") || eqlIgnoreCase(t, "right") ||
        eqlIgnoreCase(t, "top") || eqlIgnoreCase(t, "bottom") || callIsValidCssValue(nc, "left", t);
}

fn isMaskGeo(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "content-box") || std.mem.eql(u8, tl, "padding-box") || std.mem.eql(u8, tl, "border-box") ||
        std.mem.eql(u8, tl, "fill-box") || std.mem.eql(u8, tl, "stroke-box") || std.mem.eql(u8, tl, "view-box");
}

fn isRep2Kw(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "repeat") || std.mem.eql(u8, tl, "space") || std.mem.eql(u8, tl, "round") || std.mem.eql(u8, tl, "no-repeat");
}

fn isMaskComp(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "add") || std.mem.eql(u8, tl, "subtract") || std.mem.eql(u8, tl, "intersect") || std.mem.eql(u8, tl, "exclude");
}

fn isMaskMode(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "alpha") || std.mem.eql(u8, tl, "luminance") || std.mem.eql(u8, tl, "match-source");
}

struct MaskParseState {
    st: MaskLayer,
    seen_img: bool,
    seen_pos: bool,
    seen_rep: bool,
    box_cnt: i32,
    seen_geo: bool,
    seen_no_clip: bool,
    seen_comp: bool,
    seen_mode: bool,
}

fn parseMaskLayerTokens(nc: NormCtx, toks: []const []const u8, start_idx: usize, ps: *MaskParseState): bool {
    let ti = start_idx;
    while (ti < toks.len) : (ti += 1) {
        const t = toks[ti];
        const tl = toLowerAlloc(nc.alloc, t);
        if (std.mem.eql(u8, tl, "none") || isImgFuncPrefix(t)) {
            if (ps.seen_img) return false;
            ps.seen_img = true;
            ps.st.img = if (std.mem.eql(u8, tl, "none")) "none" else normalizeCssSpecifiedValue(nc, "mask-image", t);
        } else if (std.mem.eql(u8, tl, "repeat-x") || std.mem.eql(u8, tl, "repeat-y")) {
            if (ps.seen_rep) return false;
            ps.seen_rep = true;
            ps.st.rep = tl;
        } else if (isRep2Kw(tl)) {
            if (ps.seen_rep) return false;
            ps.seen_rep = true;
            if (ti + 1 < toks.len && isRep2Kw(toLowerAlloc(nc.alloc, toks[ti + 1]))) {
                ti += 1;
                const r1 = toLowerAlloc(nc.alloc, toks[ti]);
                if (std.mem.eql(u8, tl, "repeat") && std.mem.eql(u8, r1, "no-repeat")) ps.st.rep = "repeat-x"
                else if (std.mem.eql(u8, tl, "no-repeat") && std.mem.eql(u8, r1, "repeat")) ps.st.rep = "repeat-y"
                else if (std.mem.eql(u8, tl, r1)) ps.st.rep = tl
                else ps.st.rep = std.fmt.allocPrint(nc.alloc, "{s} {s}", .{ tl, r1 }) catch tl;
            } else {
                ps.st.rep = tl;
            }
        } else if (isMaskGeo(tl)) {
            if (ps.box_cnt >= 2) return false;
            if (!ps.seen_geo) {
                ps.st.origin = tl;
                if (!ps.seen_no_clip) ps.st.clip = tl;
                ps.seen_geo = true;
            } else {
                ps.st.clip = tl;
            }
            ps.box_cnt += 1;
        } else if (std.mem.eql(u8, tl, "no-clip")) {
            if (ps.seen_no_clip || ps.box_cnt >= 2) return false;
            ps.seen_no_clip = true;
            ps.st.clip = "no-clip";
            ps.box_cnt += 1;
        } else if (isMaskComp(tl)) {
            if (ps.seen_comp) return false;
            ps.seen_comp = true;
            ps.st.comp = tl;
        } else if (isMaskMode(tl)) {
            if (ps.seen_mode) return false;
            ps.seen_mode = true;
            ps.st.mode = tl;
        } else if (isMaskPosTok(nc, t)) {
            if (ps.seen_pos) return false;
            let p_toks: std.ArrayListUnmanaged([]const u8) = .empty;
            p_toks.append(nc.alloc, t) catch {};
            while (ti + 1 < toks.len && isMaskPosTok(nc, toks[ti + 1])) {
                ti += 1;
                p_toks.append(nc.alloc, toks[ti]) catch {};
            }
            const p_str = joinSlices(nc.alloc, p_toks.items, " ");
            if (!callIsValidCssValue(nc, "mask-position", p_str)) return false;
            ps.seen_pos = true;
            ps.st.pos = normalizeCssSpecifiedValue(nc, "mask-position", p_str);
        } else {
            return false;
        }
    }
    return true;
}

fn parseMaskLayers(nctx: NormCtx, raw: []const u8, out: *std.ArrayListUnmanaged(MaskLayer)): bool {
    let s = trimCss(raw);
    if (s.len == 0) return false;
    {
        let pd: i32 = 0;
        let pq: u8 = 0;
        let pi: usize = 0;
        while (pi < s.len) : (pi += 1) {
            const ch = s[pi];
            if (pq != 0) {
                if (ch == '\\' && pi + 1 < s.len) { pi += 1; continue; }
                if (ch == pq) pq = 0;
                continue;
            }
            if (ch == '"' || ch == '\'') { pq = ch; continue; }
            if (ch == '(') pd += 1
            else if (ch == ')' && pd > 0) pd -= 1;
        }
        if (pd > 0) {
            let buf: std.ArrayListUnmanaged(u8) = .empty;
            buf.appendSlice(nctx.alloc, s) catch {};
            let k: i32 = 0;
            while (k < pd) : (k += 1) buf.append(nctx.alloc, ')') catch {};
            s = buf.items;
        }
    }
    const layers = splitTopLevelComma(nctx.alloc, s);
    if (layers.len == 0) return false;

    for (layer_raw of layers) {
        const layer = trimCss(layer_raw);
        if (layer.len == 0) return false;
        const slashes = splitTopLevelSlash(nctx.alloc, layer);
        if (slashes.len > 2) return false;
        let ps = MaskParseState{
            st: MaskLayer{
                img: "none", pos: "0% 0%", size: "auto", rep: "repeat",
                origin: "border-box", clip: "border-box", comp: "add", mode: "match-source",
            },
            seen_img: false, seen_pos: false, seen_rep: false,
            box_cnt: 0, seen_geo: false, seen_no_clip: false, seen_comp: false, seen_mode: false,
        };

        if (slashes.len == 1) {
            if (!parseMaskLayerTokens(nctx, splitCssTokens(nctx.alloc, slashes[0]), 0, &ps)) return false;
        } else {
            const left_toks = splitCssTokens(nctx.alloc, slashes[0]);
            const right_toks = splitCssTokens(nctx.alloc, slashes[1]);
            if (left_toks.len == 0 || right_toks.len == 0) return false;
            const pos_end = left_toks.len;
            let pos_start = pos_end;
            while (pos_start > 0 && isMaskPosTok(nctx, left_toks[pos_start - 1])) : (pos_start -= 1) {}
            if (pos_start == pos_end) return false;
            const p_str = joinSlices(nctx.alloc, left_toks[pos_start..pos_end], " ");
            if (!callIsValidCssValue(nctx, "mask-position", p_str)) return false;
            ps.seen_pos = true;
            ps.st.pos = normalizeCssSpecifiedValue(nctx, "mask-position", p_str);
            if (!parseMaskLayerTokens(nctx, left_toks[0..pos_start], 0, &ps)) return false;

            const sz0 = toLowerAlloc(nctx.alloc, right_toks[0]);
            let sz_used: usize = 0;
            if (std.mem.eql(u8, sz0, "cover") || std.mem.eql(u8, sz0, "contain")) {
                sz_used = 1;
                ps.st.size = sz0;
            } else if (std.mem.eql(u8, sz0, "auto") || callIsValidCssValue(nctx, "mask-size", right_toks[0])) {
                sz_used = 1;
                const s0 = if (std.mem.eql(u8, sz0, "auto")) "auto" else normZeroPx(right_toks[0]);
                if (right_toks.len >= 2 && (eqlIgnoreCase(right_toks[1], "auto") || callIsValidCssValue(nctx, "mask-size", right_toks[1]))) {
                    sz_used = 2;
                    const s1 = if (eqlIgnoreCase(right_toks[1], "auto")) "auto" else normZeroPx(right_toks[1]);
                    ps.st.size = if (std.mem.eql(u8, s0, "auto") && std.mem.eql(u8, s1, "auto")) "auto"
                        else std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ s0, s1 }) catch s0;
                } else {
                    ps.st.size = if (std.mem.eql(u8, s0, "auto")) "auto" else std.fmt.allocPrint(nctx.alloc, "{s} auto", .{ s0 }) catch s0;
                }
            } else {
                return false;
            }
            if (!parseMaskLayerTokens(nctx, right_toks, sz_used, &ps)) return false;
        }
        out.append(nctx.alloc, ps.st) catch {};
    }
    return true;
}

fn isBgPosTok(nc: NormCtx, t: []const u8): bool {
    if (eqlIgnoreCase(t, "left") || eqlIgnoreCase(t, "center") || eqlIgnoreCase(t, "right") ||
        eqlIgnoreCase(t, "top") || eqlIgnoreCase(t, "bottom")) return true;
    return !eqlIgnoreCase(t, "auto") && callIsValidCssValue(nc, "margin-top", t);
}

fn isBgSizeLenPct(nc: NormCtx, t: []const u8): bool {
    if (eqlIgnoreCase(t, "auto") || eqlIgnoreCase(t, "cover") || eqlIgnoreCase(t, "contain")) return false;
    if (t.len > 0 && t[0] == '-') return false;
    return callIsValidCssValue(nc, "padding-top", t);
}

fn isBgBox(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "border-box") || std.mem.eql(u8, tl, "padding-box") || std.mem.eql(u8, tl, "content-box");
}

fn isBgAtt(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "scroll") || std.mem.eql(u8, tl, "fixed") || std.mem.eql(u8, tl, "local");
}

struct BgParseState {
    st: BgLayer,
    seen_img: bool,
    seen_pos: bool,
    seen_rep: bool,
    seen_att: bool,
    seen_col: bool,
    box_cnt: i32,
}

fn parseBgLayerTokens(nc: NormCtx, toks: []const []const u8, start_idx: usize, layer_idx: usize, total_layers: usize, ps: *BgParseState): bool {
    let i = start_idx;
    while (i < toks.len) : (i += 1) {
        const t = toks[i];
        const tl = toLowerAlloc(nc.alloc, t);
        if (isBgBox(tl)) {
            if (ps.box_cnt == 0) { ps.st.origin = tl; ps.st.clip = tl; ps.box_cnt = 1; }
            else if (ps.box_cnt == 1) {
                if (std.mem.eql(u8, ps.st.clip, "border-area") || std.mem.eql(u8, ps.st.clip, "text") || std.mem.eql(u8, ps.st.clip, "border-area text")) ps.st.origin = tl
                else ps.st.clip = tl;
                ps.box_cnt = 2;
            } else return false;
        } else if (std.mem.eql(u8, tl, "border-area") || std.mem.eql(u8, tl, "text")) {
            if (ps.box_cnt == 0) { ps.st.origin = "border-box"; ps.st.clip = tl; ps.box_cnt = 1; }
            else if (ps.box_cnt == 1) {
                if ((std.mem.eql(u8, ps.st.clip, "border-area") && std.mem.eql(u8, tl, "text")) || (std.mem.eql(u8, ps.st.clip, "text") && std.mem.eql(u8, tl, "border-area"))) {
                    ps.st.clip = "border-area text"; ps.box_cnt = 2;
                } else if (!std.mem.eql(u8, ps.st.clip, "border-area") && !std.mem.eql(u8, ps.st.clip, "text") && !std.mem.eql(u8, ps.st.clip, "border-area text")) {
                    ps.st.clip = tl; ps.box_cnt = 2;
                } else return false;
            } else if (ps.box_cnt == 2 && std.mem.eql(u8, ps.st.clip, "border-area") && std.mem.eql(u8, tl, "text")) {
                ps.st.clip = "border-area text";
            } else return false;
        } else if (isBgAtt(tl)) {
            if (ps.seen_att) return false;
            ps.seen_att = true; ps.st.att = tl;
        } else if (std.mem.eql(u8, tl, "repeat-x") || std.mem.eql(u8, tl, "repeat-y")) {
            if (ps.seen_rep) return false;
            ps.seen_rep = true; ps.st.rep = tl;
        } else if (isRep2Kw(tl)) {
            if (ps.seen_rep) return false;
            ps.seen_rep = true;
            if (i + 1 < toks.len && isRep2Kw(toLowerAlloc(nc.alloc, toks[i + 1]))) {
                i += 1;
                const pair = std.fmt.allocPrint(nc.alloc, "{s} {s}", .{ tl, toLowerAlloc(nc.alloc, toks[i]) }) catch tl;
                ps.st.rep = normalizeCssSpecifiedValue(nc, "background-repeat", pair);
            } else {
                ps.st.rep = tl;
            }
        } else if (eqlIgnoreCase(t, "none") || isImgFuncPrefix(t)) {
            if (ps.seen_img) return false;
            ps.seen_img = true; ps.st.img = normalizeCssSpecifiedValue(nc, "background-image", t);
        } else if (isBgPosTok(nc, t)) {
            if (ps.seen_pos) return false;
            ps.seen_pos = true;
            let p_toks: std.ArrayListUnmanaged([]const u8) = .empty;
            p_toks.append(nc.alloc, t) catch {};
            while (p_toks.items.len < 4 && i + 1 < toks.len && isBgPosTok(nc, toks[i + 1])) {
                i += 1;
                p_toks.append(nc.alloc, toks[i]) catch {};
            }
            const p_str = joinSlices(nc.alloc, p_toks.items, " ");
            if (!callIsValidCssValue(nc, "background-position", p_str)) return false;
            ps.st.pos = normalizeCssSpecifiedValue(nc, "background-position", p_str);
        } else if (callIsValidColor(nc, t)) {
            if (layer_idx + 1 < total_layers || ps.seen_col) return false;
            ps.seen_col = true;
            ps.st.color = t;
        } else {
            return false;
        }
    }
    return true;
}

fn parseBackgroundLayers(nctx: NormCtx, raw: []const u8, out: *std.ArrayListUnmanaged(BgLayer)): bool {
    const layers = splitTopLevelComma(nctx.alloc, trimCss(raw));
    if (layers.len == 0) return false;

    let li: usize = 0;
    while (li < layers.len) : (li += 1) {
        const layer = trimCss(layers[li]);
        if (layer.len == 0) return false;
        const slashes = splitTopLevelSlash(nctx.alloc, layer);
        if (slashes.len > 2) return false;
        let ps = BgParseState{
            st: BgLayer{
                img: "none", pos: "0% 0%", size: "auto", rep: "repeat", att: "scroll",
                origin: "padding-box", clip: "border-box", color: "transparent",
            },
            seen_img: false, seen_pos: false, seen_rep: false, seen_att: false, seen_col: false, box_cnt: 0,
        };

        if (slashes.len == 1) {
            if (!parseBgLayerTokens(nctx, splitCssTokens(nctx.alloc, slashes[0]), 0, li, layers.len, &ps)) return false;
        } else {
            const left_toks = splitCssTokens(nctx.alloc, slashes[0]);
            const right_toks = splitCssTokens(nctx.alloc, slashes[1]);
            if (left_toks.len == 0 || right_toks.len == 0) return false;
            const pos_end = left_toks.len;
            let pos_start = pos_end;
            while (pos_start > 0 && isBgPosTok(nctx, left_toks[pos_start - 1])) : (pos_start -= 1) {}
            if (pos_start == pos_end) return false;
            const p_str = joinSlices(nctx.alloc, left_toks[pos_start..pos_end], " ");
            if (!callIsValidCssValue(nctx, "background-position", p_str)) return false;
            ps.seen_pos = true;
            ps.st.pos = normalizeCssSpecifiedValue(nctx, "background-position", p_str);
            if (!parseBgLayerTokens(nctx, left_toks[0..pos_start], 0, li, layers.len, &ps)) return false;

            const sz0 = toLowerAlloc(nctx.alloc, right_toks[0]);
            let sz_used: usize = 0;
            if (std.mem.eql(u8, sz0, "cover") || std.mem.eql(u8, sz0, "contain")) {
                sz_used = 1;
                ps.st.size = sz0;
            } else if (std.mem.eql(u8, sz0, "auto") || isBgSizeLenPct(nctx, right_toks[0])) {
                sz_used = 1;
                const s0 = if (std.mem.eql(u8, sz0, "auto")) "auto" else normZeroPx(right_toks[0]);
                if (right_toks.len >= 2 && (eqlIgnoreCase(right_toks[1], "auto") || isBgSizeLenPct(nctx, right_toks[1]))) {
                    sz_used = 2;
                    const s1 = if (eqlIgnoreCase(right_toks[1], "auto")) "auto" else normZeroPx(right_toks[1]);
                    ps.st.size = if (std.mem.eql(u8, s0, "auto") && std.mem.eql(u8, s1, "auto")) "auto"
                        else std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ s0, s1 }) catch s0;
                } else {
                    ps.st.size = if (std.mem.eql(u8, s0, "auto")) "auto" else std.fmt.allocPrint(nctx.alloc, "{s} auto", .{ s0 }) catch s0;
                }
            } else {
                return false;
            }
            if (!parseBgLayerTokens(nctx, right_toks, sz_used, li, layers.len, &ps)) return false;
        }
        out.append(nctx.alloc, ps.st) catch {};
    }
    return true;
}

// ============================================================================
// Property Sets & Helpers for normalizeCssSpecifiedValue
// ============================================================================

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

fn isCalcLikePrefix(s: []const u8): bool {
    const fns: [21][]const u8 = [
        "calc(", "min(", "max(", "clamp(", "abs(", "sign(", "round(", "mod(", "rem(",
        "sin(", "cos(", "tan(", "asin(", "acos(", "atan(", "atan2(", "pow(", "sqrt(", "hypot(", "log(", "exp(",
    ];
    for (f of fns) if (startsWithIgnoreCase(s, f)) return true;
    return false;
}

fn isCalcMinMaxClampPrefix(s: []const u8): bool {
    return startsWithIgnoreCase(s, "calc(") || startsWithIgnoreCase(s, "min(") ||
        startsWithIgnoreCase(s, "max(") || startsWithIgnoreCase(s, "clamp(");
}

fn isUnitlessReturnFuncNorm(name: []const u8): bool {
    const fns: [9][]const u8 = ["sign", "progress", "media-progress", "container-progress", "sibling-index", "sibling-count", "sin", "cos", "tan"];
    for (f of fns) {
        if (std.ascii.eqlIgnoreCase(name, f)) return true;
    }
    return false;
}

fn hasUnitOutsideUnitlessFuncsNorm(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) {
        const ch = s[i];
        if (ch == '%') return true;
        if (isAlphaAscii(ch) || ch == '_' || (ch == '-' && i + 1 < s.len && !isDigitAscii(s[i + 1]) && s[i + 1] != '.')) {
            let id_end = i + 1;
            while (id_end < s.len && isIdentChar(s[id_end])) : (id_end += 1) {}
            if (id_end < s.len && s[id_end] == '(') {
                const fn_name = s[i..id_end];
                if (isUnitlessReturnFuncNorm(fn_name)) {
                    let d: i32 = 1;
                    let k = id_end + 1;
                    while (k < s.len && d > 0) : (k += 1) {
                        if (s[k] == '(') d += 1
                        else if (s[k] == ')') d -= 1;
                    }
                    i = k;
                    continue;
                }
                i = id_end + 1;
                continue;
            }
            i = id_end;
            continue;
        }
        if (isDigitAscii(ch) || (ch == '.' && i + 1 < s.len && isDigitAscii(s[i + 1]))) {
            let j = i;
            if (s[j] == '.') j += 1;
            while (j < s.len && (isDigitAscii(s[j]) || s[j] == '.')) : (j += 1) {}
            if (j < s.len && (s[j] == 'e' || s[j] == 'E')) {
                let k = j + 1;
                if (k < s.len && (s[k] == '+' || s[k] == '-')) k += 1;
                if (k < s.len && isDigitAscii(s[k])) {
                    while (k < s.len && isDigitAscii(s[k])) : (k += 1) {}
                    j = k;
                }
            }
            if (j < s.len && (s[j] == '%' || isAlphaAscii(s[j]))) return true;
            i = j;
            continue;
        }
        i += 1;
    }
    return false;
}

fn addLeadingZeroEverywhere(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '.' && i + 1 < s.len && isDigitAscii(s[i + 1])) {
            let prev_idx: usize = i;
            if (prev_idx > 0 && (s[prev_idx - 1] == '+' || s[prev_idx - 1] == '-')) {
                prev_idx -= 1;
            }
            const at_boundary = (prev_idx == 0) || isCssWs(s[prev_idx - 1]) || s[prev_idx - 1] == ',' || s[prev_idx - 1] == '(' || s[prev_idx - 1] == '/';
            if (at_boundary) {
                out.appendSlice(alloc, "0.") catch {};
                continue;
            }
        }
        out.append(alloc, s[i]) catch {};
    }
    return out.items;
}

fn decodeCssEscapes(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (indexOfChar(s, '\\') == null) return s;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == '\\' && i + 1 < s.len) {
            i += 1;
            let hex_len: usize = 0;
            while (hex_len < 6 && i + hex_len < s.len && std.ascii.isHex(s[i + hex_len])) : (hex_len += 1) {}
            if (hex_len > 0) {
                const cp = std.fmt.parseInt(u21, s[i .. i + hex_len], 16) catch 0xFFFD;
                i += hex_len;
                if (i < s.len && isCssWs(s[i])) i += 1;
                if (cp > 0 && cp <= 0x10FFFF) {
                    let utf8_buf: [4]u8 = undefined;
                    const n = std.unicode.utf8Encode(cp, &utf8_buf) catch 0;
                    if (n > 0) out.appendSlice(alloc, utf8_buf[0..n]) catch {}
                    else out.appendSlice(alloc, "\u{FFFD}") catch {};
                } else {
                    out.appendSlice(alloc, "\u{FFFD}") catch {};
                }
            } else {
                out.append(alloc, s[i]) catch {};
                i += 1;
            }
        } else {
            out.append(alloc, s[i]) catch {};
            i += 1;
        }
    }
    return out.items;
}

fn escapeCssQuotedInner(alloc: std.mem.Allocator, inner: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    out.append(alloc, '"') catch {};
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        let ch = inner[i];
        if (ch == '\\' && i + 1 < inner.len) {
            i += 1;
            ch = inner[i];
        }
        if (ch == '\\' || ch == '"') out.append(alloc, '\\') catch {};
        out.append(alloc, ch) catch {};
    }
    out.append(alloc, '"') catch {};
    return out.items;
}

fn reorderSignMulInCalc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    const idx_opt = indexOfStrIgnoreCase(s, "sign(");
    if (idx_opt == null) return s;
    const si = idx_opt.?;
    if (si == 0 || s[si - 1] != '(') return s;
    const end_sign = findClosingParen(s, si + 5) ?? return s;
    let p = end_sign;
    while (p < s.len && isCssWs(s[p])) : (p += 1) {}
    if (p >= s.len || s[p] != '*') return s;
    p += 1;
    while (p < s.len && isCssWs(s[p])) : (p += 1) {}
    const end_outer = findClosingParen(s, si) ?? return s;
    const num_part = trimCss(s[p .. end_outer - 1]);
    const sign_part = s[si..end_sign];
    return std.fmt.allocPrint(alloc, "{s}{s} * {s}{s}", .{ s[0..si], num_part, sign_part, s[end_outer - 1 ..] }) catch s;
}

fn filterOrderedKeywords(alloc: std.mem.Allocator, toks: []const []const u8, order: []const []const u8): []const u8 {
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    for (kw of order) {
        for (tk of toks) {
            if (std.mem.eql(u8, tk, kw)) {
                out.append(alloc, kw) catch {};
                break;
            }
        }
    }
    return joinSlices(alloc, out.items, " ");
}

fn startsWithNumOrDot(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    if (i >= s.len) return false;
    return isDigitAscii(s[i]) || s[i] == '.';
}

fn normAlignPart(alloc: std.mem.Allocator, arr: []const []const u8): []const u8 {
    if (arr.len == 2 && std.mem.eql(u8, arr[0], "first") && std.mem.eql(u8, arr[1], "baseline")) return "baseline";
    if (arr.len == 2 && std.mem.eql(u8, arr[1], "legacy")) {
        return std.fmt.allocPrint(alloc, "legacy {s}", .{ arr[0] }) catch arr[0];
    }
    return joinSlices(alloc, arr, " ");
}

fn stripComments(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (indexOfStr(s, "/*") == null) return s;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        if (i + 1 < s.len && s[i] == '/' && s[i + 1] == '*') {
            if (end_rel := indexOfStr(s[i + 2 ..], "*/")) {
                out.append(alloc, ' ') catch {};
                i += 2 + end_rel + 2;
                continue;
            }
        }
        out.append(alloc, s[i]) catch {};
        i += 1;
    }
    return trimCss(out.items);
}

fn isGenericFontFamily(w: []const u8): bool {
    const gens: [13][]const u8 = [
        "serif", "sans-serif", "cursive", "fantasy", "monospace", "system-ui",
        "ui-serif", "ui-sans-serif", "ui-monospace", "ui-rounded", "emoji", "math", "fangsong",
    ];
    for (g of gens) if (eqlIgnoreCase(w, g)) return true;
    return false;
}

fn isSimpleFontIdent(w: []const u8): bool {
    if (w.len == 0) return false;
    if (!isAlphaAscii(w[0]) && w[0] != '_' && w[0] != '-') return false;
    for (c of w) if (!isIdentChar(c)) return false;
    return !isGenericFontFamily(w) && !isCssWideKeyword(w) && !eqlIgnoreCase(w, "default");
}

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

fn isColorFuncToken(tl: []const u8): bool {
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
    if (endsWithIgnoreCase(s, "%")) {
        return normIsStrictNum(s[0 .. s.len - 1]);
    }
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
                if (depth_p == 0 && idx + 1 < t.len) {
                    wraps = false;
                    break;
                }
            }
        }
        if (wraps) {
            return std.fmt.allocPrint(alloc, "({s})", .{normCanonRelCalcInner(alloc, t[1 .. t.len - 1])}) catch t;
        }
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
        const lhs_raw = trimCss(t[0..si]);
        const rhs_raw = trimCss(t[si + 1 ..]);
        let lhs = normCanonRelCalcInner(alloc, lhs_raw);
        let rhs = normCanonRelCalcInner(alloc, rhs_raw);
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
                        const nv = if (v == 0.0) @as(f64, 0.0) else -v;
                        rhs = formatFixedTrim(alloc, nv, 6);
                        split_op = '+';
                    }
                }
            } else if (endsWithIgnoreCase(rhs, "%") && normIsStrictNum(rhs[0 .. rhs.len - 1])) {
                if (v := std.fmt.parseFloat(f64, rhs[0 .. rhs.len - 1]) catch null) {
                    if (std.math.isFinite(v)) {
                        const nv = if (v == 0.0) @as(f64, 0.0) else -v;
                        rhs = std.fmt.allocPrint(alloc, "{s}%", .{formatFixedTrim(alloc, nv, 6)}) catch rhs;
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
            if (normHasTopLevelMulDiv(lhs)) {
                lhs = std.fmt.allocPrint(alloc, "({s})", .{lhs}) catch lhs;
            }
            if (normHasTopLevelMulDiv(rhs)) {
                rhs = std.fmt.allocPrint(alloc, "({s})", .{rhs}) catch rhs;
            }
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

fn normCanonRelCalc(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const t = trimCss(raw);
    if (!startsWithIgnoreCase(t, "calc(") || t[t.len - 1] != ')') return toLowerAlloc(alloc, t);
    const inner = normCanonRelCalcInner(alloc, t[5 .. t.len - 1]);
    return std.fmt.allocPrint(alloc, "calc({s})", .{inner}) catch toLowerAlloc(alloc, t);
}

fn normalizeSpecifiedColor(nctx: NormCtx, raw_col: []const u8): []const u8 {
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
            let out_items: std.ArrayListUnmanaged([]const u8) = .empty;
            let start_idx: usize = 0;
            const p0l = toLowerAlloc(nctx.alloc, trimCss(parts[0]));
            let is_bm = false;
            for (bm of blend_modes) {
                if (std.mem.eql(u8, p0l, bm)) { is_bm = true; break; }
            }
            if (is_bm && parts.len >= 2) {
                if (!std.mem.eql(u8, p0l, "normal")) {
                    out_items.append(nctx.alloc, p0l) catch {};
                }
                start_idx = 1;
            }
            let idx: usize = start_idx;
            while (idx < parts.len) : (idx += 1) {
                out_items.append(nctx.alloc, normalizeSpecifiedColor(nctx, parts[idx])) catch {};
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
            let items_list = std.ArrayListUnmanaged(ColorMixItem).empty;
            let idx: usize = start_idx;
            let all_pct_null = true;
            let all_spec_lit = true;
            let spec_sum: f64 = 0.0;
            let unspec_cnt: usize = 0;
            while (idx < parts.len) : (idx += 1) {
                const mi = parseSpecMixItem(nctx.alloc, parts[idx]);
                items_list.append(nctx.alloc, mi) catch break;
                if (mi.pct != null) {
                    all_pct_null = false;
                    if (pn := mi.pct_num) {
                        spec_sum += pn;
                    } else {
                        all_spec_lit = false;
                    }
                } else {
                    unspec_cnt += 1;
                }
            }
            const items = items_list.items;
            let pct_outs = std.ArrayListUnmanaged([]const u8).empty;
            let resolved_nums = std.ArrayListUnmanaged(f64?).empty;
            for (mi of items) {
                if (pn := mi.pct_num) {
                    resolved_nums.append(nctx.alloc, pn) catch {};
                } else if (mi.pct == null && !all_pct_null && all_spec_lit && unspec_cnt > 0 && items.len >= 2) {
                    const fill_v = @round(((100.0 - spec_sum) / @as(f64, @floatFromInt(unspec_cnt))) * 1000000.0) / 1000000.0;
                    resolved_nums.append(nctx.alloc, fill_v) catch {};
                } else {
                    resolved_nums.append(nctx.alloc, null) catch {};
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
                        if (pn != 100.0) {
                            pout = std.fmt.allocPrint(nctx.alloc, " {s}%", .{ formatFixedTrim(nctx.alloc, pn, 6) }) catch "";
                        }
                    } else if (p := mi.pct) {
                        pout = std.fmt.allocPrint(nctx.alloc, " {s}", .{ p }) catch "";
                    }
                } else if (rn := resolved_nums.items[i_out]) {
                    pout = std.fmt.allocPrint(nctx.alloc, " {s}%", .{ formatFixedTrim(nctx.alloc, rn, 6) }) catch "";
                } else if (p := mi.pct) {
                    pout = std.fmt.allocPrint(nctx.alloc, " {s}", .{ p }) catch "";
                }
                pct_outs.append(nctx.alloc, pout) catch {};
            }
            let out_items = std.ArrayListUnmanaged([]const u8).empty;
            let oi: usize = 0;
            while (oi < items.len) : (oi += 1) {
                const s_item = std.fmt.allocPrint(nctx.alloc, "{s}{s}", .{ normalizeSpecifiedColor(nctx, items[oi].col), pct_outs.items[oi] }) catch items[oi].col;
                out_items.append(nctx.alloc, s_item) catch {};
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
                    let rest_norm: std.ArrayListUnmanaged([]const u8) = .empty;
                    let r_idx: usize = 0;
                    for (rt of r_toks[1..]) {
                        if (r_idx == 0 && std.mem.eql(u8, fn_out, "color") && r_toks.len >= 5 && std.ascii.eqlIgnoreCase(rt, "xyz")) {
                            rest_norm.append(nctx.alloc, "xyz-d65") catch {};
                        } else if (startsWithIgnoreCase(rt, "calc(") && rt[rt.len - 1] == ')') {
                            rest_norm.append(nctx.alloc, normCanonRelCalc(nctx.alloc, rt)) catch {};
                        } else {
                            rest_norm.append(nctx.alloc, addLeadingZeroStr(nctx.alloc, toLowerAlloc(nctx.alloc, rt))) catch {};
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
    if (isColorFuncToken(cl)) {
        return normalizeSingleColor(nctx, c);
    }
    return cl;
}

fn canonGridTrackExpr(alloc: std.mem.Allocator, str: []const u8): []const u8 {
    const toks = tokGridTemplate(alloc, str);
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    for (tk of toks) {
        if (isCalcMinMaxClampPrefix(tk)) {
            out.append(alloc, canonicalizeCalcToken(alloc, tk)) catch {};
        } else if ((startsWithIgnoreCase(tk, "minmax(") || startsWithIgnoreCase(tk, "fit-content(")) && tk[tk.len - 1] == ')') {
            const op = indexOfChar(tk, '(').?;
            const fn_pfx = tk[0 .. op + 1];
            const parts = splitTopLevelComma(alloc, tk[op + 1 .. tk.len - 1]);
            let np: std.ArrayListUnmanaged([]const u8) = .empty;
            for (pt of parts) np.append(alloc, canonGridTrackExpr(alloc, trimCss(pt))) catch {};
            out.append(alloc, std.fmt.allocPrint(alloc, "{s}{s})", .{ fn_pfx, joinSlices(alloc, np.items, ", ") }) catch "") catch {};
        } else if (startsWithIgnoreCase(tk, "repeat(") && tk[tk.len - 1] == ')') {
            const inn = tk[7 .. tk.len - 1];
            if (cm := indexOfChar(inn, ',')) {
                const arg0 = trimCss(inn[0..cm]);
                const arg1 = trimCss(inn[cm + 1 ..]);
                out.append(alloc, std.fmt.allocPrint(alloc, "repeat({s}, {s})", .{ arg0, canonGridTrackExpr(alloc, arg1) }) catch "") catch {};
            } else {
                out.append(alloc, tk) catch {};
            }
        } else {
            out.append(alloc, tk) catch {};
        }
    }
    return joinSlices(alloc, out.items, " ");
}

fn fvaRank(alloc: std.mem.Allocator, ord: []const []const u8, tk: []const u8): usize {
    const key_part = if (op := indexOfChar(tk, '(')) toLowerAlloc(alloc, tk[0..op]) else toLowerAlloc(alloc, tk);
    let i: usize = 0;
    while (i < ord.len) : (i += 1) {
        if (std.mem.eql(u8, key_part, ord[i])) return i;
    }
    return ord.len;
}

fn isRaySizeKw(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "closest-side") || std.mem.eql(u8, tl, "closest-corner") ||
        std.mem.eql(u8, tl, "farthest-side") || std.mem.eql(u8, tl, "farthest-corner") || std.mem.eql(u8, tl, "sides");
}

fn isCoordBoxKw(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "content-box") || std.mem.eql(u8, tl, "padding-box") || std.mem.eql(u8, tl, "border-box") ||
        std.mem.eql(u8, tl, "margin-box") || std.mem.eql(u8, tl, "fill-box") || std.mem.eql(u8, tl, "stroke-box") || std.mem.eql(u8, tl, "view-box");
}

fn escAnimIdent(alloc: std.mem.Allocator, str: []const u8): []const u8 {
    let buf: std.ArrayListUnmanaged(u8) = .empty;
    for (ch of str) {
        const is_ident_char = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch >= 0x80;
        if (!is_ident_char) buf.append(alloc, '\\') catch {};
        buf.append(alloc, ch) catch {};
    }
    return buf.items;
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
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    let li: usize = 0;
    while (li < layers.len) : (li += 1) {
        const t = trimCss(layers[li]);
        if (eqlIgnoreCase(t, "currentcolor")) out.append(nctx.alloc, "currentcolor") catch {}
        else out.append(nctx.alloc, normalizeSingleColor(nctx, t)) catch {};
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
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    for (t of toks) {
        const tl = toLowerAlloc(nctx.alloc, t);
        if (std.mem.eql(u8, tl, "auto") || std.mem.eql(u8, tl, "currentcolor") || std.mem.eql(u8, tl, "transparent")) {
            out.append(nctx.alloc, tl) catch {};
        } else if (isColorFuncToken(tl)) {
            out.append(nctx.alloc, normalizeSpecifiedColor(nctx, t)) catch {};
        } else {
            out.append(nctx.alloc, tl) catch {};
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
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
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
        list.append(alloc, val) catch {};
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
    let plist: std.ArrayListUnmanaged([]const u8) = .empty;
    for (pt of raw_parts) {
        let v = pt;
        if (do_len) {
            if (isZeroToken(pt)) v = "0px"
            else if (startsWithIgnoreCase(pt, "calc(")) v = canonicalizeCalcToken(alloc, pt);
        }
        plist.append(alloc, v) catch {};
    }
    return plist.toOwnedSlice(alloc) catch EMPTY_STR_LIST[0..0];
}

fn normScaleTokens(alloc: std.mem.Allocator, s: []const u8): []const []const u8 {
    const raw_parts = splitCssTokens(alloc, s);
    let plist: std.ArrayListUnmanaged([]const u8) = .empty;
    for (pt of raw_parts) {
        let v = pt;
        if (n := parseFullNumber(pt)) {
            if (std.math.isFinite(n)) v = formatJsNumber(alloc, n);
        } else if (pt.len > 1 && pt[pt.len - 1] == '%') {
            if (pv := parseFullNumber(pt[0 .. pt.len - 1])) {
                v = formatJsNumber(alloc, pv / 100.0);
            }
        } else if (isMathTopPrefix(pt)) {
            v = canonicalizeCalcToken(alloc, pt);
        }
        plist.append(alloc, v) catch {};
    }
    return plist.toOwnedSlice(alloc) catch EMPTY_STR_LIST[0..0];
}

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

fn normalizeGradientFn(nctx: NormCtx, s: []const u8): []const u8 {
    if (s.len == 0 || s[s.len - 1] != ')') return s;
    const lp_opt = indexOfChar(s, '(');
    if (lp_opt == null) return s;
    const lp = lp_opt.?;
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

    // Detect if any color stop is a non-legacy color.
    let has_non_legacy = false;
    let si: usize = stop_start;
    while (si < parts.len) : (si += 1) {
        const stoks = splitCssTokens(nctx.alloc, trimCss(parts[si]));
        for (stk of stoks) {
            if (isGradNonLegacyColorTok(stk)) { has_non_legacy = true; break; }
        }
        if (has_non_legacy) break;
    }

    let p_out: std.ArrayListUnmanaged([]const u8) = .empty;
    if (has_prelude) {
        let spec_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        let in_cs: []const u8 = "";
        let in_hue: []const u8 = "";
        let at_toks: std.ArrayListUnmanaged([]const u8) = .empty;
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
            if (in_at) {
                at_toks.append(nctx.alloc, toLowerAlloc(nctx.alloc, tk)) catch {};
            } else if (isCalcLikePrefix(tk)) {
                spec_toks.append(nctx.alloc, canonicalizeCalcToken(nctx.alloc, tk)) catch {};
            } else {
                spec_toks.append(nctx.alloc, toLowerAlloc(nctx.alloc, tk)) catch {};
            }
            ti += 1;
        }
        // Drop redundant `ellipse` when followed by 2 explicit size tokens.
        if (is_radial && spec_toks.items.len == 3 && std.mem.eql(u8, spec_toks.items[0], "ellipse")) {
            spec_toks.items = spec_toks.items[1..];
        }
        let prelude_out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (st of spec_toks.items) prelude_out.append(nctx.alloc, st) catch {};
        if (at_toks.items.len > 0) {
            prelude_out.append(nctx.alloc, "at") catch {};
            const norm_pos = normalizePositionLayer(nctx.alloc, joinSlices(nctx.alloc, at_toks.items, " "), false);
            prelude_out.append(nctx.alloc, norm_pos) catch {};
        }
        // Determine whether `in <method>` should be emitted (omit default).
        let emit_in = in_cs.len > 0;
        if (emit_in && in_hue.len == 0) {
            if (!has_non_legacy && std.mem.eql(u8, in_cs, "srgb")) emit_in = false;
            if (has_non_legacy && std.mem.eql(u8, in_cs, "oklab")) emit_in = false;
        }
        if (emit_in) {
            prelude_out.append(nctx.alloc, "in") catch {};
            prelude_out.append(nctx.alloc, in_cs) catch {};
            if (in_hue.len > 0) {
                prelude_out.append(nctx.alloc, in_hue) catch {};
                prelude_out.append(nctx.alloc, "hue") catch {};
            }
        }
        if (prelude_out.items.len > 0) {
            p_out.append(nctx.alloc, joinSlices(nctx.alloc, prelude_out.items, " ")) catch {};
        }
    }

    let pi: usize = stop_start;
    while (pi < parts.len) : (pi += 1) {
        const toks = splitCssTokens(nctx.alloc, trimCss(parts[pi]));
        let t_out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (tk of toks) {
            if (tk.len > 0 && (tk[0] == '#' ||
                startsWithIgnoreCase(tk, "rgb(") || startsWithIgnoreCase(tk, "rgba(") ||
                startsWithIgnoreCase(tk, "hsl(") || startsWithIgnoreCase(tk, "hsla(") ||
                startsWithIgnoreCase(tk, "hwb("))) {
                t_out.append(nctx.alloc, normalizeSingleColor(nctx, tk)) catch {};
            } else if (isCalcLikePrefix(tk)) {
                t_out.append(nctx.alloc, canonicalizeCalcToken(nctx.alloc, tk)) catch {};
            } else if (startsWithIgnoreCase(tk, "var(")) {
                t_out.append(nctx.alloc, tk) catch {};
            } else {
                t_out.append(nctx.alloc, toLowerAlloc(nctx.alloc, tk)) catch {};
            }
        }
        p_out.append(nctx.alloc, joinSlices(nctx.alloc, t_out.items, " ")) catch {};
    }
    return std.fmt.allocPrint(nctx.alloc, "{s}({s})", .{ fn_lower, joinSlices(nctx.alloc, p_out.items, ", ") }) catch s;
}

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

fn normalizePositionArea(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const low = toLowerAlloc(alloc, raw);
    const toks = splitCssTokens(alloc, low);
    if (toks.len == 0) return low;
    if (toks.len == 1) return toks[0];
    if (toks.len != 2) return joinSlices(alloc, toks, " ");
    const k1 = toks[0];
    const k2 = toks[1];
    const g1 = normPosAreaGroup(k1);
    const g2 = normPosAreaGroup(k2);
    // Identical pairs simplify to single keyword
    if (std.mem.eql(u8, k1, k2)) return k1;
    // span-all with specific-axis keyword (groups 1..6) simplifies to the non-span-all keyword
    if (g1 == 10 && g2 >= 1 && g2 <= 6) return k2;
    if (g2 == 10 && g1 >= 1 && g1 <= 6) return k1;
    // Canonical axis order: (horizontal, vertical), (block, inline), (self-block, self-inline)
    if ((g1 == 2 && g2 == 1) || (g1 == 4 && g2 == 3) || (g1 == 6 && g2 == 5)) {
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ k2, k1 }) catch low;
    }
    // center with specific-axis keyword:
    // groups 1,3,5 (horizontal, block, self-block) come BEFORE center
    // groups 2,4,6 (vertical, inline, self-inline) come AFTER center
    if (g1 == 9 && (g2 == 1 || g2 == 3 || g2 == 5)) {
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ k2, k1 }) catch low;
    }
    if (g2 == 9 && (g1 == 2 || g1 == 4 || g1 == 6)) {
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ k2, k1 }) catch low;
    }
    return std.fmt.allocPrint(alloc, "{s} {s}", .{ k1, k2 }) catch low;
}

fn normalizeSingleAnchorCall(alloc: std.mem.Allocator, call: []const u8): []const u8 {
    const is_size = startsWithIgnoreCase(call, "anchor-size(");
    const open_idx: usize = if (is_size) 11 else 6;
    if (call.len <= open_idx + 1 || call[call.len - 1] != ')') return call;
    const prefix: []const u8 = if (is_size) "anchor-size(" else "anchor(";
    const inner = call[open_idx + 1 .. call.len - 1];
    let pd: i32 = 0;
    let first_comma: usize? = null;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        if (inner[i] == '(') pd += 1
        else if (inner[i] == ')' && pd > 0) pd -= 1
        else if (inner[i] == ',' && pd == 0) {
            first_comma = i;
            break;
        }
    }
    const raw_head = trimCss(if (ci := first_comma) inner[0..ci] else inner);
    const htoks = splitCssTokens(alloc, raw_head);
    let norm_head: []const u8 = raw_head;
    if (htoks.len == 2) {
        // Canonical order: <dashed-ident> first, <anchor-side>/<anchor-size> second
        if (htoks[1].len > 2 && htoks[1][0] == '-' && htoks[1][1] == '-' && !(htoks[0].len > 2 && htoks[0][0] == '-' && htoks[0][1] == '-')) {
            norm_head = std.fmt.allocPrint(alloc, "{s} {s}", .{ htoks[1], htoks[0] }) catch raw_head;
        } else {
            norm_head = std.fmt.allocPrint(alloc, "{s} {s}", .{ htoks[0], htoks[1] }) catch raw_head;
        }
    } else if (htoks.len == 1) {
        norm_head = htoks[0];
    }
    if (ci := first_comma) {
        let fb = trimCss(inner[ci + 1 ..]);
        if (std.mem.eql(u8, fb, "0") || std.mem.eql(u8, fb, "+0") || std.mem.eql(u8, fb, "-0")) {
            fb = "0px";
        } else if (indexOfStrIgnoreCase(fb, "anchor(") != null || indexOfStrIgnoreCase(fb, "anchor-size(") != null) {
            fb = normalizeAnchorExpr(alloc, fb);
        }
        return std.fmt.allocPrint(alloc, "{s}{s}, {s})", .{ prefix, norm_head, fb }) catch call;
    }
    return std.fmt.allocPrint(alloc, "{s}{s})", .{ prefix, norm_head }) catch call;
}

fn normalizeAnchorExpr(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < raw.len) {
        const at_boundary = (i == 0 || !((raw[i - 1] >= 'a' && raw[i - 1] <= 'z') || (raw[i - 1] >= 'A' && raw[i - 1] <= 'Z') || (raw[i - 1] >= '0' && raw[i - 1] <= '9') || raw[i - 1] == '-' || raw[i - 1] == '_'));
        if (at_boundary) {
            let fn_len: usize = 0;
            if (i + 12 <= raw.len && startsWithIgnoreCase(raw[i..], "anchor-size(")) {
                fn_len = 12;
            } else if (i + 7 <= raw.len && startsWithIgnoreCase(raw[i..], "anchor(")) {
                fn_len = 7;
            }
            if (fn_len > 0) {
                let pd: i32 = 1;
                let j: usize = i + fn_len;
                while (j < raw.len && pd > 0) : (j += 1) {
                    if (raw[j] == '(') pd += 1
                    else if (raw[j] == ')') pd -= 1;
                }
                if (pd == 0) {
                    const norm_call = normalizeSingleAnchorCall(alloc, raw[i..j]);
                    out.appendSlice(alloc, norm_call) catch {};
                    i = j;
                    continue;
                }
            }
        }
        out.append(alloc, raw[i]) catch {};
        i += 1;
    }
    let res = trimCss(out.items);
    // Unwrap calc(anchor(...)) / calc(anchor-size(...))
    if (startsWithIgnoreCase(res, "calc(") && res[res.len - 1] == ')') {
        const inner = trimCss(res[5 .. res.len - 1]);
        if (startsWithIgnoreCase(inner, "anchor(") || startsWithIgnoreCase(inner, "anchor-size(")) {
            let pd: i32 = 0;
            let single_call = true;
            let k: usize = 0;
            while (k < inner.len) : (k += 1) {
                if (inner[k] == '(') pd += 1
                else if (inner[k] == ')') {
                    pd -= 1;
                    if (pd == 0 && k + 1 < inner.len) {
                        single_call = false;
                        break;
                    }
                }
            }
            if (single_call && pd == 0) return inner;
        }
        // Canonical calc simplifications for anchor expressions:
        // calc((A + B) / 2) -> calc(0.5 * (A + B))
        if (std.mem.endsWith(u8, inner, ") / 2") && inner.len > 6 && inner[0] == '(') {
            const grp = inner[0 .. inner.len - 4];
            return std.fmt.allocPrint(alloc, "calc(0.5 * {s})", .{ grp }) catch res;
        }
        // calc(anchor(...) + 10%) -> calc(10% + anchor(...))
        if (startsWithIgnoreCase(inner, "anchor(") || startsWithIgnoreCase(inner, "anchor-size(")) {
            let pd: i32 = 0;
            let plus_idx: usize? = null;
            let k: usize = 0;
            while (k < inner.len) : (k += 1) {
                if (inner[k] == '(') pd += 1
                else if (inner[k] == ')' && pd > 0) pd -= 1
                else if (pd == 0 && k + 2 < inner.len && inner[k] == ' ' && inner[k + 1] == '+' && inner[k + 2] == ' ') {
                    plus_idx = k;
                    break;
                }
            }
            if (pi := plus_idx) {
                const lhs = trimCss(inner[0..pi]);
                const rhs = trimCss(inner[pi + 3 ..]);
                if (rhs.len > 1 && rhs[rhs.len - 1] == '%') {
                    return std.fmt.allocPrint(alloc, "calc({s} + {s})", .{ rhs, lhs }) catch res;
                }
            }
        }
    }
    return res;
}

const CsLinVal = struct {
    ok: bool,
    has_pct: bool,
    pct: f64,
    has_px: bool,
    px: f64,
    has_size: bool,
    size_coeff: f64,
    is_num: bool,
    num: f64,
};

fn csZeroLin(): CsLinVal {
    return CsLinVal{ ok: false, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
}

fn csFmtNum(alloc: std.mem.Allocator, v_in: f64): []const u8 {
    let v = @round(v_in * 1000000.0) / 1000000.0;
    if (@abs(v) < 1e-9) v = 0.0;
    const rounded_i = @round(v);
    if (@abs(v - rounded_i) < 1e-6 && @abs(rounded_i) < 1e12) {
        return std.fmt.allocPrint(alloc, "{d}", .{ @as(i64, @intFromFloat(rounded_i)) }) catch "0";
    }
    const raw = std.fmt.allocPrint(alloc, "{d:.6}", .{ v }) catch "0";
    let end = raw.len;
    if (std.mem.indexOfScalar(u8, raw, '.') != null) {
        while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && raw[end - 1] == '.') end -= 1;
    }
    return raw[0..end];
}

fn csParseLinearAdd(s_raw: []const u8): CsLinVal {
    const s = trimCss(s_raw);
    if (s.len == 0) return csZeroLin();
    // Split on top-level '+' or '-' (with whitespace or after operand)
    let depth: i32 = 0;
    let last_op_idx: usize? = null;
    let last_op_ch: u8 = '+';
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') depth += 1
        else if (c == ')' && depth > 0) depth -= 1
        else if (depth == 0 && (c == '+' || c == '-') && i > 0) {
            // Must be binary op: previous non-ws char is not '(', '+', '-', '*', '/', 'e', 'E'
            let p = i;
            while (p > 0 && (s[p - 1] == ' ' || s[p - 1] == '\t')) : (p -= 1) {}
            if (p > 0) {
                const prev = s[p - 1];
                if (prev != '(' && prev != '+' && prev != '-' && prev != '*' && prev != '/' && prev != 'e' && prev != 'E') {
                    last_op_idx = i;
                    last_op_ch = c;
                }
            }
        }
    }
    if (oi := last_op_idx) {
        const lhs = csParseLinearAdd(s[0..oi]);
        const rhs = csParseLinearMul(s[(oi + 1)..]);
        if (!lhs.ok || !rhs.ok) return csZeroLin();
        if (lhs.is_num != rhs.is_num) return csZeroLin();
        const sign: f64 = if (last_op_ch == '-') -1.0 else 1.0;
        if (lhs.is_num) {
            return CsLinVal{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num + sign * rhs.num };
        }
        return CsLinVal{
            ok: true,
            has_pct: lhs.has_pct || rhs.has_pct,
            pct: lhs.pct + sign * rhs.pct,
            has_px: lhs.has_px || rhs.has_px,
            px: lhs.px + sign * rhs.px,
            has_size: lhs.has_size || rhs.has_size,
            size_coeff: lhs.size_coeff + sign * rhs.size_coeff,
            is_num: false,
            num: 0.0,
        };
    }
    return csParseLinearMul(s);
}

fn csParseLinearMul(s_raw: []const u8): CsLinVal {
    const s = trimCss(s_raw);
    if (s.len == 0) return csZeroLin();
    let depth: i32 = 0;
    let last_op_idx: usize? = null;
    let last_op_ch: u8 = '*';
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') depth += 1
        else if (c == ')' && depth > 0) depth -= 1
        else if (depth == 0 && (c == '*' || c == '/')) {
            last_op_idx = i;
            last_op_ch = c;
        }
    }
    if (oi := last_op_idx) {
        const lhs = csParseLinearMul(s[0..oi]);
        const rhs = csParseLinearAtom(s[(oi + 1)..]);
        if (!lhs.ok || !rhs.ok) return csZeroLin();
        if (last_op_ch == '/') {
            if (!rhs.is_num || rhs.num == 0.0) return csZeroLin();
            if (lhs.is_num) {
                return CsLinVal{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num / rhs.num };
            }
            return CsLinVal{
                ok: true,
                has_pct: lhs.has_pct, pct: lhs.pct / rhs.num,
                has_px: lhs.has_px, px: lhs.px / rhs.num,
                has_size: lhs.has_size, size_coeff: lhs.size_coeff / rhs.num,
                is_num: false, num: 0.0,
            };
        } else {
            if (lhs.is_num && rhs.is_num) {
                return CsLinVal{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num * rhs.num };
            }
            if (lhs.is_num && !rhs.is_num) {
                return CsLinVal{
                    ok: true,
                    has_pct: rhs.has_pct, pct: rhs.pct * lhs.num,
                    has_px: rhs.has_px, px: rhs.px * lhs.num,
                    has_size: rhs.has_size, size_coeff: rhs.size_coeff * lhs.num,
                    is_num: false, num: 0.0,
                };
            }
            if (!lhs.is_num && rhs.is_num) {
                return CsLinVal{
                    ok: true,
                    has_pct: lhs.has_pct, pct: lhs.pct * rhs.num,
                    has_px: lhs.has_px, px: lhs.px * rhs.num,
                    has_size: lhs.has_size, size_coeff: lhs.size_coeff * rhs.num,
                    is_num: false, num: 0.0,
                };
            }
            return csZeroLin();
        }
    }
    return csParseLinearAtom(s);
}

fn csParseLinearAtom(s_raw: []const u8): CsLinVal {
    const s = trimCss(s_raw);
    if (s.len == 0) return csZeroLin();
    if (s[0] == '(' && s[s.len - 1] == ')') {
        let d: i32 = 0;
        let wraps = true;
        let k: usize = 0;
        while (k < s.len) : (k += 1) {
            if (s[k] == '(') d += 1
            else if (s[k] == ')') {
                d -= 1;
                if (d == 0 && k + 1 < s.len) { wraps = false; break; }
            }
        }
        if (wraps && d == 0) return csParseLinearAdd(s[1 .. s.len - 1]);
    }
    if (eqlIgnoreCase(s, "size")) {
        return CsLinVal{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: true, size_coeff: 1.0, is_num: false, num: 0.0 };
    }
    if (s.len > 1 && s[0] == '-' && eqlIgnoreCase(s[1..], "size")) {
        return CsLinVal{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: true, size_coeff: -1.0, is_num: false, num: 0.0 };
    }
    // Parse number + optional unit
    let end: usize = 0;
    if (end < s.len && (s[end] == '+' || s[end] == '-')) end += 1;
    let has_dig = false;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) has_dig = true;
    if (end < s.len && s[end] == '.') {
        end += 1;
        while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) has_dig = true;
    }
    if (!has_dig) return csZeroLin();
    if (end < s.len && (s[end] == 'e' || s[end] == 'E')) {
        let e_end = end + 1;
        if (e_end < s.len && (s[e_end] == '+' || s[e_end] == '-')) e_end += 1;
        let ed = false;
        while (e_end < s.len && s[e_end] >= '0' && s[e_end] <= '9') : (e_end += 1) ed = true;
        if (ed) end = e_end;
    }
    const num = std.fmt.parseFloat(f64, s[0..end]) catch return csZeroLin();
    const unit = s[end..];
    if (unit.len == 0) {
        return CsLinVal{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: num };
    }
    if (std.mem.eql(u8, unit, "%")) {
        return CsLinVal{ ok: true, has_pct: true, pct: num, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
    }
    let px_mult: f64? = null;
    if (eqlIgnoreCase(unit, "px")) px_mult = 1.0
    else if (eqlIgnoreCase(unit, "in")) px_mult = 96.0
    else if (eqlIgnoreCase(unit, "cm")) px_mult = 96.0 / 2.54
    else if (eqlIgnoreCase(unit, "mm")) px_mult = 96.0 / 25.4
    else if (eqlIgnoreCase(unit, "q")) px_mult = 96.0 / 101.6
    else if (eqlIgnoreCase(unit, "pt")) px_mult = 96.0 / 72.0
    else if (eqlIgnoreCase(unit, "pc")) px_mult = 16.0;
    if (m := px_mult) {
        return CsLinVal{ ok: true, has_pct: false, pct: 0.0, has_px: true, px: num * m, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
    }
    return csZeroLin();
}

fn csFormatLinearExpr(alloc: std.mem.Allocator, v: CsLinVal): []const u8 {
    let parts: std.ArrayListUnmanaged([]const u8) = .empty;
    const emit_size = v.has_size && @abs(v.size_coeff) >= 1e-9;
    const emit_pct = v.has_pct;
    const emit_px = v.has_px || (!emit_pct && !emit_size);
    if (emit_pct) {
        const ps = std.fmt.allocPrint(alloc, "{s}%", .{ csFmtNum(alloc, v.pct) }) catch "0%";
        parts.append(alloc, ps) catch {};
    }
    if (emit_px) {
        const ls = std.fmt.allocPrint(alloc, "{s}px", .{ csFmtNum(alloc, v.px) }) catch "0px";
        parts.append(alloc, ls) catch {};
    }
    if (emit_size) {
        const is_one = @abs(v.size_coeff - 1.0) < 1e-6;
        if (is_one) {
            parts.append(alloc, "size") catch {};
        } else if (parts.items.len > 0) {
            const ss = std.fmt.allocPrint(alloc, "({s} * size)", .{ csFmtNum(alloc, v.size_coeff) }) catch "size";
            parts.append(alloc, ss) catch {};
        } else {
            const ss = std.fmt.allocPrint(alloc, "{s} * size", .{ csFmtNum(alloc, v.size_coeff) }) catch "size";
            parts.append(alloc, ss) catch {};
        }
    }
    return joinSlices(alloc, parts.items, " + ");
}

fn normalizeCalcSizeExpr(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const s = trimCss(raw);
    if (!startsWithIgnoreCase(s, "calc-size(") || s.len < 12 || s[s.len - 1] != ')') return s;
    const inner = trimCss(s[10 .. s.len - 1]);
    // Split on top-level comma
    let pd: i32 = 0;
    let comma_idx: usize? = null;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        if (inner[i] == '(') pd += 1
        else if (inner[i] == ')' && pd > 0) pd -= 1
        else if (inner[i] == ',' && pd == 0) {
            comma_idx = i;
            break;
        }
    }
    const ci = comma_idx orelse return s;
    const raw_basis = trimCss(inner[0..ci]);
    const raw_expr = trimCss(inner[(ci + 1)..]);

    let norm_basis: []const u8 = raw_basis;
    if (startsWithIgnoreCase(raw_basis, "calc-size(")) {
        norm_basis = normalizeCalcSizeExpr(alloc, raw_basis);
    } else {
        const bl = csParseLinearAtom(raw_basis);
        if (bl.ok && !bl.is_num && bl.has_px && !bl.has_pct && !bl.has_size) {
            norm_basis = std.fmt.allocPrint(alloc, "{s}px", .{ csFmtNum(alloc, bl.px) }) catch raw_basis;
        } else {
            norm_basis = toLowerAlloc(alloc, raw_basis);
        }
    }

    let norm_expr: []const u8 = raw_expr;
    const el = csParseLinearAdd(raw_expr);
    if (el.ok && !el.is_num) {
        norm_expr = csFormatLinearExpr(alloc, el);
    }
    return std.fmt.allocPrint(alloc, "calc-size({s}, {s})", .{ norm_basis, norm_expr }) catch s;
}

fn normalizeCssSpecifiedValue(nctx: NormCtx, key: []const u8, raw: []const u8): []const u8 {
    if (raw.len == 0 || startsWithIgnoreCase(key, "--")) return raw;
    let s = trimCss(raw);
    if (!std.mem.eql(u8, key, "content") && indexOfChar(s, '"') == null && indexOfChar(s, '\'') == null && indexOfStrIgnoreCase(s, "url(") == null && indexOfStrIgnoreCase(s, "var(") == null && indexOfStrIgnoreCase(s, "inherit(") == null && indexOfStrIgnoreCase(s, "random-item(") == null && indexOfStrIgnoreCase(s, "random(") == null) {
        s = addLeadingZeroEverywhere(nctx.alloc, s);
    }
    if (isCssWideKeyword(s)) return toLowerAlloc(nctx.alloc, s);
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
                if (v := evalSimpleArith(rest[5 .. rest.len - 1])) {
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
    if (std.mem.eql(u8, key, "animation-duration") || std.mem.eql(u8, key, "transition-duration") || std.mem.eql(u8, key, "animation-delay") || std.mem.eql(u8, key, "transition-delay")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const t = trimCss(layers[li]);
            out.append(nctx.alloc, if (isCalcLikePrefix(t)) canonicalizeCalcToken(nctx.alloc, t) else t) catch {};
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
            let vals: std.ArrayListUnmanaged(f64) = .empty;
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
                vals.append(nctx.alloc, nv) catch {};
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
    if (isNumNormProp(key) && isCalcLikePrefix(s)) {
        return canonicalizeCalcToken(nctx.alloc, s);
    }
    if (isNumNormProp(key)) {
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        while (fsa_i < fsa_toks.len) : (fsa_i += 1) {
            const tk = fsa_toks[fsa_i];
            if (startsWithIgnoreCase(tk, "calc(")) {
                out.append(nctx.alloc, reorderSignMulInCalc(nctx.alloc, canonicalizeCalcToken(nctx.alloc, tk))) catch {};
            } else if (isPureAlphaHyphen(tk)) {
                out.append(nctx.alloc, toLowerAlloc(nctx.alloc, tk)) catch {};
            } else {
                out.append(nctx.alloc, tk) catch {};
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (l of layers) out.append(nctx.alloc, normalizePositionLayer(nctx.alloc, trimCss(l), false)) catch {};
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "background-position-x") || std.mem.eql(u8, key, "background-position-y")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (l of layers) {
            const toks = splitCssTokens(nctx.alloc, l);
            let lt: std.ArrayListUnmanaged([]const u8) = .empty;
            for (tk of toks) {
                if (isZeroToken(tk)) lt.append(nctx.alloc, "0px") catch {}
                else if (startsWithIgnoreCase(tk, "calc(")) lt.append(nctx.alloc, canonicalizeCalcToken(nctx.alloc, tk)) catch {}
                else lt.append(nctx.alloc, tk) catch {};
            }
            out.append(nctx.alloc, joinSlices(nctx.alloc, lt.items, " ")) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "font-family")) {
        const items = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (it of items) {
            const tr = trimCss(it);
            if (isGenericFontFamily(tr)) { out.append(nctx.alloc, toLowerAlloc(nctx.alloc, tr)) catch {}; continue; }
            if (tr.len >= 2 && ((tr[0] == '"' && tr[tr.len - 1] == '"') || (tr[0] == '\'' && tr[tr.len - 1] == '\''))) {
                const inner = tr[1 .. tr.len - 1];
                const words = splitCssTokens(nctx.alloc, trimCss(inner));
                let all_simple = words.len > 0;
                for (w of words) if (!isSimpleFontIdent(w)) { all_simple = false; break; }
                if (all_simple) {
                    out.append(nctx.alloc, joinSlices(nctx.alloc, words, " ")) catch {};
                } else {
                    out.append(nctx.alloc, escapeCssQuotedInner(nctx.alloc, inner)) catch {};
                }
            } else {
                out.append(nctx.alloc, tr) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "transform")) {
        const toks = splitCssTokens(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (tk of toks) {
            const open_opt = indexOfChar(tk, '(');
            if (open_opt == null || tk[tk.len - 1] != ')') { out.append(nctx.alloc, tk) catch {}; continue; }
            const open = open_opt.?;
            const fn_low = toLowerAlloc(nctx.alloc, tk[0..open]);
            const fn_out = if (std.mem.eql(u8, fn_low, "translatex")) "translateX"
                else if (std.mem.eql(u8, fn_low, "translatey")) "translateY"
                else if (std.mem.eql(u8, fn_low, "translatez")) "translateZ"
                else fn_low;
            const args = splitTopLevelComma(nctx.alloc, tk[open + 1 .. tk.len - 1]);
            let norm_args: std.ArrayListUnmanaged([]const u8) = .empty;
            const is_scale = startsWithIgnoreCase(fn_low, "scale");
            const is_rot_skew = std.mem.eql(u8, fn_low, "rotate") || std.mem.eql(u8, fn_low, "rotatez") ||
                std.mem.eql(u8, fn_low, "rotatex") || std.mem.eql(u8, fn_low, "rotatey") ||
                std.mem.eql(u8, fn_low, "skew") || std.mem.eql(u8, fn_low, "skewx") || std.mem.eql(u8, fn_low, "skewy");
            for (a of args) {
                const ta = trimCss(a);
                if (is_scale && ta.len > 1 && ta[ta.len - 1] == '%') {
                    if (pv := parseFullNumber(ta[0 .. ta.len - 1])) {
                        norm_args.append(nctx.alloc, formatJsNumber(nctx.alloc, pv / 100.0)) catch {};
                        continue;
                    }
                }
                const ca = canonicalizeCalcToken(nctx.alloc, ta);
                if (is_rot_skew && isZeroToken(ca)) {
                    norm_args.append(nctx.alloc, "0deg") catch {};
                } else {
                    norm_args.append(nctx.alloc, ca) catch {};
                }
            }
            out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s}({s})", .{ fn_out, joinSlices(nctx.alloc, norm_args.items, ", ") }) catch "") catch {};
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (it of items) {
            const toks = splitCssTokens(nctx.alloc, trimCss(it));
            if (toks.len == 0 || toks.len > 2) return s;
            let tag = toks[0];
            if (tag.len >= 2 && ((tag[0] == '"' && tag[tag.len - 1] == '"') || (tag[0] == '\'' && tag[tag.len - 1] == '\''))) {
                tag = escapeCssQuotedInner(nctx.alloc, decodeCssEscapes(nctx.alloc, tag[1 .. tag.len - 1]));
            }
            if (toks.len == 1) {
                out.append(nctx.alloc, tag) catch {};
            } else {
                const vl = toLowerAlloc(nctx.alloc, toks[1]);
                if (std.mem.eql(u8, vl, "1") || std.mem.eql(u8, vl, "on")) out.append(nctx.alloc, tag) catch {}
                else if (std.mem.eql(u8, vl, "off")) out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} 0", .{ tag }) catch tag) catch {}
                else out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ tag, toks[1] }) catch tag) catch {};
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
        let all: std.ArrayListUnmanaged([]const u8) = .empty;
        if (axis.len > 0) all.append(nctx.alloc, axis) catch {};
        if (has_fill_rev && has_track_rev) {
            if (fill_first) {
                all.append(nctx.alloc, "fill-reverse") catch {};
                all.append(nctx.alloc, "track-reverse") catch {};
            } else {
                all.append(nctx.alloc, "track-reverse") catch {};
                all.append(nctx.alloc, "fill-reverse") catch {};
            }
        } else if (has_fill_rev) {
            all.append(nctx.alloc, "fill-reverse") catch {};
        } else if (has_track_rev) {
            all.append(nctx.alloc, "track-reverse") catch {};
        }
        return joinSlices(nctx.alloc, all.items, " ");
    }
    if (std.mem.eql(u8, key, "font-variation-settings")) {
        if (eqlIgnoreCase(s, "normal")) return "normal";
        const items = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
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
            out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ tag, num }) catch tag) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "font-variant-alternates")) {
        const order: [7][]const u8 = [ "stylistic", "historical-forms", "styleset", "character-variant", "swash", "ornaments", "annotation" ];
        const raw_toks = splitCssTokens(nctx.alloc, s);
        let fva_list: std.ArrayListUnmanaged([]const u8) = .empty;
        let idx: usize = 0;
        while (idx < raw_toks.len) : (idx += 1) {
            const v = if (isPureAlphaHyphen(raw_toks[idx])) toLowerAlloc(nctx.alloc, raw_toks[idx]) else raw_toks[idx];
            fva_list.append(nctx.alloc, v) catch {};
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const p = splitCssTokens(nctx.alloc, trimCss(layers[li]));
            if (p.len == 2 && ((std.mem.eql(u8, p[0], "border-area") && std.mem.eql(u8, p[1], "text")) || (std.mem.eql(u8, p[0], "text") && std.mem.eql(u8, p[1], "border-area")))) {
                out.append(nctx.alloc, "border-area text") catch {};
            } else {
                out.append(nctx.alloc, joinSlices(nctx.alloc, p, " ")) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (isTwoSideProp(key)) {
        const is_len_prop = !startsWithIgnoreCase(key, "overflow") && !startsWithIgnoreCase(key, "place-");
        const parts = normLenTokens(nctx.alloc, s, is_len_prop);
        if (parts.len == 2 && std.mem.eql(u8, parts[0], parts[1])) return nctx.alloc.dupe(u8, parts[0]) catch "";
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
        let nums: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of p) {
            if (std.mem.eql(u8, t, "fill")) has_fill = true
            else nums.append(nctx.alloc, t) catch {};
        }
        const col_str = collapse4Join(nctx.alloc, nums.items);
        if (!has_fill) return col_str;
        return std.fmt.allocPrint(nctx.alloc, "{s} fill", .{ col_str }) catch col_str;
    }
    if (std.mem.eql(u8, key, "border-image-outset") || std.mem.eql(u8, key, "border-image-width") || std.mem.eql(u8, key, "mask-border-outset") || std.mem.eql(u8, key, "mask-border-width")) {
        const raw_bi_low = toLowerAlloc(nctx.alloc, s);
        const raw_bi = splitCssTokens(nctx.alloc, raw_bi_low);
        let bi_list: std.ArrayListUnmanaged([]const u8) = .empty;
        for (pt of raw_bi) {
            bi_list.append(nctx.alloc, if (startsWithIgnoreCase(pt, "calc(")) canonicalizeCalcToken(nctx.alloc, pt) else pt) catch {};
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
            if (std.mem.eql(u8, p0, "z")) return nctx.alloc.dupe(u8, parts[1]) catch "";
            if (std.mem.eql(u8, p1, "z")) return nctx.alloc.dupe(u8, parts[0]) catch "";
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
            let pl_list: std.ArrayListUnmanaged([]const u8) = .empty;
            for (pt of raw_pl) pl_list.append(nctx.alloc, if (isZeroToken(pt)) "0px" else pt) catch {};
            const raw_pr = splitCssTokens(nctx.alloc, s[si + 1 ..]);
            let pr_list: std.ArrayListUnmanaged([]const u8) = .empty;
            for (pt of raw_pr) pr_list.append(nctx.alloc, if (isZeroToken(pt)) "0px" else pt) catch {};
            const l = collapse4Join(nctx.alloc, pl_list.items);
            const r = collapse4Join(nctx.alloc, pr_list.items);
            return if (std.mem.eql(u8, l, r)) l else (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ l, r }) catch l);
        }
        const raw_br = splitCssTokens(nctx.alloc, s);
        let br_list: std.ArrayListUnmanaged([]const u8) = .empty;
        for (pt of raw_br) br_list.append(nctx.alloc, if (isZeroToken(pt)) "0px" else pt) catch {};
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
        let plist: std.ArrayListUnmanaged([]const u8) = .empty;
        for (pt of raw_parts) {
            if (startsWithIgnoreCase(pt, "calc(") && pt[pt.len - 1] == ')') {
                const reordered = reorderSignMulInCalc(nctx.alloc, pt);
                const inn = trimCss(reordered[5 .. reordered.len - 1]);
                if (v := evalSimpleArith(inn)) {
                    if (std.math.isFinite(v)) {
                        plist.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "calc({s})", .{ formatFixedTrim(nctx.alloc, v, 6) }) catch reordered) catch {};
                        continue;
                    }
                }
                plist.append(nctx.alloc, reordered) catch {};
            } else {
                plist.append(nctx.alloc, pt) catch {};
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
        let nums: std.ArrayListUnmanaged([]const u8) = .empty;
        let b_raw: []const u8 = "";
        for (pt of parts) {
            let is_flex_num = (pt.len > 0 && pt[0] != '-' && parseFullNumber(pt) != null);
            if (!is_flex_num && isCalcMinMaxClampPrefix(pt)) {
                is_flex_num = !hasUnitOutsideUnitlessFuncsNorm(pt);
            }
            if (is_flex_num && nums.items.len < 2) {
                if (isCalcMinMaxClampPrefix(pt)) {
                    nums.append(nctx.alloc, pt) catch {};
                } else {
                    const nv = parseFullNumber(pt) ?? 0.0;
                    nums.append(nctx.alloc, formatJsNumber(nctx.alloc, nv)) catch {};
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
        let out: std.ArrayListUnmanaged(u8) = .empty;
        out.appendSlice(nctx.alloc, len_v) catch {};
        if (hang) out.appendSlice(nctx.alloc, " hanging") catch {};
        if (each) out.appendSlice(nctx.alloc, " each-line") catch {};
        return out.items;
    }
    if (std.mem.eql(u8, key, "text-decoration")) {
        const parts = splitCssTokens(nctx.alloc, s);
        const line_order: [4][]const u8 = [ "underline", "overline", "line-through", "blink" ];
        let lines: std.ArrayListUnmanaged([]const u8) = .empty;
        let st: []const u8 = "";
        let th: []const u8 = "";
        let col: []const u8 = "";
        let pi: usize = 0;
        while (pi < parts.len) : (pi += 1) {
            const tl = toLowerAlloc(nctx.alloc, parts[pi]);
            if (std.mem.eql(u8, tl, "none")) continue;
            if (std.mem.eql(u8, tl, "spelling-error") || std.mem.eql(u8, tl, "grammar-error") ||
                std.mem.eql(u8, tl, "underline") || std.mem.eql(u8, tl, "overline") || std.mem.eql(u8, tl, "line-through") || std.mem.eql(u8, tl, "blink")) {
                lines.append(nctx.alloc, tl) catch {};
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        if (toks.len > 1 && eqlIgnoreCase(toks[0], "only")) {
            for (tk of toks[1..]) out.append(nctx.alloc, if (eqlIgnoreCase(tk, "light") || eqlIgnoreCase(tk, "dark")) toLowerAlloc(nctx.alloc, tk) else tk) catch {};
            out.append(nctx.alloc, "only") catch {};
        } else if (toks.len > 1 && eqlIgnoreCase(toks[toks.len - 1], "only")) {
            for (tk of toks[0 .. toks.len - 1]) out.append(nctx.alloc, if (eqlIgnoreCase(tk, "light") || eqlIgnoreCase(tk, "dark")) toLowerAlloc(nctx.alloc, tk) else tk) catch {};
            out.append(nctx.alloc, "only") catch {};
        } else {
            for (tk of toks) out.append(nctx.alloc, if (eqlIgnoreCase(tk, "light") || eqlIgnoreCase(tk, "dark")) toLowerAlloc(nctx.alloc, tk) else tk) catch {};
        }
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "mask-position")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (l of layers) out.append(nctx.alloc, normalizePositionLayer(nctx.alloc, trimCss(l), false)) catch {};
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of toks) {
            if (matchShapeFnPrefix(t) != null) out.append(nctx.alloc, normalizeBasicShapeTok(nctx.alloc, t)) catch {}
            else out.append(nctx.alloc, toLowerAlloc(nctx.alloc, t)) catch {};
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
            const r_toks = splitCssTokens(nctx.alloc, trimCss(main_tok[4 .. main_tok.len - 1]));
            let at_idx: usize? = null;
            let rti: usize = 0;
            while (rti < r_toks.len) : (rti += 1) {
                if (eqlIgnoreCase(r_toks[rti], "at")) { at_idx = rti; break; }
            }
            let main_ray: std.ArrayListUnmanaged([]const u8) = .empty;
            let pos_ray: []const []const u8 = EMPTY_STR_LIST[0..0];
            if (ai := at_idx) {
                let pos_end = r_toks.len;
                while (pos_end > ai + 1) {
                    const last_l = toLowerAlloc(nctx.alloc, r_toks[pos_end - 1]);
                    if (isRaySizeKw(last_l) || std.mem.eql(u8, last_l, "contain")) pos_end -= 1
                    else break;
                }
                pos_ray = r_toks[ai + 1 .. pos_end];
                for (rt of r_toks[0..ai]) main_ray.append(nctx.alloc, rt) catch {};
                for (rt of r_toks[pos_end..]) main_ray.append(nctx.alloc, rt) catch {};
            } else {
                for (rt of r_toks) main_ray.append(nctx.alloc, rt) catch {};
            }
            let ang: []const u8 = "";
            let sz: []const u8 = "";
            let cont: []const u8 = "";
            for (rt of main_ray.items) {
                const rtl = toLowerAlloc(nctx.alloc, rt);
                if (std.mem.eql(u8, rtl, "contain")) cont = "contain"
                else if (isRaySizeKw(rtl)) {
                    if (!std.mem.eql(u8, rtl, "closest-side")) sz = rtl;
                } else {
                    ang = if (isCalcMinMaxClampPrefix(rtl)) canonicalizeCalcToken(nctx.alloc, rt) else rtl;
                }
            }
            const at_part = if (pos_ray.len > 0)
                (std.fmt.allocPrint(nctx.alloc, "at {s}", .{ normalizePositionLayer(nctx.alloc, joinSlices(nctx.alloc, pos_ray, " "), false) }) catch "")
            else
                "";
            let ray_items: [4][]const u8 = [ang, sz, cont, at_part];
            const ray_str = std.fmt.allocPrint(nctx.alloc, "ray({s})", .{ joinNonEmpty(nctx.alloc, ray_items[0..], " ") }) catch main_tok;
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
        if (parts.len == 2 && std.mem.eql(u8, parts[0], parts[1])) return nctx.alloc.dupe(u8, parts[0]) catch "";
        return joinSlices(nctx.alloc, parts, " ");
    }
    if (std.mem.eql(u8, key, "background-size") || std.mem.eql(u8, key, "mask-size")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const p = normLenTokens(nctx.alloc, trimCss(layers[li]), true);
            if (p.len == 2 && eqlIgnoreCase(p[0], "auto") && eqlIgnoreCase(p[1], "auto")) {
                out.append(nctx.alloc, p[0]) catch {};
            } else if (p.len == 1 && !eqlIgnoreCase(p[0], "auto") && !eqlIgnoreCase(p[0], "contain") && !eqlIgnoreCase(p[0], "cover") && !isCssWideKeyword(p[0])) {
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} auto", .{ p[0] }) catch p[0]) catch {};
            } else {
                out.append(nctx.alloc, joinSlices(nctx.alloc, p, " ")) catch {};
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
                let reordered: std.ArrayListUnmanaged([]const u8) = .empty;
                let sj: usize = 0;
                while (sj < seg0.len) : (sj += 1) {
                    if (sj != fi) reordered.append(nctx.alloc, seg0[sj]) catch {};
                }
                reordered.append(nctx.alloc, "fill") catch {};
                let new_slashes: std.ArrayListUnmanaged([]const u8) = .empty;
                new_slashes.append(nctx.alloc, joinSlices(nctx.alloc, reordered.items, " ")) catch {};
                let nsi: usize = 1;
                while (nsi < slashes.len) : (nsi += 1) new_slashes.append(nctx.alloc, slashes[nsi]) catch {};
                return joinSlices(nctx.alloc, new_slashes.items, " / ");
            }
        }
    }
    if (std.mem.eql(u8, key, "background-repeat") || std.mem.eql(u8, key, "mask-repeat")) {
        const layers = splitTopLevelComma(nctx.alloc, toLowerAlloc(nctx.alloc, s));
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const p = splitCssTokens(nctx.alloc, trimCss(layers[li]));
            if (p.len == 2) {
                if (std.mem.eql(u8, p[0], "repeat") && std.mem.eql(u8, p[1], "no-repeat")) out.append(nctx.alloc, "repeat-x") catch {}
                else if (std.mem.eql(u8, p[0], "no-repeat") && std.mem.eql(u8, p[1], "repeat")) out.append(nctx.alloc, "repeat-y") catch {}
                else if (std.mem.eql(u8, p[0], p[1])) out.append(nctx.alloc, p[0]) catch {}
                else out.append(nctx.alloc, joinSlices(nctx.alloc, p, " ")) catch {};
            } else {
                out.append(nctx.alloc, joinSlices(nctx.alloc, p, " ")) catch {};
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
        let spaced: std.ArrayListUnmanaged(u8) = .empty;
        for (ch of s) {
            if (ch == '/') spaced.appendSlice(nctx.alloc, " / ") catch {}
            else spaced.append(nctx.alloc, std.ascii.toLower(ch)) catch {};
        }
        const p = splitCssTokens(nctx.alloc, spaced.items);
        if (p.len == 1 && std.mem.eql(u8, p[0], "auto")) return "auto";
        let has_auto = false;
        let rem: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of p) {
            if (std.mem.eql(u8, t, "auto")) has_auto = true
            else rem.append(nctx.alloc, t) catch {};
        }
        if (rem.items.len == 1) {
            rem.append(nctx.alloc, "/") catch {};
            rem.append(nctx.alloc, "1") catch {};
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (tk of toks) {
            const open_opt = indexOfChar(tk, '(');
            if (open_opt == null || tk[tk.len - 1] != ')') { out.append(nctx.alloc, tk) catch {}; continue; }
            const open = open_opt.?;
            const fn_name = toLowerAlloc(nctx.alloc, tk[0..open]);
            const body = trimCss(tk[open + 1 .. tk.len - 1]);
            if (std.mem.eql(u8, fn_name, "url")) {
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "url({s})", .{ body }) catch "") catch {};
                continue;
            }
            const args = if (body.len > 0) splitCssTokens(nctx.alloc, body) else EMPTY_STR_LIST[0..0];
            if (std.mem.eql(u8, fn_name, "blur")) {
                let na: std.ArrayListUnmanaged([]const u8) = .empty;
                for (a of args) na.append(nctx.alloc, normZeroPx(a)) catch {};
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "blur({s})", .{ joinSlices(nctx.alloc, na.items, " ") }) catch "") catch {};
            } else if (std.mem.eql(u8, fn_name, "hue-rotate")) {
                let na: std.ArrayListUnmanaged([]const u8) = .empty;
                for (a of args) na.append(nctx.alloc, normZeroDeg(a)) catch {};
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "hue-rotate({s})", .{ joinSlices(nctx.alloc, na.items, " ") }) catch "") catch {};
            } else if (std.mem.eql(u8, fn_name, "drop-shadow")) {
                let cols: std.ArrayListUnmanaged([]const u8) = .empty;
                let lens: std.ArrayListUnmanaged([]const u8) = .empty;
                for (a of args) {
                    if (isZeroToken(a)) lens.append(nctx.alloc, "0px") catch {}
                    else if (startsWithNumOrDot(a) || isCalcMinMaxClampPrefix(a)) lens.append(nctx.alloc, a) catch {}
                    else if (a[0] == '#' || startsWithIgnoreCase(a, "rgb(") || startsWithIgnoreCase(a, "rgba(") || startsWithIgnoreCase(a, "hsl(") || startsWithIgnoreCase(a, "hsla(")) {
                        cols.append(nctx.alloc, normalizeSingleColor(nctx, a)) catch {};
                    } else {
                        cols.append(nctx.alloc, toLowerAlloc(nctx.alloc, a)) catch {};
                    }
                }
                for (l of lens.items) cols.append(nctx.alloc, l) catch {};
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "drop-shadow({s})", .{ joinSlices(nctx.alloc, cols.items, " ") }) catch "") catch {};
            } else if (std.mem.eql(u8, fn_name, "grayscale") || std.mem.eql(u8, fn_name, "invert") || std.mem.eql(u8, fn_name, "opacity") || std.mem.eql(u8, fn_name, "sepia")) {
                let na: std.ArrayListUnmanaged([]const u8) = .empty;
                for (a of args) {
                    const is_pct = a.len > 0 && a[a.len - 1] == '%';
                    const num_s = if (is_pct) a[0 .. a.len - 1] else a;
                    if (v := parseFullNumber(num_s)) {
                        if (is_pct) {
                            const cv = @min(100.0, @max(0.0, v));
                            na.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s}%", .{ formatJsNumber(nctx.alloc, cv) }) catch a) catch {};
                        } else {
                            const cv = @min(1.0, @max(0.0, v));
                            na.append(nctx.alloc, formatJsNumber(nctx.alloc, cv)) catch {};
                        }
                    } else {
                        na.append(nctx.alloc, a) catch {};
                    }
                }
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s}({s})", .{ fn_name, joinSlices(nctx.alloc, na.items, " ") }) catch "") catch {};
            } else {
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s}({s})", .{ fn_name, joinSlices(nctx.alloc, args, " ") }) catch "") catch {};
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (tk of toks) {
            const is_c = startsWithIgnoreCase(tk, "counter(") && tk[tk.len - 1] == ')';
            const is_cs = startsWithIgnoreCase(tk, "counters(") && tk[tk.len - 1] == ')';
            if (!is_c && !is_cs) { out.append(nctx.alloc, tk) catch {}; continue; }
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
                if (ns.len > 0) out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "counter({s}, {s})", .{ parts[0], ns }) catch "") catch {}
                else out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "counter({s})", .{ parts[0] }) catch "") catch {};
            } else if (is_cs && parts.len == 3) {
                let ns = parts[2];
                if (eqlIgnoreCase(ns, "decimal")) ns = ""
                else if (startsWithIgnoreCase(ns, "symbols(")) {
                    const body = trimCss(ns[8..]);
                    if (startsWithIgnoreCase(body, "symbolic") && body.len > 8 && isCssWs(body[8])) {
                        ns = std.fmt.allocPrint(nctx.alloc, "symbols({s}", .{ trimCss(body[8..]) }) catch ns;
                    }
                }
                if (ns.len > 0) out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "counters({s}, {s}, {s})", .{ parts[0], parts[1], ns }) catch "") catch {}
                else out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "counters({s}, {s})", .{ parts[0], parts[1] }) catch "") catch {};
            } else {
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s}({s})", .{ fn_name, joinSlices(nctx.alloc, parts, ", ") }) catch "") catch {};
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
        let tt_out: std.ArrayListUnmanaged([]const u8) = .empty;
        if (c.len > 0) tt_out.append(nctx.alloc, c) catch {};
        if (fw) tt_out.append(nctx.alloc, "full-width") catch {};
        if (fsk) tt_out.append(nctx.alloc, "full-size-kana") catch {};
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
        if (eqlIgnoreCase(s, "none")) return "none";
        let rows_list: std.ArrayListUnmanaged([][]const u8) = .empty;
        if (!parseGridTemplateAreasRows(nctx.alloc, s, &rows_list)) return "none";
        const rows = rows_list.items;
        if (rows.len == 0) return "none";
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (cells of rows) {
            out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ joinSlices(nctx.alloc, cells, " ") }) catch "") catch {};
        }
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "grid-template-columns") || std.mem.eql(u8, key, "grid-template-rows")) {
        let res = s;
        const trimmed_res = trimCss(res);
        const is_subgrid = trimmed_res.len >= 7 && startsWithIgnoreCase(trimmed_res, "subgrid") && (trimmed_res.len == 7 || isCssWs(trimmed_res[7]));
        if (!is_subgrid && indexOfChar(res, '[') != null) {
            let cleaned: std.ArrayListUnmanaged(u8) = .empty;
            let ci: usize = 0;
            while (ci < res.len) {
                if (res[ci] == '[') {
                    let cj = ci + 1;
                    while (cj < res.len && isCssWs(res[cj])) cj += 1;
                    if (cj < res.len && res[cj] == ']') {
                        ci = cj + 1;
                        continue;
                    }
                }
                cleaned.append(nctx.alloc, res[ci]) catch {};
                ci += 1;
            }
            res = joinSlices(nctx.alloc, splitCssTokens(nctx.alloc, cleaned.items), " ");
        } else if (is_subgrid && indexOfChar(res, '[') != null) {
            res = joinSlices(nctx.alloc, splitCssTokens(nctx.alloc, trimmed_res), " ");
        }
        if (containsIgnoreCase(res, "calc(") || containsIgnoreCase(res, "min(") || containsIgnoreCase(res, "max(") || containsIgnoreCase(res, "clamp(") || containsIgnoreCase(res, "repeat(") || containsIgnoreCase(res, "minmax(") || containsIgnoreCase(res, "fit-content(")) {
            res = canonGridTrackExpr(nctx.alloc, res);
        }
        return res;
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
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
            out.append(nctx.alloc, if (res.len > 0) res else "none") catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "animation-name")) {
        const items = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let ii: usize = 0;
        while (ii < items.len) : (ii += 1) {
            if (items[ii].len >= 2 && ((items[ii][0] == '"' && items[ii][items[ii].len - 1] == '"') || (items[ii][0] == '\'' && items[ii][items[ii].len - 1] == '\''))) {
                const inner = decodeCssEscapes(nctx.alloc, items[ii][1 .. items[ii].len - 1]);
                if (eqlIgnoreCase(inner, "none") || isCssWideKeyword(inner) || eqlIgnoreCase(inner, "default")) {
                    out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "\"{s}\"", .{ inner }) catch items[ii]) catch {};
                } else {
                    out.append(nctx.alloc, escAnimIdent(nctx.alloc, inner)) catch {};
                }
            } else if (eqlIgnoreCase(items[ii], "none")) {
                out.append(nctx.alloc, "none") catch {};
            } else {
                const unesc = decodeCssEscapes(nctx.alloc, items[ii]);
                out.append(nctx.alloc, escAnimIdent(nctx.alloc, unesc)) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "animation-range-start") || std.mem.eql(u8, key, "animation-range-end")) {
        const is_end = std.mem.eql(u8, key, "animation-range-end");
        const items = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let ii: usize = 0;
        while (ii < items.len) : (ii += 1) {
            const toks = splitCssTokens(nctx.alloc, items[ii]);
            if (toks.len == 1) {
                const tl = toLowerAlloc(nctx.alloc, toks[0]);
                if (std.mem.eql(u8, tl, "normal") || std.mem.eql(u8, tl, "cover") || std.mem.eql(u8, tl, "contain") || std.mem.eql(u8, tl, "entry") || std.mem.eql(u8, tl, "exit") || std.mem.eql(u8, tl, "entry-crossing") || std.mem.eql(u8, tl, "exit-crossing")) {
                    out.append(nctx.alloc, tl) catch {};
                } else {
                    out.append(nctx.alloc, if (isZeroDecimalToken(toks[0])) "0px" else canonicalizeCalcToken(nctx.alloc, toks[0])) catch {};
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
                if (is_def_pct) out.append(nctx.alloc, name) catch {}
                else out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ name, off }) catch items[ii]) catch {};
            } else {
                out.append(nctx.alloc, items[ii]) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "transition-timing-function") || std.mem.eql(u8, key, "animation-timing-function")) {
        const items = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let ii: usize = 0;
        while (ii < items.len) : (ii += 1) {
            const p = trimCss(items[ii]);
            const pl = toLowerAlloc(nctx.alloc, p);
            if (std.mem.eql(u8, pl, "step-start")) { out.append(nctx.alloc, "steps(1, start)") catch {}; continue; }
            if (std.mem.eql(u8, pl, "step-end")) { out.append(nctx.alloc, "steps(1)") catch {}; continue; }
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
                        out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "steps({s})", .{ n_arg }) catch p) catch {};
                    } else {
                        out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "steps({s}, {s})", .{ n_arg, pos }) catch p) catch {};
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
                    out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "cubic-bezier({s})", .{ joinSlices(nctx.alloc, na[0..], ", ") }) catch p) catch {};
                    continue;
                }
            }
            if (startsWithIgnoreCase(pl, "linear(") && pl[pl.len - 1] == ')') {
                const stops = splitTopLevelComma(nctx.alloc, trimCss(p[7 .. p.len - 1]));
                let has_zero_div = false;
                let norm_stops: std.ArrayListUnmanaged([]const u8) = .empty;
                for (st of stops) {
                    const toks = splitCssTokens(nctx.alloc, st);
                    let nt: std.ArrayListUnmanaged([]const u8) = .empty;
                    let idx: usize = 0;
                    while (idx < toks.len) : (idx += 1) {
                        const tk = toks[idx];
                        if (idx == 0) {
                            if (startsWithIgnoreCase(tk, "calc(") && tk[tk.len - 1] == ')') {
                                const inn = trimCss(tk[5 .. tk.len - 1]);
                                if (v := evalSimpleArith(inn)) {
                                    if (!std.math.isFinite(v)) {
                                        has_zero_div = true;
                                        nt.append(nctx.alloc, "0") catch {};
                                        continue;
                                    }
                                }
                                nt.append(nctx.alloc, canonicalizeCalcToken(nctx.alloc, tk)) catch {};
                            } else if (nv := parseFullNumber(tk)) {
                                nt.append(nctx.alloc, formatJsNumber(nctx.alloc, nv)) catch {};
                            } else {
                                nt.append(nctx.alloc, toLowerAlloc(nctx.alloc, tk)) catch {};
                            }
                        } else {
                            nt.append(nctx.alloc, toLowerAlloc(nctx.alloc, tk)) catch {};
                        }
                    }
                    norm_stops.append(nctx.alloc, joinSlices(nctx.alloc, nt.items, " ")) catch {};
                }
                if (has_zero_div && norm_stops.items.len == 2 && std.mem.eql(u8, norm_stops.items[0], "0") && std.mem.eql(u8, norm_stops.items[1], "1")) {
                    out.append(nctx.alloc, "linear(0 0%, 1 100%)") catch {};
                } else {
                    out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "linear({s})", .{ joinSlices(nctx.alloc, norm_stops.items, ", ") }) catch p) catch {};
                }
                continue;
            }
            out.append(nctx.alloc, pl) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "transition-property")) {
        const parts = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let pi: usize = 0;
        while (pi < parts.len) : (pi += 1) {
            const t = trimCss(parts[pi]);
            if (eqlIgnoreCase(t, "all")) out.append(nctx.alloc, "all") catch {}
            else if (eqlIgnoreCase(t, "none")) out.append(nctx.alloc, "none") catch {}
            else out.append(nctx.alloc, t) catch {};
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
                let buf: std.ArrayListUnmanaged(u8) = .empty;
                buf.appendSlice(nctx.alloc, sl) catch {};
                let k: i32 = 0;
                while (k < bal) : (k += 1) buf.append(nctx.alloc, ')') catch {};
                sl = buf.items;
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
        let hlc_list: std.ArrayListUnmanaged([]const u8) = .empty;
        let idx: usize = 0;
        while (idx < raw_p.len) : (idx += 1) {
            const t = raw_p[idx];
            if (std.mem.eql(u8, t, "auto")) hlc_list.append(nctx.alloc, "auto") catch {}
            else if (iv := std.fmt.parseInt(i64, t, 10) catch null) {
                hlc_list.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{d}", .{ iv }) catch t) catch {};
            } else {
                hlc_list.append(nctx.alloc, t) catch {};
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
        return joinSlices(nctx.alloc, splitCssTokens(nctx.alloc, stripComments(nctx.alloc, s)), " ");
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        if (sz_kw.len > 0) out.append(nctx.alloc, sz_kw) catch {};
        if (has_ss) out.append(nctx.alloc, "scroll-state") catch {};
        if (has_anc) out.append(nctx.alloc, "anchored") catch {};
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        if (has_ia) out.append(nctx.alloc, "ideograph-alpha") catch {};
        if (has_in) out.append(nctx.alloc, "ideograph-numeric") catch {};
        if (has_punc) out.append(nctx.alloc, "punctuation") catch {};
        if (has_ins) out.append(nctx.alloc, "insert") catch {}
        else if (has_rep) out.append(nctx.alloc, "replace") catch {};
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "text-spacing")) {
        const p_low = toLowerAlloc(nctx.alloc, s);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && (std.mem.eql(u8, p[0], "none") || std.mem.eql(u8, p[0], "auto") || std.mem.eql(u8, p[0], "normal"))) return p[0];
        if (p.len == 2 && std.mem.eql(u8, p[0], "auto") && std.mem.eql(u8, p[1], "auto")) return "auto";
        let trim_v: []const u8 = "normal";
        let auto_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of p) {
            if (std.mem.eql(u8, t, "space-all") || std.mem.eql(u8, t, "trim-both") || std.mem.eql(u8, t, "trim-all") || std.mem.eql(u8, t, "trim-start") || std.mem.eql(u8, t, "space-first")) {
                trim_v = t;
            } else if (!std.mem.eql(u8, t, "normal")) {
                auto_toks.append(nctx.alloc, t) catch {};
            }
        }
        const auto_v = if (auto_toks.items.len > 0) normalizeCssSpecifiedValue(nctx, "text-autospace", joinSlices(nctx.alloc, auto_toks.items, " ")) else "normal";
        if (std.mem.eql(u8, trim_v, "space-all") && std.mem.eql(u8, auto_v, "no-autospace")) return "none";
        if (std.mem.eql(u8, trim_v, "auto") && std.mem.eql(u8, auto_v, "auto")) return "auto";
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        if (!std.mem.eql(u8, trim_v, "normal")) out.append(nctx.alloc, trim_v) catch {};
        if (!std.mem.eql(u8, auto_v, "normal")) out.append(nctx.alloc, auto_v) catch {};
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
        let parts: std.ArrayListUnmanaged([]const u8) = .empty;
        if (count.len > 0) parts.append(nctx.alloc, count) catch {};
        if (ellipsis.len > 0) parts.append(nctx.alloc, ellipsis) catch {};
        if (has_legacy) parts.append(nctx.alloc, "-webkit-legacy") catch {};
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
        let parts: std.ArrayListUnmanaged([]const u8) = .empty;
        if (has_size) parts.append(nctx.alloc, "size") catch {}
        else if (has_inline_size) parts.append(nctx.alloc, "inline-size") catch {};
        if (has_layout) parts.append(nctx.alloc, "layout") catch {};
        if (has_style) parts.append(nctx.alloc, "style") catch {};
        if (has_paint) parts.append(nctx.alloc, "paint") catch {};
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
        let tok_list: std.ArrayListUnmanaged([]const u8) = .empty;
        let i: usize = 0;
        while (i < raw_toks.len) : (i += 1) tok_list.append(nctx.alloc, canonicalizeCalcToken(nctx.alloc, normZeroPx(raw_toks[i]))) catch {};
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
        let tok_list: std.ArrayListUnmanaged([]const u8) = .empty;
        let i: usize = 0;
        while (i < raw_toks.len) : (i += 1) {
            const tk = raw_toks[i];
            const v = if (tk.len > 0 && tk[0] == '#') normalizeSingleColor(nctx, tk) else toLowerAlloc(nctx.alloc, tk);
            tok_list.append(nctx.alloc, v) catch {};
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const toks = splitCssTokens(nctx.alloc, layers[li]);
            let col: []const u8 = "";
            let items: std.ArrayListUnmanaged([]const u8) = .empty;
            let ti: usize = 0;
            while (ti < toks.len) : (ti += 1) {
                if (isZeroToken(toks[ti])) items.append(nctx.alloc, "0px") catch {}
                else if (startsWithIgnoreCase(toks[ti], "calc(")) items.append(nctx.alloc, canonicalizeCalcToken(nctx.alloc, toks[ti])) catch {}
                else if (startsWithNumOrDot(toks[ti]) && toks[ti][0] != '#') items.append(nctx.alloc, toks[ti]) catch {}
                else col = toks[ti];
            }
            if (col.len > 0) {
                let with_col: std.ArrayListUnmanaged([]const u8) = .empty;
                with_col.append(nctx.alloc, col) catch {};
                for (it of items.items) with_col.append(nctx.alloc, it) catch {};
                out.append(nctx.alloc, joinSlices(nctx.alloc, with_col.items, " ")) catch {};
            } else {
                out.append(nctx.alloc, joinSlices(nctx.alloc, items.items, " ")) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "box-shadow")) {
        if (eqlIgnoreCase(s, "none")) return "none";
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const toks = splitCssTokens(nctx.alloc, layers[li]);
            let col: []const u8 = "";
            let is_inset = false;
            let lens: std.ArrayListUnmanaged([]const u8) = .empty;
            let ti: usize = 0;
            while (ti < toks.len) : (ti += 1) {
                const tl = toLowerAlloc(nctx.alloc, toks[ti]);
                if (std.mem.eql(u8, tl, "inset")) is_inset = true
                else if (isZeroToken(toks[ti])) lens.append(nctx.alloc, "0px") catch {}
                else if (startsWithIgnoreCase(toks[ti], "calc(")) lens.append(nctx.alloc, canonicalizeCalcToken(nctx.alloc, toks[ti])) catch {}
                else if (startsWithNumOrDot(toks[ti]) && toks[ti][0] != '#') lens.append(nctx.alloc, toks[ti]) catch {}
                else col = if (tl[0] == '#' || startsWithIgnoreCase(tl, "rgb(") || startsWithIgnoreCase(tl, "rgba(")) normalizeSingleColor(nctx, toks[ti]) else tl;
            }
            let items: std.ArrayListUnmanaged([]const u8) = .empty;
            if (col.len > 0) items.append(nctx.alloc, col) catch {};
            for (l of lens.items) items.append(nctx.alloc, l) catch {};
            if (is_inset) items.append(nctx.alloc, "inset") catch {};
            out.append(nctx.alloc, joinSlices(nctx.alloc, items.items, " ")) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "box-shadow-blur") || std.mem.eql(u8, key, "box-shadow-spread")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const t = trimCss(layers[li]);
            out.append(nctx.alloc, if (startsWithIgnoreCase(t, "calc(")) canonicalizeCalcToken(nctx.alloc, t) else t) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "box-shadow-color")) {
        return normBoxShadowColor(nctx, s);
    }
    if (std.mem.eql(u8, key, "box-shadow-offset")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (l of layers) {
            const toks = splitCssTokens(nctx.alloc, l);
            let lt: std.ArrayListUnmanaged([]const u8) = .empty;
            for (t of toks) lt.append(nctx.alloc, if (startsWithIgnoreCase(t, "calc(")) canonicalizeCalcToken(nctx.alloc, t) else t) catch {};
            out.append(nctx.alloc, joinSlices(nctx.alloc, lt.items, " ")) catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "box-shadow-position")) {
        const layers = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (l of layers) out.append(nctx.alloc, toLowerAlloc(nctx.alloc, trimCss(l))) catch {};
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "border-clip")) {
        if (eqlIgnoreCase(s, "normal")) return "normal";
        const toks = splitCssTokens(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of toks) out.append(nctx.alloc, if (startsWithIgnoreCase(t, "calc(")) canonicalizeCalcToken(nctx.alloc, t) else toLowerAlloc(nctx.alloc, t)) catch {};
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "cursor")) {
        const items = splitTopLevelComma(nctx.alloc, s);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let idx: usize = 0;
        while (idx < items.len) : (idx += 1) {
            if (idx + 1 == items.len) {
                out.append(nctx.alloc, toLowerAlloc(nctx.alloc, trimCss(items[idx]))) catch {};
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
                if (toks.len == 1) out.append(nctx.alloc, img_tok) catch {}
                else {
                    let t1 = toks[1];
                    let t2 = toks[2];
                    if (startsWithIgnoreCase(t1, "calc(") && t1[t1.len - 1] == ')') {
                        if (v := evalSimpleArith(trimCss(t1[5 .. t1.len - 1]))) {
                            if (std.math.isFinite(v)) t1 = std.fmt.allocPrint(nctx.alloc, "calc({s})", .{ formatFixedTrim(nctx.alloc, v, 6) }) catch t1;
                        }
                    }
                    if (startsWithIgnoreCase(t2, "calc(") && t2[t2.len - 1] == ')') {
                        if (v := evalSimpleArith(trimCss(t2[5 .. t2.len - 1]))) {
                            if (std.math.isFinite(v)) t2 = std.fmt.allocPrint(nctx.alloc, "calc({s})", .{ formatFixedTrim(nctx.alloc, v, 6) }) catch t2;
                        }
                    }
                    out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} {s} {s}", .{ img_tok, t1, t2 }) catch items[idx]) catch {};
                }
            } else {
                out.append(nctx.alloc, items[idx]) catch {};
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
            let buf: std.ArrayListUnmanaged(u8) = .empty;
            buf.appendSlice(nctx.alloc, s) catch {};
            let k: i32 = 0;
            while (k < open_cnt - close_cnt) : (k += 1) buf.append(nctx.alloc, ')') catch {};
            res = buf.items;
        }
        const layers = splitTopLevelComma(nctx.alloc, res);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const lt = trimCss(layers[li]);
            if (startsWithIgnoreCase(lt, "image-set(") || startsWithIgnoreCase(lt, "-webkit-image-set(")) {
                if (ns := parseNormalizeImageSet(nctx, lt)) { out.append(nctx.alloc, ns) catch {}; continue; }
            }
            if (startsWithIgnoreCase(lt, "url(") && lt[lt.len - 1] == ')') {
                let u_in = trimCss(lt[4 .. lt.len - 1]);
                if (u_in.len >= 2 && ((u_in[0] == '"' && u_in[u_in.len - 1] == '"') || (u_in[0] == '\'' && u_in[u_in.len - 1] == '\''))) {
                    u_in = trimCss(u_in[1 .. u_in.len - 1]);
                }
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "url(\"{s}\")", .{ u_in }) catch lt) catch {};
                continue;
            }
            if (startsWithIgnoreCase(lt, "cross-fade(") && lt[lt.len - 1] == ')') {
                const cf_items = splitTopLevelComma(nctx.alloc, lt[11 .. lt.len - 1]);
                let cf_out: std.ArrayListUnmanaged([]const u8) = .empty;
                for (it of cf_items) {
                    const ct = splitCssTokens(nctx.alloc, trimCss(it));
                    if (ct.len == 2 && (endsWithIgnoreCase(ct[0], "%") || (isCalcMinMaxClampPrefix(ct[0]) && indexOfChar(ct[0], '%') != null))) {
                        cf_out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ ct[1], ct[0] }) catch it) catch {};
                    } else {
                        cf_out.append(nctx.alloc, joinSlices(nctx.alloc, ct, " ")) catch {};
                    }
                }
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "cross-fade({s})", .{ joinSlices(nctx.alloc, cf_out.items, ", ") }) catch lt) catch {};
                continue;
            }
            if ((std.mem.eql(u8, key, "list-style-image") || std.mem.eql(u8, key, "background-image") || std.mem.eql(u8, key, "mask-image")) &&
                (startsWithIgnoreCase(lt, "linear-gradient(") || startsWithIgnoreCase(lt, "radial-gradient(") ||
                 startsWithIgnoreCase(lt, "conic-gradient(") || startsWithIgnoreCase(lt, "repeating-linear-gradient(") ||
                 startsWithIgnoreCase(lt, "repeating-radial-gradient(") || startsWithIgnoreCase(lt, "repeating-conic-gradient("))) {
                out.append(nctx.alloc, normalizeGradientFn(nctx, lt)) catch {};
                continue;
            }
            out.append(nctx.alloc, lt) catch {};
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
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let i: usize = 0;
        while (i < p.len) {
            out.append(nctx.alloc, p[i]) catch {};
            const is_rev = startsWithIgnoreCase(p[i], "reversed(");
            if (i + 1 < p.len) {
                const next_t = p[i + 1];
                if (iv := std.fmt.parseInt(i64, next_t, 10) catch null) {
                    out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{d}", .{ iv }) catch next_t) catch {};
                    i += 2;
                    continue;
                }
                if (isCalcMinMaxClampPrefix(next_t) || startsWithIgnoreCase(next_t, "sign(")) {
                    out.append(nctx.alloc, next_t) catch {};
                    i += 2;
                    continue;
                }
            }
            if (!is_rev) out.append(nctx.alloc, def_val) catch {};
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

const SH_BORDER_RADIUS: [4][]const u8 = [ "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius" ];
const SH_BORDER_TOP_RADIUS: [2][]const u8 = [ "border-top-left-radius", "border-top-right-radius" ];
const SH_BORDER_BOTTOM_RADIUS: [2][]const u8 = [ "border-bottom-left-radius", "border-bottom-right-radius" ];
const SH_BORDER_LEFT_RADIUS: [2][]const u8 = [ "border-top-left-radius", "border-bottom-left-radius" ];
const SH_BORDER_RIGHT_RADIUS: [2][]const u8 = [ "border-top-right-radius", "border-bottom-right-radius" ];
const SH_BORDER_COLOR: [4][]const u8 = [ "border-top-color", "border-right-color", "border-bottom-color", "border-left-color" ];
const SH_BORDER_STYLE: [4][]const u8 = [ "border-top-style", "border-right-style", "border-bottom-style", "border-left-style" ];
const SH_BORDER_WIDTH: [4][]const u8 = [ "border-top-width", "border-right-width", "border-bottom-width", "border-left-width" ];
const SH_BORDER: [17][]const u8 = [
    "border-top-width", "border-top-style", "border-top-color",
    "border-right-width", "border-right-style", "border-right-color",
    "border-bottom-width", "border-bottom-style", "border-bottom-color",
    "border-left-width", "border-left-style", "border-left-color",
    "border-image-source", "border-image-slice", "border-image-width", "border-image-outset", "border-image-repeat",
];
const SH_BORDER_TOP: [3][]const u8 = [ "border-top-width", "border-top-style", "border-top-color" ];
const SH_BORDER_RIGHT: [3][]const u8 = [ "border-right-width", "border-right-style", "border-right-color" ];
const SH_BORDER_BOTTOM: [3][]const u8 = [ "border-bottom-width", "border-bottom-style", "border-bottom-color" ];
const SH_BORDER_LEFT: [3][]const u8 = [ "border-left-width", "border-left-style", "border-left-color" ];
const SH_OFFSET: [5][]const u8 = [ "offset-position", "offset-path", "offset-distance", "offset-rotate", "offset-anchor" ];
const SH_POSITION_TRY: [2][]const u8 = [ "position-try-order", "position-try-fallbacks" ];
const SH_BORDER_IMAGE: [5][]const u8 = [ "border-image-source", "border-image-slice", "border-image-width", "border-image-outset", "border-image-repeat" ];
const SH_TEXT_DECORATION: [4][]const u8 = [ "text-decoration-line", "text-decoration-style", "text-decoration-thickness", "text-decoration-color" ];
const SH_LIST_STYLE: [3][]const u8 = [ "list-style-position", "list-style-image", "list-style-type" ];
const SH_PLACE_CONTENT: [2][]const u8 = [ "align-content", "justify-content" ];
const SH_PLACE_ITEMS: [2][]const u8 = [ "align-items", "justify-items" ];
const SH_PLACE_SELF: [2][]const u8 = [ "align-self", "justify-self" ];
const SH_FLEX_FLOW: [2][]const u8 = [ "flex-direction", "flex-wrap" ];
const SH_FLEX: [3][]const u8 = [ "flex-grow", "flex-shrink", "flex-basis" ];
const SH_TEXT_EMPHASIS: [2][]const u8 = [ "text-emphasis-style", "text-emphasis-color" ];
const SH_TEXT_WRAP: [2][]const u8 = [ "text-wrap-mode", "text-wrap-style" ];
const SH_WHITE_SPACE: [2][]const u8 = [ "white-space-collapse", "text-wrap-mode" ];
const SH_TEXT_SPACING: [2][]const u8 = [ "text-spacing-trim", "text-autospace" ];
const SH_ANIMATION: [11][]const u8 = [
    "animation-duration", "animation-timing-function", "animation-delay", "animation-iteration-count",
    "animation-direction", "animation-fill-mode", "animation-play-state", "animation-name",
    "animation-timeline", "animation-range-start", "animation-range-end",
];
const SH_ANIMATION_RANGE: [2][]const u8 = [ "animation-range-start", "animation-range-end" ];
const SH_TRANSITION: [5][]const u8 = [ "transition-property", "transition-duration", "transition-timing-function", "transition-delay", "transition-behavior" ];
const SH_OUTLINE: [3][]const u8 = [ "outline-color", "outline-style", "outline-width" ];
const SH_COLUMN_RULE: [3][]const u8 = [ "column-rule-width", "column-rule-style", "column-rule-color" ];
const SH_ROW_RULE: [3][]const u8 = [ "row-rule-width", "row-rule-style", "row-rule-color" ];
const SH_RULE: [3][]const u8 = [ "rule-width", "rule-style", "rule-color" ];
const SH_COLUMNS: [4][]const u8 = [ "column-width", "column-count", "column-height", "column-wrap" ];
const SH_OVERFLOW: [2][]const u8 = [ "overflow-x", "overflow-y" ];
const SH_GAP: [2][]const u8 = [ "row-gap", "column-gap" ];
const SH_CONTAIN_INTRINSIC_SIZE: [2][]const u8 = [ "contain-intrinsic-width", "contain-intrinsic-height" ];
const SH_CONTAINER: [2][]const u8 = [ "container-name", "container-type" ];
const SH_SCROLL_MARGIN: [4][]const u8 = [ "scroll-margin-top", "scroll-margin-right", "scroll-margin-bottom", "scroll-margin-left" ];
const SH_SCROLL_MARGIN_BLOCK: [2][]const u8 = [ "scroll-margin-block-start", "scroll-margin-block-end" ];
const SH_SCROLL_MARGIN_INLINE: [2][]const u8 = [ "scroll-margin-inline-start", "scroll-margin-inline-end" ];
const SH_SCROLL_PADDING: [4][]const u8 = [ "scroll-padding-top", "scroll-padding-right", "scroll-padding-bottom", "scroll-padding-left" ];
const SH_SCROLL_PADDING_BLOCK: [2][]const u8 = [ "scroll-padding-block-start", "scroll-padding-block-end" ];
const SH_SCROLL_PADDING_INLINE: [2][]const u8 = [ "scroll-padding-inline-start", "scroll-padding-inline-end" ];
const SH_INSET: [4][]const u8 = [ "top", "right", "bottom", "left" ];
const SH_MARGIN: [4][]const u8 = [ "margin-top", "margin-right", "margin-bottom", "margin-left" ];
const SH_PADDING: [4][]const u8 = [ "padding-top", "padding-right", "padding-bottom", "padding-left" ];
const SH_INSET_BLOCK: [2][]const u8 = [ "inset-block-start", "inset-block-end" ];
const SH_INSET_INLINE: [2][]const u8 = [ "inset-inline-start", "inset-inline-end" ];
const SH_MARGIN_BLOCK: [2][]const u8 = [ "margin-block-start", "margin-block-end" ];
const SH_MARGIN_INLINE: [2][]const u8 = [ "margin-inline-start", "margin-inline-end" ];
const SH_PADDING_BLOCK: [2][]const u8 = [ "padding-block-start", "padding-block-end" ];
const SH_PADDING_INLINE: [2][]const u8 = [ "padding-inline-start", "padding-inline-end" ];
const SH_BORDER_BLOCK_WIDTH: [2][]const u8 = [ "border-block-start-width", "border-block-end-width" ];
const SH_BORDER_BLOCK_STYLE: [2][]const u8 = [ "border-block-start-style", "border-block-end-style" ];
const SH_BORDER_BLOCK_COLOR: [2][]const u8 = [ "border-block-start-color", "border-block-end-color" ];
const SH_BORDER_INLINE_WIDTH: [2][]const u8 = [ "border-inline-start-width", "border-inline-end-width" ];
const SH_BORDER_INLINE_STYLE: [2][]const u8 = [ "border-inline-start-style", "border-inline-end-style" ];
const SH_BORDER_INLINE_COLOR: [2][]const u8 = [ "border-inline-start-color", "border-inline-end-color" ];
const SH_BORDER_BLOCK_START: [3][]const u8 = [ "border-block-start-width", "border-block-start-style", "border-block-start-color" ];
const SH_BORDER_BLOCK_END: [3][]const u8 = [ "border-block-end-width", "border-block-end-style", "border-block-end-color" ];
const SH_BORDER_INLINE_START: [3][]const u8 = [ "border-inline-start-width", "border-inline-start-style", "border-inline-start-color" ];
const SH_BORDER_INLINE_END: [3][]const u8 = [ "border-inline-end-width", "border-inline-end-style", "border-inline-end-color" ];
const SH_BORDER_BLOCK: [6][]const u8 = [ "border-block-start-width", "border-block-start-style", "border-block-start-color", "border-block-end-width", "border-block-end-style", "border-block-end-color" ];
const SH_BORDER_INLINE: [6][]const u8 = [ "border-inline-start-width", "border-inline-start-style", "border-inline-start-color", "border-inline-end-width", "border-inline-end-style", "border-inline-end-color" ];
const SH_GRID_ROW: [2][]const u8 = [ "grid-row-start", "grid-row-end" ];
const SH_GRID_COLUMN: [2][]const u8 = [ "grid-column-start", "grid-column-end" ];
const SH_GRID_AREA: [4][]const u8 = [ "grid-row-start", "grid-column-start", "grid-row-end", "grid-column-end" ];
const SH_GRID_TEMPLATE: [3][]const u8 = [ "grid-template-rows", "grid-template-columns", "grid-template-areas" ];
const SH_GRID_LANES: [4][]const u8 = [ "grid-template-rows", "grid-template-columns", "grid-template-areas", "grid-lanes-direction" ];
const SH_GRID: [6][]const u8 = [ "grid-template-rows", "grid-template-columns", "grid-template-areas", "grid-auto-flow", "grid-auto-rows", "grid-auto-columns" ];
const SH_OVERSCROLL_BEHAVIOR: [2][]const u8 = [ "overscroll-behavior-x", "overscroll-behavior-y" ];
const SH_FONT_VARIANT: [7][]const u8 = [
    "font-variant-ligatures", "font-variant-caps", "font-variant-alternates",
    "font-variant-numeric", "font-variant-east-asian", "font-variant-position", "font-variant-emoji",
];
const SH_FONT: [13][]const u8 = [
    "font-style", "font-variant-caps", "font-weight", "font-stretch", "font-size", "line-height", "font-family",
    "font-variant-ligatures", "font-variant-alternates", "font-variant-numeric",
    "font-variant-east-asian", "font-variant-position", "font-variant-emoji",
];
const SH_BACKGROUND: [8][]const u8 = [
    "background-image", "background-position", "background-size", "background-repeat",
    "background-attachment", "background-origin", "background-clip", "background-color",
];
const SH_MASK: [13][]const u8 = [
    "mask-image", "mask-position", "mask-size", "mask-repeat", "mask-origin", "mask-clip",
    "mask-composite", "mask-mode", "mask-border-source", "mask-border-slice",
    "mask-border-width", "mask-border-outset", "mask-border-repeat",
];

fn getShorthandLonghands(key: []const u8): ([]const []const u8)? {
    if (std.mem.eql(u8, key, "border-radius")) return SH_BORDER_RADIUS[0..];
    if (std.mem.eql(u8, key, "border-top-radius") || std.mem.eql(u8, key, "border-block-start-radius")) return SH_BORDER_TOP_RADIUS[0..];
    if (std.mem.eql(u8, key, "border-bottom-radius") || std.mem.eql(u8, key, "border-block-end-radius")) return SH_BORDER_BOTTOM_RADIUS[0..];
    if (std.mem.eql(u8, key, "border-left-radius") || std.mem.eql(u8, key, "border-inline-start-radius")) return SH_BORDER_LEFT_RADIUS[0..];
    if (std.mem.eql(u8, key, "border-right-radius") || std.mem.eql(u8, key, "border-inline-end-radius")) return SH_BORDER_RIGHT_RADIUS[0..];
    if (std.mem.eql(u8, key, "border-color")) return SH_BORDER_COLOR[0..];
    if (std.mem.eql(u8, key, "border-style")) return SH_BORDER_STYLE[0..];
    if (std.mem.eql(u8, key, "border-width")) return SH_BORDER_WIDTH[0..];
    if (std.mem.eql(u8, key, "border")) return SH_BORDER[0..];
    if (std.mem.eql(u8, key, "border-top")) return SH_BORDER_TOP[0..];
    if (std.mem.eql(u8, key, "border-right")) return SH_BORDER_RIGHT[0..];
    if (std.mem.eql(u8, key, "border-bottom")) return SH_BORDER_BOTTOM[0..];
    if (std.mem.eql(u8, key, "border-left")) return SH_BORDER_LEFT[0..];
    if (std.mem.eql(u8, key, "offset")) return SH_OFFSET[0..];
    if (std.mem.eql(u8, key, "position-try")) return SH_POSITION_TRY[0..];
    if (std.mem.eql(u8, key, "border-image")) return SH_BORDER_IMAGE[0..];
    if (std.mem.eql(u8, key, "text-decoration")) return SH_TEXT_DECORATION[0..];
    if (std.mem.eql(u8, key, "list-style")) return SH_LIST_STYLE[0..];
    if (std.mem.eql(u8, key, "place-content")) return SH_PLACE_CONTENT[0..];
    if (std.mem.eql(u8, key, "place-items")) return SH_PLACE_ITEMS[0..];
    if (std.mem.eql(u8, key, "place-self")) return SH_PLACE_SELF[0..];
    if (std.mem.eql(u8, key, "flex-flow")) return SH_FLEX_FLOW[0..];
    if (std.mem.eql(u8, key, "flex")) return SH_FLEX[0..];
    if (std.mem.eql(u8, key, "text-emphasis")) return SH_TEXT_EMPHASIS[0..];
    if (std.mem.eql(u8, key, "text-wrap")) return SH_TEXT_WRAP[0..];
    if (std.mem.eql(u8, key, "white-space")) return SH_WHITE_SPACE[0..];
    if (std.mem.eql(u8, key, "text-spacing")) return SH_TEXT_SPACING[0..];
    if (std.mem.eql(u8, key, "animation")) return SH_ANIMATION[0..];
    if (std.mem.eql(u8, key, "animation-range")) return SH_ANIMATION_RANGE[0..];
    if (std.mem.eql(u8, key, "transition")) return SH_TRANSITION[0..];
    if (std.mem.eql(u8, key, "outline")) return SH_OUTLINE[0..];
    if (std.mem.eql(u8, key, "column-rule")) return SH_COLUMN_RULE[0..];
    if (std.mem.eql(u8, key, "row-rule")) return SH_ROW_RULE[0..];
    if (std.mem.eql(u8, key, "rule")) return SH_RULE[0..];
    if (std.mem.eql(u8, key, "columns")) return SH_COLUMNS[0..];
    if (std.mem.eql(u8, key, "overflow")) return SH_OVERFLOW[0..];
    if (std.mem.eql(u8, key, "gap") || std.mem.eql(u8, key, "grid-gap")) return SH_GAP[0..];
    if (std.mem.eql(u8, key, "contain-intrinsic-size")) return SH_CONTAIN_INTRINSIC_SIZE[0..];
    if (std.mem.eql(u8, key, "container")) return SH_CONTAINER[0..];
    if (std.mem.eql(u8, key, "scroll-margin")) return SH_SCROLL_MARGIN[0..];
    if (std.mem.eql(u8, key, "scroll-margin-block")) return SH_SCROLL_MARGIN_BLOCK[0..];
    if (std.mem.eql(u8, key, "scroll-margin-inline")) return SH_SCROLL_MARGIN_INLINE[0..];
    if (std.mem.eql(u8, key, "scroll-padding")) return SH_SCROLL_PADDING[0..];
    if (std.mem.eql(u8, key, "scroll-padding-block")) return SH_SCROLL_PADDING_BLOCK[0..];
    if (std.mem.eql(u8, key, "scroll-padding-inline")) return SH_SCROLL_PADDING_INLINE[0..];
    if (std.mem.eql(u8, key, "inset")) return SH_INSET[0..];
    if (std.mem.eql(u8, key, "margin")) return SH_MARGIN[0..];
    if (std.mem.eql(u8, key, "padding")) return SH_PADDING[0..];
    if (std.mem.eql(u8, key, "inset-block")) return SH_INSET_BLOCK[0..];
    if (std.mem.eql(u8, key, "inset-inline")) return SH_INSET_INLINE[0..];
    if (std.mem.eql(u8, key, "margin-block")) return SH_MARGIN_BLOCK[0..];
    if (std.mem.eql(u8, key, "margin-inline")) return SH_MARGIN_INLINE[0..];
    if (std.mem.eql(u8, key, "padding-block")) return SH_PADDING_BLOCK[0..];
    if (std.mem.eql(u8, key, "padding-inline")) return SH_PADDING_INLINE[0..];
    if (std.mem.eql(u8, key, "border-block-width")) return SH_BORDER_BLOCK_WIDTH[0..];
    if (std.mem.eql(u8, key, "border-block-style")) return SH_BORDER_BLOCK_STYLE[0..];
    if (std.mem.eql(u8, key, "border-block-color")) return SH_BORDER_BLOCK_COLOR[0..];
    if (std.mem.eql(u8, key, "border-inline-width")) return SH_BORDER_INLINE_WIDTH[0..];
    if (std.mem.eql(u8, key, "border-inline-style")) return SH_BORDER_INLINE_STYLE[0..];
    if (std.mem.eql(u8, key, "border-inline-color")) return SH_BORDER_INLINE_COLOR[0..];
    if (std.mem.eql(u8, key, "border-block-start")) return SH_BORDER_BLOCK_START[0..];
    if (std.mem.eql(u8, key, "border-block-end")) return SH_BORDER_BLOCK_END[0..];
    if (std.mem.eql(u8, key, "border-inline-start")) return SH_BORDER_INLINE_START[0..];
    if (std.mem.eql(u8, key, "border-inline-end")) return SH_BORDER_INLINE_END[0..];
    if (std.mem.eql(u8, key, "border-block")) return SH_BORDER_BLOCK[0..];
    if (std.mem.eql(u8, key, "border-inline")) return SH_BORDER_INLINE[0..];
    if (std.mem.eql(u8, key, "grid-row")) return SH_GRID_ROW[0..];
    if (std.mem.eql(u8, key, "grid-column")) return SH_GRID_COLUMN[0..];
    if (std.mem.eql(u8, key, "grid-area")) return SH_GRID_AREA[0..];
    if (std.mem.eql(u8, key, "grid-template")) return SH_GRID_TEMPLATE[0..];
    if (std.mem.eql(u8, key, "grid-lanes")) return SH_GRID_LANES[0..];
    if (std.mem.eql(u8, key, "grid")) return SH_GRID[0..];
    if (std.mem.eql(u8, key, "overscroll-behavior")) return SH_OVERSCROLL_BEHAVIOR[0..];
    if (std.mem.eql(u8, key, "font-variant")) return SH_FONT_VARIANT[0..];
    if (std.mem.eql(u8, key, "font")) return SH_FONT[0..];
    if (std.mem.eql(u8, key, "background")) return SH_BACKGROUND[0..];
    if (std.mem.eql(u8, key, "mask")) return SH_MASK[0..];
    return null;
}

const ALL_EXPAND_LONGHANDS: [445][]const u8 = [
    "accent-color", "align-content", "align-items", "align-self", "alignment-baseline", "anchor-scope",
    "animation-composition", "animation-delay", "animation-direction", "anchor-name", "animation-duration",
    "animation-fill-mode", "animation-iteration-count", "animation-name", "animation-play-state",
    "animation-range-end", "animation-range-start", "animation-timeline", "animation-timing-function",
    "appearance", "aspect-ratio", "backdrop-filter", "backface-visibility", "background-attachment",
    "background-blend-mode", "background-clip", "background-color", "background-image", "background-origin",
    "background-position", "background-position-x", "background-position-y", "background-repeat", "background-size",
    "base-palette", "baseline-shift", "block-ellipsis", "block-size", "bookmark-level", "bookmark-state",
    "border-block-end-color", "border-block-end-style", "border-block-end-width",
    "border-block-start-color", "border-block-start-style", "border-block-start-width",
    "border-bottom-color", "border-bottom-left-radius", "border-bottom-right-radius", "border-bottom-style", "border-bottom-width",
    "border-clip", "border-collapse", "border-end-end-radius", "border-end-start-radius",
    "border-image-outset", "border-image-repeat", "border-image-slice", "border-image-source", "border-image-width",
    "border-inline-end-color", "border-inline-end-style", "border-inline-end-width",
    "border-inline-start-color", "border-inline-start-style", "border-inline-start-width",
    "border-left-color", "border-left-style", "border-left-width",
    "border-right-color", "border-right-style", "border-right-width",
    "border-shape", "border-spacing", "border-start-end-radius", "border-start-start-radius",
    "border-top-color", "border-top-left-radius", "border-top-right-radius", "border-top-style", "border-top-width",
    "bottom", "box-decoration-break", "box-shadow", "box-shadow-blur", "box-shadow-color", "box-shadow-offset",
    "box-shadow-position", "box-shadow-spread", "box-sizing", "break-after", "break-before", "break-inside",
    "caption-side", "caret-color", "caret-shape", "dynamic-range-limit", "math-depth", "math-style",
    "clear", "clip", "clip-path", "clip-rule", "color", "color-adjust", "color-interpolation-filters", "color-scheme",
    "column-count", "column-fill", "column-gap", "column-height", "column-rule-color", "column-rule-style", "column-rule-width",
    "column-span", "column-width", "column-wrap", "contain", "contain-intrinsic-block-size", "contain-intrinsic-height",
    "contain-intrinsic-inline-size", "contain-intrinsic-width", "container-name", "container-type", "content",
    "content-visibility", "continue", "counter-increment", "counter-reset", "counter-set", "cursor", "display",
    "dominant-baseline", "empty-cells", "field-sizing", "filter", "flex-basis", "flex-direction", "flood-color", "flood-opacity",
    "flex-grow", "flex-shrink", "flex-wrap", "float", "flow-tolerance", "font-family", "font-feature-settings",
    "font-kerning", "font-language-override", "font-optical-sizing", "font-palette", "font-size", "font-size-adjust",
    "font-stretch", "font-style", "font-synthesis", "font-synthesis-position", "font-synthesis-small-caps",
    "font-synthesis-style", "font-synthesis-weight", "font-variant-alternates", "font-variant-caps",
    "font-variant-east-asian", "font-variant-emoji", "font-variant-ligatures", "font-variant-numeric",
    "font-variant-position", "font-variation-settings", "font-weight", "font-width", "font-display", "forced-color-adjust", "print-color-adjust",
    "grid-auto-columns", "grid-auto-flow", "grid-auto-rows", "grid-column-end", "grid-column-start",
    "grid-row-end", "grid-row-start", "grid-lanes-direction", "grid-lanes-pack", "grid-template-areas",
    "grid-template-columns", "grid-template-rows", "hanging-punctuation", "height", "hyphenate-character",
    "hyphenate-limit-chars", "hyphens", "image-orientation", "image-rendering", "image-resolution", "initial-letter",
    "inline-size", "inset-block-end", "inset-block-start", "inset-inline-end", "inset-inline-start", "interactivity", "interpolate-size",
    "isolation", "justify-content", "justify-items", "justify-self", "left", "letter-spacing", "lighting-color",
    "line-break", "line-clamp", "line-height", "list-style-image", "list-style-position", "list-style-type",
    "margin-block-end", "margin-block-start", "margin-bottom", "margin-inline-end", "margin-inline-start",
    "margin-left", "margin-right", "margin-top", "margin-trim", "mask-border-mode", "mask-border-outset",
    "mask-border-repeat", "mask-border-slice", "mask-border-source", "mask-border-width", "mask-clip",
    "mask-composite", "mask-image", "mask-mode", "mask-origin", "mask-position", "mask-repeat", "mask-size",
    "mask-type", "max-lines", "nav-down", "nav-left", "nav-right", "nav-up", "max-block-size", "max-height",
    "max-inline-size", "max-width", "min-block-size", "min-height", "min-inline-size", "min-width", "mix-blend-mode",
    "object-fit", "object-view-box", "object-position", "offset-anchor", "offset-distance", "offset-path",
    "offset-position", "offset-rotate", "opacity", "order", "orphans", "outline-color", "outline-offset",
    "outline-style", "outline-width", "overflow-anchor", "overflow-block", "overflow-clip-margin", "overflow-inline",
    "overflow-wrap", "overflow-x", "overflow-y", "overlay", "overscroll-behavior-block", "overscroll-behavior-inline",
    "overscroll-behavior-x", "overscroll-behavior-y", "override-colors", "padding-block-end", "padding-block-start",
    "padding-bottom", "padding-inline-end", "padding-inline-start", "padding-left", "padding-right", "padding-top",
    "page", "page-break-after", "page-break-before", "page-break-inside", "paint-order", "perspective",
    "perspective-origin", "pointer-events", "position", "position-anchor", "position-try-fallbacks", "position-try-order",
    "position-visibility", "quotes", "reading-flow", "reading-order", "resize", "right", "rotate", "row-gap",
    "row-rule-color", "row-rule-style", "row-rule-width", "ruby-align", "ruby-merge", "ruby-overhang", "ruby-position",
    "rule-color", "rule-style", "rule-width", "scale", "scroll-behavior", "scroll-margin-block-end",
    "scroll-margin-block-start", "scroll-margin-bottom", "scroll-margin-inline-end", "scroll-margin-inline-start",
    "scroll-margin-left", "scroll-margin-right", "scroll-margin-top", "scroll-padding-block-end",
    "scroll-padding-block-start", "scroll-padding-bottom", "scroll-padding-inline-end", "scroll-padding-inline-start",
    "scroll-padding-left", "scroll-padding-right", "scroll-initial-target", "scroll-axis-lock", "scroll-marker-group",
    "scroll-target-group", "scroll-padding-top", "scroll-snap-align", "scroll-snap-stop", "scroll-snap-type",
    "scrollbar-color", "scrollbar-gutter", "scrollbar-width", "shape-image-threshold", "shape-margin", "shape-outside",
    "size", "tab-size", "table-layout", "text-align", "text-align-all", "text-align-last", "text-autospace",
    "text-combine-upright", "text-box-edge", "text-decoration-color", "text-decoration-inset", "text-decoration-line",
    "text-decoration-skip-ink", "text-decoration-skip-spaces", "text-decoration-style", "text-decoration-thickness",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-fit", "text-group-align",
    "text-indent", "text-justify", "text-orientation", "text-overflow", "text-rendering", "text-shadow",
    "text-spacing-trim", "text-transform", "text-underline-offset", "text-underline-position", "text-wrap-mode",
    "text-wrap-style", "top", "touch-action", "transform", "transform-box", "transform-origin", "transform-style",
    "transition-behavior", "transition-delay", "transition-duration", "transition-property", "transition-timing-function",
    "translate", "unicode-range", "user-select", "vertical-align", "view-transition-class", "view-transition-group",
    "view-transition-name", "visibility", "white-space-collapse", "widows", "width", "will-change", "word-break",
    "word-space-transform", "word-spacing", "writing-mode", "z-index", "zoom", "text-size-adjust", "text-box-trim",
    "cx", "cy", "x", "y", "r", "rx", "ry", "d", "fill", "fill-opacity", "fill-rule", "stroke", "stroke-dasharray",
    "stroke-dashoffset", "stroke-linecap", "stroke-linejoin", "stroke-miterlimit", "stroke-opacity", "stroke-width",
    "color-interpolation", "glyph-orientation-vertical", "kerning", "marker", "marker-start", "marker-mid", "marker-end", "shape-rendering", "stop-color",
    "stop-opacity", "text-anchor", "vector-effect", "position-area",
];

fn addKvPair(alloc: std.mem.Allocator, lst: *std.ArrayListUnmanaged([2][]const u8), k: []const u8, v: []const u8) {
    const pair: [2][]const u8 = [k, v];
    lst.append(alloc, pair) catch {};
}

fn isBorderImageRepKw(t: []const u8): bool {
    return eqlIgnoreCase(t, "stretch") || eqlIgnoreCase(t, "repeat") || eqlIgnoreCase(t, "round") || eqlIgnoreCase(t, "space");
}

fn exp4Radius(alloc: std.mem.Allocator, str: []const u8): ([4][]const u8)? {
    const p = splitCssTokens(alloc, str);
    if (p.len < 1 || p.len > 4) return null;
    const tl = p[0];
    const tr = if (p.len >= 2) p[1] else tl;
    const br = if (p.len >= 3) p[2] else tl;
    const bl = if (p.len >= 4) p[3] else tr;
    const r: [4][]const u8 = [tl, tr, br, bl];
    return r;
}

fn exp2Radius(alloc: std.mem.Allocator, str: []const u8): ([2][]const u8)? {
    const p = splitCssTokens(alloc, trimCss(str));
    if (p.len == 1) {
        const r: [2][]const u8 = [p[0], p[0]];
        return r;
    }
    if (p.len == 2) {
        const r: [2][]const u8 = [p[0], p[1]];
        return r;
    }
    return null;
}

fn isAnimRangeName(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "cover") || std.mem.eql(u8, tl, "contain") || std.mem.eql(u8, tl, "entry") ||
        std.mem.eql(u8, tl, "exit") || std.mem.eql(u8, tl, "entry-crossing") || std.mem.eql(u8, tl, "exit-crossing");
}

fn takeAnimRangeTok(alloc: std.mem.Allocator, tks: []const []const u8, p_idx: *usize): ([]const u8)? {
    if (p_idx.* >= tks.len) return null;
    const t0_idx = p_idx.*;
    p_idx.* += 1;
    if (isAnimRangeName(toLowerAlloc(alloc, tks[t0_idx]))) {
        if (p_idx.* < tks.len && !isAnimRangeName(toLowerAlloc(alloc, tks[p_idx.*])) && !eqlIgnoreCase(tks[p_idx.*], "normal")) {
            const t2_idx = p_idx.*;
            p_idx.* += 1;
            return std.fmt.allocPrint(alloc, "{s} {s}", .{ tks[t0_idx], tks[t2_idx] }) catch tks[t0_idx];
        }
    }
    return tks[t0_idx];
}

// ============================================================================
// expandCssShorthand (lines 8644-9505)
// ============================================================================

fn expandCssShorthand(nctx: NormCtx, key: []const u8, norm_v: []const u8, list: *std.ArrayListUnmanaged([2][]const u8)): bool {
    if (hasWordPrefixCI(norm_v, "var(")) return false;
    if (isCssWideKeyword(norm_v)) {
        const kw = toLowerAlloc(nctx.alloc, norm_v);
        if (std.mem.eql(u8, key, "all")) {
            for (p of ALL_EXPAND_LONGHANDS) addKvPair(nctx.alloc, list, p, kw);
            return true;
        }
        if (lhs := getShorthandLonghands(key)) {
            for (lh of lhs) addKvPair(nctx.alloc, list, lh, kw);
            return true;
        }
        return false;
    }

    if (std.mem.eql(u8, key, "overscroll-behavior")) {
        const t_low = toLowerAlloc(nctx.alloc, norm_v);
        const t = splitCssTokens(nctx.alloc, t_low);
        if (t.len == 1) {
            addKvPair(nctx.alloc, list, "overscroll-behavior-x", t[0]);
            addKvPair(nctx.alloc, list, "overscroll-behavior-y", t[0]);
            return true;
        }
        if (t.len == 2) {
            addKvPair(nctx.alloc, list, "overscroll-behavior-x", t[0]);
            addKvPair(nctx.alloc, list, "overscroll-behavior-y", t[1]);
            return true;
        }
        return false;
    }
    if (std.mem.eql(u8, key, "grid-template")) {
        const p = parseGridTemplateShorthand(nctx, norm_v) ?? return false;
        addKvPair(nctx.alloc, list, "grid-template-rows", p.rows);
        addKvPair(nctx.alloc, list, "grid-template-columns", p.columns);
        addKvPair(nctx.alloc, list, "grid-template-areas", p.areas);
        return true;
    }
    if (std.mem.eql(u8, key, "grid-lanes")) {
        const p = parseGridLanesShorthand(nctx, norm_v) ?? return false;
        addKvPair(nctx.alloc, list, "grid-template-rows", p.rows);
        addKvPair(nctx.alloc, list, "grid-template-columns", p.columns);
        addKvPair(nctx.alloc, list, "grid-template-areas", p.areas);
        addKvPair(nctx.alloc, list, "grid-lanes-direction", p.direction);
        return true;
    }
    if (std.mem.eql(u8, key, "grid")) {
        const p = parseGridShorthand(nctx, norm_v) ?? return false;
        addKvPair(nctx.alloc, list, "grid-template-rows", p.rows);
        addKvPair(nctx.alloc, list, "grid-template-columns", p.columns);
        addKvPair(nctx.alloc, list, "grid-template-areas", p.areas);
        addKvPair(nctx.alloc, list, "grid-auto-flow", p.auto_flow);
        addKvPair(nctx.alloc, list, "grid-auto-rows", p.auto_rows);
        addKvPair(nctx.alloc, list, "grid-auto-columns", p.auto_columns);
        return true;
    }
    if (std.mem.eql(u8, key, "position-try")) {
        const toks = splitCssTokens(nctx.alloc, norm_v);
        if (toks.len == 0) return false;
        const t0l = toLowerAlloc(nctx.alloc, toks[0]);
        let order: []const u8 = "normal";
        let rest = norm_v;
        if (std.mem.eql(u8, t0l, "normal") || std.mem.eql(u8, t0l, "most-width") || std.mem.eql(u8, t0l, "most-height") || std.mem.eql(u8, t0l, "most-block-size") || std.mem.eql(u8, t0l, "most-inline-size")) {
            order = t0l;
            rest = trimCss(norm_v[toks[0].len..]);
        }
        const fb = normalizePositionTryFallbacks(nctx.alloc, rest) ?? return false;
        addKvPair(nctx.alloc, list, "position-try-order", order);
        addKvPair(nctx.alloc, list, "position-try-fallbacks", fb);
        return true;
    }
    if (std.mem.eql(u8, key, "border-image")) {
        const slashes_raw = splitTopLevelSlash(nctx.alloc, norm_v);
        if (slashes_raw.len > 3) return false;
        let slashes = nctx.alloc.alloc([]const u8, slashes_raw.len) catch return false;
        std.mem.copyForwards([]const u8, slashes, slashes_raw);
        const last_toks = splitCssTokens(nctx.alloc, slashes[slashes.len - 1]);
        let last_end = last_toks.len;
        let rep_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        while (last_end > 0 && isBorderImageRepKw(last_toks[last_end - 1])) {
            last_end -= 1;
            rep_toks.insert(nctx.alloc, 0, toLowerAlloc(nctx.alloc, last_toks[last_end])) catch {};
        }
        if (rep_toks.items.len > 2) return false;
        slashes[slashes.len - 1] = joinSlices(nctx.alloc, last_toks[0..last_end], " ");
        if (slashes.len >= 2 && slashes[0].len == 0) return false;
        if (slashes.len == 2 && slashes[1].len == 0) return false;
        if (slashes.len == 3 && slashes[2].len == 0) return false;

        const seg0 = splitCssTokens(nctx.alloc, slashes[0]);
        let src_val: []const u8 = "none";
        let has_src = false;
        let slice_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        let si: usize = 0;
        while (si < seg0.len) : (si += 1) {
            const t = seg0[si];
            if (!has_src && (eqlIgnoreCase(t, "none") || isImgFuncPrefix(t) || startsWithIgnoreCase(t, "-webkit-linear-gradient(") || startsWithIgnoreCase(t, "-webkit-radial-gradient("))) {
                src_val = t;
                has_src = true;
            } else if (slashes.len == 1 && rep_toks.items.len == 0 && slice_toks.items.len == 0 && isBorderImageRepKw(t)) {
                rep_toks.append(nctx.alloc, toLowerAlloc(nctx.alloc, t)) catch {};
                while (si + 1 < seg0.len && rep_toks.items.len < 2 && isBorderImageRepKw(seg0[si + 1])) {
                    si += 1;
                    rep_toks.append(nctx.alloc, toLowerAlloc(nctx.alloc, seg0[si])) catch {};
                }
            } else {
                slice_toks.append(nctx.alloc, t) catch {};
            }
        }
        if (!callIsValidCssValue(nctx, "border-image-source", src_val)) return false;
        const slice_raw = if (slice_toks.items.len > 0) joinSlices(nctx.alloc, slice_toks.items, " ") else "100%";
        if (!callIsValidCssValue(nctx, "border-image-slice", slice_raw)) return false;
        const slice_val = normalizeCssSpecifiedValue(nctx, "border-image-slice", slice_raw);
        const width_raw = if (slashes.len >= 2 && slashes[1].len > 0) slashes[1] else "1";
        if (!callIsValidCssValue(nctx, "border-image-width", width_raw)) return false;
        const width_val = normalizeCssSpecifiedValue(nctx, "border-image-width", width_raw);
        const outset_raw = if (slashes.len == 3 && slashes[2].len > 0) slashes[2] else "0";
        if (!callIsValidCssValue(nctx, "border-image-outset", outset_raw)) return false;
        const outset_val = normalizeCssSpecifiedValue(nctx, "border-image-outset", outset_raw);
        const rep_raw = if (rep_toks.items.len > 0) joinSlices(nctx.alloc, rep_toks.items, " ") else "stretch";
        if (!callIsValidCssValue(nctx, "border-image-repeat", rep_raw)) return false;
        const rep_val = normalizeCssSpecifiedValue(nctx, "border-image-repeat", rep_raw);
        addKvPair(nctx.alloc, list, "border-image-source", src_val);
        addKvPair(nctx.alloc, list, "border-image-slice", slice_val);
        addKvPair(nctx.alloc, list, "border-image-width", width_val);
        addKvPair(nctx.alloc, list, "border-image-outset", outset_val);
        addKvPair(nctx.alloc, list, "border-image-repeat", rep_val);
        return true;
    }
    if (std.mem.eql(u8, key, "border-radius")) {
        const si_opt = indexOfChar(norm_v, '/');
        const h = exp4Radius(nctx.alloc, if (si_opt != null) norm_v[0..si_opt.?] else norm_v) ?? return false;
        const v = if (si_opt != null) (exp4Radius(nctx.alloc, norm_v[si_opt.? + 1 ..]) ?? return false) else h;
        let idx: usize = 0;
        while (idx < 4) : (idx += 1) {
            const val = if (std.mem.eql(u8, h[idx], v[idx])) h[idx] else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ h[idx], v[idx] }) catch h[idx]);
            addKvPair(nctx.alloc, list, SH_BORDER_RADIUS[idx], val);
        }
        return true;
    }
    if (std.mem.eql(u8, key, "border-top-radius") || std.mem.eql(u8, key, "border-bottom-radius") ||
        std.mem.eql(u8, key, "border-left-radius") || std.mem.eql(u8, key, "border-right-radius") ||
        std.mem.eql(u8, key, "border-block-start-radius") || std.mem.eql(u8, key, "border-block-end-radius") ||
        std.mem.eql(u8, key, "border-inline-start-radius") || std.mem.eql(u8, key, "border-inline-end-radius")) {
        const corners = getShorthandLonghands(key) ?? return false;
        const si_opt = indexOfChar(norm_v, '/');
        const h = exp2Radius(nctx.alloc, if (si_opt != null) norm_v[0..si_opt.?] else norm_v) ?? return false;
        const v = if (si_opt != null) (exp2Radius(nctx.alloc, norm_v[si_opt.? + 1 ..]) ?? return false) else h;
        let idx: usize = 0;
        while (idx < 2) : (idx += 1) {
            const val = if (std.mem.eql(u8, h[idx], v[idx])) h[idx] else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ h[idx], v[idx] }) catch h[idx]);
            addKvPair(nctx.alloc, list, corners[idx], val);
        }
        return true;
    }
    if (std.mem.eql(u8, key, "border-color") || std.mem.eql(u8, key, "border-style") || std.mem.eql(u8, key, "border-width")) {
        const p = splitCssTokens(nctx.alloc, norm_v);
        if (p.len < 1 || p.len > 4) return false;
        const suffix = key["border-".len..];
        const t = p[0];
        const r = if (p.len >= 2) p[1] else t;
        const b = if (p.len >= 3) p[2] else t;
        const l = if (p.len >= 4) p[3] else r;
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "border-top-{s}", .{ suffix }) catch "", t);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "border-right-{s}", .{ suffix }) catch "", r);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "border-bottom-{s}", .{ suffix }) catch "", b);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "border-left-{s}", .{ suffix }) catch "", l);
        return true;
    }
    if (std.mem.eql(u8, key, "text-decoration")) {
        const parts = splitCssTokens(nctx.alloc, norm_v);
        let lines: std.ArrayListUnmanaged([]const u8) = .empty;
        let st: []const u8 = "solid";
        let th: []const u8 = "auto";
        let col: []const u8 = "currentcolor";
        for (t of parts) {
            const tl = toLowerAlloc(nctx.alloc, t);
            if (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "spelling-error") || std.mem.eql(u8, tl, "grammar-error") ||
                std.mem.eql(u8, tl, "underline") || std.mem.eql(u8, tl, "overline") || std.mem.eql(u8, tl, "line-through") || std.mem.eql(u8, tl, "blink")) {
                lines.append(nctx.alloc, tl) catch {};
            } else if (std.mem.eql(u8, tl, "solid") || std.mem.eql(u8, tl, "double") || std.mem.eql(u8, tl, "dotted") || std.mem.eql(u8, tl, "dashed") || std.mem.eql(u8, tl, "wavy")) {
                st = tl;
            } else if (std.mem.eql(u8, tl, "from-font") || startsWithNumOrDot(tl) || isCalcMinMaxClampPrefix(tl)) {
                th = tl;
            } else {
                col = t;
            }
        }
        addKvPair(nctx.alloc, list, "text-decoration-line", if (lines.items.len > 0) joinSlices(nctx.alloc, lines.items, " ") else "none");
        addKvPair(nctx.alloc, list, "text-decoration-style", st);
        addKvPair(nctx.alloc, list, "text-decoration-thickness", th);
        addKvPair(nctx.alloc, list, "text-decoration-color", col);
        return true;
    }
    if (std.mem.eql(u8, key, "list-style")) {
        const parts = splitCssTokens(nctx.alloc, norm_v);
        let pos: []const u8 = "outside";
        let img: []const u8 = "none";
        let typ: []const u8 = "disc";
        let none_cnt: i32 = 0;
        let has_pos = false;
        let has_type = false;
        for (t of parts) {
            const tl = toLowerAlloc(nctx.alloc, t);
            if ((std.mem.eql(u8, tl, "inside") || std.mem.eql(u8, tl, "outside")) && !has_pos) {
                pos = tl;
                has_pos = true;
            } else if (std.mem.eql(u8, tl, "none")) {
                none_cnt += 1;
            } else if (startsWithIgnoreCase(tl, "url(") || startsWithIgnoreCase(tl, "linear-gradient(") || startsWithIgnoreCase(tl, "radial-gradient(") || startsWithIgnoreCase(tl, "conic-gradient(") || startsWithIgnoreCase(tl, "repeating-linear-gradient(") || startsWithIgnoreCase(tl, "repeating-radial-gradient(") || startsWithIgnoreCase(tl, "repeating-conic-gradient(") || startsWithIgnoreCase(tl, "image-set(")) {
                img = normalizeCssSpecifiedValue(nctx, "list-style-image", t);
            } else {
                typ = normalizeCssSpecifiedValue(nctx, "list-style-type", t);
                has_type = true;
            }
        }
        if (none_cnt >= 2) { img = "none"; typ = "none"; }
        else if (none_cnt == 1 && !has_type) typ = "none";
        addKvPair(nctx.alloc, list, "list-style-position", pos);
        addKvPair(nctx.alloc, list, "list-style-image", img);
        addKvPair(nctx.alloc, list, "list-style-type", typ);
        return true;
    }
    if (std.mem.eql(u8, key, "place-content") || std.mem.eql(u8, key, "place-items") || std.mem.eql(u8, key, "place-self")) {
        const kind = key[6..];
        const a_prop = std.fmt.allocPrint(nctx.alloc, "align-{s}", .{ kind }) catch "";
        const j_prop = std.fmt.allocPrint(nctx.alloc, "justify-{s}", .{ kind }) catch "";
        const p_low = toLowerAlloc(nctx.alloc, norm_v);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1) {
            const j_val = if (std.mem.eql(u8, key, "place-content") && std.mem.eql(u8, p[0], "baseline")) "start" else p[0];
            addKvPair(nctx.alloc, list, a_prop, p[0]);
            addKvPair(nctx.alloc, list, j_prop, j_val);
            return true;
        }
        if (p.len >= 2) {
            const split_at: usize = if (std.mem.eql(u8, p[0], "first") || std.mem.eql(u8, p[0], "last") || std.mem.eql(u8, p[0], "safe") || std.mem.eql(u8, p[0], "unsafe") || std.mem.eql(u8, p[0], "legacy")) 2 else 1;
            if (split_at < p.len) {
                addKvPair(nctx.alloc, list, a_prop, normAlignPart(nctx.alloc, p[0..split_at]));
                addKvPair(nctx.alloc, list, j_prop, normAlignPart(nctx.alloc, p[split_at..]));
                return true;
            }
            const single = normAlignPart(nctx.alloc, p);
            const j_val = if (std.mem.eql(u8, key, "place-content") && (std.mem.eql(u8, single, "baseline") || std.mem.eql(u8, single, "last baseline"))) "start" else single;
            addKvPair(nctx.alloc, list, a_prop, single);
            addKvPair(nctx.alloc, list, j_prop, j_val);
            return true;
        }
        return false;
    }
    if (std.mem.eql(u8, key, "flex-flow")) {
        const p_low = toLowerAlloc(nctx.alloc, norm_v);
        const p = splitCssTokens(nctx.alloc, p_low);
        let dir: []const u8 = "row";
        let wr: []const u8 = "nowrap";
        for (t of p) {
            if (std.mem.eql(u8, t, "row") || std.mem.eql(u8, t, "row-reverse") || std.mem.eql(u8, t, "column") || std.mem.eql(u8, t, "column-reverse")) dir = t
            else if (std.mem.eql(u8, t, "nowrap") || std.mem.eql(u8, t, "wrap") || std.mem.eql(u8, t, "wrap-reverse")) wr = t;
        }
        addKvPair(nctx.alloc, list, "flex-direction", dir);
        addKvPair(nctx.alloc, list, "flex-wrap", wr);
        return true;
    }
    if (std.mem.eql(u8, key, "flex")) {
        if (!callIsValidCssValue(nctx, "flex", norm_v)) return false;
        const p = splitCssTokens(nctx.alloc, norm_v);
        if (p.len == 1 && eqlIgnoreCase(p[0], "none")) {
            addKvPair(nctx.alloc, list, "flex-grow", "0");
            addKvPair(nctx.alloc, list, "flex-shrink", "0");
            addKvPair(nctx.alloc, list, "flex-basis", "auto");
            return true;
        }
        let nums: std.ArrayListUnmanaged([]const u8) = .empty;
        let basis: []const u8 = "0%";
        let has_basis = false;
        for (tk of p) {
            const tl = toLowerAlloc(nctx.alloc, tk);
            if (tl.len > 0 && tl[0] != '-' && !std.mem.eql(u8, tl, "0")) {
                if (nv := parseFullNumber(tl)) {
                    nums.append(nctx.alloc, formatJsNumber(nctx.alloc, nv)) catch {};
                    continue;
                }
            }
            if (std.mem.eql(u8, tl, "0") && nums.items.len < 2 && !has_basis) {
                nums.append(nctx.alloc, "0") catch {};
            } else if (isCalcMinMaxClampPrefix(tl) && nums.items.len < 2 && !hasUnitOutsideUnitlessFuncsNorm(tl)) {
                nums.append(nctx.alloc, tk) catch {};
            } else {
                basis = if (std.mem.eql(u8, tl, "0")) "0px" else tk;
                has_basis = true;
            }
        }
        addKvPair(nctx.alloc, list, "flex-grow", if (nums.items.len >= 1) nums.items[0] else "1");
        addKvPair(nctx.alloc, list, "flex-shrink", if (nums.items.len >= 2) nums.items[1] else "1");
        addKvPair(nctx.alloc, list, "flex-basis", basis);
        return true;
    }
    if (std.mem.eql(u8, key, "text-emphasis")) {
        const p = splitCssTokens(nctx.alloc, norm_v);
        let style_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        let col: []const u8 = "currentcolor";
        for (t of p) {
            const tl = toLowerAlloc(nctx.alloc, t);
            if (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "filled") || std.mem.eql(u8, tl, "open") ||
                std.mem.eql(u8, tl, "dot") || std.mem.eql(u8, tl, "circle") || std.mem.eql(u8, tl, "double-circle") ||
                std.mem.eql(u8, tl, "triangle") || std.mem.eql(u8, tl, "sesame") ||
                (t.len >= 2 && ((t[0] == '"' && t[t.len - 1] == '"') || (t[0] == '\'' && t[t.len - 1] == '\'')))) {
                style_toks.append(nctx.alloc, t) catch {};
            } else {
                col = t;
            }
        }
        const st = if (style_toks.items.len > 0) normalizeCssSpecifiedValue(nctx, "text-emphasis-style", joinSlices(nctx.alloc, style_toks.items, " ")) else "none";
        addKvPair(nctx.alloc, list, "text-emphasis-style", st);
        addKvPair(nctx.alloc, list, "text-emphasis-color", col);
        return true;
    }
    if (std.mem.eql(u8, key, "overflow")) {
        const p_low = toLowerAlloc(nctx.alloc, norm_v);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1) { addKvPair(nctx.alloc, list, "overflow-x", p[0]); addKvPair(nctx.alloc, list, "overflow-y", p[0]); return true; }
        if (p.len == 2) { addKvPair(nctx.alloc, list, "overflow-x", p[0]); addKvPair(nctx.alloc, list, "overflow-y", p[1]); return true; }
        return false;
    }
    if (std.mem.eql(u8, key, "gap") || std.mem.eql(u8, key, "grid-gap")) {
        if (!hasWordPrefixCI(norm_v, "var(") && !hasWordPrefixCI(norm_v, "env(") && !callIsValidCssValue(nctx, key, norm_v)) return false;
        const p = splitCssTokens(nctx.alloc, norm_v);
        if (p.len == 1) { addKvPair(nctx.alloc, list, "row-gap", p[0]); addKvPair(nctx.alloc, list, "column-gap", p[0]); return true; }
        if (p.len == 2) { addKvPair(nctx.alloc, list, "row-gap", p[0]); addKvPair(nctx.alloc, list, "column-gap", p[1]); return true; }
        return false;
    }
    if (std.mem.eql(u8, key, "animation")) {
        const layers = splitTopLevelComma(nctx.alloc, norm_v);
        let durs: std.ArrayListUnmanaged([]const u8) = .empty;
        let tfs: std.ArrayListUnmanaged([]const u8) = .empty;
        let dels: std.ArrayListUnmanaged([]const u8) = .empty;
        let iters: std.ArrayListUnmanaged([]const u8) = .empty;
        let dirs: std.ArrayListUnmanaged([]const u8) = .empty;
        let fills: std.ArrayListUnmanaged([]const u8) = .empty;
        let plays: std.ArrayListUnmanaged([]const u8) = .empty;
        let names: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const p = splitCssTokens(nctx.alloc, layers[li]);
            let du: []const u8 = "auto";
            let tf: []const u8 = "ease";
            let dl: []const u8 = "0s";
            let it: []const u8 = "1";
            let dr: []const u8 = "normal";
            let fl: []const u8 = "none";
            let pl: []const u8 = "running";
            let nm: []const u8 = "none";
            let seen_time: i32 = 0;
            let seen_tf = false;
            let seen_it = false;
            let seen_dr = false;
            let seen_fl = false;
            let seen_pl = false;
            for (t of p) {
                const tl = toLowerAlloc(nctx.alloc, t);
                if (!seen_tf && (std.mem.eql(u8, tl, "linear") || std.mem.eql(u8, tl, "ease") || std.mem.eql(u8, tl, "ease-in") || std.mem.eql(u8, tl, "ease-out") || std.mem.eql(u8, tl, "ease-in-out") || std.mem.eql(u8, tl, "step-start") || std.mem.eql(u8, tl, "step-end") || startsWithIgnoreCase(tl, "cubic-bezier(") || startsWithIgnoreCase(tl, "steps(") || startsWithIgnoreCase(tl, "linear("))) {
                    tf = t; seen_tf = true;
                } else if (seen_time < 2 && (endsWithIgnoreCase(tl, "ms") || endsWithIgnoreCase(tl, "s")) && parseNumberPrefix(tl) != null) {
                    if (seen_time == 0) du = tl else dl = tl;
                    seen_time += 1;
                } else if (!seen_it && (std.mem.eql(u8, tl, "infinite") || (tl[0] != '-' && parseFullNumber(tl) != null))) {
                    it = tl; seen_it = true;
                } else if (!seen_dr && (std.mem.eql(u8, tl, "normal") || std.mem.eql(u8, tl, "reverse") || std.mem.eql(u8, tl, "alternate") || std.mem.eql(u8, tl, "alternate-reverse"))) {
                    dr = tl; seen_dr = true;
                } else if (!seen_fl && (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "forwards") || std.mem.eql(u8, tl, "backwards") || std.mem.eql(u8, tl, "both"))) {
                    fl = tl; seen_fl = true;
                } else if (!seen_pl && (std.mem.eql(u8, tl, "running") || std.mem.eql(u8, tl, "paused"))) {
                    pl = tl; seen_pl = true;
                } else if (std.mem.eql(u8, nm, "none")) {
                    nm = if (std.mem.eql(u8, tl, "none")) "none" else t;
                }
            }
            durs.append(nctx.alloc, du) catch {}; tfs.append(nctx.alloc, tf) catch {}; dels.append(nctx.alloc, dl) catch {};
            iters.append(nctx.alloc, it) catch {}; dirs.append(nctx.alloc, dr) catch {}; fills.append(nctx.alloc, fl) catch {};
            plays.append(nctx.alloc, pl) catch {}; names.append(nctx.alloc, nm) catch {};
        }
        addKvPair(nctx.alloc, list, "animation-duration", joinSlices(nctx.alloc, durs.items, ", "));
        addKvPair(nctx.alloc, list, "animation-timing-function", joinSlices(nctx.alloc, tfs.items, ", "));
        addKvPair(nctx.alloc, list, "animation-delay", joinSlices(nctx.alloc, dels.items, ", "));
        addKvPair(nctx.alloc, list, "animation-iteration-count", joinSlices(nctx.alloc, iters.items, ", "));
        addKvPair(nctx.alloc, list, "animation-direction", joinSlices(nctx.alloc, dirs.items, ", "));
        addKvPair(nctx.alloc, list, "animation-fill-mode", joinSlices(nctx.alloc, fills.items, ", "));
        addKvPair(nctx.alloc, list, "animation-play-state", joinSlices(nctx.alloc, plays.items, ", "));
        addKvPair(nctx.alloc, list, "animation-name", joinSlices(nctx.alloc, names.items, ", "));
        addKvPair(nctx.alloc, list, "animation-timeline", "auto");
        addKvPair(nctx.alloc, list, "animation-range-start", "normal");
        addKvPair(nctx.alloc, list, "animation-range-end", "normal");
        return true;
    }
    if (std.mem.eql(u8, key, "transition")) {
        const layers = splitTopLevelComma(nctx.alloc, norm_v);
        let props: std.ArrayListUnmanaged([]const u8) = .empty;
        let durs: std.ArrayListUnmanaged([]const u8) = .empty;
        let tfs: std.ArrayListUnmanaged([]const u8) = .empty;
        let dels: std.ArrayListUnmanaged([]const u8) = .empty;
        let behs: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const p = splitCssTokens(nctx.alloc, trimCss(layers[li]));
            let pr: []const u8 = "all";
            let du: []const u8 = "0s";
            let tf: []const u8 = "ease";
            let dl: []const u8 = "0s";
            let bh: []const u8 = "normal";
            let seen_time: i32 = 0;
            for (t of p) {
                const tl = toLowerAlloc(nctx.alloc, t);
                if (std.mem.eql(u8, tl, "normal") || std.mem.eql(u8, tl, "allow-discrete")) bh = tl
                else if (std.mem.eql(u8, tl, "ease") || std.mem.eql(u8, tl, "linear") || std.mem.eql(u8, tl, "ease-in") || std.mem.eql(u8, tl, "ease-out") || std.mem.eql(u8, tl, "ease-in-out") || std.mem.eql(u8, tl, "step-start") || std.mem.eql(u8, tl, "step-end") || startsWithIgnoreCase(tl, "cubic-bezier(") || startsWithIgnoreCase(tl, "steps(") || startsWithIgnoreCase(tl, "linear(")) tf = t
                else if (std.mem.eql(u8, tl, "0") || ((endsWithIgnoreCase(tl, "ms") || endsWithIgnoreCase(tl, "s")) && parseNumberPrefix(tl) != null)) {
                    const tv = if (std.mem.eql(u8, tl, "0")) "0s" else t;
                    if (seen_time == 0) du = tv else dl = tv;
                    seen_time += 1;
                } else {
                    pr = if (std.mem.eql(u8, tl, "all") || std.mem.eql(u8, tl, "none")) tl else t;
                }
            }
            props.append(nctx.alloc, pr) catch {}; durs.append(nctx.alloc, du) catch {}; tfs.append(nctx.alloc, tf) catch {};
            dels.append(nctx.alloc, dl) catch {}; behs.append(nctx.alloc, bh) catch {};
        }
        addKvPair(nctx.alloc, list, "transition-property", joinSlices(nctx.alloc, props.items, ", "));
        addKvPair(nctx.alloc, list, "transition-duration", joinSlices(nctx.alloc, durs.items, ", "));
        addKvPair(nctx.alloc, list, "transition-timing-function", joinSlices(nctx.alloc, tfs.items, ", "));
        addKvPair(nctx.alloc, list, "transition-delay", joinSlices(nctx.alloc, dels.items, ", "));
        addKvPair(nctx.alloc, list, "transition-behavior", joinSlices(nctx.alloc, behs.items, ", "));
        return true;
    }
    if (std.mem.eql(u8, key, "white-space")) {
        const canon = normalizeCssSpecifiedValue(nctx, "white-space", norm_v);
        let c0: []const u8 = "collapse";
        let c1: []const u8 = "wrap";
        if (std.mem.eql(u8, canon, "normal")) { c0 = "collapse"; c1 = "wrap"; }
        else if (std.mem.eql(u8, canon, "pre")) { c0 = "preserve"; c1 = "nowrap"; }
        else if (std.mem.eql(u8, canon, "nowrap")) { c0 = "collapse"; c1 = "nowrap"; }
        else if (std.mem.eql(u8, canon, "pre-wrap")) { c0 = "preserve"; c1 = "wrap"; }
        else if (std.mem.eql(u8, canon, "break-spaces")) { c0 = "break-spaces"; c1 = "wrap"; }
        else if (std.mem.eql(u8, canon, "pre-line")) { c0 = "preserve-breaks"; c1 = "wrap"; }
        else {
            const p = splitCssTokens(nctx.alloc, canon);
            if (p.len >= 1) c0 = p[0];
            if (p.len >= 2) c1 = p[1];
        }
        addKvPair(nctx.alloc, list, "white-space-collapse", c0);
        addKvPair(nctx.alloc, list, "text-wrap-mode", c1);
        return true;
    }
    if (std.mem.eql(u8, key, "text-spacing")) {
        const p_low = toLowerAlloc(nctx.alloc, norm_v);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && std.mem.eql(u8, p[0], "none")) {
            addKvPair(nctx.alloc, list, "text-spacing-trim", "space-all");
            addKvPair(nctx.alloc, list, "text-autospace", "no-autospace");
            return true;
        }
        if (p.len == 1 && std.mem.eql(u8, p[0], "auto")) {
            addKvPair(nctx.alloc, list, "text-spacing-trim", "auto");
            addKvPair(nctx.alloc, list, "text-autospace", "auto");
            return true;
        }
        let trim_v: []const u8 = "normal";
        let auto_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of p) {
            if (std.mem.eql(u8, t, "space-all") || std.mem.eql(u8, t, "trim-both") || std.mem.eql(u8, t, "trim-all") || std.mem.eql(u8, t, "trim-start") || std.mem.eql(u8, t, "space-first")) trim_v = t
            else if (!std.mem.eql(u8, t, "normal")) auto_toks.append(nctx.alloc, t) catch {};
        }
        const auto_v = if (auto_toks.items.len > 0) normalizeCssSpecifiedValue(nctx, "text-autospace", joinSlices(nctx.alloc, auto_toks.items, " ")) else "normal";
        addKvPair(nctx.alloc, list, "text-spacing-trim", trim_v);
        addKvPair(nctx.alloc, list, "text-autospace", auto_v);
        return true;
    }
    if (std.mem.eql(u8, key, "text-wrap")) {
        const p_low = toLowerAlloc(nctx.alloc, norm_v);
        const p = splitCssTokens(nctx.alloc, p_low);
        let m: []const u8 = "wrap";
        let st: []const u8 = "auto";
        for (t of p) {
            if (std.mem.eql(u8, t, "wrap") || std.mem.eql(u8, t, "nowrap")) m = t else st = t;
        }
        addKvPair(nctx.alloc, list, "text-wrap-mode", m);
        addKvPair(nctx.alloc, list, "text-wrap-style", st);
        return true;
    }
    if (std.mem.eql(u8, key, "font")) {
        const norm_f = parseAndNormalizeFontShorthand(nctx, norm_v) ?? return false;
        const sys_fonts: [6][]const u8 = [ "caption", "icon", "menu", "message-box", "small-caption", "status-bar" ];
        for (sf of sys_fonts) {
            if (std.mem.eql(u8, norm_f, sf)) {
                addKvPair(nctx.alloc, list, "font-style", "normal");
                addKvPair(nctx.alloc, list, "font-variant-caps", "normal");
                addKvPair(nctx.alloc, list, "font-weight", "normal");
                addKvPair(nctx.alloc, list, "font-stretch", "normal");
                addKvPair(nctx.alloc, list, "font-size", "");
                addKvPair(nctx.alloc, list, "line-height", "normal");
                addKvPair(nctx.alloc, list, "font-family", sf);
                addKvPair(nctx.alloc, list, "font-variant-ligatures", "normal");
                addKvPair(nctx.alloc, list, "font-variant-alternates", "normal");
                addKvPair(nctx.alloc, list, "font-variant-numeric", "normal");
                addKvPair(nctx.alloc, list, "font-variant-east-asian", "normal");
                addKvPair(nctx.alloc, list, "font-variant-position", "normal");
                addKvPair(nctx.alloc, list, "font-variant-emoji", "normal");
                return true;
            }
        }
        const ft = splitCssTokens(nctx.alloc, norm_f);
        let fi: usize = 0;
        let f_st: []const u8 = "normal";
        let f_var: []const u8 = "normal";
        let f_wt: []const u8 = "normal";
        let f_str: []const u8 = "normal";
        while (fi < ft.len) {
            const fl = toLowerAlloc(nctx.alloc, ft[fi]);
            if (std.mem.eql(u8, fl, "italic") || std.mem.eql(u8, fl, "oblique")) {
                f_st = fl;
                fi += 1;
                if (std.mem.eql(u8, fl, "oblique") && fi < ft.len) {
                    if (adeg := parseObliqueAngleDeg(ft[fi])) {
                        if (adeg < -90.0 || adeg > 90.0) return false;
                        if (adeg == 0.0) {
                            f_st = "normal";
                        } else {
                            f_st = std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ f_st, ft[fi] }) catch f_st;
                        }
                        fi += 1;
                    }
                }
                continue;
            }
            if (std.mem.eql(u8, fl, "small-caps")) { f_var = "small-caps"; fi += 1; continue; }
            if (std.mem.eql(u8, fl, "bold") || std.mem.eql(u8, fl, "bolder") || std.mem.eql(u8, fl, "lighter") ||
                parseFullNumber(fl) != null || (isCalcMinMaxClampPrefix(fl) && callIsValidCssValue(nctx, "font-weight", ft[fi]))) {
                f_wt = if (isCalcMinMaxClampPrefix(fl)) canonicalizeCalcToken(nctx.alloc, ft[fi]) else fl;
                fi += 1;
                continue;
            }
            if (isFontStretchKw(fl)) { f_str = fl; fi += 1; continue; }
            break;
        }
        if (fi >= ft.len) return false;
        let f_sz = ft[fi];
        fi += 1;
        let f_lh: []const u8 = "normal";
        if (!startsWithIgnoreCase(f_sz, "calc(")) {
            if (sl := indexOfChar(f_sz, '/')) {
                const after = f_sz[sl + 1 ..];
                f_sz = f_sz[0..sl];
                if (after.len > 0) f_lh = after;
            } else if (fi < ft.len && std.mem.eql(u8, ft[fi], "/")) {
                fi += 1;
                if (fi < ft.len) { f_lh = ft[fi]; fi += 1; }
            }
        } else if (fi < ft.len && std.mem.eql(u8, ft[fi], "/")) {
            fi += 1;
            if (fi < ft.len) { f_lh = ft[fi]; fi += 1; }
        }
        if (fi >= ft.len) return false;
        const f_fam = joinSlices(nctx.alloc, ft[fi..], " ");
        addKvPair(nctx.alloc, list, "font-style", f_st);
        addKvPair(nctx.alloc, list, "font-variant-caps", f_var);
        addKvPair(nctx.alloc, list, "font-weight", f_wt);
        addKvPair(nctx.alloc, list, "font-stretch", f_str);
        addKvPair(nctx.alloc, list, "font-size", f_sz);
        addKvPair(nctx.alloc, list, "line-height", f_lh);
        addKvPair(nctx.alloc, list, "font-family", f_fam);
        addKvPair(nctx.alloc, list, "font-variant-ligatures", "normal");
        addKvPair(nctx.alloc, list, "font-variant-alternates", "normal");
        addKvPair(nctx.alloc, list, "font-variant-numeric", "normal");
        addKvPair(nctx.alloc, list, "font-variant-east-asian", "normal");
        addKvPair(nctx.alloc, list, "font-variant-position", "normal");
        addKvPair(nctx.alloc, list, "font-variant-emoji", "normal");
        return true;
    }
    if (std.mem.eql(u8, key, "columns")) {
        const si_opt = indexOfChar(norm_v, '/');
        const left_str = if (si_opt != null) norm_v[0..si_opt.?] else norm_v;
        const right_str = if (si_opt != null) trimCss(norm_v[si_opt.? + 1 ..]) else "";
        const p_low = toLowerAlloc(nctx.alloc, left_str);
        const p = splitCssTokens(nctx.alloc, p_low);
        let w: []const u8 = "auto";
        let c: []const u8 = "auto";
        for (tk of p) {
            if (std.mem.eql(u8, tk, "auto")) continue;
            if (isZeroToken(tk)) w = "0px"
            else if (iv := std.fmt.parseInt(i64, tk, 10) catch null) {
                if (iv > 0) c = tk else w = tk;
            } else {
                w = tk;
            }
        }
        let h: []const u8 = "auto";
        if (right_str.len > 0) {
            h = normZeroPx(toLowerAlloc(nctx.alloc, right_str));
        }
        addKvPair(nctx.alloc, list, "column-width", w);
        addKvPair(nctx.alloc, list, "column-count", c);
        addKvPair(nctx.alloc, list, "column-height", h);
        addKvPair(nctx.alloc, list, "column-wrap", "auto");
        return true;
    }
    if (std.mem.eql(u8, key, "border") || std.mem.eql(u8, key, "border-top") || std.mem.eql(u8, key, "border-right") || std.mem.eql(u8, key, "border-bottom") || std.mem.eql(u8, key, "border-left")) {
        const p = splitCssTokens(nctx.alloc, norm_v);
        let w: []const u8 = "medium";
        let st: []const u8 = "none";
        let c: []const u8 = if (std.mem.eql(u8, key, "outline")) "invert" else "currentcolor";
        for (t of p) {
            const tl = toLowerAlloc(nctx.alloc, t);
            if (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "hidden") || std.mem.eql(u8, tl, "dotted") || std.mem.eql(u8, tl, "dashed") || std.mem.eql(u8, tl, "solid") || std.mem.eql(u8, tl, "double") || std.mem.eql(u8, tl, "groove") || std.mem.eql(u8, tl, "ridge") || std.mem.eql(u8, tl, "inset") || std.mem.eql(u8, tl, "outset")) {
                st = tl;
            } else if (std.mem.eql(u8, tl, "thin") || std.mem.eql(u8, tl, "medium") || std.mem.eql(u8, tl, "thick") || std.mem.eql(u8, tl, "hairline") || startsWithNumOrDot(tl) || isCalcMinMaxClampPrefix(tl)) {
                w = if (isZeroToken(tl)) "0px" else if (isCalcMinMaxClampPrefix(t)) canonicalizeCalcToken(nctx.alloc, t) else t;
            } else {
                c = t;
            }
        }
        if (!std.mem.eql(u8, key, "border")) {
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-width", .{ key }) catch "", w);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-style", .{ key }) catch "", st);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-color", .{ key }) catch "", c);
            return true;
        }
        const sides: [4][]const u8 = [ "top", "right", "bottom", "left" ];
        for (sd of sides) {
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "border-{s}-width", .{ sd }) catch "", w);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "border-{s}-style", .{ sd }) catch "", st);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "border-{s}-color", .{ sd }) catch "", c);
        }
        addKvPair(nctx.alloc, list, "border-image-source", "none");
        addKvPair(nctx.alloc, list, "border-image-slice", "100%");
        addKvPair(nctx.alloc, list, "border-image-width", "1");
        addKvPair(nctx.alloc, list, "border-image-outset", "0");
        addKvPair(nctx.alloc, list, "border-image-repeat", "stretch");
        return true;
    }
    if (std.mem.eql(u8, key, "outline") || std.mem.eql(u8, key, "column-rule") || std.mem.eql(u8, key, "row-rule") || std.mem.eql(u8, key, "rule")) {
        const p = splitCssTokens(nctx.alloc, norm_v);
        let w: []const u8 = "medium";
        let st: []const u8 = "none";
        let c: []const u8 = if (std.mem.eql(u8, key, "outline")) "invert" else "currentcolor";
        for (t of p) {
            const tl = toLowerAlloc(nctx.alloc, t);
            if (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "hidden") || std.mem.eql(u8, tl, "dotted") || std.mem.eql(u8, tl, "dashed") || std.mem.eql(u8, tl, "solid") || std.mem.eql(u8, tl, "double") || std.mem.eql(u8, tl, "groove") || std.mem.eql(u8, tl, "ridge") || std.mem.eql(u8, tl, "inset") || std.mem.eql(u8, tl, "outset") || std.mem.eql(u8, tl, "auto")) {
                st = tl;
            } else if (std.mem.eql(u8, tl, "thin") || std.mem.eql(u8, tl, "medium") || std.mem.eql(u8, tl, "thick") || std.mem.eql(u8, tl, "hairline") || startsWithNumOrDot(tl) || isCalcMinMaxClampPrefix(tl)) {
                w = if (isZeroToken(tl)) "0px" else if (isCalcMinMaxClampPrefix(t)) canonicalizeCalcToken(nctx.alloc, t) else t;
            } else {
                c = if (std.mem.eql(u8, key, "outline") && std.mem.eql(u8, tl, "invert")) "invert" else t;
            }
        }
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-width", .{ key }) catch "", w);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-style", .{ key }) catch "", st);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-color", .{ key }) catch "", c);
        return true;
    }
    if (std.mem.eql(u8, key, "contain-intrinsic-size")) {
        const p = parseContainIntrinsicSize(nctx.alloc, norm_v) ?? return false;
        addKvPair(nctx.alloc, list, "contain-intrinsic-width", p[0]);
        addKvPair(nctx.alloc, list, "contain-intrinsic-height", p[1]);
        return true;
    }
    if (std.mem.eql(u8, key, "mask")) {
        let layer_list: std.ArrayListUnmanaged(MaskLayer) = .empty;
        if (!parseMaskLayers(nctx, norm_v, &layer_list)) return false;
        const layers = layer_list.items;
        let imgs: std.ArrayListUnmanaged([]const u8) = .empty;
        let poss: std.ArrayListUnmanaged([]const u8) = .empty;
        let sizes: std.ArrayListUnmanaged([]const u8) = .empty;
        let reps: std.ArrayListUnmanaged([]const u8) = .empty;
        let origs: std.ArrayListUnmanaged([]const u8) = .empty;
        let clips: std.ArrayListUnmanaged([]const u8) = .empty;
        let comps: std.ArrayListUnmanaged([]const u8) = .empty;
        let modes: std.ArrayListUnmanaged([]const u8) = .empty;
        for (l of layers) {
            imgs.append(nctx.alloc, l.img) catch {}; poss.append(nctx.alloc, l.pos) catch {};
            sizes.append(nctx.alloc, l.size) catch {}; reps.append(nctx.alloc, l.rep) catch {};
            origs.append(nctx.alloc, l.origin) catch {}; clips.append(nctx.alloc, l.clip) catch {};
            comps.append(nctx.alloc, l.comp) catch {}; modes.append(nctx.alloc, l.mode) catch {};
        }
        addKvPair(nctx.alloc, list, "mask-image", joinSlices(nctx.alloc, imgs.items, ", "));
        addKvPair(nctx.alloc, list, "mask-position", joinSlices(nctx.alloc, poss.items, ", "));
        addKvPair(nctx.alloc, list, "mask-size", joinSlices(nctx.alloc, sizes.items, ", "));
        addKvPair(nctx.alloc, list, "mask-repeat", joinSlices(nctx.alloc, reps.items, ", "));
        addKvPair(nctx.alloc, list, "mask-origin", joinSlices(nctx.alloc, origs.items, ", "));
        addKvPair(nctx.alloc, list, "mask-clip", joinSlices(nctx.alloc, clips.items, ", "));
        addKvPair(nctx.alloc, list, "mask-composite", joinSlices(nctx.alloc, comps.items, ", "));
        addKvPair(nctx.alloc, list, "mask-mode", joinSlices(nctx.alloc, modes.items, ", "));
        addKvPair(nctx.alloc, list, "mask-border-source", "none");
        addKvPair(nctx.alloc, list, "mask-border-slice", "0");
        addKvPair(nctx.alloc, list, "mask-border-width", "auto");
        addKvPair(nctx.alloc, list, "mask-border-outset", "0");
        addKvPair(nctx.alloc, list, "mask-border-repeat", "stretch");
        return true;
    }
    if (std.mem.eql(u8, key, "grid-row") || std.mem.eql(u8, key, "grid-column")) {
        let seg_list: std.ArrayListUnmanaged([]const u8) = .empty;
        if (!splitGridSlashParts(nctx.alloc, norm_v, &seg_list)) return false;
        const segs = seg_list.items;
        if (segs.len > 2) return false;
        const p0 = parseGridLine(nctx.alloc, segs[0]) ?? return false;
        const end_canon = if (segs.len == 2) (parseGridLine(nctx.alloc, segs[1]) ?? return false).canon else (if (p0.is_pure_ident) p0.canon else "auto");
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-start", .{ key }) catch "", p0.canon);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-end", .{ key }) catch "", end_canon);
        return true;
    }
    if (std.mem.eql(u8, key, "grid-area")) {
        let seg_list: std.ArrayListUnmanaged([]const u8) = .empty;
        if (!splitGridSlashParts(nctx.alloc, norm_v, &seg_list)) return false;
        const segs = seg_list.items;
        if (segs.len > 4) return false;
        let parsed: [4]GridLineRes = undefined;
        let idx: usize = 0;
        while (idx < segs.len) : (idx += 1) {
            parsed[idx] = parseGridLine(nctx.alloc, segs[idx]) ?? return false;
        }
        const r1 = parsed[0];
        const c1 = if (segs.len >= 2) parsed[1] else GridLineRes{ canon: if (r1.is_pure_ident) r1.canon else "auto", is_pure_ident: r1.is_pure_ident };
        const r2 = if (segs.len >= 3) parsed[2] else GridLineRes{ canon: if (r1.is_pure_ident) r1.canon else "auto", is_pure_ident: r1.is_pure_ident };
        const c2 = if (segs.len >= 4) parsed[3] else GridLineRes{ canon: if (c1.is_pure_ident) c1.canon else "auto", is_pure_ident: c1.is_pure_ident };
        addKvPair(nctx.alloc, list, "grid-row-start", r1.canon);
        addKvPair(nctx.alloc, list, "grid-column-start", c1.canon);
        addKvPair(nctx.alloc, list, "grid-row-end", r2.canon);
        addKvPair(nctx.alloc, list, "grid-column-end", c2.canon);
        return true;
    }
    if (std.mem.eql(u8, key, "scroll-margin") || std.mem.eql(u8, key, "scroll-padding") || std.mem.eql(u8, key, "inset") || std.mem.eql(u8, key, "margin") || std.mem.eql(u8, key, "padding")) {
        const raw_toks = splitCssTokens(nctx.alloc, norm_v);
        if (raw_toks.len == 0) return false;
        const t = normZeroPx(raw_toks[0]);
        const r = if (raw_toks.len >= 2) normZeroPx(raw_toks[1]) else t;
        const b = if (raw_toks.len >= 3) normZeroPx(raw_toks[2]) else t;
        const l = if (raw_toks.len >= 4) normZeroPx(raw_toks[3]) else r;
        const pfx = if (std.mem.eql(u8, key, "inset")) "" else (std.fmt.allocPrint(nctx.alloc, "{s}-", .{ key }) catch "");
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}top", .{ pfx }) catch "", t);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}right", .{ pfx }) catch "", r);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}bottom", .{ pfx }) catch "", b);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}left", .{ pfx }) catch "", l);
        return true;
    }
    if (std.mem.eql(u8, key, "animation-range")) {
        const layers = splitTopLevelComma(nctx.alloc, norm_v);
        if (layers.len == 0) return false;
        let starts: std.ArrayListUnmanaged([]const u8) = .empty;
        let ends: std.ArrayListUnmanaged([]const u8) = .empty;
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const toks = splitCssTokens(nctx.alloc, trimCss(layers[li]));
            let idx: usize = 0;
            const rs = takeAnimRangeTok(nctx.alloc, toks, &idx) ?? return false;
            let re: []const u8 = "normal";
            if (idx < toks.len) {
                re = takeAnimRangeTok(nctx.alloc, toks, &idx) ?? "normal";
            } else {
                const rs_toks = splitCssTokens(nctx.alloc, rs);
                if (rs_toks.len > 0 && isAnimRangeName(toLowerAlloc(nctx.alloc, rs_toks[0]))) re = rs_toks[0];
            }
            starts.append(nctx.alloc, rs) catch {};
            ends.append(nctx.alloc, re) catch {};
        }
        addKvPair(nctx.alloc, list, "animation-range-start", joinSlices(nctx.alloc, starts.items, ", "));
        addKvPair(nctx.alloc, list, "animation-range-end", joinSlices(nctx.alloc, ends.items, ", "));
        return true;
    }
    if (std.mem.eql(u8, key, "scroll-margin-block") || std.mem.eql(u8, key, "scroll-margin-inline") ||
        std.mem.eql(u8, key, "scroll-padding-block") || std.mem.eql(u8, key, "scroll-padding-inline") ||
        std.mem.eql(u8, key, "inset-block") || std.mem.eql(u8, key, "inset-inline") ||
        std.mem.eql(u8, key, "margin-block") || std.mem.eql(u8, key, "margin-inline") ||
        std.mem.eql(u8, key, "padding-block") || std.mem.eql(u8, key, "padding-inline")) {
        const toks = splitCssTokens(nctx.alloc, norm_v);
        if (toks.len == 0) return false;
        const start_v = normZeroPx(toks[0]);
        const end_v = if (toks.len > 1) normZeroPx(toks[1]) else start_v;
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-start", .{ key }) catch "", start_v);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-end", .{ key }) catch "", end_v);
        return true;
    }
    if (std.mem.eql(u8, key, "border-block-width") || std.mem.eql(u8, key, "border-block-style") || std.mem.eql(u8, key, "border-block-color") ||
        std.mem.eql(u8, key, "border-inline-width") || std.mem.eql(u8, key, "border-inline-style") || std.mem.eql(u8, key, "border-inline-color")) {
        const is_block = startsWithIgnoreCase(key, "border-block-");
        const base = if (is_block) "border-block" else "border-inline";
        const kind = key[base.len + 1 ..];
        const toks = splitCssTokens(nctx.alloc, norm_v);
        if (toks.len == 0) return false;
        const start_v = if (std.mem.eql(u8, kind, "width")) normZeroPx(toks[0]) else toks[0];
        const end_v = if (toks.len > 1) (if (std.mem.eql(u8, kind, "width")) normZeroPx(toks[1]) else toks[1]) else start_v;
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-start-{s}", .{ base, kind }) catch "", start_v);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-end-{s}", .{ base, kind }) catch "", end_v);
        return true;
    }
    if (std.mem.eql(u8, key, "border-block") || std.mem.eql(u8, key, "border-inline") ||
        std.mem.eql(u8, key, "border-block-start") || std.mem.eql(u8, key, "border-block-end") ||
        std.mem.eql(u8, key, "border-inline-start") || std.mem.eql(u8, key, "border-inline-end")) {
        const p = splitCssTokens(nctx.alloc, norm_v);
        let w: []const u8 = "medium";
        let st: []const u8 = "none";
        let c: []const u8 = if (std.mem.eql(u8, key, "outline")) "invert" else "currentcolor";
        for (t of p) {
            const tl = toLowerAlloc(nctx.alloc, t);
            if (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "hidden") || std.mem.eql(u8, tl, "dotted") || std.mem.eql(u8, tl, "dashed") || std.mem.eql(u8, tl, "solid") || std.mem.eql(u8, tl, "double") || std.mem.eql(u8, tl, "groove") || std.mem.eql(u8, tl, "ridge") || std.mem.eql(u8, tl, "inset") || std.mem.eql(u8, tl, "outset")) {
                st = tl;
            } else if (std.mem.eql(u8, tl, "thin") || std.mem.eql(u8, tl, "medium") || std.mem.eql(u8, tl, "thick") || std.mem.eql(u8, tl, "hairline") || startsWithNumOrDot(tl) || isCalcMinMaxClampPrefix(tl)) {
                w = if (isZeroToken(tl)) "0px" else if (isCalcMinMaxClampPrefix(t)) canonicalizeCalcToken(nctx.alloc, t) else t;
            } else {
                c = t;
            }
        }
        if (std.mem.eql(u8, key, "border-block") || std.mem.eql(u8, key, "border-inline")) {
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-start-width", .{ key }) catch "", w);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-start-style", .{ key }) catch "", st);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-start-color", .{ key }) catch "", c);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-end-width", .{ key }) catch "", w);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-end-style", .{ key }) catch "", st);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-end-color", .{ key }) catch "", c);
            return true;
        }
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-width", .{ key }) catch "", w);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-style", .{ key }) catch "", st);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-color", .{ key }) catch "", c);
        return true;
    }
    if (std.mem.eql(u8, key, "container")) {
        if (si := indexOfChar(norm_v, '/')) {
            const cn = trimCss(norm_v[0..si]);
            const ct = toLowerAlloc(nctx.alloc, trimCss(norm_v[si + 1 ..]));
            addKvPair(nctx.alloc, list, "container-name", if (cn.len > 0) cn else "none");
            addKvPair(nctx.alloc, list, "container-type", if (ct.len > 0) ct else "normal");
        } else {
            const cn = trimCss(norm_v);
            addKvPair(nctx.alloc, list, "container-name", if (cn.len > 0) cn else "none");
            addKvPair(nctx.alloc, list, "container-type", "normal");
        }
        return true;
    }
    if (std.mem.eql(u8, key, "font-variant")) {
        const vl = toLowerAlloc(nctx.alloc, norm_v);
        if (isCssWideKeyword(vl) || std.mem.eql(u8, vl, "normal")) {
            for (lh of SH_FONT_VARIANT) addKvPair(nctx.alloc, list, lh, vl);
            return true;
        }
        if (std.mem.eql(u8, vl, "none")) {
            for (lh of SH_FONT_VARIANT) addKvPair(nctx.alloc, list, lh, if (std.mem.eql(u8, lh, "font-variant-ligatures")) "none" else "normal");
            return true;
        }
        let lig: std.ArrayListUnmanaged([]const u8) = .empty;
        let alt: std.ArrayListUnmanaged([]const u8) = .empty;
        let num: std.ArrayListUnmanaged([]const u8) = .empty;
        let ea: std.ArrayListUnmanaged([]const u8) = .empty;
        let caps: []const u8 = "normal";
        let pos_v: []const u8 = "normal";
        let emo: []const u8 = "normal";
        const toks = splitCssTokens(nctx.alloc, norm_v);
        for (t of toks) {
            const tl = toLowerAlloc(nctx.alloc, t);
            if (std.mem.eql(u8, tl, "common-ligatures") || std.mem.eql(u8, tl, "no-common-ligatures") || std.mem.eql(u8, tl, "discretionary-ligatures") || std.mem.eql(u8, tl, "no-discretionary-ligatures") || std.mem.eql(u8, tl, "historical-ligatures") || std.mem.eql(u8, tl, "no-historical-ligatures") || std.mem.eql(u8, tl, "contextual") || std.mem.eql(u8, tl, "no-contextual")) lig.append(nctx.alloc, tl) catch {}
            else if (std.mem.eql(u8, tl, "small-caps") || std.mem.eql(u8, tl, "all-small-caps") || std.mem.eql(u8, tl, "petite-caps") || std.mem.eql(u8, tl, "all-petite-caps") || std.mem.eql(u8, tl, "unicase") || std.mem.eql(u8, tl, "titling-caps")) caps = tl
            else if (std.mem.eql(u8, tl, "lining-nums") || std.mem.eql(u8, tl, "oldstyle-nums") || std.mem.eql(u8, tl, "proportional-nums") || std.mem.eql(u8, tl, "tabular-nums") || std.mem.eql(u8, tl, "diagonal-fractions") || std.mem.eql(u8, tl, "stacked-fractions") || std.mem.eql(u8, tl, "ordinal") || std.mem.eql(u8, tl, "slashed-zero")) num.append(nctx.alloc, tl) catch {}
            else if (std.mem.eql(u8, tl, "jis78") || std.mem.eql(u8, tl, "jis83") || std.mem.eql(u8, tl, "jis90") || std.mem.eql(u8, tl, "jis04") || std.mem.eql(u8, tl, "simplified") || std.mem.eql(u8, tl, "traditional") || std.mem.eql(u8, tl, "full-width") || std.mem.eql(u8, tl, "proportional-width") || std.mem.eql(u8, tl, "ruby")) ea.append(nctx.alloc, tl) catch {}
            else if (std.mem.eql(u8, tl, "sub") || std.mem.eql(u8, tl, "super")) pos_v = tl
            else if (std.mem.eql(u8, tl, "text") || std.mem.eql(u8, tl, "emoji") || std.mem.eql(u8, tl, "unicode")) emo = tl
            else alt.append(nctx.alloc, t) catch {};
        }
        addKvPair(nctx.alloc, list, "font-variant-ligatures", if (lig.items.len > 0) normalizeCssSpecifiedValue(nctx, "font-variant-ligatures", joinSlices(nctx.alloc, lig.items, " ")) else "normal");
        addKvPair(nctx.alloc, list, "font-variant-caps", caps);
        addKvPair(nctx.alloc, list, "font-variant-alternates", if (alt.items.len > 0) normalizeCssSpecifiedValue(nctx, "font-variant-alternates", joinSlices(nctx.alloc, alt.items, " ")) else "normal");
        addKvPair(nctx.alloc, list, "font-variant-numeric", if (num.items.len > 0) normalizeCssSpecifiedValue(nctx, "font-variant-numeric", joinSlices(nctx.alloc, num.items, " ")) else "normal");
        addKvPair(nctx.alloc, list, "font-variant-east-asian", if (ea.items.len > 0) normalizeCssSpecifiedValue(nctx, "font-variant-east-asian", joinSlices(nctx.alloc, ea.items, " ")) else "normal");
        addKvPair(nctx.alloc, list, "font-variant-position", pos_v);
        addKvPair(nctx.alloc, list, "font-variant-emoji", emo);
        return true;
    }
    if (std.mem.eql(u8, key, "offset")) {
        const slash_parts = splitTopLevelSlash(nctx.alloc, norm_v);
        if (slash_parts.len > 2) return false;
        const left_str = slash_parts[0];
        let anchor_val: []const u8 = "auto";
        if (slash_parts.len == 2) {
            if (slash_parts[1].len == 0 || !callIsValidCssValue(nctx, "offset-anchor", slash_parts[1])) return false;
            anchor_val = normalizeCssSpecifiedValue(nctx, "offset-anchor", slash_parts[1]);
        }
        if (left_str.len == 0) return false;
        const toks = splitCssTokens(nctx.alloc, left_str);
        if (toks.len == 0) return false;
        let path_start: usize? = null;
        let path_end: usize = 0;
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            const tk = toks[ti];
            const is_pf = eqlIgnoreCase(tk, "none") || startsWithIgnoreCase(tk, "ray(") || startsWithIgnoreCase(tk, "url(") || matchShapeFnPrefix(tk) != null;
            if (is_pf || isCoordBoxKw(toLowerAlloc(nctx.alloc, tk))) {
                path_start = ti;
                path_end = ti + 1;
                if (ti + 1 < toks.len) {
                    const tk1 = toks[ti + 1];
                    const is_pf1 = eqlIgnoreCase(tk1, "none") || startsWithIgnoreCase(tk1, "ray(") || startsWithIgnoreCase(tk1, "url(") || matchShapeFnPrefix(tk1) != null;
                    if (is_pf1 || isCoordBoxKw(toLowerAlloc(nctx.alloc, tk1))) path_end = ti + 2;
                }
                break;
            }
        }
        let pos_val: []const u8 = "normal";
        let path_val: []const u8 = "none";
        let dist_val: []const u8 = "0px";
        let rot_val: []const u8 = "auto";
        let pos_str: []const u8 = "";
        let path_str: []const u8 = "";
        let rot_str: []const u8 = "";
        if (path_start == null) {
            if (!callIsValidCssValue(nctx, "offset-position", left_str)) return false;
            pos_val = normalizeCssSpecifiedValue(nctx, "offset-position", left_str);
        } else {
            const ps = path_start.?;
            if (ps > 0) {
                pos_str = joinSlices(nctx.alloc, toks[0..ps], " ");
                if (!callIsValidCssValue(nctx, "offset-position", pos_str)) return false;
                pos_val = normalizeCssSpecifiedValue(nctx, "offset-position", pos_str);
            }
            path_str = joinSlices(nctx.alloc, toks[ps..path_end], " ");
            if (!callIsValidCssValue(nctx, "offset-path", path_str)) return false;
            path_val = normalizeCssSpecifiedValue(nctx, "offset-path", path_str);
            const tail_toks = toks[path_end..];
            if (tail_toks.len > 0) {
                let seen_dist = false;
                let rot_toks: std.ArrayListUnmanaged([]const u8) = .empty;
                let tti: usize = 0;
                while (tti < tail_toks.len) : (tti += 1) {
                    const ttl = toLowerAlloc(nctx.alloc, tail_toks[tti]);
                    const is_ang = endsWithIgnoreCase(ttl, "deg") || endsWithIgnoreCase(ttl, "rad") || endsWithIgnoreCase(ttl, "grad") || endsWithIgnoreCase(ttl, "turn");
                    if (std.mem.eql(u8, ttl, "auto") || std.mem.eql(u8, ttl, "reverse") || (is_ang && (parseNumberPrefix(ttl) != null || isCalcMinMaxClampPrefix(ttl)))) {
                        rot_toks.append(nctx.alloc, tail_toks[tti]) catch {};
                    } else if (!seen_dist && callIsValidCssValue(nctx, "offset-distance", tail_toks[tti])) {
                        seen_dist = true;
                        dist_val = normalizeCssSpecifiedValue(nctx, "offset-distance", tail_toks[tti]);
                    } else {
                        return false;
                    }
                }
                if (rot_toks.items.len > 0) {
                    rot_str = joinSlices(nctx.alloc, rot_toks.items, " ");
                    if (!callIsValidCssValue(nctx, "offset-rotate", rot_str)) return false;
                    rot_val = normalizeCssSpecifiedValue(nctx, "offset-rotate", rot_str);
                }
            }
        }
        addKvPair(nctx.alloc, list, "offset-position", pos_val);
        addKvPair(nctx.alloc, list, "offset-path", path_val);
        addKvPair(nctx.alloc, list, "offset-distance", dist_val);
        addKvPair(nctx.alloc, list, "offset-rotate", rot_val);
        addKvPair(nctx.alloc, list, "offset-anchor", anchor_val);
        return true;
    }
    if (std.mem.eql(u8, key, "background")) {
        const vl = toLowerAlloc(nctx.alloc, norm_v);
        if (isCssWideKeyword(vl)) {
            for (lh of SH_BACKGROUND) addKvPair(nctx.alloc, list, lh, vl);
            return true;
        }
        let layer_list: std.ArrayListUnmanaged(BgLayer) = .empty;
        if (!parseBackgroundLayers(nctx, norm_v, &layer_list)) return false;
        const layers = layer_list.items;
        let imgs: std.ArrayListUnmanaged([]const u8) = .empty;
        let poss: std.ArrayListUnmanaged([]const u8) = .empty;
        let sizes: std.ArrayListUnmanaged([]const u8) = .empty;
        let reps: std.ArrayListUnmanaged([]const u8) = .empty;
        let atts: std.ArrayListUnmanaged([]const u8) = .empty;
        let origs: std.ArrayListUnmanaged([]const u8) = .empty;
        let clips: std.ArrayListUnmanaged([]const u8) = .empty;
        for (l of layers) {
            imgs.append(nctx.alloc, l.img) catch {}; poss.append(nctx.alloc, l.pos) catch {};
            sizes.append(nctx.alloc, l.size) catch {}; reps.append(nctx.alloc, l.rep) catch {};
            atts.append(nctx.alloc, l.att) catch {}; origs.append(nctx.alloc, l.origin) catch {};
            clips.append(nctx.alloc, l.clip) catch {};
        }
        const def_bg_col = if (std.mem.eql(u8, vl, "none")) "rgba(0, 0, 0, 0)" else layers[layers.len - 1].color;
        addKvPair(nctx.alloc, list, "background-image", joinSlices(nctx.alloc, imgs.items, ", "));
        addKvPair(nctx.alloc, list, "background-position", joinSlices(nctx.alloc, poss.items, ", "));
        addKvPair(nctx.alloc, list, "background-size", joinSlices(nctx.alloc, sizes.items, ", "));
        addKvPair(nctx.alloc, list, "background-repeat", joinSlices(nctx.alloc, reps.items, ", "));
        addKvPair(nctx.alloc, list, "background-attachment", joinSlices(nctx.alloc, atts.items, ", "));
        addKvPair(nctx.alloc, list, "background-origin", joinSlices(nctx.alloc, origs.items, ", "));
        addKvPair(nctx.alloc, list, "background-clip", joinSlices(nctx.alloc, clips.items, ", "));
        addKvPair(nctx.alloc, list, "background-color", def_bg_col);
        return true;
    }
    return false;
}

// ============================================================================
// serializeExpandedShorthand (lines 9610-10128)
// ============================================================================

fn callGetValAppend(nctx: NormCtx, key: []const u8, get_val_fn: JSValue, prop: []const u8, out_list: *std.ArrayListUnmanaged([]const u8)): bool {
    const a0 = jsNewString(nctx.ctx, prop);
    defer JS_FreeValue(nctx.ctx, a0);
    let args: [1]JSValue = [a0];
    const res = JS_Call(nctx.ctx, get_val_fn, nctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(nctx.ctx, res);
    if (res.tag != JS_TAG_STRING) return false;
    const v = jsValToAllocSlice(nctx.ctx, res, nctx.alloc) ?? return false;
    if (v.len == 0 && !(std.mem.eql(u8, key, "font") && std.mem.eql(u8, prop, "font-size"))) return false;
    out_list.append(nctx.alloc, v) catch return false;
    return true;
}

fn serializeExpandedShorthandVals(nctx: NormCtx, key: []const u8, vals: []const []const u8): []const u8 {
    if (vals.len > 0 && isCssWideKeyword(vals[0])) {
        let all_same = true;
        for (v of vals[1..]) {
            if (!eqlIgnoreCase(v, vals[0])) { all_same = false; break; }
        }
        if (all_same) return toLowerAlloc(nctx.alloc, vals[0]);
    }
    if (std.mem.eql(u8, key, "overscroll-behavior") || std.mem.eql(u8, key, "overflow") ||
        std.mem.eql(u8, key, "place-content") || std.mem.eql(u8, key, "place-items") || std.mem.eql(u8, key, "place-self") ||
        std.mem.eql(u8, key, "gap") || std.mem.eql(u8, key, "grid-gap") || std.mem.eql(u8, key, "contain-intrinsic-size") ||
        std.mem.eql(u8, key, "scroll-margin-block") || std.mem.eql(u8, key, "scroll-margin-inline") ||
        std.mem.eql(u8, key, "scroll-padding-block") || std.mem.eql(u8, key, "scroll-padding-inline") ||
        std.mem.eql(u8, key, "inset-block") || std.mem.eql(u8, key, "inset-inline") ||
        std.mem.eql(u8, key, "margin-block") || std.mem.eql(u8, key, "margin-inline") ||
        std.mem.eql(u8, key, "padding-block") || std.mem.eql(u8, key, "padding-inline") ||
        std.mem.eql(u8, key, "border-block-width") || std.mem.eql(u8, key, "border-block-style") || std.mem.eql(u8, key, "border-block-color") ||
        std.mem.eql(u8, key, "border-inline-width") || std.mem.eql(u8, key, "border-inline-style") || std.mem.eql(u8, key, "border-inline-color")) {
        return if (std.mem.eql(u8, vals[0], vals[1])) vals[0] else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch vals[0]);
    }
    if (std.mem.eql(u8, key, "grid-template")) {
        const r = vals[0];
        const c = vals[1];
        const a = vals[2];
        if (std.mem.eql(u8, a, "none")) {
            if (std.mem.eql(u8, r, "none") && std.mem.eql(u8, c, "none")) return "none";
            return std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ r, c }) catch "";
        }
        if (std.mem.eql(u8, r, "none") || containsIgnoreCase(r, "repeat(") || containsIgnoreCase(c, "repeat(")) return "";
        const a_toks = splitCssTokens(nctx.alloc, a);
        const r_toks = tokGridTemplate(nctx.alloc, r);
        let track_count: usize = 0;
        for (rt of r_toks) if (rt.len > 0 && rt[0] != '[') track_count += 1;
        if (track_count != a_toks.len) return "";
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let ai: usize = 0;
        let ri: usize = 0;
        while (ai < a_toks.len) {
            if (ri < r_toks.len && r_toks[ri].len > 0 && r_toks[ri][0] == '[') {
                out.append(nctx.alloc, r_toks[ri]) catch {};
                ri += 1;
            }
            out.append(nctx.alloc, a_toks[ai]) catch {};
            ai += 1;
            if (ri < r_toks.len && !(r_toks[ri].len > 0 && r_toks[ri][0] == '[')) {
                const sz = r_toks[ri];
                ri += 1;
                if (!eqlIgnoreCase(sz, "auto")) out.append(nctx.alloc, sz) catch {};
            }
        }
        while (ri < r_toks.len) : (ri += 1) out.append(nctx.alloc, r_toks[ri]) catch {};
        const base = joinSlices(nctx.alloc, out.items, " ");
        return if (!std.mem.eql(u8, c, "none")) (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ base, c }) catch base) else base;
    }
    if (std.mem.eql(u8, key, "grid-lanes")) {
        return serializeGridLanesFromLonghands(nctx.alloc, vals[0], vals[1], vals[2], vals[3]);
    }
    if (std.mem.eql(u8, key, "grid")) {
        const r = vals[0];
        const c = vals[1];
        const a = vals[2];
        const flow = vals[3];
        const ar = vals[4];
        const ac = vals[5];
        if (std.mem.eql(u8, flow, "row") && std.mem.eql(u8, ar, "auto") && std.mem.eql(u8, ac, "auto")) {
            return serializeExpandedShorthandVals(nctx, "grid-template", vals[0..3]);
        }
        if (!std.mem.eql(u8, a, "none")) return "";
        if ((std.mem.eql(u8, flow, "row") || std.mem.eql(u8, flow, "row dense") || std.mem.eql(u8, flow, "dense")) && std.mem.eql(u8, r, "none") && std.mem.eql(u8, ac, "auto")) {
            const dense = if (std.mem.eql(u8, flow, "row dense") || std.mem.eql(u8, flow, "dense")) " dense" else "";
            const ar_part = if (!std.mem.eql(u8, ar, "auto")) (std.fmt.allocPrint(nctx.alloc, " {s}", .{ ar }) catch "") else "";
            return std.fmt.allocPrint(nctx.alloc, "auto-flow{s}{s} / {s}", .{ dense, ar_part, c }) catch "";
        }
        if ((std.mem.eql(u8, flow, "column") || std.mem.eql(u8, flow, "column dense")) && std.mem.eql(u8, c, "none") && std.mem.eql(u8, ar, "auto")) {
            const dense = if (std.mem.eql(u8, flow, "column dense")) " dense" else "";
            const ac_part = if (!std.mem.eql(u8, ac, "auto")) (std.fmt.allocPrint(nctx.alloc, " {s}", .{ ac }) catch "") else "";
            return std.fmt.allocPrint(nctx.alloc, "{s} / auto-flow{s}{s}", .{ r, dense, ac_part }) catch "";
        }
        return "";
    }
    if (std.mem.eql(u8, key, "text-decoration")) {
        return normalizeCssSpecifiedValue(nctx, "text-decoration", joinSlices(nctx.alloc, vals, " "));
    }
    if (std.mem.eql(u8, key, "border-radius")) {
        let h: [4][]const u8 = undefined;
        let v: [4][]const u8 = undefined;
        let i: usize = 0;
        while (i < 4) : (i += 1) {
            const p = splitCssTokens(nctx.alloc, vals[i]);
            h[i] = if (p.len >= 1) p[0] else "0px";
            v[i] = if (p.len >= 2) p[1] else h[i];
        }
        const hs = collapse4Join(nctx.alloc, h[0..]);
        const vs = collapse4Join(nctx.alloc, v[0..]);
        return if (std.mem.eql(u8, hs, vs)) hs else (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ hs, vs }) catch hs);
    }
    if (std.mem.eql(u8, key, "border-top-radius") || std.mem.eql(u8, key, "border-bottom-radius") ||
        std.mem.eql(u8, key, "border-left-radius") || std.mem.eql(u8, key, "border-right-radius") ||
        std.mem.eql(u8, key, "border-block-start-radius") || std.mem.eql(u8, key, "border-block-end-radius") ||
        std.mem.eql(u8, key, "border-inline-start-radius") || std.mem.eql(u8, key, "border-inline-end-radius")) {
        const p0 = splitCssTokens(nctx.alloc, vals[0]);
        const p1 = splitCssTokens(nctx.alloc, vals[1]);
        const h0 = if (p0.len >= 1) p0[0] else "0px";
        const v0 = if (p0.len >= 2) p0[1] else h0;
        const h1 = if (p1.len >= 1) p1[0] else "0px";
        const v1 = if (p1.len >= 2) p1[1] else h1;
        const hs = if (std.mem.eql(u8, h0, h1)) h0 else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ h0, h1 }) catch h0);
        const vs = if (std.mem.eql(u8, v0, v1)) v0 else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ v0, v1 }) catch v0);
        return if (std.mem.eql(u8, hs, vs)) hs else (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ hs, vs }) catch hs);
    }
    if (std.mem.eql(u8, key, "border-color") || std.mem.eql(u8, key, "border-style") || std.mem.eql(u8, key, "border-width") ||
        std.mem.eql(u8, key, "scroll-margin") || std.mem.eql(u8, key, "scroll-padding") ||
        std.mem.eql(u8, key, "inset") || std.mem.eql(u8, key, "margin") || std.mem.eql(u8, key, "padding")) {
        return collapse4Join(nctx.alloc, vals);
    }
    if (std.mem.eql(u8, key, "list-style")) {
        if (std.mem.eql(u8, vals[0], "outside") && std.mem.eql(u8, vals[1], "none") && std.mem.eql(u8, vals[2], "outside")) return "outside outside";
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        if (!std.mem.eql(u8, vals[0], "outside")) out.append(nctx.alloc, vals[0]) catch {};
        if (!std.mem.eql(u8, vals[1], "none")) out.append(nctx.alloc, vals[1]) catch {};
        if (!std.mem.eql(u8, vals[2], "disc")) out.append(nctx.alloc, vals[2]) catch {};
        return if (out.items.len > 0) joinSlices(nctx.alloc, out.items, " ") else "outside";
    }
    if (std.mem.eql(u8, key, "font-variant")) {
        let all_normal = true;
        for (v of vals) if (!std.mem.eql(u8, v, "normal")) { all_normal = false; break; }
        if (all_normal) return "normal";
        if (std.mem.eql(u8, vals[0], "none")) {
            let rest_normal = true;
            for (v of vals[1..]) if (!std.mem.eql(u8, v, "normal")) { rest_normal = false; break; }
            return if (rest_normal) "none" else "";
        }
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (v of vals) if (!std.mem.eql(u8, v, "normal")) out.append(nctx.alloc, v) catch {};
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "background")) {
        const imgs = splitTopLevelComma(nctx.alloc, vals[0]);
        const poss = splitTopLevelComma(nctx.alloc, vals[1]);
        const sizes = splitTopLevelComma(nctx.alloc, vals[2]);
        const reps = splitTopLevelComma(nctx.alloc, vals[3]);
        const atts = splitTopLevelComma(nctx.alloc, vals[4]);
        const origs = splitTopLevelComma(nctx.alloc, vals[5]);
        const clips = splitTopLevelComma(nctx.alloc, vals[6]);
        const n = imgs.len;
        if (n == 0 || poss.len != n || sizes.len != n || reps.len != n || atts.len != n || origs.len != n || clips.len != n) return "";
        const col = vals[7];
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let i: usize = 0;
        while (i < n) : (i += 1) {
            let parts: std.ArrayListUnmanaged([]const u8) = .empty;
            const img = trimCss(imgs[i]);
            const pos = trimCss(poss[i]);
            const sz = trimCss(sizes[i]);
            const rep = trimCss(reps[i]);
            const att = trimCss(atts[i]);
            const orig = trimCss(origs[i]);
            const clip = trimCss(clips[i]);
            if (!std.mem.eql(u8, img, "none")) parts.append(nctx.alloc, img) catch {};
            if (!std.mem.eql(u8, pos, "0% 0%") || !std.mem.eql(u8, sz, "auto")) {
                if (!std.mem.eql(u8, sz, "auto")) {
                    parts.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ pos, sz }) catch pos) catch {};
                } else {
                    parts.append(nctx.alloc, pos) catch {};
                }
            }
            if (!std.mem.eql(u8, rep, "repeat")) parts.append(nctx.alloc, rep) catch {};
            if (!std.mem.eql(u8, att, "scroll")) parts.append(nctx.alloc, att) catch {};
            if (std.mem.eql(u8, orig, "border-box") && (std.mem.eql(u8, clip, "border-area") || std.mem.eql(u8, clip, "border-area text"))) {
                parts.append(nctx.alloc, clip) catch {};
            } else if (!std.mem.eql(u8, orig, "padding-box") || !std.mem.eql(u8, clip, "border-box")) {
                if (std.mem.eql(u8, orig, clip)) {
                    parts.append(nctx.alloc, orig) catch {};
                } else {
                    parts.append(nctx.alloc, orig) catch {};
                    parts.append(nctx.alloc, clip) catch {};
                }
            }
            if (i + 1 == n && col.len > 0 && !std.mem.eql(u8, col, "transparent") && !std.mem.eql(u8, col, "rgba(0, 0, 0, 0)")) {
                parts.append(nctx.alloc, col) catch {};
            }
            out.append(nctx.alloc, if (parts.items.len > 0) joinSlices(nctx.alloc, parts.items, " ") else "none") catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "container")) {
        return if (std.mem.eql(u8, vals[1], "normal")) vals[0] else (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ vals[0], vals[1] }) catch vals[0]);
    }
    if (std.mem.eql(u8, key, "border")) {
        if (!std.mem.eql(u8, vals[0], vals[3]) || !std.mem.eql(u8, vals[0], vals[6]) || !std.mem.eql(u8, vals[0], vals[9]) ||
            !std.mem.eql(u8, vals[1], vals[4]) || !std.mem.eql(u8, vals[1], vals[7]) || !std.mem.eql(u8, vals[1], vals[10]) ||
            !eqlIgnoreCase(vals[2], vals[5]) || !eqlIgnoreCase(vals[2], vals[8]) || !eqlIgnoreCase(vals[2], vals[11]) ||
            !std.mem.eql(u8, vals[12], "none") || !std.mem.eql(u8, vals[13], "100%") || !std.mem.eql(u8, vals[14], "1") ||
            !std.mem.eql(u8, vals[15], "0") || !std.mem.eql(u8, vals[16], "stretch")) {
            return "";
        }
        const cw = if (std.mem.eql(u8, vals[0], "medium") && (!std.mem.eql(u8, vals[1], "none") || !eqlIgnoreCase(vals[2], "currentcolor"))) "" else vals[0];
        const cst = if (std.mem.eql(u8, vals[1], "none") && (cw.len > 0 || !eqlIgnoreCase(vals[2], "currentcolor"))) "" else vals[1];
        const cc = if (eqlIgnoreCase(vals[2], "currentcolor")) "" else vals[2];
        let items: [3][]const u8 = [cw, cst, cc];
        const res = joinNonEmpty(nctx.alloc, items[0..], " ");
        return if (res.len > 0) res else "none";
    }
    if (std.mem.eql(u8, key, "border-block-start") || std.mem.eql(u8, key, "border-block-end") ||
        std.mem.eql(u8, key, "border-inline-start") || std.mem.eql(u8, key, "border-inline-end") ||
        std.mem.eql(u8, key, "border-top") || std.mem.eql(u8, key, "border-right") ||
        std.mem.eql(u8, key, "border-bottom") || std.mem.eql(u8, key, "border-left")) {
        const cw = if (std.mem.eql(u8, vals[0], "medium") && (!std.mem.eql(u8, vals[1], "none") || !eqlIgnoreCase(vals[2], "currentcolor"))) "" else vals[0];
        const cst = if (std.mem.eql(u8, vals[1], "none") && (cw.len > 0 || !eqlIgnoreCase(vals[2], "currentcolor"))) "" else vals[1];
        const cc = if (eqlIgnoreCase(vals[2], "currentcolor")) "" else vals[2];
        let items: [3][]const u8 = [cw, cst, cc];
        const res = joinNonEmpty(nctx.alloc, items[0..], " ");
        return if (res.len > 0) res else "none";
    }
    if (std.mem.eql(u8, key, "border-block") || std.mem.eql(u8, key, "border-inline")) {
        if (!std.mem.eql(u8, vals[0], vals[3]) || !std.mem.eql(u8, vals[1], vals[4]) || !std.mem.eql(u8, vals[2], vals[5])) return "";
        const cw = if (std.mem.eql(u8, vals[0], "medium") && (!std.mem.eql(u8, vals[1], "none") || !eqlIgnoreCase(vals[2], "currentcolor"))) "" else vals[0];
        const cst = if (std.mem.eql(u8, vals[1], "none") && (cw.len > 0 || !eqlIgnoreCase(vals[2], "currentcolor"))) "" else vals[1];
        const cc = if (eqlIgnoreCase(vals[2], "currentcolor")) "" else vals[2];
        let items: [3][]const u8 = [cw, cst, cc];
        const res = joinNonEmpty(nctx.alloc, items[0..], " ");
        return if (res.len > 0) res else "none";
    }
    if (std.mem.eql(u8, key, "mask")) {
        if (!std.mem.eql(u8, vals[8], "none") || !std.mem.eql(u8, vals[9], "0") || !std.mem.eql(u8, vals[10], "auto") ||
            !std.mem.eql(u8, vals[11], "0") || !std.mem.eql(u8, vals[12], "stretch")) return "";
        const imgs = splitTopLevelComma(nctx.alloc, vals[0]);
        const poss = splitTopLevelComma(nctx.alloc, vals[1]);
        const szs = splitTopLevelComma(nctx.alloc, vals[2]);
        const reps = splitTopLevelComma(nctx.alloc, vals[3]);
        const origs = splitTopLevelComma(nctx.alloc, vals[4]);
        const clips = splitTopLevelComma(nctx.alloc, vals[5]);
        const comps = splitTopLevelComma(nctx.alloc, vals[6]);
        const modes = splitTopLevelComma(nctx.alloc, vals[7]);
        const n = imgs.len;
        if (poss.len != n || szs.len != n || reps.len != n || origs.len != n || clips.len != n || comps.len != n || modes.len != n) return "";
        let out_layers: std.ArrayListUnmanaged([]const u8) = .empty;
        let i: usize = 0;
        while (i < n) : (i += 1) {
            const im = trimCss(imgs[i]);
            const po = trimCss(poss[i]);
            const sz = trimCss(szs[i]);
            const rp = trimCss(reps[i]);
            const og = trimCss(origs[i]);
            const cl = trimCss(clips[i]);
            const cp = trimCss(comps[i]);
            const md = trimCss(modes[i]);
            let parts: std.ArrayListUnmanaged([]const u8) = .empty;
            if (!std.mem.eql(u8, im, "none")) parts.append(nctx.alloc, im) catch {};
            if (!std.mem.eql(u8, po, "0% 0%") || !std.mem.eql(u8, sz, "auto")) {
                if (!std.mem.eql(u8, sz, "auto")) parts.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ po, sz }) catch po) catch {}
                else parts.append(nctx.alloc, po) catch {};
            }
            if (!std.mem.eql(u8, rp, "repeat")) parts.append(nctx.alloc, rp) catch {};
            if (std.mem.eql(u8, og, cl)) {
                if (!std.mem.eql(u8, og, "border-box")) parts.append(nctx.alloc, og) catch {};
            } else {
                if (std.mem.eql(u8, og, "border-box") && std.mem.eql(u8, cl, "no-clip")) parts.append(nctx.alloc, "no-clip") catch {}
                else { parts.append(nctx.alloc, og) catch {}; parts.append(nctx.alloc, cl) catch {}; }
            }
            if (!std.mem.eql(u8, cp, "add")) parts.append(nctx.alloc, cp) catch {};
            if (!std.mem.eql(u8, md, "match-source")) parts.append(nctx.alloc, md) catch {};
            out_layers.append(nctx.alloc, if (parts.items.len > 0) joinSlices(nctx.alloc, parts.items, " ") else "none") catch {};
        }
        return joinSlices(nctx.alloc, out_layers.items, ", ");
    }
    if (std.mem.eql(u8, key, "position-try")) {
        return if (std.mem.eql(u8, vals[0], "normal")) vals[1] else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch vals[1]);
    }
    if (std.mem.eql(u8, key, "grid-row") || std.mem.eql(u8, key, "grid-column")) {
        const s = vals[0];
        const e = vals[1];
        const ps = parseGridLine(nctx.alloc, s);
        const def_e = if (ps != null && ps.?.is_pure_ident) s else "auto";
        return if (std.mem.eql(u8, e, def_e)) s else (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ s, e }) catch s);
    }
    if (std.mem.eql(u8, key, "grid-area")) {
        const rs = vals[0];
        const cs = vals[1];
        const re = vals[2];
        const ce = vals[3];
        const prs = parseGridLine(nctx.alloc, rs);
        const pcs = parseGridLine(nctx.alloc, cs);
        const def_cs = if (prs != null && prs.?.is_pure_ident) rs else "auto";
        const def_re = if (prs != null && prs.?.is_pure_ident) rs else "auto";
        const def_ce = if (pcs != null && pcs.?.is_pure_ident) cs else "auto";
        if (!std.mem.eql(u8, ce, def_ce)) return std.fmt.allocPrint(nctx.alloc, "{s} / {s} / {s} / {s}", .{ rs, cs, re, ce }) catch rs;
        if (!std.mem.eql(u8, re, def_re)) return std.fmt.allocPrint(nctx.alloc, "{s} / {s} / {s}", .{ rs, cs, re }) catch rs;
        if (!std.mem.eql(u8, cs, def_cs)) return std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ rs, cs }) catch rs;
        return rs;
    }
    if (std.mem.eql(u8, key, "border-image")) {
        const src = vals[0];
        const slice = vals[1];
        const width = vals[2];
        const outset = vals[3];
        const rep = vals[4];
        if (std.mem.eql(u8, src, "none") && std.mem.eql(u8, slice, "100%") && std.mem.eql(u8, width, "1") && std.mem.eql(u8, outset, "0") && std.mem.eql(u8, rep, "stretch")) {
            return "none";
        }
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        if (!std.mem.eql(u8, src, "none")) out.append(nctx.alloc, src) catch {};
        if (!std.mem.eql(u8, slice, "100%") || !std.mem.eql(u8, width, "1") || !std.mem.eql(u8, outset, "0")) {
            let s: []const u8 = slice;
            if (!std.mem.eql(u8, outset, "0")) {
                const w_part = if (!std.mem.eql(u8, width, "1")) (std.fmt.allocPrint(nctx.alloc, " / {s}", .{ width }) catch "") else " /";
                s = std.fmt.allocPrint(nctx.alloc, "{s}{s} / {s}", .{ slice, w_part, outset }) catch slice;
            } else if (!std.mem.eql(u8, width, "1")) {
                s = std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ slice, width }) catch slice;
            }
            out.append(nctx.alloc, s) catch {};
        }
        if (!std.mem.eql(u8, rep, "stretch")) out.append(nctx.alloc, rep) catch {};
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "flex-flow")) {
        if (std.mem.eql(u8, vals[0], "row") && std.mem.eql(u8, vals[1], "nowrap")) return "row";
        if (std.mem.eql(u8, vals[0], "row")) return vals[1];
        if (std.mem.eql(u8, vals[1], "nowrap")) return vals[0];
        return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch vals[0];
    }
    if (std.mem.eql(u8, key, "text-emphasis")) {
        return if (std.mem.eql(u8, vals[1], "currentcolor")) vals[0] else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch vals[0]);
    }
    if (std.mem.eql(u8, key, "animation")) {
        if (!eqlIgnoreCase(vals[8], "auto") || !eqlIgnoreCase(vals[9], "normal") || !eqlIgnoreCase(vals[10], "normal")) return "";
        let split_vals: [8][]const []const u8 = undefined;
        let k: usize = 0;
        while (k < 8) : (k += 1) split_vals[k] = splitTopLevelComma(nctx.alloc, vals[k]);
        const n = split_vals[0].len;
        k = 1;
        while (k < 8) : (k += 1) if (split_vals[k].len != n) return "";
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let i: usize = 0;
        while (i < n) : (i += 1) {
            const du = split_vals[0][i];
            const tf = split_vals[1][i];
            const dl = split_vals[2][i];
            const it = split_vals[3][i];
            const dr = split_vals[4][i];
            const fl = split_vals[5][i];
            const pl = split_vals[6][i];
            const nm = split_vals[7][i];
            const nm_low = toLowerAlloc(nctx.alloc, nm);
            const nm_not_none = !std.mem.eql(u8, nm, "none");
            const is_tf_kw = std.mem.eql(u8, nm_low, "linear") || std.mem.eql(u8, nm_low, "ease") || std.mem.eql(u8, nm_low, "ease-in") || std.mem.eql(u8, nm_low, "ease-out") || std.mem.eql(u8, nm_low, "ease-in-out") || std.mem.eql(u8, nm_low, "step-start") || std.mem.eql(u8, nm_low, "step-end");
            const is_dir_kw = std.mem.eql(u8, nm_low, "normal") || std.mem.eql(u8, nm_low, "reverse") || std.mem.eql(u8, nm_low, "alternate") || std.mem.eql(u8, nm_low, "alternate-reverse");
            const is_fill_kw = std.mem.eql(u8, nm_low, "none") || std.mem.eql(u8, nm_low, "forwards") || std.mem.eql(u8, nm_low, "backwards") || std.mem.eql(u8, nm_low, "both");
            const is_play_kw = std.mem.eql(u8, nm_low, "running") || std.mem.eql(u8, nm_low, "paused");
            let parts: std.ArrayListUnmanaged([]const u8) = .empty;
            if ((!std.mem.eql(u8, du, "auto") && !std.mem.eql(u8, du, "0s")) || !std.mem.eql(u8, dl, "0s")) {
                parts.append(nctx.alloc, if (std.mem.eql(u8, du, "auto")) "0s" else du) catch {};
            }
            if (!std.mem.eql(u8, tf, "ease") || (nm_not_none && is_tf_kw)) parts.append(nctx.alloc, tf) catch {};
            if (!std.mem.eql(u8, dl, "0s")) parts.append(nctx.alloc, dl) catch {};
            if (!std.mem.eql(u8, it, "1") || (nm_not_none && std.mem.eql(u8, nm_low, "infinite"))) parts.append(nctx.alloc, it) catch {};
            if (!std.mem.eql(u8, dr, "normal") || (nm_not_none && is_dir_kw)) parts.append(nctx.alloc, dr) catch {};
            if (!std.mem.eql(u8, fl, "none") || (nm_not_none && is_fill_kw)) parts.append(nctx.alloc, fl) catch {};
            if (!std.mem.eql(u8, pl, "running") || (nm_not_none && is_play_kw)) parts.append(nctx.alloc, pl) catch {};
            if (nm_not_none) parts.append(nctx.alloc, nm) catch {};
            out.append(nctx.alloc, if (parts.items.len > 0) joinSlices(nctx.alloc, parts.items, " ") else "none") catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "transition")) {
        const p_arr = splitTopLevelComma(nctx.alloc, vals[0]);
        const d_arr = splitTopLevelComma(nctx.alloc, vals[1]);
        const t_arr = splitTopLevelComma(nctx.alloc, vals[2]);
        const dl_arr = splitTopLevelComma(nctx.alloc, vals[3]);
        const b_arr = splitTopLevelComma(nctx.alloc, vals[4]);
        const n = p_arr.len;
        if (d_arr.len != n || t_arr.len != n || dl_arr.len != n || b_arr.len != n) return "";
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let i: usize = 0;
        while (i < n) : (i += 1) {
            const pr = trimCss(p_arr[i]);
            const du = trimCss(d_arr[i]);
            const tf = trimCss(t_arr[i]);
            const dl = trimCss(dl_arr[i]);
            const bh = trimCss(b_arr[i]);
            let parts: std.ArrayListUnmanaged([]const u8) = .empty;
            if (!std.mem.eql(u8, pr, "all")) parts.append(nctx.alloc, pr) catch {};
            if (!std.mem.eql(u8, du, "0s") || !std.mem.eql(u8, dl, "0s")) parts.append(nctx.alloc, du) catch {};
            if (!std.mem.eql(u8, tf, "ease")) parts.append(nctx.alloc, tf) catch {};
            if (!std.mem.eql(u8, dl, "0s")) parts.append(nctx.alloc, dl) catch {};
            if (!std.mem.eql(u8, bh, "normal")) parts.append(nctx.alloc, bh) catch {};
            out.append(nctx.alloc, if (parts.items.len > 0) joinSlices(nctx.alloc, parts.items, " ") else "all") catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "white-space")) {
        return normalizeCssSpecifiedValue(nctx, "white-space", std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch "");
    }
    if (std.mem.eql(u8, key, "text-spacing")) {
        if (std.mem.eql(u8, vals[0], "auto") && std.mem.eql(u8, vals[1], "auto")) return "auto";
        return normalizeCssSpecifiedValue(nctx, "text-spacing", std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch "");
    }
    if (std.mem.eql(u8, key, "text-wrap")) {
        if (std.mem.eql(u8, vals[0], "wrap") && std.mem.eql(u8, vals[1], "auto")) return "wrap";
        if (std.mem.eql(u8, vals[0], "wrap")) return vals[1];
        if (std.mem.eql(u8, vals[1], "auto")) return vals[0];
        return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch vals[0];
    }
    if (std.mem.eql(u8, key, "outline")) {
        const oc = if (eqlIgnoreCase(vals[0], "currentcolor") || eqlIgnoreCase(vals[0], "invert")) "" else vals[0];
        const ost = if (std.mem.eql(u8, vals[1], "none")) "" else vals[1];
        const ow = if (std.mem.eql(u8, vals[2], "medium")) "" else vals[2];
        let items: [3][]const u8 = [oc, ost, ow];
        const res = joinNonEmpty(nctx.alloc, items[0..], " ");
        return if (res.len > 0) res else "none";
    }
    if (std.mem.eql(u8, key, "column-rule") || std.mem.eql(u8, key, "row-rule") || std.mem.eql(u8, key, "rule")) {
        const cw = if (std.mem.eql(u8, vals[0], "medium") && (!std.mem.eql(u8, vals[1], "none") || !eqlIgnoreCase(vals[2], "currentcolor"))) "" else vals[0];
        const cst = if (std.mem.eql(u8, vals[1], "none") && (cw.len > 0 || !eqlIgnoreCase(vals[2], "currentcolor"))) "" else vals[1];
        const cc = if (eqlIgnoreCase(vals[2], "currentcolor")) "" else vals[2];
        let items: [3][]const u8 = [cw, cst, cc];
        const res = joinNonEmpty(nctx.alloc, items[0..], " ");
        return if (res.len > 0) res else "medium";
    }
    if (std.mem.eql(u8, key, "font")) {
        const f_st = vals[0];
        const f_var = vals[1];
        const f_wt = vals[2];
        const f_str = vals[3];
        const f_sz = vals[4];
        const f_lh = vals[5];
        const f_fam = vals[6];
        for (v of vals) {
            if (isCssWideKeyword(v) || eqlIgnoreCase(v, "revert-rule")) return "";
        }
        for (fv_extra of vals[7..13]) {
            if (fv_extra.len > 0 && !std.mem.eql(u8, fv_extra, "normal")) return "";
        }
        if (!std.mem.eql(u8, f_var, "normal") && !std.mem.eql(u8, f_var, "small-caps")) return "";
        let parts: std.ArrayListUnmanaged([]const u8) = .empty;
        if (!std.mem.eql(u8, f_st, "normal")) parts.append(nctx.alloc, f_st) catch {};
        if (!std.mem.eql(u8, f_var, "normal")) parts.append(nctx.alloc, f_var) catch {};
        if (!std.mem.eql(u8, f_wt, "normal")) parts.append(nctx.alloc, f_wt) catch {};
        if (!std.mem.eql(u8, f_str, "normal")) parts.append(nctx.alloc, f_str) catch {};
        if (f_sz.len == 0 && parts.items.len == 0 && std.mem.eql(u8, f_lh, "normal")) {
            return f_fam;
        }
        if (!std.mem.eql(u8, f_lh, "normal")) {
            parts.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ f_sz, f_lh }) catch f_sz) catch {};
        } else {
            parts.append(nctx.alloc, f_sz) catch {};
        }
        parts.append(nctx.alloc, f_fam) catch {};
        return joinSlices(nctx.alloc, parts.items, " ");
    }
    if (std.mem.eql(u8, key, "columns")) {
        const cw = vals[0];
        const cc = vals[1];
        const ch = vals[2];
        const wrap = vals[3];
        if (!std.mem.eql(u8, wrap, "auto")) return "";
        const left = if (std.mem.eql(u8, cw, "auto") && std.mem.eql(u8, cc, "auto")) "auto"
            else if (std.mem.eql(u8, cw, "auto")) cc
            else if (std.mem.eql(u8, cc, "auto")) cw
            else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ cw, cc }) catch cw);
        return if (std.mem.eql(u8, ch, "auto")) left else (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ left, ch }) catch left);
    }
    if (std.mem.eql(u8, key, "offset")) {
        const pos = vals[0];
        const pth = vals[1];
        const dist = vals[2];
        const rot = vals[3];
        const anc = vals[4];
        let path_group: std.ArrayListUnmanaged([]const u8) = .empty;
        if (!std.mem.eql(u8, pth, "none")) {
            path_group.append(nctx.alloc, pth) catch {};
            if (!std.mem.eql(u8, dist, "0px")) path_group.append(nctx.alloc, dist) catch {};
            if (!std.mem.eql(u8, rot, "auto")) path_group.append(nctx.alloc, rot) catch {};
        } else if (!std.mem.eql(u8, dist, "0px") || !std.mem.eql(u8, rot, "auto")) {
            return "";
        }
        let left_parts: std.ArrayListUnmanaged([]const u8) = .empty;
        if (!std.mem.eql(u8, pos, "normal")) left_parts.append(nctx.alloc, pos) catch {};
        for (pg of path_group.items) left_parts.append(nctx.alloc, pg) catch {};
        const left = if (left_parts.items.len > 0) joinSlices(nctx.alloc, left_parts.items, " ") else "none";
        return if (!std.mem.eql(u8, anc, "auto")) (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ left, anc }) catch left) else left;
    }
    if (std.mem.eql(u8, key, "animation-range")) {
        const rs_arr = splitTopLevelComma(nctx.alloc, vals[0]);
        const re_arr = splitTopLevelComma(nctx.alloc, vals[1]);
        const n = @max(rs_arr.len, re_arr.len);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        let i: usize = 0;
        while (i < n) : (i += 1) {
            const rs = trimCss(rs_arr[i % rs_arr.len]);
            const re = trimCss(re_arr[i % re_arr.len]);
            const rs_toks = splitCssTokens(nctx.alloc, rs);
            const re_toks = splitCssTokens(nctx.alloc, re);
            const rs_range = if (rs_toks.len >= 1 && isAnimRangeName(toLowerAlloc(nctx.alloc, rs_toks[0]))) toLowerAlloc(nctx.alloc, rs_toks[0]) else "";
            if (std.mem.eql(u8, rs, "normal") && std.mem.eql(u8, re, "normal")) {
                out.append(nctx.alloc, "normal") catch {};
            } else if (std.mem.eql(u8, re, "normal") && rs_range.len == 0 && rs_toks.len == 1) {
                out.append(nctx.alloc, rs) catch {};
            } else if (rs_range.len > 0 && rs_toks.len == 1 && ((re_toks.len == 1 && eqlIgnoreCase(re_toks[0], rs_range)) || (re_toks.len == 2 && eqlIgnoreCase(re_toks[0], rs_range) && std.mem.eql(u8, re_toks[1], "100%")))) {
                out.append(nctx.alloc, rs) catch {};
            } else {
                out.append(nctx.alloc, std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ rs, re }) catch rs) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    return joinSlices(nctx.alloc, vals, " ");
}

// ============================================================================
// QuickJS C-ABI Entry Points & Registration
// ============================================================================

@c fn qjs_canonicalizeDisplayValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const arg0 = unsafe { argv[0] };
    if (arg0.tag == JS_TAG_UNDEFINED || arg0.tag == JS_TAG_NULL) return jsNewString(ctx, "");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const raw = jsValToAllocSlice(ctx, arg0, alloc) ?? return jsNewString(ctx, "");
    return jsNewString(ctx, canonicalizeDisplayValue(alloc, raw));
}

@c fn qjs_normalizeCssSpecifiedValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const arg0 = unsafe { argv[0] };
    const arg1 = unsafe { argv[1] };
    if (arg1.tag == JS_TAG_UNDEFINED || arg1.tag == JS_TAG_NULL) return JS_DupValue(ctx, arg1);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const key = jsValToAllocSlice(ctx, arg0, alloc) ?? return JS_DupValue(ctx, arg1);
    const raw = jsValToAllocSlice(ctx, arg1, alloc) ?? return JS_DupValue(ctx, arg1);
    if (raw.len == 0 || startsWithIgnoreCase(key, "--")) return JS_DupValue(ctx, arg1);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const nctx = NormCtx{ ctx: ctx, global_obj: g, alloc: alloc };
    return jsNewString(ctx, normalizeCssSpecifiedValue(nctx, key, raw));
}

@c fn qjs_expandCssShorthand(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const arg0 = unsafe { argv[0] };
    const arg1 = unsafe { argv[1] };
    if (arg0.tag != JS_TAG_STRING || arg1.tag != JS_TAG_STRING) return jsNull();
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const key = jsValToAllocSlice(ctx, arg0, alloc) ?? return jsNull();
    const norm_v = jsValToAllocSlice(ctx, arg1, alloc) ?? return jsNull();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const nctx = NormCtx{ ctx: ctx, global_obj: g, alloc: alloc };
    let pair_list: std.ArrayListUnmanaged([2][]const u8) = .empty;
    if (!expandCssShorthand(nctx, key, norm_v, &pair_list)) return jsNull();
    const pairs = pair_list.items;
    const arr = JS_NewArray(ctx);
    let idx: usize = 0;
    while (idx < pairs.len) : (idx += 1) {
        const pr = pairs[idx];
        const pair_arr = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, pair_arr, 0, jsNewString(ctx, pr[0]));
        * = JS_SetPropertyUint32(ctx, pair_arr, 1, jsNewString(ctx, pr[1]));
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(idx)), pair_arr);
    }
    return arr;
}

@c fn qjs_serializeExpandedShorthand(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNewString(ctx, "");
    const arg0 = unsafe { argv[0] };
    const arg1 = unsafe { argv[1] };
    if (arg0.tag != JS_TAG_STRING || !JS_IsFunction(ctx, arg1)) return jsNewString(ctx, "");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const key = jsValToAllocSlice(ctx, arg0, alloc) ?? return jsNewString(ctx, "");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const nctx = NormCtx{ ctx: ctx, global_obj: g, alloc: alloc };
    const lhs = getShorthandLonghands(key) ?? return jsNewString(ctx, "");
    let val_list: std.ArrayListUnmanaged([]const u8) = .empty;
    let li: usize = 0;
    while (li < lhs.len) : (li += 1) {
        if (!callGetValAppend(nctx, key, arg1, lhs[li], &val_list)) return jsNewString(ctx, "");
    }
    return jsNewString(ctx, serializeExpandedShorthandVals(nctx, key, val_list.items));
}

pub fn registerCssomNormHelpers(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_canonicalizeDisplayValue", qjs_canonicalizeDisplayValue, 1);
    defineMethod(ctx, global, "__capsurf_canonicalizeDisplay", qjs_canonicalizeDisplayValue, 1);
    defineMethod(ctx, global, "__capsurf_normalizeCssSpecifiedValue", qjs_normalizeCssSpecifiedValue, 2);
    defineMethod(ctx, global, "__capsurf_normalizeCssValue", qjs_normalizeCssSpecifiedValue, 2);
    defineMethod(ctx, global, "__capsurf_expandCssShorthand", qjs_expandCssShorthand, 2);
    defineMethod(ctx, global, "__capsurf_expandShorthand", qjs_expandCssShorthand, 2);
    defineMethod(ctx, global, "__capsurf_serializeExpandedShorthand", qjs_serializeExpandedShorthand, 2);
    defineMethod(ctx, global, "__capsurf_serializeShorthand", qjs_serializeExpandedShorthand, 2);
}
