// src/js/impl/window_css_used_mid_impl.cp
// Pure CP implementation of _applyUsedValuesToComputedMapImpl (Mid: lines 6399..7249).
// Sunk from src/js/shim/window.js.

import {
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_DupValue,
    JS_FreeValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_Call,
    JS_GetException,
    JS_IsArray,
    JS_IsFunction,
    JS_ToInt32,
    JS_ToFloat64,
    JS_ToBool,
    jsUndefined,
    jsNull,
    jsBool,
    jsInt,
    jsFloat,
    jsIsException,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";

// =========================================================================
// 1. Context, State & Basic ASCII/String Helpers
// =========================================================================

const WmCtx = struct {
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    element: JSValue,
    computed_map: JSValue,
    normalized_pseudo: []const u8,
    state_obj: JSValue,
};

const WmState = struct {
    font_size: f64,
    is_dark_color_scheme: bool,
    pos: []const u8,
    fl: []const u8,
    tag: []const u8,
    disp: []const u8,
    is_non_replaced_inline: bool,
    is_inside_replaced_content: bool,
    cb_el: JSValue,
    has_cb_w: bool,
    cb_w: f64,
};

fn wmIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn wmTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn wmIsAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn wmIsDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn wmIsIdentChar(c: u8): bool {
    return wmIsAlpha(c) || wmIsDigit(c) || c == '_' || c == '-';
}

fn wmToLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn wmToLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = alloc.alloc(u8, s.len) catch return s;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = wmToLowerAscii(s[i]);
    }
    return out;
}

fn wmEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (wmToLowerAscii(a[i]) != wmToLowerAscii(b[i])) return false;
    }
    return true;
}

fn wmStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return wmEqlIgnoreCase(s[0..prefix.len], prefix);
}

fn wmEndsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return wmEqlIgnoreCase(s[s.len - suffix.len .. s.len], suffix);
}

fn wmIndexOfIgnoreCase(haystack: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (haystack.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (wmEqlIgnoreCase(haystack[i .. i + needle.len], needle)) return i;
    }
    return null;
}

fn wmContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    return wmIndexOfIgnoreCase(haystack, needle) != null;
}

fn wmDupeZ(alloc: std.mem.Allocator, s: []const u8): [:0]const u8 {
    const buf = alloc.allocSentinel(u8, s.len, 0) catch return "";
    unsafe { @memcpy(buf[0..s.len], s); }
    return buf;
}

fn wmJoin(alloc: std.mem.Allocator, parts: []const []const u8, sep: []const u8): []const u8 {
    if (parts.len == 0) return "";
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < parts.len) : (i += 1) {
        if (i > 0) out.appendSlice(alloc, sep) catch return "";
        out.appendSlice(alloc, parts[i]) catch return "";
    }
    return out.items;
}

const wm_empty_slices: [0][]const u8 = [];

fn wmSplitWs(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && wmIsWs(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        while (i < s.len && !wmIsWs(s[i])) : (i += 1) {}
        list.append(alloc, s[start..i]) catch return wm_empty_slices[0..0];
    }
    const out_slice = list.toOwnedSlice(alloc) catch return wm_empty_slices[0..0];
    return out_slice;
}

fn wmSplitTopLevelWs(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let depth: i32 = 0;
    let quote: u8 = 0;
    let tok_start: usize? = null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            if (tok_start == null) tok_start = i;
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
            } else if (ch == quote) {
                quote = 0;
            }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            if (tok_start == null) tok_start = i;
            quote = ch;
        } else if (ch == '(') {
            if (tok_start == null) tok_start = i;
            depth += 1;
        } else if (ch == ')') {
            if (tok_start == null) tok_start = i;
            if (depth > 0) depth -= 1;
        } else if (depth == 0 && wmIsWs(ch)) {
            if (st := tok_start) {
                list.append(alloc, s[st..i]) catch return wm_empty_slices[0..0];
                tok_start = null;
            }
        } else {
            if (tok_start == null) tok_start = i;
        }
    }
    if (st := tok_start) {
        list.append(alloc, s[st..s.len]) catch return wm_empty_slices[0..0];
    }
    const out_slice = list.toOwnedSlice(alloc) catch return wm_empty_slices[0..0];
    return out_slice;
}

fn wmFmtNum6(alloc: std.mem.Allocator, v: f64): []const u8 {
    if (std.math.isNan(v) || std.math.isInf(v)) return "0";
    const rounded = @round(v * 1000000.0) / 1000000.0;
    const clean = if (@abs(rounded) < 1.0e-12) 0.0 else rounded;
    const raw = std.fmt.allocPrint(alloc, "{d:.6}", .{clean}) catch return "0";
    let end = raw.len;
    if (std.mem.indexOfScalar(u8, raw, '.') != null) {
        while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && raw[end - 1] == '.') end -= 1;
    }
    if (end == 0) return "0";
    if (std.mem.eql(u8, raw[0..end], "-0")) return "0";
    return alloc.dupe(u8, raw[0..end]) catch "0";
}

fn wmFmtNum4(alloc: std.mem.Allocator, v: f64): []const u8 {
    if (std.math.isNan(v) || std.math.isInf(v)) return "0";
    const rounded = @round(v * 10000.0) / 10000.0;
    const clean = if (@abs(rounded) < 1.0e-12) 0.0 else rounded;
    const raw = std.fmt.allocPrint(alloc, "{d:.4}", .{clean}) catch return "0";
    let end = raw.len;
    if (std.mem.indexOfScalar(u8, raw, '.') != null) {
        while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && raw[end - 1] == '.') end -= 1;
    }
    if (end == 0) return "0";
    if (std.mem.eql(u8, raw[0..end], "-0")) return "0";
    return alloc.dupe(u8, raw[0..end]) catch "0";
}

fn wmJsRound(v: f64): i64 {
    return @as(i64, @intFromFloat(@floor(v + 0.5)));
}

fn wmIsPlainNumber(s: []const u8): bool {
    const t = wmTrim(s);
    if (t.len == 0) return false;
    let i: usize = 0;
    if (t[i] == '+' || t[i] == '-') i += 1;
    if (i >= t.len) return false;
    let has_digit = false;
    while (i < t.len && wmIsDigit(t[i])) : (i += 1) {
        has_digit = true;
    }
    if (i < t.len && t[i] == '.') {
        i += 1;
        while (i < t.len && wmIsDigit(t[i])) : (i += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return false;
    if (i < t.len && (t[i] == 'e' || t[i] == 'E')) {
        i += 1;
        if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
        let exp_d = false;
        while (i < t.len && wmIsDigit(t[i])) : (i += 1) {
            exp_d = true;
        }
        if (!exp_d) return false;
    }
    return i == t.len;
}

fn wmIsPlainInt(s: []const u8): bool {
    const t = wmTrim(s);
    if (t.len == 0) return false;
    let i: usize = 0;
    if (t[i] == '+' || t[i] == '-') i += 1;
    if (i >= t.len) return false;
    while (i < t.len) : (i += 1) {
        if (!wmIsDigit(t[i])) return false;
    }
    return true;
}

fn wmIsSafeArithChars(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (!wmIsDigit(c) && c != '+' && c != '-' && c != '*' && c != '/' && c != '(' && c != ')' && c != '.' && !wmIsWs(c)) {
            return false;
        }
    }
    return true;
}

fn wmStripPctChars(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] != '%') out.append(alloc, s[i]) catch return s;
    }
    return out.items;
}

fn wmStripTrailingSemicolons(s: []const u8): []const u8 {
    let end = s.len;
    while (end > 0 && s[end - 1] == ';') : (end -= 1) {}
    return s[0..end];
}

// =========================================================================
// 2. QuickJS & Map / Global Helper Wrappers
// =========================================================================

fn wmClearEx(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn wmIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn wmIsNullOrUndef(v: JSValue): bool {
    return v.tag == JS_TAG_NULL || v.tag == JS_TAG_UNDEFINED;
}

fn wmSameJs(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn wmGetPropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8): JSValue {
    if (!wmIsObj(obj)) return jsUndefined();
    return JS_GetPropertyStr(ctx, obj, name);
}

fn wmSetPropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8, val: JSValue) {
    if (!wmIsObj(obj)) {
        JS_FreeValue(ctx, val);
        return;
    }
    * = JS_SetPropertyStr(ctx, obj, name, val);
}

fn wmGetIntProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: i32): i32 {
    if (!wmIsObj(obj)) return fallback;
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (wmIsNullOrUndef(v)) return fallback;
    let out: i32 = fallback;
    if (JS_ToInt32(ctx, &out, v) < 0) {
        wmClearEx(ctx);
        return fallback;
    }
    return out;
}

fn wmGetBoolProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: bool): bool {
    if (!wmIsObj(obj)) return fallback;
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (wmIsNullOrUndef(v)) return fallback;
    const r = JS_ToBool(ctx, v);
    if (r < 0) {
        wmClearEx(ctx);
        return fallback;
    }
    return r > 0;
}

