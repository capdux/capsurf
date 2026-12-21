// src/js/impl/css_values_valid_impl.cp
// Native CP implementation of isValidCssValue(prop, value) from src/js/shim/cssom.js (L1212-5676).

import { CssColor } from "cap:css";
import {
    JSRuntime,
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_IsFunction,
    JS_Call,
    JS_FreeValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    jsBool,
    jsToBool,
    jsInt,
    jsNewString,
    jsIsException,
    defineMethod,
} from "../qjs_engine.cp";

// =========================================================================
// 1. Context & QJS Bridge Helpers
// =========================================================================

struct CssValCtx {
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
}

fn isCssWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn trimCss(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn isAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn isDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn isHexDigit(c: u8): bool {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

fn isIdentChar(c: u8): bool {
    return isAlpha(c) || isDigit(c) || c == '_' || c == '-';
}

fn toLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn toLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []u8 {
    let out = alloc.alloc(u8, s.len) catch return "";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = toLowerAscii(s[i]);
    }
    return out;
}

fn eqlIgnoreCase(a: []const u8, b: []const u8): bool {
    return std.ascii.eqlIgnoreCase(a, b);
}

fn startsWith(s: []const u8, pfx: []const u8): bool {
    return std.mem.startsWith(u8, s, pfx);
}

fn endsWith(s: []const u8, sfx: []const u8): bool {
    return std.mem.endsWith(u8, s, sfx);
}

fn startsWithIgnoreCase(s: []const u8, pfx: []const u8): bool {
    return s.len >= pfx.len && std.ascii.eqlIgnoreCase(s[0..pfx.len], pfx);
}

fn endsWithIgnoreCase(s: []const u8, sfx: []const u8): bool {
    return s.len >= sfx.len && std.ascii.eqlIgnoreCase(s[s.len - sfx.len ..], sfx);
}

fn containsStr(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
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

fn containsWordIgnoreCase(hay: []const u8, word: []const u8): bool {
    if (word.len == 0 || hay.len < word.len) return false;
    let i: usize = 0;
    while (i + word.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + word.len], word)) {
            const left_ok = i == 0 || !isIdentChar(hay[i - 1]);
            const right_ok = i + word.len == hay.len || !isIdentChar(hay[i + word.len]);
            if (left_ok && right_ok) return true;
        }
    }
    return false;
}

fn containsFuncIgnoreCase(hay: []const u8, fn_name: []const u8): bool {
    if (hay.len < fn_name.len + 1) return false;
    let i: usize = 0;
    while (i + fn_name.len < hay.len) : (i += 1) {
        if (hay[i + fn_name.len] == '(' && std.ascii.eqlIgnoreCase(hay[i .. i + fn_name.len], fn_name)) {
            if (i == 0 || !isIdentChar(hay[i - 1])) return true;
        }
    }
    return false;
}

fn startsWithAnyFuncIgnoreCase(s: []const u8, names: []const []const u8): bool {
    for (nm of names) {
        if (s.len > nm.len && s[nm.len] == '(' && std.ascii.eqlIgnoreCase(s[0..nm.len], nm)) {
            return true;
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

fn callGlobalBool1(vctx: CssValCtx, fn_name: [*c]const u8, a0: []const u8): bool? {
    const f = JS_GetPropertyStr(vctx.ctx, vctx.global_obj, fn_name);
    defer JS_FreeValue(vctx.ctx, f);
    if (!JS_IsFunction(vctx.ctx, f)) return null;
    let args: [1]JSValue = [jsNewString(vctx.ctx, a0)];
    defer JS_FreeValue(vctx.ctx, args[0]);
    const res = JS_Call(vctx.ctx, f, vctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(vctx.ctx, res);
    if (jsIsException(res)) return false;
    return jsToBool(vctx.ctx, res);
}

fn callGlobalBool1Bool(vctx: CssValCtx, fn_name: [*c]const u8, a0: []const u8, a1: bool): bool? {
    const f = JS_GetPropertyStr(vctx.ctx, vctx.global_obj, fn_name);
    defer JS_FreeValue(vctx.ctx, f);
    if (!JS_IsFunction(vctx.ctx, f)) return null;
    let args: [2]JSValue = [jsNewString(vctx.ctx, a0), jsBool(a1)];
    defer JS_FreeValue(vctx.ctx, args[0]);
    const res = JS_Call(vctx.ctx, f, vctx.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(vctx.ctx, res);
    if (jsIsException(res)) return false;
    return jsToBool(vctx.ctx, res);
}

fn callGlobalBool1Bool2(vctx: CssValCtx, fn_name: [*c]const u8, a0: []const u8, a1: bool, a2: bool): bool? {
    const f = JS_GetPropertyStr(vctx.ctx, vctx.global_obj, fn_name);
    defer JS_FreeValue(vctx.ctx, f);
    if (!JS_IsFunction(vctx.ctx, f)) return null;
    let args: [3]JSValue = [jsNewString(vctx.ctx, a0), jsBool(a1), jsBool(a2)];
    defer JS_FreeValue(vctx.ctx, args[0]);
    const res = JS_Call(vctx.ctx, f, vctx.global_obj, 3, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(vctx.ctx, res);
    if (jsIsException(res)) return false;
    return jsToBool(vctx.ctx, res);
}

fn callGlobalBool1Int(vctx: CssValCtx, fn_name: [*c]const u8, a0: []const u8, a1: i32): bool? {
    const f = JS_GetPropertyStr(vctx.ctx, vctx.global_obj, fn_name);
    defer JS_FreeValue(vctx.ctx, f);
    if (!JS_IsFunction(vctx.ctx, f)) return null;
    let args: [2]JSValue = [jsNewString(vctx.ctx, a0), jsInt(a1)];
    defer JS_FreeValue(vctx.ctx, args[0]);
    const res = JS_Call(vctx.ctx, f, vctx.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(vctx.ctx, res);
    if (jsIsException(res)) return false;
    return jsToBool(vctx.ctx, res);
}

fn isValidColorBlendMode(t: []const u8): bool {
    const BLEND_MODES: [16][]const u8 = [
        "normal", "multiply", "screen", "overlay", "darken", "lighten",
        "color-dodge", "color-burn", "hard-light", "soft-light",
        "difference", "exclusion", "hue", "saturation", "color", "luminosity",
    ];
    return inStringListIgnoreCase(t, BLEND_MODES[0..]);
}

fn isValidColorLayers(vctx: CssValCtx, t: []const u8): bool {
    if (!startsWithIgnoreCase(t, "color-layers(") || !endsWith(t, ")")) return false;
    const inner = trimCss(t[13 .. t.len - 1]);
    if (inner.len == 0) return false;
    const parts = splitTopLevelComma(vctx.alloc, inner);
    if (parts.len == 0) return false;
    let start_idx: usize = 0;
    const p0 = trimCss(parts[0]);
    if (p0.len == 0) return false;
    if (isValidColorBlendMode(p0)) {
        if (parts.len < 2) return false;
        start_idx = 1;
    }
    let idx: usize = start_idx;
    while (idx < parts.len) : (idx += 1) {
        const pi = trimCss(parts[idx]);
        if (pi.len == 0) return false;
        if (!isValidColor(vctx, pi)) return false;
    }
    return true;
}

fn rewriteClampInColorForValidation(alloc: std.mem.Allocator, raw: []const u8): ([]const u8)? {
    if (!containsFuncIgnoreCase(raw, "clamp")) return null;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    let changed = false;
    while (i < raw.len) {
        if (i + 6 <= raw.len && eqlIgnoreCase(raw[i .. i + 6], "clamp(") && (i == 0 || !isIdentChar(raw[i - 1]))) {
            let d: i32 = 1;
            let j: usize = i + 6;
            while (j < raw.len && d > 0) : (j += 1) {
                if (raw[j] == '(') d += 1
                else if (raw[j] == ')') d -= 1;
            }
            if (d != 0) return null;
            const inner = raw[i + 6 .. j - 1];
            const parts = splitTopLevelComma(alloc, inner);
            if (parts.len != 3) return null;
            const p0 = trimCss(parts[0]);
            const p1 = trimCss(parts[1]);
            const p2 = trimCss(parts[2]);
            if (p0.len == 0 || p1.len == 0 || p2.len == 0) return null;
            if (eqlIgnoreCase(p1, "none")) return null;
            // Reject length/time/angle units in color channel clamp()
            let pi: usize = 0;
            while (pi < 3) : (pi += 1) {
                const pt = trimCss(parts[pi]);
                if (containsWordIgnoreCase(pt, "px") || containsWordIgnoreCase(pt, "em") ||
                    containsWordIgnoreCase(pt, "rem") || containsWordIgnoreCase(pt, "vh") ||
                    containsWordIgnoreCase(pt, "vw") || containsWordIgnoreCase(pt, "ms")) {
                    return null;
                }
            }
            out.appendSlice(alloc, "calc(") catch return null;
            out.appendSlice(alloc, p1) catch return null;
            out.append(alloc, ')') catch return null;
            changed = true;
            i = j;
            continue;
        }
        out.append(alloc, raw[i]) catch return null;
        i += 1;
    }
    return if (changed) out.items else null;
}

fn rewriteRandomInColorForValidation(alloc: std.mem.Allocator, raw: []const u8): ([]const u8)? {
    if (!containsFuncIgnoreCase(raw, "random")) return null;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    let changed = false;
    while (i < raw.len) {
        if (i + 7 <= raw.len && eqlIgnoreCase(raw[i .. i + 7], "random(") && (i == 0 || !isIdentChar(raw[i - 1]))) {
            let d: i32 = 1;
            let j: usize = i + 7;
            while (j < raw.len && d > 0) : (j += 1) {
                if (raw[j] == '(') d += 1
                else if (raw[j] == ')') d -= 1;
            }
            if (d != 0) return null;
            const inner = raw[i + 7 .. j - 1];
            const parts = splitTopLevelComma(alloc, inner);
            if (parts.len < 2) return null;
            let val_idx: usize = 0;
            const p0 = trimCss(parts[0]);
            if (startsWithIgnoreCase(p0, "fixed") ||
                startsWithIgnoreCase(p0, "element-shared") ||
                startsWithIgnoreCase(p0, "per-element") ||
                startsWithIgnoreCase(p0, "match-element") ||
                startsWith(p0, "--")) {
                val_idx = 1;
            }
            if (parts.len - val_idx < 2) return null;
            const min_part = trimCss(parts[val_idx]);
            const max_part = trimCss(parts[val_idx + 1]);
            if (min_part.len == 0 || max_part.len == 0) return null;
            out.appendSlice(alloc, "calc(") catch return null;
            out.appendSlice(alloc, min_part) catch return null;
            out.append(alloc, ')') catch return null;
            changed = true;
            i = j;
            continue;
        }
        out.append(alloc, raw[i]) catch return null;
        i += 1;
    }
    return if (changed) out.items else null;
}

fn isValidColor(vctx: CssValCtx, tok: []const u8): bool {
    const t = trimCss(tok);
    if (t.len == 0) return false;
    if (startsWithIgnoreCase(t, "color-layers(") && endsWith(t, ")")) {
        return isValidColorLayers(vctx, t);
    }
    const is_comma_invalid = (startsWithIgnoreCase(t, "rgb(") || startsWithIgnoreCase(t, "rgba(") ||
        startsWithIgnoreCase(t, "hsl(") || startsWithIgnoreCase(t, "hsla(") ||
        startsWithIgnoreCase(t, "color(") || startsWithIgnoreCase(t, "hwb(") ||
        startsWithIgnoreCase(t, "lab(") || startsWithIgnoreCase(t, "lch(") ||
        startsWithIgnoreCase(t, "oklab(") || startsWithIgnoreCase(t, "oklch(")) &&
        std.mem.indexOfScalar(u8, t, ',') != null;
    if (!is_comma_invalid && CssColor.parse(t) != null) return true;
    if (containsFuncIgnoreCase(t, "sibling-index") || containsFuncIgnoreCase(t, "sibling-count")) {
        let ci: usize = 0;
        while (ci + 5 <= t.len) : (ci += 1) {
            if (eqlIgnoreCase(t[ci .. ci + 5], "calc(") && (ci == 0 || !isIdentChar(t[ci - 1]))) {
                let d: i32 = 1;
                let j: usize = ci + 5;
                while (j < t.len && d > 0) : (j += 1) {
                    if (t[j] == '(') d += 1
                    else if (t[j] == ')') d -= 1;
                }
                if (d == 0) {
                    const mres = checkMathExprDim(vctx.alloc, t[ci..j]);
                    if (!mres.ok || mres.dim == .length || mres.dim == .time) return false;
                }
            }
        }
    }
    if (r := callGlobalBool1(vctx, "__capsurf_isValidColor", t)) {
        if (r) return true;
    }
    if (rewritten := rewriteClampInColorForValidation(vctx.alloc, t)) {
        if (r2 := callGlobalBool1(vctx, "__capsurf_isValidColor", rewritten)) {
            if (r2) return true;
        }
    }
    if (rewritten_rand := rewriteRandomInColorForValidation(vctx.alloc, t)) {
        if (r3 := callGlobalBool1(vctx, "__capsurf_isValidColor", rewritten_rand)) return r3;
    }
    return false;
}

// =========================================================================
// 2. Tokenizers & Number / Unit Scanners
// =========================================================================

fn splitCssTokens(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let buf: std.ArrayListUnmanaged(u8) = .empty;
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            buf.append(alloc, ch) catch return [];
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                buf.append(alloc, s[i]) catch return [];
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            buf.append(alloc, ch) catch return [];
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            buf.append(alloc, ch) catch return [];
            if (isHexDigit(s[i + 1])) {
                let hex_count: usize = 0;
                while (i + 1 < s.len && hex_count < 6 && isHexDigit(s[i + 1])) {
                    i += 1;
                    buf.append(alloc, s[i]) catch return [];
                    hex_count += 1;
                }
                if (i + 1 < s.len && isCssWs(s[i + 1])) {
                    i += 1;
                    buf.append(alloc, s[i]) catch return [];
                }
            } else {
                i += 1;
                buf.append(alloc, s[i]) catch return [];
            }
            continue;
        }
        if (ch == '(') depth += 1
        else if (ch == ')' && depth > 0) depth -= 1;
        if (depth == 0 && isCssWs(ch)) {
            if (buf.items.len > 0) {
                list.append(alloc, buf.toOwnedSlice(alloc) catch return []) catch return [];
            }
        } else {
            buf.append(alloc, ch) catch return [];
        }
    }
    if (buf.items.len > 0) {
        list.append(alloc, buf.toOwnedSlice(alloc) catch return []) catch return [];
    }
    return list.items;
}

fn splitTopLevelComma(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let start: usize = 0;
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            continue;
        }
        if (ch == '(' || ch == '[' || ch == '{') depth += 1
        else if ((ch == ')' || ch == ']' || ch == '}') && depth > 0) depth -= 1
        else if (ch == ',' && depth == 0) {
            list.append(alloc, trimCss(s[start..i])) catch return [];
            start = i + 1;
        }
    }
    list.append(alloc, trimCss(s[start..])) catch return [];
    return list.items;
}

fn splitTopLevelSlash(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let start: usize = 0;
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            continue;
        }
        if (ch == '(') depth += 1
        else if (ch == ')' && depth > 0) depth -= 1
        else if (ch == '/' && depth == 0) {
            list.append(alloc, trimCss(s[start..i])) catch return [];
            start = i + 1;
        }
    }
    list.append(alloc, trimCss(s[start..])) catch return [];
    return list.items;
}

fn joinTokens(alloc: std.mem.Allocator, toks: []const []const u8, sep: []const u8): []const u8 {
    return std.mem.join(alloc, sep, toks) catch "";
}

fn isQuotedString(s: []const u8): bool {
    if (s.len < 2) return false;
    const q = s[0];
    if (q != '"' && q != '\'') return false;
    let i: usize = 1;
    while (i < s.len) : (i += 1) {
        if (s[i] == '\\') {
            i += 1;
            continue;
        }
        if (s[i] == q) return i == s.len - 1;
    }
    return false;
}

// Parse number prefix: [+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?
// Returns end index of number part, or null if not a number.
fn scanNumberPrefix(s: []const u8): usize? {
    if (s.len == 0) return null;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    if (i >= s.len) return null;
    let has_digits = false;
    while (i < s.len && isDigit(s[i])) : (i += 1) has_digits = true;
    if (i < s.len && s[i] == '.') {
        i += 1;
        let frac_digits = false;
        while (i < s.len && isDigit(s[i])) : (i += 1) frac_digits = true;
        if (!has_digits && !frac_digits) return null;
        has_digits = true;
    }
    if (!has_digits) return null;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        let j = i + 1;
        if (j < s.len && (s[j] == '+' || s[j] == '-')) j += 1;
        if (j < s.len && isDigit(s[j])) {
            while (j < s.len && isDigit(s[j])) : (j += 1) {}
            i = j;
        }
    }
    return i;
}

fn parseFloatSlice(s: []const u8): f64? {
    const end = scanNumberPrefix(s) orelse return null;
    if (end != s.len) return null;
    return std.fmt.parseFloat(f64, s) catch null;
}

fn isPlainNumber(s: []const u8): bool {
    return parseFloatSlice(s) != null;
}

fn isNonNegNumber(s: []const u8): bool {
    if (s.len > 0 && s[0] == '-') return false;
    const v = parseFloatSlice(s) orelse return false;
    return v >= 0.0;
}

fn isSignedInt(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    if (i >= s.len) return false;
    while (i < s.len) : (i += 1) {
        if (!isDigit(s[i])) return false;
    }
    return true;
}

fn isPositiveInt(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+') i += 1;
    if (i >= s.len || s[i] < '1' || s[i] > '9') return false;
    i += 1;
    while (i < s.len) : (i += 1) {
        if (!isDigit(s[i])) return false;
    }
    return true;
}

fn isNonNegInt(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+') i += 1;
    if (i >= s.len) return false;
    while (i < s.len) : (i += 1) {
        if (!isDigit(s[i])) return false;
    }
    return true;
}

const EMPTY_STR_LIST: [0][]const u8 = [];
const SL_0: [6][]const u8 = ["initial", "inherit", "unset", "revert", "revert-layer", "default"];
const SL_1: [4][]const u8 = ["var", "attr", "anchor", "anchor-size"];
const SL_2: [7][]const u8 = ["calc", "min", "max", "clamp", "round", "mod", "rem"];
const SL_3: [4][]const u8 = ["dpi", "dpcm", "dppx", "x"];
const SL_4: [5][]const u8 = ["none", "left", "right", "inline-start", "inline-end"];
const SL_5: [6][]const u8 = ["none", "left", "right", "both", "inline-start", "inline-end"];
const SL_6: [3][]const u8 = ["visible", "hidden", "collapse"];
const SL_7: [5][]const u8 = ["static", "relative", "absolute", "fixed", "sticky"];
const SL_8: [2][]const u8 = ["content-box", "border-box"];
const SL_9: [6][]const u8 = ["normal", "break-all", "keep-all", "manual", "break-word", "auto-phrase"];
const SL_10: [3][]const u8 = ["none", "manual", "auto"];
const SL_11: [5][]const u8 = ["auto", "loose", "normal", "strict", "anywhere"];
const SL_12: [8][]const u8 = ["start", "end", "left", "right", "center", "justify", "match-parent", "justify-all"];
const SL_13: [7][]const u8 = ["start", "end", "left", "right", "center", "justify", "match-parent"];
const SL_14: [8][]const u8 = ["auto", "start", "end", "left", "right", "center", "justify", "match-parent"];
const SL_15: [5][]const u8 = ["auto", "none", "inter-word", "inter-character", "distribute"];
const SL_16: [6][]const u8 = ["none", "start", "end", "left", "right", "center"];
const SL_17: [7][]const u8 = ["normal", "auto", "space-all", "trim-both", "trim-all", "trim-start", "space-first"];
const SL_18: [2][]const u8 = ["auto", "inert"];
const SL_19: [2][]const u8 = ["wrap", "nowrap"];
const SL_20: [5][]const u8 = ["auto", "balance", "stable", "pretty", "avoid-orphans"];
const SL_21: [5][]const u8 = ["collapse", "preserve", "preserve-breaks", "preserve-spaces", "break-spaces"];
const SL_22: [2][]const u8 = ["nonzero", "evenodd"];
const SL_23: [2][]const u8 = ["luminance", "alpha"];
const SL_24: [2][]const u8 = ["auto", "none"];
const SL_25: [2][]const u8 = ["none", "auto"];
const SL_26: [3][]const u8 = ["auto", "normal", "none"];
const SL_27: [2][]const u8 = ["auto", "none"];
const SL_28: [5][]const u8 = ["auto", "avoid", "avoid-page", "avoid-column", "avoid-region"];
const SL_29: [2][]const u8 = ["slice", "clone"];
const SL_30: [5][]const u8 = ["solid", "double", "dotted", "dashed", "wavy"];
const SL_31: [3][]const u8 = ["auto", "none", "all"];
const SL_32: [4][]const u8 = ["row", "row-reverse", "column", "column-reverse"];
const SL_33: [3][]const u8 = ["nowrap", "wrap", "wrap-reverse"];
const SL_34: [2][]const u8 = ["normal", "dense"];
const SL_35: [3][]const u8 = ["auto", "balance", "balance-all"];
const SL_36: [2][]const u8 = ["none", "all"];
const SL_37: [5][]const u8 = ["content-box", "border-box", "fill-box", "stroke-box", "view-box"];
const SL_38: [2][]const u8 = ["flat", "preserve-3d"];
const SL_39: [2][]const u8 = ["visible", "hidden"];
const SL_40: [2][]const u8 = ["auto", "isolate"];
const SL_41: [2][]const u8 = ["auto", "fixed"];
const SL_42: [6][]const u8 = ["top", "bottom", "block-start", "block-end", "inline-start", "inline-end"];
const SL_43: [2][]const u8 = ["show", "hide"];
const SL_44: [2][]const u8 = ["collapse", "separate"];
const SL_45: [6][]const u8 = ["none", "both", "horizontal", "vertical", "block", "inline"];
const SL_46: [2][]const u8 = ["ltr", "rtl"];
const SL_47: [6][]const u8 = ["normal", "embed", "isolate", "bidi-override", "isolate-override", "plaintext"];
const SL_48: [5][]const u8 = ["horizontal-tb", "vertical-rl", "vertical-lr", "sideways-rl", "sideways-lr"];
const SL_49: [11][]const u8 = ["auto", "none", "visiblepainted", "visiblefill", "visiblestroke", "visible", "painted", "fill", "stroke", "all", "bounding-box"];
const SL_50: [5][]const u8 = ["auto", "text", "none", "contain", "all"];
const SL_51: [7][]const u8 = ["normal", "small-caps", "all-small-caps", "petite-caps", "all-petite-caps", "unicase", "titling-caps"];
const SL_52: [4][]const u8 = ["normal", "text", "emoji", "unicode"];
const SL_53: [3][]const u8 = ["normal", "sub", "super"];
const SL_54: [2][]const u8 = ["auto", "none"];
const SL_55: [3][]const u8 = ["auto", "none", "oblique-only"];
const SL_56: [2][]const u8 = ["auto", "none"];
const SL_57: [2][]const u8 = ["auto", "none"];
const SL_58: [2][]const u8 = ["inside", "outside"];
const SL_59: [2][]const u8 = ["auto", "smooth"];
const SL_60: [5][]const u8 = ["auto", "smooth", "high-quality", "crisp-edges", "pixelated"];
const SL_61: [13][]const u8 = ["none", "auto", "textfield", "menulist-button", "button", "checkbox", "listbox", "menulist", "meter", "progress-bar", "radio", "searchfield", "textarea"];
const SL_62: [4][]const u8 = ["normal", "discard", "collapse", "-webkit-legacy"];
const SL_63: [3][]const u8 = ["auto", "thin", "none"];
const SL_64: [2][]const u8 = ["fixed", "content"];
const SL_65: [3][]const u8 = ["auto", "nowrap", "wrap"];
const SL_66: [4][]const u8 = ["auto", "bar", "block", "underscore"];
const SL_67: [2][]const u8 = ["none", "auto"];
const SL_68: [3][]const u8 = ["visible", "auto", "hidden"];
const SL_69: [2][]const u8 = ["auto", "none"];
const SL_70: [2][]const u8 = ["normal", "always"];
const SL_71: [2][]const u8 = ["alpha", "luminance"];
const SL_72: [8][]const u8 = ["none", "default", "inherit", "initial", "unset", "revert", "revert-layer", "revert-rule"];
const SL_73: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_74: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_75: [8][]const u8 = ["auto", "span", "inherit", "initial", "unset", "revert", "revert-layer", "default"];
const SL_76: [9][]const u8 = ["calc", "min", "max", "clamp", "round", "mod", "rem", "abs", "sign"];
const SL_77: [4][]const u8 = ["normal", "bold", "bolder", "lighter"];
const SL_78: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_79: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_80: [5][]const u8 = ["initial", "inherit", "unset", "revert", "default"];
const SL_81: [6][]const u8 = ["linear-gradient", "radial-gradient", "conic-gradient", "repeating-linear-gradient", "repeating-radial-gradient", "repeating-conic-gradient"];
const SL_82: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_83: [12][]const u8 = ["linear-gradient", "radial-gradient", "conic-gradient", "repeating-linear-gradient", "repeating-radial-gradient", "repeating-conic-gradient", "image", "image-set", "-webkit-image-set", "cross-fade", "-webkit-linear-gradient", "-webkit-radial-gradient"];
const SL_84: [4][]const u8 = ["dpi", "dpcm", "dppx", "x"];
const SL_85: [4][]const u8 = ["pi", "e", "infinity", "nan"];
const SL_86: [7][]const u8 = ["sin", "cos", "tan", "pow", "sqrt", "log", "exp"];
const SL_87: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_88: [6][]const u8 = ["inherit", "initial", "unset", "revert", "revert-layer", "revert-rule"];
const SL_89: [5][]const u8 = ["auto", "block", "swap", "fallback", "optional"];
const SL_90: [6][]const u8 = ["lr", "lr-tb", "rl", "rl-tb", "tb", "tb-rl"];
const SL_91: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_92: [7][]const u8 = ["normal", "source-order", "flex-visual", "flex-flow", "grid-rows", "grid-columns", "grid-order"];
const SL_93: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_94: [4][]const u8 = ["none", "trim-start", "trim-end", "trim-both"];
const SL_95: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_96: [8][]const u8 = ["calc", "min", "max", "clamp", "round", "mod", "rem", "progress"];
const SL_97: [7][]const u8 = ["calc", "min", "max", "clamp", "round", "mod", "rem"];
const SL_98: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_99: [7][]const u8 = ["calc", "min", "max", "clamp", "var", "env", "progress"];
const SL_100: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_101: [6][]const u8 = ["content", "auto", "min-content", "max-content", "fit-content", "stretch"];
const SL_102: [25][]const u8 = ["calc", "min", "max", "clamp", "round", "mod", "rem", "abs", "sign", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt", "hypot", "log", "exp", "var", "env", "sibling-index", "sibling-count"];
const SL_INTERP_SIZE: [2][]const u8 = ["numeric-only", "allow-keywords"];
const SL_103: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_104: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_105: [22][]const u8 = ["calc", "min", "max", "clamp", "round", "mod", "rem", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt", "hypot", "log", "exp", "abs", "sign", "progress"];
const SL_106: [7][]const u8 = ["calc", "min", "max", "clamp", "var", "env", "progress"];
const SL_107: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_108: [6][]const u8 = ["auto", "content", "min-content", "max-content", "fit-content", "stretch"];
const SL_109: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_110: [24][]const u8 = ["calc", "min", "max", "clamp", "round", "mod", "rem", "abs", "sign", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt", "hypot", "log", "exp", "var", "env", "progress"];
const SL_111: [5][]const u8 = ["center", "start", "end", "flex-start", "flex-end"];
const SL_112: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_113: [10][]const u8 = ["ray", "path", "shape", "url", "inset", "circle", "ellipse", "polygon", "xywh", "rect"];
const SL_114: [23][]const u8 = ["calc", "min", "max", "clamp", "round", "mod", "rem", "abs", "sign", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt", "hypot", "log", "exp", "var", "env"];
const SL_115: [23][]const u8 = ["calc", "min", "max", "clamp", "round", "mod", "rem", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt", "hypot", "log", "exp", "abs", "sign", "calc-mix", "progress"];
const SL_116: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_117: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_118: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_119: [4][]const u8 = ["add", "subtract", "intersect", "exclude"];
const SL_120: [4][]const u8 = ["mixed", "upright", "sideways", "sideways-right"];
const SL_121: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_122: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_123: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_124: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_125: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_128: [5][]const u8 = ["calc", "min", "max", "clamp", "sign"];
const SL_129: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_130: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_131: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_132: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_133: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_134: [3][]const u8 = ["cubic-bezier", "steps", "linear"];
const SL_135: [6][]const u8 = ["initial", "inherit", "unset", "revert", "revert-layer", "default"];
const SL_136: [3][]const u8 = ["cubic-bezier", "steps", "linear"];
const SL_137: [9][]const u8 = ["calc", "min", "max", "clamp", "var", "env", "sign", "sibling-index", "sibling-count"];
const SL_138: [9][]const u8 = ["calc", "min", "max", "clamp", "var", "env", "sign", "sibling-index", "sibling-count"];
const SL_139: [9][]const u8 = ["calc", "min", "max", "clamp", "var", "env", "sign", "sibling-index", "sibling-count"];
const SL_140: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_141: [5][]const u8 = ["auto", "balance", "stable", "pretty", "avoid-orphans"];
const SL_142: [4][]const u8 = ["none", "all", "start", "end"];
const SL_143: [7][]const u8 = ["auto", "inherit", "initial", "unset", "revert", "revert-layer", "default"];
const SL_144: [6][]const u8 = ["auto", "inherit", "initial", "unset", "revert", "revert-layer"];
const SL_145: [4][]const u8 = ["none", "block", "block-start", "block-end"];
const SL_146: [4][]const u8 = ["space-around", "start", "center", "space-between"];
const SL_147: [3][]const u8 = ["separate", "merge", "auto"];
const SL_148: [3][]const u8 = ["auto", "spaces", "none"];
const SL_149: [4][]const u8 = ["over", "under", "inter-character", "alternate"];
const SL_150: [4][]const u8 = ["auto", "center", "start", "end"];
const SL_151: [3][]const u8 = ["margin-box", "padding-box", "content-box"];
const SL_152: [3][]const u8 = ["up", "down", "nearest"];
const SL_153: [9][]const u8 = ["baseline", "text-bottom", "alphabetic", "ideographic", "middle", "central", "mathematical", "text-top", "hanging"];
const SL_154: [5][]const u8 = ["sub", "super", "top", "center", "bottom"];
const SL_155: [5][]const u8 = ["normal", "most-width", "most-height", "most-block-size", "most-inline-size"];
const SL_156: [10][]const u8 = ["none", "not", "and", "or", "default", "inherit", "initial", "unset", "revert", "revert-layer"];
const SL_157: [6][]const u8 = ["default", "inherit", "initial", "unset", "revert", "revert-layer"];
const SL_158: [5][]const u8 = ["calc", "min", "max", "clamp", "sign"];
const SL_159: [4][]const u8 = ["stretch", "repeat", "round", "space"];
const SL_160: [6][]const u8 = ["inherit", "initial", "unset", "revert", "revert-layer", "default"];
const SL_161: [5][]const u8 = ["fill", "contain", "cover", "none", "scale-down"];
const SL_162: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_163: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_164: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_165: [3][]const u8 = ["auto", "srgb", "linearrgb"];
const SL_166: [9][]const u8 = ["auto", "text-bottom", "alphabetic", "ideographic", "middle", "central", "mathematical", "hanging", "text-top"];
const SL_167: [3][]const u8 = ["auto", "none", "preserve-parent-color"];
const SL_168: [3][]const u8 = ["none", "spanning-item", "intersection"];
const SL_169: [3][]const u8 = ["all", "around", "between"];
const SL_170: [7][]const u8 = ["brightness", "contrast", "grayscale", "invert", "opacity", "saturate", "sepia"];
const SL_171: [4][]const u8 = ["calc", "min", "max", "clamp"];
const SL_172: [4][]const u8 = ["contain", "none", "auto", "chain"];
const SL_173: [4][]const u8 = ["contain", "none", "auto", "chain"];
const SL_174: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_175: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_176: [3][]const u8 = ["butt", "round", "square"];
const SL_177: [4][]const u8 = ["auto", "optimizespeed", "optimizelegibility", "geometricprecision"];
const SL_178: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];
const SL_179: [6][]const u8 = ["calc", "min", "max", "clamp", "var", "env"];

fn inStringList(s: []const u8, list: []const []const u8): bool {
    for (item of list) {
        if (std.mem.eql(u8, s, item)) return true;
    }
    return false;
}

fn inStringListIgnoreCase(s: []const u8, list: []const []const u8): bool {
    for (item of list) {
        if (std.ascii.eqlIgnoreCase(s, item)) return true;
    }
    return false;
}

const VALID_LEN_UNITS: [49][]const u8 = ["px", "em", "rem", "ex", "rex", "cap", "rcap", "ch", "rch", "ic", "ric", "lh", "rlh", "vw", "vh", "vi", "vb", "vmin", "vmax", "svw", "svh", "svi", "svb", "svmin", "svmax", "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax", "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax", "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax", "cm", "mm", "q", "in", "pt", "pc"];

const VALID_ANG_UNITS: [4][]const u8 = ["deg", "rad", "grad", "turn"];
const VALID_TIME_UNITS: [2][]const u8 = ["s", "ms"];
const VALID_FREQ_UNITS: [2][]const u8 = ["hz", "khz"];
const VALID_RES_UNITS: [4][]const u8 = ["dpi", "dpcm", "dppx", "x"];

fn isLenUnit(u: []const u8): bool {
    return inStringListIgnoreCase(u, VALID_LEN_UNITS[0..]);
}

fn isLenPctUnit(u: []const u8): bool {
    return std.mem.eql(u8, u, "%") || isLenUnit(u);
}

fn isCalcUnit(u: []const u8): bool {
    return isLenPctUnit(u) || inStringListIgnoreCase(u, VALID_ANG_UNITS[0..]) ||
        inStringListIgnoreCase(u, VALID_TIME_UNITS[0..]) || inStringListIgnoreCase(u, VALID_FREQ_UNITS[0..]) ||
        inStringListIgnoreCase(u, VALID_RES_UNITS[0..]);
}

fn isMathFuncName(name: []const u8): bool {
    const FUNCS: [27][]const u8 = ["calc", "min", "max", "clamp", "round", "mod", "rem", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt", "hypot", "log", "exp", "abs", "sign", "calc-mix", "sibling-index", "sibling-count", "progress", "media-progress", "container-progress"];
    return inStringListIgnoreCase(name, FUNCS[0..]);
}

fn isCalcConstName(name: []const u8): bool {
    const CONSTS: [9][]const u8 = ["e", "pi", "infinity", "-infinity", "nan", "nearest", "up", "down", "to-zero"];
    return inStringListIgnoreCase(name, CONSTS[0..]);
}

fn isZeroLiteral(s: []const u8): bool {
    return std.mem.eql(u8, s, "0") || std.mem.eql(u8, s, "+0") || std.mem.eql(u8, s, "-0");
}

// =========================================================================
// 3. env(), var(), custom decl, and calc() Syntax Validators
// =========================================================================

fn isValidEnvIdent(id: []const u8): bool {
    if (id.len == 0) return false;
    if (inStringListIgnoreCase(id, SL_0[0..])) {
        return false;
    }
    let i: usize = 0;
    if (startsWith(id, "--")) {
        i = 2;
    } else {
        if (id[i] == '-') i += 1;
        if (i >= id.len) return false;
        const c = id[i];
        if (!isAlpha(c) && c != '_' && c < 0x80) return false;
        i += 1;
    }
    while (i < id.len) : (i += 1) {
        const c = id[i];
        if (!isAlpha(c) && !isDigit(c) && c != '_' && c != '-' && c < 0x80) return false;
    }
    return true;
}

fn isValidEnvSyntax(alloc: std.mem.Allocator, tok: []const u8): bool {
    const t = trimCss(tok);
    if (!startsWithIgnoreCase(t, "env(") || !endsWith(t, ")")) return false;
    const body = t[4 .. t.len - 1];
    const head = if (ci := std.mem.indexOfScalar(u8, body, ',')) trimCss(body[0..ci]) else trimCss(body);
    if (head.len == 0) return false;
    const toks = splitCssTokens(alloc, head);
    if (toks.len == 0) return false;
    if (!isValidEnvIdent(toks[0])) return false;
    let i: usize = 1;
    while (i < toks.len) : (i += 1) {
        if (!isNonNegInt(toks[i])) return false;
    }
    return true;
}

fn isValidEnvCalls(alloc: std.mem.Allocator, val: []const u8): bool {
    let i: usize = 0;
    while (i < val.len) {
        // Find next env( not preceded by [a-z0-9_-]
        let found_open: usize? = null;
        let k = i;
        while (k + 4 <= val.len) : (k += 1) {
            if (eqlIgnoreCase(val[k .. k + 4], "env(") && (k == 0 || !isIdentChar(val[k - 1]))) {
                found_open = k + 3;
                break;
            }
        }
        const open_idx = found_open orelse break;
        let j = open_idx + 1;
        let stack: std.ArrayListUnmanaged(u8) = .empty;
        stack.append(alloc, '(') catch return false;
        let comma_idx: usize? = null;
        let in_str: u8 = 0;
        while (j < val.len && stack.items.len > 0) {
            const ch = val[j];
            if (in_str != 0) {
                if (ch == '\\' && j + 1 < val.len) {
                    j += 2;
                    continue;
                }
                if (ch == in_str) in_str = 0;
                j += 1;
                continue;
            }
            if (ch == '/' && j + 1 < val.len && val[j + 1] == '*') {
                const end_c = std.mem.indexOfPos(u8, val, j + 2, "*/") orelse return false;
                j = end_c + 2;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                in_str = ch;
                j += 1;
                continue;
            }
            if (ch == '(' || ch == '[' || ch == '{') {
                stack.append(alloc, ch) catch return false;
            } else if (ch == ')' || ch == ']' || ch == '}') {
                if (stack.items.len == 0) return false;
                const top = stack.items[stack.items.len - 1];
                stack.items.len -= 1;
                if ((ch == ')' && top != '(') || (ch == ']' && top != '[') || (ch == '}' && top != '{')) return false;
            } else if (ch == ',' && stack.items.len == 1 && comma_idx == null) {
                comma_idx = j;
            }
            j += 1;
        }
        if (stack.items.len > 0 || in_str != 0) return false;
        const first_arg_raw = if (ci := comma_idx) val[open_idx + 1 .. ci] else val[open_idx + 1 .. j - 1];
        // Strip comments /* ... */
        let cleaned: std.ArrayListUnmanaged(u8) = .empty;
        let p: usize = 0;
        while (p < first_arg_raw.len) {
            if (first_arg_raw[p] == '/' && p + 1 < first_arg_raw.len && first_arg_raw[p + 1] == '*') {
                if (ec := std.mem.indexOfPos(u8, first_arg_raw, p + 2, "*/")) {
                    cleaned.append(alloc, ' ') catch return false;
                    p = ec + 2;
                    continue;
                }
            }
            cleaned.append(alloc, first_arg_raw[p]) catch return false;
            p += 1;
        }
        const first_arg = trimCss(cleaned.items);
        if (first_arg.len == 0) return false;
        const toks = splitCssTokens(alloc, first_arg);
        if (toks.len == 0) return false;
        // Check toks[0] matches ^(?:--|-?[a-z_\\])[a-z0-9_\\-]*$
        const t0 = toks[0];
        let ti0: usize = 0;
        if (startsWith(t0, "--")) {
            ti0 = 2;
        } else {
            if (ti0 < t0.len && t0[ti0] == '-') ti0 += 1;
            if (ti0 >= t0.len || (!isAlpha(t0[ti0]) && t0[ti0] != '_' && t0[ti0] != '\\')) return false;
            ti0 += 1;
        }
        while (ti0 < t0.len) : (ti0 += 1) {
            const c = t0[ti0];
            if (!isAlpha(c) && !isDigit(c) && c != '_' && c != '\\' && c != '-') return false;
        }
        let ti: usize = 1;
        while (ti < toks.len) : (ti += 1) {
            if (!isNonNegInt(toks[ti])) return false;
        }
        if (ci := comma_idx) {
            const fb = val[ci + 1 .. j - 1];
            if (containsFuncIgnoreCase(fb, "env") && !isValidEnvCalls(alloc, fb)) return false;
        }
        i = j;
    }
    return true;
}

fn isValidVarCallSyntax(inner: []const u8): bool {
    let depth: i32 = 0;
    let in_sq = false;
    let in_dq = false;
    let comma_idx: usize? = null;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        const c = inner[i];
        if (in_sq) {
            if (c == '\\' && i + 1 < inner.len) { i += 1; continue; }
            if (c == '\'') in_sq = false;
            continue;
        }
        if (in_dq) {
            if (c == '\\' && i + 1 < inner.len) { i += 1; continue; }
            if (c == '"') in_dq = false;
            continue;
        }
        if (c == '\'') { in_sq = true; continue; }
        if (c == '"') { in_dq = true; continue; }
        if (c == '(' || c == '[' || c == '{') { depth += 1; continue; }
        if (c == ')' || c == ']' || c == '}') {
            if (depth == 0) return false;
            depth -= 1;
            continue;
        }
        if (c == ',' && depth == 0) {
            comma_idx = i;
            break;
        }
    }
    if (in_sq || in_dq || depth != 0) return false;
    const name_raw = if (ci := comma_idx) inner[0..ci] else inner;
    const name_trim = trimCss(name_raw);
    if (name_trim.len == 0) return false;
    if (name_trim[0] == '{') {
        if (name_trim[name_trim.len - 1] != '}') return false;
        if (trimCss(name_trim[1 .. name_trim.len - 1]).len == 0) return false;
    } else {
        if (std.mem.indexOfAny(u8, name_trim, "{}") != null) return false;
    }
    if (ci := comma_idx) {
        if (!isValidCustomDeclValue(inner[ci + 1 ..], true)) return false;
    }
    return true;
}

fn isValidCustomDeclValue(raw: []const u8, allow_empty: bool): bool {
    return isValidCustomDeclValueEx(raw, allow_empty, false);
}

fn isValidCustomDeclValueEx(raw: []const u8, allow_empty: bool, allow_eof_open_paren: bool): bool {
    if (!allow_empty && raw.len == 0) return false;
    let stack: [64]u8 = undefined;
    let sp: usize = 0;
    let in_sq = false;
    let in_dq = false;
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        const c = raw[i];
        if (in_sq) {
            if (c == '\\' && i + 1 < raw.len) { i += 1; continue; }
            if (c == '\n' || c == '\r') return false;
            if (c == '\'') in_sq = false;
            continue;
        }
        if (in_dq) {
            if (c == '\\' && i + 1 < raw.len) { i += 1; continue; }
            if (c == '\n' || c == '\r') return false;
            if (c == '"') in_dq = false;
            continue;
        }
        if (c == '\\' && i + 1 < raw.len) { i += 1; continue; }
        if (c == '\'') { in_sq = true; continue; }
        if (c == '"') { in_dq = true; continue; }
        if (sp == 0 && (c == '!' || c == ';')) return false;
        if (c == '(' || c == '[' || c == '{') {
            if (c == '(' && i >= 3 && eqlIgnoreCase(raw[i - 3 .. i], "var") && (i == 3 || !isIdentChar(raw[i - 4]))) {
                let vdepth: i32 = 1;
                let vsq = false;
                let vdq = false;
                let j = i + 1;
                while (j < raw.len && vdepth > 0) : (j += 1) {
                    const vc = raw[j];
                    if (vsq) {
                        if (vc == '\\' && j + 1 < raw.len) { j += 1; continue; }
                        if (vc == '\'') vsq = false;
                        continue;
                    }
                    if (vdq) {
                        if (vc == '\\' && j + 1 < raw.len) { j += 1; continue; }
                        if (vc == '"') vdq = false;
                        continue;
                    }
                    if (vc == '\'') { vsq = true; continue; }
                    if (vc == '"') { vdq = true; continue; }
                    if (vc == '(') vdepth += 1
                    else if (vc == ')') vdepth -= 1;
                }
                if (vdepth != 0) return false;
                if (!isValidVarCallSyntax(raw[i + 1 .. j - 1])) return false;
                i = j - 1;
                continue;
            }
            if (sp >= stack.len) return false;
            stack[sp] = c;
            sp += 1;
            continue;
        }
        if (c == ')' || c == ']' || c == '}') {
            if (sp == 0) return false;
            sp -= 1;
            const open = stack[sp];
            if ((c == ')' && open != '(') || (c == ']' && open != '[') || (c == '}' && open != '{')) return false;
        }
    }
    if (in_sq || in_dq) return false;
    if (sp == 0) return true;
    if (!allow_eof_open_paren) return false;
    let si: usize = 0;
    while (si < sp) : (si += 1) {
        if (stack[si] != '(') return false;
    }
    return true;
}

fn isRoundStrategyKw(s: []const u8): bool {
    const t = trimCss(s);
    return eqlIgnoreCase(t, "nearest") || eqlIgnoreCase(t, "up") || eqlIgnoreCase(t, "down") || eqlIgnoreCase(t, "to-zero");
}

fn padRoundDefaultStep(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (!containsFuncIgnoreCase(s, "round")) return s;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        if (i + 6 <= s.len && eqlIgnoreCase(s[i .. i + 6], "round(") && (i == 0 || !isIdentChar(s[i - 1]))) {
            let depth: i32 = 1;
            let j = i + 6;
            while (j < s.len && depth > 0) : (j += 1) {
                if (s[j] == '(') depth += 1
                else if (s[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const inner = s[i + 6 .. j - 1];
                const raw_args = splitTopLevelComma(alloc, inner);
                out.appendSlice(alloc, s[i .. i + 6]) catch return s;
                if (raw_args.len == 1) {
                    const a0 = trimCss(raw_args[0]);
                    const p0 = padRoundDefaultStep(alloc, a0);
                    out.appendSlice(alloc, p0) catch return s;
                    if (a0.len > 0 && !isRoundStrategyKw(a0)) {
                        out.appendSlice(alloc, ", 1") catch return s;
                    }
                } else if (raw_args.len == 2) {
                    const a0 = trimCss(raw_args[0]);
                    const a1 = trimCss(raw_args[1]);
                    const p0 = padRoundDefaultStep(alloc, raw_args[0]);
                    const p1 = padRoundDefaultStep(alloc, raw_args[1]);
                    out.appendSlice(alloc, p0) catch return s;
                    out.append(alloc, ',') catch return s;
                    out.appendSlice(alloc, p1) catch return s;
                    if (isRoundStrategyKw(a0) && a1.len > 0) {
                        out.appendSlice(alloc, ", 1") catch return s;
                    }
                } else {
                    const p_inner = padRoundDefaultStep(alloc, inner);
                    out.appendSlice(alloc, p_inner) catch return s;
                }
                out.append(alloc, ')') catch return s;
                i = j;
                continue;
            }
        }
        out.append(alloc, s[i]) catch return s;
        i += 1;
    }
    return out.toOwnedSlice(alloc) catch s;
}

fn containsNonPctUnitToken(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (isDigit(s[i]) || (s[i] == '.' && i + 1 < s.len && isDigit(s[i + 1]))) {
            let j = i;
            if (s[j] == '.') j += 1;
            while (j < s.len && (isDigit(s[j]) || s[j] == '.')) : (j += 1) {}
            if (j < s.len && (s[j] == 'e' || s[j] == 'E')) {
                let k = j + 1;
                if (k < s.len && (s[k] == '+' || s[k] == '-')) k += 1;
                if (k < s.len && isDigit(s[k])) {
                    while (k < s.len && isDigit(s[k])) : (k += 1) {}
                    j = k;
                }
            }
            if (j < s.len && isAlpha(s[j])) {
                let uend = j;
                while (uend < s.len && isAlpha(s[uend])) : (uend += 1) {}
                const u = s[j..uend];
                if (isLenUnit(u) || inStringListIgnoreCase(u, VALID_ANG_UNITS[0..]) || inStringListIgnoreCase(u, VALID_TIME_UNITS[0..]) || inStringListIgnoreCase(u, VALID_FREQ_UNITS[0..]) || inStringListIgnoreCase(u, VALID_RES_UNITS[0..])) {
                    return true;
                }
            }
            i = j;
        }
    }
    return false;
}

fn containsUnitToken(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (isDigit(s[i]) || (s[i] == '.' && i + 1 < s.len && isDigit(s[i + 1]))) {
            let j = i;
            if (s[j] == '.') j += 1;
            while (j < s.len && (isDigit(s[j]) || s[j] == '.')) : (j += 1) {}
            if (j < s.len && (s[j] == 'e' || s[j] == 'E')) {
                let k = j + 1;
                if (k < s.len && (s[k] == '+' || s[k] == '-')) k += 1;
                if (k < s.len && isDigit(s[k])) {
                    while (k < s.len && isDigit(s[k])) : (k += 1) {}
                    j = k;
                }
            }
            if (j < s.len) {
                if (s[j] == '%') return true;
                if (isAlpha(s[j])) {
                    let uend = j;
                    while (uend < s.len && isAlpha(s[uend])) : (uend += 1) {}
                    const u = s[j..uend];
                    if (isLenUnit(u) || inStringListIgnoreCase(u, VALID_ANG_UNITS[0..]) || inStringListIgnoreCase(u, VALID_TIME_UNITS[0..])) {
                        return true;
                    }
                }
            }
            i = j;
        }
    }
    return false;
}

fn hasUnitMulOrStar(tok: []const u8, check_div: bool): bool {
    let i: usize = 0;
    while (i < tok.len) : (i += 1) {
        if (tok[i] == '*' || (check_div && tok[i] == '/')) {
            // Check left ends with unit and right starts with number+unit
            let l = i;
            while (l > 0 && isCssWs(tok[l - 1])) : (l -= 1) {}
            let r = i + 1;
            while (r < tok.len && isCssWs(tok[r])) : (r += 1) {}
            let left_has_unit = false;
            if (l > 0) {
                if (tok[l - 1] == '%') {
                    if (l >= 2 && (isDigit(tok[l - 2]) || tok[l - 2] == '.')) left_has_unit = true;
                } else if (isAlpha(tok[l - 1])) {
                    let ustart = l;
                    while (ustart > 0 && isAlpha(tok[ustart - 1])) : (ustart -= 1) {}
                    if (ustart > 0 && (isDigit(tok[ustart - 1]) || tok[ustart - 1] == '.')) {
                        if (isCalcUnit(tok[ustart..l])) left_has_unit = true;
                    }
                }
            }
            if (left_has_unit && r < tok.len) {
                if (nend := scanNumberPrefix(tok[r..])) {
                    const nr = r + nend;
                    if (nr < tok.len) {
                        if (tok[nr] == '%') return true;
                        if (isAlpha(tok[nr])) {
                            let uend = nr;
                            while (uend < tok.len && isAlpha(tok[uend])) : (uend += 1) {}
                            if (isCalcUnit(tok[nr..uend])) return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

fn hasCalcDivByDimension(tok: []const u8): bool {
    let i: usize = 0;
    while (i < tok.len) : (i += 1) {
        if (tok[i] != '/') continue;
        let r = i + 1;
        while (r < tok.len && isCssWs(tok[r])) : (r += 1) {}
        if (r >= tok.len) continue;
        if (nend := scanNumberPrefix(tok[r..])) {
            let ue = r + nend;
            while (ue < tok.len && (isAlpha(tok[ue]) || tok[ue] == '%')) : (ue += 1) {}
            if (ue > r + nend && isCalcUnit(tok[r + nend .. ue])) return true;
            continue;
        }
        if (tok[r] == '(') {
            let d: i32 = 1;
            let k = r + 1;
            while (k < tok.len && d > 0) : (k += 1) {
                if (tok[k] == '(') d += 1
                else if (tok[k] == ')') d -= 1;
            }
            if (d == 0 && k > r + 1) {
                const sub = tok[r + 1 .. k - 1];
                if (!containsFuncIgnoreCase(sub, "var") &&
                    !containsFuncIgnoreCase(sub, "env") &&
                    !containsFuncIgnoreCase(sub, "attr") &&
                    !containsFuncIgnoreCase(sub, "sign") &&
                    !containsFuncIgnoreCase(sub, "progress") &&
                    !containsFuncIgnoreCase(sub, "atan2") &&
                    containsUnitToken(sub)) {
                    return true;
                }
            }
            continue;
        }
        if (isAlpha(tok[r]) || tok[r] == '_' || tok[r] == '-') {
            let id_end = r + 1;
            while (id_end < tok.len && isIdentChar(tok[id_end])) : (id_end += 1) {}
            if (id_end < tok.len && tok[id_end] == '(') {
                const fn_name = tok[r..id_end];
                if (eqlIgnoreCase(fn_name, "max") ||
                    eqlIgnoreCase(fn_name, "min") ||
                    eqlIgnoreCase(fn_name, "clamp") ||
                    eqlIgnoreCase(fn_name, "calc") ||
                    eqlIgnoreCase(fn_name, "abs") ||
                    eqlIgnoreCase(fn_name, "round") ||
                    eqlIgnoreCase(fn_name, "mod") ||
                    eqlIgnoreCase(fn_name, "rem") ||
                    eqlIgnoreCase(fn_name, "hypot")) {
                    let d: i32 = 1;
                    let k = id_end + 1;
                    while (k < tok.len && d > 0) : (k += 1) {
                        if (tok[k] == '(') d += 1
                        else if (tok[k] == ')') d -= 1;
                    }
                    if (d == 0 && k > id_end + 1) {
                        const arg_body = tok[id_end + 1 .. k - 1];
                        if (!containsFuncIgnoreCase(arg_body, "var") &&
                            !containsFuncIgnoreCase(arg_body, "env") &&
                            !containsFuncIgnoreCase(arg_body, "attr") &&
                            containsUnitToken(arg_body)) {
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

const TypedRes = struct {
    ok: bool,
    len_exp: i32,
    has_unit: bool,
}

struct TypedArithParser {
    src: []const u8,
    p: usize,

    fn skip(*_) {
        while (_.p < _.src.len && isCssWs(_.src[_.p])) : (_.p += 1) {}
    }

    fn parseE(*_): TypedRes {
        let l = _.parseT();
        if (!l.ok) return l;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '+' && _.src[_.p] != '-')) break;
            _.p += 1;
            const r = _.parseT();
            if (!r.ok) return r;
            if (l.len_exp != r.len_exp) return TypedRes{ ok: false, len_exp: 0, has_unit: false };
            l = TypedRes{ ok: true, len_exp: l.len_exp, has_unit: l.has_unit || r.has_unit };
        }
        return l;
    }

    fn parseT(*_): TypedRes {
        let l = _.parseF();
        if (!l.ok) return l;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '*' && _.src[_.p] != '/')) break;
            const op = _.src[_.p];
            _.p += 1;
            const r = _.parseF();
            if (!r.ok) return r;
            if (op == '*') {
                l = TypedRes{ ok: true, len_exp: l.len_exp + r.len_exp, has_unit: l.has_unit || r.has_unit };
            } else {
                l = TypedRes{ ok: true, len_exp: l.len_exp - r.len_exp, has_unit: l.has_unit || r.has_unit };
            }
        }
        return l;
    }

    fn parseF(*_): TypedRes {
        _.skip();
        if (_.p >= _.src.len) return TypedRes{ ok: false, len_exp: 0, has_unit: false };
        if ((_.src[_.p] == '+' || _.src[_.p] == '-') &&
            !(_.p + 1 < _.src.len && (isDigit(_.src[_.p + 1]) || _.src[_.p + 1] == '.'))) {
            _.p += 1;
            return _.parseF();
        }
        if (isAlpha(_.src[_.p])) {
            let fn_end = _.p;
            while (fn_end < _.src.len && (isAlpha(_.src[fn_end]) || isDigit(_.src[fn_end]) || _.src[fn_end] == '-')) : (fn_end += 1) {}
            let after_ws = fn_end;
            while (after_ws < _.src.len && isCssWs(_.src[after_ws])) : (after_ws += 1) {}
            if (after_ws < _.src.len && _.src[after_ws] == '(') {
                const fn_name = _.src[_.p..fn_end];
                _.p = after_ws + 1;
                let first: TypedRes = TypedRes{ ok: false, len_exp: 0, has_unit: false };
                let count: usize = 0;
                while (_.p < _.src.len) {
                    const a = _.parseE();
                    if (!a.ok) return a;
                    if (count == 0) {
                        first = a;
                    } else if (a.len_exp != first.len_exp) {
                        return TypedRes{ ok: false, len_exp: 0, has_unit: false };
                    } else {
                        first.has_unit = first.has_unit || a.has_unit;
                    }
                    count += 1;
                    _.skip();
                    if (_.p < _.src.len && _.src[_.p] == ',') {
                        _.p += 1;
                        continue;
                    }
                    if (_.p < _.src.len && _.src[_.p] == ')') {
                        _.p += 1;
                        break;
                    }
                    return TypedRes{ ok: false, len_exp: 0, has_unit: false };
                }
                if (count == 0) return TypedRes{ ok: false, len_exp: 0, has_unit: false };
                if (eqlIgnoreCase(fn_name, "calc") || eqlIgnoreCase(fn_name, "abs")) {
                    return if (count == 1) first else TypedRes{ ok: false, len_exp: 0, has_unit: false };
                }
                if (eqlIgnoreCase(fn_name, "min") || eqlIgnoreCase(fn_name, "max")) {
                    return first;
                }
                if (eqlIgnoreCase(fn_name, "clamp")) {
                    return if (count == 3) first else TypedRes{ ok: false, len_exp: 0, has_unit: false };
                }
                if (eqlIgnoreCase(fn_name, "sign")) {
                    return if (count == 1) TypedRes{ ok: true, len_exp: 0, has_unit: false } else TypedRes{ ok: false, len_exp: 0, has_unit: false };
                }
                return TypedRes{ ok: false, len_exp: 0, has_unit: false };
            }
            const id = _.src[_.p..fn_end];
            if (inStringListIgnoreCase(id, SL_85[0..])) {
                _.p = fn_end;
                return TypedRes{ ok: true, len_exp: 0, has_unit: false };
            }
            return TypedRes{ ok: false, len_exp: 0, has_unit: false };
        }
        if (_.src[_.p] == '(') {
            _.p += 1;
            const inner = _.parseE();
            _.skip();
            if (_.p >= _.src.len || _.src[_.p] != ')') return TypedRes{ ok: false, len_exp: 0, has_unit: false };
            _.p += 1;
            return inner;
        }
        const nend = scanNumberPrefix(_.src[_.p..]) orelse return TypedRes{ ok: false, len_exp: 0, has_unit: false };
        _.p += nend;
        let ue = _.p;
        while (ue < _.src.len && (isAlpha(_.src[ue]) || _.src[ue] == '%')) : (ue += 1) {}
        const u = _.src[_.p..ue];
        _.p = ue;
        if (u.len == 0) return TypedRes{ ok: true, len_exp: 0, has_unit: false };
        if (std.mem.eql(u8, u, "%") || isLenPctUnit(u)) return TypedRes{ ok: true, len_exp: 1, has_unit: true };
        return TypedRes{ ok: false, len_exp: 0, has_unit: false };
    }
}

fn isValidTypedArithLength(tok: []const u8): bool {
    let parser = TypedArithParser{ src: tok, p: 0 };
    const res = parser.parseE();
    parser.skip();
    return res.ok && parser.p == tok.len && res.len_exp == 1 && res.has_unit;
}

fn hasInvalidCalcUnitMix(alloc: std.mem.Allocator, tok: []const u8): bool {
    if (!containsStr(tok, "/") && hasUnitMulOrStar(tok, false)) return true;
    if (containsStr(tok, "/") && hasCalcDivByDimension(tok)) {
        const mr = checkMathExprDim(alloc, tok);
        if (!mr.ok || (!mr.is_opaque && mr.dim == .unknown)) return true;
    }
    if ((startsWithIgnoreCase(tok, "min(") || startsWithIgnoreCase(tok, "max(") || startsWithIgnoreCase(tok, "clamp(")) && endsWith(tok, ")")) {
        const open = std.mem.indexOfScalar(u8, tok, '(') orelse 0;
        const args = splitTopLevelComma(alloc, tok[open + 1 .. tok.len - 1]);
        let has_bare_zero = false;
        let has_unit = false;
        for (a_raw of args) {
            const a = trimCss(a_raw);
            if (fv := parseFloatSlice(a)) {
                if (fv == 0.0) has_bare_zero = true;
            }
            if (containsUnitToken(a)) has_unit = true;
        }
        if (has_bare_zero && has_unit) return true;
    }
    // round(...), mod(...), rem(...) type & strategy checking
    let rmi: usize = 0;
    while (rmi < tok.len) : (rmi += 1) {
        let rfn: usize = 0;
        let is_round = false;
        if (rmi + 6 <= tok.len && eqlIgnoreCase(tok[rmi .. rmi + 6], "round(") && (rmi == 0 || !isIdentChar(tok[rmi - 1]))) {
            rfn = 6;
            is_round = true;
        } else if (rmi + 4 <= tok.len && (eqlIgnoreCase(tok[rmi .. rmi + 4], "mod(") || eqlIgnoreCase(tok[rmi .. rmi + 4], "rem(")) && (rmi == 0 || !isIdentChar(tok[rmi - 1]))) {
            rfn = 4;
        }
        if (rfn > 0) {
            let rd: i32 = 1;
            let rk: usize = rmi + rfn;
            while (rk < tok.len && rd > 0) : (rk += 1) {
                if (tok[rk] == '(') rd += 1
                else if (tok[rk] == ')') rd -= 1;
            }
            if (rd == 0 && rk > rmi + rfn) {
                const rbody = tok[rmi + rfn .. rk - 1];
                const rargs = splitTopLevelComma(alloc, rbody);
                if (is_round) {
                    if (rargs.len == 0 || rargs.len > 3) return true;
                } else {
                    if (rargs.len != 2) return true;
                }
                let start_idx: usize = 0;
                const first_arg = trimCss(rargs[0]);
                const first_is_strat = eqlIgnoreCase(first_arg, "nearest") || eqlIgnoreCase(first_arg, "up") ||
                    eqlIgnoreCase(first_arg, "down") || eqlIgnoreCase(first_arg, "to-zero");
                if (first_is_strat) {
                    if (!is_round || rargs.len < 2) return true;
                    start_idx = 1;
                } else if (is_round && rargs.len == 3) {
                    return true;
                }
                let has_unitless_num = false;
                let has_pct_arg = false;
                let has_dim_arg = false;
                let ai: usize = start_idx;
                while (ai < rargs.len) : (ai += 1) {
                    const ra = trimCss(rargs[ai]);
                    if (ra.len == 0) return true;
                    if (eqlIgnoreCase(ra, "nearest") || eqlIgnoreCase(ra, "up") || eqlIgnoreCase(ra, "down") || eqlIgnoreCase(ra, "to-zero")) return true;
                    if (containsFuncIgnoreCase(ra, "var") || containsFuncIgnoreCase(ra, "env") || containsFuncIgnoreCase(ra, "attr") ||
                        containsFuncIgnoreCase(ra, "sign") || containsFuncIgnoreCase(ra, "progress") ||
                        containsFuncIgnoreCase(ra, "sibling-index") || containsFuncIgnoreCase(ra, "sibling-count")) continue;
                    const has_pct_in = containsStr(ra, "%");
                    const has_unit_in = containsUnitToken(ra);
                    if (has_pct_in) has_pct_arg = true;
                    if (has_unit_in && !has_pct_in) has_dim_arg = true;
                    if (!has_pct_in && !has_unit_in) has_unitless_num = true;
                }
                if (has_unitless_num && (has_pct_arg || has_dim_arg)) return true;
            }
        }
    }
    // progress(...) bare number vs unit mix
    if (pi := std.mem.indexOf(u8, tok, "progress(")) {
        if (pi == 0 || !isIdentChar(tok[pi - 1])) {
            let pj = pi + 9;
            let pdepth: i32 = 1;
            while (pj < tok.len && pdepth > 0) : (pj += 1) {
                if (tok[pj] == '(') pdepth += 1
                else if (tok[pj] == ')') pdepth -= 1;
            }
            if (pdepth == 0) {
                const pargs = splitTopLevelComma(alloc, tok[pi + 9 .. pj - 1]);
                let has_bare = false;
                let has_unit = false;
                let pai: usize = 0;
                while (pai < pargs.len) : (pai += 1) {
                    let pa = trimCss(pargs[pai]);
                    if (pai == 0 && startsWithIgnoreCase(pa, "no-clamp") && pa.len > 8 && std.ascii.isWhitespace(pa[8])) {
                        pa = trimCss(pa[8..]);
                    }
                    if (isPlainNumber(pa)) has_bare = true
                    else if (containsFuncIgnoreCase(pa, "sign") || containsFuncIgnoreCase(pa, "progress") ||
                        containsFuncIgnoreCase(pa, "sibling-index") || containsFuncIgnoreCase(pa, "sibling-count"))
                    {
                        // Unitless math functions return <number>
                        continue;
                    } else if (containsUnitToken(pa)) has_unit = true;
                }
                if (has_bare && has_unit) return true;
            }
        }
    }
    // sign(...) / abs(...) mixing length and angle/time
    let si: usize = 0;
    while (si < tok.len) : (si += 1) {
        let fn_len: usize = 0;
        if (si + 5 <= tok.len && eqlIgnoreCase(tok[si .. si + 5], "sign(") && (si == 0 || !isIdentChar(tok[si - 1]))) fn_len = 5
        else if (si + 4 <= tok.len && eqlIgnoreCase(tok[si .. si + 4], "abs(") && (si == 0 || !isIdentChar(tok[si - 1]))) fn_len = 4;
        if (fn_len > 0) {
            if (send := std.mem.indexOfScalarPos(u8, tok, si + fn_len, ')')) {
                const body = tok[si + fn_len .. send];
                let has_len = false;
                let has_at = false;
                let k: usize = 0;
                while (k < body.len) : (k += 1) {
                    if (isDigit(body[k]) || body[k] == '.') {
                        let j = k;
                        while (j < body.len && (isDigit(body[j]) || body[j] == '.')) : (j += 1) {}
                        if (j < body.len && isAlpha(body[j])) {
                            let ue = j;
                            while (ue < body.len && isAlpha(body[ue])) : (ue += 1) {}
                            const u = body[j..ue];
                            if (isLenUnit(u)) has_len = true;
                            if (inStringListIgnoreCase(u, VALID_ANG_UNITS[0..]) || inStringListIgnoreCase(u, VALID_TIME_UNITS[0..]) || inStringListIgnoreCase(u, VALID_FREQ_UNITS[0..])) has_at = true;
                        }
                    }
                }
                if (has_len && has_at) return true;
            }
        }
    }
    return false;
}

fn hasNewViewportUnit(tok: []const u8): bool {
    const units: [18][]const u8 = [
        "svw", "svh", "svi", "svb", "svmin", "svmax",
        "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax",
        "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax",
    ];
    for (u of units) {
        if (containsIgnoreCase(tok, u)) return true;
    }
    return false;
}

fn stripValidClampNone(alloc: std.mem.Allocator, raw: []const u8, replacement: []const u8): ([]const u8)? {
    if (!containsWordIgnoreCase(raw, "none")) return raw;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < raw.len) {
        if (i + 6 <= raw.len && eqlIgnoreCase(raw[i .. i + 6], "clamp(") && (i == 0 || !isIdentChar(raw[i - 1]))) {
            // Find matching closing paren
            let d: i32 = 1;
            let j: usize = i + 6;
            while (j < raw.len && d > 0) : (j += 1) {
                if (raw[j] == '(') d += 1
                else if (raw[j] == ')') d -= 1;
            }
            if (d != 0) return null;
            const inner = raw[i + 6 .. j - 1];
            const parts = splitTopLevelComma(alloc, inner);
            if (parts.len != 3) return null;
            out.appendSlice(alloc, "clamp(") catch return null;
            let pi: usize = 0;
            while (pi < 3) : (pi += 1) {
                if (pi > 0) out.appendSlice(alloc, ", ") catch return null;
                const p_trim = trimCss(parts[pi]);
                if (p_trim.len == 0) return null;
                if (eqlIgnoreCase(p_trim, "none")) {
                    if (pi == 1) return null;
                    out.appendSlice(alloc, replacement) catch return null;
                } else {
                    const sub_opt = stripValidClampNone(alloc, p_trim, replacement);
                    if (sub := sub_opt) {
                        out.appendSlice(alloc, sub) catch return null;
                    } else {
                        return null;
                    }
                }
            }
            out.append(alloc, ')') catch return null;
            i = j;
            continue;
        }
        if (i + 4 <= raw.len && eqlIgnoreCase(raw[i .. i + 4], "none") &&
            (i == 0 || !isIdentChar(raw[i - 1])) &&
            (i + 4 == raw.len || !isIdentChar(raw[i + 4]))) {
            return null;
        }
        out.append(alloc, raw[i]) catch return null;
        i += 1;
    }
    return out.items;
}

fn hasResXUnit(tok: []const u8): bool {
    let i: usize = 0;
    while (i < tok.len) : (i += 1) {
        if (isDigit(tok[i])) {
            let j = i;
            while (j < tok.len && (isDigit(tok[j]) || tok[j] == '.')) : (j += 1) {}
            if (j < tok.len && (tok[j] == 'x' || tok[j] == 'X') && (j + 1 == tok.len || !isIdentChar(tok[j + 1]))) {
                return true;
            }
            i = j;
        }
    }
    return false;
}

fn hasTooManyCalcTerms(tok: []const u8): bool {
    let ops: usize = 0;
    let i: usize = 0;
    let prev_op: bool = true;
    while (i < tok.len) : (i += 1) {
        const ch = tok[i];
        if (isCssWs(ch)) continue;
        if (ch == '/' && i + 1 < tok.len && tok[i + 1] == '*') {
            i += 2;
            while (i + 1 < tok.len && !(tok[i] == '*' && tok[i + 1] == '/')) : (i += 1) {}
            i += 1;
            continue;
        }
        if (ch == '(' || ch == ',') {
            prev_op = true;
            continue;
        }
        if (ch == '+' || ch == '-') {
            if (prev_op) continue;
            if (i > 0 && (tok[i - 1] == 'e' || tok[i - 1] == 'E')) continue;
            ops += 1;
            if (ops > 100) return true;
            prev_op = true;
            continue;
        }
        if (ch == '*' || ch == '/') {
            if (!prev_op) {
                ops += 1;
                if (ops > 100) return true;
            }
            prev_op = true;
            continue;
        }
        prev_op = false;
    }
    return false;
}

fn isValidCalcSyntax(vctx: CssValCtx, raw_tok: []const u8): bool {
    let tok = raw_tok;
    let bal: i32 = 0;
    for (ch of tok) {
        if (ch == '(') { bal += 1; }
        else if (ch == ')') {
            bal -= 1;
            if (bal < 0) return false;
        }
    }
    if (bal > 0) {
        let buf = vctx.alloc.alloc(u8, tok.len + @as(usize, @intCast(bal))) catch return false;
        @memcpy(buf[0..tok.len], tok);
        let bk: usize = 0;
        while (bk < @as(usize, @intCast(bal))) : (bk += 1) buf[tok.len + bk] = ')';
        tok = buf;
    }
    if (hasTooManyCalcTerms(tok)) return false;
    if (containsWordIgnoreCase(tok, "none")) {
        if (cleaned := stripValidClampNone(vctx.alloc, tok, "0px")) {
            tok = cleaned;
        } else {
            return false;
        }
    }
    if (hasInvalidCalcUnitMix(vctx.alloc, tok)) return false;
    const has_unit_mul_div = containsStr(tok, "/") && (hasUnitMulOrStar(tok, true) || hasCalcDivByDimension(tok));
    if (!has_unit_mul_div &&
        !hasResXUnit(tok) &&
        !containsWordIgnoreCase(tok, "progress") &&
        !containsWordIgnoreCase(tok, "media-progress") &&
        !containsWordIgnoreCase(tok, "container-progress") &&
        !containsWordIgnoreCase(tok, "calc-mix") &&
        !containsWordIgnoreCase(tok, "calc-size") &&
        !containsWordIgnoreCase(tok, "infinity") &&
        !containsWordIgnoreCase(tok, "nan") &&
        !containsFuncIgnoreCase(tok, "anchor") &&
        !containsFuncIgnoreCase(tok, "anchor-size") &&
        !hasNewViewportUnit(tok) &&
        !containsWordIgnoreCase(tok, "sibling-index") && !containsWordIgnoreCase(tok, "sibling-count")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_math", tok)) return r;
    }
    if (startsWithIgnoreCase(tok, "env(")) return isValidEnvSyntax(vctx.alloc, tok);
    if (startsWithAnyFuncIgnoreCase(tok, SL_1[0..])) return true;
    if (startsWithIgnoreCase(tok, "calc-mix(")) {
        if (!endsWith(tok, ")")) return false;
        if (containsFuncIgnoreCase(tok, "var") || containsFuncIgnoreCase(tok, "env") || containsFuncIgnoreCase(tok, "attr")) return true;
        return checkMathExprDim(vctx.alloc, tok).ok;
    }

    let fn_name: []const u8 = "";
    if (startsWithIgnoreCase(tok, "calc(")) fn_name = "calc"
    else if (startsWithIgnoreCase(tok, "min(")) fn_name = "min"
    else if (startsWithIgnoreCase(tok, "max(")) fn_name = "max"
    else if (startsWithIgnoreCase(tok, "clamp(")) fn_name = "clamp"
    else return true;
    if (!endsWith(tok, ")")) return false;
    const body = trimCss(tok[fn_name.len + 1 .. tok.len - 1]);
    if (body.len == 0) return false;
    if (containsStr(body, "/*") || containsStr(body, "*/")) return false;
    if (containsFuncIgnoreCase(body, "var") || containsFuncIgnoreCase(body, "env") || containsFuncIgnoreCase(body, "attr") || containsFuncIgnoreCase(body, "random")) return true;
    if (!has_unit_mul_div && hasUnitMulOrStar(body, false)) return false;

    let i: usize = 0;
    let expect_val = true;
    let depth: i32 = 0;
    let top_commas: i32 = 0;
    let top_add_terms: std.ArrayListUnmanaged([]const u8) = .empty;
    let term_start: usize = 0;

    while (i < body.len) {
        const ch = body[i];
        if (isCssWs(ch)) {
            i += 1;
            continue;
        }
        if (ch == '(') {
            if (!expect_val) return false;
            depth += 1;
            i += 1;
            continue;
        }
        if (ch == ')') {
            if (expect_val || depth == 0) return false;
            depth -= 1;
            i += 1;
            continue;
        }
        if (ch == ',') {
            if (expect_val || (std.mem.eql(u8, fn_name, "calc") && depth == 0)) return false;
            if (depth == 0) top_commas += 1;
            expect_val = true;
            i += 1;
            continue;
        }
        if ((ch == '+' || ch == '-') && !expect_val) {
            if (depth == 0) {
                top_add_terms.append(vctx.alloc, trimCss(body[term_start..i])) catch return false;
                term_start = i + 1;
            }
            expect_val = true;
            i += 1;
            continue;
        }
        if ((ch == '*' || ch == '/') && !expect_val) {
            expect_val = true;
            i += 1;
            continue;
        }
        if (!expect_val) return false;

        const rest = body[i..];
        if (nend := scanNumberPrefix(rest)) {
            let ue = nend;
            while (ue < rest.len && (isAlpha(rest[ue]) || rest[ue] == '%')) : (ue += 1) {}
            if (ue > nend && !isCalcUnit(rest[nend..ue])) return false;
            i += ue;
            expect_val = false;
            continue;
        }
        if (rest[0] == '-' || rest[0] == '+') {
            if (rest.len > 1 && rest[1] == '(') {
                i += 1;
                continue;
            }
        }
        if (isAlpha(rest[0]) || rest[0] == '_' || rest[0] == '-') {
            let id_end: usize = 1;
            while (id_end < rest.len && isIdentChar(rest[id_end])) : (id_end += 1) {}
            const id_slice = rest[0..id_end];
            if (id_end < rest.len && rest[id_end] == '(') {
                if (eqlIgnoreCase(id_slice, "anchor") || eqlIgnoreCase(id_slice, "anchor-size")) {
                    let pd: i32 = 1;
                    let k = id_end + 1;
                    while (k < rest.len && pd > 0) : (k += 1) {
                        if (rest[k] == '(') pd += 1
                        else if (rest[k] == ')') pd -= 1;
                    }
                    if (pd != 0) return false;
                    i += k;
                    expect_val = false;
                    continue;
                }
                if (eqlIgnoreCase(id_slice, "calc-mix")) {
                    let pd: i32 = 1;
                    let k = id_end + 1;
                    while (k < rest.len && pd > 0) : (k += 1) {
                        if (rest[k] == '(') pd += 1
                        else if (rest[k] == ')') pd -= 1;
                    }
                    if (pd != 0) return false;
                    if (!checkMathExprDim(vctx.alloc, rest[0..k]).ok) return false;
                    i += k;
                    expect_val = false;
                    continue;
                }
                if (!isMathFuncName(id_slice)) return false;
                if (eqlIgnoreCase(id_slice, "sibling-index") || eqlIgnoreCase(id_slice, "sibling-count")) {
                    let k = id_end + 1;
                    while (k < rest.len && isCssWs(rest[k])) : (k += 1) {}
                    if (k >= rest.len || rest[k] != ')') return false;
                    i += k + 1;
                    expect_val = false;
                    continue;
                }
                if (eqlIgnoreCase(id_slice, "progress")) {
                    let k = id_end + 1;
                    while (k < rest.len && isCssWs(rest[k])) : (k += 1) {}
                    if (k + 8 < rest.len && eqlIgnoreCase(rest[k .. k + 8], "no-clamp") && isCssWs(rest[k + 8])) {
                        depth += 1;
                        i += k + 8;
                        expect_val = true;
                        continue;
                    }
                }
                depth += 1;
                i += id_end + 1;
                expect_val = true;
                continue;
            }
            if (!isCalcConstName(id_slice) || eqlIgnoreCase(id_slice, "up")) return false;
            i += id_end;
            expect_val = false;
            continue;
        }
        return false;
    }
    if (depth != 0 || expect_val) return false;
    if (std.mem.eql(u8, fn_name, "clamp") && top_commas != 2) return false;
    top_add_terms.append(vctx.alloc, trimCss(body[term_start..])) catch return false;
    if (std.mem.eql(u8, fn_name, "calc") && top_add_terms.items.len > 1) {
        let has_num_only = false;
        let has_unit = false;
        for (t of top_add_terms.items) {
            if (isPlainNumber(t)) {
                has_num_only = true;
            } else if (startsWithIgnoreCase(t, "sign(") || containsFuncIgnoreCase(t, "calc-mix")) {
                const mr = checkMathExprDim(vctx.alloc, t);
                if (mr.ok && mr.dim == .number) has_num_only = true
                else if (mr.ok && mr.dim != .unknown) has_unit = true;
            } else if (containsUnitToken(t) || containsFuncIgnoreCase(t, "anchor") || containsFuncIgnoreCase(t, "anchor-size")) {
                has_unit = true;
            }
        }
        if (has_num_only && has_unit) return false;
    }
    return true;
}

fn isValidRandomItemOpt(alloc: std.mem.Allocator, raw_opt: []const u8): bool {
    const opt = trimCss(raw_opt);
    if (opt.len == 0) return false;
    if (eqlIgnoreCase(opt, "per-element") || eqlIgnoreCase(opt, "none")) return true;
    if (startsWith(opt, "--") && isValidDashedIdent(opt)) return true;
    if (opt.len > 6 && startsWithIgnoreCase(opt, "fixed") && isCssWs(opt[5])) {
        const num_s = trimCss(opt[5..]);
        return num_s.len > 0 && isPlainNumber(num_s);
    }
    const toks = splitCssTokens(alloc, opt);
    if (toks.len == 2) {
        if ((eqlIgnoreCase(toks[0], "per-element") && startsWith(toks[1], "--") && isValidDashedIdent(toks[1])) ||
            (eqlIgnoreCase(toks[1], "per-element") && startsWith(toks[0], "--") && isValidDashedIdent(toks[0]))) {
            return true;
        }
    }
    return false;
}

fn isValidRandomItemItem(raw_item: []const u8): bool {
    const item = trimCss(raw_item);
    if (item.len == 0) return true;
    let has_brace = false;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i < item.len) : (i += 1) {
        const ch = item[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < item.len) i += 1
            else if (ch == in_q) in_q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') in_q = ch
        else if (ch == '{' || ch == '}') { has_brace = true; break; }
    }
    if (!has_brace) return true;
    if (item[0] != '{' || item[item.len - 1] != '}') return false;
    let cd: i32 = 0;
    in_q = 0;
    i = 0;
    while (i < item.len) : (i += 1) {
        const ch = item[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < item.len) i += 1
            else if (ch == in_q) in_q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') in_q = ch
        else if (ch == '{') cd += 1
        else if (ch == '}') {
            cd -= 1;
            if (cd < 0) return false;
            if (cd == 0 && i != item.len - 1) return false;
        }
    }
    return cd == 0 && in_q == 0;
}

fn isValidRandomItemCall(alloc: std.mem.Allocator, raw_tok: []const u8): bool {
    * = alloc;
    const t = trimCss(raw_tok);
    if (t.len < 14 || !startsWithIgnoreCase(t, "random-item(") || t[t.len - 1] != ')') return false;
    let d: i32 = 1;
    let bd: i32 = 0;
    let cd: i32 = 0;
    let i: usize = 12;
    let in_q: u8 = 0;
    let comma_count: usize = 0;
    let seg_start: usize = 12;
    while (i < t.len) : (i += 1) {
        const ch = t[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < t.len) {
                i += 1;
            } else if (ch == in_q) {
                in_q = 0;
            }
            continue;
        }
        if (ch == '\\' && i + 1 < t.len) {
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_q = ch;
        } else if (ch == '(') {
            d += 1;
        } else if (ch == ')') {
            d -= 1;
            if (d == 0) {
                if (i != t.len - 1) return false;
                if (bd != 0 || cd != 0) return false;
                if (comma_count > 0) {
                    if (!isValidRandomItemItem(t[seg_start..i])) return false;
                }
                break;
            }
        } else if (ch == '[') {
            bd += 1;
        } else if (ch == ']') {
            if (bd == 0) return false;
            bd -= 1;
        } else if (ch == '{') {
            cd += 1;
        } else if (ch == '}') {
            if (cd == 0) return false;
            cd -= 1;
        } else if ((ch == ';' || ch == '!') && d == 1 && bd == 0 && cd == 0) {
            return false;
        } else if (ch == ',' && d == 1 && bd == 0 && cd == 0) {
            if (comma_count == 0) {
                if (trimCss(t[seg_start..i]).len == 0) return false;
            } else {
                if (!isValidRandomItemItem(t[seg_start..i])) return false;
            }
            comma_count += 1;
            seg_start = i + 1;
        }
    }
    return d == 0 && bd == 0 && cd == 0 && in_q == 0 && comma_count >= 1;
}

fn isValidRandomCall(raw_tok: []const u8): bool {
    const t = trimCss(raw_tok);
    if (t.len < 9 || !startsWithIgnoreCase(t, "random(") || t[t.len - 1] != ')') return false;
    let d: i32 = 1;
    let bd: i32 = 0;
    let cd: i32 = 0;
    let i: usize = 7;
    let in_q: u8 = 0;
    let comma_count: usize = 0;
    let seg_start: usize = 7;
    while (i < t.len) : (i += 1) {
        const ch = t[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < t.len) {
                i += 1;
            } else if (ch == in_q) {
                in_q = 0;
            }
            continue;
        }
        if (ch == '\\' && i + 1 < t.len) {
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_q = ch;
        } else if (ch == '(') {
            d += 1;
        } else if (ch == ')') {
            d -= 1;
            if (d == 0) {
                if (i != t.len - 1) return false;
                if (bd != 0 || cd != 0) return false;
                if (trimCss(t[seg_start..i]).len == 0) return false;
                break;
            }
        } else if (ch == '[') {
            bd += 1;
        } else if (ch == ']') {
            if (bd == 0) return false;
            bd -= 1;
        } else if (ch == '{') {
            cd += 1;
        } else if (ch == '}') {
            if (cd == 0) return false;
            cd -= 1;
        } else if ((ch == ';' || ch == '!') && d == 1 && bd == 0 && cd == 0) {
            return false;
        } else if (ch == ',' && d == 1 && bd == 0 && cd == 0) {
            if (trimCss(t[seg_start..i]).len == 0) return false;
            comma_count += 1;
            seg_start = i + 1;
        }
    }
    return d == 0 && bd == 0 && cd == 0 && in_q == 0 && comma_count >= 1 && comma_count <= 3;
}

fn isAnchorAllowedProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "top") || std.mem.eql(u8, prop, "right") ||
        std.mem.eql(u8, prop, "bottom") || std.mem.eql(u8, prop, "left") ||
        std.mem.eql(u8, prop, "inset") || std.mem.eql(u8, prop, "inset-block") ||
        std.mem.eql(u8, prop, "inset-block-start") || std.mem.eql(u8, prop, "inset-block-end") ||
        std.mem.eql(u8, prop, "inset-inline") || std.mem.eql(u8, prop, "inset-inline-start") ||
        std.mem.eql(u8, prop, "inset-inline-end");
}

fn isAnchorSizeAllowedProp(prop: []const u8): bool {
    if (isAnchorAllowedProp(prop)) return true;
    return std.mem.eql(u8, prop, "width") || std.mem.eql(u8, prop, "height") ||
        std.mem.eql(u8, prop, "min-width") || std.mem.eql(u8, prop, "min-height") ||
        std.mem.eql(u8, prop, "max-width") || std.mem.eql(u8, prop, "max-height") ||
        std.mem.eql(u8, prop, "block-size") || std.mem.eql(u8, prop, "inline-size") ||
        std.mem.eql(u8, prop, "min-block-size") || std.mem.eql(u8, prop, "min-inline-size") ||
        std.mem.eql(u8, prop, "max-block-size") || std.mem.eql(u8, prop, "max-inline-size") ||
        std.mem.eql(u8, prop, "margin") || std.mem.eql(u8, prop, "margin-top") ||
        std.mem.eql(u8, prop, "margin-right") || std.mem.eql(u8, prop, "margin-bottom") ||
        std.mem.eql(u8, prop, "margin-left") || std.mem.eql(u8, prop, "margin-block") ||
        std.mem.eql(u8, prop, "margin-block-start") || std.mem.eql(u8, prop, "margin-block-end") ||
        std.mem.eql(u8, prop, "margin-inline") || std.mem.eql(u8, prop, "margin-inline-start") ||
        std.mem.eql(u8, prop, "margin-inline-end");
}

fn isValidAnchorSideKw(t: []const u8): bool {
    return eqlIgnoreCase(t, "inside") || eqlIgnoreCase(t, "outside") ||
        eqlIgnoreCase(t, "top") || eqlIgnoreCase(t, "left") ||
        eqlIgnoreCase(t, "right") || eqlIgnoreCase(t, "bottom") ||
        eqlIgnoreCase(t, "start") || eqlIgnoreCase(t, "end") ||
        eqlIgnoreCase(t, "self-start") || eqlIgnoreCase(t, "self-end") ||
        eqlIgnoreCase(t, "center");
}

fn isValidAnchorSizeKw(t: []const u8): bool {
    return eqlIgnoreCase(t, "width") || eqlIgnoreCase(t, "height") ||
        eqlIgnoreCase(t, "block") || eqlIgnoreCase(t, "inline") ||
        eqlIgnoreCase(t, "self-block") || eqlIgnoreCase(t, "self-inline");
}

fn isValidAnchorSideTok(vctx: CssValCtx, tok: []const u8): bool {
    if (isValidAnchorSideKw(tok)) return true;
    // Percentage or percentage math function (e.g. 50%, calc(50%), min(50%, 100%))
    if (tok.len >= 2 && tok[tok.len - 1] == '%') {
        const nend = scanNumberPrefix(tok) orelse return false;
        return nend == tok.len - 1;
    }
    if (startsWithAnyFuncIgnoreCase(tok, SL_115[0..]) && tok[tok.len - 1] == ')') {
        if (!containsStr(tok, "%")) return false;
        return isValidLenPct(vctx, tok, true);
    }
    return false;
}

fn isValidAnchorFallback(vctx: CssValCtx, raw_fb: []const u8, allow_anchor: bool): bool {
    const fb = trimCss(raw_fb);
    if (fb.len == 0) return false;
    const toks = splitCssTokens(vctx.alloc, fb);
    if (toks.len != 1) return false;
    const t = toks[0];
    if (eqlIgnoreCase(t, "auto") || eqlIgnoreCase(t, "none")) return false;
    if (!allow_anchor && containsFuncIgnoreCase(t, "anchor")) return false;
    if (startsWithIgnoreCase(t, "anchor(")) return isValidAnchorCall(vctx, t, allow_anchor);
    if (startsWithIgnoreCase(t, "anchor-size(")) return isValidAnchorCall(vctx, t, allow_anchor);
    return isValidLenPct(vctx, t, true);
}

fn isValidAnchorCall(vctx: CssValCtx, raw_call: []const u8, allow_anchor: bool): bool {
    const call = trimCss(raw_call);
    const is_size = startsWithIgnoreCase(call, "anchor-size(");
    const is_pos = !is_size && startsWithIgnoreCase(call, "anchor(");
    if (!is_size && !is_pos) return false;
    if (is_pos && !allow_anchor) return false;
    if (call.len < 2 || call[call.len - 1] != ')') return false;
    const open_idx: usize = if (is_size) 11 else 6;
    const inner = call[open_idx + 1 .. call.len - 1];
    // Verify parenthesis balance and count top-level commas.
    let pd: i32 = 0;
    let comma_count: usize = 0;
    let first_comma: usize? = null;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        const c = inner[i];
        if (c == '(') pd += 1
        else if (c == ')') {
            pd -= 1;
            if (pd < 0) return false;
        } else if (c == ',' && pd == 0) {
            if (comma_count == 0) first_comma = i;
            comma_count += 1;
        }
    }
    if (pd != 0 || comma_count > 1) return false;

    const head = trimCss(if (ci := first_comma) inner[0..ci] else inner);
    if (ci := first_comma) {
        const fb = trimCss(inner[ci + 1 ..]);
        if (!isValidAnchorFallback(vctx, fb, allow_anchor)) return false;
    }

    const htoks = splitCssTokens(vctx.alloc, head);
    if (is_pos) {
        if (htoks.len == 1) {
            return isValidAnchorSideTok(vctx, htoks[0]);
        }
        if (htoks.len == 2) {
            if (isValidDashedIdent(htoks[0]) && isValidAnchorSideTok(vctx, htoks[1])) return true;
            if (isValidAnchorSideTok(vctx, htoks[0]) && isValidDashedIdent(htoks[1])) return true;
            return false;
        }
        return false;
    } else {
        // anchor-size()
        if (htoks.len == 0) {
            // anchor-size() with no comma is valid; anchor-size(, 10px) is invalid
            return first_comma == null;
        }
        if (htoks.len == 1) {
            if (isValidDashedIdent(htoks[0]) || isValidAnchorSizeKw(htoks[0])) return true;
            if (first_comma == null && isValidAnchorFallback(vctx, htoks[0], allow_anchor)) return true;
            return false;
        }
        if (htoks.len == 2) {
            if (isValidDashedIdent(htoks[0]) && isValidAnchorSizeKw(htoks[1])) return true;
            if (isValidAnchorSizeKw(htoks[0]) && isValidDashedIdent(htoks[1])) return true;
            return false;
        }
        return false;
    }
}

fn validateAllAnchorCallsInExpr(vctx: CssValCtx, expr: []const u8, allow_anchor: bool, allow_anchor_size: bool): bool {
    let i: usize = 0;
    while (i < expr.len) {
        const at_boundary = (i == 0 || !isIdentChar(expr[i - 1]));
        if (at_boundary) {
            let fn_len: usize = 0;
            let is_size = false;
            if (i + 12 <= expr.len && startsWithIgnoreCase(expr[i..], "anchor-size(")) {
                fn_len = 12;
                is_size = true;
            } else if (i + 7 <= expr.len && startsWithIgnoreCase(expr[i..], "anchor(")) {
                fn_len = 7;
                is_size = false;
            }
            if (fn_len > 0) {
                if (is_size && !allow_anchor_size) return false;
                if (!is_size && !allow_anchor) return false;
                // Find matching ')'
                let pd: i32 = 1;
                let j: usize = i + fn_len;
                while (j < expr.len && pd > 0) : (j += 1) {
                    if (expr[j] == '(') pd += 1
                    else if (expr[j] == ')') pd -= 1;
                }
                if (pd != 0) return false;
                const call_slice = expr[i..j];
                if (!isValidAnchorCall(vctx, call_slice, allow_anchor)) return false;
                i = j;
                continue;
            }
        }
        i += 1;
    }
    return true;
}

/// Position-area axis group classification:
/// 0=invalid, 1=horizontal, 2=vertical, 3=block, 4=inline, 5=self-block, 6=self-inline,
/// 7=start-end, 8=self-start-end, 9=center, 10=span-all, 11=none
fn posAreaGroup(t: []const u8): u8 {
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

fn isValidPositionArea(alloc: std.mem.Allocator, v_lower: []const u8): bool {
    const toks = splitCssTokens(alloc, v_lower);
    if (toks.len == 1) return posAreaGroup(toks[0]) != 0;
    if (toks.len != 2) return false;
    const g1 = posAreaGroup(toks[0]);
    const g2 = posAreaGroup(toks[1]);
    if (g1 == 0 || g2 == 0 || g1 == 11 || g2 == 11) return false;
    // center / span-all combine with any non-none group
    if (g1 == 9 || g1 == 10 || g2 == 9 || g2 == 10) return true;
    // Compatible orthogonal axis pairs
    if ((g1 == 1 && g2 == 2) || (g1 == 2 && g2 == 1)) return true;
    if ((g1 == 3 && g2 == 4) || (g1 == 4 && g2 == 3)) return true;
    if ((g1 == 5 && g2 == 6) || (g1 == 6 && g2 == 5)) return true;
    // Logical generic pairs
    if (g1 == 7 && g2 == 7) return true;
    if (g1 == 8 && g2 == 8) return true;
    return false;
}

fn isValidLenPct(vctx: CssValCtx, raw_tok: []const u8, allow_negative: bool): bool {
    let tok = raw_tok;
    if (startsWithIgnoreCase(tok, "var(") || startsWithIgnoreCase(tok, "attr(") || isValidRandomItemCall(vctx.alloc, tok) || isValidRandomCall(tok)) return true;
    if (startsWithIgnoreCase(tok, "anchor(") || startsWithIgnoreCase(tok, "anchor-size(")) {
        return isValidAnchorCall(vctx, tok, true);
    }
    const is_math_fn = startsWithAnyFuncIgnoreCase(tok, SL_115[0..]);
    if (is_math_fn) {
        let bal: i32 = 0;
        for (ch of tok) {
            if (ch == '(') bal += 1
            else if (ch == ')') bal -= 1;
        }
        if (bal > 0) {
            let buf = vctx.alloc.alloc(u8, tok.len + @as(usize, @intCast(bal))) catch return false;
            @memcpy(buf[0..tok.len], tok);
            let k: usize = 0;
            while (k < @as(usize, @intCast(bal))) : (k += 1) buf[tok.len + k] = ')';
            tok = buf;
        }
        if (hasTooManyCalcTerms(tok)) return false;
        if (containsWordIgnoreCase(tok, "none")) {
            if (cleaned := stripValidClampNone(vctx.alloc, tok, "0px")) {
                tok = cleaned;
            } else {
                return false;
            }
        }
        if (hasInvalidCalcUnitMix(vctx.alloc, tok)) return false;
        if (!containsStr(tok, "/") &&
            !containsFuncIgnoreCase(tok, "progress") &&
            !containsFuncIgnoreCase(tok, "media-progress") &&
            !containsFuncIgnoreCase(tok, "container-progress") &&
            !containsFuncIgnoreCase(tok, "calc-size") &&
            !containsFuncIgnoreCase(tok, "anchor") &&
            !containsFuncIgnoreCase(tok, "anchor-size")) {
            const mres = checkMathExprDim(vctx.alloc, tok);
            if (!mres.ok) return false;
            if (!containsFuncIgnoreCase(tok, "var") &&
                !containsFuncIgnoreCase(tok, "env") &&
                !containsFuncIgnoreCase(tok, "attr")) {
                if (mres.dim == .number || mres.dim == .angle) return false;
            }
        }
    }
    const has_unit_mul_div = containsStr(tok, "/") && (hasUnitMulOrStar(tok, true) || hasCalcDivByDimension(tok));
    if (!has_unit_mul_div &&
        !hasNewViewportUnit(tok) &&
        !containsFuncIgnoreCase(tok, "progress") &&
        !containsFuncIgnoreCase(tok, "media-progress") &&
        !containsFuncIgnoreCase(tok, "container-progress") &&
        !containsFuncIgnoreCase(tok, "calc-mix") &&
        !containsFuncIgnoreCase(tok, "calc-size") &&
        !containsWordIgnoreCase(tok, "infinity") &&
        !containsWordIgnoreCase(tok, "nan") &&
        !containsFuncIgnoreCase(tok, "anchor") &&
        !containsFuncIgnoreCase(tok, "anchor-size") &&
        !containsFuncIgnoreCase(tok, "sibling-index") &&
        !containsFuncIgnoreCase(tok, "sibling-count")) {
        if (r := callGlobalBool1Bool(vctx, "__capsurf_is_valid_css_len_pct", tok, allow_negative)) return r;
    }
    if (startsWithIgnoreCase(tok, "env(")) return isValidEnvSyntax(vctx.alloc, tok);
    if (is_math_fn) {
        if (!isValidCalcSyntax(vctx, tok)) return false;
        if (has_unit_mul_div) {
            const mres = checkMathExprDim(vctx.alloc, tok);
            return mres.ok && (mres.is_opaque || mres.dim == .length || mres.dim == .pct || mres.dim == .length_pct);
        }
        // Reject angle/time/freq/res units in length-pct
        let k: usize = 0;
        while (k < tok.len) : (k += 1) {
            if (isDigit(tok[k]) || tok[k] == '.') {
                let j = k;
                while (j < tok.len && (isDigit(tok[j]) || tok[j] == '.')) : (j += 1) {}
                if (j < tok.len && isAlpha(tok[j])) {
                    let ue = j;
                    while (ue < tok.len && isAlpha(tok[ue])) : (ue += 1) {}
                    const u = tok[j..ue];
                    if (inStringListIgnoreCase(u, VALID_ANG_UNITS[0..]) ||
                        inStringListIgnoreCase(u, VALID_TIME_UNITS[0..]) ||
                        inStringListIgnoreCase(u, VALID_FREQ_UNITS[0..]) ||
                        inStringListIgnoreCase(u, SL_3[0..])) {
                        return false;
                    }
                }
                k = j;
            }
        }
        if (!containsUnitToken(tok) && !containsFuncIgnoreCase(tok, "var") && !containsFuncIgnoreCase(tok, "env") && !containsFuncIgnoreCase(tok, "anchor") && !containsFuncIgnoreCase(tok, "anchor-size") && !containsStr(tok, "%")) {
            return false;
        }
        return true;
    }
    if (isZeroLiteral(tok)) return allow_negative || !std.mem.eql(u8, tok, "-0");
    const nend = scanNumberPrefix(tok) orelse return false;
    if (nend >= tok.len) return false;
    const unit = tok[nend..];
    if (!isLenPctUnit(unit)) return false;
    const num_val = parseFloatSlice(tok[0..nend]) orelse return false;
    if (!allow_negative && num_val < 0.0) return false;
    return true;
}

// =========================================================================
// 4. Keyword Property Lookup Table
// =========================================================================

struct KeywordPropEntry {
    prop: []const u8,
    values: []const []const u8,
}

const LINE_STYLE_KW: [10][]const u8 = ["none", "hidden", "dotted", "dashed", "solid", "double", "groove", "ridge", "inset", "outset"];
const OVERFLOW_KW: [5][]const u8 = ["visible", "hidden", "clip", "scroll", "auto"];
const OVERFLOW_WRAP_KW: [3][]const u8 = ["normal", "break-word", "anywhere"];
const BREAK_PAGE_KW: [14][]const u8 = ["auto", "avoid", "always", "all", "avoid-page", "page", "left", "right", "recto", "verso", "avoid-column", "column", "avoid-region", "region"];

fn replaceWordSizeWithPx(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        if (i + 4 <= s.len && eqlIgnoreCase(s[i .. i + 4], "size") &&
            (i == 0 || !isIdentChar(s[i - 1])) &&
            (i + 4 == s.len || !isIdentChar(s[i + 4]))) {
            out.appendSlice(alloc, "10px") catch return s;
            i += 4;
            continue;
        }
        out.append(alloc, s[i]) catch return s;
        i += 1;
    }
    return out.items;
}

fn isValidCalcSize(vctx: CssValCtx, prop: []const u8, raw_tok: []const u8): bool {
    const t = trimCss(raw_tok);
    if (!startsWithIgnoreCase(t, "calc-size(") || t.len < 12 || t[t.len - 1] != ')') return false;
    let d: i32 = 0;
    let k: usize = 9;
    while (k < t.len) : (k += 1) {
        if (t[k] == '(') d += 1
        else if (t[k] == ')') {
            d -= 1;
            if (d == 0 && k + 1 < t.len) return false;
        }
    }
    if (d != 0) return false;
    const inner = trimCss(t[10 .. t.len - 1]);
    if (inner.len == 0) return false;
    const args = splitTopLevelComma(vctx.alloc, inner);
    if (args.len != 2) return false;
    const basis = trimCss(args[0]);
    const calc_sum = trimCss(args[1]);
    if (basis.len == 0 || calc_sum.len == 0) return false;
    let basis_is_any = false;
    if (std.mem.eql(u8, basis, "any")) {
        basis_is_any = true;
    } else if (std.mem.eql(u8, basis, "auto")) {
        if (startsWith(prop, "max-")) return false;
    } else if (std.mem.eql(u8, basis, "content")) {
        if (!std.mem.eql(u8, prop, "flex-basis")) return false;
    } else if (std.mem.eql(u8, basis, "min-content") || std.mem.eql(u8, basis, "max-content") || std.mem.eql(u8, basis, "fit-content") || std.mem.eql(u8, basis, "stretch") || std.mem.eql(u8, basis, "contain")) {
        // valid intrinsic basis
    } else if (startsWithIgnoreCase(basis, "calc-size(")) {
        if (!isValidCalcSize(vctx, prop, basis)) return false;
    } else {
        if (isZeroLiteral(basis)) return false;
        if (!isValidLenPct(vctx, basis, true)) return false;
    }
    if (containsFuncIgnoreCase(calc_sum, "calc-size")) return false;
    if (isZeroLiteral(calc_sum)) return false;
    if (basis_is_any && containsWordIgnoreCase(calc_sum, "size")) return false;
    const sum_rep = if (basis_is_any) calc_sum else replaceWordSizeWithPx(vctx.alloc, calc_sum);
    const wrapped = std.fmt.allocPrint(vctx.alloc, "calc({s})", .{ sum_rep }) catch return false;
    return isValidLenPct(vctx, wrapped, true);
}

fn isValidIdentFnCalls(raw: []const u8): bool {
    let i: usize = 0;
    let found = false;
    while (i + 6 <= raw.len) : (i += 1) {
        if (eqlIgnoreCase(raw[i .. i + 6], "ident(") && (i == 0 || !isIdentChar(raw[i - 1]))) {
            found = true;
            let d: i32 = 1;
            let in_sq = false;
            let in_dq = false;
            let j: usize = i + 6;
            while (j < raw.len && d > 0) : (j += 1) {
                const c = raw[j];
                if (in_sq) {
                    if (c == '\\' && j + 1 < raw.len) { j += 1; continue; }
                    if (c == '\'') in_sq = false;
                    continue;
                }
                if (in_dq) {
                    if (c == '\\' && j + 1 < raw.len) { j += 1; continue; }
                    if (c == '"') in_dq = false;
                    continue;
                }
                if (c == '\'') { in_sq = true; continue; }
                if (c == '"') { in_dq = true; continue; }
                if (c == '(') d += 1
                else if (c == ')') d -= 1
                else if (c == ',' && d == 1) return false;
            }
            if (d != 0 || in_sq || in_dq) return false;
            const body = trimCss(raw[i + 6 .. j - 1]);
            if (body.len == 0) return false;
            i = j - 1;
        }
    }
    return found;
}

fn isValidAttrSyntaxType(raw_syn: []const u8): bool {
    const syn = trimCss(raw_syn);
    if (syn.len == 0) return false;
    if (std.mem.eql(u8, syn, "*")) return true;
    let start: usize = 0;
    let i: usize = 0;
    while (i <= syn.len) : (i += 1) {
        if (i == syn.len || syn[i] == '|') {
            const branch = trimCss(syn[start..i]);
            if (branch.len == 0) return false;
            if (eqlIgnoreCase(branch, "string")) return false;
            let b = branch;
            if (b.len > 1 && (b[b.len - 1] == '+' || b[b.len - 1] == '#')) {
                b = trimCss(b[0 .. b.len - 1]);
                if (b.len == 0) return false;
            }
            if (b[0] == '<') {
                if (b.len < 3 || b[b.len - 1] != '>') return false;
                const inner = b[1 .. b.len - 1];
                const known: [17][]const u8 = [
                    "length", "number", "percentage", "length-percentage", "color",
                    "image", "url", "integer", "angle", "time", "resolution",
                    "transform-function", "transform-list", "custom-ident", "ident",
                    "string", "syntax",
                ];
                let ok = false;
                for (k of known) {
                    if (eqlIgnoreCase(inner, k)) { ok = true; break; }
                }
                if (!ok) return false;
            }
            start = i + 1;
        }
    }
    return true;
}

fn isValidSingleAttrBody(inner: []const u8): bool {
    let comma_idx: usize? = null;
    let cd: i32 = 0;
    let csq = false;
    let cdq = false;
    let k: usize = 0;
    while (k < inner.len) : (k += 1) {
        const ch = inner[k];
        if (csq) { if (ch == '\\' && k + 1 < inner.len) { k += 1; continue; } if (ch == '\'') csq = false; continue; }
        if (cdq) { if (ch == '\\' && k + 1 < inner.len) { k += 1; continue; } if (ch == '"') cdq = false; continue; }
        if (ch == '\'') { csq = true; continue; }
        if (ch == '"') { cdq = true; continue; }
        if (ch == '(' || ch == '[' || ch == '{') { cd += 1; continue; }
        if (ch == ')' || ch == ']' || ch == '}') { if (cd > 0) cd -= 1; continue; }
        if (ch == ',' && cd == 0) { comma_idx = k; break; }
    }
    const head = trimCss(if (ci := comma_idx) inner[0..ci] else inner);
    if (head.len == 0) return false;
    let pos: usize = 0;
    if (startsWithIgnoreCase(head, "var(")) {
        let vd: i32 = 1;
        pos = 4;
        while (pos < head.len && vd > 0) : (pos += 1) {
            if (head[pos] == '(') vd += 1 else if (head[pos] == ')') vd -= 1;
        }
        if (vd != 0) return false;
    } else {
        while (pos < head.len && !isCssWs(head[pos])) : (pos += 1) {}
        const aname = head[0..pos];
        if (aname.len == 0) return false;
        for (ac of aname) {
            if (!isIdentChar(ac) && ac != '|' && ac != '*' && ac < 0x80) return false;
        }
    }
    const rest = trimCss(head[pos..]);
    if (rest.len == 0) return true;
    if (startsWithIgnoreCase(rest, "var(")) return true;
    if (eqlIgnoreCase(rest, "raw-string")) return true;
    if (eqlIgnoreCase(rest, "string")) return false;
    if (startsWithIgnoreCase(rest, "type(") && rest[rest.len - 1] == ')') {
        return isValidAttrSyntaxType(rest[5 .. rest.len - 1]);
    }
    if (rest[0] == '%') return rest.len == 1;
    for (rc of rest) {
        if (!isIdentChar(rc) && rc < 0x80) return false;
    }
    return true;
}

fn isValidAttrCalls(raw: []const u8): bool {
    let i: usize = 0;
    let found = false;
    while (i + 5 <= raw.len) : (i += 1) {
        if (eqlIgnoreCase(raw[i .. i + 5], "attr(") && (i == 0 || !isIdentChar(raw[i - 1]))) {
            found = true;
            let d: i32 = 1;
            let in_sq = false;
            let in_dq = false;
            let j: usize = i + 5;
            while (j < raw.len && d > 0) : (j += 1) {
                const c = raw[j];
                if (in_sq) {
                    if (c == '\\' && j + 1 < raw.len) { j += 1; continue; }
                    if (c == '\'') in_sq = false;
                    continue;
                }
                if (in_dq) {
                    if (c == '\\' && j + 1 < raw.len) { j += 1; continue; }
                    if (c == '"') in_dq = false;
                    continue;
                }
                if (c == '\'') { in_sq = true; continue; }
                if (c == '"') { in_dq = true; continue; }
                if (c == '(') d += 1
                else if (c == ')') d -= 1;
            }
            if (in_sq || in_dq) return false;
            if (d != 0) {
                if (j != raw.len) return false;
                if (!isValidSingleAttrBody(raw[i + 5 .. j])) return false;
                break;
            }
            if (!isValidSingleAttrBody(raw[i + 5 .. j - 1])) return false;
            i = j - 1;
        }
    }
    return found;
}

fn isValidInheritCalls(raw: []const u8): bool {
    let i: usize = 0;
    let found = false;
    while (i + 8 <= raw.len) : (i += 1) {
        if (eqlIgnoreCase(raw[i .. i + 8], "inherit(") && (i == 0 || !isIdentChar(raw[i - 1]))) {
            found = true;
            let d: i32 = 1;
            let in_sq = false;
            let in_dq = false;
            let j: usize = i + 8;
            while (j < raw.len && d > 0) : (j += 1) {
                const c = raw[j];
                if (in_sq) {
                    if (c == '\\' && j + 1 < raw.len) { j += 1; continue; }
                    if (c == '\'') in_sq = false;
                    continue;
                }
                if (in_dq) {
                    if (c == '\\' && j + 1 < raw.len) { j += 1; continue; }
                    if (c == '"') in_dq = false;
                    continue;
                }
                if (c == '\'') { in_sq = true; continue; }
                if (c == '"') { in_dq = true; continue; }
                if (c == '(') d += 1
                else if (c == ')') d -= 1;
            }
            if (d != 0 || in_sq || in_dq) return false;
            const inner = raw[i + 8 .. j - 1];
            let comma_idx: usize? = null;
            let cd: i32 = 0;
            let csq = false;
            let cdq = false;
            let k: usize = 0;
            while (k < inner.len) : (k += 1) {
                const ch = inner[k];
                if (csq) { if (ch == '\\' && k + 1 < inner.len) { k += 1; continue; } if (ch == '\'') csq = false; continue; }
                if (cdq) { if (ch == '\\' && k + 1 < inner.len) { k += 1; continue; } if (ch == '"') cdq = false; continue; }
                if (ch == '\'') { csq = true; continue; }
                if (ch == '"') { cdq = true; continue; }
                if (ch == '(' || ch == '[' || ch == '{') { cd += 1; continue; }
                if (ch == ')' || ch == ']' || ch == '}') { if (cd == 0) return false; cd -= 1; continue; }
                if (ch == ',' && cd == 0) { comma_idx = k; break; }
            }
            const name_raw = if (ci := comma_idx) inner[0..ci] else inner;
            const name_trim = trimCss(name_raw);
            if (!startsWith(name_trim, "--") || name_trim.len <= 2 || !isValidDashedIdent(name_trim)) return false;
            if (ci := comma_idx) {
                if (!isValidCustomDeclValue(inner[ci + 1 ..], true)) return false;
            }
            i = j - 1;
        }
    }
    return found;
}

const KEYWORD_CSS_PROPS: [88]KeywordPropEntry = [
    KeywordPropEntry{ prop: "float", values: SL_4[0..] },
    KeywordPropEntry{ prop: "clear", values: SL_5[0..] },
    KeywordPropEntry{ prop: "visibility", values: SL_6[0..] },
    KeywordPropEntry{ prop: "position", values: SL_7[0..] },
    KeywordPropEntry{ prop: "box-sizing", values: SL_8[0..] },
    KeywordPropEntry{ prop: "overflow-x", values: OVERFLOW_KW[0..] },
    KeywordPropEntry{ prop: "overflow-y", values: OVERFLOW_KW[0..] },
    KeywordPropEntry{ prop: "overflow-block", values: OVERFLOW_KW[0..] },
    KeywordPropEntry{ prop: "overflow-inline", values: OVERFLOW_KW[0..] },
    KeywordPropEntry{ prop: "overflow-wrap", values: OVERFLOW_WRAP_KW[0..] },
    KeywordPropEntry{ prop: "word-wrap", values: OVERFLOW_WRAP_KW[0..] },
    KeywordPropEntry{ prop: "word-break", values: SL_9[0..] },
    KeywordPropEntry{ prop: "hyphens", values: SL_10[0..] },
    KeywordPropEntry{ prop: "line-break", values: SL_11[0..] },
    KeywordPropEntry{ prop: "text-align", values: SL_12[0..] },
    KeywordPropEntry{ prop: "text-align-all", values: SL_13[0..] },
    KeywordPropEntry{ prop: "text-align-last", values: SL_14[0..] },
    KeywordPropEntry{ prop: "text-justify", values: SL_15[0..] },
    KeywordPropEntry{ prop: "text-group-align", values: SL_16[0..] },
    KeywordPropEntry{ prop: "text-spacing-trim", values: SL_17[0..] },
    KeywordPropEntry{ prop: "interactivity", values: SL_18[0..] },
    KeywordPropEntry{ prop: "text-wrap-mode", values: SL_19[0..] },
    KeywordPropEntry{ prop: "text-wrap-style", values: SL_20[0..] },
    KeywordPropEntry{ prop: "white-space-collapse", values: SL_21[0..] },
    KeywordPropEntry{ prop: "clip-rule", values: SL_22[0..] },
    KeywordPropEntry{ prop: "mask-type", values: SL_23[0..] },
    KeywordPropEntry{ prop: "scroll-axis-lock", values: SL_24[0..] },
    KeywordPropEntry{ prop: "scroll-target-group", values: SL_25[0..] },
    KeywordPropEntry{ prop: "font-kerning", values: SL_26[0..] },
    KeywordPropEntry{ prop: "font-optical-sizing", values: SL_27[0..] },
    KeywordPropEntry{ prop: "border-top-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "border-right-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "border-bottom-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "border-left-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "border-block-start-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "border-block-end-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "border-inline-start-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "border-inline-end-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "break-before", values: BREAK_PAGE_KW[0..] },
    KeywordPropEntry{ prop: "break-after", values: BREAK_PAGE_KW[0..] },
    KeywordPropEntry{ prop: "break-inside", values: SL_28[0..] },
    KeywordPropEntry{ prop: "box-decoration-break", values: SL_29[0..] },
    KeywordPropEntry{ prop: "text-decoration-style", values: SL_30[0..] },
    KeywordPropEntry{ prop: "text-decoration-skip-ink", values: SL_31[0..] },
    KeywordPropEntry{ prop: "flex-direction", values: SL_32[0..] },
    KeywordPropEntry{ prop: "flex-wrap", values: SL_33[0..] },
    KeywordPropEntry{ prop: "grid-lanes-pack", values: SL_34[0..] },
    KeywordPropEntry{ prop: "column-fill", values: SL_35[0..] },
    KeywordPropEntry{ prop: "column-span", values: SL_36[0..] },
    KeywordPropEntry{ prop: "column-rule-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "row-rule-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "rule-style", values: LINE_STYLE_KW[0..] },
    KeywordPropEntry{ prop: "transform-box", values: SL_37[0..] },
    KeywordPropEntry{ prop: "transform-style", values: SL_38[0..] },
    KeywordPropEntry{ prop: "backface-visibility", values: SL_39[0..] },
    KeywordPropEntry{ prop: "isolation", values: SL_40[0..] },
    KeywordPropEntry{ prop: "table-layout", values: SL_41[0..] },
    KeywordPropEntry{ prop: "caption-side", values: SL_42[0..] },
    KeywordPropEntry{ prop: "empty-cells", values: SL_43[0..] },
    KeywordPropEntry{ prop: "border-collapse", values: SL_44[0..] },
    KeywordPropEntry{ prop: "resize", values: SL_45[0..] },
    KeywordPropEntry{ prop: "direction", values: SL_46[0..] },
    KeywordPropEntry{ prop: "unicode-bidi", values: SL_47[0..] },
    KeywordPropEntry{ prop: "writing-mode", values: SL_48[0..] },
    KeywordPropEntry{ prop: "pointer-events", values: SL_49[0..] },
    KeywordPropEntry{ prop: "user-select", values: SL_50[0..] },
    KeywordPropEntry{ prop: "font-variant-caps", values: SL_51[0..] },
    KeywordPropEntry{ prop: "font-variant-emoji", values: SL_52[0..] },
    KeywordPropEntry{ prop: "font-variant-position", values: SL_53[0..] },
    KeywordPropEntry{ prop: "font-synthesis-weight", values: SL_54[0..] },
    KeywordPropEntry{ prop: "font-synthesis-style", values: SL_55[0..] },
    KeywordPropEntry{ prop: "font-synthesis-small-caps", values: SL_56[0..] },
    KeywordPropEntry{ prop: "font-synthesis-position", values: SL_57[0..] },
    KeywordPropEntry{ prop: "list-style-position", values: SL_58[0..] },
    KeywordPropEntry{ prop: "scroll-behavior", values: SL_59[0..] },
    KeywordPropEntry{ prop: "image-rendering", values: SL_60[0..] },
    KeywordPropEntry{ prop: "appearance", values: SL_61[0..] },
    KeywordPropEntry{ prop: "continue", values: SL_62[0..] },
    KeywordPropEntry{ prop: "scrollbar-width", values: SL_63[0..] },
    KeywordPropEntry{ prop: "field-sizing", values: SL_64[0..] },
    KeywordPropEntry{ prop: "column-wrap", values: SL_65[0..] },
    KeywordPropEntry{ prop: "caret-shape", values: SL_66[0..] },
    KeywordPropEntry{ prop: "overlay", values: SL_67[0..] },
    KeywordPropEntry{ prop: "content-visibility", values: SL_68[0..] },
    KeywordPropEntry{ prop: "overflow-anchor", values: SL_69[0..] },
    KeywordPropEntry{ prop: "scroll-snap-stop", values: SL_70[0..] },
    KeywordPropEntry{ prop: "mask-border-mode", values: SL_71[0..] },
    KeywordPropEntry{ prop: "interpolate-size", values: SL_INTERP_SIZE[0..] },
];

fn lookupKeywordCssProp(prop: []const u8): ([]const []const u8)? {
    for (entry of KEYWORD_CSS_PROPS) {
        if (std.mem.eql(u8, entry.prop, prop)) return entry.values;
    }
    return null;
}

const STANDARD_MARGIN_PADDING_PROPS: [23][]const u8 = ["margin", "margin-top", "margin-right", "margin-bottom", "margin-left", "margin-block", "margin-block-start", "margin-block-end", "margin-inline", "margin-inline-start", "margin-inline-end", "margin-trim", "padding", "padding-top", "padding-right", "padding-bottom", "padding-left", "padding-block", "padding-block-start", "padding-block-end", "padding-inline", "padding-inline-start", "padding-inline-end"];

// =========================================================================
// 5. Identifiers, Positions, Shapes, Display & Intrinsic Sizes
// =========================================================================

fn isValidCssIdent(t: []const u8): bool {
    if (t.len == 0) return false;
    let idx: usize = 0;
    while (idx < t.len && t[idx] == '-') : (idx += 1) {}
    let has_start = false;
    let ci = idx;
    while (ci < t.len) : (ci += 1) {
        const b = t[ci];
        if (b == '\\') {
            if (ci + 1 >= t.len) return false;
            if (isHexDigit(t[ci + 1])) {
                let hex_count: usize = 0;
                while (ci + 1 < t.len && hex_count < 6 && isHexDigit(t[ci + 1])) {
                    ci += 1;
                    hex_count += 1;
                }
                if (ci + 1 < t.len && isCssWs(t[ci + 1])) {
                    ci += 1;
                }
            } else {
                ci += 1;
            }
            has_start = true;
            continue;
        }
        const cp_len = std.unicode.utf8ByteSequenceLength(b) catch return false;
        if (ci + cp_len > t.len) return false;
        const cp: u32 = if (cp_len == 1) @as(u32, b) else (std.unicode.utf8Decode(t[ci .. ci + cp_len]) catch return false);
        ci += cp_len - 1;
        const is_asc_start = (cp >= 0x41 && cp <= 0x5a) || (cp >= 0x61 && cp <= 0x7a) || cp == 0x5f;
        const is_asc_digit = cp >= 0x30 && cp <= 0x39;
        const is_non_asc = cp == 0xb7 || (cp >= 0xc0 && cp <= 0xd6) || (cp >= 0xd8 && cp <= 0xf6) ||
            (cp >= 0xf8 && cp <= 0x37d) || (cp >= 0x37f && cp <= 0x1fff) || cp == 0x200c || cp == 0x200d ||
            cp == 0x203f || cp == 0x2040 || (cp >= 0x2070 && cp <= 0x218f) || (cp >= 0x2c00 && cp <= 0x2fef) ||
            (cp >= 0x3001 && cp <= 0xd7ff) || (cp >= 0xf900 && cp <= 0xfdcf) || (cp >= 0xfdf0 && cp <= 0xfffd) || cp >= 0x10000;
        if (!has_start) {
            if (!is_asc_start && !is_non_asc) return false;
            has_start = true;
        } else {
            if (!is_asc_start && !is_asc_digit && cp != 0x2d && !is_non_asc) return false;
        }
    }
    return has_start;
}

fn isValidCustomIdent(t: []const u8): bool {
    if (inStringListIgnoreCase(t, SL_72[0..])) {
        return false;
    }
    if (startsWith(t, "--")) return t.len > 2 && isValidCssIdent(t[2..]);
    return isValidCssIdent(t);
}

fn isValidDashedIdent(t: []const u8): bool {
    if (!startsWith(t, "--") || t.len < 2) return false;
    for (ch of t[2..]) {
        if (isCssWs(ch) || ch == ',' || ch == ';' || ch == '(' || ch == ')') return false;
    }
    return true;
}

fn isValidDisplayFallback(alloc: std.mem.Allocator, raw_lower: []const u8): bool {
    const toks = splitCssTokens(alloc, raw_lower);
    if (toks.len == 0) return false;
    if (toks.len == 1) {
        const SINGLE: [35][]const u8 = ["none", "contents", "inline-block", "inline-table", "inline-flex", "inline-grid", "table-row-group", "table-header-group", "table-footer-group", "table-row", "table-cell", "table-column-group", "table-column", "table-caption", "ruby-base", "ruby-text", "ruby-base-container", "ruby-text-container", "math", "inline", "block", "run-in", "flow", "flow-root", "table", "flex", "grid", "grid-lanes", "inline-grid-lanes", "ruby", "list-item", "-webkit-box", "-webkit-inline-box", "-webkit-flex", "-webkit-inline-flex"];
        return inStringList(toks[0], SINGLE[0..]);
    }
    const OUTSIDE: [3][]const u8 = ["block", "inline", "run-in"];
    const INSIDE: [8][]const u8 = ["flow", "flow-root", "table", "flex", "grid", "grid-lanes", "ruby", "math"];
    let has_outer = false;
    let inner_val: []const u8 = "";
    let list_item = false;
    for (t of toks) {
        if (inStringList(t, OUTSIDE[0..])) {
            if (has_outer) return false;
            has_outer = true;
        } else if (inStringList(t, INSIDE[0..])) {
            if (inner_val.len > 0) return false;
            inner_val = t;
        } else if (std.mem.eql(u8, t, "list-item")) {
            if (list_item) return false;
            list_item = true;
        } else {
            return false;
        }
    }
    if (list_item && inner_val.len > 0 && !std.mem.eql(u8, inner_val, "flow") && !std.mem.eql(u8, inner_val, "flow-root")) {
        return false;
    }
    return true;
}

fn isPosHX(s: []const u8): bool {
    return std.mem.eql(u8, s, "left") || std.mem.eql(u8, s, "center") || std.mem.eql(u8, s, "right") || std.mem.eql(u8, s, "x-start") || std.mem.eql(u8, s, "x-end");
}

fn isPosVY(s: []const u8): bool {
    return std.mem.eql(u8, s, "top") || std.mem.eql(u8, s, "center") || std.mem.eql(u8, s, "bottom") || std.mem.eql(u8, s, "y-start") || std.mem.eql(u8, s, "y-end");
}

fn isPosEX(s: []const u8): bool {
    return std.mem.eql(u8, s, "left") || std.mem.eql(u8, s, "right") || std.mem.eql(u8, s, "x-start") || std.mem.eql(u8, s, "x-end");
}

fn isPosEY(s: []const u8): bool {
    return std.mem.eql(u8, s, "top") || std.mem.eql(u8, s, "bottom") || std.mem.eql(u8, s, "y-start") || std.mem.eql(u8, s, "y-end");
}

fn isValidCssPositionTokens(vctx: CssValCtx, toks: []const []const u8, allow3: bool): bool {
    if (toks.len == 1) {
        return isPosHX(toks[0]) || isPosVY(toks[0]) || isValidLenPct(vctx, toks[0], true);
    }
    if (toks.len == 2) {
        const a = toks[0];
        const b = toks[1];
        if (isPosHX(a) && isPosVY(b)) return true;
        if (isPosVY(a) && isPosHX(b)) return true;
        if (isValidLenPct(vctx, a, true) && (isPosVY(b) || isValidLenPct(vctx, b, true))) return true;
        if (isPosHX(a) && isValidLenPct(vctx, b, true)) return true;
        return false;
    }
    if (allow3 && toks.len == 3) {
        if (isPosHX(toks[0]) && isPosEY(toks[1]) && isValidLenPct(vctx, toks[2], true)) return true;
        if (isPosEX(toks[0]) && isValidLenPct(vctx, toks[1], true) && isPosVY(toks[2])) return true;
        if (isPosVY(toks[0]) && isPosEX(toks[1]) && isValidLenPct(vctx, toks[2], true)) return true;
        if (isPosEY(toks[0]) && isValidLenPct(vctx, toks[1], true) && isPosHX(toks[2])) return true;
        return false;
    }
    if (toks.len == 4) {
        if (isPosEX(toks[0]) && isValidLenPct(vctx, toks[1], true) && isPosEY(toks[2]) && isValidLenPct(vctx, toks[3], true)) return true;
        if (isPosEY(toks[0]) && isValidLenPct(vctx, toks[1], true) && isPosEX(toks[2]) && isValidLenPct(vctx, toks[3], true)) return true;
    }
    return false;
}

fn isValidShapePos2(vctx: CssValCtx, toks: []const []const u8, allow_by: bool): bool {
    if (allow_by) {
        return toks.len == 2 && isValidLenPct(vctx, toks[0], true) && isValidLenPct(vctx, toks[1], true);
    }
    if (toks.len == 1) {
        const t = toks[0];
        return std.mem.eql(u8, t, "left") || std.mem.eql(u8, t, "right") ||
            std.mem.eql(u8, t, "top") || std.mem.eql(u8, t, "bottom") || std.mem.eql(u8, t, "center");
    }
    if (toks.len == 2) {
        const is_ok0 = isPosHX(toks[0]) || isPosVY(toks[0]) || isValidLenPct(vctx, toks[0], true);
        const is_ok1 = isPosHX(toks[1]) || isPosVY(toks[1]) || isValidLenPct(vctx, toks[1], true);
        return is_ok0 && is_ok1;
    }
    return false;
}

fn isValidShapeCp(vctx: CssValCtx, toks: []const []const u8): bool {
    if (toks.len == 0) return false;
    let pt = toks;
    if (toks.len >= 3 && std.mem.eql(u8, toks[toks.len - 2], "from")) {
        const orig = toks[toks.len - 1];
        if (!std.mem.eql(u8, orig, "start") && !std.mem.eql(u8, orig, "end") && !std.mem.eql(u8, orig, "origin")) return false;
        pt = toks[0 .. toks.len - 2];
    }
    return isValidShapePos2(vctx, pt, false);
}

fn isValidShapeFunc(vctx: CssValCtx, body: []const u8): bool {
    if (body.len == 0) return false;
    const segs = splitTopLevelComma(vctx.alloc, body);
    if (segs.len < 2) return false;
    const s0 = splitCssTokens(vctx.alloc, toLowerAlloc(vctx.alloc, segs[0]));
    if (s0.len == 0) return false;
    let f_idx: usize = 0;
    if (std.mem.eql(u8, s0[0], "nonzero") || std.mem.eql(u8, s0[0], "evenodd")) f_idx = 1;
    if (f_idx >= s0.len || !std.mem.eql(u8, s0[f_idx], "from")) return false;
    if (!isValidShapePos2(vctx, s0[f_idx + 1 ..], false)) return false;

    let k: usize = 1;
    while (k < segs.len) : (k += 1) {
        const low_seg = toLowerAlloc(vctx.alloc, segs[k]);
        // Replace '/' with ' / '
        let spaced: std.ArrayListUnmanaged(u8) = .empty;
        for (ch of low_seg) {
            if (ch == '/') {
                spaced.appendSlice(vctx.alloc, " / ") catch return false;
            } else {
                spaced.append(vctx.alloc, ch) catch return false;
            }
        }
        const st = splitCssTokens(vctx.alloc, spaced.items);
        if (st.len == 0) return false;
        const cmd = st[0];
        if (std.mem.eql(u8, cmd, "close")) {
            if (st.len != 1) return false;
            continue;
        }
        if (std.mem.eql(u8, cmd, "hline") || std.mem.eql(u8, cmd, "vline")) {
            if (st.len != 3 || (!std.mem.eql(u8, st[1], "to") && !std.mem.eql(u8, st[1], "by"))) return false;
            const v = st[2];
            if (std.mem.eql(u8, st[1], "to")) {
                const ok_kw = if (std.mem.eql(u8, cmd, "hline"))
                    (std.mem.eql(u8, v, "left") || std.mem.eql(u8, v, "center") || std.mem.eql(u8, v, "right") || std.mem.eql(u8, v, "x-start") || std.mem.eql(u8, v, "x-end"))
                else
                    (std.mem.eql(u8, v, "top") || std.mem.eql(u8, v, "center") || std.mem.eql(u8, v, "bottom") || std.mem.eql(u8, v, "y-start") || std.mem.eql(u8, v, "y-end"));
                if (!ok_kw && !isValidLenPct(vctx, v, true)) return false;
            } else {
                if (!isValidLenPct(vctx, v, true)) return false;
            }
            continue;
        }
        if (std.mem.eql(u8, cmd, "move") || std.mem.eql(u8, cmd, "line")) {
            if (st.len < 3 || (!std.mem.eql(u8, st[1], "to") && !std.mem.eql(u8, st[1], "by"))) return false;
            if (!isValidShapePos2(vctx, st[2..], std.mem.eql(u8, st[1], "by"))) return false;
            continue;
        }
        if (std.mem.eql(u8, cmd, "curve") || std.mem.eql(u8, cmd, "smooth")) {
            if (st.len < 3) return false;
            const dir = st[1];
            if (!std.mem.eql(u8, dir, "to") && !std.mem.eql(u8, dir, "by")) return false;
            let w_idx: usize? = null;
            let wi: usize = 2;
            while (wi < st.len) : (wi += 1) {
                if (std.mem.eql(u8, st[wi], "with")) { w_idx = wi; break; }
            }
            if (std.mem.eql(u8, cmd, "curve") && w_idx == null) return false;
            const pt_toks = if (w := w_idx) st[2..w] else st[2..];
            if (!isValidShapePos2(vctx, pt_toks, std.mem.eql(u8, dir, "by"))) return false;
            if (w := w_idx) {
                const rest = st[w + 1 ..];
                let slash_idx: usize? = null;
                let si: usize = 0;
                while (si < rest.len) : (si += 1) {
                    if (std.mem.eql(u8, rest[si], "/")) { slash_idx = si; break; }
                }
                if (std.mem.eql(u8, cmd, "smooth") && slash_idx != null) return false;
                if (sl := slash_idx) {
                    if (!isValidShapeCp(vctx, rest[0..sl]) || !isValidShapeCp(vctx, rest[sl + 1 ..])) return false;
                } else {
                    if (!isValidShapeCp(vctx, rest)) return false;
                }
            }
            continue;
        }
        if (std.mem.eql(u8, cmd, "arc")) {
            if (st.len < 5) return false;
            const dir = st[1];
            if (!std.mem.eql(u8, dir, "to") && !std.mem.eql(u8, dir, "by")) return false;
            let of_idx: usize? = null;
            let oi: usize = 2;
            while (oi < st.len) : (oi += 1) {
                if (std.mem.eql(u8, st[oi], "of")) { of_idx = oi; break; }
            }
            const of_i = of_idx orelse return false;
            if (of_i <= 2) return false;
            if (!isValidShapePos2(vctx, st[2..of_i], std.mem.eql(u8, dir, "by"))) return false;
            let ai = of_i + 1;
            let radii_cnt: usize = 0;
            while (ai < st.len && radii_cnt < 2 && isValidLenPct(vctx, st[ai], true)) {
                radii_cnt += 1;
                ai += 1;
            }
            if (radii_cnt == 0) return false;
            let seen_sweep = false;
            let seen_size = false;
            let seen_rot = false;
            while (ai < st.len) {
                if (std.mem.eql(u8, st[ai], "cw") || std.mem.eql(u8, st[ai], "ccw")) {
                    if (seen_sweep) return false;
                    seen_sweep = true;
                    ai += 1;
                } else if (std.mem.eql(u8, st[ai], "large") || std.mem.eql(u8, st[ai], "small")) {
                    if (seen_size) return false;
                    seen_size = true;
                    ai += 1;
                } else if (std.mem.eql(u8, st[ai], "rotate") && ai + 1 < st.len) {
                    if (seen_rot) return false;
                    seen_rot = true;
                    const rot = st[ai + 1];
                    ai += 2;
                    if (!startsWithIgnoreCase(rot, "calc(")) {
                        const nend = scanNumberPrefix(rot) orelse return false;
                        if (nend < rot.len && !inStringListIgnoreCase(rot[nend..], VALID_ANG_UNITS[0..])) return false;
                    }
                } else {
                    return false;
                }
            }
            continue;
        }
        return false;
    }
    return true;
}

fn isValidRoundRadii(vctx: CssValCtx, st: []const []const u8, r_idx: usize?): bool {
    const ri = r_idx orelse return true;
    const post = joinTokens(vctx.alloc, st[ri + 1 ..], " ");
    if (post.len == 0) return false;
    const sp = splitTopLevelSlash(vctx.alloc, post);
    if (sp.len > 2) return false;
    for (part of sp) {
        const rt = splitCssTokens(vctx.alloc, part);
        if (rt.len < 1 || rt.len > 4) return false;
        for (t of rt) {
            if (!isValidLenPct(vctx, t, false)) return false;
        }
    }
    return true;
}

fn isValidSvgPathString(path_str: []const u8): bool {
    const trimmed = trimCss(path_str);
    if (trimmed.len == 0) return false;
    if (trimmed[0] != 'M' && trimmed[0] != 'm') return false;
    let i: usize = 0;
    while (i < trimmed.len) {
        const ch = trimmed[i];
        const low_c = toLowerAscii(ch);
        const arity: usize = switch (low_c) {
            'm', 'l', 't' => 2,
            'h', 'v' => 1,
            'c' => 6,
            's', 'q' => 4,
            'a' => 7,
            'z' => 0,
            else => return false,
        };
        i += 1;
        let num_cnt: usize = 0;
        while (i < trimmed.len) {
            while (i < trimmed.len && (isCssWs(trimmed[i]) || trimmed[i] == ',')) : (i += 1) {}
            if (i >= trimmed.len) break;
            const c2 = trimmed[i];
            if (isAlpha(c2) && c2 != 'e' && c2 != 'E') break;
            const nend = scanNumberPrefix(trimmed[i..]) orelse return false;
            num_cnt += 1;
            i += nend;
        }
        if (arity == 0) {
            if (num_cnt != 0) return false;
        } else {
            if (num_cnt == 0 || (num_cnt % arity) != 0) return false;
        }
    }
    return true;
}

fn isValidShape(vctx: CssValCtx, sh: []const u8): bool {
    const open = std.mem.indexOfScalar(u8, sh, '(') orelse return false;
    if (!endsWith(sh, ")") || open == 0) return false;
    const fn_name = toLowerAlloc(vctx.alloc, sh[0..open]);
    for (c of fn_name) {
        if (!isAlpha(c) && c != '-') return false;
    }
    const body = trimCss(sh[open + 1 .. sh.len - 1]);
    if (std.mem.eql(u8, fn_name, "url")) return body.len > 0;
    if (std.mem.eql(u8, fn_name, "shape")) return isValidShapeFunc(vctx, body);

    if (std.mem.eql(u8, fn_name, "inset")) {
        if (splitTopLevelComma(vctx.alloc, body).len > 1) return false;
        const st = splitCssTokens(vctx.alloc, toLowerAlloc(vctx.alloc, body));
        let r_idx: usize? = null;
        let i: usize = 0;
        while (i < st.len) : (i += 1) {
            if (std.mem.eql(u8, st[i], "round")) { r_idx = i; break; }
        }
        const pre = if (ri := r_idx) st[0..ri] else st;
        if (pre.len < 1 || pre.len > 4) return false;
        for (t of pre) {
            if (!isValidLenPct(vctx, t, true)) return false;
        }
        return isValidRoundRadii(vctx, st, r_idx);
    }
    if (std.mem.eql(u8, fn_name, "circle") || std.mem.eql(u8, fn_name, "ellipse")) {
        if (splitTopLevelComma(vctx.alloc, body).len > 1) return false;
        const st = splitCssTokens(vctx.alloc, toLowerAlloc(vctx.alloc, body));
        let at_idx: usize? = null;
        let i: usize = 0;
        while (i < st.len) : (i += 1) {
            if (std.mem.eql(u8, st[i], "at")) { at_idx = i; break; }
        }
        const pre = if (ai := at_idx) st[0..ai] else st;
        if (ai := at_idx) {
            const pos_toks = st[ai + 1 ..];
            if (pos_toks.len == 0 || !isValidCssPositionTokens(vctx, pos_toks, false)) return false;
        }
        const RAD_KW: [4][]const u8 = ["closest-side", "farthest-side", "closest-corner", "farthest-corner"];
        if (std.mem.eql(u8, fn_name, "circle")) {
            if (pre.len > 1) return false;
            if (pre.len == 1 && !inStringList(pre[0], RAD_KW[0..]) && !isValidLenPct(vctx, pre[0], false)) return false;
        } else {
            if (pre.len != 0 && pre.len != 2) return false;
            for (t of pre) {
                if (!inStringList(t, RAD_KW[0..]) && !isValidLenPct(vctx, t, false)) return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, fn_name, "polygon")) {
        const parts = splitTopLevelComma(vctx.alloc, body);
        if (parts.len == 0) return false;
        let idx: usize = 0;
        const p0 = splitCssTokens(vctx.alloc, toLowerAlloc(vctx.alloc, parts[0]));
        if (p0.len == 0) return false;
        if (std.mem.eql(u8, p0[0], "nonzero") || std.mem.eql(u8, p0[0], "evenodd") || std.mem.eql(u8, p0[0], "round")) {
            let pi: usize = 0;
            let seen_fr = false;
            let seen_r = false;
            while (pi < p0.len) {
                if (!seen_fr && !seen_r && (std.mem.eql(u8, p0[pi], "nonzero") || std.mem.eql(u8, p0[pi], "evenodd"))) {
                    seen_fr = true;
                    pi += 1;
                } else if (!seen_r && std.mem.eql(u8, p0[pi], "round") && pi + 1 < p0.len && !endsWith(p0[pi + 1], "%") && isValidLenPct(vctx, p0[pi + 1], false)) {
                    seen_r = true;
                    pi += 2;
                } else {
                    return false;
                }
            }
            idx = 1;
        }
        if (idx >= parts.len) return false;
        let k = idx;
        while (k < parts.len) : (k += 1) {
            const pt = splitCssTokens(vctx.alloc, toLowerAlloc(vctx.alloc, parts[k]));
            if (pt.len != 2 || !isValidLenPct(vctx, pt[0], true) || !isValidLenPct(vctx, pt[1], true)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, fn_name, "path")) {
        const parts = splitTopLevelComma(vctx.alloc, body);
        if (parts.len < 1 || parts.len > 2) return false;
        let str_tok = parts[0];
        if (parts.len == 2) {
            if (!eqlIgnoreCase(parts[0], "nonzero") && !eqlIgnoreCase(parts[0], "evenodd")) return false;
            str_tok = parts[1];
        }
        if (!isQuotedString(str_tok)) return false;
        return isValidSvgPathString(str_tok[1 .. str_tok.len - 1]);
    }
    if (std.mem.eql(u8, fn_name, "xywh") || std.mem.eql(u8, fn_name, "rect")) {
        if (splitTopLevelComma(vctx.alloc, body).len > 1) return false;
        const st = splitCssTokens(vctx.alloc, toLowerAlloc(vctx.alloc, body));
        let r_idx: usize? = null;
        let i: usize = 0;
        while (i < st.len) : (i += 1) {
            if (std.mem.eql(u8, st[i], "round")) { r_idx = i; break; }
        }
        const pre = if (ri := r_idx) st[0..ri] else st;
        if (pre.len != 4) return false;
        const is_rect = std.mem.eql(u8, fn_name, "rect");
        let k: usize = 0;
        while (k < 4) : (k += 1) {
            const ok = (is_rect && std.mem.eql(u8, pre[k], "auto")) || isValidLenPct(vctx, pre[k], is_rect || k < 2);
            if (!ok) return false;
        }
        return isValidRoundRadii(vctx, st, r_idx);
    }
    return false;
}

fn isIntrinsicLength(t_raw: []const u8): bool {
    const tl = trimCss(t_raw);
    if (tl.len == 0) return false;
    if (containsStr(tl, "%")) return false;
    if (tl.len >= 2 && tl[0] == '-' && isDigit(tl[1])) return false;
    if (startsWithAnyFuncIgnoreCase(tl, SL_73[0..])) return true;
    if (isZeroLiteral(tl) && !startsWith(tl, "-")) return true;
    const nend = scanNumberPrefix(tl) orelse return false;
    if (nend >= tl.len) return false;
    if (tl[0] == '-') return false;
    const u = tl[nend..];
    const INT_UNITS: [21][]const u8 = ["px", "em", "rem", "vw", "vh", "vmin", "vmax", "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax", "ex", "ch", "pt", "pc", "in", "cm", "mm", "q"];
    return inStringListIgnoreCase(u, INT_UNITS[0..]);
}

fn isValidSingleIntrinsic(toks: []const []const u8): bool {
    if (toks.len == 1) return eqlIgnoreCase(toks[0], "none") || isIntrinsicLength(toks[0]);
    if (toks.len == 2) return eqlIgnoreCase(toks[0], "auto") && (eqlIgnoreCase(toks[1], "none") || isIntrinsicLength(toks[1]));
    return false;
}

fn isValidContainIntrinsicSize(alloc: std.mem.Allocator, str: []const u8): bool {
    const toks = splitCssTokens(alloc, trimCss(str));
    if (toks.len == 0) return false;
    if (toks.len == 1) return isValidSingleIntrinsic(toks);
    if (toks.len == 2) {
        if (eqlIgnoreCase(toks[0], "auto")) return isValidSingleIntrinsic(toks);
        return isValidSingleIntrinsic(toks[0..1]) && isValidSingleIntrinsic(toks[1..2]);
    }
    if (toks.len == 3) {
        if (eqlIgnoreCase(toks[0], "auto") && isValidSingleIntrinsic(toks[0..2]) && isValidSingleIntrinsic(toks[2..3])) return true;
        if (eqlIgnoreCase(toks[1], "auto") && isValidSingleIntrinsic(toks[0..1]) && isValidSingleIntrinsic(toks[1..3])) return true;
        return false;
    }
    if (toks.len == 4) {
        return eqlIgnoreCase(toks[0], "auto") && eqlIgnoreCase(toks[2], "auto") &&
            isValidSingleIntrinsic(toks[0..2]) && isValidSingleIntrinsic(toks[2..4]);
    }
    return false;
}

// =========================================================================
// 6. Grid, Font, ImageSet, Mask & Transform Helpers
// =========================================================================

fn splitGridTokens(alloc: std.mem.Allocator, str: []const u8): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let buf: std.ArrayListUnmanaged(u8) = .empty;
    let pd: i32 = 0;
    let bd: i32 = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < str.len) : (i += 1) {
        const ch = str[i];
        if (q != 0) {
            buf.append(alloc, ch) catch return [];
            if (ch == '\\' && i + 1 < str.len) {
                i += 1;
                buf.append(alloc, str[i]) catch return [];
            } else if (ch == q) {
                q = 0;
                list.append(alloc, buf.toOwnedSlice(alloc) catch return []) catch return [];
            }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            if (buf.items.len > 0) list.append(alloc, buf.toOwnedSlice(alloc) catch return []) catch return [];
            q = ch;
            buf.append(alloc, ch) catch return [];
            continue;
        }
        if (ch == '(') {
            pd += 1;
        } else if (ch == ')' && pd > 0) {
            pd -= 1;
        } else if (ch == '[' && pd == 0) {
            if (buf.items.len > 0) list.append(alloc, buf.toOwnedSlice(alloc) catch return []) catch return [];
            bd += 1;
        } else if (ch == ']' && pd == 0 && bd > 0) {
            bd -= 1;
            buf.append(alloc, ch) catch return [];
            if (bd == 0) {
                list.append(alloc, buf.toOwnedSlice(alloc) catch return []) catch return [];
            }
            continue;
        }
        if (pd == 0 && bd == 0 && isCssWs(ch)) {
            if (buf.items.len > 0) list.append(alloc, buf.toOwnedSlice(alloc) catch return []) catch return [];
        } else {
            buf.append(alloc, ch) catch return [];
        }
    }
    if (buf.items.len > 0) list.append(alloc, buf.toOwnedSlice(alloc) catch return []) catch return [];
    return list.items;
}

fn isGridLineNames(alloc: std.mem.Allocator, t: []const u8): bool {
    if (!startsWith(t, "[") || !endsWith(t, "]")) return false;
    const inner = trimCss(t[1 .. t.len - 1]);
    if (inner.len == 0) return true;
    const names = splitCssTokens(alloc, inner);
    for (n of names) {
        if (std.mem.eql(u8, n, "auto") || std.mem.eql(u8, n, "span")) return false;
        if (!isValidCssIdent(n)) return false;
    }
    return true;
}

fn isGridFr(t: []const u8): bool {
    if (!endsWithIgnoreCase(t, "fr") || t.len <= 2) return false;
    if (t[0] == '-') return false;
    const v = parseFloatSlice(t[0 .. t.len - 2]) orelse return false;
    return v >= 0.0;
}

fn isGridInflex(vctx: CssValCtx, t: []const u8): bool {
    return std.mem.eql(u8, t, "auto") || std.mem.eql(u8, t, "min-content") || std.mem.eql(u8, t, "max-content") || isValidLenPct(vctx, t, false);
}

fn isGridTrackBreadth(vctx: CssValCtx, t: []const u8): bool {
    if (isGridInflex(vctx, t) || isGridFr(t)) return true;
    if (startsWithAnyFuncIgnoreCase(t, SL_115[0..]) && containsIgnoreCase(t, "fr")) {
        return isValidCalcSyntax(vctx, t);
    }
    return false;
}

fn isGridTrackSize(vctx: CssValCtx, t: []const u8): bool {
    if (isGridTrackBreadth(vctx, t)) return true;
    if (startsWithIgnoreCase(t, "fit-content(") && endsWith(t, ")")) {
        return isValidLenPct(vctx, trimCss(t[12 .. t.len - 1]), false);
    }
    if (startsWithIgnoreCase(t, "minmax(") && endsWith(t, ")")) {
        const parts = splitTopLevelComma(vctx.alloc, trimCss(t[7 .. t.len - 1]));
        return parts.len == 2 && isGridInflex(vctx, parts[0]) && isGridTrackBreadth(vctx, parts[1]);
    }
    return false;
}

fn isGridFixedSize(vctx: CssValCtx, t: []const u8): bool {
    if (isValidLenPct(vctx, t, false)) return true;
    if (startsWithIgnoreCase(t, "minmax(") && endsWith(t, ")")) {
        const parts = splitTopLevelComma(vctx.alloc, trimCss(t[7 .. t.len - 1]));
        if (parts.len != 2) return false;
        return (isValidLenPct(vctx, parts[0], false) && isGridTrackBreadth(vctx, parts[1])) ||
            (isGridInflex(vctx, parts[0]) && isValidLenPct(vctx, parts[1], false));
    }
    return false;
}

fn isValidGridTemplateTracks(vctx: CssValCtx, v_lower: []const u8): bool {
    const toks = splitGridTokens(vctx.alloc, v_lower);
    if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
    if (toks.len == 0) return false;
    if (std.mem.eql(u8, toks[0], "subgrid")) {
        let i: usize = 1;
        while (i < toks.len) : (i += 1) {
            const t = toks[i];
            if (isGridLineNames(vctx.alloc, t)) continue;
            if (startsWithIgnoreCase(t, "repeat(") && endsWith(t, ")")) {
                const inner = t[7 .. t.len - 1];
                const comma = std.mem.indexOfScalar(u8, inner, ',') orelse return false;
                const cnt = trimCss(inner[0..comma]);
                const body = trimCss(inner[comma + 1 ..]);
                if (!std.mem.eql(u8, cnt, "auto-fill") && !isPositiveInt(cnt)) return false;
                const sub = splitGridTokens(vctx.alloc, body);
                if (sub.len == 0) return false;
                for (st of sub) {
                    if (!isGridLineNames(vctx.alloc, st)) return false;
                }
                continue;
            }
            return false;
        }
        return true;
    }

    let track_count: usize = 0;
    let auto_rep_count: usize = 0;
    let has_non_fixed = false;
    let prev_was_line = false;
    for (t of toks) {
        if (isGridLineNames(vctx.alloc, t)) {
            if (prev_was_line) return false;
            prev_was_line = true;
            continue;
        }
        prev_was_line = false;
        if (startsWithIgnoreCase(t, "repeat(") && endsWith(t, ")")) {
            const inner = t[7 .. t.len - 1];
            const comma = std.mem.indexOfScalar(u8, inner, ',') orelse return false;
            const cnt = trimCss(inner[0..comma]);
            const rep_body = splitGridTokens(vctx.alloc, trimCss(inner[comma + 1 ..]));
            if (rep_body.len == 0) return false;
            const is_auto = std.mem.eql(u8, cnt, "auto-fill") || std.mem.eql(u8, cnt, "auto-fit");
            if (!is_auto && !isPositiveInt(cnt) &&
                !(startsWithAnyFuncIgnoreCase(cnt, SL_74[0..]) && isValidCalcSyntax(vctx, cnt))) {
                return false;
            }
            if (is_auto) {
                auto_rep_count += 1;
                if (auto_rep_count > 1) return false;
            }
            let rep_tracks: usize = 0;
            let rep_prev_line = false;
            for (rt of rep_body) {
                if (isGridLineNames(vctx.alloc, rt)) {
                    if (rep_prev_line) return false;
                    rep_prev_line = true;
                    continue;
                }
                rep_prev_line = false;
                if (!isGridTrackSize(vctx, rt)) return false;
                if (!is_auto && !isGridFixedSize(vctx, rt)) has_non_fixed = true;
                rep_tracks += 1;
            }
            if (rep_tracks == 0) return false;
            track_count += rep_tracks;
            continue;
        }
        if (startsWithIgnoreCase(t, "var(") || startsWithIgnoreCase(t, "env(")) {
            track_count += 1;
            continue;
        }
        if (!isGridTrackSize(vctx, t)) return false;
        if (!isGridFixedSize(vctx, t)) has_non_fixed = true;
        track_count += 1;
    }
    if (track_count == 0) return false;
    if (auto_rep_count > 0 && has_non_fixed) return false;
    return true;
}

fn isValidGridAutoTracks(vctx: CssValCtx, trimmed: []const u8): bool {
    const toks = splitCssTokens(vctx.alloc, trimmed);
    if (toks.len == 0) return false;
    for (t of toks) {
        const tl = toLowerAlloc(vctx.alloc, t);
        if (isGridTrackBreadth(vctx, tl)) continue;
        if (startsWith(tl, "minmax(") && endsWith(tl, ")")) {
            const args = splitTopLevelComma(vctx.alloc, tl[7 .. tl.len - 1]);
            if (args.len != 2) return false;
            const a0 = splitCssTokens(vctx.alloc, args[0]);
            const a1 = splitCssTokens(vctx.alloc, args[1]);
            if (a0.len != 1 || a1.len != 1 || !isGridInflex(vctx, a0[0]) || !isGridTrackBreadth(vctx, a1[0])) return false;
            continue;
        }
        if (startsWith(tl, "fit-content(") && endsWith(tl, ")")) {
            const a = splitCssTokens(vctx.alloc, tl[12 .. tl.len - 1]);
            if (a.len != 1 || !isValidLenPct(vctx, a[0], false)) return false;
            continue;
        }
        return false;
    }
    return true;
}

fn splitTopLevelSlashGrid(alloc: std.mem.Allocator, s: []const u8): ([][]const u8)? {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let start: usize = 0;
    let pd: i32 = 0;
    let bd: i32 = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (q != 0) {
            if (ch == '\\' && i + 1 < s.len) { i += 1; continue; }
            if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { q = ch; continue; }
        if (ch == '(') pd += 1
        else if (ch == ')' && pd > 0) pd -= 1
        else if (ch == '[' && pd == 0) bd += 1
        else if (ch == ']' && pd == 0 && bd > 0) bd -= 1;
        if (pd == 0 && bd == 0 && ch == '/') {
            list.append(alloc, trimCss(s[start..i])) catch return null;
            start = i + 1;
        }
    }
    if (q != 0 || pd != 0 || bd != 0) return null;
    list.append(alloc, trimCss(s[start..])) catch return null;
    return list.items;
}

fn isValidGridTemplateShorthand(vctx: CssValCtx, trimmed: []const u8): bool {
    const low = toLowerAlloc(vctx.alloc, trimmed);
    if (containsFuncIgnoreCase(low, "var")) return true;
    if (std.mem.eql(u8, low, "none")) return true;
    const slash_parts = splitTopLevelSlashGrid(vctx.alloc, trimmed) orelse return false;
    if (slash_parts.len > 2) return false;
    const has_quotes = std.mem.indexOfAny(u8, slash_parts[0], "\"'") != null;
    if (!has_quotes) {
        if (slash_parts.len != 2 || slash_parts[0].len == 0 || slash_parts[1].len == 0) return false;
        return isValidGridTemplateTracks(vctx, toLowerAlloc(vctx.alloc, slash_parts[0])) &&
            isValidGridTemplateTracks(vctx, toLowerAlloc(vctx.alloc, slash_parts[1]));
    }
    if (slash_parts.len == 2) {
        const col_str = slash_parts[1];
        if (col_str.len == 0 || eqlIgnoreCase(col_str, "none") || containsFuncIgnoreCase(col_str, "repeat")) return false;
        if (!isValidGridTemplateTracks(vctx, toLowerAlloc(vctx.alloc, col_str))) return false;
    }
    const toks = splitGridTokens(vctx.alloc, slash_parts[0]);
    if (toks.len == 0) return false;
    let ti: usize = 0;
    let area_cnt: usize = 0;
    while (ti < toks.len) {
        if (ti < toks.len && startsWith(toks[ti], "[") && endsWith(toks[ti], "]")) {
            if (!isGridLineNames(vctx.alloc, toLowerAlloc(vctx.alloc, toks[ti]))) return false;
            ti += 1;
        }
        if (ti >= toks.len || !isQuotedString(toks[ti])) return false;
        const inner_area = trimCss(toks[ti][1 .. toks[ti].len - 1]);
        if (inner_area.len == 0) return false;
        area_cnt += 1;
        ti += 1;
        if (ti < toks.len && !(startsWith(toks[ti], "[") && endsWith(toks[ti], "]")) && !isQuotedString(toks[ti])) {
            const cand = toks[ti];
            ti += 1;
            if (eqlIgnoreCase(cand, "none") || startsWithIgnoreCase(cand, "repeat(")) return false;
            if (!isValidGridTemplateTracks(vctx, toLowerAlloc(vctx.alloc, cand))) return false;
        }
        if (ti < toks.len && startsWith(toks[ti], "[") && endsWith(toks[ti], "]")) {
            if (!isGridLineNames(vctx.alloc, toLowerAlloc(vctx.alloc, toks[ti]))) return false;
            ti += 1;
        }
    }
    return area_cnt > 0;
}

fn isValidGridShorthand(vctx: CssValCtx, trimmed: []const u8): bool {
    const low = toLowerAlloc(vctx.alloc, trimmed);
    if (containsFuncIgnoreCase(low, "var")) return true;
    if (containsWordIgnoreCase(low, "auto-flow")) {
        const slash_parts = splitTopLevelSlashGrid(vctx.alloc, trimmed) orelse return false;
        if (slash_parts.len != 2 || slash_parts[0].len == 0 || slash_parts[1].len == 0) return false;
        const left_af = containsWordIgnoreCase(slash_parts[0], "auto-flow");
        const right_af = containsWordIgnoreCase(slash_parts[1], "auto-flow");
        if (left_af && right_af) return false;
        const af_side = if (left_af) slash_parts[0] else slash_parts[1];
        const track_side = if (left_af) slash_parts[1] else slash_parts[0];
        const toks = splitCssTokens(vctx.alloc, af_side);
        let has_af = false;
        let has_dense = false;
        let idx: usize = 0;
        while (idx < toks.len && idx < 2) {
            if (eqlIgnoreCase(toks[idx], "auto-flow") && !has_af) { has_af = true; idx += 1; continue; }
            if (eqlIgnoreCase(toks[idx], "dense") && !has_dense) { has_dense = true; idx += 1; continue; }
            break;
        }
        if (!has_af) return false;
        if (idx < toks.len) {
            const rest = joinTokens(vctx.alloc, toks[idx..], " ");
            if (!isValidGridAutoTracks(vctx, rest)) return false;
        }
        return isValidGridTemplateTracks(vctx, toLowerAlloc(vctx.alloc, track_side));
    }
    return isValidGridTemplateShorthand(vctx, trimmed);
}

fn isValidGridLanesShorthand(vctx: CssValCtx, trimmed: []const u8): bool {
    const low = toLowerAlloc(vctx.alloc, trimmed);
    if (containsFuncIgnoreCase(low, "var")) return true;
    if (std.mem.eql(u8, low, "none")) return true;
    // Reject top-level commas
    let pdepth: usize = 0;
    let in_q: u8 = 0;
    for (ch of trimmed) {
        if (in_q != 0) {
            if (ch == in_q) in_q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(' || ch == '[') pdepth += 1
        else if ((ch == ')' || ch == ']') && pdepth > 0) pdepth -= 1
        else if (ch == ',' && pdepth == 0) return false;
    }
    const toks = splitGridTokens(vctx.alloc, trimmed);
    if (toks.len == 0) return false;
    let has_area = false;
    let has_normal = false;
    let has_axis = false;
    let has_fill_rev = false;
    let has_track_rev = false;
    let dir_done = false;
    let in_dir = false;
    let track_toks: std.ArrayListUnmanaged([]const u8) = .empty;
    for (tk of toks) {
        const tl = toLowerAlloc(vctx.alloc, tk);
        if (isQuotedString(tk)) {
            if (has_area) return false;
            const inner_area = trimCss(tk[1 .. tk.len - 1]);
            if (inner_area.len == 0) return false;
            has_area = true;
            if (in_dir) { dir_done = true; in_dir = false; }
        } else if (std.mem.eql(u8, tl, "normal")) {
            if (has_normal || has_axis || has_fill_rev || has_track_rev || dir_done) return false;
            has_normal = true;
            dir_done = true;
        } else if (std.mem.eql(u8, tl, "row") || std.mem.eql(u8, tl, "column")) {
            if (has_normal || has_axis || dir_done) return false;
            has_axis = true;
            in_dir = true;
        } else if (std.mem.eql(u8, tl, "fill-reverse")) {
            if (has_normal || !has_axis || has_fill_rev || dir_done) return false;
            has_fill_rev = true;
            in_dir = true;
        } else if (std.mem.eql(u8, tl, "track-reverse")) {
            if (has_normal || !has_axis || has_track_rev || dir_done) return false;
            has_track_rev = true;
            in_dir = true;
        } else {
            if (in_dir) { dir_done = true; in_dir = false; }
            track_toks.append(vctx.alloc, tk) catch return false;
        }
    }
    if (track_toks.items.len > 0) {
        const tracks_str = joinTokens(vctx.alloc, track_toks.items, " ");
        if (!isValidGridTemplateTracks(vctx, toLowerAlloc(vctx.alloc, tracks_str))) return false;
    }
    return has_area || has_normal || has_axis || track_toks.items.len > 0;
}

fn isValidGridTemplateAreasRows(alloc: std.mem.Allocator, str: []const u8): bool {
    const s = trimCss(str);
    if (s.len == 0) return false;
    if (eqlIgnoreCase(s, "none")) return true;
    let str_toks: std.ArrayListUnmanaged([]const u8) = .empty;
    let idx: usize = 0;
    while (idx < s.len) {
        while (idx < s.len && isCssWs(s[idx])) : (idx += 1) {}
        if (idx >= s.len) break;
        const q = s[idx];
        if (q != '"' && q != '\'') return false;
        idx += 1;
        let buf: std.ArrayListUnmanaged(u8) = .empty;
        let closed = false;
        while (idx < s.len) {
            const ch = s[idx];
            idx += 1;
            if (ch == '\\' && idx < s.len) {
                buf.append(alloc, s[idx]) catch return false;
                idx += 1;
                continue;
            }
            if (ch == q) { closed = true; break; }
            buf.append(alloc, ch) catch return false;
        }
        if (!closed) return false;
        str_toks.append(alloc, buf.items) catch return false;
    }
    if (str_toks.items.len == 0) return false;

    
    let rows: std.ArrayListUnmanaged([][]const u8) = .empty;
    let cols: usize? = null;
    let map = std.StringHashMap(AreaInfo).init(alloc);

    let r: usize = 0;
    while (r < str_toks.items.len) : (r += 1) {
        const inner = str_toks.items[r];
        let cells: std.ArrayListUnmanaged([]const u8) = .empty;
        let ci: usize = 0;
        while (ci < inner.len) {
            while (ci < inner.len && isCssWs(inner[ci])) : (ci += 1) {}
            if (ci >= inner.len) break;
            if (inner[ci] == '.') {
                while (ci < inner.len && inner[ci] == '.') : (ci += 1) {}
                cells.append(alloc, ".") catch return false;
            } else if (isIdentChar(inner[ci]) || inner[ci] >= 0x80) {
                const start = ci;
                while (ci < inner.len && (isIdentChar(inner[ci]) || inner[ci] >= 0x80)) : (ci += 1) {}
                cells.append(alloc, inner[start..ci]) catch return false;
            } else {
                return false;
            }
        }
        if (cells.items.len == 0) return false;
        if (c_exp := cols) {
            if (cells.items.len != c_exp) return false;
        } else {
            cols = cells.items.len;
        }
        let c: usize = 0;
        while (c < cells.items.len) : (c += 1) {
            const cell = cells.items[c];
            if (std.mem.eql(u8, cell, ".")) continue;
            if (info_ptr := map.getPtr(cell)) {
                if (r < info_ptr.min_r) info_ptr.min_r = r;
                if (r > info_ptr.max_r) info_ptr.max_r = r;
                if (c < info_ptr.min_c) info_ptr.min_c = c;
                if (c > info_ptr.max_c) info_ptr.max_c = c;
                info_ptr.count += 1;
            } else {
                map.put(cell, AreaInfo{ min_r: r, max_r: r, min_c: c, max_c: c, count: 1 }) catch return false;
            }
        }
        rows.append(alloc, cells.items) catch return false;
    }

    let it = map.iterator();
    while (entry := it.next()) {
        const name = entry.key_ptr.*;
        const info = entry.value_ptr.*;
        if ((info.max_r - info.min_r + 1) * (info.max_c - info.min_c + 1) != info.count) return false;
        let rr = info.min_r;
        while (rr <= info.max_r) : (rr += 1) {
            let cc = info.min_c;
            while (cc <= info.max_c) : (cc += 1) {
                if (!std.mem.eql(u8, rows.items[rr][cc], name)) return false;
            }
        }
    }
    return true;
}

fn isGridLineIdent(t: []const u8): bool {
    if (containsStr(t, ",")) return false;
    if (inStringListIgnoreCase(t, SL_75[0..])) return false;
    if (scanNumberPrefix(t) != null) return false;
    if (containsStr(t, "(")) return false;
    return isValidCssIdent(t);
}

fn isGridLineInt(t: []const u8, positive_only: bool): bool {
    if (isSignedInt(t)) {
        const n = std.fmt.parseInt(i64, t, 10) catch return false;
        if (n == 0) return false;
        if (positive_only && n <= 0) return false;
        return true;
    }
    return startsWithAnyFuncIgnoreCase(t, SL_76[0..]) && endsWith(t, ")");
}

fn isValidGridLine(alloc: std.mem.Allocator, raw: []const u8): bool {
    const s = trimCss(raw);
    if (s.len == 0 || std.mem.indexOfAny(u8, s, "\"'/") != null) return false;
    const toks = splitCssTokens(alloc, s);
    if (toks.len == 0 || toks.len > 3) return false;
    if (toks.len == 1 && eqlIgnoreCase(toks[0], "auto")) return true;



    let span_idx: usize? = null;
    let i: usize = 0;
    while (i < toks.len) : (i += 1) {
        if (eqlIgnoreCase(toks[i], "span")) {
            if (span_idx != null) return false;
            span_idx = i;
        }
    }
    if (si := span_idx) {
        if (si != 0 && si != toks.len - 1) return false;
        let rest_cnt: usize = 0;
        let has_int = false;
        let has_ident = false;
        let k: usize = 0;
        while (k < toks.len) : (k += 1) {
            if (k == si) continue;
            rest_cnt += 1;
            if (isGridLineInt(toks[k], true) && !has_int) has_int = true
            else if (isGridLineIdent(toks[k]) && !has_ident) has_ident = true
            else return false;
        }
        return rest_cnt > 0 && rest_cnt <= 2;
    }
    if (toks.len == 1) return isGridLineInt(toks[0], false) || isGridLineIdent(toks[0]);
    if (toks.len == 2) {
        let has_int = false;
        let has_ident = false;
        for (t of toks) {
            if (isGridLineInt(t, false) && !has_int) has_int = true
            else if (isGridLineIdent(t) && !has_ident) has_ident = true
            else return false;
        }
        return has_int && has_ident;
    }
    return false;
}

fn isValidFontWeightSimple(vctx: CssValCtx, t: []const u8): bool {
    if (inStringListIgnoreCase(t, SL_77[0..])) return true;
    if (startsWithAnyFuncIgnoreCase(t, SL_78[0..])) {
        if (!isValidCalcSyntax(vctx, t)) return false;
        if (startsWithAnyFuncIgnoreCase(t, SL_78[0..4]) && !containsFuncIgnoreCase(t, "var") && !containsFuncIgnoreCase(t, "env")) {
            const mr = checkMathExprDim(vctx.alloc, t);
            if (!mr.ok || mr.dim != .number) return false;
        }
        return true;
    }
    const v = parseFloatSlice(t) orelse return false;
    return v >= 1.0 && v <= 1000.0;
}

fn isValidFontFamilyList(vctx: CssValCtx, raw: []const u8): bool {
    const GENERIC_FAMILIES: [18][]const u8 = ["serif", "sans-serif", "cursive", "fantasy", "monospace", "system-ui", "ui-serif", "ui-sans-serif", "ui-monospace", "ui-rounded", "emoji", "math", "fangsong", "-webkit-body", "-webkit-standard", "-webkit-serif", "-webkit-sans-serif", "-webkit-monospace"];
    const items = splitTopLevelComma(vctx.alloc, raw);
    if (items.len == 0) return false;
    for (it of items) {
        if (it.len == 0) return false;
        if (isQuotedString(it)) continue;
        const toks = splitCssTokens(vctx.alloc, it);
        if (toks.len == 0) return false;
        for (tk of toks) {
            if (startsWith(tk, "\"") || startsWith(tk, "'")) return false;
            if (!isValidCssIdent(tk)) return false;
            if (toks.len == 1 && (eqlIgnoreCase(tk, "inherit") || eqlIgnoreCase(tk, "initial") || eqlIgnoreCase(tk, "unset") || eqlIgnoreCase(tk, "revert") || eqlIgnoreCase(tk, "default"))) {
                return false;
            }
            if (toks.len > 1 && inStringListIgnoreCase(tk, GENERIC_FAMILIES[0..])) {
                return false;
            }
        }
    }
    return true;
}

fn isValidFontShorthand(vctx: CssValCtx, trimmed: []const u8): bool {
    const low = toLowerAlloc(vctx.alloc, trimmed);
    if (containsFuncIgnoreCase(low, "var")) return true;
    const SYS_FONTS: [6][]const u8 = ["caption", "icon", "menu", "message-box", "small-caption", "status-bar"];
    if (inStringList(low, SYS_FONTS[0..])) return true;

    let toks: std.ArrayListUnmanaged([]const u8) = .empty;
    let buf: std.ArrayListUnmanaged(u8) = .empty;
    let d: i32 = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        const ch = trimmed[i];
        if (q != 0) {
            buf.append(vctx.alloc, ch) catch return false;
            if (ch == '\\' && i + 1 < trimmed.len) {
                i += 1;
                buf.append(vctx.alloc, trimmed[i]) catch return false;
            } else if (ch == q) {
                q = 0;
            }
            continue;
        }
        if (ch == '"' || ch == '\'') { q = ch; buf.append(vctx.alloc, ch) catch return false; continue; }
        if (ch == '\\' && i + 1 < trimmed.len) {
            buf.append(vctx.alloc, ch) catch return false;
            if (isHexDigit(trimmed[i + 1])) {
                let hex_count: usize = 0;
                while (i + 1 < trimmed.len && hex_count < 6 && isHexDigit(trimmed[i + 1])) {
                    i += 1;
                    buf.append(vctx.alloc, trimmed[i]) catch return false;
                    hex_count += 1;
                }
                if (i + 1 < trimmed.len && isCssWs(trimmed[i + 1])) {
                    i += 1;
                    buf.append(vctx.alloc, trimmed[i]) catch return false;
                }
            } else {
                i += 1;
                buf.append(vctx.alloc, trimmed[i]) catch return false;
            }
            continue;
        }
        if (ch == '(') { d += 1; buf.append(vctx.alloc, ch) catch return false; continue; }
        if (ch == ')' && d > 0) { d -= 1; buf.append(vctx.alloc, ch) catch return false; continue; }
        if (d == 0 && isCssWs(ch)) {
            if (buf.items.len > 0) toks.append(vctx.alloc, buf.toOwnedSlice(vctx.alloc) catch return false) catch return false;
            continue;
        }
        if (d == 0 && ch == '/') {
            if (buf.items.len > 0) toks.append(vctx.alloc, buf.toOwnedSlice(vctx.alloc) catch return false) catch return false;
            toks.append(vctx.alloc, "/") catch return false;
            continue;
        }
        buf.append(vctx.alloc, ch) catch return false;
    }
    if (buf.items.len > 0) toks.append(vctx.alloc, buf.toOwnedSlice(vctx.alloc) catch return false) catch return false;
    if (q != 0 || d != 0 || toks.items.len < 2) return false;

    const STRETCH_KW: [8][]const u8 = ["ultra-condensed", "extra-condensed", "condensed", "semi-condensed", "semi-expanded", "expanded", "extra-expanded", "ultra-expanded"];
    const SIZE_KW: [11][]const u8 = ["xx-small", "x-small", "small", "medium", "large", "x-large", "xx-large", "xxx-large", "smaller", "larger", "math"];

    let idx: usize = 0;
    let has_style = false;
    let has_variant = false;
    let has_weight = false;
    let has_stretch = false;
    let normal_cnt: usize = 0;
    while (idx < toks.items.len) {
        const t = toks.items[idx];
        const tl = toLowerAlloc(vctx.alloc, t);
        if (std.mem.eql(u8, tl, "normal")) {
            normal_cnt += 1;
            const total = (@as(usize, @intFromBool(has_style)) + @intFromBool(has_variant) + @intFromBool(has_weight) + @intFromBool(has_stretch) + normal_cnt);
            if (total > 4) return false;
            idx += 1;
            continue;
        }
        if (std.mem.eql(u8, tl, "italic") || std.mem.eql(u8, tl, "oblique")) {
            if (has_style) return false;
            has_style = true;
            idx += 1;
            if (std.mem.eql(u8, tl, "oblique") && idx < toks.items.len) {
                const nt = toks.items[idx];
                if (startsWithAnyFuncIgnoreCase(nt, SL_122[0..])) {
                    if (containsIgnoreCase(nt, "deg") || containsIgnoreCase(nt, "rad") || containsIgnoreCase(nt, "grad") || containsIgnoreCase(nt, "turn")) {
                        if (!isValidCalcSyntax(vctx, nt)) return false;
                        idx += 1;
                    }
                } else if (nend := scanNumberPrefix(nt)) {
                    if (nend < nt.len && inStringListIgnoreCase(nt[nend..], VALID_ANG_UNITS[0..])) {
                        const av = parseFloatSlice(nt[0..nend]) orelse return false;
                        const au = toLowerAlloc(vctx.alloc, nt[nend..]);
                        const deg = if (std.mem.eql(u8, au, "deg")) av else if (std.mem.eql(u8, au, "turn")) av * 360.0 else if (std.mem.eql(u8, au, "grad")) av * 0.9 else av * 180.0 / std.math.pi;
                        if (deg < -90.0 || deg > 90.0) return false;
                        idx += 1;
                    }
                }
            }
            continue;
        }
        if (std.mem.eql(u8, tl, "small-caps")) {
            if (has_variant) return false;
            has_variant = true;
            idx += 1;
            continue;
        }
        if (std.mem.eql(u8, tl, "bold") || std.mem.eql(u8, tl, "bolder") || std.mem.eql(u8, tl, "lighter") ||
            (isPlainNumber(tl) && isValidFontWeightSimple(vctx, tl)) ||
            (startsWithAnyFuncIgnoreCase(tl, SL_79[0..]) && isValidFontWeightSimple(vctx, t))) {
            if (has_weight) return false;
            has_weight = true;
            idx += 1;
            continue;
        }
        if (inStringList(tl, STRETCH_KW[0..])) {
            if (has_stretch) return false;
            has_stretch = true;
            idx += 1;
            continue;
        }
        break;
    }
    const total = (@as(usize, @intFromBool(has_style)) + @intFromBool(has_variant) + @intFromBool(has_weight) + @intFromBool(has_stretch) + normal_cnt);
    if (total > 4 || idx >= toks.items.len) return false;
    const sz_tok = toks.items[idx];
    if (!inStringListIgnoreCase(sz_tok, SIZE_KW[0..]) && !isValidLenPct(vctx, sz_tok, false)) return false;
    idx += 1;
    if (idx < toks.items.len && std.mem.eql(u8, toks.items[idx], "/")) {
        idx += 1;
        if (idx >= toks.items.len) return false;
        const lh = toks.items[idx];
        if (!eqlIgnoreCase(lh, "normal") && !isNonNegNumber(lh) && !isValidLenPct(vctx, lh, false)) return false;
        idx += 1;
    }
    if (idx >= toks.items.len) return false;
    let j = idx;
    while (j < toks.items.len) : (j += 1) {
        if (std.mem.eql(u8, toks.items[j], "/")) return false;
    }
    const fam_str = joinTokens(vctx.alloc, toks.items[idx..], " ");
    return isValidFontFamilyList(vctx, fam_str);
}

fn isValidImageSet(vctx: CssValCtx, raw: []const u8): bool {
    const t = trimCss(raw);
    let body_start: usize = 0;
    if (startsWithIgnoreCase(t, "image-set(")) body_start = 10
    else if (startsWithIgnoreCase(t, "-webkit-image-set(")) body_start = 18
    else return false;
    if (!endsWith(t, ")")) return false;
    const inner = trimCss(t[body_start .. t.len - 1]);
    if (inner.len == 0) return false;
    const items = splitTopLevelComma(vctx.alloc, inner);
    if (items.len == 0) return false;
    for (it of items) {
        if (it.len == 0) return false;
        const toks = splitCssTokens(vctx.alloc, it);
        if (toks.len < 1 || toks.len > 3) return false;
        const img_tk = toks[0];
        if (isQuotedString(img_tk)) {
            // ok
        } else if (startsWithIgnoreCase(img_tk, "url(") && endsWith(img_tk, ")")) {
            // ok
        } else if (startsWithAnyFuncIgnoreCase(img_tk, SL_81[0..])) {
            // ok
        } else if (startsWithIgnoreCase(img_tk, "image(") && endsWith(img_tk, ")")) {
            const im_body = trimCss(img_tk[6 .. img_tk.len - 1]);
            if (im_body.len == 0 || !isValidColor(vctx, im_body)) return false;
        } else {
            return false;
        }
        let has_res = false;
        let has_type = false;
        let ti: usize = 1;
        while (ti < toks.len) : (ti += 1) {
            const tk = toks[ti];
            if (startsWithAnyFuncIgnoreCase(tk, SL_82[0..])) {
                if (has_res || !isValidCalcSyntax(vctx, tk)) return false;
                has_res = true;
            } else if (startsWithIgnoreCase(tk, "type(") && endsWith(tk, ")")) {
                if (has_type) return false;
                const tb = trimCss(tk[5 .. tk.len - 1]);
                if (!isQuotedString(tb)) return false;
                has_type = true;
            } else {
                const nend = scanNumberPrefix(tk) orelse return false;
                if (tk[0] == '-' || nend >= tk.len) return false;
                if (!inStringListIgnoreCase(tk[nend..], VALID_RES_UNITS[0..])) return false;
                if (has_res) return false;
                has_res = true;
            }
        }
    }
    return true;
}

fn isValidPositionTryFallbacks(alloc: std.mem.Allocator, val: []const u8): bool {
    const s = trimCss(val);
    if (s.len == 0) return false;
    if (eqlIgnoreCase(s, "none")) return true;
    const items = splitTopLevelComma(alloc, s);
    if (items.len == 0) return false;
    const TACTICS: [5][]const u8 = ["flip-block", "flip-inline", "flip-start", "flip-x", "flip-y"];
    const AREA_H: [12][]const u8 = ["left", "right", "x-start", "x-end", "x-self-start", "x-self-end", "span-left", "span-right", "span-x-start", "span-x-end", "span-x-self-start", "span-x-self-end"];
    const AREA_V: [12][]const u8 = ["top", "bottom", "y-start", "y-end", "y-self-start", "y-self-end", "span-top", "span-bottom", "span-y-start", "span-y-end", "span-y-self-start", "span-y-self-end"];
    const AREA_BOTH: [10][]const u8 = ["center", "start", "end", "self-start", "self-end", "span-start", "span-end", "span-self-start", "span-self-end", "span-all"];


    for (item of items) {
        const toks = splitCssTokens(alloc, item);
        if (toks.len == 0) return false;
        const t0l = toLowerAlloc(alloc, toks[0]);
        if ((inStringList(t0l, AREA_H[0..]) || inStringList(t0l, AREA_V[0..]) || inStringList(t0l, AREA_BOTH[0..]))) {
            if (toks.len == 1) continue;
            if (toks.len == 2) {
                const t1l = toLowerAlloc(alloc, toks[1]);
                if (!(inStringList(t1l, AREA_H[0..]) || inStringList(t1l, AREA_V[0..]) || inStringList(t1l, AREA_BOTH[0..]))) return false;
                if ((inStringList(t0l, AREA_H[0..]) && inStringList(t1l, AREA_H[0..])) ||
                    (inStringList(t0l, AREA_V[0..]) && inStringList(t1l, AREA_V[0..]))) return false;
                continue;
            }
            return false;
        }
        let has_dashed = false;
        let seen_t: std.ArrayListUnmanaged([]const u8) = .empty;
        let j: usize = 0;
        while (j < toks.len) : (j += 1) {
            const tk = toks[j];
            const tkl = toLowerAlloc(alloc, tk);
            if (isValidDashedIdent(tk)) {
                if (has_dashed || (j > 0 && j < toks.len - 1)) return false;
                has_dashed = true;
            } else if (inStringList(tkl, TACTICS[0..])) {
                if (inStringList(tkl, seen_t.items)) return false;
                seen_t.append(alloc, tkl) catch return false;
            } else {
                return false;
            }
        }
        if (!has_dashed && seen_t.items.len == 0) return false;
    }
    return true;
}

fn isValidSymbolsFn(alloc: std.mem.Allocator, tok: []const u8): bool {
    if (!startsWithIgnoreCase(tok, "symbols(") || !endsWith(tok, ")")) return false;
    const args = splitCssTokens(alloc, trimCss(tok[8 .. tok.len - 1]));
    if (args.len == 0) return false;
    const TYPES: [5][]const u8 = ["cyclic", "numeric", "alphabetic", "symbolic", "fixed"];
    let sym_type: []const u8 = "";
    let idx: usize = 0;
    const first_low = toLowerAlloc(alloc, args[0]);
    if (inStringList(first_low, TYPES[0..])) {
        sym_type = first_low;
        idx = 1;
    }
    const count = args.len - idx;
    const min_cnt: usize = if (std.mem.eql(u8, sym_type, "numeric") || std.mem.eql(u8, sym_type, "alphabetic")) 2 else 1;
    if (count < min_cnt) return false;
    let i = idx;
    while (i < args.len) : (i += 1) {
        if (!isQuotedString(args[i])) return false;
    }
    return true;
}

fn isStrictlyNegativeToken(tok: []const u8): bool {
    if (tok.len < 2 || tok[0] != '-') return false;
    let i: usize = 1;
    while (i < tok.len) : (i += 1) {
        const ch = tok[i];
        if (ch == '0' || ch == '.') continue;
        if (ch >= '1' && ch <= '9') return true;
        return false;
    }
    return false;
}

fn isValidRadialGradientNoNegSize(s: []const u8): bool {
    const lparen: usize = if (startsWithIgnoreCase(s, "repeating-radial-gradient(")) 25 else 15;
    let inner = s[lparen + 1 .. s.len];
    if (inner.len > 0 && inner[inner.len - 1] == ')') {
        inner = inner[0 .. inner.len - 1];
    }
    let depth: i32 = 0;
    let comma_idx: usize = inner.len;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        const ch = inner[i];
        if (ch == '(') depth += 1
        else if (ch == ')' && depth > 0) depth -= 1
        else if (ch == ',' && depth == 0) {
            comma_idx = i;
            break;
        }
    }
    const prelude = trimCss(inner[0..comma_idx]);
    if (prelude.len == 0) return false;

    let pos: usize = 0;
    let tok_idx: usize = 0;
    while (pos < prelude.len) {
        while (pos < prelude.len && (prelude[pos] == ' ' || prelude[pos] == '\t' || prelude[pos] == '\n' || prelude[pos] == '\r')) : (pos += 1) {}
        if (pos >= prelude.len) break;
        const start = pos;
        let tdepth: i32 = 0;
        while (pos < prelude.len) : (pos += 1) {
            const ch = prelude[pos];
            if (ch == '(') tdepth += 1
            else if (ch == ')' && tdepth > 0) tdepth -= 1
            else if (tdepth == 0 && (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r')) break;
        }
        const tok = prelude[start..pos];
        if (eqlIgnoreCase(tok, "at")) break;
        if (tok_idx == 0) {
            const is_shape_or_size = eqlIgnoreCase(tok, "circle") ||
                eqlIgnoreCase(tok, "ellipse") ||
                eqlIgnoreCase(tok, "closest-side") ||
                eqlIgnoreCase(tok, "farthest-side") ||
                eqlIgnoreCase(tok, "closest-corner") ||
                eqlIgnoreCase(tok, "farthest-corner") ||
                (tok.len > 0 && (tok[0] == '-' || tok[0] == '+' || tok[0] == '.' || (tok[0] >= '0' && tok[0] <= '9')));
            if (!is_shape_or_size) break;
        }
        if (isStrictlyNegativeToken(tok)) return false;
        tok_idx += 1;
    }
    return true;
}

fn isGradNonPolarColorSpace(s: []const u8): bool {
    return eqlIgnoreCase(s, "lab") || eqlIgnoreCase(s, "oklab") ||
        eqlIgnoreCase(s, "srgb") || eqlIgnoreCase(s, "srgb-linear") ||
        eqlIgnoreCase(s, "display-p3") || eqlIgnoreCase(s, "a98-rgb") ||
        eqlIgnoreCase(s, "prophoto-rgb") || eqlIgnoreCase(s, "rec2020") ||
        eqlIgnoreCase(s, "xyz") || eqlIgnoreCase(s, "xyz-d50") || eqlIgnoreCase(s, "xyz-d65");
}

fn isGradPolarColorSpace(s: []const u8): bool {
    return eqlIgnoreCase(s, "hsl") || eqlIgnoreCase(s, "hwb") ||
        eqlIgnoreCase(s, "lch") || eqlIgnoreCase(s, "oklch");
}

fn isGradHueMethod(s: []const u8): bool {
    return eqlIgnoreCase(s, "shorter") || eqlIgnoreCase(s, "longer") ||
        eqlIgnoreCase(s, "increasing") || eqlIgnoreCase(s, "decreasing");
}

fn isGradAngleUnit(u: []const u8): bool {
    return eqlIgnoreCase(u, "deg") || eqlIgnoreCase(u, "rad") ||
        eqlIgnoreCase(u, "grad") || eqlIgnoreCase(u, "turn");
}

fn gradCalcHasAngleAndPct(s: []const u8): bool {
    if (!startsWithIgnoreCase(s, "calc(") && !startsWithIgnoreCase(s, "min(") &&
        !startsWithIgnoreCase(s, "max(") && !startsWithIgnoreCase(s, "clamp(")) return false;
    let has_pct = false;
    let has_ang = false;
    let i: usize = 0;
    while (i < s.len) {
        const ch = s[i];
        if (ch == '%') {
            has_pct = true;
            i += 1;
            continue;
        }
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')) {
            const st = i;
            while (i < s.len && ((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z'))) : (i += 1) {}
            const word = s[st..i];
            if (isGradAngleUnit(word)) has_ang = true;
            continue;
        }
        i += 1;
    }
    return has_pct && has_ang;
}

fn gradCalcHasBareZeroWithPct(s: []const u8): bool {
    if (!startsWithIgnoreCase(s, "calc(") || !endsWith(s, ")")) return false;
    const body = trimCss(s[5 .. s.len - 1]);
    if (std.mem.indexOfScalar(u8, body, '%') == null) return false;
    let i: usize = 0;
    let prev_op = false;
    while (i < body.len) {
        const ch = body[i];
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') { i += 1; continue; }
        if (ch == '+' || ch == '-') { prev_op = true; i += 1; continue; }
        if (prev_op && ch == '0') {
            const next_i = i + 1;
            if (next_i >= body.len || body[next_i] == ' ' || body[next_i] == '\t' || body[next_i] == ')') {
                return true;
            }
        }
        prev_op = false;
        i += 1;
    }
    return false;
}

fn isValidGradColorInterpolation(toks: []const []const u8, idx: usize): usize {
    // Expects toks[idx] to be "in". Returns next index after method, or 0 on invalid.
    if (idx + 1 >= toks.len) return 0;
    const cs = toks[idx + 1];
    if (isGradNonPolarColorSpace(cs)) {
        if (idx + 2 < toks.len && isGradHueMethod(toks[idx + 2])) return 0;
        if (idx + 2 < toks.len && eqlIgnoreCase(toks[idx + 2], "hue")) return 0;
        if (idx + 2 < toks.len && (isGradNonPolarColorSpace(toks[idx + 2]) || isGradPolarColorSpace(toks[idx + 2]))) return 0;
        return idx + 2;
    }
    if (isGradPolarColorSpace(cs)) {
        if (idx + 2 < toks.len && isGradHueMethod(toks[idx + 2])) {
            if (idx + 3 >= toks.len || !eqlIgnoreCase(toks[idx + 3], "hue")) return 0;
            return idx + 4;
        }
        if (idx + 2 < toks.len && (eqlIgnoreCase(toks[idx + 2], "hue") || eqlIgnoreCase(toks[idx + 2], "specified"))) return 0;
        if (idx + 2 < toks.len && (isGradNonPolarColorSpace(toks[idx + 2]) || isGradPolarColorSpace(toks[idx + 2]))) return 0;
        return idx + 2;
    }
    return 0;
}

fn isValidGradStopTokenNoAnglePct(t: []const u8): bool {
    if (gradCalcHasAngleAndPct(t)) return false;
    return true;
}

fn isValidGradientFull(vctx: CssValCtx, s: []const u8): bool {
    if (!isValidGradientFuncPrefix(s)) return false;
    if (!endsWith(s, ")")) return false;
    const lp_opt = std.mem.indexOfScalar(u8, s, '(');
    if (lp_opt == null) return false;
    const lp = lp_opt.?;
    const fn_lower = toLowerAlloc(vctx.alloc, s[0..lp]);
    const is_linear = std.mem.eql(u8, fn_lower, "linear-gradient") || std.mem.eql(u8, fn_lower, "repeating-linear-gradient");
    const is_radial = std.mem.eql(u8, fn_lower, "radial-gradient") || std.mem.eql(u8, fn_lower, "repeating-radial-gradient");
    const is_conic = std.mem.eql(u8, fn_lower, "conic-gradient") || std.mem.eql(u8, fn_lower, "repeating-conic-gradient");
    if (!is_linear && !is_radial && !is_conic) return true;

    const inner = trimCss(s[lp + 1 .. s.len - 1]);
    if (inner.len == 0) return false;
    const parts = splitTopLevelComma(vctx.alloc, inner);
    if (parts.len < 1) return false;
    for (pt of parts) {
        if (trimCss(pt).len == 0) return false;
    }

    // Check stops for trailing interpolation keywords / invalid calc() mixing.
    const first_toks = splitCssTokens(vctx.alloc, trimCss(parts[0]));
    if (first_toks.len == 0) return false;

    let has_prelude = false;
    let prelude_has_in = false;
    let seen_at = false;
    let at_start: usize = 0;
    let at_end: usize = 0;

    // Detect if first arg is a prelude (not a color stop).
    const f0 = first_toks[0];
    if (eqlIgnoreCase(f0, "in") || eqlIgnoreCase(f0, "to") || eqlIgnoreCase(f0, "at") || eqlIgnoreCase(f0, "from") ||
        eqlIgnoreCase(f0, "circle") || eqlIgnoreCase(f0, "ellipse") ||
        eqlIgnoreCase(f0, "closest-side") || eqlIgnoreCase(f0, "farthest-side") ||
        eqlIgnoreCase(f0, "closest-corner") || eqlIgnoreCase(f0, "farthest-corner")) {
        has_prelude = true;
    } else if (isGradNonPolarColorSpace(f0) || isGradPolarColorSpace(f0) || isGradHueMethod(f0) || eqlIgnoreCase(f0, "specified") || eqlIgnoreCase(f0, "hue")) {
        // Missing `in` keyword before color space / hue method!
        return false;
    } else if (!isValidColor(vctx, f0)) {
        has_prelude = true;
    } else {
        // Check if any token in first_toks is "in" (e.g. `red` cannot be followed by `in`).
        for (tk of first_toks) {
            if (eqlIgnoreCase(tk, "in")) return false;
        }
    }

    if (has_prelude) {
        let ti: usize = 0;
        while (ti < first_toks.len) {
            const tk = first_toks[ti];
            if (eqlIgnoreCase(tk, "in")) {
                if (prelude_has_in) return false;
                if (seen_at && at_end == 0) at_end = ti;
                const next_i = isValidGradColorInterpolation(first_toks, ti);
                if (next_i == 0) return false;
                prelude_has_in = true;
                ti = next_i;
                continue;
            }
            if (eqlIgnoreCase(tk, "at") && (is_radial || is_conic)) {
                if (seen_at) return false;
                seen_at = true;
                at_start = ti + 1;
                ti += 1;
                continue;
            }
            if (is_conic && eqlIgnoreCase(tk, "from")) {
                if (ti + 1 >= first_toks.len) return false;
                if (gradCalcHasAngleAndPct(first_toks[ti + 1])) return false;
                ti += 2;
                continue;
            }
            if (is_linear && eqlIgnoreCase(tk, "to")) {
                ti += 1;
                continue;
            }
            if (!seen_at && (isGradNonPolarColorSpace(tk) || isGradPolarColorSpace(tk) || isGradHueMethod(tk) || eqlIgnoreCase(tk, "specified") || eqlIgnoreCase(tk, "hue"))) {
                // Bare color space / hue keyword without `in`.
                return false;
            }
            ti += 1;
        }
        if (seen_at) {
            if (at_end == 0) at_end = first_toks.len;
            if (at_start >= at_end) return false;
            let pos_toks: std.ArrayListUnmanaged([]const u8) = .empty;
            let pi: usize = at_start;
            while (pi < at_end) : (pi += 1) {
                pos_toks.append(vctx.alloc, toLowerAlloc(vctx.alloc, first_toks[pi])) catch {};
            }
            if (!isValidCssPositionTokens(vctx, pos_toks.items, false)) return false;
        }
    }

    const stop_start: usize = if (has_prelude) 1 else 0;
    if (parts.len - stop_start < 1) return false;
    let si: usize = stop_start;
    while (si < parts.len) : (si += 1) {
        const stoks = splitCssTokens(vctx.alloc, trimCss(parts[si]));
        if (stoks.len == 0) return false;
        for (stk of stoks) {
            if (isGradNonPolarColorSpace(stk) || isGradPolarColorSpace(stk) || isGradHueMethod(stk) || eqlIgnoreCase(stk, "in") || eqlIgnoreCase(stk, "hue") || eqlIgnoreCase(stk, "specified")) {
                return false;
            }
            if (is_linear || is_radial) {
                if (!isValidGradStopTokenNoAnglePct(stk)) return false;
            } else if (is_conic) {
                if (gradCalcHasBareZeroWithPct(stk)) return false;
            }
        }
    }
    return true;
}

fn isValidGradientFuncPrefix(s: []const u8): bool {
    if (!startsWithAnyFuncIgnoreCase(s, SL_83[0..])) return false;
    if (startsWithIgnoreCase(s, "radial-gradient(") || startsWithIgnoreCase(s, "repeating-radial-gradient(")) {
        return isValidRadialGradientNoNegSize(s);
    }
    return true;
}

struct MaskLayerState {
    seen_img: bool,
    seen_pos: bool,
    seen_rep: bool,
    box_cnt: usize,
    seen_no_clip: bool,
    seen_comp: bool,
    seen_mode: bool,
}

fn isMaskPosTok(vctx: CssValCtx, t: []const u8): bool {
    const tl = toLowerAlloc(vctx.alloc, t);
    return isPosHX(tl) || isPosVY(tl) || isValidLenPct(vctx, tl, true);
}

fn parseMaskLayerTokens(vctx: CssValCtx, st: *MaskLayerState, toks: []const []const u8): bool {
    const REP1: [2][]const u8 = ["repeat-x", "repeat-y"];
    const REP2: [4][]const u8 = ["repeat", "space", "round", "no-repeat"];
    const GEO: [6][]const u8 = ["content-box", "padding-box", "border-box", "fill-box", "stroke-box", "view-box"];
    const COMP: [4][]const u8 = ["add", "subtract", "intersect", "exclude"];
    const MODE: [3][]const u8 = ["alpha", "luminance", "match-source"];
    let ti: usize = 0;
    while (ti < toks.len) : (ti += 1) {
        const t = toks[ti];
        const tl = toLowerAlloc(vctx.alloc, t);
        if (std.mem.eql(u8, tl, "none") || startsWithIgnoreCase(t, "url(") || isValidGradientFuncPrefix(t)) {
            if (st.seen_img) return false;
            st.seen_img = true;
        } else if (inStringList(tl, REP1[0..])) {
            if (st.seen_rep) return false;
            st.seen_rep = true;
        } else if (inStringList(tl, REP2[0..])) {
            if (st.seen_rep) return false;
            st.seen_rep = true;
            if (ti + 1 < toks.len && inStringListIgnoreCase(toks[ti + 1], REP2[0..])) ti += 1;
        } else if (inStringList(tl, GEO[0..])) {
            if (st.box_cnt >= 2) return false;
            st.box_cnt += 1;
        } else if (std.mem.eql(u8, tl, "no-clip")) {
            if (st.seen_no_clip || st.box_cnt >= 2) return false;
            st.seen_no_clip = true;
            st.box_cnt += 1;
        } else if (inStringList(tl, COMP[0..])) {
            if (st.seen_comp) return false;
            st.seen_comp = true;
        } else if (inStringList(tl, MODE[0..])) {
            if (st.seen_mode) return false;
            st.seen_mode = true;
        } else if (isMaskPosTok(vctx, t)) {
            if (st.seen_pos) return false;
            let ptoks: std.ArrayListUnmanaged([]const u8) = .empty;
            ptoks.append(vctx.alloc, tl) catch return false;
            while (ti + 1 < toks.len && isMaskPosTok(vctx, toks[ti + 1])) {
                ti += 1;
                ptoks.append(vctx.alloc, toLowerAlloc(vctx.alloc, toks[ti])) catch return false;
            }
            if (!isValidCssPositionTokens(vctx, ptoks.items, false)) return false;
            st.seen_pos = true;
        } else {
            return false;
        }
    }
    return true;
}

fn isValidMaskLayers(vctx: CssValCtx, raw: []const u8): bool {
    let s = trimCss(raw);
    if (s.len == 0) return false;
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
        let buf = vctx.alloc.alloc(u8, s.len + @as(usize, @intCast(pd))) catch return false;
        @memcpy(buf[0..s.len], s);
        let k: usize = 0;
        while (k < @as(usize, @intCast(pd))) : (k += 1) buf[s.len + k] = ')';
        s = buf;
    }
    const layers = splitTopLevelComma(vctx.alloc, s);
    if (layers.len == 0) return false;
    for (layer of layers) {
        if (layer.len == 0) return false;
        const slashes = splitTopLevelSlash(vctx.alloc, layer);
        if (slashes.len > 2) return false;
        let st = MaskLayerState{
            seen_img: false, seen_pos: false, seen_rep: false,
            box_cnt: 0, seen_no_clip: false, seen_comp: false, seen_mode: false,
        };
        if (slashes.len == 1) {
            if (!parseMaskLayerTokens(vctx, &st, splitCssTokens(vctx.alloc, slashes[0]))) return false;
        } else {
            const left_toks = splitCssTokens(vctx.alloc, slashes[0]);
            const right_toks = splitCssTokens(vctx.alloc, slashes[1]);
            if (left_toks.len == 0 || right_toks.len == 0) return false;
            let pos_end = left_toks.len;
            let pos_start = pos_end;
            while (pos_start > 0 && isMaskPosTok(vctx, left_toks[pos_start - 1])) : (pos_start -= 1) {}
            if (pos_start == pos_end) return false;
            let ptoks: std.ArrayListUnmanaged([]const u8) = .empty;
            for (pt of left_toks[pos_start..pos_end]) {
                ptoks.append(vctx.alloc, toLowerAlloc(vctx.alloc, pt)) catch return false;
            }
            if (!isValidCssPositionTokens(vctx, ptoks.items, false)) return false;
            st.seen_pos = true;
            if (!parseMaskLayerTokens(vctx, &st, left_toks[0..pos_start])) return false;
            const sz0 = toLowerAlloc(vctx.alloc, right_toks[0]);
            let sz_used: usize = 0;
            if (std.mem.eql(u8, sz0, "cover") || std.mem.eql(u8, sz0, "contain")) {
                sz_used = 1;
            } else if (std.mem.eql(u8, sz0, "auto") || isValidLenPct(vctx, sz0, false)) {
                sz_used = 1;
                if (right_toks.len >= 2) {
                    const sz1 = toLowerAlloc(vctx.alloc, right_toks[1]);
                    if (std.mem.eql(u8, sz1, "auto") || isValidLenPct(vctx, sz1, false)) sz_used = 2;
                }
            } else {
                return false;
            }
            if (sz_used < right_toks.len) {
                if (!parseMaskLayerTokens(vctx, &st, right_toks[sz_used..])) return false;
            }
        }
    }
    return true;
}

struct AreaInfo {
    min_r: usize,
    max_r: usize,
    min_c: usize,
    max_c: usize,
    count: usize,
}

struct TransformFnRange {
    name: []const u8,
    min_a: usize,
    max_a: usize,
}

struct FvGroup {
    kw: []const u8,
    grp: []const u8,
}

const MathDim = enum {
    unknown,
    number,
    pct,
    length,
    length_pct,
    angle,
    time,
    freq,
    res,
};

const MathRes = struct {
    ok: bool,
    dim: MathDim,
    len_e: i32 = 0,
    pct_e: i32 = 0,
    ang_e: i32 = 0,
    time_e: i32 = 0,
    freq_e: i32 = 0,
    res_e: i32 = 0,
    is_opaque: bool = false,
}

fn mathDimFromExps(len_e: i32, pct_e: i32, ang_e: i32, time_e: i32, freq_e: i32, res_e: i32): MathDim {
    if (ang_e == 0 && time_e == 0 && freq_e == 0 && res_e == 0) {
        if (len_e == 0 && pct_e == 0) return .number;
        if (len_e == 1 && pct_e == 0) return .length;
        if (len_e == 0 && pct_e == 1) return .pct;
        if (pct_e != 0 && len_e != 0) {
            if (len_e + pct_e == 0) return .number;
            if (len_e + pct_e == 1) return .length_pct;
        }
        return .unknown;
    }
    if (len_e == 0 && pct_e == 0 && time_e == 0 && freq_e == 0 && res_e == 0 && ang_e == 1) return .angle;
    if (len_e == 0 && pct_e == 0 && ang_e == 0 && freq_e == 0 && res_e == 0 && time_e == 1) return .time;
    if (len_e == 0 && pct_e == 0 && ang_e == 0 && time_e == 0 && res_e == 0 && freq_e == 1) return .freq;
    if (len_e == 0 && pct_e == 0 && ang_e == 0 && time_e == 0 && freq_e == 0 && res_e == 1) return .res;
    return .unknown;
}

fn mathMakeDim(d: MathDim): MathRes {
    return switch (d) {
        .number => MathRes{ ok: true, dim: .number },
        .length => MathRes{ ok: true, dim: .length, len_e: 1 },
        .pct => MathRes{ ok: true, dim: .pct, pct_e: 1 },
        .length_pct => MathRes{ ok: true, dim: .length_pct, len_e: 1 },
        .angle => MathRes{ ok: true, dim: .angle, ang_e: 1 },
        .time => MathRes{ ok: true, dim: .time, time_e: 1 },
        .freq => MathRes{ ok: true, dim: .freq, freq_e: 1 },
        .res => MathRes{ ok: true, dim: .res, res_e: 1 },
        .unknown => MathRes{ ok: true, dim: .unknown, is_opaque: true },
    };
}

fn mathUnitToDim(u: []const u8): MathDim {
    if (u.len == 0) return .number;
    if (std.mem.eql(u8, u, "%")) return .pct;
    if (inStringListIgnoreCase(u, VALID_ANG_UNITS[0..])) return .angle;
    if (inStringListIgnoreCase(u, VALID_TIME_UNITS[0..])) return .time;
    if (inStringListIgnoreCase(u, VALID_FREQ_UNITS[0..])) return .freq;
    if (inStringListIgnoreCase(u, SL_84[0..])) return .res;
    return .length;
}

fn mathCombineAdd(a: MathRes, b: MathRes): MathRes {
    if (!a.ok || !b.ok) return MathRes{ ok: false, dim: .unknown };
    if (a.is_opaque || b.is_opaque) return MathRes{ ok: true, dim: .unknown, is_opaque: true };
    if (a.len_e == b.len_e && a.pct_e == b.pct_e && a.ang_e == b.ang_e &&
        a.time_e == b.time_e && a.freq_e == b.freq_e && a.res_e == b.res_e) {
        if (a.dim == .length_pct || b.dim == .length_pct) return MathRes{ ok: true, dim: .length_pct, len_e: a.len_e, pct_e: a.pct_e, ang_e: a.ang_e, time_e: a.time_e, freq_e: a.freq_e, res_e: a.res_e };
        return a;
    }
    if ((a.dim == .length && b.dim == .pct) || (a.dim == .pct && b.dim == .length)) return MathRes{ ok: true, dim: .length_pct, len_e: 1 };
    if ((a.dim == .length_pct || a.dim == .length || a.dim == .pct) &&
        (b.dim == .length_pct || b.dim == .length || b.dim == .pct) &&
        a.len_e + a.pct_e == b.len_e + b.pct_e) {
        return MathRes{ ok: true, dim: .length_pct, len_e: a.len_e + a.pct_e };
    }
    return MathRes{ ok: false, dim: .unknown };
}

struct MathParser {
    src: []const u8,
    p: usize,
    alloc: std.mem.Allocator,

    fn skip(*_) {
        while (_.p < _.src.len && isCssWs(_.src[_.p])) : (_.p += 1) {}
    }

    fn parseE(*_): MathRes {
        let l = _.parseT();
        if (!l.ok) return l;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '+' && _.src[_.p] != '-')) break;
            _.p += 1;
            const r = _.parseT();
            if (!r.ok) return r;
            l = mathCombineAdd(l, r);
            if (!l.ok) return l;
        }
        return l;
    }

    fn parseT(*_): MathRes {
        let l = _.parseF();
        if (!l.ok) return l;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '*' && _.src[_.p] != '/')) break;
            const op = _.src[_.p];
            _.p += 1;
            const r = _.parseF();
            if (!r.ok) return r;
            if (l.is_opaque || r.is_opaque) {
                l = MathRes{ ok: true, dim: .unknown, is_opaque: true };
                continue;
            }
            if (op == '*') {
                const le = l.len_e + r.len_e;
                const pe = l.pct_e + r.pct_e;
                const ae = l.ang_e + r.ang_e;
                const te = l.time_e + r.time_e;
                const fe = l.freq_e + r.freq_e;
                const re = l.res_e + r.res_e;
                l = MathRes{ ok: true, dim: mathDimFromExps(le, pe, ae, te, fe, re), len_e: le, pct_e: pe, ang_e: ae, time_e: te, freq_e: fe, res_e: re };
            } else {
                const le = l.len_e - r.len_e;
                const pe = l.pct_e - r.pct_e;
                const ae = l.ang_e - r.ang_e;
                const te = l.time_e - r.time_e;
                const fe = l.freq_e - r.freq_e;
                const re = l.res_e - r.res_e;
                l = MathRes{ ok: true, dim: mathDimFromExps(le, pe, ae, te, fe, re), len_e: le, pct_e: pe, ang_e: ae, time_e: te, freq_e: fe, res_e: re };
            }
        }
        return l;
    }

    fn parseF(*_): MathRes {
        _.skip();
        if (_.p >= _.src.len) return MathRes{ ok: false, dim: .unknown };
        if ((_.src[_.p] == '+' || _.src[_.p] == '-') &&
            !(_.p + 1 < _.src.len && (isDigit(_.src[_.p + 1]) || _.src[_.p + 1] == '.'))) {
            _.p += 1;
            if (_.p < _.src.len && isCssWs(_.src[_.p])) {
                _.skip();
                if (_.p < _.src.len && (isDigit(_.src[_.p]) || _.src[_.p] == '.')) return MathRes{ ok: false, dim: .unknown };
            }
            return _.parseF();
        }
        // Check function call: [a-z0-9-]+\s*\(
        if (isAlpha(_.src[_.p])) {
            let fn_end = _.p;
            while (fn_end < _.src.len && (isAlpha(_.src[fn_end]) || isDigit(_.src[fn_end]) || _.src[fn_end] == '-')) : (fn_end += 1) {}
            let after_ws = fn_end;
            while (after_ws < _.src.len && isCssWs(_.src[after_ws])) : (after_ws += 1) {}
            if (after_ws < _.src.len && _.src[after_ws] == '(') {
                const fn_name = toLowerAlloc(_.alloc, _.src[_.p..fn_end]);
                _.p = after_ws + 1;
                if (std.mem.eql(u8, fn_name, "var") || std.mem.eql(u8, fn_name, "env") || std.mem.eql(u8, fn_name, "attr")) {
                    let d: i32 = 1;
                    while (_.p < _.src.len && d > 0) : (_.p += 1) {
                        if (_.src[_.p] == '(') d += 1
                        else if (_.src[_.p] == ')') d -= 1;
                    }
                    return if (d == 0) MathRes{ ok: true, dim: .unknown, is_opaque: true } else MathRes{ ok: false, dim: .unknown };
                }
                if (std.mem.eql(u8, fn_name, "sibling-index") || std.mem.eql(u8, fn_name, "sibling-count")) {
                    _.skip();
                    if (_.p < _.src.len && _.src[_.p] == ')') {
                        _.p += 1;
                        return MathRes{ ok: true, dim: .number };
                    }
                    return MathRes{ ok: false, dim: .unknown };
                }
                if (std.mem.eql(u8, fn_name, "calc-mix")) {
                    let cm_args: std.ArrayListUnmanaged(MathRes) = .empty;
                    while (_.p < _.src.len) {
                        _.skip();
                        if (_.p >= _.src.len || _.src[_.p] == ')' || _.src[_.p] == ',') return MathRes{ ok: false, dim: .unknown };
                        const val_res = _.parseE();
                        if (!val_res.ok) return val_res;
                        _.skip();
                        if (_.p < _.src.len && _.src[_.p] != ',' && _.src[_.p] != ')') {
                            const w_start = _.p;
                            const w_res = _.parseF();
                            if (!w_res.ok || (w_res.dim != .pct && w_res.dim != .unknown)) return MathRes{ ok: false, dim: .unknown };
                            const w_slice = trimCss(_.src[w_start.._.p]);
                            if (!containsStr(w_slice, "(")) {
                                if (!endsWith(w_slice, "%")) return MathRes{ ok: false, dim: .unknown };
                                const pv = parseFloatSlice(w_slice[0 .. w_slice.len - 1]) orelse return MathRes{ ok: false, dim: .unknown };
                                if (!std.math.isFinite(pv) || pv < 0.0 || pv > 100.0) return MathRes{ ok: false, dim: .unknown };
                            }
                            _.skip();
                        }
                        cm_args.append(_.alloc, val_res) catch return MathRes{ ok: false, dim: .unknown };
                        if (_.p < _.src.len && _.src[_.p] == ',') {
                            _.p += 1;
                            _.skip();
                            if (_.p >= _.src.len || _.src[_.p] == ')') return MathRes{ ok: false, dim: .unknown };
                            continue;
                        }
                        if (_.p < _.src.len && _.src[_.p] == ')') { _.p += 1; break; }
                        return MathRes{ ok: false, dim: .unknown };
                    }
                    if (cm_args.items.len == 0) return MathRes{ ok: false, dim: .unknown };
                    let cur = cm_args.items[0];
                    let k: usize = 1;
                    while (k < cm_args.items.len) : (k += 1) {
                        cur = mathCombineAdd(cur, cm_args.items[k]);
                        if (!cur.ok) return cur;
                    }
                    return cur;
                }
                let args: std.ArrayListUnmanaged(MathRes) = .empty;
                _.skip();
                if (_.p >= _.src.len || _.src[_.p] == ')') return MathRes{ ok: false, dim: .unknown };
                if (std.mem.eql(u8, fn_name, "round")) {
                    const strats: [4][]const u8 = ["nearest", "to-zero", "down", "up"];
                    for (st of strats) {
                        if (_.p + st.len < _.src.len && std.ascii.eqlIgnoreCase(_.src[_.p .. _.p + st.len], st)) {
                            let sp = _.p + st.len;
                            while (sp < _.src.len && isCssWs(_.src[sp])) : (sp += 1) {}
                            if (sp < _.src.len && _.src[sp] == ',') {
                                _.p = sp + 1;
                                _.skip();
                                if (_.p >= _.src.len || _.src[_.p] == ')') return MathRes{ ok: false, dim: .unknown };
                                break;
                            }
                        }
                    }
                }
                if (std.mem.eql(u8, fn_name, "progress")) {
                    const nc = "no-clamp";
                    if (_.p + nc.len < _.src.len && std.ascii.eqlIgnoreCase(_.src[_.p .. _.p + nc.len], nc)) {
                        const after_nc = _.src[_.p + nc.len];
                        if (isCssWs(after_nc)) {
                            _.p += nc.len;
                            _.skip();
                            if (_.p >= _.src.len || _.src[_.p] == ')') return MathRes{ ok: false, dim: .unknown };
                        }
                    }
                }
                while (_.p < _.src.len) {
                    const a = _.parseE();
                    if (!a.ok) return a;
                    args.append(_.alloc, a) catch return MathRes{ ok: false, dim: .unknown };
                    _.skip();
                    if (_.p < _.src.len && _.src[_.p] == ',') {
                        _.p += 1;
                        _.skip();
                        if (_.p >= _.src.len || _.src[_.p] == ')') return MathRes{ ok: false, dim: .unknown };
                        continue;
                    }
                    if (_.p < _.src.len && _.src[_.p] == ')') { _.p += 1; break; }
                    return MathRes{ ok: false, dim: .unknown };
                }
                const alen = args.items.len;
                if (std.mem.eql(u8, fn_name, "progress")) {
                    if (alen != 3) return MathRes{ ok: false, dim: .unknown };
                    const p01 = mathCombineAdd(args.items[0], args.items[1]);
                    if (!p01.ok) return p01;
                    const p012 = mathCombineAdd(p01, args.items[2]);
                    if (!p012.ok) return p012;
                    return MathRes{ ok: true, dim: .number };
                }
                if (std.mem.eql(u8, fn_name, "calc") || std.mem.eql(u8, fn_name, "abs")) {
                    return if (alen == 1) args.items[0] else MathRes{ ok: false, dim: .unknown };
                }
                if (std.mem.eql(u8, fn_name, "mod") || std.mem.eql(u8, fn_name, "rem")) {
                    if (alen != 2) return MathRes{ ok: false, dim: .unknown };
                    return mathCombineAdd(args.items[0], args.items[1]);
                }
                if (std.mem.eql(u8, fn_name, "round")) {
                    if (alen == 1) return args.items[0];
                    if (alen == 2) return mathCombineAdd(args.items[0], args.items[1]);
                    return MathRes{ ok: false, dim: .unknown };
                }
                if (std.mem.eql(u8, fn_name, "sign")) {
                    return if (alen == 1) MathRes{ ok: true, dim: .number } else MathRes{ ok: false, dim: .unknown };
                }
                if (std.mem.eql(u8, fn_name, "min") || std.mem.eql(u8, fn_name, "max") || std.mem.eql(u8, fn_name, "hypot")) {
                    let cur = args.items[0];
                    let k: usize = 1;
                    while (k < alen) : (k += 1) {
                        cur = mathCombineAdd(cur, args.items[k]);
                        if (!cur.ok) return cur;
                    }
                    return cur;
                }
                if (std.mem.eql(u8, fn_name, "clamp")) {
                    if (alen != 3) return MathRes{ ok: false, dim: .unknown };
                    const c1 = mathCombineAdd(args.items[0], args.items[1]);
                    if (!c1.ok) return c1;
                    return mathCombineAdd(c1, args.items[2]);
                }
                if (std.mem.eql(u8, fn_name, "asin") || std.mem.eql(u8, fn_name, "acos") || std.mem.eql(u8, fn_name, "atan")) {
                    if (alen != 1 || (args.items[0].dim != .number && !args.items[0].is_opaque)) return MathRes{ ok: false, dim: .unknown };
                    return mathMakeDim(.angle);
                }
                if (std.mem.eql(u8, fn_name, "atan2")) {
                    if (alen != 2) return MathRes{ ok: false, dim: .unknown };
                    const a_comb = mathCombineAdd(args.items[0], args.items[1]);
                    if (!a_comb.ok) return MathRes{ ok: false, dim: .unknown };
                    return mathMakeDim(.angle);
                }
                if (std.mem.eql(u8, fn_name, "sin") || std.mem.eql(u8, fn_name, "cos") || std.mem.eql(u8, fn_name, "tan")) {
                    if (alen != 1 || (args.items[0].dim != .number && args.items[0].dim != .angle && !args.items[0].is_opaque)) return MathRes{ ok: false, dim: .unknown };
                    return MathRes{ ok: true, dim: .number };
                }
                if (std.mem.eql(u8, fn_name, "pow")) {
                    if (alen != 2) return MathRes{ ok: false, dim: .unknown };
                    if ((args.items[0].dim != .number && !args.items[0].is_opaque) || (args.items[1].dim != .number && !args.items[1].is_opaque)) return MathRes{ ok: false, dim: .unknown };
                    return MathRes{ ok: true, dim: .number };
                }
                if (std.mem.eql(u8, fn_name, "sqrt") || std.mem.eql(u8, fn_name, "exp")) {
                    if (alen != 1 || (args.items[0].dim != .number && !args.items[0].is_opaque)) return MathRes{ ok: false, dim: .unknown };
                    return MathRes{ ok: true, dim: .number };
                }
                if (std.mem.eql(u8, fn_name, "log")) {
                    if (alen < 1 || alen > 2) return MathRes{ ok: false, dim: .unknown };
                    for (a of args.items) {
                        if (a.dim != .number && !a.is_opaque) return MathRes{ ok: false, dim: .unknown };
                    }
                    return MathRes{ ok: true, dim: .number };
                }
                return MathRes{ ok: false, dim: .unknown };
            }
            const id = _.src[_.p..fn_end];
            if (inStringListIgnoreCase(id, SL_85[0..])) {
                _.p = fn_end;
                return MathRes{ ok: true, dim: .number };
            }
        }
        if (_.src[_.p] == '(') {
            _.p += 1;
            const inner = _.parseE();
            _.skip();
            if (_.p >= _.src.len || _.src[_.p] != ')') return MathRes{ ok: false, dim: .unknown };
            _.p += 1;
            return inner;
        }
        const nend = scanNumberPrefix(_.src[_.p..]) orelse return MathRes{ ok: false, dim: .unknown };
        _.p += nend;
        let ue = _.p;
        while (ue < _.src.len && (isAlpha(_.src[ue]) || _.src[ue] == '%')) : (ue += 1) {}
        const u = _.src[_.p..ue];
        _.p = ue;
        if (u.len > 0 && !isCalcUnit(u)) return MathRes{ ok: false, dim: .unknown };
        return mathMakeDim(mathUnitToDim(u));
    }
}

fn isValidCalcNumber(vctx: CssValCtx, tok: []const u8): bool {
    if (!startsWithIgnoreCase(tok, "calc(") && !startsWithIgnoreCase(tok, "min(") &&
        !startsWithIgnoreCase(tok, "max(") && !startsWithIgnoreCase(tok, "clamp(") &&
        !startsWithIgnoreCase(tok, "calc-mix(")) return false;
    if (!isValidCalcSyntax(vctx, tok)) return false;
    const mres = checkMathExprDim(vctx.alloc, tok);
    return mres.ok && mres.dim == .number;
}

fn checkMathExprDim(alloc: std.mem.Allocator, expr_src: []const u8): MathRes {
    let parser = MathParser{ src: expr_src, p: 0, alloc: alloc };
    const res = parser.parseE();
    parser.skip();
    if (!res.ok || parser.p != expr_src.len) return MathRes{ ok: false, dim: .unknown };
    return res;
}

fn isValidTransformProp(vctx: CssValCtx, v_lower: []const u8): bool {
    let bal_t = v_lower;
    let td: i32 = 0;
    for (ch of bal_t) {
        if (ch == '(') td += 1
        else if (ch == ')' && td > 0) td -= 1;
    }
    if (td > 0) {
        let buf = vctx.alloc.alloc(u8, bal_t.len + @as(usize, @intCast(td))) catch return false;
        @memcpy(buf[0..bal_t.len], bal_t);
        let k: usize = 0;
        while (k < @as(usize, @intCast(td))) : (k += 1) buf[bal_t.len + k] = ')';
        bal_t = buf;
    }
    if (containsFuncIgnoreCase(bal_t, "translate") || containsFuncIgnoreCase(bal_t, "translatex") ||
        containsFuncIgnoreCase(bal_t, "translatey") || containsFuncIgnoreCase(bal_t, "translatez") ||
        containsFuncIgnoreCase(bal_t, "translate3d")) {
        const t_toks = splitCssTokens(vctx.alloc, bal_t);
        for (tk of t_toks) {
            const open = std.mem.indexOfScalar(u8, tk, '(') orelse continue;
            if (!endsWith(tk, ")")) continue;
            const tfn = tk[0..open];
            if (!std.mem.eql(u8, tfn, "translate") && !std.mem.eql(u8, tfn, "translatex") &&
                !std.mem.eql(u8, tfn, "translatey") && !std.mem.eql(u8, tfn, "translatez") &&
                !std.mem.eql(u8, tfn, "translate3d")) continue;
            const t_inner = trimCss(tk[open + 1 .. tk.len - 1]);
            if (t_inner.len == 0) return false;
            const t_args = splitTopLevelComma(vctx.alloc, t_inner);
            let ai: usize = 0;
            while (ai < t_args.len) : (ai += 1) {
                const arg = t_args[ai];
                if (arg.len == 0 || !isValidLenPct(vctx, arg, true)) return false;
                if ((std.mem.eql(u8, tfn, "translatez") || (std.mem.eql(u8, tfn, "translate3d") && ai == 2)) &&
                    containsStr(arg, "%") && !containsFuncIgnoreCase(arg, "var") && !containsFuncIgnoreCase(arg, "env")) {
                    return false;
                }
            }
        }
    }
    if (!containsFuncIgnoreCase(bal_t, "progress")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_transform", bal_t)) {
            if (!r) return false;
            const MATH_FNS: [18][]const u8 = ["calc", "min", "max", "clamp", "abs", "sign", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt", "hypot", "log", "exp"];
            let has_math = false;
            for (mf of MATH_FNS) {
                if (containsFuncIgnoreCase(bal_t, mf)) { has_math = true; break; }
            }
            if (!has_math) return true;
        }
    }
    const toks = splitCssTokens(vctx.alloc, bal_t);
    if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
    if (toks.len < 1) return false;
    
    const FN_ARGS: [21]TransformFnRange = [
        TransformFnRange{ name: "matrix", min_a: 6, max_a: 6 },
        TransformFnRange{ name: "matrix3d", min_a: 16, max_a: 16 },
        TransformFnRange{ name: "translate", min_a: 1, max_a: 2 },
        TransformFnRange{ name: "translatex", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "translatey", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "translatez", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "translate3d", min_a: 3, max_a: 3 },
        TransformFnRange{ name: "scale", min_a: 1, max_a: 2 },
        TransformFnRange{ name: "scalex", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "scaley", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "scalez", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "scale3d", min_a: 3, max_a: 3 },
        TransformFnRange{ name: "rotate", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "rotatex", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "rotatey", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "rotatez", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "rotate3d", min_a: 4, max_a: 4 },
        TransformFnRange{ name: "skew", min_a: 1, max_a: 2 },
        TransformFnRange{ name: "skewx", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "skewy", min_a: 1, max_a: 1 },
        TransformFnRange{ name: "perspective", min_a: 1, max_a: 1 },
    ];
    for (t of toks) {
        if (std.mem.eql(u8, t, "none") || endsWith(t, ",")) return false;
        const open = std.mem.indexOfScalar(u8, t, '(') orelse return false;
        if (!endsWith(t, ")") || open == 0) return false;
        const fn_name = t[0..open];
        const inner = trimCss(t[open + 1 .. t.len - 1]);
        if (std.mem.eql(u8, fn_name, "var") || std.mem.eql(u8, fn_name, "env")) continue;
        let min_a: usize = 0;
        let max_a: usize = 0;
        let found = false;
        for (fr of FN_ARGS) {
            if (std.mem.eql(u8, fr.name, fn_name)) {
                min_a = fr.min_a;
                max_a = fr.max_a;
                found = true;
                break;
            }
        }
        if (!found || inner.len == 0) return false;
        const args = splitTopLevelComma(vctx.alloc, inner);
        if (args.len < min_a || args.len > max_a) return false;
        let ai: usize = 0;
        while (ai < args.len) : (ai += 1) {
            const a = args[ai];
            if (a.len == 0) return false;
            if (isMathFuncName(if (op := std.mem.indexOfScalar(u8, a, '(')) a[0..op] else "")) {
                const mr = checkMathExprDim(vctx.alloc, a);
                if (!mr.ok) return false;
                if ((startsWith(fn_name, "rotate") || startsWith(fn_name, "skew")) && !(std.mem.eql(u8, fn_name, "rotate3d") && ai < 3)) {
                    if (mr.dim != .angle && mr.dim != .unknown) return false;
                }
                if ((startsWith(fn_name, "translate") || std.mem.eql(u8, fn_name, "perspective")) &&
                    mr.dim != .length && mr.dim != .pct && mr.dim != .length_pct && mr.dim != .unknown) {
                    return false;
                }
            } else if ((startsWith(fn_name, "rotate") || startsWith(fn_name, "skew")) && !(std.mem.eql(u8, fn_name, "rotate3d") && ai < 3)) {
                if (startsWithAnyFuncIgnoreCase(a, SL_86[0..])) return false;
            }
        }
        if (std.mem.eql(u8, fn_name, "perspective") && !std.mem.eql(u8, args[0], "none") &&
            !startsWithAnyFuncIgnoreCase(args[0], SL_87[0..])) {
            if (isPlainNumber(args[0]) && !std.mem.eql(u8, args[0], "0")) return false;
        }
    }
    return true;
}

// =========================================================================
// 7. Main Dispatcher (Part A)
// =========================================================================

fn hasDisallowedBraces(trimmed: []const u8, v_lower: []const u8): bool {
    let has_brace = false;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        if (trimmed[i] == '\\' && i + 1 < trimmed.len) {
            i += 1;
            continue;
        }
        if (trimmed[i] == '{' || trimmed[i] == '}') {
            has_brace = true;
            break;
        }
    }
    if (!has_brace) return false;
    if (containsFuncIgnoreCase(v_lower, "var") || containsFuncIgnoreCase(v_lower, "env") || containsFuncIgnoreCase(v_lower, "url") || containsFuncIgnoreCase(v_lower, "random-item") || containsFuncIgnoreCase(v_lower, "random")) {
        return false;
    }
    return true;
}

struct SimpleCalcParser {
    src: []const u8,
    p: usize,
    fn skip(*_) { while (_.p < _.src.len && isCssWs(_.src[_.p])) : (_.p += 1) {} }
    fn parseE(*_): f64? {
        let l = _.parseT() orelse return null;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '+' && _.src[_.p] != '-')) break;
            const op = _.src[_.p];
            _.p += 1;
            const r = _.parseT() orelse return null;
            l = if (op == '+') l + r else l - r;
        }
        return l;
    }
    fn parseT(*_): f64? {
        let l = _.parseF() orelse return null;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '*' && _.src[_.p] != '/')) break;
            const op = _.src[_.p];
            _.p += 1;
            const r = _.parseF() orelse return null;
            if (op == '/') {
                if (r == 0.0) return null;
                l = l / r;
            } else {
                l = l * r;
            }
        }
        return l;
    }
    fn parseF(*_): f64? {
        _.skip();
        if (_.p >= _.src.len) return null;
        if (_.src[_.p] == '+') { _.p += 1; return _.parseF(); }
        if (_.src[_.p] == '-') { _.p += 1; return -( _.parseF() orelse return null ); }
        if (_.src[_.p] == '(') {
            _.p += 1;
            const v = _.parseE() orelse return null;
            _.skip();
            if (_.p >= _.src.len || _.src[_.p] != ')') return null;
            _.p += 1;
            return v;
        }
        const start = _.p;
        while (_.p < _.src.len && isDigit(_.src[_.p])) : (_.p += 1) {}
        if (_.p == start) return null;
        return std.fmt.parseFloat(f64, _.src[start.._.p]) catch null;
    }
}

fn evalSimpleIntCalc(expr_raw: []const u8): i64? {
    const expr = trimCss(expr_raw);
    if (expr.len == 0) return null;
    for (ch of expr) {
        if (!isDigit(ch) && ch != '+' && ch != '-' && ch != '*' && ch != '/' && ch != '(' && ch != ')' && !isCssWs(ch)) {
            return null;
        }
    }
    const res = checkMathExprDim(std.heap.c_allocator, expr);
    if (!res.ok || res.dim != .number) return null;
    // Evaluate simple integer expression
    let parser = SimpleCalcParser{ src: expr, p: 0 };
    const val = parser.parseE() orelse return null;
    parser.skip();
    if (parser.p != expr.len) return null;
    if (!std.math.isFinite(val)) return null;
    const rounded = @round(val);
    if (@abs(val - rounded) > 1.0e-9) return null;
    return @as(i64, @intFromFloat(rounded));
}

struct StepCalcCheckParser {
    src: []const u8;
    p: usize;
    saw_div_zero: bool = false;
    fn skip(*_) { while (_.p < _.src.len && isCssWs(_.src[_.p])) : (_.p += 1) {} }
    fn parseE(*_): f64? {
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
    fn parseT(*_): f64? {
        let l = _.parseF() ?? return null;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '*' && _.src[_.p] != '/')) break;
            const op = _.src[_.p];
            _.p += 1;
            const r = _.parseF() ?? return null;
            if (op == '/') {
                if (r == 0.0) {
                    _.saw_div_zero = true;
                    l = std.math.nan(f64);
                } else {
                    l = l / r;
                }
            } else {
                l = l * r;
            }
        }
        return l;
    }
    fn parseF(*_): f64? {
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
        while (_.p < _.src.len && isDigit(_.src[_.p])) : (_.p += 1) { has_digit = true; }
        if (_.p < _.src.len && _.src[_.p] == '.') {
            _.p += 1;
            while (_.p < _.src.len && isDigit(_.src[_.p])) : (_.p += 1) { has_digit = true; }
        }
        if (!has_digit) return null;
        return std.fmt.parseFloat(f64, _.src[start.._.p]) catch null;
    }
}

fn hasCalcDivByZero(expr_raw: []const u8): bool {
    const expr = trimCss(expr_raw);
    if (expr.len == 0) return false;
    let parser = StepCalcCheckParser{ src: expr, p: 0 };
    const val = parser.parseE() ?? return parser.saw_div_zero;
    parser.skip();
    if (parser.p != expr.len) return false;
    if (parser.saw_div_zero) return true;
    return !std.math.isFinite(val);
}

fn stripCssComments(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (!containsStr(s, "/*")) return s;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) {
        const ch = s[i];
        if (quote != 0) {
            out.append(alloc, ch) catch return s;
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                out.append(alloc, s[i]) catch return s;
            } else if (ch == quote) {
                quote = 0;
            }
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            out.append(alloc, ch) catch return s;
            i += 1;
            continue;
        }
        if ((i == 0 || !isIdentChar(s[i - 1])) && startsWithIgnoreCase(s[i..], "url(")) {
            let k = i + 4;
            while (k < s.len && isCssWs(s[k])) : (k += 1) {}
            if (k < s.len && s[k] != '"' && s[k] != '\'') {
                while (i < s.len) {
                    const uc = s[i];
                    out.append(alloc, uc) catch return s;
                    i += 1;
                    if (uc == '\\' && i < s.len) {
                        out.append(alloc, s[i]) catch return s;
                        i += 1;
                        continue;
                    }
                    if (uc == ')') break;
                }
                continue;
            }
        }
        if (i + 1 < s.len && ch == '/' && s[i + 1] == '*') {
            if (end_rel := std.mem.indexOf(u8, s[i + 2 ..], "*/")) {
                out.append(alloc, ' ') catch return s;
                i += 2 + end_rel + 2;
                continue;
            }
        }
        out.append(alloc, ch) catch return s;
        i += 1;
    }
    return trimCss(out.items);
}

fn isValidUrlIdentStart(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '-' || c >= 0x80;
}

fn isValidReferrerPolicyKw(s: []const u8): bool {
    return eqlIgnoreCase(s, "no-referrer") ||
        eqlIgnoreCase(s, "no-referrer-when-downgrade") ||
        eqlIgnoreCase(s, "same-origin") ||
        eqlIgnoreCase(s, "origin") ||
        eqlIgnoreCase(s, "strict-origin") ||
        eqlIgnoreCase(s, "origin-when-cross-origin") ||
        eqlIgnoreCase(s, "strict-origin-when-cross-origin") ||
        eqlIgnoreCase(s, "unsafe-url");
}

fn isValidUrlWithModifiers(s_raw: []const u8): bool {
    const s = trimCss(s_raw);
    if (s.len < 5 || !startsWithIgnoreCase(s, "url(") || s[s.len - 1] != ')') return false;
    const inner = trimCss(s[4 .. s.len - 1]);
    if (inner.len == 0) return true;

    // Unquoted <url>: cannot accept any <url-modifier>s (no unescaped whitespace, quotes, or parens).
    if (inner[0] != '"' && inner[0] != '\'') {
        let ui: usize = 0;
        while (ui < inner.len) : (ui += 1) {
            const c = inner[ui];
            if (c == '\\' && ui + 1 < inner.len) {
                ui += 1;
                continue;
            }
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '"' || c == '\'' || c == '(' || c == ')') {
                return false;
            }
        }
        return true;
    }

    // Quoted <url>: parse <string> then optional <url-modifier>*
    const q = inner[0];
    let i: usize = 1;
    let closed_q = false;
    while (i < inner.len) : (i += 1) {
        const c = inner[i];
        if (c == '\\' && i + 1 < inner.len) {
            i += 1;
            continue;
        }
        if (c == q) {
            i += 1;
            closed_q = true;
            break;
        }
    }
    if (!closed_q) return false;

    while (i < inner.len && (inner[i] == ' ' || inner[i] == '\t' || inner[i] == '\r' || inner[i] == '\n')) : (i += 1) {}
    if (i >= inner.len) return true;

    let has_cross_origin = false;
    let has_integrity = false;
    let has_referrer_policy = false;
    let seen_unk_names: [16][]const u8 = [""; 16];
    let seen_unk_is_fn: [16]bool = [false; 16];
    let seen_unk_count: usize = 0;

    while (i < inner.len) {
        while (i < inner.len && (inner[i] == ' ' || inner[i] == '\t' || inner[i] == '\r' || inner[i] == '\n')) : (i += 1) {}
        if (i >= inner.len) break;

        if (!isValidUrlIdentStart(inner[i])) return false;
        const name_start = i;
        while (i < inner.len && isIdentChar(inner[i])) : (i += 1) {}
        const mod_name = inner[name_start..i];
        if (mod_name.len == 0) return false;

        if (i < inner.len && inner[i] == '(') {
            const arg_start = i + 1;
            let p_depth: i32 = 1;
            let b_depth: i32 = 0;
            let c_depth: i32 = 0;
            let in_q: u8 = 0;
            i += 1;
            while (i < inner.len && p_depth > 0) : (i += 1) {
                const ch = inner[i];
                if (in_q != 0) {
                    if (ch == '\\' && i + 1 < inner.len) {
                        i += 1;
                    } else if (ch == in_q) {
                        in_q = 0;
                    }
                    continue;
                }
                if (ch == '"' || ch == '\'') {
                    in_q = ch;
                } else if (ch == '(') {
                    p_depth += 1;
                } else if (ch == ')') {
                    p_depth -= 1;
                    if (p_depth == 0) break;
                } else if (ch == '[') {
                    b_depth += 1;
                } else if (ch == ']') {
                    if (b_depth <= 0) return false;
                    b_depth -= 1;
                } else if (ch == '{') {
                    c_depth += 1;
                } else if (ch == '}') {
                    if (c_depth <= 0) return false;
                    c_depth -= 1;
                }
            }
            if (p_depth != 0 || b_depth != 0 || c_depth != 0 || in_q != 0 || i >= inner.len || inner[i] != ')') return false;
            const arg_raw = trimCss(inner[arg_start..i]);
            i += 1; // skip ')'

            // After ')' must be whitespace or end
            if (i < inner.len && inner[i] != ' ' && inner[i] != '\t' && inner[i] != '\r' && inner[i] != '\n') return false;

            if (eqlIgnoreCase(mod_name, "cross-origin")) {
                if (has_cross_origin) return false;
                if (!eqlIgnoreCase(arg_raw, "anonymous") && !eqlIgnoreCase(arg_raw, "use-credentials")) return false;
                has_cross_origin = true;
            } else if (eqlIgnoreCase(mod_name, "integrity")) {
                if (has_integrity) return false;
                if (!isQuotedString(arg_raw)) return false;
                // Ensure it is a single quoted string with no trailing tokens
                const iq = arg_raw[0];
                let k: usize = 1;
                while (k < arg_raw.len) : (k += 1) {
                    if (arg_raw[k] == '\\' && k + 1 < arg_raw.len) {
                        k += 1;
                        continue;
                    }
                    if (arg_raw[k] == iq) {
                        if (k + 1 != arg_raw.len) return false;
                        break;
                    }
                }
                has_integrity = true;
            } else if (eqlIgnoreCase(mod_name, "referrer-policy")) {
                if (has_referrer_policy) return false;
                if (!isValidReferrerPolicyKw(arg_raw)) return false;
                has_referrer_policy = true;
            } else {
                let ui: usize = 0;
                while (ui < seen_unk_count) : (ui += 1) {
                    if (seen_unk_is_fn[ui] && eqlIgnoreCase(seen_unk_names[ui], mod_name)) return false;
                }
                if (seen_unk_count < 16) {
                    seen_unk_names[seen_unk_count] = mod_name;
                    seen_unk_is_fn[seen_unk_count] = true;
                    seen_unk_count += 1;
                }
            }
        } else {
            // Ident-form modifier: must be followed by whitespace or end
            if (i < inner.len && inner[i] != ' ' && inner[i] != '\t' && inner[i] != '\r' && inner[i] != '\n') return false;
            let ui: usize = 0;
            while (ui < seen_unk_count) : (ui += 1) {
                if (!seen_unk_is_fn[ui] && eqlIgnoreCase(seen_unk_names[ui], mod_name)) return false;
            }
            if (seen_unk_count < 16) {
                seen_unk_names[seen_unk_count] = mod_name;
                seen_unk_is_fn[seen_unk_count] = false;
                seen_unk_count += 1;
            }
        }
    }
    return true;
}

fn isValidCssValueNative(vctx: CssValCtx, prop: []const u8, value: []const u8): bool {
    const raw_trimmed = trimCss(value);
    if (raw_trimmed.len == 0) return false;
    if (startsWith(prop, "--")) return prop.len > 2;
    const trimmed = stripCssComments(vctx.alloc, raw_trimmed);
    if (trimmed.len == 0) return false;

    const v_lower = toLowerAlloc(vctx.alloc, trimmed);
    if (inStringList(v_lower, SL_88[0..])) {
        return true;
    }
    if (std.mem.eql(u8, prop, "all")) return false;
    if (std.mem.eql(u8, v_lower, "bogus")) return false;
    if (containsFuncIgnoreCase(trimmed, "env") && !isValidEnvCalls(vctx.alloc, trimmed)) return false;
    if (hasDisallowedBraces(trimmed, v_lower)) return false;
    if (!containsFuncIgnoreCase(v_lower, "var") &&
        (containsFuncIgnoreCase(v_lower, "anchor") || containsFuncIgnoreCase(v_lower, "anchor-size"))) {
        if (!validateAllAnchorCallsInExpr(vctx, v_lower, isAnchorAllowedProp(prop), isAnchorSizeAllowedProp(prop))) {
            return false;
        }
    }

    if (std.mem.eql(u8, prop, "display")) {
        if (!containsStr(v_lower, "grid-lanes")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_display", v_lower)) {
                if (r) return true;
            }
        }
        return isValidDisplayFallback(vctx.alloc, v_lower);
    }
    if (std.mem.eql(u8, prop, "font")) return isValidFontShorthand(vctx, trimmed);
    if (std.mem.eql(u8, prop, "grid-template")) return isValidGridTemplateShorthand(vctx, trimmed);
    if (std.mem.eql(u8, prop, "grid-lanes")) return isValidGridLanesShorthand(vctx, trimmed);
    if (std.mem.eql(u8, prop, "grid")) return isValidGridShorthand(vctx, trimmed);

    if (std.mem.eql(u8, prop, "border-color") || std.mem.eql(u8, prop, "border-block-color") || std.mem.eql(u8, prop, "border-inline-color")) {
        const max_n: usize = if (std.mem.eql(u8, prop, "border-color")) 4 else 2;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1 || toks.len > max_n) return false;
        for (t of toks) {
            if (!isValidColor(vctx, t)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "border-block") || std.mem.eql(u8, prop, "border-block-start") || std.mem.eql(u8, prop, "border-block-end") ||
        std.mem.eql(u8, prop, "border-inline") || std.mem.eql(u8, prop, "border-inline-start") || std.mem.eql(u8, prop, "border-inline-end")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1 || toks.len > 3) return false;
        let has_w = false;
        let has_s = false;
        let has_c = false;
        for (t of toks) {
            const tl = toLowerAlloc(vctx.alloc, t);
            if (!has_s && inStringList(tl, LINE_STYLE_KW[0..])) { has_s = true; continue; }
            if (!has_w && (std.mem.eql(u8, tl, "thin") || std.mem.eql(u8, tl, "medium") || std.mem.eql(u8, tl, "thick") || std.mem.eql(u8, tl, "hairline") ||
                (!containsStr(tl, "%") && isValidLenPct(vctx, tl, false)))) {
                has_w = true;
                continue;
            }
            if (!has_c && isValidColor(vctx, t)) { has_c = true; continue; }
            return false;
        }
        return true;
    }

    if (startsWithIgnoreCase(trimmed, "env(") && splitCssTokens(vctx.alloc, trimmed).len == 1) {
        return isValidEnvCalls(vctx.alloc, trimmed);
    }
    if (containsFuncIgnoreCase(trimmed, "var")) {
        return isValidCustomDeclValue(trimmed, false);
    }
    if (containsFuncIgnoreCase(trimmed, "inherit")) {
        return isValidCustomDeclValue(trimmed, false) && isValidInheritCalls(trimmed);
    }
    if (containsFuncIgnoreCase(trimmed, "random-item")) {
        if (!isValidCustomDeclValue(trimmed, false)) return false;
        if (startsWithIgnoreCase(trimmed, "random-item(") && splitCssTokens(vctx.alloc, trimmed).len == 1) {
            return isValidRandomItemCall(vctx.alloc, trimmed);
        }
        return true;
    }
    if (containsFuncIgnoreCase(trimmed, "random")) {
        if (!isValidCustomDeclValue(trimmed, false)) return false;
        if (startsWithIgnoreCase(trimmed, "random(") && splitCssTokens(vctx.alloc, trimmed).len == 1) {
            return isValidRandomCall(trimmed);
        }
        return true;
    }
    if (containsFuncIgnoreCase(trimmed, "ident")) {
        return isValidCustomDeclValue(trimmed, false) && isValidIdentFnCalls(trimmed);
    }
    if (containsFuncIgnoreCase(trimmed, "attr") && !std.mem.eql(u8, prop, "content")) {
        return isValidCustomDeclValueEx(trimmed, false, true) && isValidAttrCalls(trimmed);
    }
    if (containsFuncIgnoreCase(trimmed, "if")) {
        return isValidCustomDeclValue(trimmed, false);
    }
    if (!startsWith(prop, "--") && containsStr(trimmed, "%") &&
        !containsFuncIgnoreCase(trimmed, "var") && !containsFuncIgnoreCase(trimmed, "env") && !containsFuncIgnoreCase(trimmed, "attr")) {
        let mi: usize = 0;
        while (mi < trimmed.len) : (mi += 1) {
            if ((mi == 0 || !isIdentChar(trimmed[mi - 1])) && isAlpha(trimmed[mi])) {
                let me = mi;
                while (me < trimmed.len && (isAlpha(trimmed[me]) || trimmed[me] == '-')) : (me += 1) {}
                if (me < trimmed.len && trimmed[me] == '(') {
                    const mfn = trimmed[mi..me];
                    if (eqlIgnoreCase(mfn, "calc") || eqlIgnoreCase(mfn, "min") || eqlIgnoreCase(mfn, "max") ||
                        eqlIgnoreCase(mfn, "clamp") || eqlIgnoreCase(mfn, "abs") || eqlIgnoreCase(mfn, "round") ||
                        eqlIgnoreCase(mfn, "mod") || eqlIgnoreCase(mfn, "rem")) {
                        let md: i32 = 1;
                        let mj: usize = me + 1;
                        while (mj < trimmed.len && md > 0) : (mj += 1) {
                            if (trimmed[mj] == '(') md += 1
                            else if (trimmed[mj] == ')') md -= 1;
                        }
                        if (md == 0) {
                            const mcall = trimmed[mi..mj];
                            if (containsStr(mcall, "%")) {
                                const mres = checkMathExprDim(vctx.alloc, mcall);
                                if (mres.ok && (mres.dim == .angle || mres.dim == .time || mres.dim == .freq || mres.dim == .res)) {
                                    return false;
                                }
                            }
                            mi = mj - 1;
                        }
                    }
                }
            }
        }
    }

    if (std.mem.eql(u8, prop, "color") || std.mem.eql(u8, prop, "background-color") ||
        (endsWith(prop, "-color") && !std.mem.eql(u8, prop, "outline-color") && !std.mem.eql(u8, prop, "caret-color") &&
         !std.mem.eql(u8, prop, "accent-color") && !std.mem.eql(u8, prop, "scrollbar-color") && !std.mem.eql(u8, prop, "box-shadow-color"))) {
        return isValidColor(vctx, trimmed);
    }
    if (std.mem.eql(u8, prop, "scrollbar-color")) {
        if (std.mem.eql(u8, v_lower, "auto")) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        return toks.len == 2 && isValidColor(vctx, toks[0]) && isValidColor(vctx, toks[1]);
    }
    if (std.mem.eql(u8, prop, "font-display")) {
        return inStringList(v_lower, SL_89[0..]);
    }

    if (std.mem.eql(u8, prop, "position")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_position", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "visibility")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_visibility", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "box-sizing")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_box_sizing", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "text-align")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_text_align", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "word-break")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_word_break", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "overflow-wrap") || std.mem.eql(u8, prop, "word-wrap")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_overflow_wrap", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "flex-direction")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_flex_direction", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "flex-wrap")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) {
            return std.mem.eql(u8, toks[0], "nowrap") || std.mem.eql(u8, toks[0], "wrap") ||
                std.mem.eql(u8, toks[0], "wrap-reverse") || std.mem.eql(u8, toks[0], "balance");
        }
        if (toks.len == 2) {
            const has_bal = std.mem.eql(u8, toks[0], "balance") || std.mem.eql(u8, toks[1], "balance");
            const other = if (std.mem.eql(u8, toks[0], "balance")) toks[1] else toks[0];
            return has_bal && (std.mem.eql(u8, other, "wrap") || std.mem.eql(u8, other, "wrap-reverse"));
        }
        return false;
    } else if (std.mem.eql(u8, prop, "flex-line-count")) {
        return std.mem.eql(u8, v_lower, "none") || (v_lower.len > 0 && v_lower[0] >= '1' && v_lower[0] <= '9' && isNonNegInt(v_lower));
    } else if (std.mem.eql(u8, prop, "grid-lanes-direction")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "normal")) return true;
        let has_axis = false;
        let has_fill = false;
        let has_track = false;
        for (tk of toks) {
            if (std.mem.eql(u8, tk, "row") || std.mem.eql(u8, tk, "column")) {
                if (has_axis) return false;
                has_axis = true;
            } else if (std.mem.eql(u8, tk, "fill-reverse")) {
                if (has_fill) return false;
                has_fill = true;
            } else if (std.mem.eql(u8, tk, "track-reverse")) {
                if (has_track) return false;
                has_track = true;
            } else {
                return false;
            }
        }
        return toks.len > 0;
    } else if (std.mem.eql(u8, prop, "pointer-events")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_pointer_events", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "user-select")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_user_select", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "resize")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_resize", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "list-style-position")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_list_style_position", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "writing-mode")) {
        if (inStringList(v_lower, SL_90[0..])) return true;
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_writing_mode", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "direction")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_direction", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "unicode-bidi")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_unicode_bidi", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "float")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_float", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "clear")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_clear", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "content-visibility")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_content_visibility", v_lower)) return r;
    } else if (std.mem.eql(u8, prop, "isolation")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_isolation", v_lower)) return r;
    }

    if (allowed := lookupKeywordCssProp(prop)) {
        return inStringList(v_lower, allowed);
    }

    if (std.mem.eql(u8, prop, "overflow")) {
        if (r := callGlobalBool1Int(vctx, "__capsurf_is_valid_css_overflow", v_lower, 2)) return r;
        const parts = splitCssTokens(vctx.alloc, v_lower);
        if (parts.len < 1 || parts.len > 2) return false;
        for (p of parts) {
            if (!inStringList(p, OVERFLOW_KW[0..])) return false;
        }
        return true;
    }

    if (std.mem.eql(u8, prop, "margin-top") || std.mem.eql(u8, prop, "margin-right") || std.mem.eql(u8, prop, "margin-bottom") || std.mem.eql(u8, prop, "margin-left") ||
        std.mem.eql(u8, prop, "margin-block-start") || std.mem.eql(u8, prop, "margin-block-end") || std.mem.eql(u8, prop, "margin-inline-start") || std.mem.eql(u8, prop, "margin-inline-end")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        return toks.len == 1 && (std.mem.eql(u8, toks[0], "auto") || isValidLenPct(vctx, toks[0], true));
    }
    if (std.mem.eql(u8, prop, "margin") || std.mem.eql(u8, prop, "margin-block") || std.mem.eql(u8, prop, "margin-inline")) {
        if (std.mem.eql(u8, prop, "margin") && !containsFuncIgnoreCase(v_lower, "anchor") && !containsFuncIgnoreCase(v_lower, "anchor-size")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_margin_shorthand", v_lower)) return r;
        }
        const max_n: usize = if (std.mem.eql(u8, prop, "margin")) 4 else 2;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > max_n) return false;
        for (t of toks) {
            if (!std.mem.eql(u8, t, "auto") && !isValidLenPct(vctx, t, true)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "padding-top") || std.mem.eql(u8, prop, "padding-right") || std.mem.eql(u8, prop, "padding-bottom") || std.mem.eql(u8, prop, "padding-left") ||
        std.mem.eql(u8, prop, "padding-block-start") || std.mem.eql(u8, prop, "padding-block-end") || std.mem.eql(u8, prop, "padding-inline-start") || std.mem.eql(u8, prop, "padding-inline-end")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        return toks.len == 1 && isValidLenPct(vctx, toks[0], false);
    }
    if (std.mem.eql(u8, prop, "padding") || std.mem.eql(u8, prop, "padding-block") || std.mem.eql(u8, prop, "padding-inline")) {
        if (std.mem.eql(u8, prop, "padding")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_padding_shorthand", v_lower)) return r;
        }
        const max_n: usize = if (std.mem.eql(u8, prop, "padding")) 4 else 2;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > max_n) return false;
        for (t of toks) {
            if (!isValidLenPct(vctx, t, false)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "width") || std.mem.eql(u8, prop, "height") || std.mem.eql(u8, prop, "min-width") || std.mem.eql(u8, prop, "min-height") ||
        std.mem.eql(u8, prop, "max-width") || std.mem.eql(u8, prop, "max-height") || std.mem.eql(u8, prop, "block-size") || std.mem.eql(u8, prop, "inline-size") ||
        std.mem.eql(u8, prop, "min-block-size") || std.mem.eql(u8, prop, "min-inline-size") || std.mem.eql(u8, prop, "max-block-size") || std.mem.eql(u8, prop, "max-inline-size")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        const is_max = startsWith(prop, "max-");
        if (if (is_max) std.mem.eql(u8, t, "none") else std.mem.eql(u8, t, "auto")) return true;
        if (std.mem.eql(u8, t, "min-content") || std.mem.eql(u8, t, "max-content") || std.mem.eql(u8, t, "fit-content") || std.mem.eql(u8, t, "stretch")) return true;
        if (startsWith(t, "fit-content(")) return true;
        if (startsWith(t, "calc-size(")) return isValidCalcSize(vctx, prop, t);
        return isValidLenPct(vctx, t, false);
    }
    if (std.mem.eql(u8, prop, "orphans") || std.mem.eql(u8, prop, "widows")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (startsWithAnyFuncIgnoreCase(t, SL_91[0..])) return true;
        return isPositiveInt(t);
    }
    if (std.mem.eql(u8, prop, "flow-tolerance")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        if (std.mem.eql(u8, toks[0], "normal") || std.mem.eql(u8, toks[0], "infinite")) return true;
        return isValidLenPct(vctx, toks[0], false);
    }
    if (std.mem.eql(u8, prop, "grid-template-columns") || std.mem.eql(u8, prop, "grid-template-rows")) {
        return isValidGridTemplateTracks(vctx, v_lower);
    }
    if (std.mem.eql(u8, prop, "font-family")) {
        return isValidFontFamilyList(vctx, v_lower);
    }
    if (std.mem.eql(u8, prop, "transform-origin-z")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        return toks.len == 1 && !containsStr(toks[0], "%") && isValidLenPct(vctx, toks[0], true);
    }
    if (std.mem.eql(u8, prop, "reading-flow")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        return toks.len == 1 && inStringList(toks[0], SL_92[0..]);
    }
    if (std.mem.eql(u8, prop, "reading-order")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (isSignedInt(t) || startsWithIgnoreCase(t, "var(") || startsWithIgnoreCase(t, "env(")) return true;
        if (startsWithAnyFuncIgnoreCase(t, SL_93[0..]) && isValidCalcSyntax(vctx, t)) {
            return !containsUnitToken(t);
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "anchor-name")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        const parts = splitTopLevelComma(vctx.alloc, v_lower);
        if (parts.len == 0) return false;
        for (p of parts) {
            if (!isValidDashedIdent(p)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "position-anchor")) {
        if (std.mem.eql(u8, v_lower, "normal") || std.mem.eql(u8, v_lower, "none") || std.mem.eql(u8, v_lower, "auto")) return true;
        return isValidDashedIdent(v_lower);
    }
    if (std.mem.eql(u8, prop, "text-box-edge")) {
        if (std.mem.eql(u8, v_lower, "auto")) return true;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        const E0: [5][]const u8 = ["text", "cap", "ex", "ideographic", "ideographic-ink"];
        const E1: [4][]const u8 = ["text", "alphabetic", "ideographic", "ideographic-ink"];
        if (toks.len == 1) return inStringList(toks[0], E0[0..]);
        if (toks.len == 2) return inStringList(toks[0], E0[0..]) && inStringList(toks[1], E1[0..]);
        return false;
    }
    if (std.mem.eql(u8, prop, "text-box-trim")) {
        return inStringList(v_lower, SL_94[0..]);
    }
    if (std.mem.eql(u8, prop, "tab-size")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (startsWithIgnoreCase(t, "var(") || startsWithIgnoreCase(t, "env(")) return true;
        if (startsWithAnyFuncIgnoreCase(t, SL_95[0..])) {
            if (containsStr(t, "%")) return false;
            if (containsUnitToken(t)) return isValidLenPct(vctx, t, false);
            return isValidCalcSyntax(vctx, t);
        }
        if (isPlainNumber(t)) return isNonNegNumber(t) && !startsWith(t, "-");
        if (containsStr(t, "%") && !containsFuncIgnoreCase(t, "var") && !containsFuncIgnoreCase(t, "env")) return false;
        return isValidLenPct(vctx, t, false);
    }
    if (std.mem.eql(u8, prop, "letter-spacing") || std.mem.eql(u8, prop, "word-spacing")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        return toks.len == 1 && (std.mem.eql(u8, toks[0], "normal") || isValidLenPct(vctx, toks[0], true));
    }
    if (std.mem.eql(u8, prop, "opacity")) {
        if (hasInvalidCalcUnitMix(vctx.alloc, v_lower)) return false;
        const has_prog = containsFuncIgnoreCase(v_lower, "progress");
        if (!has_prog) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_opacity", v_lower)) return r;
        }
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (startsWithIgnoreCase(t, "var(") || startsWithIgnoreCase(t, "env(")) return true;
        if (startsWithAnyFuncIgnoreCase(t, SL_96[0..])) {
            if (!isValidCalcSyntax(vctx, t)) return false;
            if (has_prog) {
                const mres = checkMathExprDim(vctx.alloc, t);
                return mres.ok && (mres.dim == .number || mres.dim == .pct || mres.dim == .unknown);
            }
            if (containsNonPctUnitToken(t)) return false;
            return true;
        }
        if (endsWith(t, "%")) return isPlainNumber(t[0 .. t.len - 1]);
        return isPlainNumber(t);
    }
    if (std.mem.eql(u8, prop, "zoom")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (std.mem.eql(u8, t, "normal") || startsWithIgnoreCase(t, "var(") || startsWithIgnoreCase(t, "env(")) return true;
        if (startsWithAnyFuncIgnoreCase(t, SL_97[0..])) {
            if (!isValidCalcSyntax(vctx, t)) return false;
            if (containsUnitToken(t) && !containsFuncIgnoreCase(t, "sign")) return false;
            return true;
        }
        if (startsWith(t, "-")) return false;
        if (endsWith(t, "%")) return isPlainNumber(t[0 .. t.len - 1]);
        return isPlainNumber(t);
    }
    if (std.mem.eql(u8, prop, "font-feature-settings")) {
        if (std.mem.eql(u8, v_lower, "normal")) return true;
        const items = splitTopLevelComma(vctx.alloc, trimmed);
        if (items.len == 0) return false;
        for (it of items) {
            const toks = splitCssTokens(vctx.alloc, it);
            if (toks.len < 1 || toks.len > 2) return false;
            const tag = toks[0];
            if (!isQuotedString(tag)) return false;
            // Check 4 printable ASCII chars (handling basic escapes)
            let inner = tag[1 .. tag.len - 1];
            let char_cnt: usize = 0;
            let k: usize = 0;
            while (k < inner.len) {
                if (inner[k] == '\\' && k + 1 < inner.len) {
                    k += 1;
                    if (isHexDigit(inner[k])) {
                        while (k < inner.len && isHexDigit(inner[k])) : (k += 1) {}
                        if (k < inner.len && isCssWs(inner[k])) k += 1;
                    } else {
                        k += 1;
                    }
                    char_cnt += 1;
                } else {
                    if (inner[k] < 0x20 || inner[k] > 0x7e) return false;
                    char_cnt += 1;
                    k += 1;
                }
            }
            if (char_cnt != 4) return false;
            if (toks.len == 2) {
                const val = toLowerAlloc(vctx.alloc, toks[1]);
                if (!std.mem.eql(u8, val, "on") && !std.mem.eql(u8, val, "off") && !isNonNegInt(val)) {
                    if (startsWithAnyFuncIgnoreCase(val, SL_98[0..])) {
                        if (!isValidCalcSyntax(vctx, toks[1])) return false;
                    } else if (!startsWithIgnoreCase(val, "var(") && !startsWithIgnoreCase(val, "env(")) {
                        return false;
                    }
                }
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "border-radius")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_border_radius", v_lower)) return r;
        const parts = splitTopLevelSlash(vctx.alloc, v_lower);
        if (parts.len > 2) return false;
        for (part of parts) {
            const toks = splitCssTokens(vctx.alloc, part);
            if (toks.len < 1 || toks.len > 4) return false;
            for (t of toks) {
                if (!isValidLenPct(vctx, t, false)) return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "border-top-left-radius") || std.mem.eql(u8, prop, "border-top-right-radius") ||
        std.mem.eql(u8, prop, "border-bottom-right-radius") || std.mem.eql(u8, prop, "border-bottom-left-radius") ||
        std.mem.eql(u8, prop, "border-start-start-radius") || std.mem.eql(u8, prop, "border-start-end-radius") ||
        std.mem.eql(u8, prop, "border-end-start-radius") || std.mem.eql(u8, prop, "border-end-end-radius")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_border_corner_radius", v_lower)) return r;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 2) return false;
        for (t of toks) {
            if (!isValidLenPct(vctx, t, false)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "border-top-radius") || std.mem.eql(u8, prop, "border-right-radius") ||
        std.mem.eql(u8, prop, "border-bottom-radius") || std.mem.eql(u8, prop, "border-left-radius") ||
        std.mem.eql(u8, prop, "border-block-start-radius") || std.mem.eql(u8, prop, "border-block-end-radius") ||
        std.mem.eql(u8, prop, "border-inline-start-radius") || std.mem.eql(u8, prop, "border-inline-end-radius")) {
        const slash_parts = splitTopLevelSlash(vctx.alloc, v_lower);
        if (slash_parts.len > 2) return false;
        for (sp of slash_parts) {
            const toks = splitCssTokens(vctx.alloc, sp);
            if (toks.len < 1 || toks.len > 2) return false;
            for (t of toks) {
                if (!isValidLenPct(vctx, t, false)) return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "border-width") || std.mem.eql(u8, prop, "border-block-width") || std.mem.eql(u8, prop, "border-inline-width") ||
        std.mem.eql(u8, prop, "border-top-width") || std.mem.eql(u8, prop, "border-right-width") || std.mem.eql(u8, prop, "border-bottom-width") || std.mem.eql(u8, prop, "border-left-width") ||
        std.mem.eql(u8, prop, "border-block-start-width") || std.mem.eql(u8, prop, "border-block-end-width") || std.mem.eql(u8, prop, "border-inline-start-width") || std.mem.eql(u8, prop, "border-inline-end-width")) {
        const max_n: i32 = if (std.mem.eql(u8, prop, "border-width")) 4 else if (std.mem.eql(u8, prop, "border-block-width") || std.mem.eql(u8, prop, "border-inline-width")) 2 else 1;
        if (hasInvalidCalcUnitMix(vctx.alloc, v_lower)) return false;
        if ((startsWithAnyFuncIgnoreCase(v_lower, SL_2[0..]) || startsWithIgnoreCase(v_lower, "abs(") || startsWithIgnoreCase(v_lower, "sign(")) &&
            !containsUnitToken(v_lower) && !containsFuncIgnoreCase(v_lower, "var") && !containsFuncIgnoreCase(v_lower, "env") && !containsFuncIgnoreCase(v_lower, "attr")) {
            return false;
        }
        if (!containsStr(v_lower, "hairline")) {
            if (r := callGlobalBool1Int(vctx, "__capsurf_is_valid_css_border_width", v_lower, max_n)) return r;
        }
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > @as(usize, @intCast(max_n))) return false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "thin") || std.mem.eql(u8, t, "medium") || std.mem.eql(u8, t, "thick") || std.mem.eql(u8, t, "hairline")) continue;
            if (containsStr(t, "%") && !containsFuncIgnoreCase(t, "var") && !containsFuncIgnoreCase(t, "env")) return false;
            if (!isValidLenPct(vctx, t, false)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "border-shape")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1 || toks.len > 4) return false;
        const BBOX: [8][]const u8 = ["content-box", "padding-box", "border-box", "margin-box", "fill-box", "stroke-box", "view-box", "half-border-box"];
        let idx: usize = 0;
        let shape_cnt: usize = 0;
        while (idx < toks.len) {
            if (shape_cnt >= 2) return false;
            const sh = toks[idx];
            if (startsWithIgnoreCase(sh, "url(") || !isValidShape(vctx, sh)) return false;
            shape_cnt += 1;
            idx += 1;
            if (idx < toks.len && inStringListIgnoreCase(toks[idx], BBOX[0..])) idx += 1;
        }
        return shape_cnt >= 1 && idx == toks.len;
    }
    if (std.mem.eql(u8, prop, "clip-path") || std.mem.eql(u8, prop, "shape-outside")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0 || toks.len > 2) return false;
        if (std.mem.eql(u8, prop, "shape-outside") && toks.len == 1 && isValidGradientFuncPrefix(toks[0])) return true;
        const CLIP_GBOX: [7][]const u8 = ["content-box", "padding-box", "border-box", "margin-box", "fill-box", "stroke-box", "view-box"];
        const SHAPE_GBOX: [4][]const u8 = ["content-box", "padding-box", "border-box", "margin-box"];
        const gbox = if (std.mem.eql(u8, prop, "clip-path")) CLIP_GBOX[0..] else SHAPE_GBOX[0..];
        let has_shape = false;
        let has_box = false;
        for (tk of toks) {
            const tl = toLowerAlloc(vctx.alloc, tk);
            if (inStringList(tl, gbox)) {
                if (has_box) return false;
                has_box = true;
            } else if (isValidShape(vctx, tk)) {
                if (has_shape || (toks.len > 1 && startsWith(tl, "url("))) return false;
                has_shape = true;
            } else {
                return false;
            }
        }
        return has_shape || has_box;
    }
    if (std.mem.eql(u8, prop, "font-weight")) {
        if (hasInvalidCalcUnitMix(vctx.alloc, v_lower)) return false;
        if (containsStr(v_lower, "%") && !containsFuncIgnoreCase(v_lower, "var") && !containsFuncIgnoreCase(v_lower, "env")) return false;
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_font_weight", v_lower)) return r;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        return isValidFontWeightSimple(vctx, toks[0]);
    }
    if (std.mem.eql(u8, prop, "line-height")) {
        if (containsStr(v_lower, "/") && hasCalcDivByDimension(v_lower)) {
            const toks = splitCssTokens(vctx.alloc, v_lower);
            if (toks.len != 1) return false;
            const t = toks[0];
            if (!isValidCalcSyntax(vctx, t)) return false;
            const mres = checkMathExprDim(vctx.alloc, t);
            return mres.ok && (mres.is_opaque || mres.dim == .number || mres.dim == .length || mres.dim == .pct || mres.dim == .length_pct);
        }
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_line_height", v_lower)) return r;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (std.mem.eql(u8, t, "normal")) return true;
        if (isPlainNumber(t)) return isNonNegNumber(t) && !startsWith(t, "-");
        return isValidLenPct(vctx, t, false);
    }
    if (std.mem.eql(u8, prop, "border-style") || std.mem.eql(u8, prop, "border-block-style") || std.mem.eql(u8, prop, "border-inline-style") ||
        std.mem.eql(u8, prop, "border-top-style") || std.mem.eql(u8, prop, "border-right-style") || std.mem.eql(u8, prop, "border-bottom-style") || std.mem.eql(u8, prop, "border-left-style") ||
        std.mem.eql(u8, prop, "border-block-start-style") || std.mem.eql(u8, prop, "border-block-end-style") || std.mem.eql(u8, prop, "border-inline-start-style") || std.mem.eql(u8, prop, "border-inline-end-style") ||
        std.mem.eql(u8, prop, "outline-style")) {
        const max_n: i32 = if (std.mem.eql(u8, prop, "border-style")) 4 else if (std.mem.eql(u8, prop, "border-block-style") || std.mem.eql(u8, prop, "border-inline-style")) 2 else 1;
        if (std.mem.eql(u8, prop, "outline-style")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_outline_style", v_lower)) return r;
        } else {
            if (r := callGlobalBool1Int(vctx, "__capsurf_is_valid_css_border_style", v_lower, max_n)) return r;
        }
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > @as(usize, @intCast(max_n))) return false;
        for (t of toks) {
            if (std.mem.eql(u8, prop, "outline-style")) {
                if (std.mem.eql(u8, t, "auto") || (!std.mem.eql(u8, t, "hidden") && inStringList(t, LINE_STYLE_KW[0..]))) continue;
                return false;
            }
            if (!inStringList(t, LINE_STYLE_KW[0..])) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "outline-width") || std.mem.eql(u8, prop, "column-rule-width") || std.mem.eql(u8, prop, "row-rule-width") || std.mem.eql(u8, prop, "rule-width")) {
        if (r := callGlobalBool1Int(vctx, "__capsurf_is_valid_css_border_width", v_lower, 1)) return r;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (std.mem.eql(u8, t, "thin") || std.mem.eql(u8, t, "medium") || std.mem.eql(u8, t, "thick")) return true;
        if (containsStr(t, "%") && !containsFuncIgnoreCase(t, "var") && !containsFuncIgnoreCase(t, "env")) return false;
        return isValidLenPct(vctx, t, false);
    }
    if (std.mem.eql(u8, prop, "background-repeat") || std.mem.eql(u8, prop, "mask-repeat")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_bg_repeat", v_lower)) return r;
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        const SINGLE: [6][]const u8 = ["repeat-x", "repeat-y", "repeat", "space", "round", "no-repeat"];
        const PAIR: [4][]const u8 = ["repeat", "space", "round", "no-repeat"];
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len == 1) { if (!inStringList(toks[0], SINGLE[0..])) return false; }
            else if (toks.len == 2) { if (!inStringList(toks[0], PAIR[0..]) || !inStringList(toks[1], PAIR[0..])) return false; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "mask-mode") || std.mem.eql(u8, prop, "mask-clip") || std.mem.eql(u8, prop, "mask-origin")) {
        const MODE_KW: [3][]const u8 = ["alpha", "luminance", "match-source"];
        const CLIP_KW: [7][]const u8 = ["border-box", "padding-box", "content-box", "fill-box", "stroke-box", "view-box", "no-clip"];
        const ORIG_KW: [6][]const u8 = ["border-box", "padding-box", "content-box", "fill-box", "stroke-box", "view-box"];
        const allowed = if (std.mem.eql(u8, prop, "mask-mode")) MODE_KW[0..] else if (std.mem.eql(u8, prop, "mask-clip")) CLIP_KW[0..] else ORIG_KW[0..];
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len != 1 || !inStringList(toks[0], allowed)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "background-attachment") || std.mem.eql(u8, prop, "background-clip") || std.mem.eql(u8, prop, "background-origin")) {
        if (std.mem.eql(u8, prop, "background-clip")) {
            const BC_SINGLE: [5][]const u8 = ["border-box", "padding-box", "content-box", "border-area", "text"];
            const layers = splitTopLevelComma(vctx.alloc, v_lower);
            for (layer of layers) {
                const toks = splitCssTokens(vctx.alloc, layer);
                if (toks.len == 1) { if (!inStringList(toks[0], BC_SINGLE[0..])) return false; }
                else if (toks.len == 2) {
                    if (!((std.mem.eql(u8, toks[0], "border-area") && std.mem.eql(u8, toks[1], "text")) ||
                          (std.mem.eql(u8, toks[0], "text") && std.mem.eql(u8, toks[1], "border-area")))) return false;
                } else return false;
            }
            return true;
        }
        const ATT_KW: [3][]const u8 = ["scroll", "fixed", "local"];
        const BOX_KW: [3][]const u8 = ["border-box", "padding-box", "content-box"];
        const allowed = if (std.mem.eql(u8, prop, "background-attachment")) ATT_KW[0..] else BOX_KW[0..];
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len != 1 || !inStringList(toks[0], allowed)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "flex-grow") || std.mem.eql(u8, prop, "flex-shrink")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (!startsWithAnyFuncIgnoreCase(t, SL_99[0..])) {
            if (!isNonNegNumber(t) || startsWith(t, "-")) return false;
        }
        if (!containsFuncIgnoreCase(v_lower, "sign") && !containsFuncIgnoreCase(v_lower, "progress") && !containsIgnoreCase(v_lower, "sibling-")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_flex_number", v_lower)) return r;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "order")) {
        if (!containsFuncIgnoreCase(v_lower, "sibling-index") && !containsFuncIgnoreCase(v_lower, "sibling-count") && !containsFuncIgnoreCase(v_lower, "progress")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_order", v_lower)) return r;
        }
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        if (startsWithIgnoreCase(toks[0], "sibling-index(") || startsWithIgnoreCase(toks[0], "sibling-count(")) {
            const mres = checkMathExprDim(vctx.alloc, toks[0]);
            return mres.ok && mres.dim == .number;
        }
        if (isRotateNum(toks[0])) return true;
        return isSignedInt(toks[0]);
    }
    if (std.mem.eql(u8, prop, "flex-basis")) {
        if (!startsWith(v_lower, "calc-size(")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_flex_basis", v_lower)) return r;
        }
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (inStringList(t, SL_101[0..])) return true;
        if (startsWith(t, "fit-content(")) return true;
        if (startsWith(t, "calc-size(")) return isValidCalcSize(vctx, prop, t);
        if (startsWith(t, "anchor(") || startsWith(t, "anchor-size(")) return false;
        return isValidLenPct(vctx, t, false);
    }
    if (std.mem.eql(u8, prop, "row-gap") || std.mem.eql(u8, prop, "column-gap") || std.mem.eql(u8, prop, "grid-row-gap") || std.mem.eql(u8, prop, "grid-column-gap") || std.mem.eql(u8, prop, "gap") || std.mem.eql(u8, prop, "grid-gap")) {
        const max_n: i32 = if (std.mem.eql(u8, prop, "gap") || std.mem.eql(u8, prop, "grid-gap")) 2 else 1;
        if (r := callGlobalBool1Int(vctx, "__capsurf_is_valid_css_gap", v_lower, max_n)) return r;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > @as(usize, @intCast(max_n))) return false;
        for (t of toks) {
            if (!std.mem.eql(u8, t, "normal") && !isValidLenPct(vctx, t, false)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "top") || std.mem.eql(u8, prop, "right") || std.mem.eql(u8, prop, "bottom") || std.mem.eql(u8, prop, "left") ||
        std.mem.eql(u8, prop, "inset-block-start") || std.mem.eql(u8, prop, "inset-block-end") || std.mem.eql(u8, prop, "inset-inline-start") || std.mem.eql(u8, prop, "inset-inline-end") ||
        std.mem.eql(u8, prop, "inset") || std.mem.eql(u8, prop, "inset-block") || std.mem.eql(u8, prop, "inset-inline")) {
        const max_n: i32 = if (std.mem.eql(u8, prop, "inset")) 4 else if (std.mem.eql(u8, prop, "inset-block") || std.mem.eql(u8, prop, "inset-inline")) 2 else 1;
        if (!containsFuncIgnoreCase(v_lower, "anchor") && !containsFuncIgnoreCase(v_lower, "anchor-size") &&
            !containsFuncIgnoreCase(v_lower, "sibling-index") && !containsFuncIgnoreCase(v_lower, "sibling-count")) {
            if (r := callGlobalBool1Int(vctx, "__capsurf_is_valid_css_inset", v_lower, max_n)) return r;
        }
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > @as(usize, @intCast(max_n))) return false;
        for (t of toks) {
            if (!std.mem.eql(u8, t, "auto") && !isValidLenPct(vctx, t, true)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "z-index")) {
        const z_src0 = if (containsFuncIgnoreCase(v_lower, "sign")) replaceValidSignForZIndex(vctx, v_lower) else v_lower;
        let z_src = z_src0;
        if (containsWordIgnoreCase(z_src0, "none")) {
            if (cleaned := stripValidClampNone(vctx.alloc, z_src0, "0")) {
                z_src = cleaned;
            } else {
                return false;
            }
        }
        const z_has_unit_div = containsStr(z_src, "/") && hasCalcDivByDimension(z_src);
        if (!z_has_unit_div &&
            !containsFuncIgnoreCase(z_src, "sibling-index") &&
            !containsFuncIgnoreCase(z_src, "sibling-count")) {
            const z_arg = padRoundDefaultStep(vctx.alloc, z_src);
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_z_index", z_arg)) return r;
        }
        const toks = splitCssTokens(vctx.alloc, z_src);
        if (toks.len != 1) return false;
        if (std.mem.eql(u8, toks[0], "auto")) return true;
        if (z_has_unit_div || containsFuncIgnoreCase(toks[0], "sibling-index") || containsFuncIgnoreCase(toks[0], "sibling-count")) {
            if (!isValidCalcSyntax(vctx, toks[0])) return false;
            const mres = checkMathExprDim(vctx.alloc, toks[0]);
            return mres.ok && (mres.is_opaque || mres.dim == .number);
        }
        if (startsWithAnyFuncIgnoreCase(toks[0], SL_102[0..])) return true;
        return isSignedInt(toks[0]);
    }
    if (std.mem.eql(u8, prop, "vertical-align")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 3) return false;
        const AB: [12][]const u8 = ["baseline", "text-bottom", "alphabetic", "ideographic", "middle", "central", "mathematical", "text-top", "top", "center", "bottom", "hanging"];
        let seen_bs = false;
        let seen_bsh = false;
        let seen_ab = false;
        for (t of toks) {
            if (containsStr(t, ",")) return false;
            if (std.mem.eql(u8, t, "first") || std.mem.eql(u8, t, "last")) {
                if (seen_bs) return false; seen_bs = true;
            } else if (std.mem.eql(u8, t, "sub") || std.mem.eql(u8, t, "super") || isValidLenPct(vctx, t, true)) {
                if (seen_bsh) return false; seen_bsh = true;
            } else if (inStringList(t, AB[0..])) {
                if (seen_ab) return false; seen_ab = true;
            } else {
                return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "columns")) {
        const slash_parts = splitTopLevelSlash(vctx.alloc, v_lower);
        if (slash_parts.len > 2) return false;
        const lhs = splitCssTokens(vctx.alloc, slash_parts[0]);
        if (lhs.len < 1 || lhs.len > 2) return false;
        let seen_cnt = false;
        let seen_w = false;
        let auto_cnt: usize = 0;
        for (t of lhs) {
            if (std.mem.eql(u8, t, "auto")) {
                auto_cnt += 1;
            } else if (isPositiveInt(t) || (startsWithAnyFuncIgnoreCase(t, SL_103[0..]) && !containsUnitToken(t))) {
                if (seen_cnt) return false;
                seen_cnt = true;
            } else if (!endsWith(t, "%") && isValidLenPct(vctx, t, false)) {
                if (seen_w) return false;
                seen_w = true;
            } else {
                return false;
            }
        }
        if (auto_cnt + @as(usize, @intFromBool(seen_cnt)) + @as(usize, @intFromBool(seen_w)) != lhs.len) return false;
        if (slash_parts.len == 2) {
            const rhs = splitCssTokens(vctx.alloc, slash_parts[1]);
            if (rhs.len != 1) return false;
            const h = rhs[0];
            if (!std.mem.eql(u8, h, "auto") && (endsWith(h, "%") || !isValidLenPct(vctx, h, false))) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "transform")) return isValidTransformProp(vctx, v_lower);
    if (std.mem.eql(u8, prop, "animation-iteration-count")) {
        if (!containsFuncIgnoreCase(v_lower, "sign") && !containsIgnoreCase(v_lower, "cqw") && !containsIgnoreCase(v_lower, "cqh") &&
            !containsIgnoreCase(v_lower, "cqi") && !containsIgnoreCase(v_lower, "cqb") && !containsIgnoreCase(v_lower, "cqmin") && !containsIgnoreCase(v_lower, "cqmax")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_anim_iter_count", v_lower)) return r;
        }
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len != 1) return false;
            const t = toks[0];
            if (std.mem.eql(u8, t, "infinite") || startsWithAnyFuncIgnoreCase(t, SL_104[0..])) continue;
            if (!isNonNegNumber(t) || startsWith(t, "-")) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "animation-duration") || std.mem.eql(u8, prop, "transition-duration") ||
        std.mem.eql(u8, prop, "animation-delay") || std.mem.eql(u8, prop, "transition-delay")) {
        const allow_neg = endsWith(prop, "-delay");
        const allow_auto = std.mem.eql(u8, prop, "animation-duration");
        let has_extra_math = false;
        for (mf of SL_105[4..]) {
            if (containsFuncIgnoreCase(v_lower, mf)) { has_extra_math = true; break; }
        }
        if (!has_extra_math && !containsIgnoreCase(v_lower, "cqw") && !containsIgnoreCase(v_lower, "cqh") &&
            !containsFuncIgnoreCase(v_lower, "progress") &&
            !containsWordIgnoreCase(v_lower, "infinity") && !containsWordIgnoreCase(v_lower, "nan") && !containsStr(v_lower, "/") &&
            !(std.mem.eql(u8, prop, "transition-duration") && (containsFuncIgnoreCase(v_lower, "calc") || containsFuncIgnoreCase(v_lower, "min") || containsFuncIgnoreCase(v_lower, "max") || containsFuncIgnoreCase(v_lower, "clamp")))) {
            if (r := callGlobalBool1Bool2(vctx, "__capsurf_is_valid_css_time_list", v_lower, allow_neg, allow_auto)) return r;
        }
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len != 1) return false;
            const t = toks[0];
            if (allow_auto && std.mem.eql(u8, t, "auto")) continue;
            if (startsWithIgnoreCase(t, "var(") || startsWithIgnoreCase(t, "env(")) continue;
            if (startsWithAnyFuncIgnoreCase(t, SL_105[0..])) {
                if (!isValidCalcSyntax(vctx, t)) return false;
                continue;
            }
            const nend = scanNumberPrefix(t) orelse return false;
            if (nend >= t.len || !inStringListIgnoreCase(t[nend..], VALID_TIME_UNITS[0..])) return false;
            const nv = parseFloatSlice(t[0..nend]) orelse return false;
            if (!allow_neg && (nv < 0.0 || startsWith(t, "-"))) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "animation-direction") || std.mem.eql(u8, prop, "animation-fill-mode") || std.mem.eql(u8, prop, "animation-play-state")) {
        const DIR_KW: [4][]const u8 = ["normal", "reverse", "alternate", "alternate-reverse"];
        const FILL_KW: [4][]const u8 = ["none", "forwards", "backwards", "both"];
        const PLAY_KW: [2][]const u8 = ["running", "paused"];
        const allowed = if (std.mem.eql(u8, prop, "animation-direction")) DIR_KW[0..] else if (std.mem.eql(u8, prop, "animation-fill-mode")) FILL_KW[0..] else PLAY_KW[0..];
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len != 1 || !inStringList(toks[0], allowed)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "column-count")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        if (std.mem.eql(u8, toks[0], "auto") || startsWithAnyFuncIgnoreCase(toks[0], SL_106[0..])) return true;
        return isPositiveInt(toks[0]);
    }
    if (std.mem.eql(u8, prop, "nav-down") || std.mem.eql(u8, prop, "nav-left") || std.mem.eql(u8, prop, "nav-right") || std.mem.eql(u8, prop, "nav-up")) {
        if (std.mem.eql(u8, v_lower, "auto")) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1 || toks.len > 2) return false;
        if (!startsWith(toks[0], "#") || toks[0].len < 2 || !isValidCssIdent(toks[0][1..])) return false;
        if (toks.len == 1) return true;
        return eqlIgnoreCase(toks[1], "current") || eqlIgnoreCase(toks[1], "root") || isQuotedString(toks[1]);
    }
    if (std.mem.eql(u8, prop, "column-width") || std.mem.eql(u8, prop, "column-height")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        if (std.mem.eql(u8, toks[0], "auto")) return true;
        if (containsStr(toks[0], "%")) return false;
        return isValidLenPct(vctx, toks[0], false);
    }
    if (std.mem.eql(u8, prop, "flex-flow")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 2) return false;
        const DIR: [4][]const u8 = ["row", "row-reverse", "column", "column-reverse"];
        const WRP: [3][]const u8 = ["nowrap", "wrap", "wrap-reverse"];
        let seen_dir = false;
        let seen_wrp = false;
        for (t of toks) {
            if (inStringList(t, DIR[0..])) { if (seen_dir) return false; seen_dir = true; }
            else if (inStringList(t, WRP[0..])) { if (seen_wrp) return false; seen_wrp = true; }
            else return false;
        }
        return true;
    }
    if (startsWith(prop, "-webkit-")) {
        const unpref = prop[8..];
        const ALIASES: [12][]const u8 = ["align-content", "align-items", "align-self", "flex", "flex-basis", "flex-direction", "flex-flow", "flex-grow", "flex-shrink", "flex-wrap", "justify-content", "order"];
        if (inStringList(unpref, ALIASES[0..])) {
            return isValidCssValueNative(vctx, unpref, value);
        }
    }
    if (std.mem.eql(u8, prop, "flex")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
        if (toks.len < 1 || toks.len > 3) return false;

        if (toks.len == 1) return isFlexNumTok(toks[0]) || isFlexBasisTok(vctx, toks[0]);
        if (toks.len == 2) {
            return (isFlexNumTok(toks[0]) && isFlexNumTok(toks[1])) ||
                (isFlexNumTok(toks[0]) && isFlexBasisTok(vctx, toks[1])) ||
                (isFlexBasisTok(vctx, toks[0]) && isFlexNumTok(toks[1]));
        }
        if (isFlexNumTok(toks[0]) && isFlexNumTok(toks[1]) && (std.mem.eql(u8, toks[2], "0") || (isFlexBasisTok(vctx, toks[2]) && !isFlexNumTok(toks[2])))) return true;
        if ((isFlexBasisTok(vctx, toks[0]) && !isFlexNumTok(toks[0])) && isFlexNumTok(toks[1]) && isFlexNumTok(toks[2])) return true;
        return false;
    }
    return isValidCssValuePartB(vctx, prop, trimmed, v_lower);
}

// =========================================================================
// 8. Main Dispatcher (Part B) & QJS Registration
// =========================================================================

fn isRotateNum(t: []const u8): bool {
    return startsWithAnyFuncIgnoreCase(t, SL_115[0..]) || isPlainNumber(t);
}

fn replaceValidSignForZIndex(vctx: CssValCtx, s: []const u8): []const u8 {
    if (!containsFuncIgnoreCase(s, "sign")) return s;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        if (i + 5 <= s.len && eqlIgnoreCase(s[i .. i + 5], "sign(") && (i == 0 || !isIdentChar(s[i - 1]))) {
            let depth: i32 = 1;
            let j: usize = i + 5;
            while (j < s.len && depth > 0) : (j += 1) {
                if (s[j] == '(') depth += 1
                else if (s[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const inner = trimCss(s[i + 5 .. j - 1]);
                if (inner.len > 0) {
                    const inner_rep = replaceValidSignForZIndex(vctx, inner);
                    const wrapped = std.fmt.allocPrint(vctx.alloc, "calc({s})", .{inner_rep}) catch "";
                    if (wrapped.len > 0 && isValidCalcSyntax(vctx, wrapped)) {
                        out.append(vctx.alloc, '1') catch {};
                        i = j;
                        continue;
                    }
                }
            }
        }
        out.append(vctx.alloc, s[i]) catch {};
        i += 1;
    }
    return out.items;
}

fn isAngleOrMathTok(t: []const u8): bool {
    if (isZeroLiteral(t)) return true;
    if (startsWithAnyFuncIgnoreCase(t, SL_110[0..])) return true;
    const nend = scanNumberPrefix(t) orelse return false;
    return nend < t.len && inStringListIgnoreCase(t[nend..], VALID_ANG_UNITS[0..]);
}

fn isValidCssIdentNoDashesOnly(t: []const u8): bool {
    return isValidCssIdent(t) && !startsWith(t, "--");
}

fn consumeAlignTokens(arr: []const []const u8, i: usize, p: []const u8): i32 {
    if (i >= arr.len) return -1;
    const t = arr[i];
    if (std.mem.eql(u8, t, "normal") || ((std.mem.eql(u8, p, "align-self") || std.mem.eql(u8, p, "justify-self")) && std.mem.eql(u8, t, "auto"))) return @as(i32, @intCast(i + 1));
    if (std.mem.eql(u8, t, "stretch")) return @as(i32, @intCast(i + 1));
    if ((std.mem.eql(u8, p, "align-content") || std.mem.eql(u8, p, "justify-content")) &&
        (std.mem.eql(u8, t, "space-between") || std.mem.eql(u8, t, "space-around") || std.mem.eql(u8, t, "space-evenly"))) return @as(i32, @intCast(i + 1));
    if (!std.mem.eql(u8, p, "justify-content")) {
        if ((std.mem.eql(u8, t, "first") || std.mem.eql(u8, t, "last")) && i + 1 < arr.len && std.mem.eql(u8, arr[i + 1], "baseline")) return @as(i32, @intCast(i + 2));
        if (std.mem.eql(u8, t, "baseline")) return @as(i32, @intCast(i + 1));
    }
    if (std.mem.eql(u8, p, "justify-items")) {
        const LEG: [3][]const u8 = ["left", "right", "center"];
        if (std.mem.eql(u8, t, "legacy")) {
            return if (i + 1 < arr.len && inStringList(arr[i + 1], LEG[0..])) @as(i32, @intCast(i + 2)) else @as(i32, @intCast(i + 1));
        }
        if (inStringList(t, LEG[0..]) && i + 1 < arr.len && std.mem.eql(u8, arr[i + 1], "legacy")) return @as(i32, @intCast(i + 2));
    }
    let pos_idx = i;
    if (std.mem.eql(u8, t, "safe") || std.mem.eql(u8, t, "unsafe")) {
        pos_idx = i + 1;
        if (pos_idx >= arr.len) return -1;
    }
    const pt = arr[pos_idx];
    const base = inStringList(pt, SL_111[0..]);
    const self_pos = (!std.mem.eql(u8, p, "align-content") && !std.mem.eql(u8, p, "justify-content")) &&
        (std.mem.eql(u8, pt, "self-start") || std.mem.eql(u8, pt, "self-end"));
    const lr_pos = (std.mem.eql(u8, p, "justify-content") || std.mem.eql(u8, p, "justify-items") || std.mem.eql(u8, p, "justify-self")) &&
        (std.mem.eql(u8, pt, "left") || std.mem.eql(u8, pt, "right"));
    if (base || self_pos || lr_pos) return @as(i32, @intCast(pos_idx + 1));
    return -1;
}

fn isValidDynamicRangeLimitMix(vctx: CssValCtx, str: []const u8): bool {
    const s = trimCss(str);
    if (!startsWithIgnoreCase(s, "dynamic-range-limit-mix(") || !endsWith(s, ")")) return false;
    const open = std.mem.indexOfScalar(u8, s, '(') orelse return false;
    const items = splitTopLevelComma(vctx.alloc, s[open + 1 .. s.len - 1]);
    if (items.len < 2) return false;
    let tot: f64 = 0.0;
    for (item of items) {
        if (item.len == 0) return false;
        const toks = splitCssTokens(vctx.alloc, item);
        if (toks.len != 2) return false;
        const k_tok = toLowerAlloc(vctx.alloc, toks[0]);
        const p_tok = toLowerAlloc(vctx.alloc, toks[1]);
        if (!std.mem.eql(u8, k_tok, "standard") && !std.mem.eql(u8, k_tok, "no-limit") && !std.mem.eql(u8, k_tok, "constrained")) {
            if (!isValidDynamicRangeLimitMix(vctx, k_tok)) return false;
        }
        if (startsWithAnyFuncIgnoreCase(p_tok, SL_112[0..])) {
            if (!isValidCalcSyntax(vctx, p_tok)) return false;
            tot += 1.0;
        } else {
            if (!endsWith(p_tok, "%")) return false;
            const pv = parseFloatSlice(p_tok[0 .. p_tok.len - 1]) orelse return false;
            if (!std.math.isFinite(pv) || pv < 0.0 || pv > 100.0) return false;
            tot += pv;
        }
    }
    return tot > 0.0;
}

fn isValidBorderImageShorthand(vctx: CssValCtx, trimmed: []const u8): bool {
    const slashes = splitTopLevelSlashGrid(vctx.alloc, trimmed) orelse return false;
    if (slashes.len > 3) return false;
    const REP: [4][]const u8 = ["stretch", "repeat", "round", "space"];
    const last_raw = splitCssTokens(vctx.alloc, slashes[slashes.len - 1]);
    let last_end = last_raw.len;
    let rep_cnt: usize = 0;
    while (last_end > 0 && inStringListIgnoreCase(last_raw[last_end - 1], REP[0..])) {
        last_end -= 1;
        rep_cnt += 1;
    }
    if (rep_cnt > 2) return false;
    const last_clean = joinTokens(vctx.alloc, last_raw[0..last_end], " ");
    const seg0_str = if (slashes.len == 1) last_clean else slashes[0];
    if (slashes.len >= 2 && seg0_str.len == 0) return false;
    if (slashes.len == 2 && last_clean.len == 0) return false;
    if (slashes.len == 3 && last_clean.len == 0) return false;

    const seg0 = splitCssTokens(vctx.alloc, seg0_str);
    let src_val: []const u8 = "none";
    let has_src = false;
    let slice_toks: std.ArrayListUnmanaged([]const u8) = .empty;
    let i: usize = 0;
    while (i < seg0.len) : (i += 1) {
        const t = seg0[i];
        if (!has_src && (eqlIgnoreCase(t, "none") || startsWithIgnoreCase(t, "url(") || isValidGradientFuncPrefix(t))) {
            src_val = t;
            has_src = true;
        } else if (slashes.len == 1 && rep_cnt == 0 && slice_toks.items.len == 0 && inStringListIgnoreCase(t, REP[0..])) {
            rep_cnt += 1;
            while (i + 1 < seg0.len && rep_cnt < 2 && inStringListIgnoreCase(seg0[i + 1], REP[0..])) {
                i += 1;
                rep_cnt += 1;
            }
        } else {
            slice_toks.append(vctx.alloc, t) catch return false;
        }
    }
    if (!isValidCssValueNative(vctx, "border-image-source", src_val)) return false;
    const slice_raw = if (slice_toks.items.len > 0) joinTokens(vctx.alloc, slice_toks.items, " ") else "100%";
    if (!isValidCssValueNative(vctx, "border-image-slice", slice_raw)) return false;
    if (slashes.len >= 2) {
        const w_raw = if (slashes.len == 2) last_clean else slashes[1];
        if (slashes.len == 2 || w_raw.len > 0) {
            if (!isValidCssValueNative(vctx, "border-image-width", w_raw)) return false;
        }
    }
    if (slashes.len == 3) {
        if (!isValidCssValueNative(vctx, "border-image-outset", last_clean)) return false;
    }
    return true;
}

fn isValidOffsetShorthand(vctx: CssValCtx, trimmed: []const u8): bool {
    const slash_parts = splitTopLevelSlashGrid(vctx.alloc, trimmed) orelse return false;
    if (slash_parts.len > 2) return false;
    const left_str = slash_parts[0];
    if (slash_parts.len == 2) {
        if (slash_parts[1].len == 0 || !isValidCssValueNative(vctx, "offset-anchor", slash_parts[1])) return false;
    }
    if (left_str.len == 0) return false;
    const toks = splitCssTokens(vctx.alloc, left_str);
    if (toks.len == 0) return false;
    const COORD_BOX: [7][]const u8 = ["content-box", "padding-box", "border-box", "margin-box", "fill-box", "stroke-box", "view-box"];
    let path_start: i32 = -1;
    let path_end: usize = 0;
    let i: usize = 0;
    while (i < toks.len) : (i += 1) {
        if ((eqlIgnoreCase(toks[i], "none") || startsWithAnyFuncIgnoreCase(toks[i], SL_113[0..])) || inStringListIgnoreCase(toks[i], COORD_BOX[0..])) {
            path_start = @as(i32, @intCast(i));
            path_end = i + 1;
            if (i + 1 < toks.len && ((eqlIgnoreCase(toks[i + 1], "none") || startsWithAnyFuncIgnoreCase(toks[i + 1], SL_112[0..])) || inStringListIgnoreCase(toks[i + 1], COORD_BOX[0..]))) {
                path_end = i + 2;
            }
            break;
        }
    }
    if (path_start == -1) {
        return isValidCssValueNative(vctx, "offset-position", left_str);
    }
    const ps = @as(usize, @intCast(path_start));
    if (ps > 0) {
        if (!isValidCssValueNative(vctx, "offset-position", joinTokens(vctx.alloc, toks[0..ps], " "))) return false;
    }
    if (!isValidCssValueNative(vctx, "offset-path", joinTokens(vctx.alloc, toks[ps..path_end], " "))) return false;
    const tail = toks[path_end..];
    if (tail.len > 0) {
        let seen_dist = false;
        let rot_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        for (tt of tail) {
            if (!seen_dist && rot_toks.items.len == 0 && isValidLenPct(vctx, tt, true)) {
                seen_dist = true;
            } else {
                rot_toks.append(vctx.alloc, tt) catch return false;
            }
        }
        if (rot_toks.items.len > 0) {
            if (!isValidCssValueNative(vctx, "offset-rotate", joinTokens(vctx.alloc, rot_toks.items, " "))) return false;
        }
    }
    return true;
}

fn isUnitlessReturnFunc(name: []const u8): bool {
    const FNS: [9][]const u8 = ["sign", "progress", "media-progress", "container-progress", "sibling-index", "sibling-count", "sin", "cos", "tan"];
    return inStringListIgnoreCase(name, FNS[0..]);
}

fn containsUnitOutsideUnitlessFuncs(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) {
        const ch = s[i];
        if (ch == '%') return true;
        if (isAlpha(ch) || ch == '_' || (ch == '-' && i + 1 < s.len && !isDigit(s[i + 1]) && s[i + 1] != '.')) {
            let id_end = i + 1;
            while (id_end < s.len && isIdentChar(s[id_end])) : (id_end += 1) {}
            if (id_end < s.len && s[id_end] == '(') {
                const fn_name = s[i..id_end];
                if (isUnitlessReturnFunc(fn_name)) {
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
        if (isDigit(ch) || (ch == '.' && i + 1 < s.len && isDigit(s[i + 1]))) {
            let j = i;
            if (s[j] == '.') j += 1;
            while (j < s.len && (isDigit(s[j]) || s[j] == '.')) : (j += 1) {}
            if (j < s.len && (s[j] == 'e' || s[j] == 'E')) {
                let k = j + 1;
                if (k < s.len && (s[k] == '+' || s[k] == '-')) k += 1;
                if (k < s.len && isDigit(s[k])) {
                    while (k < s.len && isDigit(s[k])) : (k += 1) {}
                    j = k;
                }
            }
            if (j < s.len) {
                if (s[j] == '%') return true;
                if (isAlpha(s[j])) {
                    let uend = j;
                    while (uend < s.len && isAlpha(s[uend])) : (uend += 1) {}
                    const u = s[j..uend];
                    if (isLenUnit(u) || inStringListIgnoreCase(u, VALID_ANG_UNITS[0..]) || inStringListIgnoreCase(u, VALID_TIME_UNITS[0..])) {
                        return true;
                    }
                    i = uend;
                    continue;
                }
            }
            i = j;
            continue;
        }
        i += 1;
    }
    return false;
}

fn isFlexNumTok(t: []const u8): bool {
    if (isNonNegNumber(t) && !startsWith(t, "-")) return true;
    if (startsWithAnyFuncIgnoreCase(t, SL_107[0..]) ||
        startsWithAnyFuncIgnoreCase(t, SL_115[0..]) ||
        startsWithIgnoreCase(t, "sibling-index(") ||
        startsWithIgnoreCase(t, "sibling-count(") ||
        startsWithIgnoreCase(t, "progress(") ||
        startsWithIgnoreCase(t, "media-progress(") ||
        startsWithIgnoreCase(t, "container-progress(")) {
        return !containsUnitOutsideUnitlessFuncs(t);
    }
    return false;
}

fn isFlexBasisTok(vctx: CssValCtx, t: []const u8): bool {
    if (inStringList(t, SL_108[0..]) || startsWith(t, "fit-content(")) return true;
    if (startsWith(t, "calc-size(")) return isValidCalcSize(vctx, "flex-basis", t);
    if (startsWithAnyFuncIgnoreCase(t, SL_109[0..])) return containsUnitToken(t) || containsStr(t, "%");
    if (startsWith(t, "var(") || startsWith(t, "env(")) return true;
    return isValidLenPct(vctx, t, false);
}

fn isInitialLetterNum(tok: []const u8, must_be_int: bool): bool {
    if (startsWithIgnoreCase(tok, "var(") || startsWithIgnoreCase(tok, "env(")) return true;
    if (startsWithAnyFuncIgnoreCase(tok, SL_102[0..])) return !containsUnitToken(tok) && !containsStr(tok, "%");
    if (must_be_int) {
        if (!isNonNegInt(tok)) return false;
        const n = std.fmt.parseInt(i64, tok, 10) catch return false;
        return n >= 1;
    }
    if (startsWith(tok, "-")) return false;
    const v = parseFloatSlice(tok) orelse return false;
    return v >= 1.0;
}

fn isFvaToken(vctx: CssValCtx, seen: *std.ArrayListUnmanaged([]const u8), t: []const u8): bool {
    const FVA_SINGLE: [4][]const u8 = ["stylistic", "swash", "ornaments", "annotation"];
    const FVA_MULTI: [2][]const u8 = ["styleset", "character-variant"];
    const tl = toLowerAlloc(vctx.alloc, t);
    if (std.mem.eql(u8, tl, "historical-forms")) {
        if (inStringList("fva-hf", seen.items)) return false;
        seen.append(vctx.alloc, "fva-hf") catch return false;
        return true;
    }
    const open = std.mem.indexOfScalar(u8, tl, '(') orelse return false;
    if (!endsWith(tl, ")") || open == 0) return false;
    const fn_name = tl[0..open];
    const body = trimCss(tl[open + 1 .. tl.len - 1]);
    if (body.len == 0) return false;
    if (inStringList(fn_name, FVA_SINGLE[0..])) {
        if (inStringList(fn_name, seen.items)) return false;
        const args = splitCssTokens(vctx.alloc, body);
        if (args.len != 1 || containsStr(args[0], ",") || !isValidCssIdent(args[0])) return false;
        seen.append(vctx.alloc, fn_name) catch return false;
        return true;
    }
    if (inStringList(fn_name, FVA_MULTI[0..])) {
        if (inStringList(fn_name, seen.items)) return false;
        const items = splitTopLevelComma(vctx.alloc, body);
        if (items.len == 0) return false;
        for (it of items) {
            const it_toks = splitCssTokens(vctx.alloc, it);
            if (it_toks.len != 1 || !isValidCssIdent(it_toks[0])) return false;
        }
        seen.append(vctx.alloc, fn_name) catch return false;
        return true;
    }
    return false;
}

fn isRaySizeKwValid(t: []const u8): bool {
    return eqlIgnoreCase(t, "closest-side") ||
        eqlIgnoreCase(t, "closest-corner") ||
        eqlIgnoreCase(t, "farthest-side") ||
        eqlIgnoreCase(t, "farthest-corner") ||
        eqlIgnoreCase(t, "sides");
}

fn isValidRayFunction(vctx: CssValCtx, t: []const u8): bool {
    if (!startsWithIgnoreCase(t, "ray(") || !endsWith(t, ")")) return false;
    const inner = trimCss(t[4 .. t.len - 1]);
    if (inner.len == 0) return false;
    const r_toks = splitCssTokens(vctx.alloc, inner);
    if (r_toks.len == 0) return false;
    let at_idx: usize? = null;
    let rti: usize = 0;
    while (rti < r_toks.len) : (rti += 1) {
        if (eqlIgnoreCase(r_toks[rti], "at")) {
            if (at_idx != null) return false;
            at_idx = rti;
        }
    }
    let main_ray: std.ArrayListUnmanaged([]const u8) = .empty;
    let pos_ray: []const []const u8 = [];
    if (ai := at_idx) {
        let pos_end = r_toks.len;
        while (pos_end > ai + 1) {
            const last = r_toks[pos_end - 1];
            if (isRaySizeKwValid(last) || eqlIgnoreCase(last, "contain")) pos_end -= 1
            else break;
        }
        pos_ray = r_toks[ai + 1 .. pos_end];
        if (pos_ray.len == 0) return false;
        if (!isValidCssPositionTokens(vctx, pos_ray, false)) return false;
        for (rt of r_toks[0..ai]) main_ray.append(vctx.alloc, rt) catch return false;
        for (rt of r_toks[pos_end..]) main_ray.append(vctx.alloc, rt) catch return false;
    } else {
        for (rt of r_toks) main_ray.append(vctx.alloc, rt) catch return false;
    }
    let seen_angle = false;
    let seen_size = false;
    let seen_contain = false;
    for (rt of main_ray.items) {
        if (eqlIgnoreCase(rt, "contain")) {
            if (seen_contain) return false;
            seen_contain = true;
        } else if (isRaySizeKwValid(rt)) {
            if (seen_size) return false;
            seen_size = true;
        } else if (!isZeroLiteral(rt) && isAngleOrMathTok(rt)) {
            if (seen_angle) return false;
            seen_angle = true;
        } else {
            return false;
        }
    }
    return seen_angle;
}

fn isOffsetPathPart(vctx: CssValCtx, t: []const u8): bool {
    if (eqlIgnoreCase(t, "none") || startsWithIgnoreCase(t, "url(")) return true;
    if (startsWithIgnoreCase(t, "ray(")) return isValidRayFunction(vctx, t);
    if (startsWithIgnoreCase(t, "path(") && containsWordIgnoreCase(t, "nonzero")) return false;
    if (startsWithIgnoreCase(t, "path(") && containsWordIgnoreCase(t, "evenodd")) return false;
    return isValidShape(vctx, t);
}

fn isValidCounterFunction(alloc: std.mem.Allocator, tk: []const u8): bool {
    const is_counters = startsWithIgnoreCase(tk, "counters(");
    const is_counter = !is_counters && startsWithIgnoreCase(tk, "counter(");
    if (!is_counters && !is_counter) return false;
    if (!endsWith(tk, ")")) return false;
    const prefix_len: usize = if (is_counters) 9 else 8;
    const inner = trimCss(tk[prefix_len .. tk.len - 1]);
    if (inner.len == 0) return false;
    const parts = splitTopLevelComma(alloc, inner);
    if (is_counters) {
        if (parts.len < 2 || parts.len > 3) return false;
    } else {
        if (parts.len < 1 || parts.len > 2) return false;
    }
    for (p of parts) {
        if (trimCss(p).len == 0) return false;
    }
    const ident = trimCss(parts[0]);
    if (!isValidCustomIdent(ident) || eqlIgnoreCase(ident, "normal")) return false;
    if (is_counters && !isQuotedString(trimCss(parts[1]))) return false;
    const style_idx: usize = if (is_counters) 2 else 1;
    if (parts.len > style_idx) {
        const style_tok = trimCss(parts[style_idx]);
        if (startsWithIgnoreCase(style_tok, "symbols(")) {
            if (!isValidSymbolsFn(alloc, style_tok)) return false;
        } else if (!isValidCustomIdent(style_tok)) {
            return false;
        }
    }
    return true;
}

fn isValidCssValuePartB(vctx: CssValCtx, prop: []const u8, trimmed: []const u8, v_lower: []const u8): bool {
    if (std.mem.eql(u8, prop, "rotate")) {
        let rot_arg = v_lower;
        let rot_open: i32 = 0;
        for (ch of rot_arg) {
            if (ch == '(') rot_open += 1
            else if (ch == ')' && rot_open > 0) rot_open -= 1;
        }
        if (rot_open > 0) {
            let buf = vctx.alloc.alloc(u8, rot_arg.len + @as(usize, @intCast(rot_open))) catch return false;
            @memcpy(buf[0..rot_arg.len], rot_arg);
            let k: usize = 0;
            while (k < @as(usize, @intCast(rot_open))) : (k += 1) buf[rot_arg.len + k] = ')';
            rot_arg = buf;
        }
        if (!containsFuncIgnoreCase(rot_arg, "sibling-index") && !containsFuncIgnoreCase(rot_arg, "sibling-count") && !containsFuncIgnoreCase(rot_arg, "progress")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_rotate", rot_arg)) return r;
        }
        const toks = splitCssTokens(vctx.alloc, rot_arg);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
        if (toks.len == 1) {
            if (containsFuncIgnoreCase(toks[0], "sibling-index") || containsFuncIgnoreCase(toks[0], "sibling-count")) {
                const mres = checkMathExprDim(vctx.alloc, toks[0]);
                return mres.ok && mres.dim == .angle;
            }
            return isAngleOrMathTok(toks[0]);
        }
        if (toks.len == 2) {
            const ax0 = std.mem.eql(u8, toks[0], "x") || std.mem.eql(u8, toks[0], "y") || std.mem.eql(u8, toks[0], "z");
            const ax1 = std.mem.eql(u8, toks[1], "x") || std.mem.eql(u8, toks[1], "y") || std.mem.eql(u8, toks[1], "z");
            return (ax0 && isAngleOrMathTok(toks[1])) || (isAngleOrMathTok(toks[0]) && ax1);
        }
        if (toks.len == 4) {
            return (isRotateNum(toks[0]) && isRotateNum(toks[1]) && isRotateNum(toks[2]) && isAngleOrMathTok(toks[3])) ||
                (isAngleOrMathTok(toks[0]) && isRotateNum(toks[1]) && isRotateNum(toks[2]) && isRotateNum(toks[3]));
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "scale")) {
        let sc_arg = v_lower;
        let sc_open: i32 = 0;
        for (ch of sc_arg) {
            if (ch == '(') sc_open += 1
            else if (ch == ')' && sc_open > 0) sc_open -= 1;
        }
        if (sc_open > 0) {
            let buf = vctx.alloc.alloc(u8, sc_arg.len + @as(usize, @intCast(sc_open))) catch return false;
            @memcpy(buf[0..sc_arg.len], sc_arg);
            let k: usize = 0;
            while (k < @as(usize, @intCast(sc_open))) : (k += 1) buf[sc_arg.len + k] = ')';
            sc_arg = buf;
        }
        if (!containsWordIgnoreCase(sc_arg, "calc-mix") && !containsFuncIgnoreCase(sc_arg, "progress") && !containsWordIgnoreCase(sc_arg, "infinity") && !containsWordIgnoreCase(sc_arg, "nan")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_scale", sc_arg)) return r;
        }
        const toks = splitCssTokens(vctx.alloc, sc_arg);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
        if (toks.len < 1 || toks.len > 3) return false;
        for (t of toks) {
            if (startsWith(t, "var(") || startsWith(t, "env(")) continue;
            if (startsWithAnyFuncIgnoreCase(t, SL_115[0..])) {
                if (!isValidCalcSyntax(vctx, t)) return false;
                if (!containsFuncIgnoreCase(t, "var") && !containsFuncIgnoreCase(t, "env") && !containsFuncIgnoreCase(t, "attr")) {
                    const mres = checkMathExprDim(vctx.alloc, t);
                    if (!mres.ok || (mres.dim != .number && mres.dim != .pct && mres.dim != .unknown)) return false;
                }
                continue;
            }
            if (endsWith(t, "%")) { if (!isPlainNumber(t[0 .. t.len - 1])) return false; }
            else if (!isPlainNumber(t)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "translate")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_translate", v_lower)) return r;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
        if (toks.len < 1 || toks.len > 3) return false;
        if (!isValidLenPct(vctx, toks[0], true)) return false;
        if (toks.len >= 2 && !isValidLenPct(vctx, toks[1], true)) return false;
        if (toks.len == 3) {
            if (containsStr(toks[2], "%") || !isValidLenPct(vctx, toks[2], true)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "text-indent")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 3) return false;
        let seen_len = false;
        let seen_hang = false;
        let seen_each = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "hanging")) { if (seen_hang) return false; seen_hang = true; }
            else if (std.mem.eql(u8, t, "each-line")) { if (seen_each) return false; seen_each = true; }
            else if (isValidLenPct(vctx, t, true)) { if (seen_len) return false; seen_len = true; }
            else return false;
        }
        return seen_len;
    }
    if (std.mem.eql(u8, prop, "white-space")) {
        const COL: [5][]const u8 = ["collapse", "preserve", "preserve-breaks", "preserve-spaces", "break-spaces"];
        const WRP: [2][]const u8 = ["wrap", "nowrap"];
        const SINGLE: [11][]const u8 = ["normal", "pre", "nowrap", "pre-wrap", "break-spaces", "pre-line", "collapse", "preserve", "preserve-breaks", "preserve-spaces", "wrap"];
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return inStringList(toks[0], SINGLE[0..]);
        if (toks.len == 2) {
            return (inStringList(toks[0], COL[0..]) && inStringList(toks[1], WRP[0..])) ||
                (inStringList(toks[0], WRP[0..]) && inStringList(toks[1], COL[0..]));
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "text-transform")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && (std.mem.eql(u8, toks[0], "none") || std.mem.eql(u8, toks[0], "math-auto"))) return true;
        if (toks.len < 1 || toks.len > 3) return false;
        let seen_c = false;
        let seen_fw = false;
        let seen_fsk = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "capitalize") || std.mem.eql(u8, t, "uppercase") || std.mem.eql(u8, t, "lowercase")) { if (seen_c) return false; seen_c = true; }
            else if (std.mem.eql(u8, t, "full-width")) { if (seen_fw) return false; seen_fw = true; }
            else if (std.mem.eql(u8, t, "full-size-kana")) { if (seen_fsk) return false; seen_fsk = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "outline-offset")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        if (std.mem.eql(u8, toks[0], "inset")) return true;
        if (containsStr(toks[0], "%")) return false;
        return isValidLenPct(vctx, toks[0], true);
    }
    if (std.mem.eql(u8, prop, "outline-color")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        return toks.len == 1 && (eqlIgnoreCase(toks[0], "auto") || eqlIgnoreCase(toks[0], "invert") || isValidColor(vctx, toks[0]));
    }
    if (std.mem.eql(u8, prop, "caret-color")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1 || toks.len > 2) return false;
        for (t of toks) {
            if (!eqlIgnoreCase(t, "auto") && !isValidColor(vctx, t)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "hyphenate-character")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        return toks.len == 1 && (eqlIgnoreCase(toks[0], "auto") || isQuotedString(toks[0]));
    }
    if (std.mem.eql(u8, prop, "hyphenate-limit-chars")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 3) return false;
        for (t of toks) {
            if (!std.mem.eql(u8, t, "auto") && !isNonNegInt(t) && !startsWithAnyFuncIgnoreCase(t, SL_116[0..])) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "text-fit")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 0 || toks.len > 3) return false;
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
        let idx: usize = 0;
        if (!std.mem.eql(u8, toks[idx], "grow") && !std.mem.eql(u8, toks[idx], "shrink")) return false;
        idx += 1;
        if (idx < toks.len && (std.mem.eql(u8, toks[idx], "consistent") || std.mem.eql(u8, toks[idx], "per-line") || std.mem.eql(u8, toks[idx], "per-line-all"))) idx += 1;
        if (idx < toks.len) {
            const pt = toks[idx];
            const is_pct = endsWith(pt, "%") && !startsWith(pt, "-") && isPlainNumber(pt[0 .. pt.len - 1]);
            if (!is_pct && !startsWithAnyFuncIgnoreCase(pt, SL_117[0..])) return false;
            idx += 1;
        }
        return idx == toks.len;
    }
    if (std.mem.eql(u8, prop, "word-space-transform")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 0 || toks.len > 2) return false;
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
        let seen_main = false;
        let seen_ap = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "space") || std.mem.eql(u8, t, "ideographic-space")) { if (seen_main) return false; seen_main = true; }
            else if (std.mem.eql(u8, t, "auto-phrase")) { if (seen_ap) return false; seen_ap = true; }
            else return false;
        }
        return seen_main;
    }
    if (std.mem.eql(u8, prop, "text-autospace")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 0 || toks.len > 4) return false;
        if (toks.len == 1 && (std.mem.eql(u8, toks[0], "normal") || std.mem.eql(u8, toks[0], "no-autospace") || std.mem.eql(u8, toks[0], "auto"))) return true;
        let s_ia = false;
        let s_in = false;
        let s_p = false;
        let s_act = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "ideograph-alpha")) { if (s_ia) return false; s_ia = true; }
            else if (std.mem.eql(u8, t, "ideograph-numeric")) { if (s_in) return false; s_in = true; }
            else if (std.mem.eql(u8, t, "punctuation")) { if (s_p) return false; s_p = true; }
            else if (std.mem.eql(u8, t, "insert") || std.mem.eql(u8, t, "replace")) { if (s_act) return false; s_act = true; }
            else return false;
        }
        return s_ia || s_in || s_p || s_act;
    }
    if (std.mem.eql(u8, prop, "text-spacing")) {
        const TRIM_KW: [5][]const u8 = ["space-all", "trim-both", "trim-all", "trim-start", "space-first"];
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 0) return false;
        if (toks.len == 1 && (std.mem.eql(u8, toks[0], "none") || std.mem.eql(u8, toks[0], "auto") || std.mem.eql(u8, toks[0], "normal") || std.mem.eql(u8, toks[0], "no-autospace") || inStringList(toks[0], TRIM_KW[0..]))) return true;
        for (t of toks) {
            if (std.mem.eql(u8, t, "none") || std.mem.eql(u8, t, "auto")) return false;
        }
        let trim_cnt: usize = 0;
        let norm_cnt: usize = 0;
        let auto_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of toks) {
            if (inStringList(t, TRIM_KW[0..])) trim_cnt += 1
            else if (std.mem.eql(u8, t, "normal")) norm_cnt += 1
            else auto_toks.append(vctx.alloc, t) catch return false;
        }
        if (trim_cnt > 1 || trim_cnt + norm_cnt > 2) return false;
        if (auto_toks.items.len > 0) {
            if (norm_cnt > 1 || (trim_cnt == 1 && norm_cnt > 0)) return false;
            if (auto_toks.items.len == 1 && std.mem.eql(u8, auto_toks.items[0], "no-autospace")) return true;
            return isValidCssValueNative(vctx, "text-autospace", joinTokens(vctx.alloc, auto_toks.items, " "));
        }
        return (trim_cnt + norm_cnt) <= 2;
    }
    if (std.mem.eql(u8, prop, "hanging-punctuation")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 0 || toks.len > 3) return false;
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
        let s_first = false;
        let s_end = false;
        let s_last = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "first")) { if (s_first) return false; s_first = true; }
            else if (std.mem.eql(u8, t, "force-end") || std.mem.eql(u8, t, "allow-end")) { if (s_end) return false; s_end = true; }
            else if (std.mem.eql(u8, t, "last")) { if (s_last) return false; s_last = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "clip")) {
        if (std.mem.eql(u8, v_lower, "auto")) return true;
        if (!startsWith(v_lower, "rect(") || !endsWith(v_lower, ")")) return false;
        const inner = v_lower[5 .. v_lower.len - 1];
        let args = splitTopLevelComma(vctx.alloc, inner);
        if (args.len == 1 && !containsStr(inner, ",")) {
            args = splitCssTokens(vctx.alloc, inner);
        }
        if (args.len != 4) return false;
        for (a of args) {
            if (std.mem.eql(u8, a, "auto")) continue;
            if (containsStr(a, "%") || !isValidLenPct(vctx, a, true)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "perspective") || std.mem.eql(u8, prop, "-webkit-perspective")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (std.mem.eql(u8, t, "none")) return true;
        if (containsStr(t, "%")) return false;
        if (std.mem.eql(u8, prop, "-webkit-perspective") && isNonNegNumber(t) && !startsWith(t, "-")) return true;
        if (startsWithAnyFuncIgnoreCase(t, SL_118[0..]) && !containsUnitToken(t)) return false;
        return isValidLenPct(vctx, t, false);
    }
    if (std.mem.eql(u8, prop, "perspective-origin") || std.mem.eql(u8, prop, "object-position") || std.mem.eql(u8, prop, "transform-origin")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (std.mem.eql(u8, prop, "transform-origin")) {
            if (toks.len == 4) return false;
            if (toks.len == 3) {
                if (containsStr(toks[2], "%")) return false;
                return isValidCssPositionTokens(vctx, toks[0..2], false) && isValidLenPct(vctx, toks[2], true);
            }
        }
        return isValidCssPositionTokens(vctx, toks, false);
    }
    if (std.mem.eql(u8, prop, "mask-composite")) {
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len != 1 || !inStringList(toks[0], SL_119[0..])) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "mask-position")) {
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        for (layer of layers) {
            if (!isValidCssPositionTokens(vctx, splitCssTokens(vctx.alloc, layer), false)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "background-size") || std.mem.eql(u8, prop, "mask-size")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_bg_size", v_lower)) return r;
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len == 1 && (std.mem.eql(u8, toks[0], "cover") || std.mem.eql(u8, toks[0], "contain"))) continue;
            if (toks.len < 1 || toks.len > 2) return false;
            for (t of toks) {
                if (!std.mem.eql(u8, t, "auto") && !isValidLenPct(vctx, t, false)) return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "background-position")) {
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len < 1 || !isValidCssPositionTokens(vctx, toks, true)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "background-position-x") || std.mem.eql(u8, prop, "background-position-y")) {
        const EDGES_X: [4][]const u8 = ["left", "right", "x-start", "x-end"];
        const EDGES_Y: [4][]const u8 = ["top", "bottom", "y-start", "y-end"];
        const edges = if (std.mem.eql(u8, prop, "background-position-x")) EDGES_X[0..] else EDGES_Y[0..];
        const layers = splitTopLevelComma(vctx.alloc, v_lower);
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len == 1) {
                if (!std.mem.eql(u8, toks[0], "center") && !inStringList(toks[0], edges) && !isValidLenPct(vctx, toks[0], true)) return false;
            } else if (toks.len == 2) {
                if (!inStringList(toks[0], edges) || !isValidLenPct(vctx, toks[1], true)) return false;
            } else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "mask")) return isValidMaskLayers(vctx, trimmed);
    if (std.mem.eql(u8, prop, "border-spacing")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 2) return false;
        for (t of toks) {
            if (containsStr(t, "%") || !isValidLenPct(vctx, t, false)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "text-combine-upright")) {
        if (std.mem.eql(u8, v_lower, "none") || std.mem.eql(u8, v_lower, "all") || std.mem.eql(u8, v_lower, "digits")) return true;
        if (startsWith(v_lower, "digits")) {
            const rest = trimCss(v_lower[6..]);
            if (std.mem.eql(u8, rest, "2") || std.mem.eql(u8, rest, "3") || std.mem.eql(u8, rest, "4") ||
                std.mem.eql(u8, rest, "+2") || std.mem.eql(u8, rest, "+3") || std.mem.eql(u8, rest, "+4")) return true;
            if (startsWith(rest, "calc(") && endsWith(rest, ")")) {
                if (iv := evalSimpleIntCalc(rest[5 .. rest.len - 1])) {
                    return iv >= 2 && iv <= 4;
                }
            }
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "text-orientation")) {
        return inStringList(v_lower, SL_120[0..]);
    }
    if (std.mem.eql(u8, prop, "bookmark-level")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        return trimmed.len > 0 && trimmed[0] >= '1' && trimmed[0] <= '9' && isNonNegInt(trimmed);
    }
    if (std.mem.eql(u8, prop, "bookmark-state")) return std.mem.eql(u8, v_lower, "open") || std.mem.eql(u8, v_lower, "closed");
    if (std.mem.eql(u8, prop, "quotes")) {
        if (std.mem.eql(u8, v_lower, "auto") || std.mem.eql(u8, v_lower, "none")) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0 || (toks.len % 2) != 0) return false;
        for (t of toks) {
            if (!isQuotedString(t)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "will-change")) {
        if (std.mem.eql(u8, v_lower, "auto")) return true;
        const BAD_WC: [11][]const u8 = ["auto", "will-change", "none", "all", "initial", "inherit", "unset", "revert", "revert-layer", "revert-rule", "default"];
        const parts = splitTopLevelComma(vctx.alloc, trimmed);
        for (p of parts) {
            if (p.len == 0) return false;
            const toks = splitCssTokens(vctx.alloc, p);
            if (toks.len != 1) return false;
            const t = toks[0];
            if (inStringListIgnoreCase(t, BAD_WC[0..]) || !isValidCssIdent(t)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "cursor")) {
        const KW: [36][]const u8 = ["auto", "default", "none", "context-menu", "help", "pointer", "progress", "wait", "cell", "crosshair", "text", "vertical-text", "alias", "copy", "move", "no-drop", "not-allowed", "grab", "grabbing", "e-resize", "n-resize", "ne-resize", "nw-resize", "s-resize", "se-resize", "sw-resize", "w-resize", "ew-resize", "ns-resize", "nesw-resize", "nwse-resize", "col-resize", "row-resize", "all-scroll", "zoom-in", "zoom-out"];
        const parts = splitTopLevelComma(vctx.alloc, v_lower);
        const last = splitCssTokens(vctx.alloc, parts[parts.len - 1]);
        if (last.len != 1 || !inStringList(last[0], KW[0..])) return false;

        let i: usize = 0;
        while (i + 1 < parts.len) : (i += 1) {
            const toks = splitCssTokens(vctx.alloc, parts[i]);
            if (toks.len != 1 && toks.len != 3) return false;
            let valid_img = startsWith(toks[0], "url(") || startsWith(toks[0], "image-set(") || startsWith(toks[0], "-webkit-image-set(");
            if (!valid_img && startsWithAnyFuncIgnoreCase(toks[0], SL_81[0..]) && endsWith(toks[0], ")")) {
                if (open_idx := std.mem.indexOfScalar(u8, toks[0], '(')) {
                    const inner = toks[0][open_idx + 1 .. toks[0].len - 1];
                    if (splitTopLevelComma(vctx.alloc, inner).len >= 2) {
                        if (startsWithIgnoreCase(toks[0], "radial-gradient(") || startsWithIgnoreCase(toks[0], "repeating-radial-gradient(")) {
                            valid_img = isValidRadialGradientNoNegSize(toks[0]);
                        } else {
                            valid_img = true;
                        }
                    }
                }
            }
            if (!valid_img && startsWith(toks[0], "light-dark(") && endsWith(toks[0], ")")) {
                const ld_parts = splitTopLevelComma(vctx.alloc, trimCss(toks[0][11 .. toks[0].len - 1]));
                if (ld_parts.len == 2) {
                    const a0 = trimCss(ld_parts[0]);
                    const a1 = trimCss(ld_parts[1]);
                    const ok0 = startsWith(a0, "url(") || startsWith(a0, "image-set(") || startsWith(a0, "-webkit-image-set(");
                    const ok1 = startsWith(a1, "url(") || startsWith(a1, "image-set(") || startsWith(a1, "-webkit-image-set(");
                    valid_img = ok0 && ok1;
                }
            }
            if (!valid_img) return false;
            if (toks.len == 3 && (!(isPlainNumber(toks[1]) || startsWithAnyFuncIgnoreCase(toks[1], SL_121[0..])) || !(isPlainNumber(toks[2]) || startsWithAnyFuncIgnoreCase(toks[2], SL_121[0..])))) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "font-size")) {
        const KW: [11][]const u8 = ["xx-small", "x-small", "small", "medium", "large", "x-large", "xx-large", "xxx-large", "smaller", "larger", "math"];
        const toks = splitCssTokens(vctx.alloc, v_lower);
        return toks.len == 1 && (inStringList(toks[0], KW[0..]) || isValidLenPct(vctx, toks[0], false));
    }
    if (std.mem.eql(u8, prop, "font-style")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return std.mem.eql(u8, toks[0], "normal") || std.mem.eql(u8, toks[0], "italic") || std.mem.eql(u8, toks[0], "oblique");
        if (toks.len == 2 && std.mem.eql(u8, toks[0], "oblique")) {
            const t = toks[1];
            if (startsWith(t, "var(") || startsWith(t, "env(")) return true;
            if (startsWithAnyFuncIgnoreCase(t, SL_122[0..])) {
                if (!isValidCalcSyntax(vctx, t)) return false;
                return containsIgnoreCase(t, "deg") || containsIgnoreCase(t, "rad") || containsIgnoreCase(t, "grad") || containsIgnoreCase(t, "turn");
            }
            const nend = scanNumberPrefix(t) orelse return false;
            if (nend >= t.len || !inStringListIgnoreCase(t[nend..], VALID_ANG_UNITS[0..])) return false;
            const val = parseFloatSlice(t[0..nend]) orelse return false;
            const u = t[nend..];
            const deg = if (std.mem.eql(u8, u, "deg")) val else if (std.mem.eql(u8, u, "turn")) val * 360.0 else if (std.mem.eql(u8, u, "grad")) val * 0.9 else val * 180.0 / std.math.pi;
            return deg >= -90.0 && deg <= 90.0;
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "math-style")) return std.mem.eql(u8, v_lower, "normal") || std.mem.eql(u8, v_lower, "compact");
    if (std.mem.eql(u8, prop, "math-depth")) {
        if (std.mem.eql(u8, v_lower, "auto-add") || isSignedInt(v_lower)) return true;
        if (startsWith(v_lower, "calc(") && endsWith(v_lower, ")")) return isValidCalcSyntax(vctx, v_lower);
        if (startsWith(v_lower, "add(") && endsWith(v_lower, ")")) {
            const inner = trimCss(v_lower[4 .. v_lower.len - 1]);
            if (isSignedInt(inner)) return true;
            if (startsWith(inner, "calc(") && endsWith(inner, ")")) return isValidCalcSyntax(vctx, inner);
            if (startsWith(inner, "random(") && endsWith(inner, ")")) return isValidRandomCall(inner);
            if (startsWith(inner, "random-item(") && endsWith(inner, ")")) return isValidRandomItemCall(vctx.alloc, inner);
            return false;
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "font-stretch") || std.mem.eql(u8, prop, "font-width")) {
        if (startsWithAnyFuncIgnoreCase(v_lower, SL_123[0..])) {
            if (!isValidCalcSyntax(vctx, v_lower)) return false;
            return containsStr(v_lower, "%") && !hasInvalidCalcUnitMix(vctx.alloc, v_lower);
        }
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_font_stretch", v_lower)) return r;
        const KW: [9][]const u8 = ["normal", "ultra-condensed", "extra-condensed", "condensed", "semi-condensed", "semi-expanded", "expanded", "extra-expanded", "ultra-expanded"];
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (inStringList(t, KW[0..]) || startsWith(t, "var(") || startsWith(t, "env(")) return true;
        return endsWith(t, "%") && isNonNegNumber(t[0 .. t.len - 1]) && !startsWith(t, "-");
    }
    if (std.mem.eql(u8, prop, "font-palette")) {
        if (startsWith(v_lower, "palette-mix(") && endsWith(v_lower, ")")) {
            const inner = trimCss(v_lower[12 .. v_lower.len - 1]);
            return inner.len > 0;
        }
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        return std.mem.eql(u8, toks[0], "normal") || std.mem.eql(u8, toks[0], "light") || std.mem.eql(u8, toks[0], "dark") || isValidDashedIdent(toks[0]);
    }
    if (std.mem.eql(u8, prop, "text-size-adjust")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (std.mem.eql(u8, t, "auto") || std.mem.eql(u8, t, "none") || startsWithAnyFuncIgnoreCase(t, SL_124[0..])) return true;
        return endsWith(t, "%") && !startsWith(t, "-") && isPlainNumber(t[0 .. t.len - 1]);
    }
    if (std.mem.eql(u8, prop, "dynamic-range-limit")) {
        if (std.mem.eql(u8, v_lower, "standard") || std.mem.eql(u8, v_lower, "no-limit") || std.mem.eql(u8, v_lower, "constrained")) return true;
        return isValidDynamicRangeLimitMix(vctx, v_lower);
    }
    if (std.mem.eql(u8, prop, "font-size-adjust")) {
        const METRICS: [5][]const u8 = ["ex-height", "cap-height", "ch-width", "ic-height", "ic-width"];

        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return std.mem.eql(u8, toks[0], "none") || std.mem.eql(u8, toks[0], "from-font") || (startsWithAnyFuncIgnoreCase(toks[0], SL_125[0..]) && isValidCalcSyntax(vctx, toks[0])) || (isNonNegNumber(toks[0]) && !startsWith(toks[0], "-"));
        if (toks.len == 2) return inStringList(toks[0], METRICS[0..]) && (std.mem.eql(u8, toks[1], "from-font") || (startsWithAnyFuncIgnoreCase(toks[1], SL_125[0..]) && isValidCalcSyntax(vctx, toks[1])) || (isNonNegNumber(toks[1]) && !startsWith(toks[1], "-")));
        return false;
    }
    if (std.mem.eql(u8, prop, "font-synthesis")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
        if (toks.len < 1 || toks.len > 4) return false;
        let sw = false;
        let ss = false;
        let ssc = false;
        let sp = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "weight")) { if (sw) return false; sw = true; }
            else if (std.mem.eql(u8, t, "style") || std.mem.eql(u8, t, "oblique-only")) { if (ss) return false; ss = true; }
            else if (std.mem.eql(u8, t, "small-caps")) { if (ssc) return false; ssc = true; }
            else if (std.mem.eql(u8, t, "position")) { if (sp) return false; sp = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "font-language-override")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len != 1) return false;
        if (eqlIgnoreCase(toks[0], "normal")) return true;
        if (!isQuotedString(toks[0])) return false;
        const inner = toks[0][1 .. toks[0].len - 1];
        if (inner.len < 1 || inner.len > 4) return false;
        let has_non_ws = false;
        for (ch of inner) {
            if (ch < 0x20 || ch > 0x7e) return false;
            if (ch >= 0x21) has_non_ws = true;
        }
        return has_non_ws;
    }
    if (std.mem.eql(u8, prop, "font-variant-numeric")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "normal")) return true;
        if (toks.len < 1 || toks.len > 5) return false;
        let sf = false;
        let ss = false;
        let sfr = false;
        let so = false;
        let sz = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "lining-nums") || std.mem.eql(u8, t, "oldstyle-nums")) { if (sf) return false; sf = true; }
            else if (std.mem.eql(u8, t, "proportional-nums") || std.mem.eql(u8, t, "tabular-nums")) { if (ss) return false; ss = true; }
            else if (std.mem.eql(u8, t, "diagonal-fractions") || std.mem.eql(u8, t, "stacked-fractions")) { if (sfr) return false; sfr = true; }
            else if (std.mem.eql(u8, t, "ordinal")) { if (so) return false; so = true; }
            else if (std.mem.eql(u8, t, "slashed-zero")) { if (sz) return false; sz = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "font-variant-ligatures")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && (std.mem.eql(u8, toks[0], "normal") || std.mem.eql(u8, toks[0], "none"))) return true;
        if (toks.len < 1 || toks.len > 4) return false;
        let sc = false;
        let sd = false;
        let sh = false;
        let sctx = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "common-ligatures") || std.mem.eql(u8, t, "no-common-ligatures")) { if (sc) return false; sc = true; }
            else if (std.mem.eql(u8, t, "discretionary-ligatures") || std.mem.eql(u8, t, "no-discretionary-ligatures")) { if (sd) return false; sd = true; }
            else if (std.mem.eql(u8, t, "historical-ligatures") || std.mem.eql(u8, t, "no-historical-ligatures")) { if (sh) return false; sh = true; }
            else if (std.mem.eql(u8, t, "contextual") || std.mem.eql(u8, t, "no-contextual")) { if (sctx) return false; sctx = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "font-variant-east-asian")) {
        const VARS: [6][]const u8 = ["jis78", "jis83", "jis90", "jis04", "simplified", "traditional"];
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "normal")) return true;
        if (toks.len < 1 || toks.len > 3) return false;
        let sv = false;
        let sw = false;
        let sr = false;
        for (t of toks) {
            if (inStringList(t, VARS[0..])) { if (sv) return false; sv = true; }
            else if (std.mem.eql(u8, t, "full-width") || std.mem.eql(u8, t, "proportional-width")) { if (sw) return false; sw = true; }
            else if (std.mem.eql(u8, t, "ruby")) { if (sr) return false; sr = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "align-content") || std.mem.eql(u8, prop, "justify-content") ||
        std.mem.eql(u8, prop, "align-items") || std.mem.eql(u8, prop, "justify-items") ||
        std.mem.eql(u8, prop, "align-self") || std.mem.eql(u8, prop, "justify-self") ||
        std.mem.eql(u8, prop, "place-content") || std.mem.eql(u8, prop, "place-items") || std.mem.eql(u8, prop, "place-self")) {
        if (std.mem.eql(u8, prop, "align-content") || std.mem.eql(u8, prop, "justify-content")) {
            if (r := callGlobalBool1Bool(vctx, "__capsurf_is_valid_css_content_dist", v_lower, std.mem.eql(u8, prop, "justify-content"))) return r;
        }
        if (std.mem.eql(u8, prop, "align-items") || std.mem.eql(u8, prop, "align-self")) {
            if (std.mem.eql(u8, prop, "align-self") && std.mem.eql(u8, v_lower, "anchor-center")) return true;
            if (r := callGlobalBool1Bool(vctx, "__capsurf_is_valid_css_align_self_or_items", v_lower, std.mem.eql(u8, prop, "align-self"))) return r;
        }
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 0) return false;
        if (startsWith(prop, "place-")) {
            const kind = prop[6..];
            const a_parts: [2][]const u8 = ["align-", kind];
            const j_parts: [2][]const u8 = ["justify-", kind];
            const a_prop = std.mem.concat(vctx.alloc, u8, a_parts[0..]) catch return false;
            const j_prop = std.mem.concat(vctx.alloc, u8, j_parts[0..]) catch return false;
            const next = consumeAlignTokens(toks, 0, a_prop);
            if (next == -1) return false;
            const nu = @as(usize, @intCast(next));
            if (nu == toks.len) return true;
            return consumeAlignTokens(toks, nu, j_prop) == @as(i32, @intCast(toks.len));
        }
        return consumeAlignTokens(toks, 0, prop) == @as(i32, @intCast(toks.len));
    }
    if (std.mem.eql(u8, prop, "grid-auto-flow")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_grid_auto_flow", v_lower)) return r;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 2) return false;
        let s_ax = false;
        let s_dn = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "row") || std.mem.eql(u8, t, "column")) { if (s_ax) return false; s_ax = true; }
            else if (std.mem.eql(u8, t, "dense")) { if (s_dn) return false; s_dn = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "counter-reset") || std.mem.eql(u8, prop, "counter-increment") || std.mem.eql(u8, prop, "counter-set")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "none")) return true;
        if (toks.len == 0) return false;
        let i: usize = 0;
        while (i < toks.len) {
            const t = toks[i];
            if (containsStr(t, ",")) return false;
            let ok_name = isValidCustomIdent(t) && !startsWith(t, "--");
            if (!ok_name && std.mem.eql(u8, prop, "counter-reset") && startsWith(t, "reversed(") && endsWith(t, ")")) {
                const inn = trimCss(t[9 .. t.len - 1]);
                ok_name = isValidCustomIdent(inn) && !startsWith(inn, "--");
            }
            if (!ok_name) return false;
            i += 1;
            if (i < toks.len && (isSignedInt(toks[i]) || startsWithAnyFuncIgnoreCase(toks[i], SL_128[0..]))) i += 1;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "aspect-ratio")) {
        let spaced: std.ArrayListUnmanaged(u8) = .empty;
        for (ch of v_lower) {
            if (ch == '/') spaced.appendSlice(vctx.alloc, " / ") catch return false
            else spaced.append(vctx.alloc, ch) catch return false;
        }
        const toks = splitCssTokens(vctx.alloc, spaced.items);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "auto")) return true;

        let idx: usize = 0;
        let len = toks.len;
        if (len > 0 && std.mem.eql(u8, toks[0], "auto")) idx = 1
        else if (len > 0 && std.mem.eql(u8, toks[len - 1], "auto")) len -= 1;
        if (len < idx) return false;
        const rem = len - idx;
        if (rem == 1) return (startsWithAnyFuncIgnoreCase(toks[idx], SL_129[0..]) || (isNonNegNumber(toks[idx]) && !startsWith(toks[idx], "-")));
        if (rem == 3 && std.mem.eql(u8, toks[idx + 1], "/")) return (startsWithAnyFuncIgnoreCase(toks[idx], SL_129[0..]) || (isNonNegNumber(toks[idx]) && !startsWith(toks[idx], "-"))) && (startsWithAnyFuncIgnoreCase(toks[idx + 2], SL_129[0..]) || (isNonNegNumber(toks[idx + 2]) && !startsWith(toks[idx + 2], "-")));
        return false;
    }
    if (std.mem.eql(u8, prop, "text-overflow")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1 || toks.len > 2) return false;
        for (t of toks) {
            if (!eqlIgnoreCase(t, "clip") && !eqlIgnoreCase(t, "ellipsis") && !isQuotedString(t)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "scrollbar-gutter")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return std.mem.eql(u8, toks[0], "auto") || std.mem.eql(u8, toks[0], "stable");
        if (toks.len == 2) {
            return (std.mem.eql(u8, toks[0], "stable") && std.mem.eql(u8, toks[1], "both-edges")) ||
                (std.mem.eql(u8, toks[0], "both-edges") && std.mem.eql(u8, toks[1], "stable"));
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "-webkit-line-clamp")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        return std.mem.eql(u8, toks[0], "none") || startsWithAnyFuncIgnoreCase(toks[0], SL_130[0..]) || isPositiveInt(toks[0]);
    }
    if (std.mem.eql(u8, prop, "max-lines")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);

        if (toks.len == 1) return std.mem.eql(u8, toks[0], "auto") || (isPositiveInt(toks[0]) || startsWithAnyFuncIgnoreCase(toks[0], SL_131[0..]));
        if (toks.len == 2) return (std.mem.eql(u8, toks[0], "auto") && (isPositiveInt(toks[1]) || startsWithAnyFuncIgnoreCase(toks[1], SL_131[0..]))) || (std.mem.eql(u8, toks[1], "auto") && (isPositiveInt(toks[0]) || startsWithAnyFuncIgnoreCase(toks[0], SL_131[0..])));
        return false;
    }
    if (std.mem.eql(u8, prop, "line-clamp")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0) return false;
        if (toks.len == 1 && eqlIgnoreCase(toks[0], "none")) return true;
        let items = toks;
        if (eqlIgnoreCase(toks[toks.len - 1], "-webkit-legacy")) {
            items = toks[0 .. toks.len - 1];
            if (items.len == 0) return false;
        }
        let seen_int = false;
        let seen_ell = false;
        for (t of items) {
            const tl = toLowerAlloc(vctx.alloc, t);
            if (!seen_int && (isPositiveInt(t) || startsWithAnyFuncIgnoreCase(t, SL_132[0..]))) {
                seen_int = true;
            } else if (!seen_ell && (std.mem.eql(u8, tl, "auto") || std.mem.eql(u8, tl, "ellipsis") || std.mem.eql(u8, tl, "no-ellipsis") || isQuotedString(t))) {
                seen_ell = true;
            } else {
                return false;
            }
        }
        return seen_int || seen_ell;
    }
    if (std.mem.eql(u8, prop, "overflow-clip-margin")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1 || toks.len > 2) return false;
        let has_box = false;
        let has_len = false;
        for (t of toks) {
            const tl = toLowerAlloc(vctx.alloc, t);
            if (!has_box && (std.mem.eql(u8, tl, "content-box") || std.mem.eql(u8, tl, "padding-box") || std.mem.eql(u8, tl, "border-box"))) {
                has_box = true;
            } else if (!has_len && !containsStr(tl, "%") && isValidLenPct(vctx, tl, true)) {
                has_len = true;
            } else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "contain")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_contain", v_lower)) return r;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 0) return false;
        if (toks.len == 1 && (std.mem.eql(u8, toks[0], "none") || std.mem.eql(u8, toks[0], "strict") || std.mem.eql(u8, toks[0], "content"))) return true;
        let h_sz = false;
        let h_isz = false;
        let h_lay = false;
        let h_st = false;
        let h_pt = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "size")) { if (h_sz || h_isz) return false; h_sz = true; }
            else if (std.mem.eql(u8, t, "inline-size")) { if (h_sz || h_isz) return false; h_isz = true; }
            else if (std.mem.eql(u8, t, "layout")) { if (h_lay) return false; h_lay = true; }
            else if (std.mem.eql(u8, t, "style")) { if (h_st) return false; h_st = true; }
            else if (std.mem.eql(u8, t, "paint")) { if (h_pt) return false; h_pt = true; }
            else return false;
        }
        return h_sz || h_isz || h_lay || h_st || h_pt;
    }
    if (std.mem.eql(u8, prop, "contain-intrinsic-size")) return isValidContainIntrinsicSize(vctx.alloc, trimmed);
    if (std.mem.eql(u8, prop, "contain-intrinsic-width") || std.mem.eql(u8, prop, "contain-intrinsic-height") ||
        std.mem.eql(u8, prop, "contain-intrinsic-inline-size") || std.mem.eql(u8, prop, "contain-intrinsic-block-size")) {
        return isValidSingleIntrinsic(splitCssTokens(vctx.alloc, trimmed));
    }
    if (std.mem.eql(u8, prop, "shape-image-threshold")) {
        if (endsWith(v_lower, "%")) return isPlainNumber(v_lower[0 .. v_lower.len - 1]);
        return isPlainNumber(v_lower) || startsWithAnyFuncIgnoreCase(v_lower, SL_133[0..]);
    }
    if (std.mem.eql(u8, prop, "shape-margin")) return isValidLenPct(vctx, v_lower, false);
    if (std.mem.eql(u8, prop, "scroll-snap-type")) {
        const AXIS: [5][]const u8 = ["x", "y", "block", "inline", "both"];
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return std.mem.eql(u8, toks[0], "none") || inStringList(toks[0], AXIS[0..]);
        if (toks.len == 2) return inStringList(toks[0], AXIS[0..]) && (std.mem.eql(u8, toks[1], "mandatory") || std.mem.eql(u8, toks[1], "proximity"));
        return false;
    }
    if (std.mem.eql(u8, prop, "scroll-snap-align")) {
        const VALS: [4][]const u8 = ["none", "start", "end", "center"];
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return inStringList(toks[0], VALS[0..]);
        if (toks.len == 2) return inStringList(toks[0], VALS[0..]) && inStringList(toks[1], VALS[0..]);
        return false;
    }
    if (std.mem.eql(u8, prop, "scroll-margin-top") || std.mem.eql(u8, prop, "scroll-margin-right") || std.mem.eql(u8, prop, "scroll-margin-bottom") || std.mem.eql(u8, prop, "scroll-margin-left") ||
        std.mem.eql(u8, prop, "scroll-margin-block-start") || std.mem.eql(u8, prop, "scroll-margin-block-end") || std.mem.eql(u8, prop, "scroll-margin-inline-start") || std.mem.eql(u8, prop, "scroll-margin-inline-end") ||
        std.mem.eql(u8, prop, "scroll-margin-block") || std.mem.eql(u8, prop, "scroll-margin-inline") || std.mem.eql(u8, prop, "scroll-margin")) {
        const max_n: usize = if (std.mem.eql(u8, prop, "scroll-margin")) 4 else if (std.mem.eql(u8, prop, "scroll-margin-block") || std.mem.eql(u8, prop, "scroll-margin-inline")) 2 else 1;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > max_n) return false;
        for (t of toks) {
            if (containsStr(t, "%") || !isValidLenPct(vctx, t, true)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "scroll-padding-top") || std.mem.eql(u8, prop, "scroll-padding-right") || std.mem.eql(u8, prop, "scroll-padding-bottom") || std.mem.eql(u8, prop, "scroll-padding-left") ||
        std.mem.eql(u8, prop, "scroll-padding-block-start") || std.mem.eql(u8, prop, "scroll-padding-block-end") || std.mem.eql(u8, prop, "scroll-padding-inline-start") || std.mem.eql(u8, prop, "scroll-padding-inline-end") ||
        std.mem.eql(u8, prop, "scroll-padding-block") || std.mem.eql(u8, prop, "scroll-padding-inline") || std.mem.eql(u8, prop, "scroll-padding")) {
        const max_n: usize = if (std.mem.eql(u8, prop, "scroll-padding")) 4 else if (std.mem.eql(u8, prop, "scroll-padding-block") || std.mem.eql(u8, prop, "scroll-padding-inline")) 2 else 1;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > max_n) return false;
        for (t of toks) {
            if (!std.mem.eql(u8, t, "auto") && !isValidLenPct(vctx, t, false)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "block-ellipsis")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        return toks.len == 1 && (eqlIgnoreCase(toks[0], "no-ellipsis") || eqlIgnoreCase(toks[0], "ellipsis") || isQuotedString(toks[0]));
    }
    if (std.mem.eql(u8, prop, "text-decoration-line")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && (std.mem.eql(u8, toks[0], "none") || std.mem.eql(u8, toks[0], "spelling-error") || std.mem.eql(u8, toks[0], "grammar-error"))) return true;
        if (toks.len < 1 || toks.len > 4) return false;
        const FLAGS: [4][]const u8 = ["underline", "overline", "line-through", "blink"];
        let seen: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of toks) {
            if (!inStringList(t, FLAGS[0..]) || inStringList(t, seen.items)) return false;
            seen.append(vctx.alloc, t) catch return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "text-underline-position")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1 && std.mem.eql(u8, toks[0], "auto")) return true;
        if (toks.len < 1 || toks.len > 2) return false;
        let s_edge = false;
        let s_side = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "under") || std.mem.eql(u8, t, "from-font")) { if (s_edge) return false; s_edge = true; }
            else if (std.mem.eql(u8, t, "left") || std.mem.eql(u8, t, "right")) { if (s_side) return false; s_side = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "text-underline-offset")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        return toks.len == 1 && (std.mem.eql(u8, toks[0], "auto") || isValidLenPct(vctx, toks[0], true));
    }
    if (std.mem.eql(u8, prop, "animation")) {
        const items = splitTopLevelComma(vctx.alloc, trimmed);
        if (items.len == 0) return false;
        const TF_KW: [7][]const u8 = ["linear", "ease", "ease-in", "ease-out", "ease-in-out", "step-start", "step-end"];
        const DIR: [4][]const u8 = ["normal", "reverse", "alternate", "alternate-reverse"];
        const FILL: [4][]const u8 = ["none", "forwards", "backwards", "both"];
        const PLAY: [2][]const u8 = ["running", "paused"];
        for (item of items) {
            const p = splitCssTokens(vctx.alloc, item);
            if (p.len == 0) return false;
            let seen_time: usize = 0;
            let seen_tf = false;
            let seen_iter = false;
            let seen_dir = false;
            let seen_fill = false;
            let seen_play = false;
            let seen_name = false;
            for (t of p) {
                const tl = toLowerAlloc(vctx.alloc, t);
                if (!seen_tf && (inStringList(tl, TF_KW[0..]) || startsWithAnyFuncIgnoreCase(tl, SL_134[0..]))) {
                    seen_tf = true;
                } else if (seen_time < 2 && scanNumberPrefix(tl) != null && (endsWith(tl, "ms") || endsWith(tl, "s"))) {
                    const nend = scanNumberPrefix(tl) orelse return false;
                    if (!inStringList(tl[nend..], VALID_TIME_UNITS[0..])) return false;
                    const nv = parseFloatSlice(tl[0..nend]) orelse return false;
                    if (seen_time == 0 && nv < 0.0) return false;
                    seen_time += 1;
                } else if (!seen_iter && (std.mem.eql(u8, tl, "infinite") || (isNonNegNumber(tl) && !startsWith(tl, "-")))) {
                    seen_iter = true;
                } else if (!seen_dir && inStringList(tl, DIR[0..])) {
                    seen_dir = true;
                } else if (!seen_fill && inStringList(tl, FILL[0..])) {
                    seen_fill = true;
                } else if (!seen_play && inStringList(tl, PLAY[0..])) {
                    seen_play = true;
                } else if (!seen_name && ((isQuotedString(t) && t.len > 2) || isValidCustomIdent(t))) {
                    seen_name = true;
                } else {
                    return false;
                }
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "animation-composition")) {
        const items = splitTopLevelComma(vctx.alloc, v_lower);
        if (items.len == 0) return false;
        for (it of items) {
            if (!std.mem.eql(u8, it, "replace") && !std.mem.eql(u8, it, "add") && !std.mem.eql(u8, it, "accumulate")) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "animation-range") || std.mem.eql(u8, prop, "animation-range-start") || std.mem.eql(u8, prop, "animation-range-end")) {
        const RANGE_NAMES: [6][]const u8 = ["cover", "contain", "entry", "exit", "entry-crossing", "exit-crossing"];
        const items = splitTopLevelComma(vctx.alloc, v_lower);
        if (items.len == 0) return false;
        if (std.mem.eql(u8, prop, "animation-range")) {
            for (it of items) {
                const toks = splitCssTokens(vctx.alloc, it);
                if (toks.len == 0 || toks.len > 4) return false;
                let idx: usize = 0;
                let pass: usize = 0;
                while (pass < 2 && idx < toks.len) : (pass += 1) {
                    const t = toks[idx];
                    idx += 1;
                    if (std.mem.eql(u8, t, "normal") || isValidLenPct(vctx, t, true)) continue;
                    if (inStringList(t, RANGE_NAMES[0..])) {
                        if (idx < toks.len && isValidLenPct(vctx, toks[idx], true)) idx += 1;
                        continue;
                    }
                    return false;
                }
                if (idx != toks.len) return false;
            }
            return true;
        }
        for (it of items) {
            const toks = splitCssTokens(vctx.alloc, it);
            if (toks.len == 0 || toks.len > 2) return false;
            if (toks.len == 1) {
                if (!std.mem.eql(u8, toks[0], "normal") && !inStringList(toks[0], RANGE_NAMES[0..]) && !isValidLenPct(vctx, toks[0], true)) return false;
            } else {
                if (!inStringList(toks[0], RANGE_NAMES[0..]) || !isValidLenPct(vctx, toks[1], true)) return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "animation-name") || std.mem.eql(u8, prop, "transition-property")) {
        const items = splitTopLevelComma(vctx.alloc, trimmed);
        if (items.len == 0) return false;
        if (std.mem.eql(u8, prop, "transition-property") && items.len == 1 && eqlIgnoreCase(items[0], "none")) return true;
        for (it of items) {
            const toks = splitCssTokens(vctx.alloc, it);
            if (toks.len != 1) return false;
            const t = toks[0];
            if (std.mem.eql(u8, prop, "animation-name") && isQuotedString(t)) {
                if (t.len <= 2) return false;
                continue;
            }
            if (std.mem.eql(u8, prop, "transition-property") && eqlIgnoreCase(t, "none")) return false;
            if (inStringListIgnoreCase(t, SL_135[0..])) return false;
            if (!isValidCssIdent(t)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "transition")) {
        const items = splitTopLevelComma(vctx.alloc, trimmed);
        if (items.len == 0) return false;
        const TF_KW: [7][]const u8 = ["linear", "ease", "ease-in", "ease-out", "ease-in-out", "step-start", "step-end"];
        for (item of items) {
            const p = splitCssTokens(vctx.alloc, item);
            if (p.len == 0) return false;
            let s_prop = false;
            let s_tf = false;
            let s_beh = false;
            let s_time: usize = 0;
            for (t of p) {
                const tl = toLowerAlloc(vctx.alloc, t);
                if (std.mem.eql(u8, tl, "normal") || std.mem.eql(u8, tl, "allow-discrete")) {
                    if (s_beh) return false; s_beh = true;
                } else if (inStringList(tl, TF_KW[0..]) || startsWithAnyFuncIgnoreCase(tl, SL_136[0..])) {
                    if (s_tf) return false; s_tf = true;
                } else if (std.mem.eql(u8, tl, "0") || (scanNumberPrefix(tl) != null && (endsWith(tl, "ms") || endsWith(tl, "s")))) {
                    if (s_time >= 2) return false;
                    if (s_time == 0 && startsWith(tl, "-")) return false;
                    s_time += 1;
                } else if (std.mem.eql(u8, tl, "none") || isValidCustomIdent(t) || startsWith(t, "--")) {
                    if (s_prop) return false; s_prop = true;
                } else return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "transition-behavior")) {
        const items = splitTopLevelComma(vctx.alloc, v_lower);
        if (items.len == 0) return false;
        for (it of items) {
            if (!std.mem.eql(u8, it, "normal") && !std.mem.eql(u8, it, "allow-discrete")) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "transition-timing-function") || std.mem.eql(u8, prop, "animation-timing-function")) {
        const items = splitTopLevelComma(vctx.alloc, v_lower);
        if (items.len == 0) return false;
        const KW: [7][]const u8 = ["linear", "ease", "ease-in", "ease-out", "ease-in-out", "step-start", "step-end"];
        const STEP_POS: [6][]const u8 = ["start", "end", "jump-start", "jump-end", "jump-none", "jump-both"];
        for (item of items) {
            const toks = splitCssTokens(vctx.alloc, item);
            if (toks.len != 1) return false;
            const t = toks[0];
            if (inStringList(t, KW[0..])) continue;
            if (startsWith(t, "cubic-bezier(") && endsWith(t, ")")) {
                const args = splitTopLevelComma(vctx.alloc, t[13 .. t.len - 1]);
                if (args.len != 4) return false;
                for (a of args) {
                    if (!isPlainNumber(a) && !startsWithAnyFuncIgnoreCase(a, SL_137[0..])) return false;
                }
                if (v0 := parseFloatSlice(args[0])) { if (v0 < 0.0 || v0 > 1.0) return false; }
                if (v2 := parseFloatSlice(args[2])) { if (v2 < 0.0 || v2 > 1.0) return false; }
                continue;
            }
            if (startsWith(t, "steps(") && endsWith(t, ")")) {
                const args = splitTopLevelComma(vctx.alloc, t[6 .. t.len - 1]);
                if (args.len < 1 || args.len > 2) return false;
                if (args.len == 2 && !inStringList(args[1], STEP_POS[0..])) return false;
                if (isNonNegInt(args[0])) {
                    const n = std.fmt.parseInt(i64, args[0], 10) catch return false;
                    const min_n: i64 = if (args.len == 2 && std.mem.eql(u8, args[1], "jump-none")) 2 else 1;
                    if (n < min_n) return false;
                    continue;
                }
                if (startsWithAnyFuncIgnoreCase(args[0], SL_138[0..])) {
                    if (startsWith(args[0], "calc(")) {
                        if (!isValidCalcSyntax(vctx, args[0])) return false;
                        if (endsWith(args[0], ")") && hasCalcDivByZero(args[0][5 .. args[0].len - 1])) return false;
                    }
                    continue;
                }
                return false;
            }
            if (startsWith(t, "linear(") && endsWith(t, ")")) {
                const inner = trimCss(t[7 .. t.len - 1]);
                if (inner.len == 0) return false;
                const stops = splitTopLevelComma(vctx.alloc, inner);
                if (stops.len < 2) return false;
                for (st of stops) {
                    const st_toks = splitCssTokens(vctx.alloc, st);
                    if (st_toks.len < 1 || st_toks.len > 3) return false;
                    if (!isPlainNumber(st_toks[0]) && !startsWithAnyFuncIgnoreCase(st_toks[0], SL_139[0..])) return false;
                    let pi: usize = 1;
                    while (pi < st_toks.len) : (pi += 1) {
                        const pt = st_toks[pi];
                        const is_pct = endsWith(pt, "%") && isPlainNumber(pt[0 .. pt.len - 1]);
                        if (!is_pct && !(startsWithAnyFuncIgnoreCase(pt, SL_140[0..]) && isValidCalcSyntax(vctx, pt))) return false;
                    }
                }
                continue;
            }
            return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "text-wrap")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 2) return false;
        let sm = false;
        let ss = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "wrap") || std.mem.eql(u8, t, "nowrap")) { if (sm) return false; sm = true; }
            else if (inStringList(t, SL_141[0..])) { if (ss) return false; ss = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "text-decoration-thickness")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        return toks.len == 1 && (std.mem.eql(u8, toks[0], "auto") || std.mem.eql(u8, toks[0], "from-font") || isValidLenPct(vctx, toks[0], true));
    }
    if (std.mem.eql(u8, prop, "text-shadow")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        const layers = splitTopLevelComma(vctx.alloc, trimmed);
        if (layers.len == 0) return false;
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len < 2 || toks.len > 4) return false;
            let color_cnt: usize = 0;
            let lens: std.ArrayListUnmanaged([]const u8) = .empty;
            for (tok of toks) {
                if (!containsStr(tok, "%") && isValidLenPct(vctx, tok, true)) {
                    lens.append(vctx.alloc, tok) catch return false;
                } else if (isValidColor(vctx, tok)) {
                    color_cnt += 1;
                    if (color_cnt > 1) return false;
                } else return false;
            }
            if (lens.items.len < 2 || lens.items.len > 3) return false;
            if (lens.items.len == 3 && (containsStr(lens.items[2], "%") || !isValidLenPct(vctx, lens.items[2], false))) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "box-shadow")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_box_shadow", trimmed)) return r;
        if (std.mem.eql(u8, v_lower, "none")) return true;
        const layers = splitTopLevelComma(vctx.alloc, trimmed);
        if (layers.len == 0) return false;
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len < 2 || toks.len > 6) return false;
            let color_cnt: usize = 0;
            let inset_cnt: usize = 0;
            let len_phase: usize = 0;
            let lens: std.ArrayListUnmanaged([]const u8) = .empty;
            for (tok of toks) {
                if (!containsStr(tok, "%") && isValidLenPct(vctx, tok, true)) {
                    if (len_phase == 2) return false;
                    len_phase = 1;
                    lens.append(vctx.alloc, tok) catch return false;
                } else {
                    if (len_phase == 1) len_phase = 2;
                    if (eqlIgnoreCase(tok, "inset")) {
                        inset_cnt += 1;
                        if (inset_cnt > 1) return false;
                    } else if (isValidColor(vctx, tok)) {
                        color_cnt += 1;
                        if (color_cnt > 1) return false;
                    } else return false;
                }
            }
            if (lens.items.len < 2 || lens.items.len > 4) return false;
            if (lens.items.len >= 3 && (containsStr(lens.items[2], "%") || !isValidLenPct(vctx, lens.items[2], false))) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "box-shadow-blur")) {
        const layers = splitTopLevelComma(vctx.alloc, trimmed);
        if (layers.len == 0) return false;
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len != 1 || containsStr(toks[0], "%") || !isValidLenPct(vctx, toks[0], false)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "box-shadow-spread")) {
        const layers = splitTopLevelComma(vctx.alloc, trimmed);
        if (layers.len == 0) return false;
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len != 1 || containsStr(toks[0], "%") || !isValidLenPct(vctx, toks[0], true)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "box-shadow-color")) {
        const layers = splitTopLevelComma(vctx.alloc, trimmed);
        if (layers.len == 0) return false;
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len != 1 || !isValidColor(vctx, toks[0])) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "box-shadow-offset")) {
        const layers = splitTopLevelComma(vctx.alloc, trimmed);
        if (layers.len == 0) return false;
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, layer);
            if (toks.len < 1 || toks.len > 2) return false;
            for (t of toks) {
                if (containsStr(t, "%") || !isValidLenPct(vctx, t, true)) return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "box-shadow-position")) {
        const layers = splitTopLevelComma(vctx.alloc, trimmed);
        if (layers.len == 0) return false;
        for (layer of layers) {
            const toks = splitCssTokens(vctx.alloc, toLowerAlloc(vctx.alloc, layer));
            if (toks.len != 1 || (!std.mem.eql(u8, toks[0], "inset") && !std.mem.eql(u8, toks[0], "outset"))) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "border-clip")) {
        if (std.mem.eql(u8, v_lower, "normal")) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0) return false;
        for (t of toks) {
            if (!isGridFr(t) && !isValidLenPct(vctx, t, false)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "text-decoration-skip-spaces")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return inStringList(toks[0], SL_142[0..]);
        if (toks.len == 2) return (std.mem.eql(u8, toks[0], "start") && std.mem.eql(u8, toks[1], "end")) || (std.mem.eql(u8, toks[0], "end") && std.mem.eql(u8, toks[1], "start"));
        return false;
    }
    if (std.mem.eql(u8, prop, "text-decoration-inset")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return std.mem.eql(u8, toks[0], "auto") || isValidLenPct(vctx, toks[0], true);
        if (toks.len == 2) return isValidLenPct(vctx, toks[0], true) && isValidLenPct(vctx, toks[1], true);
        return false;
    }
    if (std.mem.eql(u8, prop, "text-emphasis-position")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return std.mem.eql(u8, toks[0], "auto") || std.mem.eql(u8, toks[0], "over") || std.mem.eql(u8, toks[0], "under");
        if (toks.len == 2) {
            return ((std.mem.eql(u8, toks[0], "over") || std.mem.eql(u8, toks[0], "under")) && (std.mem.eql(u8, toks[1], "left") || std.mem.eql(u8, toks[1], "right"))) ||
                ((std.mem.eql(u8, toks[0], "left") || std.mem.eql(u8, toks[0], "right")) && (std.mem.eql(u8, toks[1], "over") || std.mem.eql(u8, toks[1], "under")));
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "text-emphasis-style")) {
        const SHAPE: [5][]const u8 = ["dot", "circle", "double-circle", "triangle", "sesame"];
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 1) {
            const tl = toLowerAlloc(vctx.alloc, toks[0]);
            return std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "filled") || std.mem.eql(u8, tl, "open") ||
                inStringList(tl, SHAPE[0..]) || isQuotedString(toks[0]);
        }
        if (toks.len == 2) {
            const a = toLowerAlloc(vctx.alloc, toks[0]);
            const b = toLowerAlloc(vctx.alloc, toks[1]);
            const a_fill = std.mem.eql(u8, a, "filled") || std.mem.eql(u8, a, "open");
            const b_fill = std.mem.eql(u8, b, "filled") || std.mem.eql(u8, b, "open");
            return (a_fill && inStringList(b, SHAPE[0..])) || (inStringList(a, SHAPE[0..]) && b_fill);
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "text-emphasis")) {
        const SHAPE: [5][]const u8 = ["dot", "circle", "double-circle", "triangle", "sesame"];
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1 || toks.len > 3) return false;
        let has_fill = false;
        let has_shape = false;
        let has_str = false;
        let has_col = false;
        for (t of toks) {
            const tl = toLowerAlloc(vctx.alloc, t);
            if (std.mem.eql(u8, tl, "none")) { if (has_fill || has_shape || has_str) return false; has_shape = true; }
            else if (std.mem.eql(u8, tl, "filled") || std.mem.eql(u8, tl, "open")) { if (has_fill || has_str) return false; has_fill = true; }
            else if (inStringList(tl, SHAPE[0..])) { if (has_shape || has_str) return false; has_shape = true; }
            else if (isQuotedString(t)) { if (has_fill || has_shape || has_str) return false; has_str = true; }
            else if (isValidColor(vctx, t)) { if (has_col) return false; has_col = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "outline") || std.mem.eql(u8, prop, "border") || std.mem.eql(u8, prop, "column-rule") || std.mem.eql(u8, prop, "row-rule") || std.mem.eql(u8, prop, "rule") ||
        std.mem.eql(u8, prop, "border-top") || std.mem.eql(u8, prop, "border-right") || std.mem.eql(u8, prop, "border-bottom") || std.mem.eql(u8, prop, "border-left") ||
        std.mem.eql(u8, prop, "border-block") || std.mem.eql(u8, prop, "border-inline") ||
        std.mem.eql(u8, prop, "border-block-start") || std.mem.eql(u8, prop, "border-block-end") || std.mem.eql(u8, prop, "border-inline-start") || std.mem.eql(u8, prop, "border-inline-end")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1 || toks.len > 3) return false;
        let seen_w = false;
        let seen_s = false;
        let seen_c = false;
        for (t of toks) {
            const tl = toLowerAlloc(vctx.alloc, t);
            const is_style = if (std.mem.eql(u8, prop, "outline")) (std.mem.eql(u8, tl, "auto") || (!std.mem.eql(u8, tl, "hidden") && inStringList(tl, LINE_STYLE_KW[0..]))) else inStringList(tl, LINE_STYLE_KW[0..]);
            if (is_style) { if (seen_s) return false; seen_s = true; }
            else if (std.mem.eql(u8, tl, "thin") || std.mem.eql(u8, tl, "medium") || std.mem.eql(u8, tl, "thick") || std.mem.eql(u8, tl, "hairline") ||
                (!containsStr(tl, "%") && isValidLenPct(vctx, tl, false))) {
                if (seen_w) return false; seen_w = true;
            } else if (isValidColor(vctx, t) || (std.mem.eql(u8, prop, "outline") && std.mem.eql(u8, tl, "invert"))) {
                if (seen_c) return false; seen_c = true;
            } else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "text-decoration")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1) return false;
        const LINES: [4][]const u8 = ["underline", "overline", "line-through", "blink"];
        const STYLES: [5][]const u8 = ["solid", "double", "dotted", "dashed", "wavy"];
        let seen_style = false;
        let seen_col = false;
        let seen_thick = false;
        let seen_lg = false;
        let in_lg = false;
        let seen_lines: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of toks) {
            const tl = toLowerAlloc(vctx.alloc, t);
            if (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "spelling-error") || std.mem.eql(u8, tl, "grammar-error")) {
                if (in_lg || seen_lg || seen_lines.items.len > 0) return false;
                seen_lg = true;
            } else if (inStringList(tl, LINES[0..])) {
                if ((seen_lg && !in_lg) || inStringList(tl, seen_lines.items)) return false;
                seen_lines.append(vctx.alloc, tl) catch return false;
                seen_lg = true;
                in_lg = true;
            } else {
                in_lg = false;
                if (inStringList(tl, STYLES[0..])) { if (seen_style) return false; seen_style = true; }
                else if (std.mem.eql(u8, tl, "auto") || std.mem.eql(u8, tl, "from-font") || isValidLenPct(vctx, tl, false)) { if (seen_thick) return false; seen_thick = true; }
                else if (isValidColor(vctx, t)) { if (seen_col) return false; seen_col = true; }
                else return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "grid-template-areas")) return isValidGridTemplateAreasRows(vctx.alloc, trimmed);
    if (std.mem.eql(u8, prop, "list-style-type")) {
        if (!startsWith(v_lower, "symbols(")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_list_style_type", trimmed)) return r;
        }
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (eqlIgnoreCase(t, "none") || isQuotedString(t)) return true;
        if (startsWithIgnoreCase(t, "symbols(")) return isValidSymbolsFn(vctx.alloc, t);
        return !inStringListIgnoreCase(t, SL_143[0..]) && isValidCssIdentNoDashesOnly(t);
    }
    if (std.mem.eql(u8, prop, "list-style-image")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len != 1) return false;
        return eqlIgnoreCase(toks[0], "none") || startsWithIgnoreCase(toks[0], "url(") || isValidGradientFuncPrefix(toks[0]);
    }
    if (std.mem.eql(u8, prop, "list-style")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len < 1 || toks.len > 3) return false;
        let s_pos = false;
        let s_img = false;
        let s_type = false;
        let none_cnt: usize = 0;
        for (t of toks) {
            const tl = toLowerAlloc(vctx.alloc, t);
            if (std.mem.eql(u8, tl, "inside") || std.mem.eql(u8, tl, "outside")) {
                if (!s_pos) s_pos = true
                else if (std.mem.eql(u8, tl, "outside") && !s_type) s_type = true
                else return false;
            } else if (std.mem.eql(u8, tl, "none")) {
                none_cnt += 1;
                if (none_cnt > 2) return false;
            } else if (startsWithIgnoreCase(t, "url(") || isValidGradientFuncPrefix(t)) {
                if (s_img) return false; s_img = true;
            } else if (startsWithIgnoreCase(t, "symbols(")) {
                if (s_type || !isValidSymbolsFn(vctx.alloc, t)) return false;
                s_type = true;
            } else if (isQuotedString(t) || (isValidCssIdentNoDashesOnly(t) && !inStringList(tl, SL_144[0..]))) {
                if (s_type) return false; s_type = true;
            } else return false;
        }
        if (none_cnt > 0 && ((s_img && s_type) || (none_cnt == 2 && (s_img || s_type)))) return false;
        return true;
    }
    if ((startsWith(prop, "margin-") || startsWith(prop, "padding-")) && !inStringList(prop, STANDARD_MARGIN_PADDING_PROPS[0..])) {
        return false;
    }
    if (std.mem.eql(u8, prop, "margin-trim")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return inStringList(toks[0], SL_145[0..]);
        if (toks.len == 2) return (std.mem.eql(u8, toks[0], "block-start") && std.mem.eql(u8, toks[1], "block-end")) || (std.mem.eql(u8, toks[0], "block-end") && std.mem.eql(u8, toks[1], "block-start"));
        return false;
    }
    if (std.mem.eql(u8, prop, "ruby-align")) return inStringList(v_lower, SL_146[0..]);
    if (std.mem.eql(u8, prop, "ruby-merge")) return inStringList(v_lower, SL_147[0..]);
    if (std.mem.eql(u8, prop, "ruby-overhang")) return inStringList(v_lower, SL_148[0..]);
    if (std.mem.eql(u8, prop, "ruby-position")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return inStringList(toks[0], SL_149[0..]);
        if (toks.len == 2) {
            return (std.mem.eql(u8, toks[0], "alternate") && (std.mem.eql(u8, toks[1], "over") || std.mem.eql(u8, toks[1], "under"))) ||
                (std.mem.eql(u8, toks[1], "alternate") && (std.mem.eql(u8, toks[0], "over") || std.mem.eql(u8, toks[0], "under")));
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "grid-row-start") || std.mem.eql(u8, prop, "grid-row-end") || std.mem.eql(u8, prop, "grid-column-start") || std.mem.eql(u8, prop, "grid-column-end")) {
        return isValidGridLine(vctx.alloc, trimmed);
    }
    if (std.mem.eql(u8, prop, "grid-row") || std.mem.eql(u8, prop, "grid-column") || std.mem.eql(u8, prop, "grid-area")) {
        const max_segs: usize = if (std.mem.eql(u8, prop, "grid-area")) 4 else 2;
        const segs = splitTopLevelSlashGrid(vctx.alloc, trimmed) orelse return false;
        if (segs.len == 0 || segs.len > max_segs) return false;
        for (seg of segs) {
            if (!isValidGridLine(vctx.alloc, seg)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "block-step-align")) return inStringList(v_lower, SL_150[0..]);
    if (std.mem.eql(u8, prop, "block-step-insert")) return inStringList(v_lower, SL_151[0..]);
    if (std.mem.eql(u8, prop, "block-step-round")) return inStringList(v_lower, SL_152[0..]);
    if (std.mem.eql(u8, prop, "block-step-size")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        return !containsStr(v_lower, "%") && isValidLenPct(vctx, v_lower, false);
    }
    if (std.mem.eql(u8, prop, "block-step")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 4) return false;
        let s_sz = false;
        let s_ins = false;
        let s_al = false;
        let s_rd = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "margin-box") || std.mem.eql(u8, t, "padding-box") || std.mem.eql(u8, t, "content-box")) { if (s_ins) return false; s_ins = true; }
            else if (std.mem.eql(u8, t, "auto") || std.mem.eql(u8, t, "center") || std.mem.eql(u8, t, "start") || std.mem.eql(u8, t, "end")) { if (s_al) return false; s_al = true; }
            else if (std.mem.eql(u8, t, "up") || std.mem.eql(u8, t, "down") || std.mem.eql(u8, t, "nearest")) { if (s_rd) return false; s_rd = true; }
            else if (std.mem.eql(u8, t, "none") || (!containsStr(t, "%") && isValidLenPct(vctx, t, false))) { if (s_sz) return false; s_sz = true; }
            else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "image-orientation")) return std.mem.eql(u8, v_lower, "from-image") || std.mem.eql(u8, v_lower, "none");
    if (std.mem.eql(u8, prop, "accent-color")) return std.mem.eql(u8, v_lower, "auto") || isValidColor(vctx, trimmed);
    if (std.mem.eql(u8, prop, "alignment-baseline")) {
        return inStringList(v_lower, SL_153[0..]);
    }
    if (std.mem.eql(u8, prop, "baseline-shift")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        return inStringList(toks[0], SL_154[0..]) || isValidLenPct(vctx, toks[0], true);
    }
    if (std.mem.eql(u8, prop, "glyph-orientation-vertical")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        return std.mem.eql(u8, toks[0], "auto") || isAngleOrMathTok(toks[0]);
    }
    if (std.mem.eql(u8, prop, "kerning")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        if (std.mem.eql(u8, toks[0], "auto") || isValidLenPct(vctx, toks[0], true)) return true;
        if (nend := scanNumberPrefix(toks[0])) {
            return nend == toks[0].len;
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "anchor-scope")) {
        if (std.mem.eql(u8, v_lower, "none") || std.mem.eql(u8, v_lower, "all")) return true;
        const items = splitTopLevelComma(vctx.alloc, trimmed);
        if (items.len == 0) return false;
        for (it of items) {
            const toks = splitCssTokens(vctx.alloc, it);
            if (toks.len != 1 || !isValidDashedIdent(toks[0])) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "position-try-order")) {
        return inStringList(v_lower, SL_155[0..]);
    }
    if (std.mem.eql(u8, prop, "position-try-fallbacks")) return isValidPositionTryFallbacks(vctx.alloc, trimmed);
    if (std.mem.eql(u8, prop, "position-try")) {
        const ORDERS: [5][]const u8 = ["normal", "most-width", "most-height", "most-block-size", "most-inline-size"];
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0) return false;
        let rest = trimmed;
        if (inStringListIgnoreCase(toks[0], ORDERS[0..])) rest = trimCss(trimmed[toks[0].len..]);
        return isValidPositionTryFallbacks(vctx.alloc, rest);
    }
    if (std.mem.eql(u8, prop, "container-name")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0) return false;
        for (t of toks) {
            if (containsStr(t, ",") || startsWith(t, "\"") || startsWith(t, "'") || startsWith(t, "#") || scanNumberPrefix(t) != null || containsStr(t, "(")) return false;
            if (inStringListIgnoreCase(t, SL_156[0..])) return false;
            if (!isValidCssIdent(t)) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "container-type")) {
        if (std.mem.eql(u8, v_lower, "normal")) return true;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 3) return false;
        let has_sz = false;
        let has_ss = false;
        let has_anc = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "size") || std.mem.eql(u8, t, "inline-size")) {
                if (has_sz) return false;
                has_sz = true;
            } else if (std.mem.eql(u8, t, "scroll-state")) {
                if (has_ss) return false;
                has_ss = true;
            } else if (std.mem.eql(u8, t, "anchored")) {
                if (has_anc) return false;
                has_anc = true;
            } else {
                return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "container")) {
        const slash = splitTopLevelSlash(vctx.alloc, trimmed);
        if (slash.len == 1) return isValidCssValueNative(vctx, "container-name", slash[0]);
        if (slash.len == 2) return isValidCssValueNative(vctx, "container-name", slash[0]) && isValidCssValueNative(vctx, "container-type", slash[1]);
        return false;
    }
    if (std.mem.eql(u8, prop, "size") || std.mem.eql(u8, prop, "page-orientation")) return false;
    if (std.mem.eql(u8, prop, "page")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len != 1) return false;
        if (eqlIgnoreCase(toks[0], "auto")) return true;
        if (inStringListIgnoreCase(toks[0], SL_157[0..])) return false;
        if (startsWith(toks[0], "\"") || startsWith(toks[0], "'") || containsStr(toks[0], "(")) return false;
        return isValidCssIdent(toks[0]);
    }
    if (std.mem.eql(u8, prop, "position-area")) {
        return isValidPositionArea(vctx.alloc, v_lower);
    }
    if (std.mem.eql(u8, prop, "position-visibility")) {
        if (std.mem.eql(u8, v_lower, "always")) return true;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 3) return false;
        let seen: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of toks) {
            if (!std.mem.eql(u8, t, "anchors-valid") && !std.mem.eql(u8, t, "anchors-visible") && !std.mem.eql(u8, t, "no-overflow")) return false;
            if (inStringList(t, seen.items)) return false;
            seen.append(vctx.alloc, t) catch return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "initial-letter")) {
        if (std.mem.eql(u8, v_lower, "normal")) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0 || toks.len > 2) return false;
        if (toks.len == 1) return isInitialLetterNum(toks[0], false);
        if (eqlIgnoreCase(toks[0], "drop") || eqlIgnoreCase(toks[0], "raise")) return isInitialLetterNum(toks[1], false);
        if (eqlIgnoreCase(toks[1], "drop") || eqlIgnoreCase(toks[1], "raise")) return isInitialLetterNum(toks[0], false);
        return isInitialLetterNum(toks[0], false) && isInitialLetterNum(toks[1], true);
    }
    if (std.mem.eql(u8, prop, "border-image-source") || std.mem.eql(u8, prop, "mask-border-source")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        if (splitTopLevelComma(vctx.alloc, trimmed).len != 1) return false;
        if (startsWithIgnoreCase(trimmed, "image-set(") || startsWithIgnoreCase(trimmed, "-webkit-image-set(")) return isValidImageSet(vctx, trimmed);
        return startsWithIgnoreCase(trimmed, "url(") || isValidGradientFuncPrefix(trimmed);
    }
    if (std.mem.eql(u8, prop, "border-image-width") || std.mem.eql(u8, prop, "mask-border-width")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 4) return false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "auto") || (!startsWith(t, "-") && isPlainNumber(t)) || isValidLenPct(vctx, t, false)) continue;
            return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "border-image-outset") || std.mem.eql(u8, prop, "mask-border-outset")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 4) return false;
        for (t of toks) {
            if ((!startsWith(t, "-") && isPlainNumber(t)) || (!containsStr(t, "%") && isValidLenPct(vctx, t, false)) || isValidCalcNumber(vctx, t)) continue;
            return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "border-image-repeat") || std.mem.eql(u8, prop, "mask-border-repeat")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 2) return false;
        for (t of toks) {
            if (!inStringList(t, SL_159[0..])) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "border-image-slice") || std.mem.eql(u8, prop, "mask-border-slice")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        let has_fill = false;
        let num_cnt: usize = 0;
        let i: usize = 0;
        while (i < toks.len) : (i += 1) {
            const t = toks[i];
            if (std.mem.eql(u8, t, "fill")) {
                if (has_fill || (i != 0 && i != toks.len - 1)) return false;
                has_fill = true;
            } else if (startsWith(t, "calc(") || startsWith(t, "min(") || startsWith(t, "max(") || startsWith(t, "clamp(")) {
                if (!isValidLenPct(vctx, t, false) && !isValidCalcNumber(vctx, t)) return false;
                num_cnt += 1;
            } else if (!startsWith(t, "-") && ((endsWith(t, "%") && isPlainNumber(t[0 .. t.len - 1])) || isPlainNumber(t))) {
                num_cnt += 1;
            } else return false;
        }
        return num_cnt >= 1 && num_cnt <= 4;
    }
    if (std.mem.eql(u8, prop, "border-image")) return isValidBorderImageShorthand(vctx, trimmed);
    if (std.mem.eql(u8, prop, "background")) {
        const layers = splitTopLevelComma(vctx.alloc, trimmed);
        if (layers.len == 0) return false;
        const POS_KW: [5][]const u8 = ["left", "center", "right", "top", "bottom"];
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const layer = layers[li];
            if (layer.len == 0) return false;
            const slashes = splitTopLevelSlash(vctx.alloc, layer);
            if (slashes.len > 2) return false;
            if (slashes.len == 2) {
                const left_toks = splitCssTokens(vctx.alloc, slashes[0]);
                const right_toks = splitCssTokens(vctx.alloc, slashes[1]);
                if (left_toks.len == 0 || right_toks.len == 0) return false;
                const last_l = toLowerAlloc(vctx.alloc, left_toks[left_toks.len - 1]);
                if (!inStringList(last_l, POS_KW[0..]) && !(!std.mem.eql(u8, last_l, "auto") && isValidLenPct(vctx, last_l, true))) return false;
                const sz0 = toLowerAlloc(vctx.alloc, right_toks[0]);
                if (!std.mem.eql(u8, sz0, "cover") && !std.mem.eql(u8, sz0, "contain") && !std.mem.eql(u8, sz0, "auto") && !isValidLenPct(vctx, sz0, false)) return false;
            }
            if (li + 1 < layers.len) {
                const all_toks = splitCssTokens(vctx.alloc, layer);
                for (tk of all_toks) {
                    if (eqlIgnoreCase(tk, "none") || eqlIgnoreCase(tk, "auto")) continue;
                    if (isValidColor(vctx, tk)) return false;
                }
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "view-transition-name") || std.mem.eql(u8, prop, "view-transition-class") || std.mem.eql(u8, prop, "view-transition-group")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0) return false;
        if (std.mem.eql(u8, prop, "view-transition-name")) return (toks.len == 1 && (eqlIgnoreCase(toks[0], "none") || isValidCustomIdent(toks[0]))) || isValidCustomIdent(trimmed);
        if (std.mem.eql(u8, prop, "view-transition-class")) {
            if (toks.len == 1 && eqlIgnoreCase(toks[0], "none")) return true;
            for (t of toks) { if (!isValidCustomIdent(t)) return false; }
            return true;
        }
        if (toks.len != 1) return false;
        const t0 = toLowerAlloc(vctx.alloc, toks[0]);
        return std.mem.eql(u8, t0, "none") || std.mem.eql(u8, t0, "normal") || std.mem.eql(u8, t0, "nearest") || std.mem.eql(u8, t0, "contain") || isValidCustomIdent(toks[0]);
    }
    if (std.mem.eql(u8, prop, "color-scheme")) {
        if (containsStr(trimmed, ",")) return false;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0) return false;
        if (toks.len == 1 && eqlIgnoreCase(toks[0], "normal")) return true;
        let start: usize = 0;
        let end = toks.len;
        if (eqlIgnoreCase(toks[0], "only")) start = 1
        else if (eqlIgnoreCase(toks[toks.len - 1], "only")) end = toks.len - 1;
        if (start >= end) return false;
        let i = start;
        while (i < end) : (i += 1) {
            const tl = toLowerAlloc(vctx.alloc, toks[i]);
            if (std.mem.eql(u8, tl, "only") || std.mem.eql(u8, tl, "normal") ||
                inStringList(tl, SL_160[0..])) return false;
            if (!isValidCssIdent(toks[i])) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "image-resolution")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 3) return false;
        let start: usize = 0;
        let end = toks.len;
        if (std.mem.eql(u8, toks[0], "snap")) start = 1
        else if (std.mem.eql(u8, toks[toks.len - 1], "snap")) end = toks.len - 1;
        if (start >= end || end - start > 2) return false;
        let seen_fi = false;
        let seen_res = false;
        for (c of toks[start..end]) {
            if (std.mem.eql(u8, c, "from-image")) { if (seen_fi) return false; seen_fi = true; }
            else if (startsWith(c, "calc(")) { if (seen_res) return false; seen_res = true; }
            else if (nend := scanNumberPrefix(c)) {
                if (nend >= c.len || !inStringListIgnoreCase(c[nend..], VALID_RES_UNITS[0..]) || seen_res) return false;
                seen_res = true;
            } else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "object-view-box")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        return isValidShape(vctx, trimmed) && (startsWithIgnoreCase(trimmed, "inset(") || startsWithIgnoreCase(trimmed, "xywh(") || startsWithIgnoreCase(trimmed, "rect("));
    }
    if (std.mem.eql(u8, prop, "object-fit")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_object_fit", v_lower)) return r;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return inStringList(toks[0], SL_161[0..]);
        if (toks.len == 2) {
            return (std.mem.eql(u8, toks[0], "scale-down") && (std.mem.eql(u8, toks[1], "contain") || std.mem.eql(u8, toks[1], "cover"))) ||
                (std.mem.eql(u8, toks[1], "scale-down") && (std.mem.eql(u8, toks[0], "contain") || std.mem.eql(u8, toks[0], "cover")));
        }
        return false;
    }
    if (std.mem.eql(u8, prop, "background-image") || std.mem.eql(u8, prop, "mask-image")) {
        const bg_layers = splitTopLevelComma(vctx.alloc, trimmed);
        for (bl of bg_layers) {
            if (bl.len == 0) return false;
            if (eqlIgnoreCase(bl, "none")) continue;
            if (startsWithIgnoreCase(bl, "cross-fade(") && endsWith(bl, ")")) {
                const inn = trimCss(bl[11 .. bl.len - 1]);
                if (inn.len == 0) return false;
                const cf_items = splitTopLevelComma(vctx.alloc, inn);
                for (ci of cf_items) {
                    const ct = splitCssTokens(vctx.alloc, ci);
                    if (ct.len < 1 || ct.len > 2) return false;
                    let img_tok = ct[0];
                    if (ct.len == 2) {
                        const isPct0 = endsWith(ct[0], "%") && isPlainNumber(ct[0][0 .. ct[0].len - 1]);
                        const isPct1 = endsWith(ct[1], "%") && isPlainNumber(ct[1][0 .. ct[1].len - 1]);
                        if (isPct0) {
                            const pv = parseFloatSlice(ct[0][0 .. ct[0].len - 1]) orelse return false;
                            if (pv < 0.0 || pv > 100.0) return false;
                            img_tok = ct[1];
                        } else if (isPct1) {
                            const pv = parseFloatSlice(ct[1][0 .. ct[1].len - 1]) orelse return false;
                            if (pv < 0.0 || pv > 100.0) return false;
                            img_tok = ct[0];
                        } else if (startsWithAnyFuncIgnoreCase(ct[0], SL_162[0..]) && containsStr(ct[0], "%") && isValidCalcSyntax(vctx, ct[0]) && !containsNonPctUnitToken(ct[0])) {
                            img_tok = ct[1];
                        } else if (startsWithAnyFuncIgnoreCase(ct[1], SL_163[0..]) && containsStr(ct[1], "%") && isValidCalcSyntax(vctx, ct[1]) && !containsNonPctUnitToken(ct[1])) {
                            img_tok = ct[0];
                        } else return false;
                    }
                    if (!isValidUrlWithModifiers(img_tok) && !isValidGradientFull(vctx, img_tok) && !isValidColor(vctx, img_tok)) return false;
                }
                continue;
            }
            if (startsWithIgnoreCase(bl, "light-dark(") && endsWith(bl, ")")) {
                const ld_args = splitTopLevelComma(vctx.alloc, bl[11 .. bl.len - 1]);
                if (ld_args.len != 2) return false;
                if (!isValidCssValueNative(vctx, "background-image", ld_args[0]) || !isValidCssValueNative(vctx, "background-image", ld_args[1])) return false;
                continue;
            }
            if (startsWithIgnoreCase(bl, "image(") && endsWith(bl, ")")) {
                const inn = trimCss(bl[6 .. bl.len - 1]);
                if (inn.len == 0 || !isValidColor(vctx, inn)) return false;
                continue;
            }
            if (startsWithIgnoreCase(bl, "image-set(") || startsWithIgnoreCase(bl, "-webkit-image-set(")) {
                if (!isValidImageSet(vctx, bl)) return false;
                continue;
            }
            if (isValidUrlWithModifiers(bl) || isValidGradientFull(vctx, bl)) continue;
            return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "scroll-initial-target")) return std.mem.eql(u8, v_lower, "none") || std.mem.eql(u8, v_lower, "nearest");
    if (std.mem.eql(u8, prop, "scroll-marker-group")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len == 1) return std.mem.eql(u8, toks[0], "none") || std.mem.eql(u8, toks[0], "before") || std.mem.eql(u8, toks[0], "after");
        if (toks.len == 2) return (std.mem.eql(u8, toks[0], "before") || std.mem.eql(u8, toks[0], "after")) && (std.mem.eql(u8, toks[1], "tabs") || std.mem.eql(u8, toks[1], "links"));
        return false;
    }
    if (std.mem.eql(u8, prop, "font-variation-settings")) {
        if (std.mem.eql(u8, v_lower, "normal")) return true;
        const items = splitTopLevelComma(vctx.alloc, trimmed);
        if (items.len == 0) return false;
        for (it of items) {
            const toks = splitCssTokens(vctx.alloc, it);
            if (toks.len != 2 || !isQuotedString(toks[0])) return false;
            const tag = toks[0][1 .. toks[0].len - 1];
            if (tag.len != 4) return false;
            for (ch of tag) { if (ch < 0x20 || ch > 0x7e) return false; }
            if (!isPlainNumber(toks[1]) && !(isRotateNum(toks[1]) && !containsUnitToken(toks[1]))) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "font-variant-alternates") || std.mem.eql(u8, prop, "font-variant")) {
        if (std.mem.eql(u8, v_lower, "normal") || (std.mem.eql(u8, prop, "font-variant") && std.mem.eql(u8, v_lower, "none"))) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0) return false;
        let seen: std.ArrayListUnmanaged([]const u8) = .empty;
        if (std.mem.eql(u8, prop, "font-variant-alternates")) {
            for (t of toks) { if (!isFvaToken(vctx, &seen, t)) return false; }
            return true;
        }
        
        const FV_GROUPS: [36]FvGroup = [
            FvGroup{ kw: "common-ligatures", grp: "cl" }, FvGroup{ kw: "no-common-ligatures", grp: "cl" },
            FvGroup{ kw: "discretionary-ligatures", grp: "dl" }, FvGroup{ kw: "no-discretionary-ligatures", grp: "dl" },
            FvGroup{ kw: "historical-ligatures", grp: "hl" }, FvGroup{ kw: "no-historical-ligatures", grp: "hl" },
            FvGroup{ kw: "contextual", grp: "cx" }, FvGroup{ kw: "no-contextual", grp: "cx" },
            FvGroup{ kw: "small-caps", grp: "cp" }, FvGroup{ kw: "all-small-caps", grp: "cp" },
            FvGroup{ kw: "petite-caps", grp: "cp" }, FvGroup{ kw: "all-petite-caps", grp: "cp" },
            FvGroup{ kw: "unicase", grp: "cp" }, FvGroup{ kw: "titling-caps", grp: "cp" },
            FvGroup{ kw: "lining-nums", grp: "nf" }, FvGroup{ kw: "oldstyle-nums", grp: "nf" },
            FvGroup{ kw: "proportional-nums", grp: "ns" }, FvGroup{ kw: "tabular-nums", grp: "ns" },
            FvGroup{ kw: "diagonal-fractions", grp: "nr" }, FvGroup{ kw: "stacked-fractions", grp: "nr" },
            FvGroup{ kw: "ordinal", grp: "or" }, FvGroup{ kw: "slashed-zero", grp: "sz" }, FvGroup{ kw: "ruby", grp: "rb" },
            FvGroup{ kw: "jis78", grp: "ev" }, FvGroup{ kw: "jis83", grp: "ev" }, FvGroup{ kw: "jis90", grp: "ev" },
            FvGroup{ kw: "jis04", grp: "ev" }, FvGroup{ kw: "simplified", grp: "ev" }, FvGroup{ kw: "traditional", grp: "ev" },
            FvGroup{ kw: "full-width", grp: "ew" }, FvGroup{ kw: "proportional-width", grp: "ew" },
            FvGroup{ kw: "sub", grp: "ps" }, FvGroup{ kw: "super", grp: "ps" },
            FvGroup{ kw: "text", grp: "em" }, FvGroup{ kw: "emoji", grp: "em" }, FvGroup{ kw: "unicode", grp: "em" },
        ];
        for (t of toks) {
            const tl = toLowerAlloc(vctx.alloc, t);
            let matched_grp: []const u8 = "";
            for (fg of FV_GROUPS) {
                if (std.mem.eql(u8, fg.kw, tl)) { matched_grp = fg.grp; break; }
            }
            if (matched_grp.len > 0) {
                if (inStringList(matched_grp, seen.items)) return false;
                seen.append(vctx.alloc, matched_grp) catch return false;
            } else if (!isFvaToken(vctx, &seen, t)) {
                return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "grid-auto-columns") || std.mem.eql(u8, prop, "grid-auto-rows")) {
        return isValidGridAutoTracks(vctx, trimmed);
    }
    if (std.mem.eql(u8, prop, "color-interpolation-filters")) return inStringList(v_lower, SL_165[0..]);
    if (std.mem.eql(u8, prop, "dominant-baseline")) {
        return inStringList(v_lower, SL_166[0..]);
    }
    if (std.mem.eql(u8, prop, "forced-color-adjust")) return inStringList(v_lower, SL_167[0..]);
    if (std.mem.eql(u8, prop, "color-adjust") || std.mem.eql(u8, prop, "print-color-adjust")) {
        return std.mem.eql(u8, v_lower, "economy") || std.mem.eql(u8, v_lower, "exact");
    }
    if (std.mem.eql(u8, prop, "rule-overlap")) return std.mem.eql(u8, v_lower, "row-over-column") || std.mem.eql(u8, v_lower, "column-over-row");
    if (std.mem.eql(u8, prop, "column-rule-break") || std.mem.eql(u8, prop, "row-rule-break") || std.mem.eql(u8, prop, "rule-break")) {
        return inStringList(v_lower, SL_168[0..]);
    }
    if (std.mem.eql(u8, prop, "column-rule-visibility-items") || std.mem.eql(u8, prop, "row-rule-visibility-items") || std.mem.eql(u8, prop, "rule-visibility-items")) {
        return inStringList(v_lower, SL_169[0..]);
    }
    if (std.mem.eql(u8, prop, "column-rule-inset-start") || std.mem.eql(u8, prop, "column-rule-inset-end") ||
        std.mem.eql(u8, prop, "row-rule-inset-start") || std.mem.eql(u8, prop, "row-rule-inset-end") ||
        std.mem.eql(u8, prop, "rule-inset-start") || std.mem.eql(u8, prop, "rule-inset-end") ||
        std.mem.eql(u8, prop, "column-rule-inset-cap-start") || std.mem.eql(u8, prop, "column-rule-inset-cap-end") ||
        std.mem.eql(u8, prop, "row-rule-inset-cap-start") || std.mem.eql(u8, prop, "row-rule-inset-cap-end") ||
        std.mem.eql(u8, prop, "column-rule-inset-junction-start") || std.mem.eql(u8, prop, "column-rule-inset-junction-end") ||
        std.mem.eql(u8, prop, "row-rule-inset-junction-start") || std.mem.eql(u8, prop, "row-rule-inset-junction-end")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        return toks.len == 1 && (std.mem.eql(u8, toks[0], "overlap-join") || isValidLenPct(vctx, toks[0], true));
    }
    if (std.mem.eql(u8, prop, "column-rule-inset-cap") || std.mem.eql(u8, prop, "row-rule-inset-cap") || std.mem.eql(u8, prop, "rule-inset-cap") ||
        std.mem.eql(u8, prop, "column-rule-inset-junction") || std.mem.eql(u8, prop, "row-rule-inset-junction") || std.mem.eql(u8, prop, "rule-inset-junction")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 2) return false;
        for (t of toks) { if (!std.mem.eql(u8, t, "overlap-join") && !isValidLenPct(vctx, t, true)) return false; }
        return true;
    }
    if (std.mem.eql(u8, prop, "column-rule-inset") || std.mem.eql(u8, prop, "row-rule-inset") || std.mem.eql(u8, prop, "rule-inset")) {
        const slashes = splitTopLevelSlash(vctx.alloc, v_lower);
        if (slashes.len < 1 || slashes.len > 2) return false;
        for (sl of slashes) {
            if (sl.len == 0) return false;
            const toks = splitCssTokens(vctx.alloc, sl);
            if (toks.len < 1 || toks.len > 2) return false;
            for (t of toks) { if (!std.mem.eql(u8, t, "overlap-join") && !isValidLenPct(vctx, t, true)) return false; }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "mix-blend-mode") || std.mem.eql(u8, prop, "background-blend-mode")) {
        if (std.mem.eql(u8, prop, "mix-blend-mode")) {
            if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_mix_blend_mode", v_lower)) return r;
        }
        const BLEND_MODES: [17][]const u8 = ["normal", "multiply", "screen", "overlay", "darken", "lighten", "color-dodge", "color-burn", "hard-light", "soft-light", "difference", "exclusion", "hue", "saturation", "color", "luminosity", "plus-lighter"];
        if (std.mem.eql(u8, prop, "mix-blend-mode")) return inStringList(v_lower, BLEND_MODES[0..]);
        const parts = splitTopLevelComma(vctx.alloc, v_lower);
        for (part of parts) {
            if (part.len == 0 || !inStringList(part, BLEND_MODES[0..])) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "filter") || std.mem.eql(u8, prop, "backdrop-filter")) {
        if (r := callGlobalBool1(vctx, "__capsurf_is_valid_css_filter", trimmed)) return r;
        if (std.mem.eql(u8, v_lower, "none")) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0) return false;
        for (tok of toks) {
            const open = std.mem.indexOfScalar(u8, tok, '(') orelse return false;
            if (!endsWith(tok, ")") || open == 0) return false;
            const fn_name = toLowerAlloc(vctx.alloc, tok[0..open]);
            const body = trimCss(tok[open + 1 .. tok.len - 1]);
            if (std.mem.eql(u8, fn_name, "url")) { if (body.len == 0) return false; continue; }
            const args = if (body.len > 0) splitCssTokens(vctx.alloc, body) else EMPTY_STR_LIST[0..];
            if (std.mem.eql(u8, fn_name, "blur")) {
                if (args.len > 1) return false;
                if (args.len == 1 && (endsWith(args[0], "%") || !isValidLenPct(vctx, args[0], false))) return false;
            } else if (inStringList(fn_name, SL_170[0..])) {
                if (args.len > 1) return false;
                if (args.len == 1) {
                    const a = args[0];
                    if (!startsWithAnyFuncIgnoreCase(a, SL_171[0..])) {
                        const num_s = if (endsWith(a, "%")) a[0 .. a.len - 1] else a;
                        if (!isNonNegNumber(num_s) || startsWith(num_s, "-")) return false;
                    }
                }
            } else if (std.mem.eql(u8, fn_name, "hue-rotate")) {
                if (args.len > 1) return false;
                if (args.len == 1 && !isAngleOrMathTok(args[0])) return false;
            } else if (std.mem.eql(u8, fn_name, "drop-shadow")) {
                if (args.len < 2 || args.len > 4) return false;
                let lens: std.ArrayListUnmanaged([]const u8) = .empty;
                let has_col = false;
                for (a of args) {
                    if (!endsWith(a, "%") && isValidLenPct(vctx, a, true)) lens.append(vctx.alloc, a) catch return false
                    else if (!has_col && isValidColor(vctx, a)) has_col = true
                    else return false;
                }
                if (lens.items.len < 2 || lens.items.len > 3) return false;
                if (lens.items.len == 3 && !isValidLenPct(vctx, lens.items[2], false)) return false;
            } else return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "offset-distance")) return isValidLenPct(vctx, trimmed, true);
    if (std.mem.eql(u8, prop, "offset-rotate")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 2) return false;
        let seen_kw = false;
        let seen_ang = false;
        for (t of toks) {
            if (std.mem.eql(u8, t, "auto") || std.mem.eql(u8, t, "reverse")) { if (seen_kw) return false; seen_kw = true; }
            else if (!isZeroLiteral(t) && isAngleOrMathTok(t)) { if (seen_ang) return false; seen_ang = true; }
            else return false;
        }
        return seen_kw || seen_ang;
    }
    if (std.mem.eql(u8, prop, "offset-position") || std.mem.eql(u8, prop, "offset-anchor")) {
        if (std.mem.eql(u8, v_lower, "auto") || (std.mem.eql(u8, prop, "offset-position") && std.mem.eql(u8, v_lower, "normal"))) return true;
        const toks = splitCssTokens(vctx.alloc, v_lower);
        return toks.len != 3 && isValidCssPositionTokens(vctx, toks, false);
    }
    if (std.mem.eql(u8, prop, "overscroll-behavior")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len < 1 || toks.len > 2) return false;
        for (t of toks) {
            if (!inStringList(t, SL_172[0..])) return false;
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "overscroll-behavior-x") || std.mem.eql(u8, prop, "overscroll-behavior-y") ||
        std.mem.eql(u8, prop, "overscroll-behavior-inline") || std.mem.eql(u8, prop, "overscroll-behavior-block")) {
        return inStringList(v_lower, SL_173[0..]);
    }
    if (std.mem.eql(u8, prop, "content")) {
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0) return false;
        let slash_idx: usize? = null;
        let i: usize = 0;
        while (i < toks.len) : (i += 1) {
            if (std.mem.eql(u8, toks[i], "/")) { slash_idx = i; break; }
        }
        const main_toks = if (si := slash_idx) toks[0..si] else toks;
        if (main_toks.len == 0) return false;
        if (si := slash_idx) {
            const alt_toks = toks[si + 1 ..];
            if (alt_toks.len == 0) return false;
            if (main_toks.len == 1 && (eqlIgnoreCase(main_toks[0], "none") || eqlIgnoreCase(main_toks[0], "normal"))) return false;
            for (at of alt_toks) {
                if (std.mem.eql(u8, at, "/")) return false;
                if (startsWithIgnoreCase(at, "counter(") || startsWithIgnoreCase(at, "counters(")) {
                    if (!isValidCounterFunction(vctx.alloc, at)) return false;
                } else if (!isQuotedString(at)) {
                    return false;
                }
            }
        }
        for (tk of main_toks) {
            if (startsWithIgnoreCase(tk, "counters(") || startsWithIgnoreCase(tk, "counter(")) {
                if (!isValidCounterFunction(vctx.alloc, tk)) return false;
            } else if (startsWithIgnoreCase(tk, "attr(") && endsWith(tk, ")")) {
                if (!isValidAttrCalls(tk)) return false;
            } else if (eqlIgnoreCase(tk, "none") || eqlIgnoreCase(tk, "normal")) {
                if (main_toks.len > 1) return false;
            }
        }
        return true;
    }
    if (std.mem.eql(u8, prop, "d")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        if (!startsWithIgnoreCase(trimmed, "path(") || !endsWith(trimmed, ")")) return false;
        return isQuotedString(trimCss(trimmed[5 .. trimmed.len - 1]));
    }
    if (std.mem.eql(u8, prop, "r") || std.mem.eql(u8, prop, "rx") || std.mem.eql(u8, prop, "ry")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        if ((std.mem.eql(u8, prop, "rx") || std.mem.eql(u8, prop, "ry")) && std.mem.eql(u8, toks[0], "auto")) return true;
        if (isRotateNum(toks[0])) return true;
        return isValidLenPct(vctx, toks[0], false);
    }
    if (std.mem.eql(u8, prop, "cx") || std.mem.eql(u8, prop, "cy") || std.mem.eql(u8, prop, "x") || std.mem.eql(u8, prop, "y")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        if (isRotateNum(toks[0])) return true;
        return isValidLenPct(vctx, toks[0], true);
    }
    if (std.mem.eql(u8, prop, "fill-rule")) return std.mem.eql(u8, v_lower, "nonzero") || std.mem.eql(u8, v_lower, "evenodd");
    if (std.mem.eql(u8, prop, "stroke-linecap")) return inStringList(v_lower, SL_176[0..]);
    if (std.mem.eql(u8, prop, "text-rendering")) return inStringList(v_lower, SL_177[0..]);
    if (std.mem.eql(u8, prop, "offset-path")) {
        if (std.mem.eql(u8, v_lower, "none")) return true;
        const toks = splitCssTokens(vctx.alloc, trimmed);
        if (toks.len == 0 || toks.len > 2) return false;
        const COORD_BOX: [7][]const u8 = ["content-box", "padding-box", "border-box", "margin-box", "fill-box", "stroke-box", "view-box"];

        if (toks.len == 1) return isOffsetPathPart(vctx, toks[0]) || inStringListIgnoreCase(toks[0], COORD_BOX[0..]);
        const a_box = inStringListIgnoreCase(toks[0], COORD_BOX[0..]);
        const b_box = inStringListIgnoreCase(toks[1], COORD_BOX[0..]);
        if (a_box && !b_box) return isOffsetPathPart(vctx, toks[1]) && !eqlIgnoreCase(toks[1], "none");
        if (b_box && !a_box) return isOffsetPathPart(vctx, toks[0]) && !eqlIgnoreCase(toks[0], "none");
        return false;
    }
    if (std.mem.eql(u8, prop, "offset")) return isValidOffsetShorthand(vctx, trimmed);
    if (std.mem.eql(u8, prop, "fill-opacity") || std.mem.eql(u8, prop, "stroke-opacity")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (startsWithAnyFuncIgnoreCase(t, SL_178[0..])) return true;
        return if (endsWith(t, "%")) isPlainNumber(t[0 .. t.len - 1]) else isPlainNumber(t);
    }
    if (std.mem.eql(u8, prop, "stroke-miterlimit")) {
        const toks = splitCssTokens(vctx.alloc, v_lower);
        if (toks.len != 1) return false;
        const t = toks[0];
        if (startsWithAnyFuncIgnoreCase(t, SL_179[0..])) return true;
        return !startsWith(t, "-") && isNonNegNumber(t);
    }

    return true;
}

@c fn qjs_isValidCssValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    const arg1 = unsafe { argv[1] };
    if (arg0.tag != JS_TAG_STRING) return jsBool(false);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop = jsValToAllocSlice(ctx, arg0, alloc) orelse return jsBool(false);
    const val = jsValToAllocSlice(ctx, arg1, alloc) orelse return jsBool(false);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const vctx = CssValCtx{ ctx: ctx, global_obj: g, alloc: alloc };
    return jsBool(isValidCssValueNative(vctx, prop, val));
}

pub fn registerCssValuesValidHelpers(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    * = rt;
    defineMethod(ctx, global_obj, "__capsurf_isValidCssValue", qjs_isValidCssValue, 2);
}
