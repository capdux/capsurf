// src/js/impl/cssom_norm/common.cp
// Shared lexical, token, formatting, escape, and QuickJS helpers for CSSOM normalization.
// Delegates CSS identifier serialization & wide-keyword checks to cap:css (ident.cp).

import { OwnedBytes, ManagedVec } from "cap:col";
import { serializeCssIdentifier, isCssWideKeyword } from "cap:css";

import {
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_GetPropertyStr,
    JS_IsFunction,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    jsNewString,
    jsToBool,
} from "../../qjs_engine.cp";

pub const EMPTY_STR_LIST: [0][]const u8 = [];

pub struct NormCtx {
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
}

// ============================================================================
// Basic String & ASCII Helpers
// ============================================================================

pub fn isCssWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C;
}

pub fn isHexDigit(c: u8): bool {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

pub fn trimCss(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && isCssWs(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && isCssWs(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

pub fn trimEndCss(s: []const u8): []const u8 {
    let end: usize = s.len;
    while (end > 0 && isCssWs(s[end - 1])) : (end -= 1) {}
    return s[0..end];
}

pub fn toLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    out.reserve(s.len) catch return "";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out.appendByte(std.ascii.toLower(s[i])) catch return "";
    }
    return out.toOwnedSlice() catch "";
}

pub fn eqlIgnoreCase(a: []const u8, b: []const u8): bool {
    return std.ascii.eqlIgnoreCase(a, b);
}

pub fn startsWithIgnoreCase(s: []const u8, pfx: []const u8): bool {
    if (s.len < pfx.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..pfx.len], pfx);
}

pub fn endsWithIgnoreCase(s: []const u8, sfx: []const u8): bool {
    if (s.len < sfx.len) return false;
    return std.ascii.eqlIgnoreCase(s[s.len - sfx.len ..], sfx);
}

pub fn containsIgnoreCase(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

pub fn indexOfChar(s: []const u8, ch: u8): usize? {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == ch) return i;
    }
    return null;
}

pub fn indexOfStr(hay: []const u8, needle: []const u8): usize? {
    return std.mem.indexOf(u8, hay, needle);
}

pub fn indexOfStrIgnoreCase(hay: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (hay.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return i;
    }
    return null;
}

pub fn isAlphaAscii(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

pub fn isDigitAscii(c: u8): bool {
    return c >= '0' && c <= '9';
}

pub fn isIdentChar(c: u8): bool {
    return isAlphaAscii(c) || isDigitAscii(c) || c == '-' || c == '_';
}

pub fn isPureAlphaHyphen(s: []const u8): bool {
    if (s.len == 0) return false;
    for (c of s) {
        if (!isAlphaAscii(c) && c != '-') return false;
    }
    return true;
}

pub fn isZeroToken(s: []const u8): bool {
    return std.mem.eql(u8, s, "0") || std.mem.eql(u8, s, "+0") || std.mem.eql(u8, s, "-0");
}

pub fn isZeroDecimalToken(s: []const u8): bool {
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

/// 5 CSS-wide property value keywords (excludes `default`, which is only reserved for `<custom-ident>`).
pub fn isCssWideKw5(s: []const u8): bool {
    return isCssWideKeyword(s) && !eqlIgnoreCase(s, "default");
}

pub fn hasWordPrefixCI(s: []const u8, word_lparen: []const u8): bool {
    if (s.len < word_lparen.len) return false;
    let i: usize = 0;
    while (i + word_lparen.len <= s.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(s[i .. i + word_lparen.len], word_lparen)) {
            if (i == 0 || !isIdentChar(s[i - 1])) return true;
        }
    }
    return false;
}

pub fn dupeStr(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let ob = OwnedBytes.fromSlice(alloc, s) catch return s;
    const owned = ob.toOwnedSlice() catch return s;
    return owned;
}

// ============================================================================
// QuickJS Global Bridge Helpers
// ============================================================================

pub fn jsValToAllocSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    let ob = OwnedBytes.fromSlice(alloc, s) catch return null;
    return ob.toOwnedSlice() catch null;
}