fn wmGetStrProp(wctx: WmCtx, obj: JSValue, name: [*c]const u8): []const u8 {
    if (!wmIsObj(obj)) return "";
    const v = JS_GetPropertyStr(wctx.ctx, obj, name);
    defer JS_FreeValue(wctx.ctx, v);
    if (wmIsNullOrUndef(v)) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(wctx.ctx, &len, v, 0);
    if (ptr == null) {
        wmClearEx(wctx.ctx);
        return "";
    }
    defer JS_FreeCString(wctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return wctx.alloc.dupe(u8, slice) catch "";
}

fn wmJsToStr(wctx: WmCtx, v: JSValue): []const u8 {
    if (wmIsNullOrUndef(v)) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(wctx.ctx, &len, v, 0);
    if (ptr == null) {
        wmClearEx(wctx.ctx);
        return "";
    }
    defer JS_FreeCString(wctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return wctx.alloc.dupe(u8, slice) catch "";
}

fn wmJsToF64Opt(ctx: *JSContext, v: JSValue): f64? {
    if (wmIsNullOrUndef(v)) return null;
    if (v.tag == JS_TAG_BOOL) return null;
    if (v.tag == JS_TAG_INT) {
        let iv: i32 = 0;
        if (JS_ToInt32(ctx, &iv, v) < 0) {
            wmClearEx(ctx);
            return null;
        }
        return @as(f64, @floatFromInt(iv));
    }
    let fv: f64 = 0.0;
    if (JS_ToFloat64(ctx, &fv, v) < 0) {
        wmClearEx(ctx);
        return null;
    }
    if (std.math.isNan(fv) || std.math.isInf(fv)) return null;
    return fv;
}

fn wmMapHas(ctx: *JSContext, map_obj: JSValue, key: []const u8): bool {
    if (!wmIsObj(map_obj)) return false;
    const has_fn = JS_GetPropertyStr(ctx, map_obj, "has");
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    const j_key = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_key);
    let args: [1]JSValue = [j_key];
    const res = JS_Call(ctx, has_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wmClearEx(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn wmMapGetOpt(wctx: WmCtx, map_obj: JSValue, key: []const u8): ([]const u8)? {
    if (!wmIsObj(map_obj)) return null;
    const get_fn = JS_GetPropertyStr(wctx.ctx, map_obj, "get");
    defer JS_FreeValue(wctx.ctx, get_fn);
    if (!JS_IsFunction(wctx.ctx, get_fn)) return null;
    const j_key = jsNewString(wctx.ctx, key);
    defer JS_FreeValue(wctx.ctx, j_key);
    let args: [1]JSValue = [j_key];
    const res = JS_Call(wctx.ctx, get_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wmClearEx(wctx.ctx);
        return null;
    }
    defer JS_FreeValue(wctx.ctx, res);
    if (wmIsNullOrUndef(res)) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(wctx.ctx, &len, res, 0);
    if (ptr == null) {
        wmClearEx(wctx.ctx);
        return null;
    }
    defer JS_FreeCString(wctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return wctx.alloc.dupe(u8, slice) catch "";
}

fn wmMapGet(wctx: WmCtx, map_obj: JSValue, key: []const u8): []const u8 {
    return wmMapGetOpt(wctx, map_obj, key) ?? "";
}

fn wmMapSet(ctx: *JSContext, map_obj: JSValue, key: []const u8, val: []const u8) {
    if (!wmIsObj(map_obj)) return;
    const set_fn = JS_GetPropertyStr(ctx, map_obj, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    const j_key = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_key);
    const j_val = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, j_val);
    let args: [2]JSValue = [j_key, j_val];
    const res = JS_Call(ctx, set_fn, map_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wmClearEx(ctx);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn wmMapDelete(ctx: *JSContext, map_obj: JSValue, key: []const u8) {
    if (!wmIsObj(map_obj)) return;
    const del_fn = JS_GetPropertyStr(ctx, map_obj, "delete");
    defer JS_FreeValue(ctx, del_fn);
    if (!JS_IsFunction(ctx, del_fn)) return;
    const j_key = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_key);
    let args: [1]JSValue = [j_key];
    const res = JS_Call(ctx, del_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wmClearEx(ctx);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn wmCallWinHelper(
    ctx: *JSContext,
    global_obj: JSValue,
    primary_name: [*c]const u8,
    fallback_name: [*c]const u8,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    let f = JS_GetPropertyStr(ctx, global_obj, primary_name);
    if (!JS_IsFunction(ctx, f)) {
        JS_FreeValue(ctx, f);
        f = JS_GetPropertyStr(ctx, global_obj, fallback_name);
    }
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    const out_val = JS_Call(ctx, f, global_obj, argc, argv);
    if (jsIsException(out_val)) {
        wmClearEx(ctx);
        return jsUndefined();
    }
    return out_val;
}

struct WmLhDimParser {
    src: []const u8,
    p: usize,

    fn skip(*_) {
        while (_.p < _.src.len && wmIsWs(_.src[_.p])) : (_.p += 1) {}
    }

    fn parseE(*_): i32? {
        const l = _.parseT() orelse return null;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '+' && _.src[_.p] != '-')) break;
            _.p += 1;
            * = _.parseT() orelse return null;
        }
        return l;
    }

    fn parseT(*_): i32? {
        let l = _.parseF() orelse return null;
        while (true) {
            _.skip();
            if (_.p >= _.src.len || (_.src[_.p] != '*' && _.src[_.p] != '/')) break;
            const op = _.src[_.p];
            _.p += 1;
            const r = _.parseF() orelse return null;
            if (op == '*') l += r else l -= r;
        }
        return l;
    }

    fn parseF(*_): i32? {
        _.skip();
        if (_.p >= _.src.len) return null;
        if ((_.src[_.p] == '+' || _.src[_.p] == '-') &&
            !(_.p + 1 < _.src.len && (wmIsDigit(_.src[_.p + 1]) || _.src[_.p + 1] == '.'))) {
            _.p += 1;
            return _.parseF();
        }
        if (wmIsAlpha(_.src[_.p])) {
            const st = _.p;
            while (_.p < _.src.len && (wmIsAlpha(_.src[_.p]) || wmIsDigit(_.src[_.p]) || _.src[_.p] == '-' || _.src[_.p] == '_')) : (_.p += 1) {}
            const ident = _.src[st.._.p];
            _.skip();
            if (_.p < _.src.len && _.src[_.p] == '(') {
                _.p += 1;
                let first: i32? = null;
                while (_.p < _.src.len) {
                    _.skip();
                    if (_.p < _.src.len && _.src[_.p] == ')') {
                        _.p += 1;
                        break;
                    }
                    const a = _.parseE() orelse return null;
                    if (first == null) first = a;
                    _.skip();
                    if (_.p < _.src.len && _.src[_.p] == ',') {
                        _.p += 1;
                        continue;
                    }
                    if (_.p < _.src.len && _.src[_.p] == ')') {
                        _.p += 1;
                        break;
                    }
                    return null;
                }
                if (wmEqlIgnoreCase(ident, "sign") || wmEqlIgnoreCase(ident, "progress")) return @as(i32, 0);
                return first;
            }
            return @as(i32, 0);
        }
        if (_.src[_.p] == '(') {
            _.p += 1;
            const inn = _.parseE() orelse return null;
            _.skip();
            if (_.p >= _.src.len || _.src[_.p] != ')') return null;
            _.p += 1;
            return inn;
        }
        if (nu := wmParseNumWithUnitAt(_.src, _.p)) {
            _.p = nu.end;
            if (nu.unit.len == 0) return @as(i32, 0);
            if (wmEqlIgnoreCase(nu.unit, "deg") || wmEqlIgnoreCase(nu.unit, "rad") ||
                wmEqlIgnoreCase(nu.unit, "grad") || wmEqlIgnoreCase(nu.unit, "turn") ||
                wmEqlIgnoreCase(nu.unit, "s") || wmEqlIgnoreCase(nu.unit, "ms") ||
                wmEqlIgnoreCase(nu.unit, "hz") || wmEqlIgnoreCase(nu.unit, "khz") ||
                wmEqlIgnoreCase(nu.unit, "dpi") || wmEqlIgnoreCase(nu.unit, "dpcm") ||
                wmEqlIgnoreCase(nu.unit, "dppx")) {
                return @as(i32, 0);
            }
            return @as(i32, 1);
        }
        return null;
    }
}

fn wmLineHeightExprIsNumber(expr: []const u8): bool {
    let parser = WmLhDimParser{ src: expr, p: 0 };
    const dim = parser.parseE() orelse return false;
    parser.skip();
    if (parser.p != expr.len) return false;
    return dim == 0;
}

fn wmEvalCssLengthExpr(wctx: WmCtx, expr: []const u8, pct_base: f64?, font_size: f64, line_height: f64?): f64? {
    let eval_expr = expr;
    if (wmContainsIgnoreCase(eval_expr, "progress(")) {
        eval_expr = wmEvalProgressCalls(wctx, eval_expr, wctx.element);
    }
    const j_expr = jsNewString(wctx.ctx, eval_expr);
    defer JS_FreeValue(wctx.ctx, j_expr);
    const j_pct = if (pb := pct_base) jsFloat(pb) else jsNull();
    defer JS_FreeValue(wctx.ctx, j_pct);
    const j_fs = jsFloat(font_size);
    defer JS_FreeValue(wctx.ctx, j_fs);
    if (lh := line_height) {
        const j_lh = jsFloat(lh);
        defer JS_FreeValue(wctx.ctx, j_lh);
        let args: [4]JSValue = [j_expr, j_pct, j_fs, j_lh];
        const res = wmCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_evalCssLengthExpr", "evalCssLengthExpr", 4, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(wctx.ctx, res);
        return wmJsToF64Opt(wctx.ctx, res);
    } else {
        let args: [3]JSValue = [j_expr, j_pct, j_fs];
        const res = wmCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_evalCssLengthExpr", "evalCssLengthExpr", 3, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(wctx.ctx, res);
        return wmJsToF64Opt(wctx.ctx, res);
    }
}

fn wmJsToF64RawOpt(ctx: *JSContext, v: JSValue): f64? {
    if (wmIsNullOrUndef(v)) return null;
    if (v.tag == JS_TAG_BOOL) return null;
    if (v.tag == JS_TAG_INT) {
        let iv: i32 = 0;
        if (JS_ToInt32(ctx, &iv, v) < 0) {
            wmClearEx(ctx);
            return null;
        }
        return @as(f64, @floatFromInt(iv));
    }
    let fv: f64 = 0.0;
    if (JS_ToFloat64(ctx, &fv, v) < 0) {
        wmClearEx(ctx);
        return null;
    }
    return fv;
}

fn wmEvalCssLengthExprRaw(wctx: WmCtx, expr: []const u8, pct_base: f64?, font_size: f64, line_height: f64?): f64? {
    let eval_expr = expr;
    if (wmContainsIgnoreCase(eval_expr, "progress(")) {
        eval_expr = wmEvalProgressCalls(wctx, eval_expr, wctx.element);
    }
    const j_expr = jsNewString(wctx.ctx, eval_expr);
    defer JS_FreeValue(wctx.ctx, j_expr);
    const j_pct = if (pb := pct_base) jsFloat(pb) else jsNull();
    defer JS_FreeValue(wctx.ctx, j_pct);
    const j_fs = jsFloat(font_size);
    defer JS_FreeValue(wctx.ctx, j_fs);
    if (lh := line_height) {
        const j_lh = jsFloat(lh);
        defer JS_FreeValue(wctx.ctx, j_lh);
        let args: [4]JSValue = [j_expr, j_pct, j_fs, j_lh];
        const res = wmCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_evalCssLengthExpr", "evalCssLengthExpr", 4, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(wctx.ctx, res);
        return wmJsToF64RawOpt(wctx.ctx, res);
    } else {
        let args: [3]JSValue = [j_expr, j_pct, j_fs];
        const res = wmCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_evalCssLengthExpr", "evalCssLengthExpr", 3, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(wctx.ctx, res);
        return wmJsToF64RawOpt(wctx.ctx, res);
    }
}

fn wmFormatCssPx(wctx: WmCtx, px: f64): []const u8 {
    const j_px = jsFloat(px);
    defer JS_FreeValue(wctx.ctx, j_px);
    let args: [1]JSValue = [j_px];
    const js_ret = wmCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_formatCssPx", "formatCssPx", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, js_ret);
    if (js_ret.tag == JS_TAG_STRING) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(wctx.ctx, &s_len, js_ret, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(wctx.ctx, s_ptr);
            const s_slice = unsafe { s_ptr.?[0..s_len] };
            return wctx.alloc.dupe(u8, s_slice) catch "";
        }
    }
    const s = wmFmtNum6(wctx.alloc, px);
    return std.fmt.allocPrint(wctx.alloc, "{s}px", .{s}) catch "0px";
}

fn wmComputeElementUsedWidthPx(wctx: WmCtx, el: JSValue, depth: i32): f64 {
    let args: [2]JSValue = [el, jsInt(depth)];
    const res = wmCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_computeElementUsedWidthPx", "computeElementUsedWidthPx", 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, res);
    return wmJsToF64Opt(wctx.ctx, res) ?? 0.0;
}

fn wmCollectRawComputedMapReadonly(wctx: WmCtx, el: JSValue, pseudo: []const u8): JSValue {
    const j_p = jsNewString(wctx.ctx, pseudo);
    defer JS_FreeValue(wctx.ctx, j_p);
    let args: [2]JSValue = [el, j_p];
    return wmCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_collectRawComputedMapReadonly", "collectRawComputedMapReadonly", 2, unsafe { @ptrCast(&args[0]) });
}

fn wmNormalizeCssValue(wctx: WmCtx, prop: []const u8, val: []const u8): []const u8 {
    const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_normalizeCssValue");
    defer JS_FreeValue(wctx.ctx, f);
    if (!JS_IsFunction(wctx.ctx, f)) return val;
    const j_prop = jsNewString(wctx.ctx, prop);
    defer JS_FreeValue(wctx.ctx, j_prop);
    const j_val = jsNewString(wctx.ctx, val);
    defer JS_FreeValue(wctx.ctx, j_val);
    let args: [2]JSValue = [j_prop, j_val];
    const res = JS_Call(wctx.ctx, f, wctx.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wmClearEx(wctx.ctx);
        return val;
    }
    defer JS_FreeValue(wctx.ctx, res);
    if (res.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(wctx.ctx, &len, res, 0);
        if (ptr != null) {
            defer JS_FreeCString(wctx.ctx, ptr);
            const slice = unsafe { ptr.?[0..len] };
            return wctx.alloc.dupe(u8, slice) catch val;
        }
    }
    return val;
}

fn wmSplitCssTokens(wctx: WmCtx, raw: []const u8): [][]const u8 {
    const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_splitCssTokens");
    defer JS_FreeValue(wctx.ctx, f);
    if (JS_IsFunction(wctx.ctx, f)) {
        const j_raw = jsNewString(wctx.ctx, raw);
        defer JS_FreeValue(wctx.ctx, j_raw);
        let args: [1]JSValue = [j_raw];
        const res = JS_Call(wctx.ctx, f, wctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(res)) {
            wmClearEx(wctx.ctx);
        } else {
            defer JS_FreeValue(wctx.ctx, res);
            if (JS_IsArray(res)) {
                const len_i = wmGetIntProp(wctx.ctx, res, "length", 0);
                let out: std.ArrayListUnmanaged([]const u8) = .empty;
                let i: i32 = 0;
                while (i < len_i) : (i += 1) {
                    const item = JS_GetPropertyUint32(wctx.ctx, res, @as(u32, @intCast(i)));
                    defer JS_FreeValue(wctx.ctx, item);
                    out.append(wctx.alloc, wmJsToStr(wctx, item)) catch return [];
                }
                return out.items;
            }
        }
    }
    return wmSplitWs(wctx.alloc, raw);
}

fn wmGetComputedStyleProp(wctx: WmCtx, el: JSValue, prop: []const u8): []const u8 {
    if (!wmIsObj(el)) return "";
    const gcs = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "getComputedStyle");
    defer JS_FreeValue(wctx.ctx, gcs);
    if (!JS_IsFunction(wctx.ctx, gcs)) return "";
    let g_args: [1]JSValue = [el];
    const cs_obj = JS_Call(wctx.ctx, gcs, wctx.global_obj, 1, unsafe { @ptrCast(&g_args[0]) });
    if (jsIsException(cs_obj)) {
        wmClearEx(wctx.ctx);
        return "";
    }
    defer JS_FreeValue(wctx.ctx, cs_obj);
    if (!wmIsObj(cs_obj)) return "";
    const gpv = JS_GetPropertyStr(wctx.ctx, cs_obj, "getPropertyValue");
    defer JS_FreeValue(wctx.ctx, gpv);
    if (!JS_IsFunction(wctx.ctx, gpv)) return "";
    const j_prop = jsNewString(wctx.ctx, prop);
    defer JS_FreeValue(wctx.ctx, j_prop);
    let p_args: [1]JSValue = [j_prop];
    const val = JS_Call(wctx.ctx, gpv, cs_obj, 1, unsafe { @ptrCast(&p_args[0]) });
    if (jsIsException(val)) {
        wmClearEx(wctx.ctx);
        return "";
    }
    defer JS_FreeValue(wctx.ctx, val);
    if (wmIsNullOrUndef(val)) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(wctx.ctx, &len, val, 0);
    if (ptr == null) {
        wmClearEx(wctx.ctx);
        return "";
    }
    defer JS_FreeCString(wctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return wctx.alloc.dupe(u8, slice) catch "";
}

fn wmGetParentEl(ctx: *JSContext, el: JSValue): JSValue {
    if (!wmIsObj(el)) return jsNull();
    const p = JS_GetPropertyStr(ctx, el, "parentElement");
    if (wmIsObj(p)) return p;
    JS_FreeValue(ctx, p);
    const pn = JS_GetPropertyStr(ctx, el, "parentNode");
    if (wmIsObj(pn)) {
        const nt = wmGetIntProp(ctx, pn, "nodeType", 0);
        if (nt == 1) return pn;
    }
    JS_FreeValue(ctx, pn);
    return jsNull();
}

// =========================================================================
// 3. Pure CP Arithmetic, Sign & Expression Evaluators
// =========================================================================

const WmArithParser = struct {
    s: []const u8,
    pos: usize,

    fn skipWs(*_) {
        while (_.pos < _.s.len && wmIsWs(_.s[_.pos])) : (_.pos += 1) {}
    }

    fn parseExpr(*_): f64? {
        let left = _.parseTerm() ?? return null;
        while (true) {
            _.skipWs();
            if (_.pos >= _.s.len) break;
            const op = _.s[_.pos];
            if (op != '+' && op != '-') break;
            _.pos += 1;
            const right = _.parseTerm() ?? return null;
            if (op == '+') left += right else left -= right;
        }
        return left;
    }

    fn parseTerm(*_): f64? {
        let left = _.parseFactor() ?? return null;
        while (true) {
            _.skipWs();
            if (_.pos >= _.s.len) break;
            const op = _.s[_.pos];
            if (op != '*' && op != '/') break;
            _.pos += 1;
            const right = _.parseFactor() ?? return null;
            if (op == '*') {
                left *= right;
            } else {
                if (right == 0.0) return null;
                left /= right;
            }
        }
        return left;
    }

    fn parseFactor(*_): f64? {
        _.skipWs();
        if (_.pos >= _.s.len) return null;
        const ch = _.s[_.pos];
        if (ch == '+') {
            _.pos += 1;
            return _.parseFactor();
        }
        if (ch == '-') {
            _.pos += 1;
            const v = _.parseFactor() ?? return null;
            return -v;
        }
        if (ch == '(') {
            _.pos += 1;
            const v = _.parseExpr() ?? return null;
            _.skipWs();
            if (_.pos >= _.s.len || _.s[_.pos] != ')') return null;
            _.pos += 1;
            return v;
        }
        const start = _.pos;
        let has_digit = false;
        while (_.pos < _.s.len && wmIsDigit(_.s[_.pos])) : (_.pos += 1) {
            has_digit = true;
        }
        if (_.pos < _.s.len && _.s[_.pos] == '.') {
            _.pos += 1;
            while (_.pos < _.s.len && wmIsDigit(_.s[_.pos])) : (_.pos += 1) {
                has_digit = true;
            }
        }
        if (!has_digit) return null;
        if (_.pos < _.s.len && (_.s[_.pos] == 'e' || _.s[_.pos] == 'E')) {
            const exp_save = _.pos;
            _.pos += 1;
            if (_.pos < _.s.len && (_.s[_.pos] == '+' || _.s[_.pos] == '-')) _.pos += 1;
            let exp_d = false;
            while (_.pos < _.s.len && wmIsDigit(_.s[_.pos])) : (_.pos += 1) {
                exp_d = true;
            }
            if (!exp_d) _.pos = exp_save;
        }
        return std.fmt.parseFloat(f64, _.s[start.._.pos]) catch return null;
    }
};

fn wmEvalArith(s: []const u8): f64? {
    let p = WmArithParser{ s: s, pos: 0 };
    const val = p.parseExpr() ?? return null;
    p.skipWs();
    if (p.pos != s.len) return null;
    if (std.math.isNan(val) || std.math.isInf(val)) return null;
    return val;
}

fn wmEvalSafeArith(s: []const u8): f64? {
    if (!wmIsSafeArithChars(s)) return null;
    return wmEvalArith(s);
}

fn wmParseNumWithUnitAt(s: []const u8, start: usize): (struct { num: f64, unit: []const u8, end: usize })? {
    let i = start;
    if (i >= s.len) return null;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digit = false;
    while (i < s.len && wmIsDigit(s[i])) : (i += 1) {
        has_digit = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && wmIsDigit(s[i])) : (i += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return null;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        const exp_save = i;
        i += 1;
        if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
        let exp_d = false;
        while (i < s.len && wmIsDigit(s[i])) : (i += 1) {
            exp_d = true;
        }
        if (!exp_d) i = exp_save;
    }
    const num_end = i;
    const num = std.fmt.parseFloat(f64, s[start..num_end]) catch return null;
    const unit_start = i;
    while (i < s.len && (wmIsAlpha(s[i]) || s[i] == '%')) : (i += 1) {}
    return .{ num: num, unit: s[unit_start..i], end: i };
}

fn wmMathSign(v: f64): f64 {
    if (v > 0.0) return 1.0;
    if (v < 0.0) return -1.0;
    return 0.0;
}

fn wmHasMathFnPrefix(s: []const u8): bool {
    const prefixes: [4][]const u8 = [ "calc(", "min(", "max(", "clamp(" ];
    for (p of prefixes) {
        if (wmStartsWithIgnoreCase(s, p)) return true;
    }
    return false;
}

fn wmHasFullMathFnPrefix(s: []const u8): bool {
    const prefixes: [22][]const u8 = [
        "calc(", "min(", "max(", "clamp(", "sin(", "cos(", "tan(",
        "atan(", "asin(", "acos(", "atan2(", "pow(", "sqrt(", "hypot(",
        "log(", "exp(", "abs(", "sign(", "round(", "mod(", "rem(",
        "progress(",
    ];
    for (p of prefixes) {
        if (wmStartsWithIgnoreCase(s, p)) return true;
    }
    return false;
}

fn wmHasLengthMathFnPrefix(s: []const u8): bool {
    const prefixes: [10][]const u8 = [
        "calc(", "min(", "max(", "clamp(", "round(", "mod(", "rem(", "abs(", "sign(", "progress(",
    ];
    for (p of prefixes) {
        if (wmStartsWithIgnoreCase(s, p)) return true;
    }
    return false;
}

fn wmContainsMathFnCall(s: []const u8): bool {
    const fns: [6][]const u8 = [ "calc(", "min(", "max(", "clamp(", "sign(", "progress(" ];
    for (f of fns) {
        if (wmContainsIgnoreCase(s, f)) return true;
    }
    return false;
}

fn wmContainsUnitToken(s: []const u8): bool {
    const units: [50][]const u8 = [
        "px", "em", "rem", "ex", "rex", "cap", "rcap", "ch", "rch", "ic", "ric", "lh", "rlh",
        "vw", "vh", "vi", "vb", "vmin", "vmax",
        "svw", "svh", "svi", "svb", "svmin", "svmax",
        "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax",
        "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax",
        "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
        "cm", "mm", "q", "in", "pt", "pc", "%",
    ];
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '%') return true;
        if (wmIsAlpha(s[i]) && (i == 0 || !wmIsAlpha(s[i - 1]))) {
            for (u of units) {
                if (u.len > 0 && u[0] != '%' && i + u.len <= s.len && wmEqlIgnoreCase(s[i .. i + u.len], u)) {
                    const after = i + u.len;
                    if (after == s.len || (!wmIsAlpha(s[after]) && !wmIsDigit(s[after]) && s[after] != '-')) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

fn wmResolveContainerW(wctx: WmCtx, el: JSValue): f64 {
    let cw: f64 = 800.0;
    let cur = wmGetPropStr(wctx.ctx, el, "parentElement");
    while (wmIsObj(cur)) {
        const p_map = wmCollectRawComputedMapReadonly(wctx, cur, "");
        defer JS_FreeValue(wctx.ctx, p_map);
        const ct = wmToLowerAlloc(wctx.alloc, wmMapGet(wctx, p_map, "container-type"));
        if (std.mem.indexOf(u8, ct, "inline-size") != null || std.mem.eql(u8, ct, "size")) {
            const w_raw = wmTrim(wmMapGet(wctx, p_map, "width"));
            if (wmEndsWithIgnoreCase(w_raw, "px")) {
                const num_s = w_raw[0 .. w_raw.len - 2];
                if (wmIsPlainNumber(num_s)) {
                    if (v := std.fmt.parseFloat(f64, num_s) catch null) {
                        cw = v;
                        JS_FreeValue(wctx.ctx, cur);
                        return cw;
                    }
                }
            }
        }
        const next_cur = wmGetPropStr(wctx.ctx, cur, "parentElement");
        JS_FreeValue(wctx.ctx, cur);
        cur = next_cur;
    }
    JS_FreeValue(wctx.ctx, cur);
    return cw;
}

fn wmGetRootFontSize(wctx: WmCtx, el: JSValue, fallback_fs: f64): f64 {
    const owner_doc = wmGetPropStr(wctx.ctx, el, "ownerDocument");
    defer JS_FreeValue(wctx.ctx, owner_doc);
    if (!wmIsObj(owner_doc)) return fallback_fs;
    const doc_el = wmGetPropStr(wctx.ctx, owner_doc, "documentElement");
    defer JS_FreeValue(wctx.ctx, doc_el);
    if (!wmIsObj(doc_el)) return fallback_fs;
    if (wmSameJs(doc_el, el)) return fallback_fs;
    const r_map = wmCollectRawComputedMapReadonly(wctx, doc_el, "");
    defer JS_FreeValue(wctx.ctx, r_map);
    const r_fs = wmTrim(wmMapGet(wctx, r_map, "font-size"));
    if (p := wmParseNumWithUnitAt(r_fs, 0)) {
        if (p.num > 0.0) return p.num;
    }
    return 16.0;
}

const WmSibInfo = struct {
    si: i32,
    sc: i32,
};

fn wmGetSiblingIndexCount(wctx: WmCtx, el: JSValue): WmSibInfo {
    let si: i32 = 1;
    let sc: i32 = 1;
    if (!wmIsObj(el)) return WmSibInfo{ si: si, sc: sc };
    const pn = wmGetPropStr(wctx.ctx, el, "parentNode");
    defer JS_FreeValue(wctx.ctx, pn);
    if (!wmIsObj(pn)) return WmSibInfo{ si: si, sc: sc };
    const pn_type = wmGetIntProp(wctx.ctx, pn, "nodeType", 0);
    if (pn_type != 11) {
        const ch = wmGetPropStr(wctx.ctx, pn, "children");
        defer JS_FreeValue(wctx.ctx, ch);
        if (wmIsObj(ch)) {
            const len_i = wmGetIntProp(wctx.ctx, ch, "length", 0);
            if (len_i > 0) {
                sc = len_i;
                let k: i32 = 0;
                while (k < len_i) : (k += 1) {
                    const item = JS_GetPropertyUint32(wctx.ctx, ch, @as(u32, @intCast(k)));
                    defer JS_FreeValue(wctx.ctx, item);
                    if (wmSameJs(item, el)) {
                        si = k + 1;
                        break;
                    }
                }
                return WmSibInfo{ si: si, sc: sc };
            }
        }
    }
    const cns = wmGetPropStr(wctx.ctx, pn, "childNodes");
    defer JS_FreeValue(wctx.ctx, cns);
    if (wmIsObj(cns)) {
        const len_i = wmGetIntProp(wctx.ctx, cns, "length", 0);
        if (len_i > 0) {
            let elem_count: i32 = 0;
            let k: i32 = 0;
            while (k < len_i) : (k += 1) {
                const item = JS_GetPropertyUint32(wctx.ctx, cns, @as(u32, @intCast(k)));
                defer JS_FreeValue(wctx.ctx, item);
                if (wmIsObj(item) && wmGetIntProp(wctx.ctx, item, "nodeType", 0) == 1) {
                    elem_count += 1;
                    if (wmSameJs(item, el)) si = elem_count;
                }
            }
            if (elem_count > 0) sc = elem_count;
        }
    }
    return WmSibInfo{ si: si, sc: sc };
}

fn wmHasSiblingCall(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (wmStartsWithIgnoreCase(s[i..], "sibling-index") || wmStartsWithIgnoreCase(s[i..], "sibling-count")) {
            let j = i + 13;
            while (j < s.len && wmIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') return true;
        }
    }
    return false;
}

fn wmReplaceSiblingCalls(alloc: std.mem.Allocator, s: []const u8, si: i32, sc: i32): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        if (wmStartsWithIgnoreCase(s[i..], "sibling-index")) {
            let j = i + 13;
            while (j < s.len && wmIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') {
                j += 1;
                while (j < s.len && wmIsWs(s[j])) : (j += 1) {}
                if (j < s.len && s[j] == ')') {
                    const num_s = std.fmt.allocPrint(alloc, "{d}", .{si}) catch "1";
                    out.appendSlice(alloc, num_s) catch return s;
                    i = j + 1;
                    continue;
                }
            }
        } else if (wmStartsWithIgnoreCase(s[i..], "sibling-count")) {
            let j = i + 13;
            while (j < s.len && wmIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') {
                j += 1;
                while (j < s.len && wmIsWs(s[j])) : (j += 1) {}
                if (j < s.len && s[j] == ')') {
                    const num_s = std.fmt.allocPrint(alloc, "{d}", .{sc}) catch "1";
                    out.appendSlice(alloc, num_s) catch return s;
                    i = j + 1;
                    continue;
                }
            }
        }
        out.append(alloc, s[i]) catch return s;
        i += 1;
    }
    return out.items;
}

fn wmSplitTopLevelCommas(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let depth: i32 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')') {
            if (depth > 0) depth -= 1;
        } else if (ch == ',' && depth == 0) {
            list.append(alloc, wmTrim(s[start..i])) catch return wm_empty_slices[0..0];
            start = i + 1;
        }
    }
    list.append(alloc, wmTrim(s[start..])) catch return wm_empty_slices[0..0];
    return list.toOwnedSlice(alloc) catch return wm_empty_slices[0..0];
}

fn wmProgressHasLengthUnit(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) {
        if (wmIsDigit(s[i]) || ((s[i] == '+' || s[i] == '-' || s[i] == '.') && i + 1 < s.len && wmIsDigit(s[i + 1]))) {
            if (p := wmParseNumWithUnitAt(s, i)) {
                if (p.unit.len > 0) {
                    if (wmEqlIgnoreCase(p.unit, "px") || wmEqlIgnoreCase(p.unit, "em") ||
                        wmEqlIgnoreCase(p.unit, "rem") || wmEqlIgnoreCase(p.unit, "ex") ||
                        wmEqlIgnoreCase(p.unit, "rex") || wmEqlIgnoreCase(p.unit, "lh") ||
                        wmEqlIgnoreCase(p.unit, "rlh") || wmEqlIgnoreCase(p.unit, "cqw") ||
                        wmEqlIgnoreCase(p.unit, "cqi") || wmEqlIgnoreCase(p.unit, "cm") ||
                        wmEqlIgnoreCase(p.unit, "mm") || wmEqlIgnoreCase(p.unit, "q") ||
                        wmEqlIgnoreCase(p.unit, "in") || wmEqlIgnoreCase(p.unit, "pt") ||
                        wmEqlIgnoreCase(p.unit, "pc"))
                    {
                        return true;
                    }
                }
                i = p.end;
                continue;
            }
        }
        i += 1;
    }
    return false;
}

fn wmResolveProgressUnits(alloc: std.mem.Allocator, inn: []const u8, cw: f64, fs: f64, root_fs: f64, pct_scale: f64): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < inn.len) {
        if (wmIsDigit(inn[i]) || ((inn[i] == '+' || inn[i] == '-' || inn[i] == '.') && i + 1 < inn.len && wmIsDigit(inn[i + 1]))) {
            if (p := wmParseNumWithUnitAt(inn, i)) {
                if (p.unit.len > 0) {
                    let mult: f64? = null;
                    if (wmEqlIgnoreCase(p.unit, "cqw") || wmEqlIgnoreCase(p.unit, "cqi")) mult = cw / 100.0
                    else if (wmEqlIgnoreCase(p.unit, "px")) mult = 1.0
                    else if (wmEqlIgnoreCase(p.unit, "em")) mult = fs
                    else if (wmEqlIgnoreCase(p.unit, "rem")) mult = root_fs
                    else if (wmEqlIgnoreCase(p.unit, "ex")) mult = fs * 0.5
                    else if (wmEqlIgnoreCase(p.unit, "rex")) mult = root_fs * 0.5
                    else if (wmEqlIgnoreCase(p.unit, "lh")) mult = @round(fs * (17.0 / 16.0)) + @round(fs * (5.0 / 16.0))
                    else if (wmEqlIgnoreCase(p.unit, "rlh")) mult = @round(root_fs * (17.0 / 16.0)) + @round(root_fs * (5.0 / 16.0))
                    else if (wmEqlIgnoreCase(p.unit, "cm")) mult = 96.0 / 2.54
                    else if (wmEqlIgnoreCase(p.unit, "mm")) mult = 96.0 / 25.4
                    else if (wmEqlIgnoreCase(p.unit, "q")) mult = 96.0 / 101.6
                    else if (wmEqlIgnoreCase(p.unit, "in")) mult = 96.0
                    else if (wmEqlIgnoreCase(p.unit, "pt")) mult = 96.0 / 72.0
                    else if (wmEqlIgnoreCase(p.unit, "pc")) mult = 16.0
                    else if (wmEqlIgnoreCase(p.unit, "deg")) mult = 1.0
                    else if (wmEqlIgnoreCase(p.unit, "grad")) mult = 0.9
                    else if (wmEqlIgnoreCase(p.unit, "rad")) mult = 180.0 / std.math.pi
                    else if (wmEqlIgnoreCase(p.unit, "turn")) mult = 360.0
                    else if (wmEqlIgnoreCase(p.unit, "s")) mult = 1.0
                    else if (wmEqlIgnoreCase(p.unit, "ms")) mult = 0.001
                    else if (std.mem.eql(u8, p.unit, "%")) mult = pct_scale;
                    if (m := mult) {
                        const val_s = wmFmtNum6(alloc, p.num * m);
                        out.appendSlice(alloc, val_s) catch return inn;
                        i = p.end;
                        continue;
                    }
                }
            }
        }
        out.append(alloc, inn[i]) catch return inn;
        i += 1;
    }
    return out.items;
}

fn wmEvalProgressInnerFns(alloc: std.mem.Allocator, expr: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < expr.len) {
        const left_ok = i == 0 || !wmIsIdentChar(expr[i - 1]);
        if (left_ok && wmStartsWithIgnoreCase(expr[i..], "abs(")) {
            let j = i + 4;
            let depth: i32 = 1;
            while (j < expr.len && depth > 0) : (j += 1) {
                if (expr[j] == '(') depth += 1 else if (expr[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const sub = wmEvalProgressInnerFns(alloc, expr[i + 4 .. j - 1]);
                if (v := wmEvalSafeArith(sub)) {
                    const av = if (v < 0.0) -v else v;
                    out.appendSlice(alloc, wmFmtNum6(alloc, av)) catch return expr;
                    i = j;
                    continue;
                }
            }
        } else if (left_ok && wmStartsWithIgnoreCase(expr[i..], "hypot(")) {
            let j = i + 6;
            let depth: i32 = 1;
            while (j < expr.len && depth > 0) : (j += 1) {
                if (expr[j] == '(') depth += 1 else if (expr[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const parts = wmSplitTopLevelCommas(alloc, expr[i + 6 .. j - 1]);
                let sum_sq: f64 = 0.0;
                let ok = parts.len > 0;
                for (pt of parts) {
                    const sub = wmEvalProgressInnerFns(alloc, pt);
                    if (v := wmEvalSafeArith(sub)) {
                        sum_sq += v * v;
                    } else {
                        ok = false;
                        break;
                    }
                }
                if (ok) {
                    out.appendSlice(alloc, wmFmtNum6(alloc, std.math.sqrt(sum_sq))) catch return expr;
                    i = j;
                    continue;
                }
            }
        } else if (left_ok && wmStartsWithIgnoreCase(expr[i..], "sign(")) {
            let j = i + 5;
            let depth: i32 = 1;
            while (j < expr.len && depth > 0) : (j += 1) {
                if (expr[j] == '(') depth += 1 else if (expr[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const sub = wmEvalProgressInnerFns(alloc, expr[i + 5 .. j - 1]);
                if (v := wmEvalSafeArith(sub)) {
                    out.appendSlice(alloc, wmFmtNum6(alloc, wmMathSign(v))) catch return expr;
                    i = j;
                    continue;
                }
            }
        }
        out.append(alloc, expr[i]) catch return expr;
        i += 1;
    }
    return out.items;
}

fn wmEvalProgressArg(wctx: WmCtx, raw_arg: []const u8, el: JSValue, cw: f64, fs: f64, root_fs: f64, pct_scale: f64): f64? {
    let cur = wmEvalProgressCalls(wctx, raw_arg, el);
    cur = wmEvalSignCallsCore(wctx, cur, el, cw, fs, root_fs);
    const resolved = wmResolveProgressUnits(wctx.alloc, cur, cw, fs, root_fs, pct_scale);
    const folded = wmEvalProgressInnerFns(wctx.alloc, resolved);
    return wmEvalSafeArith(folded);
}

fn wmEvalProgressCalls(wctx: WmCtx, raw_expr: []const u8, el: JSValue): []const u8 {
    let cur = raw_expr;
    if (wmHasSiblingCall(cur)) {
        const sib_info = wmGetSiblingIndexCount(wctx, el);
        cur = wmReplaceSiblingCalls(wctx.alloc, cur, sib_info.si, sib_info.sc);
    }
    if (!wmContainsIgnoreCase(cur, "progress(")) return cur;
    const cw = wmResolveContainerW(wctx, el);
    const fs_raw = wmMapGet(wctx, wctx.computed_map, "font-size");
    let fs: f64 = 16.0;
    if (p := wmParseNumWithUnitAt(wmTrim(fs_raw), 0)) {
        if (p.num >= 0.0) fs = p.num;
    }
    const root_fs = wmGetRootFontSize(wctx, el, fs);

    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < cur.len) {
        if (wmStartsWithIgnoreCase(cur[i..], "progress(") && (i == 0 || !wmIsIdentChar(cur[i - 1]))) {
            let j = i + 9;
            let depth: i32 = 1;
            while (j < cur.len && depth > 0) : (j += 1) {
                if (cur[j] == '(') depth += 1 else if (cur[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const inn = cur[i + 9 .. j - 1];
                const args = wmSplitTopLevelCommas(wctx.alloc, inn);
                if (args.len == 3) {
                    let arg0 = wmTrim(args[0]);
                    let no_clamp = false;
                    if (wmStartsWithIgnoreCase(arg0, "no-clamp") && arg0.len > 8 && wmIsWs(arg0[8])) {
                        no_clamp = true;
                        arg0 = wmTrim(arg0[8..]);
                    }
                    const has_len = wmProgressHasLengthUnit(arg0) || wmProgressHasLengthUnit(args[1]) || wmProgressHasLengthUnit(args[2]);
                    const pct_scale = if (has_len) cw / 100.0 else 1.0;
                    const v_opt = wmEvalProgressArg(wctx, arg0, el, cw, fs, root_fs, pct_scale);
                    const s_opt = wmEvalProgressArg(wctx, args[1], el, cw, fs, root_fs, pct_scale);
                    const e_opt = wmEvalProgressArg(wctx, args[2], el, cw, fs, root_fs, pct_scale);
                    if (val := v_opt) {
                        if (st := s_opt) {
                            if (en := e_opt) {
                                if (en == st) {
                                    if (!no_clamp) {
                                        out.appendSlice(wctx.alloc, "0") catch return cur;
                                    } else if (val > st) {
                                        out.appendSlice(wctx.alloc, "infinity") catch return cur;
                                    } else if (val < st) {
                                        out.appendSlice(wctx.alloc, "-infinity") catch return cur;
                                    } else {
                                        out.appendSlice(wctx.alloc, "0") catch return cur;
                                    }
                                    i = j;
                                    continue;
                                }
                                let r = (val - st) / (en - st);
                                if (!no_clamp) {
                                    if (r < 0.0) r = 0.0;
                                    if (r > 1.0) r = 1.0;
                                }
                                const s_r = wmFmtNum6(wctx.alloc, r);
                                out.appendSlice(wctx.alloc, s_r) catch return cur;
                                i = j;
                                continue;
                            }
                        }
                    }
                }
            }
        }
        out.append(wctx.alloc, cur[i]) catch return cur;
        i += 1;
    }
    return out.items;
}

fn wmEvalSignCallsCore(wctx: WmCtx, cur: []const u8, el: JSValue, cw: f64, fs: f64, root_fs: f64): []const u8 {
    * = el;
    if (!wmContainsIgnoreCase(cur, "sign(")) return cur;

    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < cur.len) {
        if (wmStartsWithIgnoreCase(cur[i..], "sign(") && (i == 0 || !wmIsIdentChar(cur[i - 1]))) {
            let j = i + 5;
            let depth: i32 = 1;
            while (j < cur.len && depth > 0) : (j += 1) {
                if (cur[j] == '(') depth += 1 else if (cur[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const inn = cur[i + 5 .. j - 1];
                const resolved_inn = wmResolveSignInner(wctx.alloc, inn, cw, fs, root_fs);
                if (val := wmEvalSafeArith(resolved_inn)) {
                    const sg = wmMathSign(val);
                    const s_sg = wmFmtNum6(wctx.alloc, sg);
                    out.appendSlice(wctx.alloc, s_sg) catch return cur;
                    i = j;
                    continue;
                }
            }
        }
        out.append(wctx.alloc, cur[i]) catch return cur;
        i += 1;
    }
    return out.items;
}

fn wmEvalSignCalls(wctx: WmCtx, raw_expr: []const u8, el: JSValue): []const u8 {
    let cur = raw_expr;
    if (wmHasSiblingCall(cur)) {
        const sib_info = wmGetSiblingIndexCount(wctx, el);
        cur = wmReplaceSiblingCalls(wctx.alloc, cur, sib_info.si, sib_info.sc);
    }
    if (wmContainsIgnoreCase(cur, "progress(")) {
        cur = wmEvalProgressCalls(wctx, cur, el);
    }
    if (!wmContainsIgnoreCase(cur, "sign(")) return cur;
    const cw = wmResolveContainerW(wctx, el);
    const fs_raw = wmMapGet(wctx, wctx.computed_map, "font-size");
    let fs: f64 = 16.0;
    if (p := wmParseNumWithUnitAt(wmTrim(fs_raw), 0)) {
        if (p.num >= 0.0) fs = p.num;
    }
    const root_fs = wmGetRootFontSize(wctx, el, fs);
    return wmEvalSignCallsCore(wctx, cur, el, cw, fs, root_fs);
}

fn wmResolveSignInner(alloc: std.mem.Allocator, inn: []const u8, cw: f64, fs: f64, root_fs: f64): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < inn.len) {
        if (wmIsDigit(inn[i]) || ((inn[i] == '+' || inn[i] == '-' || inn[i] == '.') && i + 1 < inn.len && wmIsDigit(inn[i + 1]))) {
            if (p := wmParseNumWithUnitAt(inn, i)) {
                if (p.unit.len > 0) {
                    let mult: f64? = null;
                    if (wmEqlIgnoreCase(p.unit, "cqw") || wmEqlIgnoreCase(p.unit, "cqi")) mult = cw / 100.0
                    else if (wmEqlIgnoreCase(p.unit, "px")) mult = 1.0
                    else if (wmEqlIgnoreCase(p.unit, "em")) mult = fs
                    else if (wmEqlIgnoreCase(p.unit, "rem")) mult = root_fs;
                    if (m := mult) {
                        const val_s = wmFmtNum6(alloc, p.num * m);
                        out.appendSlice(alloc, val_s) catch return inn;
                        i = p.end;
                        continue;
                    }
                }
            }
        }
        out.append(alloc, inn[i]) catch return inn;
        i += 1;
    }
    return out.items;
}

fn wmEvalSignWithCw(alloc: std.mem.Allocator, expr: []const u8, cw: f64, font_size: f64): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < expr.len) {
        if (wmStartsWithIgnoreCase(expr[i..], "sign(") && (i == 0 || !wmIsIdentChar(expr[i - 1]))) {
            let j = i + 5;
            let depth: i32 = 1;
            while (j < expr.len && depth > 0) : (j += 1) {
                if (expr[j] == '(') depth += 1 else if (expr[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const inn = expr[i + 5 .. j - 1];
                const resolved = wmResolveSignInner(alloc, inn, cw, font_size, 16.0);
                if (v := wmEvalSafeArith(resolved)) {
                    out.appendSlice(alloc, wmFmtNum6(alloc, wmMathSign(v))) catch return expr;
                    i = j;
                    continue;
                }
            }
        }
        out.append(alloc, expr[i]) catch return expr;
        i += 1;
    }
    return out.items;
}

fn wmEvalLinearPctPx(alloc: std.mem.Allocator, inner: []const u8, pct_val: f64, px_val: f64, font_size: f64): f64? {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < inner.len) {
        const can_num = wmIsDigit(inner[i]) ||
            ((inner[i] == '+' || inner[i] == '-' || inner[i] == '.') && i + 1 < inner.len && wmIsDigit(inner[i + 1])) ||
            ((inner[i] == '+' || inner[i] == '-') && i + 2 < inner.len && inner[i + 1] == '.' && wmIsDigit(inner[i + 2]));
        if (can_num) {
            if (p := wmParseNumWithUnitAt(inner, i)) {
                if (std.mem.eql(u8, p.unit, "%")) {
                    const v_s = std.fmt.allocPrint(alloc, "{d}", .{p.num * pct_val}) catch return null;
                    out.appendSlice(alloc, v_s) catch return null;
                    i = p.end;
                    continue;
                } else if (wmEqlIgnoreCase(p.unit, "em")) {
                    const v_s = std.fmt.allocPrint(alloc, "{d}", .{p.num * font_size * px_val}) catch return null;
                    out.appendSlice(alloc, v_s) catch return null;
                    i = p.end;
                    continue;
                } else if (wmEqlIgnoreCase(p.unit, "px")) {
                    const v_s = std.fmt.allocPrint(alloc, "{d}", .{p.num * px_val}) catch return null;
                    out.appendSlice(alloc, v_s) catch return null;
                    i = p.end;
                    continue;
                }
            }
        }
        out.append(alloc, inner[i]) catch return null;
        i += 1;
    }
    return wmEvalSafeArith(out.items);
}

fn wmResolveMathArgsKeepingPct(wctx: WmCtx, val: []const u8, font_size: f64): []const u8 {
    const s = wmTrim(val);
    if (s.len < 6 || s[s.len - 1] != ')') return val;
    if (std.mem.indexOfScalar(u8, s, '%') == null) return val;

    let fn_name: []const u8 = "";
    let prefix_len: usize = 0;
    if (wmStartsWithIgnoreCase(s, "min(")) {
        fn_name = "min";
        prefix_len = 4;
    } else if (wmStartsWithIgnoreCase(s, "max(")) {
        fn_name = "max";
        prefix_len = 4;
    } else if (wmStartsWithIgnoreCase(s, "clamp(")) {
        fn_name = "clamp";
        prefix_len = 6;
    } else {
        return val;
    }

    if (s.len <= prefix_len + 1) return val;
    const inner = s[prefix_len .. s.len - 1];

    let args: std.ArrayListUnmanaged([]const u8) = .empty;
    let depth: i32 = 0;
    let quote: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        const ch = inner[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < inner.len) {
                i += 1;
            } else if (ch == quote) {
                quote = 0;
            }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '(') {
            depth += 1;
        } else if (ch == ')') {
            if (depth > 0) depth -= 1 else return val;
        } else if (depth == 0 && ch == ',') {
            args.append(wctx.alloc, wmTrim(inner[start..i])) catch return val;
            start = i + 1;
        }
    }
    if (depth != 0 || quote != 0) return val;
    args.append(wctx.alloc, wmTrim(inner[start..])) catch return val;
    if (args.items.len == 0) return val;

    let out: std.ArrayListUnmanaged(u8) = .empty;
    out.appendSlice(wctx.alloc, fn_name) catch return val;
    out.append(wctx.alloc, '(') catch return val;

    let ai: usize = 0;
    while (ai < args.items.len) : (ai += 1) {
        if (ai > 0) out.appendSlice(wctx.alloc, ", ") catch return val;
        const arg = args.items[ai];
        let resolved = arg;
        if (std.mem.indexOfScalar(u8, arg, '%') == null) {
            if (px := wmEvalCssLengthExpr(wctx, arg, null, font_size, null)) {
                if (!std.math.isNan(px) && !std.math.isInf(px)) {
                    resolved = wmFormatCssPx(wctx, px);
                }
            }
        } else if (wmStartsWithIgnoreCase(arg, "min(") || wmStartsWithIgnoreCase(arg, "max(") || wmStartsWithIgnoreCase(arg, "clamp(")) {
            resolved = wmResolveMathArgsKeepingPct(wctx, arg, font_size);
        } else if ((arg.len > 6 && wmStartsWithIgnoreCase(arg, "calc(") && arg[arg.len - 1] == ')') || std.mem.indexOfAny(u8, arg, "+-*/") != null) {
            const is_calc = (arg.len > 6 && wmStartsWithIgnoreCase(arg, "calc(") && arg[arg.len - 1] == ')');
            const c_inn = if (is_calc) wmTrim(arg[5 .. arg.len - 1]) else arg;
            const px_c_opt = wmEvalLinearPctPx(wctx.alloc, c_inn, 0.0, 1.0, font_size);
            const pct_c_opt = wmEvalLinearPctPx(wctx.alloc, c_inn, 1.0, 0.0, font_size);
            if (px_c := px_c_opt) {
                if (pct_c := pct_c_opt) {
                    const p_r = wmFmtNum6(wctx.alloc, pct_c);
                    const x_r = @round(px_c * 1000000.0) / 1000000.0;
                    if (x_r == 0.0) {
                        resolved = std.fmt.allocPrint(wctx.alloc, "{s}%", .{p_r}) catch arg;
                    } else if (std.mem.eql(u8, p_r, "0")) {
                        resolved = wmFormatCssPx(wctx, x_r);
                    } else if (x_r < 0.0) {
                        if (is_calc) {
                            resolved = std.fmt.allocPrint(wctx.alloc, "calc({s}% - {s})", .{ p_r, wmFormatCssPx(wctx, -x_r) }) catch arg;
                        } else {
                            resolved = std.fmt.allocPrint(wctx.alloc, "{s}% - {s}", .{ p_r, wmFormatCssPx(wctx, -x_r) }) catch arg;
                        }
                    } else {
                        if (is_calc) {
                            resolved = std.fmt.allocPrint(wctx.alloc, "calc({s}% + {s})", .{ p_r, wmFormatCssPx(wctx, x_r) }) catch arg;
                        } else {
                            resolved = std.fmt.allocPrint(wctx.alloc, "{s}% + {s}", .{ p_r, wmFormatCssPx(wctx, x_r) }) catch arg;
                        }
                    }
                }
            }
        }
        out.appendSlice(wctx.alloc, resolved) catch return val;
    }

    out.append(wctx.alloc, ')') catch return val;
    return out.items;
}

fn wmEvalAngleTokenDeg(tok: []const u8): f64? {
    const tl = wmTrim(tok);
    if (p := wmParseNumWithUnitAt(tl, 0)) {
        if (p.end == tl.len && p.unit.len > 0) {
            if (wmEqlIgnoreCase(p.unit, "deg")) return p.num;
            if (wmEqlIgnoreCase(p.unit, "turn")) return p.num * 360.0;
            if (wmEqlIgnoreCase(p.unit, "grad")) return p.num * 0.9;
            if (wmEqlIgnoreCase(p.unit, "rad")) return p.num * 180.0 / std.math.pi;
        }
    }
    return null;
}

// =========================================================================
// 4. Property-Specific Logic Helpers (6399..7249)
// =========================================================================

fn wmIsCssWideKeyword(s: []const u8): bool {
    return std.mem.eql(u8, s, "initial") ||
        std.mem.eql(u8, s, "unset") ||
        std.mem.eql(u8, s, "revert") ||
        std.mem.eql(u8, s, "revert-layer");
}

fn wmEvalDrlMix(wctx: WmCtx, str: []const u8): ([3]f64)? {
    const s = wmToLowerAlloc(wctx.alloc, wmTrim(str));
    if (std.mem.eql(u8, s, "standard")) return .{ 1.0, 0.0, 0.0 };
    if (std.mem.eql(u8, s, "constrained")) return .{ 0.0, 1.0, 0.0 };
    if (std.mem.eql(u8, s, "no-limit")) return .{ 0.0, 0.0, 1.0 };
    if (!std.mem.startsWith(u8, s, "dynamic-range-limit-mix(") || !std.mem.endsWith(u8, s, ")")) return null;

    const inner = s[24 .. s.len - 1];
    let items: std.ArrayListUnmanaged([]const u8) = .empty;
    let cur: std.ArrayListUnmanaged(u8) = .empty;
    let d: i32 = 0;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        const ch = inner[i];
        if (ch == '(') d += 1 else if (ch == ')' && d > 0) d -= 1;
        if (ch == ',' && d == 0) {
            const t = wmTrim(cur.items);
            items.append(wctx.alloc, t) catch return null;
            cur = .empty;
        } else {
            cur.append(wctx.alloc, ch) catch return null;
        }
    }
    const tail_t = wmTrim(cur.items);
    if (tail_t.len > 0) items.append(wctx.alloc, tail_t) catch return null;
    if (items.items.len < 2) return null;

    let s_w: f64 = 0.0;
    let c_w: f64 = 0.0;
    let n_w: f64 = 0.0;
    let tot: f64 = 0.0;

    for (it of items.items) {
        const toks = wmSplitTopLevelWs(wctx.alloc, it);
        if (toks.len != 2) return null;
        const sub = wmEvalDrlMix(wctx, toks[0]) ?? return null;
        let w_opt: f64? = null;
        if (wmEndsWithIgnoreCase(toks[1], "%")) {
            const num_part = toks[1][0 .. toks[1].len - 1];
            if (wmIsPlainNumber(num_part)) {
                w_opt = std.fmt.parseFloat(f64, num_part) catch null;
            }
        } else if (wmHasMathFnPrefix(toks[1])) {
            if (lp := std.mem.indexOfScalar(u8, toks[1], '(')) {
                if (lp + 1 < toks[1].len) {
                    const raw_inn = toks[1][lp + 1 .. toks[1].len - 1];
                    const sig = wmEvalSignCalls(wctx, raw_inn, wctx.element);
                    const expr = wmStripPctChars(wctx.alloc, sig);
                    w_opt = wmEvalSafeArith(expr);
                }
            }
        }
        const w = w_opt ?? return null;
        if (std.math.isNan(w) || std.math.isInf(w) || w < 0.0 || w > 100.0) return null;
        s_w += sub[0] * w;
        c_w += sub[1] * w;
        n_w += sub[2] * w;
        tot += w;
    }
    if (tot > 0.0) return .{ s_w / tot, c_w / tot, n_w / tot };
    return null;
}

fn wmResolveParentFs(wctx: WmCtx, fallback_fs: f64): f64 {
    let out_fs = fallback_fs;
    const p_el = wmGetParentEl(wctx.ctx, wctx.element);
    defer JS_FreeValue(wctx.ctx, p_el);
    if (wmIsObj(p_el)) {
        const pm = wmCollectRawComputedMapReadonly(wctx, p_el, "");
        defer JS_FreeValue(wctx.ctx, pm);
        if (wmIsObj(pm)) {
            const pfs = wmTrim(wmMapGet(wctx, pm, "font-size"));
            const ppx = wmEvalCssLengthExpr(wctx, if (pfs.len > 0) pfs else "16px", 16.0, 16.0, null);
            if (v := ppx) {
                if (!std.math.isNan(v) && !std.math.isInf(v) && v > 0.0) out_fs = v;
            }
        }
    }
    return out_fs;
}

fn wmReplaceAnglesWithDeg(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        const can_num = wmIsDigit(s[i]) ||
            ((s[i] == '+' || s[i] == '-' || s[i] == '.') && i + 1 < s.len && wmIsDigit(s[i + 1])) ||
            ((s[i] == '+' || s[i] == '-') && i + 2 < s.len && s[i + 1] == '.' && wmIsDigit(s[i + 2]));
        if (can_num) {
            if (p := wmParseNumWithUnitAt(s, i)) {
                if (p.unit.len > 0) {
                    let deg_v: f64? = null;
                    if (wmEqlIgnoreCase(p.unit, "deg")) deg_v = p.num
                    else if (wmEqlIgnoreCase(p.unit, "turn")) deg_v = p.num * 360.0
                    else if (wmEqlIgnoreCase(p.unit, "grad")) deg_v = p.num * 0.9
                    else if (wmEqlIgnoreCase(p.unit, "rad")) deg_v = p.num * 180.0 / std.math.pi;
                    if (dv := deg_v) {
                        const d_s = std.fmt.allocPrint(alloc, "{d}", .{dv}) catch return s;
                        out.appendSlice(alloc, d_s) catch return s;
                        i = p.end;
                        continue;
                    }
                }
            }
        }
        out.append(alloc, s[i]) catch return s;
        i += 1;
    }
    return out.items;
}