pub fn callGlobalBool1(nctx: NormCtx, fn_name: [*c]const u8, arg0: []const u8): bool {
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

pub fn callGlobalBool2(nctx: NormCtx, fn_name: [*c]const u8, arg0: []const u8, arg1: []const u8): bool {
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

pub fn callGlobalStr1(nctx: NormCtx, fn_name: [*c]const u8, arg0: []const u8): ([]const u8)? {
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

pub fn callIsValidCssValue(nctx: NormCtx, prop: []const u8, val: []const u8): bool {
    return callGlobalBool2(nctx, "__capsurf_isValidCssValue", prop, val);
}

pub fn callIsValidColor(nctx: NormCtx, val: []const u8): bool {
    return callGlobalBool1(nctx, "__capsurf_isValidColor", val);
}

// ============================================================================
// Token Splitting & Joining Helpers
// ============================================================================

pub fn joinSlices(alloc: std.mem.Allocator, items: []const []const u8, sep: []const u8): []const u8 {
    if (items.len == 0) return "";
    let total: usize = sep.len * (items.len - 1);
    for (it of items) total += it.len;
    let out = OwnedBytes.init(alloc);
    out.reserve(total) catch return "";
    let idx: usize = 0;
    while (idx < items.len) : (idx += 1) {
        if (idx > 0) out.appendSlice(sep) catch return "";
        out.appendSlice(items[idx]) catch return "";
    }
    return out.toOwnedSlice() catch "";
}

pub fn joinNonEmpty(alloc: std.mem.Allocator, items: []const []const u8, sep: []const u8): []const u8 {
    let list = ManagedVec<[]const u8>.init(alloc);
    for (it of items) {
        if (it.len > 0) list.push(it) catch {};
    }
    return joinSlices(alloc, list.items, sep);
}

pub fn splitCssTokens(alloc: std.mem.Allocator, s: []const u8): []const []const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    let cur = OwnedBytes.init(alloc);
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            cur.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                cur.appendByte(s[i]) catch {};
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            cur.appendByte(ch) catch {};
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            cur.appendByte(ch) catch {};
            if (isHexDigit(s[i + 1])) {
                let hex_count: usize = 0;
                while (i + 1 < s.len && hex_count < 6 && isHexDigit(s[i + 1])) {
                    i += 1;
                    cur.appendByte(s[i]) catch {};
                    hex_count += 1;
                }
                if (i + 1 < s.len && isCssWs(s[i + 1])) {
                    i += 1;
                    cur.appendByte(s[i]) catch {};
                }
            } else {
                i += 1;
                cur.appendByte(s[i]) catch {};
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
                out.push(cur.toOwnedSlice() catch &.{}) catch {};
            }
        } else {
            cur.appendByte(ch) catch {};
        }
    }
    if (cur.items.len > 0) {
        out.push(cur.toOwnedSlice() catch &.{}) catch {};
    }
    return out.toOwnedSlice() catch [];
}

pub fn splitTopLevelComma(alloc: std.mem.Allocator, s: []const u8): []const []const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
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
            out.push(trimCss(s[start..i])) catch {};
            start = i + 1;
        }
    }
    out.push(trimCss(s[start..])) catch {};
    return out.toOwnedSlice() catch [];
}

pub fn splitTopLevelSlash(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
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
            out.push(trimCss(s[start..i])) catch {};
            start = i + 1;
        }
    }
    out.push(trimCss(s[start..])) catch {};
    return out.toOwnedSlice() catch [];
}

pub fn collapse4Join(alloc: std.mem.Allocator, in_toks: []const []const u8): []const u8 {
    let n = in_toks.len;
    if (n == 4 && std.mem.eql(u8, in_toks[1], in_toks[3])) n = 3;
    if (n == 3 && std.mem.eql(u8, in_toks[0], in_toks[2])) n = 2;
    if (n == 2 && std.mem.eql(u8, in_toks[0], in_toks[1])) n = 1;
    let buf = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        if (i > 0) buf.appendByte(' ') catch {};
        buf.appendSlice(in_toks[i]) catch {};
    }
    return buf.toOwnedSlice() catch "";
}