fn wmReplaceInnerSignExpr(wctx: WmCtx, s: []const u8, fst_parent_fs: f64): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        if (wmStartsWithIgnoreCase(s[i..], "sign(") && (i == 0 || !wmIsIdentChar(s[i - 1]))) {
            let j = i + 5;
            let has_inner_paren = false;
            while (j < s.len && s[j] != ')') : (j += 1) {
                if (s[j] == '(') {
                    has_inner_paren = true;
                    break;
                }
            }
            if (!has_inner_paren && j < s.len && s[j] == ')') {
                const inn = s[i + 5 .. j];
                const v_opt = wmEvalCssLengthExpr(wctx, inn, 0.0, fst_parent_fs, null);
                const sg_s = if (v := v_opt) wmFmtNum6(wctx.alloc, wmMathSign(v)) else "0";
                out.appendSlice(wctx.alloc, sg_s) catch return s;
                i = j + 1;
                continue;
            }
        }
        out.append(wctx.alloc, s[i]) catch return s;
        i += 1;
    }
    return out.items;
}

fn wmEvalInitLetterTok(wctx: WmCtx, tk: []const u8, is_int: bool): []const u8 {
    if (wmHasMathFnPrefix(tk) || wmStartsWithIgnoreCase(tk, "sign(")) {
        let expr = tk;
        if (wmContainsIgnoreCase(expr, "sign(")) {
            expr = wmEvalSignCalls(wctx, expr, wctx.element);
        }
        if (lp := std.mem.indexOfScalar(u8, expr, '(')) {
            if (lp + 1 < expr.len) {
                const inner = wmTrim(expr[lp + 1 .. expr.len - 1]);
                if (v := wmEvalSafeArith(inner)) {
                    const cl = @max(1.0, if (is_int) @as(f64, @floatFromInt(wmJsRound(v))) else v);
                    return wmFmtNum6(wctx.alloc, cl);
                }
            }
        }
    }
    if (wmIsPlainNumber(tk)) {
        if (n := std.fmt.parseFloat(f64, tk) catch null) {
            if (!std.math.isNan(n) && !std.math.isInf(n)) {
                const cl = @max(1.0, if (is_int) @as(f64, @floatFromInt(wmJsRound(n))) else n);
                return wmFmtNum6(wctx.alloc, cl);
            }
        }
    }
    return tk;
}

fn wmEvalGridMathFns(wctx: WmCtx, s: []const u8, is_span: bool): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        let matched = false;
        const fns: [4][]const u8 = [ "calc(", "min(", "max(", "clamp(" ];
        for (f of fns) {
            if (wmStartsWithIgnoreCase(s[i..], f) && (i == 0 || !wmIsIdentChar(s[i - 1]))) {
                let j = i + f.len;
                let depth: i32 = 1;
                while (j < s.len && depth > 0) : (j += 1) {
                    if (s[j] == '(') depth += 1 else if (s[j] == ')') depth -= 1;
                }
                if (depth == 0) {
                    const expr = s[i..j];
                    let inner = wmTrim(expr[f.len .. expr.len - 1]);
                    if (wmHasSiblingCall(inner)) {
                        const sib_info = wmGetSiblingIndexCount(wctx, wctx.element);
                        inner = wmReplaceSiblingCalls(wctx.alloc, inner, sib_info.si, sib_info.sc);
                    }
                    if (v := wmEvalSafeArith(inner)) {
                        let iv = wmJsRound(v);
                        if (is_span && iv < 1) iv = 1;
                        const iv_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{iv}) catch expr;
                        out.appendSlice(wctx.alloc, iv_s) catch return s;
                        i = j;
                        matched = true;
                        break;
                    }
                }
            }
        }
        if (matched) continue;
        out.append(wctx.alloc, s[i]) catch return s;
        i += 1;
    }
    return out.items;
}

fn wmReplaceEmRemInCalc(alloc: std.mem.Allocator, s: []const u8, font_size: f64): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        const can_num = wmIsDigit(s[i]) ||
            ((s[i] == '+' || s[i] == '-' || s[i] == '.') && i + 1 < s.len && wmIsDigit(s[i + 1])) ||
            ((s[i] == '+' || s[i] == '-') && i + 2 < s.len && s[i + 1] == '.' && wmIsDigit(s[i + 2]));
        if (can_num) {
            if (p := wmParseNumWithUnitAt(s, i)) {
                if (wmEqlIgnoreCase(p.unit, "em") && (p.end == s.len || !wmIsIdentChar(s[p.end]))) {
                    const px_s = wmFmtNum6(alloc, p.num * font_size);
                    out.appendSlice(alloc, px_s) catch return s;
                    out.appendSlice(alloc, "px") catch return s;
                    i = p.end;
                    continue;
                } else if (wmEqlIgnoreCase(p.unit, "rem") && (p.end == s.len || !wmIsIdentChar(s[p.end]))) {
                    const px_s = wmFmtNum6(alloc, p.num * 16.0);
                    out.appendSlice(alloc, px_s) catch return s;
                    out.appendSlice(alloc, "px") catch return s;
                    i = p.end;
                    continue;
                }
            }
        }
        out.append(alloc, s[i]) catch return s;
        i += 1;
    }
    return out.items;
}

fn wmReplaceExForAhem(alloc: std.mem.Allocator, s: []const u8, font_size: f64): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        const can_num = wmIsDigit(s[i]) ||
            ((s[i] == '+' || s[i] == '-' || s[i] == '.') && i + 1 < s.len && wmIsDigit(s[i + 1]));
        if (can_num) {
            if (p := wmParseNumWithUnitAt(s, i)) {
                if (wmEqlIgnoreCase(p.unit, "ex") && (p.end == s.len || !wmIsIdentChar(s[p.end]))) {
                    const px_s = std.fmt.allocPrint(alloc, "{d}px", .{p.num * font_size * 0.8}) catch return s;
                    out.appendSlice(alloc, px_s) catch return s;
                    i = p.end;
                    continue;
                }
            }
        }
        out.append(alloc, s[i]) catch return s;
        i += 1;
    }
    return out.items;
}

fn wmReplacePctDiv100(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        const can_num = wmIsDigit(s[i]) ||
            ((s[i] == '+' || s[i] == '-' || s[i] == '.') && i + 1 < s.len && wmIsDigit(s[i + 1]));
        if (can_num) {
            if (p := wmParseNumWithUnitAt(s, i)) {
                if (std.mem.eql(u8, p.unit, "%")) {
                    const v_s = std.fmt.allocPrint(alloc, "{d}", .{p.num / 100.0}) catch return s;
                    out.appendSlice(alloc, v_s) catch return s;
                    i = p.end;
                    continue;
                }
            }
        }
        out.append(alloc, s[i]) catch return s;
        i += 1;
    }
    return out.items;
}

fn wmHasAhemWord(s: []const u8): bool {
    let i: usize = 0;
    while (i + 4 <= s.len) : (i += 1) {
        if (wmEqlIgnoreCase(s[i .. i + 4], "ahem")) {
            const left_ok = i == 0 || !wmIsIdentChar(s[i - 1]);
            const right_ok = i + 4 == s.len || !wmIsIdentChar(s[i + 4]);
            if (left_ok && right_ok) return true;
        }
    }
    return false;
}

fn wmNormOpAxis(wctx: WmCtx, font_size: f64, edge: []const u8, off: ([]const u8)?): []const u8 {
    const el = wmToLowerAlloc(wctx.alloc, edge);
    if (off == null) {
        if (std.mem.eql(u8, el, "left") || std.mem.eql(u8, el, "top")) return "0%";
        if (std.mem.eql(u8, el, "center")) return "50%";
        if (std.mem.eql(u8, el, "right") || std.mem.eql(u8, el, "bottom")) return "100%";
        if (std.mem.endsWith(u8, el, "%")) return el;
        if (wmHasMathFnPrefix(el) && std.mem.indexOfScalar(u8, el, '%') != null) {
            const p0_opt = wmEvalCssLengthExpr(wctx, el, 0.0, font_size, null);
            const p100_opt = wmEvalCssLengthExpr(wctx, el, 100.0, font_size, null);
            if (p0 := p0_opt) {
                if (p100 := p100_opt) {
                    if (!std.math.isNan(p0) && !std.math.isInf(p0) && !std.math.isNan(p100) && !std.math.isInf(p100)) {
                        const pct_c = p100 - p0;
                        if (@abs(pct_c) < 1.0e-6) return wmFormatCssPx(wctx, p0);
                        const pct_s = std.fmt.allocPrint(wctx.alloc, "{s}%", .{wmFmtNum6(wctx.alloc, pct_c)}) catch "0%";
                        if (@abs(p0) < 1.0e-6) return pct_s;
                        if (p0 < 0.0) {
                            return std.fmt.allocPrint(wctx.alloc, "calc({s} - {s})", .{ pct_s, wmFormatCssPx(wctx, -p0) }) catch pct_s;
                        }
                        return std.fmt.allocPrint(wctx.alloc, "calc({s} + {s})", .{ pct_s, wmFormatCssPx(wctx, p0) }) catch pct_s;
                    }
                }
            }
        }
        if (px := wmEvalCssLengthExpr(wctx, el, null, font_size, null)) {
            return wmFormatCssPx(wctx, px);
        }
        return el;
    }
    const ol = wmToLowerAlloc(wctx.alloc, off.?);
    if (std.mem.endsWith(u8, ol, "%")) {
        const num_part = ol[0 .. ol.len - 1];
        if (n := std.fmt.parseFloat(f64, num_part) catch null) {
            if (std.mem.eql(u8, el, "right") || std.mem.eql(u8, el, "bottom")) {
                return std.fmt.allocPrint(wctx.alloc, "{s}%", .{wmFmtNum6(wctx.alloc, 100.0 - n)}) catch ol;
            }
        }
        return ol;
    }
    if (px := wmEvalCssLengthExpr(wctx, ol, null, font_size, null)) {
        if (std.mem.eql(u8, el, "right") || std.mem.eql(u8, el, "bottom")) {
            if (px == 0.0) return "100%";
            return std.fmt.allocPrint(wctx.alloc, "calc(100% - {s})", .{wmFormatCssPx(wctx, px)}) catch ol;
        }
        return wmFormatCssPx(wctx, px);
    }
    return ol;
}

fn wmResolveLogicalPosEdge(wctx: WmCtx, tok: []const u8): []const u8 {
    const t = wmToLowerAlloc(wctx.alloc, tok);
    const is_xs = std.mem.eql(u8, t, "x-start");
    const is_xe = std.mem.eql(u8, t, "x-end");
    const is_ys = std.mem.eql(u8, t, "y-start");
    const is_ye = std.mem.eql(u8, t, "y-end");
    if (!is_xs && !is_xe && !is_ys && !is_ye) return t;

    const wm_raw = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "writing-mode")));
    const dir_raw = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "direction")));
    const is_rtl = std.mem.eql(u8, dir_raw, "rtl");
    const is_vrl = std.mem.eql(u8, wm_raw, "vertical-rl") || std.mem.eql(u8, wm_raw, "sideways-rl");
    const is_vlr = std.mem.eql(u8, wm_raw, "vertical-lr");
    const is_slr = std.mem.eql(u8, wm_raw, "sideways-lr");

    if (is_xs || is_xe) {
        let start_is_right = false;
        if (is_vrl) {
            start_is_right = true;
        } else if (is_vlr || is_slr) {
            start_is_right = false;
        } else {
            start_is_right = is_rtl;
        }
        let use_right = start_is_right;
        if (is_xe) use_right = !start_is_right;
        if (use_right) return "right";
        return "left";
    }

    let start_is_bottom = false;
    if (is_slr) {
        start_is_bottom = !is_rtl;
    } else if (is_vrl || is_vlr) {
        start_is_bottom = is_rtl;
    } else {
        start_is_bottom = false;
    }
    let use_bottom = start_is_bottom;
    if (is_ye) use_bottom = !start_is_bottom;
    if (use_bottom) return "bottom";
    return "top";
}

fn wmResolvePosComputed(wctx: WmCtx, font_size: f64, raw_pos: []const u8): []const u8 {
    const op_toks = wmSplitCssTokens(wctx, raw_pos);
    let ox: []const u8 = "50%";
    let oy: []const u8 = "50%";
    if (op_toks.len == 1) {
        const t0 = wmResolveLogicalPosEdge(wctx, op_toks[0]);
        if (std.mem.eql(u8, t0, "top") || std.mem.eql(u8, t0, "bottom")) {
            ox = "50%";
            oy = wmNormOpAxis(wctx, font_size, t0, null);
        } else {
            ox = wmNormOpAxis(wctx, font_size, t0, null);
            oy = "50%";
        }
    } else if (op_toks.len == 2) {
        const a = wmResolveLogicalPosEdge(wctx, op_toks[0]);
        const b = wmResolveLogicalPosEdge(wctx, op_toks[1]);
        if (std.mem.eql(u8, a, "top") || std.mem.eql(u8, a, "bottom") ||
            (std.mem.eql(u8, a, "center") && (std.mem.eql(u8, b, "left") || std.mem.eql(u8, b, "right"))))
        {
            oy = wmNormOpAxis(wctx, font_size, a, null);
            ox = wmNormOpAxis(wctx, font_size, b, null);
        } else {
            ox = wmNormOpAxis(wctx, font_size, a, null);
            oy = wmNormOpAxis(wctx, font_size, b, null);
        }
    } else if (op_toks.len == 4) {
        const e0 = wmResolveLogicalPosEdge(wctx, op_toks[0]);
        const e2 = wmResolveLogicalPosEdge(wctx, op_toks[2]);
        if (std.mem.eql(u8, e0, "left") || std.mem.eql(u8, e0, "right")) {
            ox = wmNormOpAxis(wctx, font_size, e0, op_toks[1]);
            oy = wmNormOpAxis(wctx, font_size, e2, op_toks[3]);
        } else {
            oy = wmNormOpAxis(wctx, font_size, e0, op_toks[1]);
            ox = wmNormOpAxis(wctx, font_size, e2, op_toks[3]);
        }
    }
    return std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ ox, oy }) catch "50% 50%";
}

// =========================================================================
// 5. Main Mid Logic (lines 6399..7249)
// =========================================================================

fn wmLoadState(wctx: WmCtx): WmState {
    let st = WmState{
        font_size: 16.0,
        is_dark_color_scheme: false,
        pos: "static",
        fl: "none",
        tag: "",
        disp: "block",
        is_non_replaced_inline: false,
        is_inside_replaced_content: false,
        cb_el: jsNull(),
        has_cb_w: false,
        cb_w: 0.0,
    };
    if (!wmIsObj(wctx.state_obj)) return st;

    const fs_v = wmGetPropStr(wctx.ctx, wctx.state_obj, "fontSize");
    defer JS_FreeValue(wctx.ctx, fs_v);
    if (fv := wmJsToF64Opt(wctx.ctx, fs_v)) {
        if (fv >= 0.0 && !std.math.isNan(fv) && !std.math.isInf(fv)) st.font_size = fv;
    }

    st.is_dark_color_scheme = wmGetBoolProp(wctx.ctx, wctx.state_obj, "isDarkColorScheme", false);
    const pos_s = wmGetStrProp(wctx, wctx.state_obj, "pos");
    if (pos_s.len > 0) st.pos = pos_s;
    const fl_s = wmGetStrProp(wctx, wctx.state_obj, "fl");
    if (fl_s.len > 0) st.fl = fl_s;
    st.tag = wmGetStrProp(wctx, wctx.state_obj, "tag");
    const disp_s = wmGetStrProp(wctx, wctx.state_obj, "disp");
    if (disp_s.len > 0) st.disp = disp_s;
    st.is_non_replaced_inline = wmGetBoolProp(wctx.ctx, wctx.state_obj, "isNonReplacedInline", false);
    st.is_inside_replaced_content = wmGetBoolProp(wctx.ctx, wctx.state_obj, "isInsideReplacedContent", false);
    st.cb_el = wmGetPropStr(wctx.ctx, wctx.state_obj, "cbEl");

    const cbw_v = wmGetPropStr(wctx.ctx, wctx.state_obj, "cbW");
    defer JS_FreeValue(wctx.ctx, cbw_v);
    if (cw := wmJsToF64Opt(wctx.ctx, cbw_v)) {
        st.has_cb_w = true;
        st.cb_w = cw;
    }
    return st;
}

fn wmIsBoundedPermissionTag(wctx: WmCtx, st_tag: []const u8): bool {
    if (wctx.normalized_pseudo.len > 0) return false;
    let tag = st_tag;
    if (tag.len == 0 && wmIsObj(wctx.element)) {
        tag = wmGetStrProp(wctx, wctx.element, "tagName");
    }
    if (tag.len == 0) return false;
    return wmEqlIgnoreCase(tag, "permission") ||
        wmEqlIgnoreCase(tag, "usermedia") ||
        wmEqlIgnoreCase(tag, "geolocation") ||
        wmEqlIgnoreCase(tag, "install");
}

fn wmHasInsetToken(s: []const u8): bool {
    let i: usize = 0;
    let depth: i32 = 0;
    while (i < s.len) {
        const c = s[i];
        if (c == '(') {
            depth += 1;
            i += 1;
            continue;
        }
        if (c == ')') {
            if (depth > 0) depth -= 1;
            i += 1;
            continue;
        }
        if (depth == 0 && !wmIsWs(c) && c != ',') {
            const start = i;
            while (i < s.len && !wmIsWs(s[i]) && s[i] != ',' && s[i] != '(' && s[i] != ')') : (i += 1) {}
            if (wmEqlIgnoreCase(s[start..i], "inset")) return true;
        } else {
            i += 1;
        }
    }
    return false;
}

fn wmClampPermissionElementUsedValues(wctx: WmCtx, st_tag: []const u8, font_size: f64) {
    if (!wmIsBoundedPermissionTag(wctx, st_tag)) return;

    const fw_cur = wmTrim(wmMapGet(wctx, wctx.computed_map, "font-weight"));
    if (fw_cur.len > 0 && wmIsPlainNumber(fw_cur)) {
        if (fw_val := std.fmt.parseFloat(f64, fw_cur) catch null) {
            if (fw_val < 200.0) {
                wmMapSet(wctx.ctx, wctx.computed_map, "font-weight", "200");
            }
        }
    }

    const fst_cur = wmTrim(wmMapGet(wctx, wctx.computed_map, "font-style"));
    if (fst_cur.len > 0 && !wmEqlIgnoreCase(fst_cur, "normal") && !wmEqlIgnoreCase(fst_cur, "italic")) {
        wmMapSet(wctx.ctx, wctx.computed_map, "font-style", "normal");
    }

    const ws_cur = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "word-spacing")));
    if (ws_cur.len > 0 && !std.mem.eql(u8, ws_cur, "normal")) {
        if (ws_px := wmEvalCssLengthExpr(wctx, ws_cur, 0.0, font_size, null)) {
            const max_ws: f64 = 0.5 * font_size;
            let clamped_ws: f64 = ws_px;
            if (clamped_ws < 0.0) clamped_ws = 0.0;
            if (clamped_ws > max_ws) clamped_ws = max_ws;
            if (clamped_ws != ws_px) {
                wmMapSet(wctx.ctx, wctx.computed_map, "word-spacing", wmFormatCssPx(wctx, clamped_ws));
            }
        }
    }

    const ls_cur = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "letter-spacing")));
    if (ls_cur.len > 0 && !std.mem.eql(u8, ls_cur, "normal")) {
        if (ls_px := wmEvalCssLengthExpr(wctx, ls_cur, 0.0, font_size, null)) {
            const min_ls: f64 = -0.05 * font_size;
            const max_ls: f64 = 0.2 * font_size;
            let clamped_ls: f64 = ls_px;
            if (clamped_ls < min_ls) clamped_ls = min_ls;
            if (clamped_ls > max_ls) clamped_ls = max_ls;
            if (clamped_ls != ls_px) {
                if (clamped_ls == 0.0) {
                    wmMapSet(wctx.ctx, wctx.computed_map, "letter-spacing", "normal");
                } else {
                    wmMapSet(wctx.ctx, wctx.computed_map, "letter-spacing", wmFormatCssPx(wctx, clamped_ls));
                }
            }
        }
    }

    const bs_cur = wmTrim(wmMapGet(wctx, wctx.computed_map, "box-shadow"));
    if (bs_cur.len > 0 && !wmEqlIgnoreCase(bs_cur, "none") && wmHasInsetToken(bs_cur)) {
        wmMapSet(wctx.ctx, wctx.computed_map, "box-shadow", "none");
    }

    wmMapSet(wctx.ctx, wctx.computed_map, "border-image-source", "none");
    wmMapSet(wctx.ctx, wctx.computed_map, "border-image", "none");
    wmMapSet(wctx.ctx, wctx.computed_map, "background-image", "none");
    wmMapSet(wctx.ctx, wctx.computed_map, "clip-path", "none");
    wmMapSet(wctx.ctx, wctx.computed_map, "filter", "none");
    wmMapSet(wctx.ctx, wctx.computed_map, "mask", "none");
    wmMapSet(wctx.ctx, wctx.computed_map, "mask-image", "none");
    wmMapSet(wctx.ctx, wctx.computed_map, "transform", "none");
    wmMapSet(wctx.ctx, wctx.computed_map, "cursor", "pointer");
    wmMapSet(wctx.ctx, wctx.computed_map, "content-visibility", "visible");
    wmMapSet(wctx.ctx, wctx.computed_map, "contain", "none");
    wmMapSet(wctx.ctx, wctx.computed_map, "corner-shape", "superellipse(1)");
    wmMapSet(wctx.ctx, wctx.computed_map, "corner-top-left-shape", "superellipse(1)");
    wmMapSet(wctx.ctx, wctx.computed_map, "corner-top-right-shape", "superellipse(1)");
    wmMapSet(wctx.ctx, wctx.computed_map, "corner-bottom-right-shape", "superellipse(1)");
    wmMapSet(wctx.ctx, wctx.computed_map, "corner-bottom-left-shape", "superellipse(1)");
    const w_cur = wmTrim(wmMapGet(wctx, wctx.computed_map, "width"));
    if (w_cur.len > 0 && !wmEqlIgnoreCase(w_cur, "auto")) {
        wmMapSet(wctx.ctx, wctx.computed_map, "padding-left", "0px");
    }
}

fn wmApplySiblingFunctions(wctx: WmCtx) {
    if (!wmIsObj(wctx.element) || wmGetIntProp(wctx.ctx, wctx.element, "nodeType", 0) != 1) return;
    const vals_fn = wmGetPropStr(wctx.ctx, wctx.computed_map, "values");
    defer JS_FreeValue(wctx.ctx, vals_fn);
    let has_sib_fn = false;
    if (JS_IsFunction(wctx.ctx, vals_fn)) {
        const it = JS_Call(wctx.ctx, vals_fn, wctx.computed_map, 0, unsafe { @ptrCast(&wctx.element) });
        if (!jsIsException(it)) {
            defer JS_FreeValue(wctx.ctx, it);
            const next_fn = wmGetPropStr(wctx.ctx, it, "next");
            defer JS_FreeValue(wctx.ctx, next_fn);
            if (JS_IsFunction(wctx.ctx, next_fn)) {
                while (true) {
                    const step = JS_Call(wctx.ctx, next_fn, it, 0, unsafe { @ptrCast(&wctx.element) });
                    if (jsIsException(step)) {
                        wmClearEx(wctx.ctx);
                        break;
                    }
                    defer JS_FreeValue(wctx.ctx, step);
                    const done_v = wmGetPropStr(wctx.ctx, step, "done");
                    const is_done = JS_ToBool(wctx.ctx, done_v) > 0;
                    JS_FreeValue(wctx.ctx, done_v);
                    if (is_done) break;
                    const val_v = wmGetPropStr(wctx.ctx, step, "value");
                    defer JS_FreeValue(wctx.ctx, val_v);
                    if (val_v.tag == JS_TAG_STRING) {
                        const s = wmJsToStr(wctx, val_v);
                        if (wmHasSiblingCall(s)) {
                            has_sib_fn = true;
                            break;
                        }
                    }
                }
            }
        } else {
            wmClearEx(wctx.ctx);
        }
    }
    if (!has_sib_fn) return;

    const sib_info = wmGetSiblingIndexCount(wctx, wctx.element);
    const ent_fn = wmGetPropStr(wctx.ctx, wctx.computed_map, "entries");
    defer JS_FreeValue(wctx.ctx, ent_fn);
    if (!JS_IsFunction(wctx.ctx, ent_fn)) return;
    const it = JS_Call(wctx.ctx, ent_fn, wctx.computed_map, 0, unsafe { @ptrCast(&wctx.element) });
    if (jsIsException(it)) {
        wmClearEx(wctx.ctx);
        return;
    }
    defer JS_FreeValue(wctx.ctx, it);
    const next_fn = wmGetPropStr(wctx.ctx, it, "next");
    defer JS_FreeValue(wctx.ctx, next_fn);
    if (!JS_IsFunction(wctx.ctx, next_fn)) return;

    let updates_k: std.ArrayListUnmanaged([]const u8) = .empty;
    let updates_v: std.ArrayListUnmanaged([]const u8) = .empty;
    while (true) {
        const step = JS_Call(wctx.ctx, next_fn, it, 0, unsafe { @ptrCast(&wctx.element) });
        if (jsIsException(step)) {
            wmClearEx(wctx.ctx);
            break;
        }
        defer JS_FreeValue(wctx.ctx, step);
        const done_v = wmGetPropStr(wctx.ctx, step, "done");
        const is_done = JS_ToBool(wctx.ctx, done_v) > 0;
        JS_FreeValue(wctx.ctx, done_v);
        if (is_done) break;
        const pair = wmGetPropStr(wctx.ctx, step, "value");
        defer JS_FreeValue(wctx.ctx, pair);
        if (!wmIsObj(pair)) continue;
        const j_k = JS_GetPropertyUint32(wctx.ctx, pair, 0);
        const j_v = JS_GetPropertyUint32(wctx.ctx, pair, 1);
        defer JS_FreeValue(wctx.ctx, j_k);
        defer JS_FreeValue(wctx.ctx, j_v);
        if (j_v.tag == JS_TAG_STRING) {
            const raw_v = wmJsToStr(wctx, j_v);
            if (wmHasSiblingCall(raw_v)) {
                const key = wmJsToStr(wctx, j_k);
                const nv = wmReplaceSiblingCalls(wctx.alloc, raw_v, sib_info.si, sib_info.sc);
                updates_k.append(wctx.alloc, key) catch break;
                updates_v.append(wctx.alloc, nv) catch break;
            }
        }
    }
    let ui: usize = 0;
    while (ui < updates_k.items.len) : (ui += 1) {
        wmMapSet(wctx.ctx, wctx.computed_map, updates_k.items[ui], updates_v.items[ui]);
    }
}