// ============================================================================
// Number Parsing & Formatting (JS-compatible)
// ============================================================================

pub struct ParsedNum {
    val: f64,
    end: usize,
}

pub fn parseNumberPrefix(s: []const u8): ParsedNum? {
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

pub fn parseFullNumber(s: []const u8): f64? {
    if (pn := parseNumberPrefix(s)) {
        if (pn.end != s.len) return null;
        return pn.val;
    }
    return null;
}

pub fn formatJsNumber(alloc: std.mem.Allocator, raw_v: f64): []const u8 {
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

pub fn formatFixedTrim(alloc: std.mem.Allocator, raw_v: f64, decimals: usize): []const u8 {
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

// ============================================================================
// CSS Escaping, Identifier Serialization (cap:css), Comments & Shared Predicates
// ============================================================================

pub fn normZeroPx(t: []const u8): []const u8 {
    return if (isZeroToken(t)) "0px" else t;
}

pub fn normZeroDeg(t: []const u8): []const u8 {
    return if (isZeroToken(t)) "0deg" else t;
}

pub fn addLeadingZeroStr(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (s.len >= 2 && s[0] == '.' && isDigitAscii(s[1])) {
        return std.fmt.allocPrint(alloc, "0{s}", .{ s }) catch s;
    }
    if (s.len >= 3 && (s[0] == '+' || s[0] == '-') && s[1] == '.' && isDigitAscii(s[2])) {
        return std.fmt.allocPrint(alloc, "{c}0{s}", .{ s[0], s[1..] }) catch s;
    }
    return s;
}

pub fn addLeadingZeroEverywhere(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '.' && i + 1 < s.len && isDigitAscii(s[i + 1])) {
            let prev_idx: usize = i;
            if (prev_idx > 0 && (s[prev_idx - 1] == '+' || s[prev_idx - 1] == '-')) {
                prev_idx -= 1;
            }
            const at_boundary = (prev_idx == 0) || isCssWs(s[prev_idx - 1]) || s[prev_idx - 1] == ',' || s[prev_idx - 1] == '(' || s[prev_idx - 1] == '/';
            if (at_boundary) {
                out.appendSlice("0.") catch {};
                continue;
            }
        }
        out.appendByte(s[i]) catch {};
    }
    const owned = out.toOwnedSlice() catch return s;
    return owned;
}

pub fn decodeCssEscapes(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (indexOfChar(s, '\\') == null) return s;
    let out = OwnedBytes.init(alloc);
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
                    if (n > 0) out.appendSlice(utf8_buf[0..n]) catch {}
                    else out.appendSlice("\u{FFFD}") catch {};
                } else {
                    out.appendSlice("\u{FFFD}") catch {};
                }
            } else {
                out.appendByte(s[i]) catch {};
                i += 1;
            }
        } else {
            out.appendByte(s[i]) catch {};
            i += 1;
        }
    }
    const owned = out.toOwnedSlice() catch return s;
    return owned;
}

pub fn escapeCssQuotedInner(alloc: std.mem.Allocator, inner: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    out.appendByte('"') catch {};
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        let ch = inner[i];
        if (ch == '\\' && i + 1 < inner.len) {
            i += 1;
            ch = inner[i];
        }
        if (ch == '\\' || ch == '"') out.appendByte('\\') catch {};
        out.appendByte(ch) catch {};
    }
    out.appendByte('"') catch {};
    const owned = out.toOwnedSlice() catch return inner;
    return owned;
}

/// Delegates W3C CSSOM identifier escaping directly to `cap:css` `serializeCssIdentifier`.
pub fn serializeCssIdent(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    const cap_need = s.len * 4 + 8;
    let heap_buf = OwnedBytes.init(alloc);
    heap_buf.reserve(cap_need) catch return s;
    const n = serializeCssIdentifier(s, heap_buf.buf[0..cap_need]) catch return s;
    heap_buf.len = n;
    heap_buf.items = heap_buf.buf[0..n];
    const owned = heap_buf.toOwnedSlice() catch return s;
    return owned;
}

pub fn stripComments(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (indexOfStr(s, "/*") == null) return s;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (i + 1 < s.len && s[i] == '/' && s[i + 1] == '*') {
            if (end_rel := indexOfStr(s[i + 2 ..], "*/")) {
                out.appendByte(' ') catch {};
                i += 2 + end_rel + 2;
                continue;
            }
        }
        out.appendByte(s[i]) catch {};
        i += 1;
    }
    return trimCss(out.toOwnedSlice() catch "");
}

pub fn findClosingParen(s: []const u8, start_after_open: usize): usize? {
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

pub fn startsWithNumOrDot(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    if (i >= s.len) return false;
    return isDigitAscii(s[i]) || s[i] == '.';
}

pub fn filterOrderedKeywords(alloc: std.mem.Allocator, toks: []const []const u8, order: []const []const u8): []const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    for (kw of order) {
        for (tk of toks) {
            if (std.mem.eql(u8, tk, kw)) {
                out.push(kw) catch {};
                break;
            }
        }
    }
    return joinSlices(alloc, out.items, " ");
}

pub fn normAlignPart(alloc: std.mem.Allocator, arr: []const []const u8): []const u8 {
    if (arr.len == 2 && std.mem.eql(u8, arr[0], "first") && std.mem.eql(u8, arr[1], "baseline")) return "baseline";
    if (arr.len == 2 && std.mem.eql(u8, arr[1], "legacy")) {
        return std.fmt.allocPrint(alloc, "legacy {s}", .{ arr[0] }) catch arr[0];
    }
    return joinSlices(alloc, arr, " ");
}

pub fn isCalcLikePrefix(s: []const u8): bool {
    const fns: [21][]const u8 = [
        "calc(", "min(", "max(", "clamp(", "abs(", "sign(", "round(", "mod(", "rem(",
        "sin(", "cos(", "tan(", "asin(", "acos(", "atan(", "atan2(", "pow(", "sqrt(", "hypot(", "log(", "exp(",
    ];
    for (f of fns) if (startsWithIgnoreCase(s, f)) return true;
    return false;
}

pub fn isCalcMinMaxClampPrefix(s: []const u8): bool {
    return startsWithIgnoreCase(s, "calc(") || startsWithIgnoreCase(s, "min(") ||
        startsWithIgnoreCase(s, "max(") || startsWithIgnoreCase(s, "clamp(");
}

pub fn isUnitlessReturnFuncNorm(name: []const u8): bool {
    const fns: [9][]const u8 = ["sign", "progress", "media-progress", "container-progress", "sibling-index", "sibling-count", "sin", "cos", "tan"];
    for (f of fns) {
        if (std.ascii.eqlIgnoreCase(name, f)) return true;
    }
    return false;
}

pub fn hasUnitOutsideUnitlessFuncsNorm(s: []const u8): bool {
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

pub fn isGenericFontFamily(w: []const u8): bool {
    const gens: [13][]const u8 = [
        "serif", "sans-serif", "cursive", "fantasy", "monospace", "system-ui",
        "ui-serif", "ui-sans-serif", "ui-monospace", "ui-rounded", "emoji", "math", "fangsong",
    ];
    for (g of gens) if (eqlIgnoreCase(w, g)) return true;
    return false;
}

pub fn isSimpleFontIdent(w: []const u8): bool {
    if (w.len == 0) return false;
    if (!isAlphaAscii(w[0]) && w[0] != '_' && w[0] != '-') return false;
    for (c of w) if (!isIdentChar(c)) return false;
    return !isGenericFontFamily(w) && !isCssWideKeyword(w);
}

pub fn isImgFuncPrefix(t: []const u8): bool {
    const fns: [11][]const u8 = [
        "url(", "linear-gradient(", "radial-gradient(", "conic-gradient(",
        "repeating-linear-gradient(", "repeating-radial-gradient(", "repeating-conic-gradient(",
        "image-set(", "-webkit-image-set(", "cross-fade(", "element(",
    ];
    for (f of fns) if (startsWithIgnoreCase(t, f)) return true;
    return false;
}