fn wmApplyUsedValuesMid(wctx: WmCtx) {
    wmApplySiblingFunctions(wctx);
    let st = wmLoadState(wctx);
    defer JS_FreeValue(wctx.ctx, st.cb_el);
    const font_size = st.font_size;

    // 1. math-depth (6399..6418)
    if (wmMapHas(wctx.ctx, wctx.computed_map, "math-depth")) {
        const md_got = wmTrim(wmMapGet(wctx, wctx.computed_map, "math-depth"));
        const md_raw = wmToLowerAlloc(wctx.alloc, if (md_got.len > 0) md_got else "0");
        let p_depth: i32 = 0;
        const p_el = wmGetParentEl(wctx.ctx, wctx.element);
        defer JS_FreeValue(wctx.ctx, p_el);
        if (wmIsObj(p_el)) {
            const pd_str = wmTrim(wmGetComputedStyleProp(wctx, p_el, "math-depth"));
            const pd_use = if (pd_str.len > 0) pd_str else "0";
            if (pd_val := std.fmt.parseInt(i32, pd_use, 10) catch null) {
                p_depth = pd_val;
            }
        }
        if (std.mem.eql(u8, md_raw, "auto-add")) {
            let is_compact = false;
            if (wmIsObj(p_el)) {
                const ms_raw = wmTrim(wmGetComputedStyleProp(wctx, p_el, "math-style"));
                if (ms_raw.len > 0 && wmEqlIgnoreCase(ms_raw, "compact")) is_compact = true;
            }
            const delta: i32 = if (is_compact) 1 else 0;
            const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{p_depth + delta}) catch "0";
            wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
        } else if (std.mem.startsWith(u8, md_raw, "add(") && std.mem.endsWith(u8, md_raw, ")")) {
            const inner = wmTrim(md_raw[4 .. md_raw.len - 1]);
            if (wmIsPlainInt(inner)) {
                const add_v = std.fmt.parseInt(i32, inner, 10) catch 0;
                const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{p_depth + add_v}) catch "0";
                wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
            } else if (std.mem.startsWith(u8, inner, "calc(") && std.mem.endsWith(u8, inner, ")")) {
                if (cv := wmEvalSafeArith(wmTrim(inner[5 .. inner.len - 1]))) {
                    const add_v = @as(i32, @intFromFloat(std.math.floor(cv + 0.5)));
                    const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{p_depth + add_v}) catch "0";
                    wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
                } else {
                    const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{p_depth}) catch "0";
                    wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
                }
            } else if (fv := std.fmt.parseFloat(f64, inner) catch null) {
                if (std.math.isFinite(fv)) {
                    const add_v = @as(i32, @intFromFloat(@round(fv)));
                    const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{p_depth + add_v}) catch "0";
                    wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
                } else {
                    const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{p_depth}) catch "0";
                    wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
                }
            } else {
                const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{p_depth}) catch "0";
                wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
            }
        } else if (std.mem.startsWith(u8, md_raw, "calc(") && std.mem.endsWith(u8, md_raw, ")")) {
            if (cv := wmEvalSafeArith(wmTrim(md_raw[5 .. md_raw.len - 1]))) {
                const iv = @as(i32, @intFromFloat(std.math.floor(cv + 0.5)));
                const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{iv}) catch "0";
                wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
            } else {
                const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{p_depth}) catch "0";
                wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
            }
        } else if (wmIsPlainInt(md_raw)) {
            if (iv := std.fmt.parseInt(i32, md_raw, 10) catch null) {
                const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{iv}) catch "0";
                wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
            } else {
                const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{p_depth}) catch "0";
                wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
            }
        } else {
            const out_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{p_depth}) catch "0";
            wmMapSet(wctx.ctx, wctx.computed_map, "math-depth", out_s);
        }
    }

    // 2. dynamic-range-limit (6419..6472)
    if (wmMapHas(wctx.ctx, wctx.computed_map, "dynamic-range-limit")) {
        const drl_raw = wmTrim(wmMapGet(wctx, wctx.computed_map, "dynamic-range-limit"));
        if (w := wmEvalDrlMix(wctx, drl_raw)) {
            if (w[0] >= 1.0 - 1.0e-6) {
                wmMapSet(wctx.ctx, wctx.computed_map, "dynamic-range-limit", "standard");
            } else if (w[1] >= 1.0 - 1.0e-6) {
                wmMapSet(wctx.ctx, wctx.computed_map, "dynamic-range-limit", "constrained");
            } else if (w[2] >= 1.0 - 1.0e-6) {
                wmMapSet(wctx.ctx, wctx.computed_map, "dynamic-range-limit", "no-limit");
            } else {
                let parts: std.ArrayListUnmanaged([]const u8) = .empty;
                let names: std.ArrayListUnmanaged([]const u8) = .empty;
                if (w[0] > 1.0e-6) {
                    const p_s = std.fmt.allocPrint(wctx.alloc, "standard {s}%", .{wmFmtNum6(wctx.alloc, w[0] * 100.0)}) catch "";
                    parts.append(wctx.alloc, p_s) catch {};
                    names.append(wctx.alloc, "standard") catch {};
                }
                if (w[1] > 1.0e-6) {
                    const p_s = std.fmt.allocPrint(wctx.alloc, "constrained {s}%", .{wmFmtNum6(wctx.alloc, w[1] * 100.0)}) catch "";
                    parts.append(wctx.alloc, p_s) catch {};
                    names.append(wctx.alloc, "constrained") catch {};
                }
                if (w[2] > 1.0e-6) {
                    const p_s = std.fmt.allocPrint(wctx.alloc, "no-limit {s}%", .{wmFmtNum6(wctx.alloc, w[2] * 100.0)}) catch "";
                    parts.append(wctx.alloc, p_s) catch {};
                    names.append(wctx.alloc, "no-limit") catch {};
                }
                if (parts.items.len == 1) {
                    wmMapSet(wctx.ctx, wctx.computed_map, "dynamic-range-limit", names.items[0]);
                } else {
                    const joined = wmJoin(wctx.alloc, parts.items, ", ");
                    const out_s = std.fmt.allocPrint(wctx.alloc, "dynamic-range-limit-mix({s})", .{joined}) catch "";
                    wmMapSet(wctx.ctx, wctx.computed_map, "dynamic-range-limit", out_s);
                }
            }
        }
    }

    // 3. text-size-adjust (6473..6487)
    if (wmMapHas(wctx.ctx, wctx.computed_map, "text-size-adjust")) {
        const tsa = wmTrim(wmMapGet(wctx, wctx.computed_map, "text-size-adjust"));
        if (wmEqlIgnoreCase(tsa, "none")) {
            wmMapSet(wctx.ctx, wctx.computed_map, "text-size-adjust", "100%");
        } else if (wmHasMathFnPrefix(tsa) && std.mem.indexOfScalar(u8, tsa, '%') != null) {
            if (lp := std.mem.indexOfScalar(u8, tsa, '(')) {
                if (lp + 1 < tsa.len) {
                    const sig = wmEvalSignCalls(wctx, tsa[lp + 1 .. tsa.len - 1], wctx.element);
                    const inner = wmStripPctChars(wctx.alloc, sig);
                    if (nv := wmEvalSafeArith(inner)) {
                        const out_s = std.fmt.allocPrint(wctx.alloc, "{s}%", .{wmFmtNum6(wctx.alloc, @max(0.0, nv))}) catch "100%";
                        wmMapSet(wctx.ctx, wctx.computed_map, "text-size-adjust", out_s);
                    }
                }
            }
        }
    }

    // 4. line-height (6488..6505)
    const lh_raw = wmTrim(wmMapGet(wctx, wctx.computed_map, "line-height"));
    if (lh_raw.len > 0 && !wmEqlIgnoreCase(lh_raw, "normal")) {
        const lh_expr = if (wmContainsIgnoreCase(lh_raw, "sign(") || wmContainsIgnoreCase(lh_raw, "progress(")) wmEvalSignCalls(wctx, lh_raw, wctx.element) else lh_raw;
        if (wmIsPlainNumber(lh_expr)) {
            if (lh_num := std.fmt.parseFloat(f64, lh_expr) catch null) {
                if (!std.math.isNan(lh_num) && !std.math.isInf(lh_num)) {
                    wmMapSet(wctx.ctx, wctx.computed_map, "line-height", wmFormatCssPx(wctx, @max(0.0, lh_num * font_size)));
                }
            }
        } else if (wmHasLengthMathFnPrefix(lh_expr) && (!wmContainsUnitToken(lh_expr) || wmLineHeightExprIsNumber(lh_expr))) {
            if (lh_num := wmEvalCssLengthExpr(wctx, lh_expr, font_size, font_size, null)) {
                if (!std.math.isNan(lh_num) && !std.math.isInf(lh_num)) {
                    wmMapSet(wctx.ctx, wctx.computed_map, "line-height", wmFormatCssPx(wctx, @max(0.0, lh_num * font_size)));
                }
            }
        } else {
            let lh_eval_fs = font_size;
            let lh_eval_lh: f64? = null;
            if (wmContainsIgnoreCase(lh_expr, "lh")) {
                const lh_od = wmGetPropStr(wctx.ctx, wctx.element, "ownerDocument");
                defer JS_FreeValue(wctx.ctx, lh_od);
                const lh_de = if (wmIsObj(lh_od)) wmGetPropStr(wctx.ctx, lh_od, "documentElement") else jsNull();
                defer JS_FreeValue(wctx.ctx, lh_de);
                if (wmIsObj(lh_de) && wmSameJs(wctx.element, lh_de)) {
                    lh_eval_fs = 16.0;
                    lh_eval_lh = 22.0;
                }
            }
            if (lh_px := wmEvalCssLengthExpr(wctx, lh_expr, font_size, lh_eval_fs, lh_eval_lh)) {
                if (!std.math.isNan(lh_px) && !std.math.isInf(lh_px)) {
                    wmMapSet(wctx.ctx, wctx.computed_map, "line-height", wmFormatCssPx(wctx, @max(0.0, lh_px)));
                }
            }
        }
    }

    // 5. font-weight (6506..6542)
    const fw_raw = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "font-weight")));
    if (fw_raw.len > 0) {
        if (std.mem.eql(u8, fw_raw, "normal")) {
            wmMapSet(wctx.ctx, wctx.computed_map, "font-weight", "400");
        } else if (std.mem.eql(u8, fw_raw, "bold")) {
            wmMapSet(wctx.ctx, wctx.computed_map, "font-weight", "700");
        } else if (std.mem.eql(u8, fw_raw, "bolder") || std.mem.eql(u8, fw_raw, "lighter")) {
            let inh: f64 = 400.0;
            const p = wmGetPropStr(wctx.ctx, wctx.element, "parentElement");
            defer JS_FreeValue(wctx.ctx, p);
            if (wmIsObj(p)) {
                const pcs = wmCollectRawComputedMapReadonly(wctx, p, "");
                defer JS_FreeValue(wctx.ctx, pcs);
                const pfw_got = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, pcs, "font-weight")));
                const pfw = if (pfw_got.len > 0) pfw_got else "400";
                if (std.mem.eql(u8, pfw, "bold")) {
                    inh = 700.0;
                } else if (!std.mem.eql(u8, pfw, "normal") && wmIsPlainNumber(pfw)) {
                    if (n := std.fmt.parseFloat(f64, pfw) catch null) {
                        inh = @min(1000.0, @max(1.0, n));
                    }
                }
            }
            let res_w: f64 = inh;
            if (std.mem.eql(u8, fw_raw, "bolder")) {
                if (inh < 350.0) res_w = 400.0
                else if (inh < 550.0) res_w = 700.0
                else if (inh < 900.0) res_w = 900.0;
            } else {
                if (inh >= 750.0) res_w = 700.0
                else if (inh >= 550.0) res_w = 400.0
                else if (inh >= 100.0) res_w = 100.0;
            }
            wmMapSet(wctx.ctx, wctx.computed_map, "font-weight", wmFmtNum6(wctx.alloc, res_w));
        } else if (wmHasFullMathFnPrefix(fw_raw)) {
            const fw_parent_fs = wmResolveParentFs(wctx, 16.0);
            const sig = wmEvalSignCalls(wctx, fw_raw, wctx.element);
            if (val := wmEvalCssLengthExpr(wctx, sig, 0.0, fw_parent_fs, null)) {
                wmMapSet(wctx.ctx, wctx.computed_map, "font-weight", wmFmtNum6(wctx.alloc, @min(1000.0, @max(1.0, val))));
            }
        }
    }

    // 6. font-style (6543..6582)
    const fst_raw = wmTrim(wmMapGet(wctx, wctx.computed_map, "font-style"));
    if (wmStartsWithIgnoreCase(fst_raw, "oblique") && fst_raw.len > 7 && wmIsWs(fst_raw[7])) {
        const ang_part = wmTrim(fst_raw[8..]);
        const fst_parent_fs = wmResolveParentFs(wctx, font_size);
        const tl = wmToLowerAlloc(wctx.alloc, ang_part);
        let deg_opt: f64? = wmEvalAngleTokenDeg(tl);
        if (deg_opt == null && std.mem.eql(u8, tl, "0")) {
            deg_opt = 0.0;
        }
        if (deg_opt == null && wmHasFullMathFnPrefix(tl)) {
            const sig = wmEvalSignCalls(wctx, tl, wctx.element);
            const no_ang = wmReplaceAnglesWithDeg(wctx.alloc, sig);
            const norm = wmReplaceInnerSignExpr(wctx, no_ang, fst_parent_fs);
            deg_opt = wmEvalCssLengthExpr(wctx, norm, 0.0, fst_parent_fs, null);
        }
        if (deg := deg_opt) {
            if (!std.math.isNan(deg) && !std.math.isInf(deg)) {
                const clamped = @max(-90.0, @min(90.0, deg));
                const r_str = wmFmtNum4(wctx.alloc, clamped);
                if (std.mem.eql(u8, r_str, "0")) {
                    wmMapSet(wctx.ctx, wctx.computed_map, "font-style", "normal");
                } else {
                    const out_s = std.fmt.allocPrint(wctx.alloc, "oblique {s}deg", .{r_str}) catch "normal";
                    wmMapSet(wctx.ctx, wctx.computed_map, "font-style", out_s);
                }
            }
        }
    }

    // 7. letter-spacing, word-spacing (6583..6631)
    const sp_props: [2][]const u8 = [ "letter-spacing", "word-spacing" ];
    for (sk of sp_props) {
        const sv = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, sk)));
        if (sv.len == 0) continue;
        if (std.mem.eql(u8, sk, "word-spacing") && std.mem.eql(u8, sv, "normal")) {
            wmMapSet(wctx.ctx, wctx.computed_map, sk, "0px");
            continue;
        }
        if (!std.mem.eql(u8, sv, "normal") && std.mem.indexOfScalar(u8, sv, '%') == null) {
            if (px := wmEvalCssLengthExpr(wctx, sv, 0.0, font_size, null)) {
                if (std.mem.eql(u8, sk, "letter-spacing") && px == 0.0) {
                    wmMapSet(wctx.ctx, wctx.computed_map, sk, "normal");
                } else {
                    wmMapSet(wctx.ctx, wctx.computed_map, sk, wmFormatCssPx(wctx, px));
                }
            }
        } else if (std.mem.startsWith(u8, sv, "calc(") && std.mem.indexOfScalar(u8, sv, '%') != null) {
            let bal: i32 = 0;
            for (c of sv) {
                if (c == '(') bal += 1 else if (c == ')') bal -= 1;
            }
            let sv_bal = sv;
            if (bal > 0) {
                let b_buf: std.ArrayListUnmanaged(u8) = .empty;
                b_buf.appendSlice(wctx.alloc, sv) catch {};
                let bi: i32 = 0;
                while (bi < bal) : (bi += 1) {
                    b_buf.append(wctx.alloc, ')') catch {};
                }
                sv_bal = b_buf.items;
            }
            if (sv_bal.len > 6) {
                const inner = wmTrim(sv_bal[5 .. sv_bal.len - 1]);
                const px_c_opt = wmEvalLinearPctPx(wctx.alloc, inner, 0.0, 1.0, font_size);
                const pct_c_opt = wmEvalLinearPctPx(wctx.alloc, inner, 1.0, 0.0, font_size);
                if (px_c := px_c_opt) {
                    if (pct_c := pct_c_opt) {
                        const p_r = wmFmtNum6(wctx.alloc, pct_c);
                        const x_rounded = @round(px_c * 1000000.0) / 1000000.0;
                        if (x_rounded == 0.0) {
                            const out_s = std.fmt.allocPrint(wctx.alloc, "{s}%", .{p_r}) catch "0%";
                            wmMapSet(wctx.ctx, wctx.computed_map, sk, out_s);
                        } else if (std.mem.eql(u8, p_r, "0")) {
                            if (std.mem.eql(u8, sk, "letter-spacing") && x_rounded == 0.0) {
                                wmMapSet(wctx.ctx, wctx.computed_map, sk, "normal");
                            } else {
                                wmMapSet(wctx.ctx, wctx.computed_map, sk, wmFormatCssPx(wctx, x_rounded));
                            }
                        } else {
                            const op_s = if (x_rounded < 0.0)
                                std.fmt.allocPrint(wctx.alloc, " - {s}", .{wmFormatCssPx(wctx, -x_rounded)}) catch ""
                            else
                                std.fmt.allocPrint(wctx.alloc, " + {s}", .{wmFormatCssPx(wctx, x_rounded)}) catch "";
                            const out_s = std.fmt.allocPrint(wctx.alloc, "calc({s}%{s})", .{ p_r, op_s }) catch "";
                            wmMapSet(wctx.ctx, wctx.computed_map, sk, out_s);
                        }
                    }
                }
            }
        } else if ((std.mem.startsWith(u8, sv, "min(") || std.mem.startsWith(u8, sv, "max(") || std.mem.startsWith(u8, sv, "clamp(")) &&
            std.mem.indexOfScalar(u8, sv, '%') != null)
        {
            const res = wmResolveMathArgsKeepingPct(wctx, sv, font_size);
            if (!std.mem.eql(u8, res, sv)) {
                wmMapSet(wctx.ctx, wctx.computed_map, sk, res);
            }
        }
    }

    wmClampPermissionElementUsedValues(wctx, st.tag, font_size);

    // 8. tab-size (6632..6677)
    const ts_inh = wmMapHas(wctx.ctx, wctx.computed_map, "__tabSizeInherited");
    if (ts_inh) {
        wmMapDelete(wctx.ctx, wctx.computed_map, "__tabSizeInherited");
    }
    const ts_raw = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "tab-size")));
    let ts_resolved_from_parent = false;
    if (ts_inh && ts_raw.len > 0 && !wmIsPlainNumber(ts_raw)) {
        const pe = wmGetPropStr(wctx.ctx, wctx.element, "parentElement");
        defer JS_FreeValue(wctx.ctx, pe);
        if (wmIsObj(pe)) {
            const p_ts = wmGetComputedStyleProp(wctx, pe, "tab-size");
            if (p_ts.len > 0) {
                wmMapSet(wctx.ctx, wctx.computed_map, "tab-size", p_ts);
                ts_resolved_from_parent = true;
            }
        }
    }
    if (!ts_resolved_from_parent && ts_raw.len > 0 && !wmIsPlainNumber(ts_raw)) {
        let ts_eval = ts_raw;
        if (std.mem.indexOf(u8, ts_raw, "sign(") != null && std.mem.startsWith(u8, ts_raw, "calc(") && ts_raw.len > 6) {
            const cw = wmResolveContainerW(wctx, wctx.element);
            const rep = wmEvalSignWithCw(wctx.alloc, ts_raw[5 .. ts_raw.len - 1], cw, font_size);
            ts_eval = std.fmt.allocPrint(wctx.alloc, "calc({s})", .{rep}) catch ts_raw;
        }
        if (wmContainsUnitToken(ts_eval)) {
            const ff = wmToLowerAlloc(wctx.alloc, wmMapGet(wctx, wctx.computed_map, "font-family"));
            const ts_adj = if (wmHasAhemWord(ff)) wmReplaceExForAhem(wctx.alloc, ts_eval, font_size) else ts_eval;
            if (px := wmEvalCssLengthExpr(wctx, ts_adj, 0.0, font_size, null)) {
                wmMapSet(wctx.ctx, wctx.computed_map, "tab-size", wmFormatCssPx(wctx, @max(0.0, px)));
            }
        } else if (std.mem.startsWith(u8, ts_eval, "calc(") && ts_eval.len > 6) {
            const inner = wmTrim(ts_eval[5 .. ts_eval.len - 1]);
            if (v := wmEvalSafeArith(inner)) {
                wmMapSet(wctx.ctx, wctx.computed_map, "tab-size", wmFmtNum6(wctx.alloc, @max(0.0, v)));
            }
        }
    }

    // 9. outline-offset, page, container-name, container-type (6678..6694)
    const oo_raw = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "outline-offset")));
    if (oo_raw.len > 0) {
        if (px := wmEvalCssLengthExpr(wctx, oo_raw, 0.0, font_size, null)) {
            wmMapSet(wctx.ctx, wctx.computed_map, "outline-offset", wmFormatCssPx(wctx, px));
        }
    }
    const page_raw = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "page")));
    if (std.mem.eql(u8, page_raw, "auto") || wmIsCssWideKeyword(page_raw)) {
        wmMapSet(wctx.ctx, wctx.computed_map, "page", "auto");
    }
    const cn_raw = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "container-name")));
    if (std.mem.eql(u8, cn_raw, "none") || wmIsCssWideKeyword(cn_raw)) {
        wmMapSet(wctx.ctx, wctx.computed_map, "container-name", "none");
    }
    const ct_raw = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "container-type")));
    if (std.mem.eql(u8, ct_raw, "normal") || wmIsCssWideKeyword(ct_raw)) {
        wmMapSet(wctx.ctx, wctx.computed_map, "container-type", "normal");
    }

    // 10. initial-letter (6695..6734)
    const il_raw = wmTrim(wmMapGet(wctx, wctx.computed_map, "initial-letter"));
    if (il_raw.len > 0) {
        const il_low = wmToLowerAlloc(wctx.alloc, il_raw);
        if (std.mem.eql(u8, il_low, "normal") || wmIsCssWideKeyword(il_low)) {
            wmMapSet(wctx.ctx, wctx.computed_map, "initial-letter", "normal");
        } else {
            const il_toks = wmSplitTopLevelWs(wctx.alloc, il_raw);
            if (il_toks.len == 1) {
                wmMapSet(wctx.ctx, wctx.computed_map, "initial-letter", wmEvalInitLetterTok(wctx, il_toks[0], false));
            } else if (il_toks.len == 2) {
                const l0 = wmToLowerAlloc(wctx.alloc, il_toks[0]);
                const l1 = wmToLowerAlloc(wctx.alloc, il_toks[1]);
                if (std.mem.eql(u8, l0, "drop") || std.mem.eql(u8, l0, "raise")) {
                    const out_s = std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ wmEvalInitLetterTok(wctx, il_toks[1], false), l0 }) catch "";
                    wmMapSet(wctx.ctx, wctx.computed_map, "initial-letter", out_s);
                } else if (std.mem.eql(u8, l1, "drop") || std.mem.eql(u8, l1, "raise")) {
                    const out_s = std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ wmEvalInitLetterTok(wctx, il_toks[0], false), l1 }) catch "";
                    wmMapSet(wctx.ctx, wctx.computed_map, "initial-letter", out_s);
                } else {
                    const out_s = std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ wmEvalInitLetterTok(wctx, il_toks[0], false), wmEvalInitLetterTok(wctx, il_toks[1], true) }) catch "";
                    wmMapSet(wctx.ctx, wctx.computed_map, "initial-letter", out_s);
                }
            }
        }
    }

    // 11. grid-row-start / end, grid-column-start / end (6735..6771)
    const grid_props: [4][]const u8 = [ "grid-row-start", "grid-row-end", "grid-column-start", "grid-column-end" ];
    for (gp of grid_props) {
        const g_raw = wmTrim(wmMapGet(wctx, wctx.computed_map, gp));
        const g_low = wmToLowerAlloc(wctx.alloc, g_raw);
        if (wmIsCssWideKeyword(g_low)) {
            wmMapSet(wctx.ctx, wctx.computed_map, gp, "auto");
        } else if (g_raw.len > 0) {
            let g_norm = wmNormalizeCssValue(wctx, gp, g_raw);
            if (wmContainsMathFnCall(g_norm)) {
                let is_span = false;
                if (idx := wmIndexOfIgnoreCase(g_norm, "span")) {
                    const l_ok = idx == 0 || !wmIsIdentChar(g_norm[idx - 1]);
                    const r_ok = idx + 4 == g_norm.len || !wmIsIdentChar(g_norm[idx + 4]);
                    if (l_ok && r_ok) is_span = true;
                }
                if (wmContainsIgnoreCase(g_norm, "sign(")) {
                    g_norm = wmEvalSignCalls(wctx, g_norm, wctx.element);
                }
                g_norm = wmEvalGridMathFns(wctx, g_norm, is_span);
            }
            const g_trim = wmTrim(g_norm);
            if (wmStartsWithIgnoreCase(g_trim, "span") && g_trim.len > 4 && wmIsWs(g_trim[4])) {
                const rest = wmTrim(g_trim[4..]);
                if (wmIsPlainInt(rest)) {
                    if (iv := std.fmt.parseInt(i32, rest, 10) catch null) {
                        if (iv < 1) g_norm = "span 1";
                    }
                }
            }
            wmMapSet(wctx.ctx, wctx.computed_map, gp, g_norm);
        }
    }

    // 12. overflow-clip-margin & scroll-marker-group (6772..6797)
    const ocm_raw = wmTrim(wmMapGet(wctx, wctx.computed_map, "overflow-clip-margin"));
    const smg_raw = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "scroll-marker-group")));
    if (std.mem.eql(u8, smg_raw, "before") || std.mem.eql(u8, smg_raw, "after")) {
        const out_s = std.fmt.allocPrint(wctx.alloc, "{s} links", .{smg_raw}) catch "";
        wmMapSet(wctx.ctx, wctx.computed_map, "scroll-marker-group", out_s);
    }
    if (ocm_raw.len > 0) {
        const toks = wmSplitCssTokens(wctx, ocm_raw);
        let box: ([]const u8)? = null;
        let len_tok: ([]const u8)? = null;
        for (t of toks) {
            const tl = wmToLowerAlloc(wctx.alloc, t);
            if (std.mem.eql(u8, tl, "content-box") || std.mem.eql(u8, tl, "padding-box") || std.mem.eql(u8, tl, "border-box")) {
                box = tl;
            } else {
                len_tok = t;
            }
        }
        let px: f64 = 0.0;
        if (lt := len_tok) {
            if (p := wmEvalCssLengthExpr(wctx, lt, 0.0, font_size, null)) px = p;
        }
        const px_str = std.fmt.allocPrint(wctx.alloc, "{s}px", .{wmFmtNum6(wctx.alloc, @max(0.0, px))}) catch "0px";
        let res = px_str;
        if (bx := box) {
            if (!std.mem.eql(u8, bx, "padding-box")) {
                res = if (std.mem.eql(u8, px_str, "0px")) bx else std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ bx, px_str }) catch px_str;
            }
        }
        wmMapSet(wctx.ctx, wctx.computed_map, "overflow-clip-margin", res);
    }

    // 13. overflow-inline / overflow-block / overflow-x / overflow-y (6798..6837)
    {
        const wm_got = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "writing-mode")));
        const wm_ov = if (wm_got.len > 0) wm_got else "horizontal-tb";
        const is_vert_ov = std.mem.startsWith(u8, wm_ov, "vertical") || std.mem.startsWith(u8, wm_ov, "sideways");
        const inline_phys = if (is_vert_ov) "overflow-y" else "overflow-x";
        const block_phys = if (is_vert_ov) "overflow-x" else "overflow-y";
        const ov_seq = wmGetPropStr(wctx.ctx, wctx.computed_map, "_ovSeq");
        defer JS_FreeValue(wctx.ctx, ov_seq);
        const imp_keys = wmGetPropStr(wctx.ctx, wctx.computed_map, "_importantKeys");
        defer JS_FreeValue(wctx.ctx, imp_keys);

        const log_props: [2][]const u8 = [ "overflow-inline", "overflow-block" ];
        const phys_props: [2][]const u8 = [ inline_phys, block_phys ];
        let li: usize = 0;
        while (li < 2) : (li += 1) {
            const log_prop = log_props[li];
            const phys_prop = phys_props[li];
            if (!wmMapHas(wctx.ctx, wctx.computed_map, log_prop)) continue;
            const log_val = wmMapGet(wctx, wctx.computed_map, log_prop);
            if (!wmMapHas(wctx.ctx, wctx.computed_map, phys_prop)) {
                wmMapSet(wctx.ctx, wctx.computed_map, phys_prop, log_val);
                continue;
            }
            const log_imp = wmMapHas(wctx.ctx, imp_keys, log_prop);
            const phys_imp = wmMapHas(wctx.ctx, imp_keys, phys_prop);
            if (log_imp && !phys_imp) {
                wmMapSet(wctx.ctx, wctx.computed_map, phys_prop, log_val);
            } else if (log_imp == phys_imp && wmIsObj(ov_seq)) {
                const log_z = wmDupeZ(wctx.alloc, log_prop);
                const phys_z = wmDupeZ(wctx.alloc, phys_prop);
                const ls = wmGetIntProp(wctx.ctx, ov_seq, log_z.ptr, 0);
                const ps = wmGetIntProp(wctx.ctx, ov_seq, phys_z.ptr, 0);
                if (ls > ps) {
                    wmMapSet(wctx.ctx, wctx.computed_map, phys_prop, log_val);
                }
            }
        }
    }
    {
        const ox_got = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "overflow-x")));
        const oy_got = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "overflow-y")));
        let ox = if (ox_got.len > 0) ox_got else "visible";
        let oy = if (oy_got.len > 0) oy_got else "visible";
        const oy_vc = std.mem.eql(u8, oy, "visible") || std.mem.eql(u8, oy, "clip");
        const ox_vc = std.mem.eql(u8, ox, "visible") || std.mem.eql(u8, ox, "clip");
        if (std.mem.eql(u8, ox, "visible") && !oy_vc) ox = "auto";
        if (std.mem.eql(u8, oy, "visible") && !ox_vc) oy = "auto";
        wmMapSet(wctx.ctx, wctx.computed_map, "overflow-x", ox);
        wmMapSet(wctx.ctx, wctx.computed_map, "overflow-y", oy);
        const wm_got2 = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "writing-mode")));
        const wm_ov2 = if (wm_got2.len > 0) wm_got2 else "horizontal-tb";
        const is_vert_ov2 = std.mem.startsWith(u8, wm_ov2, "vertical") || std.mem.startsWith(u8, wm_ov2, "sideways");
        wmMapSet(wctx.ctx, wctx.computed_map, "overflow-inline", if (is_vert_ov2) oy else ox);
        wmMapSet(wctx.ctx, wctx.computed_map, "overflow-block", if (is_vert_ov2) ox else oy);
    }

    // 14. align-* / justify-* canonicalization + justify-items: 'legacy' inheritance (6838..6867)
    {
        const align_props: [5][]const u8 = [ "align-content", "align-items", "align-self", "justify-items", "justify-self" ];
        for (ap of align_props) {
            const av = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, ap)));
            if (std.mem.eql(u8, av, "first baseline")) {
                wmMapSet(wctx.ctx, wctx.computed_map, ap, "baseline");
            } else if (std.mem.eql(u8, ap, "justify-items")) {
                const toks = wmSplitWs(wctx.alloc, av);
                if (toks.len == 2 && std.mem.eql(u8, toks[1], "legacy") &&
                    (std.mem.eql(u8, toks[0], "left") || std.mem.eql(u8, toks[0], "right") || std.mem.eql(u8, toks[0], "center")))
                {
                    const out_s = std.fmt.allocPrint(wctx.alloc, "legacy {s}", .{toks[0]}) catch av;
                    wmMapSet(wctx.ctx, wctx.computed_map, ap, out_s);
                }
            }
        }
        const ji = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "justify-items")));
        if (ji.len == 0 || std.mem.eql(u8, ji, "legacy")) {
            let resolved_ji: []const u8 = "normal";
            let cur = wmGetPropStr(wctx.ctx, wctx.element, "parentElement");
            while (wmIsObj(cur)) {
                const p_map = wmCollectRawComputedMapReadonly(wctx, cur, "");
                defer JS_FreeValue(wctx.ctx, p_map);
                const p_ji = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, p_map, "justify-items")));
                if (std.mem.eql(u8, p_ji, "legacy")) {
                    const next_cur = wmGetPropStr(wctx.ctx, cur, "parentElement");
                    JS_FreeValue(wctx.ctx, cur);
                    cur = next_cur;
                    continue;
                }
                if (std.mem.startsWith(u8, p_ji, "legacy ")) {
                    resolved_ji = p_ji;
                }
                break;
            }
            JS_FreeValue(wctx.ctx, cur);
            wmMapSet(wctx.ctx, wctx.computed_map, "justify-items", resolved_ji);
        }
    }

    // 15. nonNegLenProps (6868..6924)
    const non_neg_props: [10][]const u8 = [
        "column-width", "column-height", "perspective", "row-gap", "column-gap",
        "min-width", "max-width", "min-height", "max-height", "flex-basis",
    ];
    for (nk of non_neg_props) {
        let nv = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, nk)));
        if (nv.len > 0 && std.mem.indexOf(u8, nv, "sign(") != null && std.mem.startsWith(u8, nv, "calc(")) {
            const cw = wmResolveContainerW(wctx, wctx.element);
            nv = wmEvalSignWithCw(wctx.alloc, nv, cw, font_size);
        }
        if (nv.len > 0 &&
            !std.mem.eql(u8, nv, "auto") &&
            !std.mem.eql(u8, nv, "none") &&
            !std.mem.eql(u8, nv, "normal") &&
            !std.mem.eql(u8, nv, "min-content") &&
            !std.mem.eql(u8, nv, "max-content") &&
            !std.mem.eql(u8, nv, "fit-content") &&
            std.mem.indexOfScalar(u8, nv, '%') == null)
        {
            if (px := wmEvalCssLengthExpr(wctx, nv, 0.0, font_size, null)) {
                wmMapSet(wctx.ctx, wctx.computed_map, nk, wmFormatCssPx(wctx, @max(0.0, px)));
            }
        } else if ((std.mem.eql(u8, nk, "flex-basis") || std.mem.eql(u8, nk, "row-gap") || std.mem.eql(u8, nk, "column-gap")) &&
            std.mem.startsWith(u8, nv, "calc(") &&
            std.mem.indexOfScalar(u8, nv, '%') != null &&
            nv.len > 6)
        {
            const inn = wmTrim(nv[5 .. nv.len - 1]);
            const px_c_opt = wmEvalLinearPctPx(wctx.alloc, inn, 0.0, 1.0, font_size);
            const pct_c_opt = wmEvalLinearPctPx(wctx.alloc, inn, 1.0, 0.0, font_size);
            if (px_c := px_c_opt) {
                if (pct_c := pct_c_opt) {
                    const p_r = wmFmtNum6(wctx.alloc, pct_c);
                    const x_r = @round(px_c * 1000000.0) / 1000000.0;
                    if (x_r == 0.0) {
                        const out_s = std.fmt.allocPrint(wctx.alloc, "{s}%", .{p_r}) catch "0%";
                        wmMapSet(wctx.ctx, wctx.computed_map, nk, out_s);
                    } else {
                        const op_s = if (x_r < 0.0)
                            std.fmt.allocPrint(wctx.alloc, " - {s}", .{wmFormatCssPx(wctx, -x_r)}) catch ""
                        else
                            std.fmt.allocPrint(wctx.alloc, " + {s}", .{wmFormatCssPx(wctx, x_r)}) catch "";
                        const out_s = std.fmt.allocPrint(wctx.alloc, "calc({s}%{s})", .{ p_r, op_s }) catch "";
                        wmMapSet(wctx.ctx, wctx.computed_map, nk, out_s);
                    }
                }
            }
        } else if ((std.mem.startsWith(u8, nv, "min(") || std.mem.startsWith(u8, nv, "max(") || std.mem.startsWith(u8, nv, "clamp(")) &&
            std.mem.indexOfScalar(u8, nv, '%') != null)
        {
            const res = wmResolveMathArgsKeepingPct(wctx, nv, font_size);
            if (!std.mem.eql(u8, res, nv)) {
                wmMapSet(wctx.ctx, wctx.computed_map, nk, res);
            }
        }
    }

    // 16. flex-grow, flex-shrink (6925..6958)
    const flex_props: [2][]const u8 = [ "flex-grow", "flex-shrink" ];
    for (fk of flex_props) {
        const fv = wmTrim(wmMapGet(wctx, wctx.computed_map, fk));
        if (fv.len > 6 && wmStartsWithIgnoreCase(fv, "calc(")) {
            const cw = wmResolveContainerW(wctx, wctx.element);
            const prog = wmEvalProgressCalls(wctx, fv[5 .. fv.len - 1], wctx.element);
            const rep = wmEvalSignWithCw(wctx.alloc, prog, cw, font_size);
            if (v := wmEvalSafeArith(rep)) {
                wmMapSet(wctx.ctx, wctx.computed_map, fk, wmFmtNum6(wctx.alloc, @max(0.0, v)));
            }
        }
    }

    // 17. border-*-radius (6959..6998)
    const rad_props: [4][]const u8 = [
        "border-top-left-radius",
        "border-top-right-radius",
        "border-bottom-right-radius",
        "border-bottom-left-radius",
    ];
    for (rk of rad_props) {
        const rv = wmTrim(wmMapGet(wctx, wctx.computed_map, rk));
        if (rv.len == 0) continue;
        const r_parts = wmSplitTopLevelWs(wctx.alloc, rv);
        let out_parts: std.ArrayListUnmanaged([]const u8) = .empty;
        for (part of r_parts) {
            let p = part;
            let matched_pct_calc = false;
            if (wmStartsWithIgnoreCase(p, "calc(") && std.mem.endsWith(u8, p, ")") && p.len > 6) {
                const inn = wmTrim(p[5 .. p.len - 1]);
                if (wmEndsWithIgnoreCase(inn, "%") && wmIsPlainNumber(inn[0 .. inn.len - 1])) {
                    if (nv := std.fmt.parseFloat(f64, inn[0 .. inn.len - 1]) catch null) {
                        p = std.fmt.allocPrint(wctx.alloc, "{s}%", .{wmFmtNum6(wctx.alloc, @max(0.0, nv))}) catch p;
                        matched_pct_calc = true;
                    }
                }
            }
            if (!matched_pct_calc) {
                if (std.mem.indexOfScalar(u8, p, '%') == null) {
                    if (px := wmEvalCssLengthExpr(wctx, p, 0.0, font_size, null)) {
                        p = wmFormatCssPx(wctx, @max(0.0, px));
                    }
                } else if (wmStartsWithIgnoreCase(p, "calc(")) {
                    const px_part_opt = wmEvalCssLengthExpr(wctx, p, 0.0, font_size, null);
                    const total100_opt = wmEvalCssLengthExpr(wctx, p, 100.0, font_size, null);
                    if (px_part := px_part_opt) {
                        if (total100 := total100_opt) {
                            const pct_part = total100 - px_part;
                            const p_r = @round(pct_part * 1000000.0) / 1000000.0;
                            const x_r = @round(px_part * 1000000.0) / 1000000.0;
                            if (x_r == 0.0) {
                                p = std.fmt.allocPrint(wctx.alloc, "{s}%", .{wmFmtNum6(wctx.alloc, @max(0.0, p_r))}) catch p;
                            } else if (p_r == 0.0) {
                                p = wmFormatCssPx(wctx, @max(0.0, x_r));
                            } else {
                                const op_s = if (x_r < 0.0)
                                    std.fmt.allocPrint(wctx.alloc, " - {s}", .{wmFormatCssPx(wctx, -x_r)}) catch ""
                                else
                                    std.fmt.allocPrint(wctx.alloc, " + {s}", .{wmFormatCssPx(wctx, x_r)}) catch "";
                                p = std.fmt.allocPrint(wctx.alloc, "calc({s}%{s})", .{ wmFmtNum6(wctx.alloc, p_r), op_s }) catch p;
                            }
                        }
                    }
                }
            }
            out_parts.append(wctx.alloc, p) catch {};
        }
        wmMapSet(wctx.ctx, wctx.computed_map, rk, wmJoin(wctx.alloc, out_parts.items, " "));
    }

    // 18. rotate (6999..7032)
    const rot_raw = wmToLowerAlloc(wctx.alloc, wmTrim(wmMapGet(wctx, wctx.computed_map, "rotate")));
    if (rot_raw.len > 0 && !std.mem.eql(u8, rot_raw, "none")) {
        const rot_toks = wmSplitWs(wctx.alloc, rot_raw);
        if (rot_toks.len == 1) {
            const d_opt = wmEvalAngleTokenDeg(rot_toks[0]) ?? if (std.mem.eql(u8, rot_toks[0], "0")) @as(f64?, 0.0) else null;
            if (d := d_opt) {
                const out_s = std.fmt.allocPrint(wctx.alloc, "{s}deg", .{wmFmtNum6(wctx.alloc, d)}) catch "";
                wmMapSet(wctx.ctx, wctx.computed_map, "rotate", out_s);
            }
        } else if (rot_toks.len == 2) {
            const t0_ax = std.mem.eql(u8, rot_toks[0], "x") || std.mem.eql(u8, rot_toks[0], "y") || std.mem.eql(u8, rot_toks[0], "z");
            const ax = if (t0_ax) rot_toks[0] else rot_toks[1];
            const ang_s = if (t0_ax) rot_toks[1] else rot_toks[0];
            const d_opt = wmEvalAngleTokenDeg(ang_s) ?? if (std.mem.eql(u8, ang_s, "0")) @as(f64?, 0.0) else null;
            if (d := d_opt) {
                const deg_s = std.fmt.allocPrint(wctx.alloc, "{s}deg", .{wmFmtNum6(wctx.alloc, d)}) catch "";
                if (std.mem.eql(u8, ax, "z")) {
                    wmMapSet(wctx.ctx, wctx.computed_map, "rotate", deg_s);
                } else {
                    const out_s = std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ ax, deg_s }) catch "";
                    wmMapSet(wctx.ctx, wctx.computed_map, "rotate", out_s);
                }
            }
        } else if (rot_toks.len == 4) {
            let ang_s = rot_toks[3];
            let v0 = rot_toks[0];
            let v1 = rot_toks[1];
            let v2 = rot_toks[2];
            const t0_deg = wmEvalAngleTokenDeg(rot_toks[0]) ?? if (std.mem.eql(u8, rot_toks[0], "0")) @as(f64?, 0.0) else null;
            if (t0_deg != null && !wmIsPlainNumber(rot_toks[0])) {
                ang_s = rot_toks[0];
                v0 = rot_toks[1];
                v1 = rot_toks[2];
                v2 = rot_toks[3];
            }
            const d_opt = wmEvalAngleTokenDeg(ang_s) ?? if (std.mem.eql(u8, ang_s, "0")) @as(f64?, 0.0) else null;
            const x_opt = if (wmIsPlainNumber(v0)) std.fmt.parseFloat(f64, v0) catch null else null;
            const y_opt = if (wmIsPlainNumber(v1)) std.fmt.parseFloat(f64, v1) catch null else null;
            const z_opt = if (wmIsPlainNumber(v2)) std.fmt.parseFloat(f64, v2) catch null else null;
            if (d := d_opt) {
                if (x := x_opt) {
                    if (y := y_opt) {
                        if (z := z_opt) {
                            if (x != 0.0 && y == 0.0 && z == 0.0) {
                                const out_s = std.fmt.allocPrint(wctx.alloc, "x {s}deg", .{wmFmtNum6(wctx.alloc, if (x < 0.0) -d else d)}) catch "";
                                wmMapSet(wctx.ctx, wctx.computed_map, "rotate", out_s);
                            } else if (x == 0.0 && y != 0.0 && z == 0.0) {
                                const out_s = std.fmt.allocPrint(wctx.alloc, "y {s}deg", .{wmFmtNum6(wctx.alloc, if (y < 0.0) -d else d)}) catch "";
                                wmMapSet(wctx.ctx, wctx.computed_map, "rotate", out_s);
                            } else if (x == 0.0 && y == 0.0 && z != 0.0) {
                                const out_s = std.fmt.allocPrint(wctx.alloc, "{s}deg", .{wmFmtNum6(wctx.alloc, if (z < 0.0) -d else d)}) catch "";
                                wmMapSet(wctx.ctx, wctx.computed_map, "rotate", out_s);
                            } else {
                                const out_s = std.fmt.allocPrint(wctx.alloc, "{s} {s} {s} {s}deg", .{
                                    wmFmtNum6(wctx.alloc, x),
                                    wmFmtNum6(wctx.alloc, y),
                                    wmFmtNum6(wctx.alloc, z),
                                    wmFmtNum6(wctx.alloc, d),
                                }) catch "";
                                wmMapSet(wctx.ctx, wctx.computed_map, "rotate", out_s);
                            }
                        }
                    }
                }
            }
        }
    }

    // 19. translate (7033..7064)
    const tr_raw = wmTrim(wmMapGet(wctx, wctx.computed_map, "translate"));
    if (tr_raw.len > 0 && !wmEqlIgnoreCase(tr_raw, "none")) {
        const raw_toks = wmSplitTopLevelWs(wctx.alloc, tr_raw);
        let tr_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        for (tk of raw_toks) {
            let cur_tk = tk;
            if (std.mem.indexOfScalar(u8, tk, '%') == null) {
                if (px := wmEvalCssLengthExpr(wctx, tk, 0.0, font_size, null)) {
                    cur_tk = wmFormatCssPx(wctx, px);
                }
            } else if (wmStartsWithIgnoreCase(tk, "calc(")) {
                let s = wmReplaceEmRemInCalc(wctx.alloc, tk, font_size);
                if (wmStartsWithIgnoreCase(s, "calc(") && std.mem.endsWith(u8, s, ")") && s.len > 6) {
                    const inn = s[5 .. s.len - 1];
                    if (plus_idx := std.mem.indexOfScalar(u8, inn, '+')) {
                        const a = wmTrim(inn[0..plus_idx]);
                        const b = wmTrim(inn[plus_idx + 1 ..]);
                        if (std.mem.indexOfScalar(u8, a, '(') == null && std.mem.indexOfScalar(u8, a, ')') == null &&
                            std.mem.indexOfScalar(u8, b, '(') == null && std.mem.indexOfScalar(u8, b, ')') == null &&
                            std.mem.endsWith(u8, a, "px") && std.mem.endsWith(u8, b, "%"))
                        {
                            s = std.fmt.allocPrint(wctx.alloc, "calc({s} + {s})", .{ b, a }) catch s;
                        }
                    }
                }
                cur_tk = s;
            }
            tr_toks.append(wctx.alloc, cur_tk) catch {};
        }
        if (tr_toks.items.len == 3 && std.mem.eql(u8, tr_toks.items[2], "0px")) {
            * = tr_toks.pop();
        }
        if (tr_toks.items.len == 2 && std.mem.eql(u8, tr_toks.items[1], "0px")) {
            * = tr_toks.pop();
        }
        if (tr_toks.items.len > 0) {
            wmMapSet(wctx.ctx, wctx.computed_map, "translate", wmJoin(wctx.alloc, tr_toks.items, " "));
        }
    }

    // 20. scale (7065..7100)
    const sc_raw = wmTrim(wmMapGet(wctx, wctx.computed_map, "scale"));
    if (sc_raw.len > 0 && !wmEqlIgnoreCase(sc_raw, "none")) {
        const sc_toks = wmSplitTopLevelWs(wctx.alloc, sc_raw);
        let nums: std.ArrayListUnmanaged(f64) = .empty;
        let all_ok = sc_toks.len > 0;
        for (tk of sc_toks) {
            let n_opt: f64? = null;
            if (wmIsPlainNumber(tk)) {
                n_opt = std.fmt.parseFloat(f64, tk) catch null;
            } else if (wmEndsWithIgnoreCase(tk, "%") && wmIsPlainNumber(tk[0 .. tk.len - 1])) {
                if (pv := std.fmt.parseFloat(f64, tk[0 .. tk.len - 1]) catch null) {
                    n_opt = pv / 100.0;
                }
            } else if (wmHasFullMathFnPrefix(tk)) {
                const stripped = wmStripTrailingSemicolons(tk);
                let norm = wmReplacePctDiv100(wctx.alloc, stripped);
                let open: i32 = 0;
                for (c of norm) {
                    if (c == '(') open += 1 else if (c == ')' && open > 0) open -= 1;
                }
                if (open > 0) {
                    let nb: std.ArrayListUnmanaged(u8) = .empty;
                    nb.appendSlice(wctx.alloc, norm) catch {};
                    while (open > 0) : (open -= 1) {
                        nb.append(wctx.alloc, ')') catch {};
                    }
                    norm = nb.items;
                }
                if (wmContainsIgnoreCase(norm, "progress(")) {
                    norm = wmTrim(wmEvalProgressCalls(wctx, norm, wctx.element));
                }
                if (wmIsPlainNumber(norm)) {
                    n_opt = std.fmt.parseFloat(f64, norm) catch null;
                } else if (wmEqlIgnoreCase(norm, "infinity")) {
                    n_opt = std.math.inf(f64);
                } else if (wmEqlIgnoreCase(norm, "-infinity")) {
                    n_opt = -std.math.inf(f64);
                } else if (wmEqlIgnoreCase(norm, "nan")) {
                    n_opt = std.math.nan(f64);
                } else {
                    n_opt = wmEvalCssLengthExprRaw(wctx, norm, 0.0, font_size, null);
                }
            }
            if (nv := n_opt) {
                nums.append(wctx.alloc, nv) catch { all_ok = false; break; };
            } else {
                all_ok = false;
                break;
            }
        }
        if (all_ok && nums.items.len > 0) {
            if (nums.items.len == 3 && nums.items[2] == 1.0) {
                * = nums.pop();
            }
            if (nums.items.len == 2 && nums.items[1] == nums.items[0]) {
                * = nums.pop();
            }
            let out_strs: std.ArrayListUnmanaged([]const u8) = .empty;
            for (nv of nums.items) {
                if (std.math.isNan(nv)) {
                    out_strs.append(wctx.alloc, "calc(NaN)") catch {};
                } else if (std.math.isInf(nv)) {
                    out_strs.append(wctx.alloc, if (nv > 0.0) "10000000" else "-10000000") catch {};
                } else {
                    out_strs.append(wctx.alloc, wmFmtNum6(wctx.alloc, nv)) catch {};
                }
            }
            wmMapSet(wctx.ctx, wctx.computed_map, "scale", wmJoin(wctx.alloc, out_strs.items, " "));
        }
    }

    // 21. perspective-origin, transform-origin (7101..7165)
    const origin_props: [2][]const u8 = [ "perspective-origin", "transform-origin" ];
    for (ok of origin_props) {
        const ov = wmTrim(wmMapGet(wctx, wctx.computed_map, ok));
        if (ov.len == 0) continue;
        const ov_low = wmToLowerAlloc(wctx.alloc, ov);
        if (wmIsCssWideKeyword(ov_low)) {
            wmMapDelete(wctx.ctx, wctx.computed_map, ok);
            continue;
        }
        const o_toks = wmSplitTopLevelWs(wctx.alloc, ov);
        const box_w = wmComputeElementUsedWidthPx(wctx, wctx.element, 0);
        const h_got = wmMapGet(wctx, wctx.computed_map, "height");
        const h_str = if (h_got.len > 0) h_got else "0px";
        const box_h = wmEvalCssLengthExpr(wctx, h_str, 0.0, font_size, null) ?? 0.0;

        let x_px: f64? = null;
        let y_px: f64? = null;
        let z_px: f64? = null;

        if (o_toks.len == 1) {
            const t0 = wmToLowerAlloc(wctx.alloc, o_toks[0]);
            if (std.mem.eql(u8, t0, "top") || std.mem.eql(u8, t0, "bottom")) {
                x_px = box_w * 0.5;
                y_px = if (std.mem.eql(u8, t0, "top")) 0.0 else box_h;
            } else {
                if (std.mem.eql(u8, t0, "left")) x_px = 0.0
                else if (std.mem.eql(u8, t0, "center")) x_px = box_w * 0.5
                else if (std.mem.eql(u8, t0, "right")) x_px = box_w
                else x_px = wmEvalCssLengthExpr(wctx, t0, box_w, font_size, null);
                y_px = box_h * 0.5;
            }
        } else if (o_toks.len == 2 || (std.mem.eql(u8, ok, "transform-origin") && o_toks.len == 3)) {
            const a = wmToLowerAlloc(wctx.alloc, o_toks[0]);
            const b = wmToLowerAlloc(wctx.alloc, o_toks[1]);
            const a_is_y = std.mem.eql(u8, a, "top") || std.mem.eql(u8, a, "bottom");
            const b_is_x = std.mem.eql(u8, b, "left") || std.mem.eql(u8, b, "right");
            if (a_is_y || (std.mem.eql(u8, a, "center") && b_is_x)) {
                if (std.mem.eql(u8, a, "top")) y_px = 0.0
                else if (std.mem.eql(u8, a, "center")) y_px = box_h * 0.5
                else if (std.mem.eql(u8, a, "bottom")) y_px = box_h
                else y_px = wmEvalCssLengthExpr(wctx, a, box_h, font_size, null);

                if (std.mem.eql(u8, b, "left")) x_px = 0.0
                else if (std.mem.eql(u8, b, "center")) x_px = box_w * 0.5
                else if (std.mem.eql(u8, b, "right")) x_px = box_w
                else x_px = wmEvalCssLengthExpr(wctx, b, box_w, font_size, null);
            } else {
                if (std.mem.eql(u8, a, "left") || std.mem.eql(u8, a, "top")) x_px = 0.0
                else if (std.mem.eql(u8, a, "center")) x_px = box_w * 0.5
                else if (std.mem.eql(u8, a, "right") || std.mem.eql(u8, a, "bottom")) x_px = box_w
                else x_px = wmEvalCssLengthExpr(wctx, a, box_w, font_size, null);

                if (std.mem.eql(u8, b, "left") || std.mem.eql(u8, b, "top")) y_px = 0.0
                else if (std.mem.eql(u8, b, "center")) y_px = box_h * 0.5
                else if (std.mem.eql(u8, b, "right") || std.mem.eql(u8, b, "bottom")) y_px = box_h
                else y_px = wmEvalCssLengthExpr(wctx, b, box_h, font_size, null);
            }
            if (o_toks.len == 3) {
                z_px = wmEvalCssLengthExpr(wctx, o_toks[2], 0.0, font_size, null);
            }
        } else if (std.mem.eql(u8, ok, "perspective-origin") && o_toks.len == 4) {
            const e0 = wmToLowerAlloc(wctx.alloc, o_toks[0]);
            const e2 = wmToLowerAlloc(wctx.alloc, o_toks[2]);
            if (std.mem.eql(u8, e0, "left") || std.mem.eql(u8, e0, "right")) {
                if (d := wmEvalCssLengthExpr(wctx, o_toks[1], box_w, font_size, null)) {
                    x_px = if (std.mem.eql(u8, e0, "right")) (box_w - d) else d;
                }
                if (d := wmEvalCssLengthExpr(wctx, o_toks[3], box_h, font_size, null)) {
                    y_px = if (std.mem.eql(u8, e2, "bottom")) (box_h - d) else d;
                }
            } else {
                if (d := wmEvalCssLengthExpr(wctx, o_toks[1], box_h, font_size, null)) {
                    y_px = if (std.mem.eql(u8, e0, "bottom")) (box_h - d) else d;
                }
                if (d := wmEvalCssLengthExpr(wctx, o_toks[3], box_w, font_size, null)) {
                    x_px = if (std.mem.eql(u8, e2, "right")) (box_w - d) else d;
                }
            }
        }
        if (xp := x_px) {
            if (yp := y_px) {
                let res = std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ wmFormatCssPx(wctx, xp), wmFormatCssPx(wctx, yp) }) catch "";
                if (zp := z_px) {
                    if (zp != 0.0) {
                        res = std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ res, wmFormatCssPx(wctx, zp) }) catch res;
                    }
                }
                wmMapSet(wctx.ctx, wctx.computed_map, ok, res);
            }
        }
    }

    // 22. object-position, offset-position, offset-anchor, offset-distance (7166..7249)
    if (wmMapHas(wctx.ctx, wctx.computed_map, "object-position")) {
        const op_raw = wmTrim(wmMapGet(wctx, wctx.computed_map, "object-position"));
        wmMapSet(wctx.ctx, wctx.computed_map, "object-position", wmResolvePosComputed(wctx, font_size, op_raw));
    }
    if (wmMapHas(wctx.ctx, wctx.computed_map, "offset-position")) {
        const opv = wmTrim(wmMapGet(wctx, wctx.computed_map, "offset-position"));
        if (opv.len > 0 && !wmEqlIgnoreCase(opv, "normal") && !wmEqlIgnoreCase(opv, "auto")) {
            wmMapSet(wctx.ctx, wctx.computed_map, "offset-position", wmResolvePosComputed(wctx, font_size, opv));
        } else if (opv.len > 0) {
            wmMapSet(wctx.ctx, wctx.computed_map, "offset-position", wmToLowerAlloc(wctx.alloc, opv));
        }
    }
    if (wmMapHas(wctx.ctx, wctx.computed_map, "offset-anchor")) {
        const oav = wmTrim(wmMapGet(wctx, wctx.computed_map, "offset-anchor"));
        if (oav.len > 0 && !wmEqlIgnoreCase(oav, "auto")) {
            wmMapSet(wctx.ctx, wctx.computed_map, "offset-anchor", wmResolvePosComputed(wctx, font_size, oav));
        } else if (oav.len > 0) {
            wmMapSet(wctx.ctx, wctx.computed_map, "offset-anchor", "auto");
        }
    }
    if (wmMapHas(wctx.ctx, wctx.computed_map, "offset-distance")) {
        const odv = wmTrim(wmMapGet(wctx, wctx.computed_map, "offset-distance"));
        if (std.mem.eql(u8, odv, "0") || std.mem.eql(u8, odv, "+0") || std.mem.eql(u8, odv, "-0")) {
            wmMapSet(wctx.ctx, wctx.computed_map, "offset-distance", "0px");
        } else if (odv.len > 0 && !std.mem.endsWith(u8, odv, "%")) {
            if (px := wmEvalCssLengthExpr(wctx, odv, null, font_size, null)) {
                if (!std.math.isNan(px) && !std.math.isInf(px)) {
                    wmMapSet(wctx.ctx, wctx.computed_map, "offset-distance", wmFormatCssPx(wctx, px));
                }
            }
        }
    }
}

// =========================================================================
// 6. QuickJS Entrypoint & Registration
// =========================================================================

@c fn qjs_win_applyUsedValuesMid(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    const element = unsafe { argv[0] };
    const computed_map = unsafe { argv[1] };
    const state_obj = if (argc >= 4) unsafe { argv[3] } else jsUndefined();

    let norm_pseudo: []const u8 = "";
    if (argc >= 3) {
        const p_val = unsafe { argv[2] };
        if (!wmIsNullOrUndef(p_val)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, p_val, 0);
            if (ptr != null) {
                defer JS_FreeCString(ctx, ptr);
                const slice = unsafe { ptr.?[0..len] };
                norm_pseudo = alloc.dupe(u8, slice) catch "";
            } else {
                wmClearEx(ctx);
            }
        }
    }

    const wctx = WmCtx{
        ctx: ctx,
        global_obj: global_obj,
        alloc: alloc,
        element: element,
        computed_map: computed_map,
        normalized_pseudo: norm_pseudo,
        state_obj: state_obj,
    };

    wmApplyUsedValuesMid(wctx);
    return jsUndefined();
}

pub fn registerWindowCssUsedMid(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_win_applyUsedValuesMid", qjs_win_applyUsedValuesMid, 4);
}
