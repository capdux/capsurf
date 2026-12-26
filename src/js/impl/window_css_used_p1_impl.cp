// src/js/impl/window_css_used_p1_impl.cp
// Pure CP implementation of _applyUsedValuesToComputedMapImpl (Part 1: lines 4811..6398).
// Sunk from src/js/shim/window.js.

import { OwnedBytes, ManagedVec } from "cap:col";
import { CssCalcSizeBasisKind, parseCalcSize, CssMathEvalContext } from "cap:css";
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
    JS_SetPropertyUint32,
    JS_NewObject,
    JS_NewArray,
    JS_Call,
    JS_CallConstructor,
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

const WpCtx = struct {
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    element: JSValue,
    computed_map: JSValue,
    normalized_pseudo: []const u8,
    state_obj: JSValue,
};

const WpState = struct {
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
    has_cb_h: bool,
    cb_h: f64,
};

const WpViewport = struct {
    vw: f64,
    vh: f64,
};

const WpIntrinsicW = struct {
    min_w: f64,
    max_w: f64,
};

fn wpIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn wpTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn wpIsAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn wpIsDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn wpIsIdentChar(c: u8): bool {
    return wpIsAlpha(c) || wpIsDigit(c) || c == '_' || c == '-';
}

fn wpToLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn wpToLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, s.len) } catch return s;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = wpToLowerAscii(s[i]);
    }
    return out;
}

fn wpEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (wpToLowerAscii(a[i]) != wpToLowerAscii(b[i])) return false;
    }
    return true;
}

fn wpStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return wpEqlIgnoreCase(s[0..prefix.len], prefix);
}

fn wpEndsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return wpEqlIgnoreCase(s[s.len - suffix.len .. s.len], suffix);
}

fn wpIndexOfIgnoreCase(haystack: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (haystack.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (wpEqlIgnoreCase(haystack[i .. i + needle.len], needle)) return i;
    }
    return null;
}

fn wpContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    return wpIndexOfIgnoreCase(haystack, needle) != null;
}

fn wpDupeZ(alloc: std.mem.Allocator, s: []const u8): [:0]const u8 {
    const buf = unsafe { alloc.allocSentinel(u8, s.len, 0) } catch return "";
    unsafe { @memcpy(buf[0..s.len], s); }
    return buf;
}

fn wpJoin(alloc: std.mem.Allocator, parts: []const []const u8, sep: []const u8): []const u8 {
    if (parts.len == 0) return "";
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < parts.len) : (i += 1) {
        if (i > 0) out.appendSlice(sep) catch return "";
        out.appendSlice(parts[i]) catch return "";
    }
    return out.toOwnedSlice() catch "";
}

fn wpSplitWs(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list = ManagedVec<[]const u8>.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && wpIsWs(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        while (i < s.len && !wpIsWs(s[i])) : (i += 1) {}
        list.push(s[start..i]) catch return [];
    }
    return list.toOwnedSlice() catch [];
}

fn wpSplitTopLevelWs(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list = ManagedVec<[]const u8>.init(alloc);
    let cur = OwnedBytes.init(alloc);
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            cur.appendByte(ch) catch return [];
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                cur.appendByte(s[i]) catch return [];
            } else if (ch == quote) {
                quote = 0;
            }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            cur.appendByte(ch) catch return [];
        } else if (ch == '(') {
            depth += 1;
            cur.appendByte(ch) catch return [];
        } else if (ch == ')') {
            if (depth > 0) depth -= 1;
            cur.appendByte(ch) catch return [];
        } else if (depth == 0 && wpIsWs(ch)) {
            if (cur.items.len > 0) {
                list.push(cur.toOwnedSlice() catch return []) catch return [];
            }
        } else {
            cur.appendByte(ch) catch return [];
        }
    }
    if (cur.items.len > 0) {
        list.push(cur.toOwnedSlice() catch return []) catch return [];
    }
    return list.toOwnedSlice() catch [];
}

fn wpFmtNum6(alloc: std.mem.Allocator, v: f64): []const u8 {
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
    return unsafe { alloc.dupe(u8, raw[0..end]) } catch "0";
}

fn wpFmtPrecision6(alloc: std.mem.Allocator, v: f64): []const u8 {
    if (std.math.isNan(v) || std.math.isInf(v) || @abs(v) < 1.0e-12) return "0";
    const abs_v = @abs(v);
    let decimals: i32 = 6;
    if (abs_v >= 100000.0) decimals = 0
    else if (abs_v >= 10000.0) decimals = 1
    else if (abs_v >= 1000.0) decimals = 2
    else if (abs_v >= 100.0) decimals = 3
    else if (abs_v >= 10.0) decimals = 4
    else if (abs_v >= 1.0) decimals = 5
    else decimals = 6;

    const raw = switch (decimals) {
        0 => std.fmt.allocPrint(alloc, "{d:.0}", .{v}) catch return "0",
        1 => std.fmt.allocPrint(alloc, "{d:.1}", .{v}) catch return "0",
        2 => std.fmt.allocPrint(alloc, "{d:.2}", .{v}) catch return "0",
        3 => std.fmt.allocPrint(alloc, "{d:.3}", .{v}) catch return "0",
        4 => std.fmt.allocPrint(alloc, "{d:.4}", .{v}) catch return "0",
        5 => std.fmt.allocPrint(alloc, "{d:.5}", .{v}) catch return "0",
        else => std.fmt.allocPrint(alloc, "{d:.6}", .{v}) catch return "0",
    };
    let end = raw.len;
    if (std.mem.indexOfScalar(u8, raw, '.') != null) {
        while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && raw[end - 1] == '.') end -= 1;
    }
    if (end == 0) return "0";
    if (std.mem.eql(u8, raw[0..end], "-0")) return "0";
    return unsafe { alloc.dupe(u8, raw[0..end]) } catch "0";
}

fn wpIsPlainNumber(s: []const u8): bool {
    const t = wpTrim(s);
    if (t.len == 0) return false;
    let i: usize = 0;
    if (t[i] == '+' || t[i] == '-') i += 1;
    if (i >= t.len) return false;
    let has_digit = false;
    while (i < t.len && wpIsDigit(t[i])) : (i += 1) {
        has_digit = true;
    }
    if (i < t.len && t[i] == '.') {
        i += 1;
        while (i < t.len && wpIsDigit(t[i])) : (i += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return false;
    if (i < t.len && (t[i] == 'e' || t[i] == 'E')) {
        i += 1;
        if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
        let exp_d = false;
        while (i < t.len && wpIsDigit(t[i])) : (i += 1) {
            exp_d = true;
        }
        if (!exp_d) return false;
    }
    return i == t.len;
}

fn wpIsPlainPx(s: []const u8): bool {
    const t = wpTrim(s);
    if (t.len < 3) return false;
    if (!wpEndsWithIgnoreCase(t, "px")) return false;
    return wpIsPlainNumber(t[0 .. t.len - 2]);
}

fn wpParsePlainPx(s: []const u8): f64? {
    const t = wpTrim(s);
    if (t.len < 3 || !wpEndsWithIgnoreCase(t, "px")) return null;
    const num_s = t[0 .. t.len - 2];
    if (num_s.len == 0 || wpIsWs(num_s[num_s.len - 1])) return null;
    if (!wpIsPlainNumber(num_s)) return null;
    const val = std.fmt.parseFloat(f64, num_s) catch return null;
    if (std.math.isNan(val) || std.math.isInf(val) || val < 0.0) return null;
    return val;
}

// =========================================================================
// 2. QuickJS & Map / Global Helper Wrappers
// =========================================================================

fn wpClearEx(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn wpIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn wpIsNullOrUndef(v: JSValue): bool {
    return v.tag == JS_TAG_NULL || v.tag == JS_TAG_UNDEFINED;
}

fn wpSameJs(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn wpGetPropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8): JSValue {
    if (!wpIsObj(obj)) return jsUndefined();
    return JS_GetPropertyStr(ctx, obj, name);
}

fn wpSetPropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8, val: JSValue) {
    if (!wpIsObj(obj)) {
        JS_FreeValue(ctx, val);
        return;
    }
    * = JS_SetPropertyStr(ctx, obj, name, val);
}

fn wpGetIntProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: i32): i32 {
    if (!wpIsObj(obj)) return fallback;
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (wpIsNullOrUndef(v)) return fallback;
    let out: i32 = fallback;
    if (JS_ToInt32(ctx, &out, v) < 0) {
        wpClearEx(ctx);
        return fallback;
    }
    return out;
}

fn wpGetStrProp(wctx: WpCtx, obj: JSValue, name: [*c]const u8): []const u8 {
    if (!wpIsObj(obj)) return "";
    const v = JS_GetPropertyStr(wctx.ctx, obj, name);
    defer JS_FreeValue(wctx.ctx, v);
    if (wpIsNullOrUndef(v)) return "";
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(wctx.ctx, &s_len, v, 0);
    if (s_ptr == null) {
        wpClearEx(wctx.ctx);
        return "";
    }
    defer JS_FreeCString(wctx.ctx, s_ptr);
    const slice = unsafe { s_ptr.?[0..s_len] };
    return unsafe { wctx.alloc.dupe(u8, slice) } catch "";
}

fn wpJsToStr(wctx: WpCtx, v: JSValue): []const u8 {
    if (wpIsNullOrUndef(v)) return "";
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(wctx.ctx, &s_len, v, 0);
    if (s_ptr == null) {
        wpClearEx(wctx.ctx);
        return "";
    }
    defer JS_FreeCString(wctx.ctx, s_ptr);
    const slice = unsafe { s_ptr.?[0..s_len] };
    return unsafe { wctx.alloc.dupe(u8, slice) } catch "";
}

fn wpJsToF64Opt(ctx: *JSContext, v: JSValue): f64? {
    if (wpIsNullOrUndef(v)) return null;
    if (v.tag == JS_TAG_INT) {
        let iv: i32 = 0;
        if (JS_ToInt32(ctx, &iv, v) < 0) {
            wpClearEx(ctx);
            return null;
        }
        return @as(f64, @floatFromInt(iv));
    }
    if (v.tag == JS_TAG_FLOAT64) {
        let fv: f64 = 0.0;
        if (JS_ToFloat64(ctx, &fv, v) < 0) {
            wpClearEx(ctx);
            return null;
        }
        if (std.math.isNan(fv)) return null;
        return fv;
    }
    return null;
}

fn wpIsArray(ctx: *JSContext, v: JSValue): bool {
    return JS_IsArray(v);
}

fn wpMapHas(ctx: *JSContext, map_obj: JSValue, key: []const u8): bool {
    if (!wpIsObj(map_obj)) return false;
    const has_fn = wpGetPropStr(ctx, map_obj, "has");
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    const j_k = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_k);
    let args: [1]JSValue = [j_k];
    const has_res = JS_Call(ctx, has_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(has_res)) {
        wpClearEx(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, has_res);
    return JS_ToBool(ctx, has_res) > 0;
}

fn wpMapGetOpt(wctx: WpCtx, map_obj: JSValue, key: []const u8): ([]const u8)? {
    if (!wpIsObj(map_obj)) return null;
    const get_fn = wpGetPropStr(wctx.ctx, map_obj, "get");
    defer JS_FreeValue(wctx.ctx, get_fn);
    if (!JS_IsFunction(wctx.ctx, get_fn)) return null;
    const j_k = jsNewString(wctx.ctx, key);
    defer JS_FreeValue(wctx.ctx, j_k);
    let args: [1]JSValue = [j_k];
    const js_ret = JS_Call(wctx.ctx, get_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(js_ret)) {
        wpClearEx(wctx.ctx);
        return null;
    }
    defer JS_FreeValue(wctx.ctx, js_ret);
    if (js_ret.tag == JS_TAG_UNDEFINED || js_ret.tag == JS_TAG_NULL) return null;
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(wctx.ctx, &s_len, js_ret, 0);
    if (s_ptr == null) {
        wpClearEx(wctx.ctx);
        return "";
    }
    defer JS_FreeCString(wctx.ctx, s_ptr);
    const s_slice = unsafe { s_ptr.?[0..s_len] };
    return unsafe { wctx.alloc.dupe(u8, s_slice) } catch "";
}

fn wpMapGet(wctx: WpCtx, map_obj: JSValue, key: []const u8): []const u8 {
    if (v := wpMapGetOpt(wctx, map_obj, key)) return v;
    return "";
}

fn wpMapSet(ctx: *JSContext, map_obj: JSValue, key: []const u8, val: []const u8) {
    if (!wpIsObj(map_obj)) return;
    const set_fn = wpGetPropStr(ctx, map_obj, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    const j_k = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_k);
    const j_v = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, j_v);
    let args: [2]JSValue = [j_k, j_v];
    const res = JS_Call(ctx, set_fn, map_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wpClearEx(ctx);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn wpMapDelete(ctx: *JSContext, map_obj: JSValue, key: []const u8) {
    if (!wpIsObj(map_obj)) return;
    const del_fn = wpGetPropStr(ctx, map_obj, "delete");
    defer JS_FreeValue(ctx, del_fn);
    if (!JS_IsFunction(ctx, del_fn)) return;
    const j_k = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_k);
    let args: [1]JSValue = [j_k];
    const res = JS_Call(ctx, del_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wpClearEx(ctx);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn wpCallWinHelper(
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
        wpClearEx(ctx);
        return jsUndefined();
    }
    return out_val;
}

fn wpGetRootLineHeightPx(wctx: WpCtx, fallback_fs: f64): f64 {
    const doc = wpGetPropStr(wctx.ctx, wctx.element, "ownerDocument");
    defer JS_FreeValue(wctx.ctx, doc);
    const doc_el = if (wpIsObj(doc)) wpGetPropStr(wctx.ctx, doc, "documentElement") else jsNull();
    defer JS_FreeValue(wctx.ctx, doc_el);
    let lh_raw: []const u8 = "";
    let root_fs = fallback_fs;
    if (wpIsObj(doc_el) && wpSameJs(doc_el, wctx.element)) {
        return @round(16.0 * (17.0 / 16.0)) + @round(16.0 * (5.0 / 16.0));
    } else if (wpIsObj(doc_el)) {
        const rmap = wpCollectRawComputedMapReadonly(wctx, doc_el, "");
        defer JS_FreeValue(wctx.ctx, rmap);
        if (wpIsObj(rmap)) {
            lh_raw = wpTrim(wpMapGet(wctx, rmap, "line-height"));
            const rfs_raw = wpTrim(wpMapGet(wctx, rmap, "font-size"));
            if (rfs_raw.len > 0) {
                if (p := wpParseNumWithUnitAt(rfs_raw, 0)) {
                    if (p.end == rfs_raw.len && wpEqlIgnoreCase(p.unit, "px") && p.num > 0.0) root_fs = p.num;
                }
            }
        }
    }
    if (lh_raw.len > 0 && !wpEqlIgnoreCase(lh_raw, "normal")) {
        if (p := wpParseNumWithUnitAt(lh_raw, 0)) {
            if (p.end == lh_raw.len) {
                if (wpEqlIgnoreCase(p.unit, "px")) return p.num;
                if (p.unit.len == 0) return p.num * root_fs;
                if (std.mem.eql(u8, p.unit, "%")) return (p.num / 100.0) * root_fs;
                if (wpEqlIgnoreCase(p.unit, "em") || wpEqlIgnoreCase(p.unit, "rem")) return p.num * root_fs;
            }
        }
    }
    return @round(root_fs * (17.0 / 16.0)) + @round(root_fs * (5.0 / 16.0));
}

fn wpReplaceRlhUnits(wctx: WpCtx, expr: []const u8, root_lh: f64): []const u8 {
    let out = OwnedBytes.init(wctx.alloc);
    let changed = false;
    let i: usize = 0;
    while (i < expr.len) {
        const ch = expr[i];
        const prev_ok = (i == 0) || (!wpIsAlpha(expr[i - 1]) && !wpIsDigit(expr[i - 1]) && expr[i - 1] != '.' && expr[i - 1] != '_');
        if (prev_ok && (wpIsDigit(ch) || ch == '.' || ch == '+' || ch == '-')) {
            if (p := wpParseNumWithUnitAt(expr, i)) {
                if (wpEqlIgnoreCase(p.unit, "rlh")) {
                    const px_s = std.fmt.allocPrint(wctx.alloc, "{s}px", .{wpFmtNum6(wctx.alloc, p.num * root_lh)}) catch "";
                    if (px_s.len > 0) {
                        out.appendSlice(px_s) catch return expr;
                        changed = true;
                        i = p.end;
                        continue;
                    }
                }
            }
        }
        out.appendByte(ch) catch return expr;
        i += 1;
    }
    return if (changed) (out.toOwnedSlice() catch "") else expr;
}

fn wpEvalCssLengthExpr(wctx: WpCtx, expr: []const u8, pct_base: f64?, font_size: f64, line_height: f64?): f64? {
    let eval_expr = expr;
    if (wpContainsUnitWord(eval_expr, "rlh")) {
        const rlh = wpGetRootLineHeightPx(wctx, font_size);
        eval_expr = wpReplaceRlhUnits(wctx, eval_expr, rlh);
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
        const res = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_evalCssLengthExpr", "evalCssLengthExpr", 4, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(wctx.ctx, res);
        return wpJsToF64Opt(wctx.ctx, res);
    } else {
        let args: [3]JSValue = [j_expr, j_pct, j_fs];
        const res = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_evalCssLengthExpr", "evalCssLengthExpr", 3, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(wctx.ctx, res);
        return wpJsToF64Opt(wctx.ctx, res);
    }
}

fn wpFormatCssPx(wctx: WpCtx, px: f64): []const u8 {
    const j_px = jsFloat(px);
    defer JS_FreeValue(wctx.ctx, j_px);
    let args: [1]JSValue = [j_px];
    const js_ret = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_formatCssPx", "formatCssPx", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, js_ret);
    if (js_ret.tag == JS_TAG_STRING) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(wctx.ctx, &s_len, js_ret, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(wctx.ctx, s_ptr);
            const s_slice = unsafe { s_ptr.?[0..s_len] };
            return unsafe { wctx.alloc.dupe(u8, s_slice) } catch "";
        }
    }
    const s = wpFmtNum6(wctx.alloc, px);
    return std.fmt.allocPrint(wctx.alloc, "{s}px", .{s}) catch "0px";
}

fn wpResolveMathArgsKeepingPct(wctx: WpCtx, val: []const u8, font_size: f64): []const u8 {
    const s = wpTrim(val);
    if (s.len < 6 || s[s.len - 1] != ')') return val;
    if (std.mem.indexOfScalar(u8, s, '%') == null) return val;

    let fn_name: []const u8 = "";
    let prefix_len: usize = 0;
    if (wpStartsWithIgnoreCase(s, "min(")) {
        fn_name = "min";
        prefix_len = 4;
    } else if (wpStartsWithIgnoreCase(s, "max(")) {
        fn_name = "max";
        prefix_len = 4;
    } else if (wpStartsWithIgnoreCase(s, "clamp(")) {
        fn_name = "clamp";
        prefix_len = 6;
    } else {
        return val;
    }

    if (s.len <= prefix_len + 1) return val;
    const inner = s[prefix_len .. s.len - 1];

    let args = ManagedVec<[]const u8>.init(wctx.alloc);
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
            args.push(wpTrim(inner[start..i])) catch return val;
            start = i + 1;
        }
    }
    if (depth != 0 || quote != 0) return val;
    args.push(wpTrim(inner[start..])) catch return val;
    if (args.items.len == 0) return val;

    let out = OwnedBytes.init(wctx.alloc);
    out.appendSlice(fn_name) catch return val;
    out.appendByte('(') catch return val;

    let ai: usize = 0;
    while (ai < args.items.len) : (ai += 1) {
        if (ai > 0) out.appendSlice(", ") catch return val;
        const arg = args.items[ai];
        let resolved = arg;
        if (std.mem.indexOfScalar(u8, arg, '%') == null) {
            if (px := wpEvalCssLengthExpr(wctx, arg, null, font_size, null)) {
                if (!std.math.isNan(px) && !std.math.isInf(px)) {
                    resolved = wpFormatCssPx(wctx, px);
                }
            }
        } else if (wpStartsWithIgnoreCase(arg, "min(") || wpStartsWithIgnoreCase(arg, "max(") || wpStartsWithIgnoreCase(arg, "clamp(")) {
            resolved = wpResolveMathArgsKeepingPct(wctx, arg, font_size);
        } else if ((arg.len > 6 && wpStartsWithIgnoreCase(arg, "calc(") && arg[arg.len - 1] == ')') || std.mem.indexOfAny(u8, arg, "+-*/") != null) {
            const is_calc = (arg.len > 6 && wpStartsWithIgnoreCase(arg, "calc(") && arg[arg.len - 1] == ')');
            const c_inn = if (is_calc) wpTrim(arg[5 .. arg.len - 1]) else arg;
            const px_c = wpEvalArith(wpReplacePctEmPxForArith(wctx.alloc, c_inn, 0.0, 1.0, font_size));
            const pct_c = wpEvalArith(wpReplacePctEmPxForArith(wctx.alloc, c_inn, 1.0, 0.0, font_size));
            if (px_v := px_c) {
                if (pct_v := pct_c) {
                    const p_r = @round(pct_v * 1000000.0) / 1000000.0;
                    const x_r = @round(px_v * 1000000.0) / 1000000.0;
                    if (@abs(x_r) < 1.0e-9) {
                        resolved = std.fmt.allocPrint(wctx.alloc, "{s}%", .{wpFmtNum6(wctx.alloc, p_r)}) catch arg;
                    } else if (@abs(p_r) < 1.0e-9) {
                        resolved = wpFormatCssPx(wctx, x_r);
                    } else if (x_r < 0.0) {
                        if (is_calc) {
                            resolved = std.fmt.allocPrint(wctx.alloc, "calc({s}% - {s})", .{ wpFmtNum6(wctx.alloc, p_r), wpFormatCssPx(wctx, -x_r) }) catch arg;
                        } else {
                            resolved = std.fmt.allocPrint(wctx.alloc, "{s}% - {s}", .{ wpFmtNum6(wctx.alloc, p_r), wpFormatCssPx(wctx, -x_r) }) catch arg;
                        }
                    } else {
                        if (is_calc) {
                            resolved = std.fmt.allocPrint(wctx.alloc, "calc({s}% + {s})", .{ wpFmtNum6(wctx.alloc, p_r), wpFormatCssPx(wctx, x_r) }) catch arg;
                        } else {
                            resolved = std.fmt.allocPrint(wctx.alloc, "{s}% + {s}", .{ wpFmtNum6(wctx.alloc, p_r), wpFormatCssPx(wctx, x_r) }) catch arg;
                        }
                    }
                }
            }
        }
        out.appendSlice(resolved) catch return val;
    }

    out.appendByte(')') catch return val;
    return out.toOwnedSlice() catch "";
}

fn wpHasLayoutBox(wctx: WpCtx, el: JSValue, map_obj: JSValue): bool {
    let args: [2]JSValue = [el, map_obj];
    const res = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_hasLayoutBox", "hasLayoutBox", 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, res);
    if (wpIsNullOrUndef(res)) return true;
    return JS_ToBool(wctx.ctx, res) > 0;
}

fn wpComputeElementUsedWidthPx(wctx: WpCtx, el: JSValue, depth: i32): f64 {
    let args: [2]JSValue = [el, jsInt(depth)];
    const res = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_computeElementUsedWidthPx", "computeElementUsedWidthPx", 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, res);
    if (v := wpJsToF64Opt(wctx.ctx, res)) return v;
    return 0.0;
}

fn wpComputeElementUsedHeightPx(wctx: WpCtx, el: JSValue, depth: i32): f64 {
    let args: [2]JSValue = [el, jsInt(depth)];
    const res = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_computeElementUsedHeightPx", "computeElementUsedHeightPx", 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, res);
    if (v := wpJsToF64Opt(wctx.ctx, res)) return v;
    return 0.0;
}

fn wpFindStickyScrollportSize(wctx: WpCtx, el: JSValue, axis: []const u8): f64 {
    const j_ax = jsNewString(wctx.ctx, axis);
    defer JS_FreeValue(wctx.ctx, j_ax);
    let args: [2]JSValue = [el, j_ax];
    const res = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_findStickyScrollportSize", "findStickyScrollportSize", 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, res);
    if (v := wpJsToF64Opt(wctx.ctx, res)) return v;
    return 800.0;
}

fn wpEvalCssAngleDeg(wctx: WpCtx, expr: []const u8): f64? {
    const j_expr = jsNewString(wctx.ctx, expr);
    defer JS_FreeValue(wctx.ctx, j_expr);
    let args: [1]JSValue = [j_expr];
    const res = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_evalCssAngleDeg", "evalCssAngleDeg", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, res);
    return wpJsToF64Opt(wctx.ctx, res);
}

fn wpResolveTextShadowValue(wctx: WpCtx, val: []const u8, fs: f64, col: []const u8): []const u8 {
    const j_val = jsNewString(wctx.ctx, val);
    defer JS_FreeValue(wctx.ctx, j_val);
    const j_col = jsNewString(wctx.ctx, col);
    defer JS_FreeValue(wctx.ctx, j_col);
    let args: [3]JSValue = [j_val, jsFloat(fs), j_col];
    const js_ret = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_resolveTextShadowValue", "resolveTextShadowValue", 3, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, js_ret);
    if (js_ret.tag == JS_TAG_STRING) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(wctx.ctx, &s_len, js_ret, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(wctx.ctx, s_ptr);
            const s_slice = unsafe { s_ptr.?[0..s_len] };
            return unsafe { wctx.alloc.dupe(u8, s_slice) } catch val;
        }
    }
    return val;
}

fn wpCollectRawComputedMap(wctx: WpCtx, el: JSValue, pseudo: []const u8): JSValue {
    const j_p = jsNewString(wctx.ctx, pseudo);
    defer JS_FreeValue(wctx.ctx, j_p);
    let args: [2]JSValue = [el, j_p];
    return wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_collectRawComputedMap", "collectRawComputedMap", 2, unsafe { @ptrCast(&args[0]) });
}

fn wpCollectRawComputedMapReadonly(wctx: WpCtx, el: JSValue, pseudo: []const u8): JSValue {
    const j_p = jsNewString(wctx.ctx, pseudo);
    defer JS_FreeValue(wctx.ctx, j_p);
    let args: [2]JSValue = [el, j_p];
    return wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_collectRawComputedMapReadonly", "collectRawComputedMapReadonly", 2, unsafe { @ptrCast(&args[0]) });
}

fn wpGetDefaultDisplay(wctx: WpCtx, el: JSValue): []const u8 {
    let args: [1]JSValue = [el];
    const res = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_getDefaultDisplayForElement", "getDefaultDisplayForElement", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, res);
    if (res.tag == JS_TAG_STRING) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(wctx.ctx, &s_len, res, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(wctx.ctx, s_ptr);
            if (s_len > 0) {
                const s_slice = unsafe { s_ptr.?[0..s_len] };
                return unsafe { wctx.alloc.dupe(u8, s_slice) } catch "inline";
            }
        }
    }
    return "inline";
}

fn wpGetViewportMetrics(wctx: WpCtx, el: JSValue): WpViewport {
    let args: [1]JSValue = [el];
    const res = wpCallWinHelper(wctx.ctx, wctx.global_obj, "__capsurf_win_getViewportMetricsForElement", "getViewportMetricsForElement", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(wctx.ctx, res);
    if (!wpIsObj(res)) return WpViewport{ vw: 800.0, vh: 600.0 };
    const j_vw = JS_GetPropertyStr(wctx.ctx, res, "vw");
    defer JS_FreeValue(wctx.ctx, j_vw);
    const j_vh = JS_GetPropertyStr(wctx.ctx, res, "vh");
    defer JS_FreeValue(wctx.ctx, j_vh);
    const vw = wpJsToF64Opt(wctx.ctx, j_vw) ?? 800.0;
    const vh = wpJsToF64Opt(wctx.ctx, j_vh) ?? 600.0;
    return WpViewport{ vw: vw, vh: vh };
}

fn wpIsCanonSrgbNone8(col: []const u8): bool {
    const t = std.mem.trim(u8, col, " \t\r\n");
    if (t.len < 18 || !std.mem.startsWith(u8, t, "color(srgb ") || t[t.len - 1] != ')') return false;
    if (std.mem.indexOf(u8, t, "none") == null) return false;
    if (std.mem.indexOfScalar(u8, t, '%') != null) return false;
    if (std.mem.indexOf(u8, t, "calc(") != null || std.mem.indexOf(u8, t, "from ") != null ||
        std.mem.indexOf(u8, t, "var(") != null || std.mem.indexOf(u8, t, "currentcolor") != null) return false;
    let i: usize = 11;
    while (i < t.len - 1) : (i += 1) {
        if (t[i] == '.') {
            let j = i + 1;
            while (j < t.len - 1 && t[j] >= '0' && t[j] <= '9') : (j += 1) {}
            const frac_len = j - (i + 1);
            if ((frac_len == 7 || frac_len == 8) && t[j - 1] != '0') return true;
            i = j;
        }
    }
    return false;
}

fn wpSplitTopLevelCommaLocal(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    let start: usize = 0;
    let d: i32 = 0;
    let bd: i32 = 0;
    let cd: i32 = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < s.len) i += 1
            else if (ch == in_q) in_q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') in_q = ch
        else if (ch == '(') d += 1
        else if (ch == ')') { if (d > 0) d -= 1; }
        else if (ch == '[') bd += 1
        else if (ch == ']') { if (bd > 0) bd -= 1; }
        else if (ch == '{') cd += 1
        else if (ch == '}') { if (cd > 0) cd -= 1; }
        else if (ch == ',' && d == 0 && bd == 0 && cd == 0) {
            out.push(wpTrim(s[start..i])) catch {};
            start = i + 1;
        }
    }
    out.push(wpTrim(s[start..])) catch {};
    return out.toOwnedSlice() catch [];
}

fn wpDesugarClampInColor(alloc: std.mem.Allocator, col: []const u8): []const u8 {
    if (!wpContainsIgnoreCase(col, "clamp(")) return col;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    let changed = false;
    while (i < col.len) {
        const prev_ok = (i == 0) || (!wpIsAlpha(col[i - 1]) && !wpIsDigit(col[i - 1]) && col[i - 1] != '_' && col[i - 1] != '-');
        if (prev_ok && i + 6 <= col.len && wpStartsWithIgnoreCase(col[i..], "clamp(")) {
            let d: i32 = 1;
            let j: usize = i + 6;
            while (j < col.len && d > 0) : (j += 1) {
                if (col[j] == '(') d += 1
                else if (col[j] == ')') d -= 1;
            }
            if (d == 0) {
                const inner = col[i + 6 .. j - 1];
                const parts = wpSplitTopLevelCommaLocal(alloc, inner);
                if (parts.len == 3) {
                    const p0 = wpTrim(parts[0]);
                    const p1 = wpTrim(parts[1]);
                    const p2 = wpTrim(parts[2]);
                    const is_none0 = wpEqlIgnoreCase(p0, "none");
                    const is_none2 = wpEqlIgnoreCase(p2, "none");
                    const n0_opt: f64? = if (is_none0) -std.math.inf(f64) else (std.fmt.parseFloat(f64, p0) catch null);
                    const n1_opt: f64? = std.fmt.parseFloat(f64, p1) catch null;
                    const n2_opt: f64? = if (is_none2) std.math.inf(f64) else (std.fmt.parseFloat(f64, p2) catch null);
                    if (n0_opt != null && n1_opt != null && n2_opt != null) {
                        const clamped = @max(n0_opt.?, @min(n1_opt.?, n2_opt.?));
                        out.appendSlice(wpFmtNum6(alloc, clamped)) catch return col;
                        changed = true;
                        i = j;
                        continue;
                    }
                    if (is_none0 && is_none2) {
                        out.appendSlice("calc(") catch return col;
                        out.appendSlice(p1) catch return col;
                        out.appendByte(')') catch return col;
                        changed = true;
                        i = j;
                        continue;
                    } else if (is_none0) {
                        out.appendSlice("min(") catch return col;
                        out.appendSlice(p1) catch return col;
                        out.appendSlice(", ") catch return col;
                        out.appendSlice(p2) catch return col;
                        out.appendByte(')') catch return col;
                        changed = true;
                        i = j;
                        continue;
                    } else if (is_none2) {
                        out.appendSlice("max(") catch return col;
                        out.appendSlice(p0) catch return col;
                        out.appendSlice(", ") catch return col;
                        out.appendSlice(p1) catch return col;
                        out.appendByte(')') catch return col;
                        changed = true;
                        i = j;
                        continue;
                    }
                }
            }
        }
        out.appendByte(col[i]) catch return col;
        i += 1;
    }
    return if (changed) (out.toOwnedSlice() catch "") else col;
}

fn wpNormalizeSingleColor(wctx: WpCtx, col: []const u8): []const u8 {
    if (wpIsCanonSrgbNone8(col)) return std.mem.trim(u8, col, " \t\r\n");
    const norm_in = wpDesugarClampInColor(wctx.alloc, col);
    const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_normalizeSingleColor");
    defer JS_FreeValue(wctx.ctx, f);
    if (!JS_IsFunction(wctx.ctx, f)) return norm_in;
    const j_c = jsNewString(wctx.ctx, norm_in);
    defer JS_FreeValue(wctx.ctx, j_c);
    let args: [1]JSValue = [j_c];
    const js_ret = JS_Call(wctx.ctx, f, wctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(js_ret)) {
        wpClearEx(wctx.ctx);
        return col;
    }
    defer JS_FreeValue(wctx.ctx, js_ret);
    if (js_ret.tag == JS_TAG_STRING) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(wctx.ctx, &s_len, js_ret, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(wctx.ctx, s_ptr);
            const s_slice = unsafe { s_ptr.?[0..s_len] };
            return unsafe { wctx.alloc.dupe(u8, s_slice) } catch col;
        }
    }
    return col;
}

fn wpCanonicalizeDisplay(wctx: WpCtx, disp: []const u8): ([]const u8)? {
    const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_canonicalizeDisplay");
    defer JS_FreeValue(wctx.ctx, f);
    if (!JS_IsFunction(wctx.ctx, f)) return null;
    const j_d = jsNewString(wctx.ctx, disp);
    defer JS_FreeValue(wctx.ctx, j_d);
    let args: [1]JSValue = [j_d];
    const res = JS_Call(wctx.ctx, f, wctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wpClearEx(wctx.ctx);
        return null;
    }
    defer JS_FreeValue(wctx.ctx, res);
    if (res.tag == JS_TAG_STRING) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(wctx.ctx, &s_len, res, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(wctx.ctx, s_ptr);
            if (s_len > 0) {
                const s_slice = unsafe { s_ptr.?[0..s_len] };
                return unsafe { wctx.alloc.dupe(u8, s_slice) } catch null;
            }
        }
    }
    return null;
}

fn wpSplitCssTokens(wctx: WpCtx, raw: []const u8): [][]const u8 {
    const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_splitCssTokens");
    defer JS_FreeValue(wctx.ctx, f);
    if (JS_IsFunction(wctx.ctx, f)) {
        const j_r = jsNewString(wctx.ctx, raw);
        defer JS_FreeValue(wctx.ctx, j_r);
        let args: [1]JSValue = [j_r];
        const res = JS_Call(wctx.ctx, f, wctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(res)) {
            defer JS_FreeValue(wctx.ctx, res);
            if (wpIsArray(wctx.ctx, res)) {
                const len_i = wpGetIntProp(wctx.ctx, res, "length", 0);
                let out = ManagedVec<[]const u8>.init(wctx.alloc);
                let i: i32 = 0;
                while (i < len_i) : (i += 1) {
                    const item = JS_GetPropertyUint32(wctx.ctx, res, @as(u32, @intCast(i)));
                    defer JS_FreeValue(wctx.ctx, item);
                    const s = wpJsToStr(wctx, item);
                    if (s.len > 0) out.push(s) catch return [];
                }
                return out.toOwnedSlice() catch [];
            }
        } else {
            wpClearEx(wctx.ctx);
        }
    }
    return wpSplitWs(wctx.alloc, wpToLowerAlloc(wctx.alloc, raw));
}

fn wpGetComputedPropNative(wctx: WpCtx, el: JSValue, prop: []const u8): []const u8 {
    if (!wpIsObj(el)) return "";
    const nid = wpGetIntProp(wctx.ctx, el, "_nid", 0);
    if (nid <= 0) return "";
    const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_get_computed_prop");
    defer JS_FreeValue(wctx.ctx, f);
    if (!JS_IsFunction(wctx.ctx, f)) return "";
    const j_p = jsNewString(wctx.ctx, prop);
    defer JS_FreeValue(wctx.ctx, j_p);
    let args: [2]JSValue = [jsInt(nid), j_p];
    const js_ret = JS_Call(wctx.ctx, f, wctx.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(js_ret)) {
        wpClearEx(wctx.ctx);
        return "";
    }
    defer JS_FreeValue(wctx.ctx, js_ret);
    if (wpIsNullOrUndef(js_ret)) return "";
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(wctx.ctx, &s_len, js_ret, 0);
    if (s_ptr == null) {
        wpClearEx(wctx.ctx);
        return "";
    }
    defer JS_FreeCString(wctx.ctx, s_ptr);
    const s_slice = unsafe { s_ptr.?[0..s_len] };
    return unsafe { wctx.alloc.dupe(u8, s_slice) } catch "";
}

fn wpApplyUsedValuesRecursive(wctx: WpCtx, el: JSValue, map_obj: JSValue, pseudo: []const u8) {
    let f = JS_GetPropertyStr(wctx.ctx, wctx.state_obj, "applyUsedValuesToComputedMap");
    if (!JS_IsFunction(wctx.ctx, f)) {
        JS_FreeValue(wctx.ctx, f);
        f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_win_applyUsedValuesToComputedMap");
    }
    defer JS_FreeValue(wctx.ctx, f);
    if (!JS_IsFunction(wctx.ctx, f)) return;
    const j_p = jsNewString(wctx.ctx, pseudo);
    defer JS_FreeValue(wctx.ctx, j_p);
    let args: [3]JSValue = [el, map_obj, j_p];
    const res = JS_Call(wctx.ctx, f, wctx.global_obj, 3, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wpClearEx(wctx.ctx);
    } else {
        JS_FreeValue(wctx.ctx, res);
    }
}

fn wpGetElementTagLow(wctx: WpCtx, el: JSValue): []const u8 {
    let t = wpGetStrProp(wctx, el, "localName");
    if (t.len == 0) t = wpGetStrProp(wctx, el, "tagName");
    return wpToLowerAlloc(wctx.alloc, t);
}

fn wpGetParentEl(ctx: *JSContext, el: JSValue): JSValue {
    if (!wpIsObj(el)) return jsNull();
    const p1 = JS_GetPropertyStr(ctx, el, "parentElement");
    if (!wpIsNullOrUndef(p1)) return p1;
    JS_FreeValue(ctx, p1);
    return JS_GetPropertyStr(ctx, el, "parentNode");
}

fn wpIsSvgElement(wctx: WpCtx, el: JSValue): bool {
    if (!wpIsObj(el)) return false;
    let tag = wpGetStrProp(wctx, el, "localName");
    if (tag.len == 0) tag = wpGetStrProp(wctx, el, "tagName");
    const tlen = tag.len;
    if (tlen == 0 || tlen > 14) return false;
    const c0 = wpToLowerAscii(tag[0]);
    switch (c0) {
        'c', 'd', 'e', 'f', 'g', 'i', 'l', 'm', 'p', 'r', 's', 't', 'u' => {},
        * => return false,
    }
    if (tlen == 1) return c0 == 'g';
    if (tlen == 2) return false;
    const low = wpToLowerAlloc(wctx.alloc, tag);
    return switch (c0) {
        'c' => std.mem.eql(u8, low, "circle") || std.mem.eql(u8, low, "clippath"),
        'd' => std.mem.eql(u8, low, "defs"),
        'e' => std.mem.eql(u8, low, "ellipse"),
        'f' => std.mem.eql(u8, low, "foreignobject"),
        'i' => std.mem.eql(u8, low, "image"),
        'l' => std.mem.eql(u8, low, "line") || std.mem.eql(u8, low, "lineargradient"),
        'm' => std.mem.eql(u8, low, "marker") || std.mem.eql(u8, low, "mask"),
        'p' => std.mem.eql(u8, low, "path") || std.mem.eql(u8, low, "polygon") || std.mem.eql(u8, low, "polyline") || std.mem.eql(u8, low, "pattern"),
        'r' => std.mem.eql(u8, low, "rect") || std.mem.eql(u8, low, "radialgradient"),
        's' => std.mem.eql(u8, low, "svg") || std.mem.eql(u8, low, "stop") || std.mem.eql(u8, low, "symbol") || std.mem.eql(u8, low, "switch"),
        't' => std.mem.eql(u8, low, "text") || std.mem.eql(u8, low, "tspan"),
        'u' => std.mem.eql(u8, low, "use"),
        * => false,
    };
}

fn wpIsReplacedInlineTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "img") ||
        std.mem.eql(u8, tag, "input") ||
        std.mem.eql(u8, tag, "button") ||
        std.mem.eql(u8, tag, "select") ||
        std.mem.eql(u8, tag, "textarea") ||
        std.mem.eql(u8, tag, "canvas") ||
        std.mem.eql(u8, tag, "svg") ||
        std.mem.eql(u8, tag, "video") ||
        std.mem.eql(u8, tag, "audio") ||
        std.mem.eql(u8, tag, "iframe") ||
        std.mem.eql(u8, tag, "object") ||
        std.mem.eql(u8, tag, "embed");
}

// =========================================================================
// 3. Pure CP Arithmetic & Sibling / Math / Sign / Container Helpers
// =========================================================================

const WpArithParser = struct {
    s: []const u8,
    pos: usize,
    allow_div_zero: bool,

    fn skipWs(*_) {
        while (_.pos < _.s.len && wpIsWs(_.s[_.pos])) : (_.pos += 1) {}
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
                if (!_.allow_div_zero && right == 0.0) return null;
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
        while (_.pos < _.s.len && wpIsDigit(_.s[_.pos])) : (_.pos += 1) {
            has_digit = true;
        }
        if (_.pos < _.s.len && _.s[_.pos] == '.') {
            _.pos += 1;
            while (_.pos < _.s.len && wpIsDigit(_.s[_.pos])) : (_.pos += 1) {
                has_digit = true;
            }
        }
        if (!has_digit) return null;
        if (_.pos < _.s.len && (_.s[_.pos] == 'e' || _.s[_.pos] == 'E')) {
            const exp_save = _.pos;
            _.pos += 1;
            if (_.pos < _.s.len && (_.s[_.pos] == '+' || _.s[_.pos] == '-')) _.pos += 1;
            let exp_d = false;
            while (_.pos < _.s.len && wpIsDigit(_.s[_.pos])) : (_.pos += 1) {
                exp_d = true;
            }
            if (!exp_d) _.pos = exp_save;
        }
        return std.fmt.parseFloat(f64, _.s[start.._.pos]) catch return null;
    }
};

fn wpEvalArith(s: []const u8): f64? {
    let p = WpArithParser{ s: s, pos: 0, allow_div_zero: false };
    const val = p.parseExpr() ?? return null;
    p.skipWs();
    if (p.pos != s.len) return null;
    if (std.math.isNan(val) || std.math.isInf(val)) return null;
    return val;
}

fn wpEvalArithAllowInf(s: []const u8): f64? {
    let p = WpArithParser{ s: s, pos: 0, allow_div_zero: true };
    const val = p.parseExpr() ?? return null;
    p.skipWs();
    if (p.pos != s.len) return null;
    if (std.math.isNan(val)) return null;
    return val;
}

fn wpParseNumWithUnitAt(s: []const u8, start: usize): (struct { num: f64, unit: []const u8, end: usize })? {
    let i = start;
    if (i >= s.len) return null;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digit = false;
    while (i < s.len && wpIsDigit(s[i])) : (i += 1) {
        has_digit = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && wpIsDigit(s[i])) : (i += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return null;
    const num_end = i;
    const num = std.fmt.parseFloat(f64, s[start..num_end]) catch return null;
    const unit_start = i;
    while (i < s.len && (wpIsAlpha(s[i]) || s[i] == '%')) : (i += 1) {}
    return .{ num: num, unit: s[unit_start..i], end: i };
}

fn wpHasSiblingCall(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (wpStartsWithIgnoreCase(s[i..], "sibling-index")) {
            let j = i + 13;
            while (j < s.len && wpIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') return true;
        } else if (wpStartsWithIgnoreCase(s[i..], "sibling-count")) {
            let j = i + 13;
            while (j < s.len && wpIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') return true;
        }
    }
    return false;
}

fn wpReplaceSiblingCalls(alloc: std.mem.Allocator, s: []const u8, si: i32, sc: i32): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (wpStartsWithIgnoreCase(s[i..], "sibling-index")) {
            let j = i + 13;
            while (j < s.len && wpIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') {
                j += 1;
                while (j < s.len && wpIsWs(s[j])) : (j += 1) {}
                if (j < s.len && s[j] == ')') {
                    const num_s = std.fmt.allocPrint(alloc, "{d}", .{si}) catch "1";
                    out.appendSlice(num_s) catch return s;
                    i = j + 1;
                    continue;
                }
            }
        } else if (wpStartsWithIgnoreCase(s[i..], "sibling-count")) {
            let j = i + 13;
            while (j < s.len && wpIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') {
                j += 1;
                while (j < s.len && wpIsWs(s[j])) : (j += 1) {}
                if (j < s.len && s[j] == ')') {
                    const num_s = std.fmt.allocPrint(alloc, "{d}", .{sc}) catch "1";
                    out.appendSlice(num_s) catch return s;
                    i = j + 1;
                    continue;
                }
            }
        }
        out.appendByte(s[i]) catch return s;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn wpEvalAngleExprToRad(alloc: std.mem.Allocator, expr_raw: []const u8): f64? {
    let s = wpTrim(expr_raw);
    if (s.len == 0) return null;
    while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
        let d: i32 = 0;
        let wraps = true;
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            if (s[i] == '(') d += 1
            else if (s[i] == ')') {
                d -= 1;
                if (d == 0 && i + 1 < s.len) {
                    wraps = false;
                    break;
                }
            }
        }
        if (!wraps) break;
        s = wpTrim(s[1 .. s.len - 1]);
    }
    if (wpStartsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
        return wpEvalAngleExprToRad(alloc, s[5 .. s.len - 1]);
    }
    // Convert angle units to radians in-place and evaluate arithmetic
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (wpStartsWithIgnoreCase(s[i..], "calc(")) {
            out.appendByte('(') catch return null;
            i += 5;
            continue;
        }
        const ch = s[i];
        const prev_ok = (i == 0) || (!wpIsAlpha(s[i - 1]) && !wpIsDigit(s[i - 1]) && s[i - 1] != '.');
        if (prev_ok && (wpIsDigit(ch) || ch == '.')) {
            if (p := wpParseNumWithUnitAt(s, i)) {
                if (wpEqlIgnoreCase(p.unit, "deg")) {
                    const rad = p.num * std.math.pi / 180.0;
                    const ns = std.fmt.allocPrint(alloc, "{d:.12}", .{rad}) catch return null;
                    out.appendSlice(ns) catch return null;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "grad")) {
                    const rad = p.num * std.math.pi / 200.0;
                    const ns = std.fmt.allocPrint(alloc, "{d:.12}", .{rad}) catch return null;
                    out.appendSlice(ns) catch return null;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "turn")) {
                    const rad = p.num * 2.0 * std.math.pi;
                    const ns = std.fmt.allocPrint(alloc, "{d:.12}", .{rad}) catch return null;
                    out.appendSlice(ns) catch return null;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "rad")) {
                    const ns = std.fmt.allocPrint(alloc, "{d:.12}", .{p.num}) catch return null;
                    out.appendSlice(ns) catch return null;
                    i = p.end;
                    continue;
                }
            }
        }
        out.appendByte(ch) catch return null;
        i += 1;
    }
    return wpEvalArith(out.items);
}

fn wpEvalTrigCallsWithAngles(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    let cur = raw;
    let pass: i32 = 0;
    while (pass < 4) : (pass += 1) {
        let out = OwnedBytes.init(alloc);
        let changed = false;
        let i: usize = 0;
        while (i < cur.len) {
            const prev_ok = (i == 0) || (!wpIsAlpha(cur[i - 1]) && !wpIsDigit(cur[i - 1]) && cur[i - 1] != '_' && cur[i - 1] != '-');
            let kind: u8 = 0;
            if (prev_ok) {
                if (wpStartsWithIgnoreCase(cur[i..], "sin(")) kind = 1
                else if (wpStartsWithIgnoreCase(cur[i..], "cos(")) kind = 2
                else if (wpStartsWithIgnoreCase(cur[i..], "tan(")) kind = 3;
            }
            if (kind != 0) {
                let j = i + 4;
                let depth: i32 = 1;
                while (j < cur.len && depth > 0) : (j += 1) {
                    if (cur[j] == '(') depth += 1
                    else if (cur[j] == ')') depth -= 1;
                }
                if (depth == 0) {
                    const inner = cur[i + 4 .. j - 1];
                    if (rad := wpEvalAngleExprToRad(alloc, inner)) {
                        let val: f64 = if (kind == 1) @sin(rad) else if (kind == 2) @cos(rad) else @tan(rad);
                        if (@abs(val) < 1.0e-12) val = 0.0;
                        const ns = wpFmtNum6(alloc, val);
                        out.appendSlice(ns) catch return cur;
                        changed = true;
                        i = j;
                        continue;
                    }
                }
            }
            out.appendByte(cur[i]) catch return cur;
            i += 1;
        }
        if (!changed) break;
        cur = out.toOwnedSlice() catch "";
    }
    return cur;
}

fn wpSimplifyMulDivTerm(alloc: std.mem.Allocator, term_raw: []const u8): []const u8 {
    let s = wpTrim(term_raw);
    let pass: i32 = 0;
    while (pass < 4) : (pass += 1) {
        let changed = false;
        // Find top-level * or /
        let depth: i32 = 0;
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            if (s[i] == '(') depth += 1
            else if (s[i] == ')') {
                if (depth > 0) depth -= 1;
            } else if (depth == 0 && (s[i] == '*' || s[i] == '/') && i > 0) {
                const lhs = wpTrim(s[0..i]);
                const rhs = wpTrim(s[i + 1 ..]);
                if (la := wpParseNumWithUnitAt(lhs, 0)) {
                    if (la.end == lhs.len) {
                        if (rb := wpParseNumWithUnitAt(rhs, 0)) {
                            if (rb.end == rhs.len) {
                                if (s[i] == '*' && (la.unit.len == 0 || rb.unit.len == 0)) {
                                    const val = la.num * rb.num;
                                    const u = if (la.unit.len > 0) la.unit else rb.unit;
                                    s = std.fmt.allocPrint(alloc, "{s}{s}", .{ wpFmtNum6(alloc, val), u }) catch s;
                                    changed = true;
                                    break;
                                } else if (s[i] == '/' && rb.unit.len == 0 && rb.num != 0.0) {
                                    const val = la.num / rb.num;
                                    s = std.fmt.allocPrint(alloc, "{s}{s}", .{ wpFmtNum6(alloc, val), la.unit }) catch s;
                                    changed = true;
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        }
        if (!changed) break;
    }
    return s;
}

fn wpSimplifySingleCalcInner(alloc: std.mem.Allocator, inner_raw: []const u8): []const u8 {
    let s = wpTrim(wpEvalTrigCallsWithAngles(alloc, inner_raw));
    // Pure unitless arithmetic (e.g. "(2 - 1) / (3 - 1)" or "(4 + 2)/4")
    if (v := wpEvalArith(s)) {
        return wpFmtNum6(alloc, v);
    }
    // Single product/quotient
    s = wpSimplifyMulDivTerm(alloc, s);
    // Split top-level + / - terms, simplify each multiplicative sub-term, and combine like units
    let depth: i32 = 0;
    let split_idx: usize? = null;
    let split_op: u8 = '+';
    let i: usize = 1;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') depth += 1
        else if (s[i] == ')') {
            if (depth > 0) depth -= 1;
        } else if (depth == 0 && (s[i] == '+' || s[i] == '-') && wpIsWs(s[i - 1]) && i + 1 < s.len && wpIsWs(s[i + 1])) {
            split_idx = i;
            split_op = s[i];
            break;
        }
    }
    if (si := split_idx) {
        const lhs = wpSimplifyMulDivTerm(alloc, s[0..si]);
        const rhs = wpSimplifyMulDivTerm(alloc, s[si + 1 ..]);
        if (la := wpParseNumWithUnitAt(lhs, 0)) {
            if (la.end == lhs.len) {
                if (rb := wpParseNumWithUnitAt(rhs, 0)) {
                    if (rb.end == rhs.len) {
                        let out_buf = OwnedBytes.init(alloc);
                        if (wpEqlIgnoreCase(la.unit, rb.unit)) {
                            const val = if (split_op == '+') la.num + rb.num else la.num - rb.num;
                            const num_s = wpFmtNum6(alloc, val);
                            out_buf.appendSlice(num_s) catch return inner_raw;
                            out_buf.appendSlice(la.unit) catch return inner_raw;
                            return out_buf.toOwnedSlice() catch "";
                        }
                        // Normalize "A + -B" -> "A - B" and "A - -B" -> "A + B"
                        out_buf.appendSlice("calc(") catch return inner_raw;
                        out_buf.appendSlice(lhs) catch return inner_raw;
                        if (rb.num < 0.0) {
                            out_buf.appendSlice(if (split_op == '+') " - " else " + ") catch return inner_raw;
                            out_buf.appendSlice(wpFmtNum6(alloc, -rb.num)) catch return inner_raw;
                            out_buf.appendSlice(rb.unit) catch return inner_raw;
                        } else {
                            out_buf.appendSlice(if (split_op == '+') " + " else " - ") catch return inner_raw;
                            out_buf.appendSlice(rhs) catch return inner_raw;
                        }
                        out_buf.appendByte(')') catch return inner_raw;
                        return out_buf.toOwnedSlice() catch "";
                    }
                }
            }
        }
    }
    if (p := wpParseNumWithUnitAt(s, 0)) {
        if (p.end == s.len) {
            let out_buf = OwnedBytes.init(alloc);
            out_buf.appendSlice(s) catch return inner_raw;
            return out_buf.toOwnedSlice() catch "";
        }
    }
    let calc_buf = OwnedBytes.init(alloc);
    calc_buf.appendSlice("calc(") catch return inner_raw;
    calc_buf.appendSlice(s) catch return inner_raw;
    calc_buf.appendByte(')') catch return inner_raw;
    return calc_buf.toOwnedSlice() catch "";
}

fn wpSimplifySibCalc(alloc: std.mem.Allocator, str: []const u8): []const u8 {
    let cur = wpEvalTrigCallsWithAngles(alloc, str);
    let pass: i32 = 0;
    while (pass < 6) : (pass += 1) {
        cur = wpEvalTrigCallsWithAngles(alloc, cur);
        let out = OwnedBytes.init(alloc);
        let i: usize = 0;
        while (i < cur.len) {
            if (wpStartsWithIgnoreCase(cur[i..], "calc(")) {
                let j = i + 5;
                let depth: i32 = 1;
                let has_nested_fn = false;
                while (j < cur.len && depth > 0) : (j += 1) {
                    if (cur[j] == '(') {
                        if (j > i + 5 && wpIsAlpha(cur[j - 1])) has_nested_fn = true;
                        depth += 1;
                    } else if (cur[j] == ')') {
                        depth -= 1;
                    }
                }
                if (!has_nested_fn && depth == 0) {
                    const inner = cur[i + 5 .. j - 1];
                    const simplified = wpSimplifySingleCalcInner(alloc, inner);
                    out.appendSlice(simplified) catch return cur;
                    i = j;
                    continue;
                }
            }
            out.appendByte(cur[i]) catch return cur;
            i += 1;
        }
        const out_owned = out.toOwnedSlice() catch return cur;
        const next_s = wpEvalTrigCallsWithAngles(alloc, out_owned);
        if (std.mem.eql(u8, next_s, cur)) break;
        cur = next_s;
    }
    return cur;
}

fn wpResolveContainerW(wctx: WpCtx, el: JSValue): f64 {
    let cur = wpGetParentEl(wctx.ctx, el);
    while (wpIsObj(cur)) {
        const p_map = wpCollectRawComputedMapReadonly(wctx, cur, "");
        defer JS_FreeValue(wctx.ctx, p_map);
        let ct = wpMapGet(wctx, p_map, "container-type");
        if (ct.len == 0) {
            ct = wpGetComputedPropNative(wctx, cur, "container-type");
        }
        const ct_low = wpToLowerAlloc(wctx.alloc, ct);
        if (std.mem.indexOf(u8, ct_low, "inline-size") != null || std.mem.eql(u8, ct_low, "size")) {
            const w = wpMapGet(wctx, p_map, "width");
            const wt = wpTrim(w);
            if (wpIsPlainPx(wt)) {
                if (v := std.fmt.parseFloat(f64, wt[0 .. wt.len - 2]) catch null) {
                    JS_FreeValue(wctx.ctx, cur);
                    return v;
                }
            }
        }
        const next = wpGetParentEl(wctx.ctx, cur);
        JS_FreeValue(wctx.ctx, cur);
        cur = next;
    }
    JS_FreeValue(wctx.ctx, cur);
    return 800.0;
}

fn wpReplaceSignUnitTokens(alloc: std.mem.Allocator, inner: []const u8, cw: f64, fs: f64, root_fs: f64): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < inner.len) {
        const ch = inner[i];
        const prev_ok = (i == 0) || (!wpIsAlpha(inner[i - 1]) && !wpIsDigit(inner[i - 1]) && inner[i - 1] != '.');
        if (prev_ok && (wpIsDigit(ch) || ch == '.' || ch == '+' || ch == '-')) {
            if (p := wpParseNumWithUnitAt(inner, i)) {
                if (p.unit.len > 0) {
                    let mult: f64? = null;
                    if (wpEqlIgnoreCase(p.unit, "cqw")) mult = cw / 100.0
                    else if (wpEqlIgnoreCase(p.unit, "px")) mult = 1.0
                    else if (wpEqlIgnoreCase(p.unit, "rem")) mult = root_fs
                    else if (wpEqlIgnoreCase(p.unit, "em")) mult = fs
                    else if (wpEqlIgnoreCase(p.unit, "cm")) mult = 96.0 / 2.54
                    else if (wpEqlIgnoreCase(p.unit, "mm")) mult = 96.0 / 25.4
                    else if (wpEqlIgnoreCase(p.unit, "q")) mult = 96.0 / 101.6
                    else if (wpEqlIgnoreCase(p.unit, "in")) mult = 96.0
                    else if (wpEqlIgnoreCase(p.unit, "pt")) mult = 96.0 / 72.0
                    else if (wpEqlIgnoreCase(p.unit, "pc")) mult = 16.0
                    else if (wpEqlIgnoreCase(p.unit, "deg")) mult = 1.0
                    else if (wpEqlIgnoreCase(p.unit, "rad")) mult = 180.0 / std.math.pi
                    else if (wpEqlIgnoreCase(p.unit, "grad")) mult = 0.9
                    else if (wpEqlIgnoreCase(p.unit, "turn")) mult = 360.0;
                    if (m := mult) {
                        const val_s = std.fmt.allocPrint(alloc, "{d}", .{p.num * m}) catch "0";
                        out.appendSlice(val_s) catch return inner;
                        i = p.end;
                        continue;
                    }
                }
            }
        }
        out.appendByte(ch) catch return inner;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn wpGetRootFontSize(wctx: WpCtx, el: JSValue, fallback_fs: f64): f64 {
    const doc = wpGetPropStr(wctx.ctx, el, "ownerDocument");
    defer JS_FreeValue(wctx.ctx, doc);
    if (!wpIsObj(doc)) return fallback_fs;
    const root_el = wpGetPropStr(wctx.ctx, doc, "documentElement");
    defer JS_FreeValue(wctx.ctx, root_el);
    if (!wpIsObj(root_el) || wpSameJs(root_el, el)) return fallback_fs;
    const gcs = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "getComputedStyle");
    defer JS_FreeValue(wctx.ctx, gcs);
    if (!JS_IsFunction(wctx.ctx, gcs)) return fallback_fs;
    let args: [1]JSValue = [root_el];
    const cs = JS_Call(wctx.ctx, gcs, wctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(cs)) {
        wpClearEx(wctx.ctx);
        return fallback_fs;
    }
    defer JS_FreeValue(wctx.ctx, cs);
    const fs_str = wpGetStrProp(wctx, cs, "fontSize");
    if (fs_str.len == 0) return fallback_fs;
    const t = wpTrim(fs_str);
    if (p := wpParseNumWithUnitAt(t, 0)) {
        if (p.num > 0.0) return p.num;
    }
    return fallback_fs;
}

const WpSibInfo = struct {
    si: i32,
    sc: i32,
};

fn wpGetSiblingIndexCount(wctx: WpCtx, el: JSValue): WpSibInfo {
    let si: i32 = 1;
    let sc: i32 = 1;
    if (!wpIsObj(el)) return WpSibInfo{ si: si, sc: sc };
    const pn = wpGetPropStr(wctx.ctx, el, "parentNode");
    defer JS_FreeValue(wctx.ctx, pn);
    if (!wpIsObj(pn)) return WpSibInfo{ si: si, sc: sc };
    const pn_type = wpGetIntProp(wctx.ctx, pn, "nodeType", 0);
    if (pn_type != 11) {
        const ch = wpGetPropStr(wctx.ctx, pn, "children");
        defer JS_FreeValue(wctx.ctx, ch);
        if (wpIsObj(ch)) {
            const len_i = wpGetIntProp(wctx.ctx, ch, "length", 0);
            if (len_i > 0) {
                sc = len_i;
                let k: i32 = 0;
                while (k < len_i) : (k += 1) {
                    const item = JS_GetPropertyUint32(wctx.ctx, ch, @as(u32, @intCast(k)));
                    defer JS_FreeValue(wctx.ctx, item);
                    if (wpSameJs(item, el)) {
                        si = k + 1;
                        break;
                    }
                }
                return WpSibInfo{ si: si, sc: sc };
            }
        }
    }
    const cns = wpGetPropStr(wctx.ctx, pn, "childNodes");
    defer JS_FreeValue(wctx.ctx, cns);
    if (wpIsObj(cns)) {
        const len_i = wpGetIntProp(wctx.ctx, cns, "length", 0);
        if (len_i > 0) {
            let elem_count: i32 = 0;
            let k: i32 = 0;
            while (k < len_i) : (k += 1) {
                const item = JS_GetPropertyUint32(wctx.ctx, cns, @as(u32, @intCast(k)));
                defer JS_FreeValue(wctx.ctx, item);
                if (wpIsObj(item) && wpGetIntProp(wctx.ctx, item, "nodeType", 0) == 1) {
                    elem_count += 1;
                    if (wpSameJs(item, el)) si = elem_count;
                }
            }
            if (elem_count > 0) sc = elem_count;
        }
    }
    return WpSibInfo{ si: si, sc: sc };
}

fn wpEvalSignCalls(wctx: WpCtx, raw_expr: []const u8, el: JSValue): []const u8 {
    let cur = raw_expr;
    if (wpHasSiblingCall(cur)) {
        const info = wpGetSiblingIndexCount(wctx, el);
        cur = wpReplaceSiblingCalls(wctx.alloc, cur, info.si, info.sc);
    }
    if (!wpContainsIgnoreCase(cur, "sign(")) return cur;
    const cw = wpResolveContainerW(wctx, el);
    const fs_raw = wpMapGet(wctx, wctx.computed_map, "font-size");
    let fs: f64 = 16.0;
    if (p := wpParseNumWithUnitAt(wpTrim(fs_raw), 0)) {
        if (p.num > 0.0) fs = p.num;
    }
    const root_fs = wpGetRootFontSize(wctx, el, fs);

    return wpEvalSignCallsInner(wctx, cur, cw, fs, root_fs);
}

fn wpEvalSignCallsInner(wctx: WpCtx, cur: []const u8, cw: f64, fs: f64, root_fs: f64): []const u8 {
    if (!wpContainsIgnoreCase(cur, "sign(")) return cur;
    let out = OwnedBytes.init(wctx.alloc);
    let i: usize = 0;
    while (i < cur.len) {
        const left_ok = i == 0 || (!wpIsAlpha(cur[i - 1]) && !wpIsDigit(cur[i - 1]) && cur[i - 1] != '-');
        if (left_ok && wpStartsWithIgnoreCase(cur[i..], "sign(")) {
            let depth: usize = 1;
            let j: usize = i + 5;
            while (j < cur.len && depth > 0) : (j += 1) {
                if (cur[j] == '(') depth += 1
                else if (cur[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const inner = cur[i + 5 .. j - 1];
                const inner_eval = wpEvalSignCallsInner(wctx, inner, cw, fs, root_fs);
                const rep = wpReplaceSignUnitTokens(wctx.alloc, inner_eval, cw, fs, root_fs);
                if (v := wpEvalArithAllowInf(rep)) {
                    const sign_s: []const u8 = if (v > 0.0) "1" else if (v < 0.0) "-1" else if (v == 0.0 && std.math.signbit(v)) "-0" else "0";
                    out.appendSlice(sign_s) catch return cur;
                    i = j;
                    continue;
                }
            }
        }
        out.appendByte(cur[i]) catch return cur;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

// =========================================================================
// 4. Color Scheme, Gradients & Min/Max Sizing Helpers
// =========================================================================

fn wpIsValidIdent(s: []const u8): bool {
    if (s.len == 0) return false;
    const c0 = s[0];
    if (!wpIsAlpha(c0) && c0 != '_' && c0 != '-') return false;
    let i: usize = 1;
    while (i < s.len) : (i += 1) {
        if (!wpIsIdentChar(s[i])) return false;
    }
    return true;
}

fn wpEvalMetaColorSchemeEl(wctx: WpCtx, cur: JSValue): i8 {
    if (!wpIsObj(cur) || wpGetIntProp(wctx.ctx, cur, "nodeType", 0) != 1) return 0;
    const tag_v = wpGetPropStr(wctx.ctx, cur, "tagName");
    const is_meta = if (wpIsObj(tag_v) || wpIsNullOrUndef(tag_v)) false else wpEqlIgnoreCase(wpJsToStr(wctx, tag_v), "meta");
    JS_FreeValue(wctx.ctx, tag_v);
    if (!is_meta) return 0;
    const get_attr = wpGetPropStr(wctx.ctx, cur, "getAttribute");
    defer JS_FreeValue(wctx.ctx, get_attr);
    if (!JS_IsFunction(wctx.ctx, get_attr)) return 0;
    const j_name = jsNewString(wctx.ctx, "name");
    defer JS_FreeValue(wctx.ctx, j_name);
    let na_args: [1]JSValue = [j_name];
    const na_v = JS_Call(wctx.ctx, get_attr, cur, 1, unsafe { @ptrCast(&na_args[0]) });
    if (jsIsException(na_v)) {
        wpClearEx(wctx.ctx);
        return 0;
    }
    const name_attr = wpToLowerAlloc(wctx.alloc, wpTrim(wpJsToStr(wctx, na_v)));
    JS_FreeValue(wctx.ctx, na_v);
    if (!std.mem.eql(u8, name_attr, "color-scheme")) return 0;
    let has_c = true;
    const has_attr = wpGetPropStr(wctx.ctx, cur, "hasAttribute");
    defer JS_FreeValue(wctx.ctx, has_attr);
    if (JS_IsFunction(wctx.ctx, has_attr)) {
        const j_cnt = jsNewString(wctx.ctx, "content");
        defer JS_FreeValue(wctx.ctx, j_cnt);
        let ha_args: [1]JSValue = [j_cnt];
        const ha_v = JS_Call(wctx.ctx, has_attr, cur, 1, unsafe { @ptrCast(&ha_args[0]) });
        if (jsIsException(ha_v)) {
            wpClearEx(wctx.ctx);
            has_c = false;
        } else {
            has_c = JS_ToBool(wctx.ctx, ha_v) > 0;
            JS_FreeValue(wctx.ctx, ha_v);
        }
    }
    if (!has_c) return 0;
    const j_cnt2 = jsNewString(wctx.ctx, "content");
    defer JS_FreeValue(wctx.ctx, j_cnt2);
    let ca_args: [1]JSValue = [j_cnt2];
    const ca_v = JS_Call(wctx.ctx, get_attr, cur, 1, unsafe { @ptrCast(&ca_args[0]) });
    if (jsIsException(ca_v)) {
        wpClearEx(wctx.ctx);
        return 0;
    }
    defer JS_FreeValue(wctx.ctx, ca_v);
    if (wpIsNullOrUndef(ca_v)) return 0;
    const content = wpToLowerAlloc(wctx.alloc, wpTrim(wpJsToStr(wctx, ca_v)));
    if (content.len == 0) return 0;
    const toks = wpSplitWs(wctx.alloc, content);
    if (toks.len == 0) return 0;
    let valid = true;
    let has_only = false;
    let has_normal = false;
    let has_light = false;
    let has_dark = false;
    let scheme_count: usize = 0;
    let j: usize = 0;
    while (j < toks.len) : (j += 1) {
        const t = toks[j];
        if (!wpIsValidIdent(t)) {
            valid = false;
            break;
        }
        if (std.mem.eql(u8, t, "normal")) has_normal = true
        else if (std.mem.eql(u8, t, "only")) has_only = true
        else {
            scheme_count += 1;
            if (std.mem.eql(u8, t, "light")) has_light = true;
            if (std.mem.eql(u8, t, "dark")) has_dark = true;
        }
    }
    if (valid && !(has_normal && toks.len > 1) && !(has_only && scheme_count == 0)) {
        if (has_normal) return 1;
        if (has_light) return 1;
        if (has_dark) return 2;
        return 1;
    }
    return 0;
}

fn wpScanChildNodesMetaColorScheme(wctx: WpCtx, container: JSValue, max_nodes: i32): i8 {
    if (!wpIsObj(container)) return 0;
    const cns = wpGetPropStr(wctx.ctx, container, "childNodes");
    defer JS_FreeValue(wctx.ctx, cns);
    if (!wpIsObj(cns)) return 0;
    let len_i = wpGetIntProp(wctx.ctx, cns, "length", 0);
    if (len_i > max_nodes) len_i = max_nodes;
    let i: i32 = 0;
    while (i < len_i) : (i += 1) {
        const child = JS_GetPropertyUint32(wctx.ctx, cns, @as(u32, @intCast(i)));
        const res = wpEvalMetaColorSchemeEl(wctx, child);
        JS_FreeValue(wctx.ctx, child);
        if (res != 0) return res;
    }
    return 0;
}

fn wpGetDocumentMetaColorScheme(wctx: WpCtx): []const u8 {
    let doc = wpGetPropStr(wctx.ctx, wctx.element, "ownerDocument");
    if (!wpIsObj(doc)) {
        JS_FreeValue(wctx.ctx, doc);
        doc = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "document");
    }
    defer JS_FreeValue(wctx.ctx, doc);
    if (!wpIsObj(doc)) return "light";
    // Scan <head>.childNodes directly (and direct children of <html> as fallback)
    // instead of walking the whole DOM via firstElementChild/nextElementSibling,
    // which rebuilds HTMLCollection internally and turns getComputedStyle() into O(N^2)/O(N^3).
    // Reading childNodes live also keeps dynamic meta.content / setAttribute updates accurate.
    const head_el = wpGetPropStr(wctx.ctx, doc, "head");
    defer JS_FreeValue(wctx.ctx, head_el);
    if (wpIsObj(head_el)) {
        const r = wpScanChildNodesMetaColorScheme(wctx, head_el, 4096);
        if (r == 2) return "dark";
        if (r == 1) return "light";
    }
    const root_el = wpGetPropStr(wctx.ctx, doc, "documentElement");
    defer JS_FreeValue(wctx.ctx, root_el);
    if (wpIsObj(root_el)) {
        const r = wpScanChildNodesMetaColorScheme(wctx, root_el, 256);
        if (r == 2) return "dark";
        if (r == 1) return "light";
    }
    return "light";
}

fn wpGetDocumentPreferredColorScheme(wctx: WpCtx): []const u8 {
    let doc = jsUndefined();
    if (wpIsObj(wctx.element)) {
        doc = wpGetPropStr(wctx.ctx, wctx.element, "ownerDocument");
    }
    if (!wpIsObj(doc)) {
        JS_FreeValue(wctx.ctx, doc);
        doc = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "document");
    }
    defer JS_FreeValue(wctx.ctx, doc);
    if (wpIsObj(doc)) {
        const win = wpGetPropStr(wctx.ctx, doc, "defaultView");
        defer JS_FreeValue(wctx.ctx, win);
        if (wpIsObj(win)) {
            const mm = wpGetPropStr(wctx.ctx, win, "matchMedia");
            defer JS_FreeValue(wctx.ctx, mm);
            if (JS_IsFunction(wctx.ctx, mm)) {
                const j_q = jsNewString(wctx.ctx, "(prefers-color-scheme: dark)");
                defer JS_FreeValue(wctx.ctx, j_q);
                let mm_args: [1]JSValue = [j_q];
                const mql = JS_Call(wctx.ctx, mm, win, 1, unsafe { @ptrCast(&mm_args[0]) });
                if (jsIsException(mql)) {
                    wpClearEx(wctx.ctx);
                } else {
                    defer JS_FreeValue(wctx.ctx, mql);
                    if (wpIsObj(mql)) {
                        const mv = wpGetPropStr(wctx.ctx, mql, "matches");
                        defer JS_FreeValue(wctx.ctx, mv);
                        if (!wpIsNullOrUndef(mv)) {
                            return if (JS_ToBool(wctx.ctx, mv) != 0) "dark" else "light";
                        }
                    }
                }
            }
        }
    }
    return wpGetDocumentMetaColorScheme(wctx);
}

fn wpResolveElementUsedColorScheme(wctx: WpCtx): []const u8 {
    const raw = wpMapGet(wctx, wctx.computed_map, "color-scheme");
    const cs_raw = wpToLowerAlloc(wctx.alloc, wpTrim(if (raw.len > 0) raw else "normal"));
    if (cs_raw.len == 0 ||
        std.mem.eql(u8, cs_raw, "normal") ||
        std.mem.eql(u8, cs_raw, "initial") ||
        std.mem.eql(u8, cs_raw, "unset") ||
        std.mem.eql(u8, cs_raw, "revert") ||
        std.mem.eql(u8, cs_raw, "revert-layer"))
    {
        return wpGetDocumentMetaColorScheme(wctx);
    }
    const toks = wpSplitWs(wctx.alloc, cs_raw);
    let has_light = false;
    let has_dark = false;
    let i: usize = 0;
    while (i < toks.len) : (i += 1) {
        if (std.mem.eql(u8, toks[i], "light")) has_light = true;
        if (std.mem.eql(u8, toks[i], "dark")) has_dark = true;
    }
    if (has_dark && !has_light) return "dark";
    if (has_light && !has_dark) return "light";
    if (has_light && has_dark) return wpGetDocumentPreferredColorScheme(wctx);
    return wpGetDocumentMetaColorScheme(wctx);
}

fn wpExpandLightDarkAll(alloc: std.mem.Allocator, is_dark: bool, val: []const u8, depth_guard: u32): []const u8 {
    if (depth_guard >= 16) return val;
    const trimmed = wpTrim(val);
    if (!wpContainsIgnoreCase(trimmed, "light-dark(")) return val;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    let changed = false;
    while (i < trimmed.len) {
        if (i + 11 <= trimmed.len && wpStartsWithIgnoreCase(trimmed[i..], "light-dark(") && (i == 0 || !wpIsIdentChar(trimmed[i - 1]))) {
            let j: usize = i + 11;
            let pdepth: i32 = 1;
            let split_idx: usize? = null;
            let comma_cnt: usize = 0;
            let close_idx: usize? = null;
            while (j < trimmed.len) : (j += 1) {
                const ch = trimmed[j];
                if (ch == '(') {
                    pdepth += 1;
                } else if (ch == ')') {
                    pdepth -= 1;
                    if (pdepth == 0) {
                        close_idx = j;
                        break;
                    }
                } else if (ch == ',' && pdepth == 1) {
                    if (comma_cnt == 0) split_idx = j;
                    comma_cnt += 1;
                }
            }
            if (cidx := close_idx) {
                if (sidx := split_idx) {
                    if (comma_cnt == 1) {
                        const light_arg = wpTrim(trimmed[i + 11 .. sidx]);
                        const dark_arg = wpTrim(trimmed[sidx + 1 .. cidx]);
                        const chosen = if (is_dark) dark_arg else light_arg;
                        const expanded = wpExpandLightDarkAll(alloc, is_dark, chosen, depth_guard + 1);
                        out.appendSlice(expanded) catch return val;
                        changed = true;
                        i = cidx + 1;
                        continue;
                    }
                }
            }
        }
        out.appendByte(trimmed[i]) catch return val;
        i += 1;
    }
    return if (changed) (out.toOwnedSlice() catch "") else val;
}

fn wpResolveSysColorForScheme(wctx: WpCtx, is_dark: bool, val: []const u8): []const u8 {
    const expanded = wpExpandLightDarkAll(wctx.alloc, is_dark, val, 0);
    if (!is_dark) return expanded;
    const low = wpToLowerAlloc(wctx.alloc, wpTrim(expanded));
    if (std.mem.eql(u8, low, "canvas")) return "rgb(18, 18, 18)";
    if (std.mem.eql(u8, low, "canvastext")) return "rgb(255, 255, 255)";
    if (std.mem.eql(u8, low, "buttontext")) return "rgb(255, 255, 255)";
    if (std.mem.eql(u8, low, "buttonface")) return "rgb(59, 59, 59)";
    if (std.mem.eql(u8, low, "field")) return "rgb(59, 59, 59)";
    if (std.mem.eql(u8, low, "fieldtext")) return "rgb(255, 255, 255)";
    if (std.mem.eql(u8, low, "marktext")) return "rgb(0, 0, 0)";
    return expanded;
}

fn wpNormCol(wctx: WpCtx, is_dark: bool, val: []const u8): []const u8 {
    const sv = wpResolveSysColorForScheme(wctx, is_dark, val);
    const inp = if (wpContainsIgnoreCase(sv, "sign(")) wpEvalSignCalls(wctx, sv, wctx.element) else sv;
    const out = wpNormalizeSingleColor(wctx, inp);
    return unsafe { wctx.alloc.dupe(u8, out) } catch "";
}

fn wpIsRectColorSpace(s: []const u8): bool {
    return std.mem.eql(u8, s, "srgb") ||
        std.mem.eql(u8, s, "srgb-linear") ||
        std.mem.eql(u8, s, "display-p3") ||
        std.mem.eql(u8, s, "a98-rgb") ||
        std.mem.eql(u8, s, "prophoto-rgb") ||
        std.mem.eql(u8, s, "rec2020") ||
        std.mem.eql(u8, s, "lab") ||
        std.mem.eql(u8, s, "oklab") ||
        std.mem.eql(u8, s, "xyz") ||
        std.mem.eql(u8, s, "xyz-d50") ||
        std.mem.eql(u8, s, "xyz-d65");
}

fn wpIsPolarColorSpace(s: []const u8): bool {
    return std.mem.eql(u8, s, "hsl") ||
        std.mem.eql(u8, s, "hwb") ||
        std.mem.eql(u8, s, "lch") ||
        std.mem.eql(u8, s, "oklch");
}

fn wpIsHueMethod(s: []const u8): bool {
    return std.mem.eql(u8, s, "shorter") ||
        std.mem.eql(u8, s, "longer") ||
        std.mem.eql(u8, s, "increasing") ||
        std.mem.eql(u8, s, "decreasing");
}

fn wpReplaceTimeUnitsForArith(alloc: std.mem.Allocator, expr: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < expr.len) {
        const ch = expr[i];
        const prev_ok = (i == 0) || (!wpIsAlpha(expr[i - 1]) && !wpIsDigit(expr[i - 1]) && expr[i - 1] != '.');
        if (prev_ok && (wpIsDigit(ch) || ch == '.' || ch == '+' || ch == '-')) {
            if (p := wpParseNumWithUnitAt(expr, i)) {
                if (wpEqlIgnoreCase(p.unit, "s")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num}) catch "0";
                    out.appendSlice(s) catch return expr;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "ms")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num / 1000.0}) catch "0";
                    out.appendSlice(s) catch return expr;
                    i = p.end;
                    continue;
                }
            }
        }
        out.appendByte(ch) catch return expr;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn wpReplaceResolutionUnitsForArith(alloc: std.mem.Allocator, expr: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < expr.len) {
        const ch = expr[i];
        const prev_ok = (i == 0) || (!wpIsAlpha(expr[i - 1]) && !wpIsDigit(expr[i - 1]) && expr[i - 1] != '.');
        if (prev_ok && (wpIsDigit(ch) || ch == '.' || ch == '+' || ch == '-')) {
            if (p := wpParseNumWithUnitAt(expr, i)) {
                if (wpEqlIgnoreCase(p.unit, "dppx") || wpEqlIgnoreCase(p.unit, "x")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num}) catch "0";
                    out.appendSlice(s) catch return expr;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "dpi")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num / 96.0}) catch "0";
                    out.appendSlice(s) catch return expr;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "dpcm")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{(p.num * 2.54) / 96.0}) catch "0";
                    out.appendSlice(s) catch return expr;
                    i = p.end;
                    continue;
                }
            }
        }
        out.appendByte(ch) catch return expr;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn wpReplaceAngleUnitsForArith(alloc: std.mem.Allocator, expr: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < expr.len) {
        const ch = expr[i];
        const prev_ok = (i == 0) || (!wpIsAlpha(expr[i - 1]) && !wpIsDigit(expr[i - 1]) && expr[i - 1] != '.');
        if (prev_ok && (wpIsDigit(ch) || ch == '.' || ch == '+' || ch == '-')) {
            if (p := wpParseNumWithUnitAt(expr, i)) {
                if (wpEqlIgnoreCase(p.unit, "deg")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num}) catch "0";
                    out.appendSlice(s) catch return expr;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "grad")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num * 0.9}) catch "0";
                    out.appendSlice(s) catch return expr;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "rad")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num * 180.0 / std.math.pi}) catch "0";
                    out.appendSlice(s) catch return expr;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "turn")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num * 360.0}) catch "0";
                    out.appendSlice(s) catch return expr;
                    i = p.end;
                    continue;
                }
            }
        }
        out.appendByte(ch) catch return expr;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn wpEvalGradientAng(alloc: std.mem.Allocator, tok: []const u8): []const u8 {
    const tl = wpToLowerAlloc(alloc, tok);
    if (wpStartsWithIgnoreCase(tl, "calc(") && tl[tl.len - 1] == ')') {
        const inner = tl[5 .. tl.len - 1];
        const rep = wpReplaceAngleUnitsForArith(alloc, inner);
        if (v := wpEvalArith(rep)) {
            const rounded = @round(v * 10000.0) / 10000.0;
            const s = wpFmtNum6(alloc, rounded);
            return std.fmt.allocPrint(alloc, "{s}deg", .{s}) catch tl;
        }
    }
    if (p := wpParseNumWithUnitAt(tl, 0)) {
        if (p.end == tl.len && (std.mem.eql(u8, p.unit, "turn") || std.mem.eql(u8, p.unit, "grad") || std.mem.eql(u8, p.unit, "rad"))) {
            const deg = if (std.mem.eql(u8, p.unit, "turn")) p.num * 360.0
            else if (std.mem.eql(u8, p.unit, "grad")) p.num * 0.9
            else p.num * 180.0 / std.math.pi;
            return std.fmt.allocPrint(alloc, "{s}deg", .{wpFmtPrecision6(alloc, deg)}) catch tl;
        }
    }
    return tl;
}

fn wpReplacePctEmPxForArith(alloc: std.mem.Allocator, inn: []const u8, pv: f64, xv: f64, font_size: f64): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < inn.len) {
        const ch = inn[i];
        const prev_ok = (i == 0) || (!wpIsAlpha(inn[i - 1]) && !wpIsDigit(inn[i - 1]) && inn[i - 1] != '.');
        if (prev_ok && (wpIsDigit(ch) || ch == '.' || ch == '+' || ch == '-')) {
            if (p := wpParseNumWithUnitAt(inn, i)) {
                if (std.mem.eql(u8, p.unit, "%")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num * pv}) catch "0";
                    out.appendSlice(s) catch return inn;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "em")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num * font_size * xv}) catch "0";
                    out.appendSlice(s) catch return inn;
                    i = p.end;
                    continue;
                } else if (wpEqlIgnoreCase(p.unit, "px")) {
                    const s = std.fmt.allocPrint(alloc, "{d}", .{p.num * xv}) catch "0";
                    out.appendSlice(s) catch return inn;
                    i = p.end;
                    continue;
                }
            }
        }
        out.appendByte(ch) catch return inn;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn wpHasStopLenUnit(tl: []const u8): bool {
    const units: [43][]const u8 = [
        "em", "px", "rem", "lh", "rlh", "ex", "rex", "ch", "rch", "ic", "ric",
        "cap", "rcap", "vw", "vh", "vi", "vb", "vmin", "vmax",
        "svw", "svh", "svi", "svb", "svmin", "svmax",
        "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax",
        "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax",
        "pt", "pc", "in", "cm", "mm", "q",
    ];
    let i: usize = 0;
    while (i < units.len) : (i += 1) {
        if (wpEndsWithIgnoreCase(tl, units[i])) return true;
    }
    return false;
}

fn wpEvalGradientStopPos(wctx: WpCtx, font_size: f64, tok: []const u8, non_neg: bool): []const u8 {
    const tl = wpToLowerAlloc(wctx.alloc, tok);
    if (wpStartsWithIgnoreCase(tl, "calc(") && tl[tl.len - 1] == ')') {
        if (std.mem.indexOf(u8, tl, "deg") != null ||
            std.mem.indexOf(u8, tl, "turn") != null ||
            std.mem.indexOf(u8, tl, "grad") != null ||
            std.mem.indexOf(u8, tl, "rad") != null)
        {
            return wpEvalGradientAng(wctx.alloc, tok);
        }
        const inn = tl[5 .. tl.len - 1];
        const has_pct = std.mem.indexOfScalar(u8, inn, '%') != null;
        const has_len = std.mem.indexOf(u8, inn, "px") != null ||
            std.mem.indexOf(u8, inn, "em") != null ||
            std.mem.indexOf(u8, inn, "rem") != null;
        if (has_pct && !has_len) {
            let no_pct = OwnedBytes.init(wctx.alloc);
            let k: usize = 0;
            while (k < inn.len) : (k += 1) {
                if (inn[k] != '%') no_pct.appendByte(inn[k]) catch break;
            }
            if (v := wpEvalArith(no_pct.items)) {
                return std.fmt.allocPrint(wctx.alloc, "{s}%", .{wpFmtNum6(wctx.alloc, v)}) catch tl;
            }
        } else if (has_pct && has_len) {
            const px_c = wpEvalArith(wpReplacePctEmPxForArith(wctx.alloc, inn, 0.0, 1.0, font_size));
            const pct_c = wpEvalArith(wpReplacePctEmPxForArith(wctx.alloc, inn, 1.0, 0.0, font_size));
            if (px_v := px_c) {
                if (pct_v := pct_c) {
                    const p_r = @round(pct_v * 1000000.0) / 1000000.0;
                    const x_r = @round(px_v * 1000000.0) / 1000000.0;
                    if (@abs(x_r) < 1.0e-9) return std.fmt.allocPrint(wctx.alloc, "{s}%", .{wpFmtNum6(wctx.alloc, p_r)}) catch tl;
                    if (@abs(p_r) < 1.0e-9) return wpFormatCssPx(wctx, x_r);
                    if (x_r < 0.0) {
                        return std.fmt.allocPrint(wctx.alloc, "calc({s}% - {s})", .{ wpFmtNum6(wctx.alloc, p_r), wpFormatCssPx(wctx, -x_r) }) catch tl;
                    }
                    return std.fmt.allocPrint(wctx.alloc, "calc({s}% + {s})", .{ wpFmtNum6(wctx.alloc, p_r), wpFormatCssPx(wctx, x_r) }) catch tl;
                }
            }
        } else {
            if (px := wpEvalCssLengthExpr(wctx, tl, 0.0, font_size, null)) {
                return wpFormatCssPx(wctx, if (non_neg && px < 0.0) 0.0 else px);
            }
        }
    }
    if (wpHasStopLenUnit(tl)) {
        const lh_raw_v = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "line-height")));
        let el_lh = @round(font_size * (17.0 / 16.0)) + @round(font_size * (5.0 / 16.0));
        if (wpIsPlainNumber(lh_raw_v)) {
            if (n := std.fmt.parseFloat(f64, lh_raw_v) catch null) el_lh = n * font_size;
        } else if (lh_raw_v.len > 0 && !std.mem.eql(u8, lh_raw_v, "normal")) {
            if (lp := wpEvalCssLengthExpr(wctx, lh_raw_v, font_size, font_size, null)) {
                if (!std.math.isNan(lp) && !std.math.isInf(lp)) el_lh = lp;
            }
        }
        if (px := wpEvalCssLengthExpr(wctx, tl, 0.0, font_size, el_lh)) {
            return wpFormatCssPx(wctx, if (non_neg && px < 0.0) 0.0 else px);
        }
    }
    if (wpEndsWithIgnoreCase(tl, "turn") || wpEndsWithIgnoreCase(tl, "grad") || wpEndsWithIgnoreCase(tl, "rad")) {
        return wpEvalGradientAng(wctx.alloc, tok);
    }
    return tl;
}

fn wpNormGradientAxis(wctx: WpCtx, font_size: f64, edge: []const u8, off: ([]const u8)?): []const u8 {
    const el = wpToLowerAlloc(wctx.alloc, edge);
    if (off == null) {
        if (std.mem.eql(u8, el, "left") || std.mem.eql(u8, el, "top")) return "0%";
        if (std.mem.eql(u8, el, "center")) return "50%";
        if (std.mem.eql(u8, el, "right") || std.mem.eql(u8, el, "bottom")) return "100%";
        if (wpEndsWithIgnoreCase(el, "%")) return el;
        if (px := wpEvalCssLengthExpr(wctx, el, null, font_size, null)) return wpFormatCssPx(wctx, px);
        return el;
    }
    const ol = wpToLowerAlloc(wctx.alloc, off.?);
    if (wpEndsWithIgnoreCase(ol, "%")) {
        const n = std.fmt.parseFloat(f64, ol[0 .. ol.len - 1]) catch 0.0;
        if (std.mem.eql(u8, el, "right") || std.mem.eql(u8, el, "bottom")) {
            return std.fmt.allocPrint(wctx.alloc, "{s}%", .{wpFmtNum6(wctx.alloc, 100.0 - n)}) catch ol;
        }
        return ol;
    }
    if (px := wpEvalCssLengthExpr(wctx, ol, null, font_size, null)) {
        if (std.mem.eql(u8, el, "right") || std.mem.eql(u8, el, "bottom")) {
            if (px == 0.0) return "100%";
            return std.fmt.allocPrint(wctx.alloc, "calc(100% - {s})", .{wpFormatCssPx(wctx, px)}) catch ol;
        }
        return wpFormatCssPx(wctx, px);
    }
    return ol;
}

fn wpResolveGradientAtPos(wctx: WpCtx, font_size: f64, at_pos: []const []const u8): [2][]const u8 {
    let gx: []const u8 = "50%";
    let gy: []const u8 = "50%";
    if (at_pos.len == 1) {
        const t0 = wpToLowerAlloc(wctx.alloc, at_pos[0]);
        if (std.mem.eql(u8, t0, "top") || std.mem.eql(u8, t0, "bottom")) {
            gx = "50%";
            gy = wpNormGradientAxis(wctx, font_size, at_pos[0], null);
        } else {
            gx = wpNormGradientAxis(wctx, font_size, at_pos[0], null);
            gy = "50%";
        }
    } else if (at_pos.len == 2) {
        const a = wpToLowerAlloc(wctx.alloc, at_pos[0]);
        const b = wpToLowerAlloc(wctx.alloc, at_pos[1]);
        if (std.mem.eql(u8, a, "top") || std.mem.eql(u8, a, "bottom") ||
            (std.mem.eql(u8, a, "center") && (std.mem.eql(u8, b, "left") || std.mem.eql(u8, b, "right"))))
        {
            gy = wpNormGradientAxis(wctx, font_size, at_pos[0], null);
            gx = wpNormGradientAxis(wctx, font_size, at_pos[1], null);
        } else {
            gx = wpNormGradientAxis(wctx, font_size, at_pos[0], null);
            gy = wpNormGradientAxis(wctx, font_size, at_pos[1], null);
        }
    } else if (at_pos.len == 4) {
        const e0 = wpToLowerAlloc(wctx.alloc, at_pos[0]);
        if (std.mem.eql(u8, e0, "left") || std.mem.eql(u8, e0, "right")) {
            gx = wpNormGradientAxis(wctx, font_size, at_pos[0], at_pos[1]);
            gy = wpNormGradientAxis(wctx, font_size, at_pos[2], at_pos[3]);
        } else {
            gy = wpNormGradientAxis(wctx, font_size, at_pos[0], at_pos[1]);
            gx = wpNormGradientAxis(wctx, font_size, at_pos[2], at_pos[3]);
        }
    }
    let res: [2][]const u8 = [gx, gy];
    return res;
}

fn wpIsColorFnTok(tk: []const u8): bool {
    return wpStartsWithIgnoreCase(tk, "rgb") ||
        wpStartsWithIgnoreCase(tk, "hsl") ||
        wpStartsWithIgnoreCase(tk, "hwb") ||
        wpStartsWithIgnoreCase(tk, "lab") ||
        wpStartsWithIgnoreCase(tk, "oklab") ||
        wpStartsWithIgnoreCase(tk, "lch") ||
        wpStartsWithIgnoreCase(tk, "oklch") ||
        wpStartsWithIgnoreCase(tk, "color");
}

fn wpEvalGradientComputed(wctx: WpCtx, font_size: f64, is_dark: bool, grad_raw: []const u8): []const u8 {
    const t = wpTrim(grad_raw);
    const open_idx = std.mem.indexOfScalar(u8, t, '(') orelse return grad_raw;
    if (t[t.len - 1] != ')') return grad_raw;
    const fn_name = wpToLowerAlloc(wctx.alloc, t[0..open_idx]);
    if (!std.mem.eql(u8, fn_name, "linear-gradient") &&
        !std.mem.eql(u8, fn_name, "repeating-linear-gradient") &&
        !std.mem.eql(u8, fn_name, "radial-gradient") &&
        !std.mem.eql(u8, fn_name, "repeating-radial-gradient") &&
        !std.mem.eql(u8, fn_name, "conic-gradient") &&
        !std.mem.eql(u8, fn_name, "repeating-conic-gradient"))
    {
        return grad_raw;
    }
    const inner = t[open_idx + 1 .. t.len - 1];
    let args = ManagedVec<[]const u8>.init(wctx.alloc);
    let cur = OwnedBytes.init(wctx.alloc);
    let dpt: i32 = 0;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        const ch = inner[i];
        if (ch == '(') dpt += 1
        else if (ch == ')' && dpt > 0) dpt -= 1;
        if (dpt == 0 && ch == ',') {
            args.push(wpTrim(cur.toOwnedSlice() catch return grad_raw)) catch return grad_raw;
        } else {
            cur.appendByte(ch) catch return grad_raw;
        }
    }
    const last_arg = wpTrim(cur.items);
    if (last_arg.len > 0) args.push(last_arg) catch return grad_raw;

    let has_non_legacy = false;
    let k: usize = 1;
    while (k < args.items.len) : (k += 1) {
        const a = args.items[k];
        if (wpContainsIgnoreCase(a, "lab(") ||
            wpContainsIgnoreCase(a, "oklab(") ||
            wpContainsIgnoreCase(a, "lch(") ||
            wpContainsIgnoreCase(a, "oklch(") ||
            wpContainsIgnoreCase(a, "color(") ||
            wpContainsIgnoreCase(a, "color-mix("))
        {
            has_non_legacy = true;
            break;
        }
    }

    let out_args = ManagedVec<[]const u8>.init(wctx.alloc);
    let ai: usize = 0;
    while (ai < args.items.len) : (ai += 1) {
        let toks = wpSplitTopLevelWs(wctx.alloc, args.items[ai]);
        if (toks.len == 0) continue;
        let interp_str: []const u8 = "";
        if (ai == 0) {
            let in_idx: usize? = null;
            let ti: usize = 0;
            while (ti < toks.len) : (ti += 1) {
                if (wpEqlIgnoreCase(toks[ti], "in")) {
                    in_idx = ti;
                    break;
                }
            }
            if (idx := in_idx) {
                if (idx + 1 < toks.len) {
                    const sp_l = wpToLowerAlloc(wctx.alloc, toks[idx + 1]);
                    if (wpIsRectColorSpace(sp_l)) {
                        const sp_out = if (std.mem.eql(u8, sp_l, "xyz")) "xyz-d65" else sp_l;
                        interp_str = std.fmt.allocPrint(wctx.alloc, "in {s}", .{sp_out}) catch "";
                        let rem = ManagedVec<[]const u8>.init(wctx.alloc);
                        let rj: usize = 0;
                        while (rj < toks.len) : (rj += 1) {
                            if (rj < idx || rj >= idx + 2) rem.push(toks[rj]) catch break;
                        }
                        toks = rem.toOwnedSlice() catch [];
                    } else if (wpIsPolarColorSpace(sp_l)) {
                        let end_idx = idx + 2;
                        let hue_part: []const u8 = "";
                        if (idx + 3 < toks.len &&
                            wpIsHueMethod(wpToLowerAlloc(wctx.alloc, toks[idx + 2])) &&
                            wpEqlIgnoreCase(toks[idx + 3], "hue"))
                        {
                            const hm = wpToLowerAlloc(wctx.alloc, toks[idx + 2]);
                            if (!std.mem.eql(u8, hm, "shorter")) {
                                hue_part = std.fmt.allocPrint(wctx.alloc, "{s} hue", .{hm}) catch "";
                            }
                            end_idx = idx + 4;
                        }
                        interp_str = if (hue_part.len > 0)
                            (std.fmt.allocPrint(wctx.alloc, "in {s} {s}", .{ sp_l, hue_part }) catch "")
                        else
                            (std.fmt.allocPrint(wctx.alloc, "in {s}", .{sp_l}) catch "");
                        let rem = ManagedVec<[]const u8>.init(wctx.alloc);
                        let rj: usize = 0;
                        while (rj < toks.len) : (rj += 1) {
                            if (rj < idx || rj >= end_idx) rem.push(toks[rj]) catch break;
                        }
                        toks = rem.toOwnedSlice() catch [];
                    }
                    if ((!has_non_legacy && std.mem.eql(u8, interp_str, "in srgb")) ||
                        (has_non_legacy && std.mem.eql(u8, interp_str, "in oklab")))
                    {
                        interp_str = "";
                    }
                    if (toks.len == 0) {
                        if (interp_str.len > 0) out_args.push(interp_str) catch return grad_raw;
                        continue;
                    }
                }
            }
        }

        const is_linear = std.mem.eql(u8, fn_name, "linear-gradient") || std.mem.eql(u8, fn_name, "repeating-linear-gradient");
        const is_conic = std.mem.eql(u8, fn_name, "conic-gradient") || std.mem.eql(u8, fn_name, "repeating-conic-gradient");
        const is_radial = std.mem.eql(u8, fn_name, "radial-gradient") || std.mem.eql(u8, fn_name, "repeating-radial-gradient");

        const t0_low = wpToLowerAlloc(wctx.alloc, toks[0]);
        const is_ang_tok0 = wpEndsWithIgnoreCase(t0_low, "deg") ||
            wpEndsWithIgnoreCase(t0_low, "turn") ||
            wpEndsWithIgnoreCase(t0_low, "grad") ||
            wpEndsWithIgnoreCase(t0_low, "rad") ||
            wpEndsWithIgnoreCase(t0_low, "deg)") ||
            wpEndsWithIgnoreCase(t0_low, "turn)") ||
            wpEndsWithIgnoreCase(t0_low, "grad)") ||
            wpEndsWithIgnoreCase(t0_low, "rad)");

        if (ai == 0 && is_linear && (std.mem.eql(u8, t0_low, "to") || is_ang_tok0)) {
            let lin_head: []const u8 = "";
            if (std.mem.eql(u8, t0_low, "to")) {
                if (toks.len == 3) {
                    const s1 = wpToLowerAlloc(wctx.alloc, toks[1]);
                    const s2 = wpToLowerAlloc(wctx.alloc, toks[2]);
                    if ((std.mem.eql(u8, s1, "top") || std.mem.eql(u8, s1, "bottom")) &&
                        (std.mem.eql(u8, s2, "left") || std.mem.eql(u8, s2, "right")))
                    {
                        lin_head = std.fmt.allocPrint(wctx.alloc, "to {s} {s}", .{ s2, s1 }) catch "";
                    } else {
                        lin_head = wpToLowerAlloc(wctx.alloc, wpJoin(wctx.alloc, toks, " "));
                    }
                } else {
                    lin_head = wpToLowerAlloc(wctx.alloc, wpJoin(wctx.alloc, toks, " "));
                }
            } else {
                lin_head = wpEvalGradientAng(wctx.alloc, toks[0]);
            }
            if (std.mem.eql(u8, lin_head, "to bottom") || std.mem.eql(u8, lin_head, "180deg")) {
                lin_head = "";
            }
            let comb: []const u8 = "";
            if (lin_head.len > 0 && interp_str.len > 0) {
                comb = std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ lin_head, interp_str }) catch "";
            } else if (lin_head.len > 0) {
                comb = lin_head;
            } else {
                comb = interp_str;
            }
            if (comb.len > 0) out_args.push(comb) catch return grad_raw;
            continue;
        }

        if (ai == 0 && is_conic && (std.mem.eql(u8, t0_low, "from") || std.mem.eql(u8, t0_low, "at"))) {
            let c_out = ManagedVec<[]const u8>.init(wctx.alloc);
            let in_at = false;
            let at_pos = ManagedVec<[]const u8>.init(wctx.alloc);
            let ti: usize = 0;
            while (ti < toks.len) : (ti += 1) {
                const tl = wpToLowerAlloc(wctx.alloc, toks[ti]);
                if (std.mem.eql(u8, tl, "at")) {
                    in_at = true;
                    continue;
                }
                if (in_at) {
                    at_pos.push(wpEvalGradientStopPos(wctx, font_size, toks[ti], false)) catch break;
                    continue;
                }
                if (std.mem.eql(u8, tl, "from")) {
                    if (ti + 1 < toks.len) {
                        ti += 1;
                        const from_ang = wpEvalGradientAng(wctx.alloc, toks[ti]);
                        if (!std.mem.eql(u8, from_ang, "0deg")) {
                            c_out.push("from") catch break;
                            c_out.push(from_ang) catch break;
                        }
                    }
                    continue;
                }
                c_out.push(wpEvalGradientStopPos(wctx, font_size, toks[ti], false)) catch break;
            }
            if (in_at && at_pos.items.len >= 1) {
                const resolved = wpResolveGradientAtPos(wctx, font_size, at_pos.items);
                if (!std.mem.eql(u8, resolved[0], "50%") || !std.mem.eql(u8, resolved[1], "50%")) {
                    c_out.push("at") catch return grad_raw;
                    c_out.push(resolved[0]) catch return grad_raw;
                    c_out.push(resolved[1]) catch return grad_raw;
                }
            }
            if (interp_str.len > 0) c_out.push(interp_str) catch return grad_raw;
            if (c_out.items.len > 0) out_args.push(wpJoin(wctx.alloc, c_out.items, " ")) catch return grad_raw;
            continue;
        }

        let has_at_tok = false;
        let all_non_color = true;
        let ti_chk: usize = 0;
        while (ti_chk < toks.len) : (ti_chk += 1) {
            if (wpEqlIgnoreCase(toks[ti_chk], "at")) has_at_tok = true;
            if (wpIsColorFnTok(toks[ti_chk])) all_non_color = false;
        }
        const is_rad_kw0 = std.mem.eql(u8, t0_low, "circle") ||
            std.mem.eql(u8, t0_low, "ellipse") ||
            std.mem.eql(u8, t0_low, "closest-side") ||
            std.mem.eql(u8, t0_low, "closest-corner") ||
            std.mem.eql(u8, t0_low, "farthest-side") ||
            std.mem.eql(u8, t0_low, "farthest-corner");
        const is_rad_num0 = wpStartsWithIgnoreCase(t0_low, "calc(") ||
            (t0_low.len > 0 && (wpIsDigit(t0_low[0]) || t0_low[0] == '.' || t0_low[0] == '+' || t0_low[0] == '-'));

        if (ai == 0 && is_radial && (has_at_tok || is_rad_kw0 || (is_rad_num0 && all_non_color))) {
            let r_out = ManagedVec<[]const u8>.init(wctx.alloc);
            let in_at = false;
            let at_pos = ManagedVec<[]const u8>.init(wctx.alloc);
            let has_circle = false;
            let len_count: usize = 0;
            let ti: usize = 0;
            while (ti < toks.len) : (ti += 1) {
                const tl = wpToLowerAlloc(wctx.alloc, toks[ti]);
                if (std.mem.eql(u8, tl, "at")) {
                    in_at = true;
                    continue;
                }
                if (std.mem.eql(u8, tl, "ellipse") && !in_at) continue;
                if (std.mem.eql(u8, tl, "farthest-corner") && !in_at) continue;
                if (std.mem.eql(u8, tl, "circle") && !in_at) {
                    has_circle = true;
                    continue;
                }
                if (in_at) {
                    at_pos.push(wpEvalGradientStopPos(wctx, font_size, toks[ti], false)) catch break;
                } else {
                    const is_extent = wpStartsWithIgnoreCase(tl, "closest-") || wpStartsWithIgnoreCase(tl, "farthest-");
                    const ev = wpEvalGradientStopPos(wctx, font_size, toks[ti], !is_extent);
                    if (wpStartsWithIgnoreCase(ev, "calc(") || (ev.len > 0 && (wpIsDigit(ev[0]) || ev[0] == '.' || ev[0] == '+' || ev[0] == '-'))) {
                        len_count += 1;
                    }
                    r_out.push(ev) catch break;
                }
            }
            if (has_circle && len_count == 0) {
                r_out.insert(0, "circle") catch return grad_raw;
            }
            if (in_at && at_pos.items.len >= 1) {
                const resolved = wpResolveGradientAtPos(wctx, font_size, at_pos.items);
                if (!std.mem.eql(u8, resolved[0], "50%") || !std.mem.eql(u8, resolved[1], "50%")) {
                    r_out.push("at") catch return grad_raw;
                    r_out.push(resolved[0]) catch return grad_raw;
                    r_out.push(resolved[1]) catch return grad_raw;
                }
            }
            if (interp_str.len > 0) r_out.push(interp_str) catch return grad_raw;
            if (r_out.items.len > 0) out_args.push(wpJoin(wctx.alloc, r_out.items, " ")) catch return grad_raw;
            continue;
        }

        if (toks.len == 1 && (wpStartsWithIgnoreCase(toks[0], "calc(") ||
            (toks[0].len > 0 && (wpIsDigit(toks[0][0]) || toks[0][0] == '.' || toks[0][0] == '+' || toks[0][0] == '-'))))
        {
            out_args.push(wpEvalGradientStopPos(wctx, font_size, toks[0], false)) catch return grad_raw;
            continue;
        }

        const col = wpNormCol(wctx, is_dark, toks[0]);
        if (toks.len == 1) {
            out_args.push(col) catch return grad_raw;
        } else if (toks.len == 2) {
            const p1 = wpEvalGradientStopPos(wctx, font_size, toks[1], false);
            out_args.push(std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ col, p1 }) catch col) catch return grad_raw;
        } else if (toks.len == 3) {
            const p1 = wpEvalGradientStopPos(wctx, font_size, toks[1], false);
            const p2 = wpEvalGradientStopPos(wctx, font_size, toks[2], false);
            out_args.push(std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ col, p1 }) catch col) catch return grad_raw;
            out_args.push(std.fmt.allocPrint(wctx.alloc, "{s} {s}", .{ col, p2 }) catch col) catch return grad_raw;
        } else {
            out_args.push(args.items[ai]) catch return grad_raw;
        }
    }
    return std.fmt.allocPrint(wctx.alloc, "{s}({s})", .{ fn_name, wpJoin(wctx.alloc, out_args.items, ", ") }) catch grad_raw;
}

fn wpIsGradientStr(s: []const u8): bool {
    return wpContainsIgnoreCase(s, "linear-gradient(") ||
        wpContainsIgnoreCase(s, "radial-gradient(") ||
        wpContainsIgnoreCase(s, "conic-gradient(");
}

fn wpStartsWithGradientFn(s: []const u8): bool {
    return wpStartsWithIgnoreCase(s, "linear-gradient(") ||
        wpStartsWithIgnoreCase(s, "radial-gradient(") ||
        wpStartsWithIgnoreCase(s, "conic-gradient(") ||
        wpStartsWithIgnoreCase(s, "repeating-linear-gradient(") ||
        wpStartsWithIgnoreCase(s, "repeating-radial-gradient(") ||
        wpStartsWithIgnoreCase(s, "repeating-conic-gradient(");
}

fn wpResolveContentGradients(wctx: WpCtx, font_size: f64, is_dark: bool) {
    if (cnt_raw := wpMapGetOpt(wctx, wctx.computed_map, "content")) {
        if (cnt_raw.len > 0 && wpIsGradientStr(cnt_raw)) {
            let end = cnt_raw.len;
            while (end > 0 && cnt_raw[end - 1] == ';') : (end -= 1) {}
            const clean_cnt = cnt_raw[0..end];
            const c_toks = wpSplitCssTokens(wctx, clean_cnt);
            let out_toks = ManagedVec<[]const u8>.init(wctx.alloc);
            let i: usize = 0;
            while (i < c_toks.len) : (i += 1) {
                const tk = c_toks[i];
                if (wpStartsWithIgnoreCase(tk, "linear-gradient(") ||
                    wpStartsWithIgnoreCase(tk, "radial-gradient(") ||
                    wpStartsWithIgnoreCase(tk, "conic-gradient("))
                {
                    const closed = if (tk.len > 0 && tk[tk.len - 1] == ')') tk else (std.fmt.allocPrint(wctx.alloc, "{s})", .{tk}) catch tk);
                    out_toks.push(wpEvalGradientComputed(wctx, font_size, is_dark, closed)) catch break;
                } else {
                    out_toks.push(tk) catch break;
                }
            }
            if (out_toks.items.len > 0) {
                wpMapSet(wctx.ctx, wctx.computed_map, "content", wpJoin(wctx.alloc, out_toks.items, " "));
            }
        }
    }
    const img_props: [2][]const u8 = [ "background-image", "mask-image" ];
    let ip: usize = 0;
    while (ip < img_props.len) : (ip += 1) {
        const img_prop = img_props[ip];
        const img_raw = wpTrim(wpMapGet(wctx, wctx.computed_map, img_prop));
        if (img_raw.len == 0 || !wpIsGradientStr(img_raw)) continue;
        let layers = ManagedVec<[]const u8>.init(wctx.alloc);
        let cur = OwnedBytes.init(wctx.alloc);
        let depth: i32 = 0;
        let quote: u8 = 0;
        let i: usize = 0;
        while (i < img_raw.len) : (i += 1) {
            const ch = img_raw[i];
            if (quote != 0) {
                cur.appendByte(ch) catch break;
                if (ch == '\\' && i + 1 < img_raw.len) {
                    i += 1;
                    cur.appendByte(img_raw[i]) catch break;
                } else if (ch == quote) {
                    quote = 0;
                }
                continue;
            }
            if (ch == '"' || ch == '\'') {
                quote = ch;
                cur.appendByte(ch) catch break;
            } else if (ch == '(') {
                depth += 1;
                cur.appendByte(ch) catch break;
            } else if (ch == ')' && depth > 0) {
                depth -= 1;
                cur.appendByte(ch) catch break;
            } else if (ch == ',' && depth == 0) {
                const lt = wpTrim(cur.toOwnedSlice() catch "");
                if (lt.len > 0) layers.push(lt) catch break;
            } else {
                cur.appendByte(ch) catch break;
            }
        }
        const last_l = wpTrim(cur.items);
        if (last_l.len > 0) layers.push(last_l) catch return;

        let out_layers = ManagedVec<[]const u8>.init(wctx.alloc);
        let li: usize = 0;
        while (li < layers.items.len) : (li += 1) {
            const layer = layers.items[li];
            if (wpStartsWithGradientFn(layer)) {
                out_layers.push(wpEvalGradientComputed(wctx, font_size, is_dark, layer)) catch break;
            } else {
                out_layers.push(layer) catch break;
            }
        }
        wpMapSet(wctx.ctx, wctx.computed_map, img_prop, wpJoin(wctx.alloc, out_layers.items, ", "));
    }
}

fn wpResolveMinMaxSizing(wctx: WpCtx, val: []const u8, f_size: f64): []const u8 {
    const s = wpTrim(val);
    if (std.mem.eql(u8, s, "none") ||
        std.mem.eql(u8, s, "auto") ||
        std.mem.eql(u8, s, "min-content") ||
        std.mem.eql(u8, s, "max-content"))
    {
        return s;
    }
    if (wpStartsWithIgnoreCase(s, "fit-content(") && s[s.len - 1] == ')') {
        const inner = wpTrim(s[12 .. s.len - 1]);
        if (std.mem.indexOfScalar(u8, inner, '%') == null) {
            if (px := wpEvalCssLengthExpr(wctx, inner, null, f_size, null)) {
                if (!std.math.isNan(px) && !std.math.isInf(px)) {
                    const c = if (px < 0.0) 0.0 else px;
                    return std.fmt.allocPrint(wctx.alloc, "fit-content({s})", .{wpFormatCssPx(wctx, c)}) catch s;
                }
            }
        }
        return s;
    }
    if (std.mem.indexOfScalar(u8, s, '%') != null) return s;
    if (wpStartsWithIgnoreCase(s, "calc(") ||
        wpContainsIgnoreCase(s, "em") ||
        wpContainsIgnoreCase(s, "rem") ||
        wpContainsIgnoreCase(s, "vw") ||
        wpContainsIgnoreCase(s, "vh") ||
        wpContainsIgnoreCase(s, "pt"))
    {
        if (px := wpEvalCssLengthExpr(wctx, s, null, f_size, null)) {
            if (!std.math.isNan(px) && !std.math.isInf(px)) {
                return wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px);
            }
        }
    }
    return s;
}

// =========================================================================
// 5. CSS Math / Transform Helpers (lines 6127..6236)
// =========================================================================

fn wpContainsCssMathFn(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (wpHasCssMathFnAt(s, i) > 0) return true;
    }
    return false;
}

fn wpHasCssMathFnAt(s: []const u8, i: usize): usize {
    if (i > 0 && (wpIsAlpha(s[i - 1]) || wpIsDigit(s[i - 1]) || s[i - 1] == '_' || s[i - 1] == '-')) return 0;
    const fns: [10][]const u8 = [ "calc(", "min(", "max(", "clamp(", "sign(", "abs(", "round(", "mod(", "rem(", "progress(" ];
    let k: usize = 0;
    while (k < fns.len) : (k += 1) {
        if (wpStartsWithIgnoreCase(s[i..], fns[k])) return fns[k].len;
    }
    return 0;
}

fn wpStripSignAbsCalls(alloc: std.mem.Allocator, sub: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < sub.len) {
        const prev_ok = (i == 0) || (!wpIsAlpha(sub[i - 1]) && !wpIsDigit(sub[i - 1]) && sub[i - 1] != '_' && sub[i - 1] != '-');
        let skip: usize = 0;
        if (prev_ok && wpStartsWithIgnoreCase(sub[i..], "sign(")) skip = 5
        else if (prev_ok && wpStartsWithIgnoreCase(sub[i..], "abs(")) skip = 4
        else if (prev_ok && wpStartsWithIgnoreCase(sub[i..], "progress(")) skip = 9;
        if (skip > 0) {
            let j = i + skip;
            let depth: i32 = 1;
            while (j < sub.len && depth > 0) : (j += 1) {
                if (sub[j] == '(') depth += 1
                else if (sub[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                i = j;
                continue;
            }
        }
        out.appendByte(sub[i]) catch return sub;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn wpContainsUnitWord(s: []const u8, unit: []const u8): bool {
    let i: usize = 0;
    while (i + unit.len <= s.len) : (i += 1) {
        if (wpEqlIgnoreCase(s[i .. i + unit.len], unit)) {
            const after_ok = (i + unit.len == s.len) || (!wpIsAlpha(s[i + unit.len]) && !wpIsDigit(s[i + unit.len]) && s[i + unit.len] != '_');
            if (after_ok) return true;
        }
    }
    return false;
}

fn wpHasAnyAngUnit(s: []const u8): bool {
    return wpContainsUnitWord(s, "deg") || wpContainsUnitWord(s, "rad") || wpContainsUnitWord(s, "grad") || wpContainsUnitWord(s, "turn");
}

fn wpHasAnyLenUnit(s: []const u8): bool {
    const units: [13][]const u8 = [ "px", "em", "rem", "pt", "pc", "in", "cm", "mm", "q", "vw", "vh", "ch", "lh" ];
    let i: usize = 0;
    while (i < units.len) : (i += 1) {
        if (wpContainsUnitWord(s, units[i])) return true;
    }
    return false;
}

fn wpEvalCssMathInValue(wctx: WpCtx, font_size: f64, raw_val: []const u8): []const u8 {
    let out = OwnedBytes.init(wctx.alloc);
    let pos: usize = 0;
    while (pos < raw_val.len) {
        let found_idx: usize? = null;
        let found_len: usize = 0;
        let scan = pos;
        while (scan < raw_val.len) : (scan += 1) {
            const flen = wpHasCssMathFnAt(raw_val, scan);
            if (flen > 0) {
                found_idx = scan;
                found_len = flen;
                break;
            }
        }
        if (fn_start := found_idx) {
            out.appendSlice(raw_val[pos..fn_start]) catch return raw_val;
            let i = fn_start + found_len;
            let d: i32 = 1;
            while (i < raw_val.len && d > 0) : (i += 1) {
                if (raw_val[i] == '(') d += 1
                else if (raw_val[i] == ')') d -= 1;
            }
            const sub = wpEvalTrigCallsWithAngles(wctx.alloc, raw_val[fn_start..i]);
            const has_ang = wpHasAnyAngUnit(sub);
            const sub_no_unitless = wpStripSignAbsCalls(wctx.alloc, sub);
            const has_len = wpHasAnyLenUnit(sub_no_unitless);
            const has_pct = (std.mem.indexOfScalar(u8, sub_no_unitless, '%') != null);
            if (has_ang) {
                const norm_sub = wpReplaceAngleUnitsForArith(wctx.alloc, sub);
                if (av := wpEvalCssLengthExpr(wctx, norm_sub, 0.0, font_size, null)) {
                    if (!std.math.isNan(av) && !std.math.isInf(av)) {
                        const s = std.fmt.allocPrint(wctx.alloc, "{s}deg", .{wpFmtNum6(wctx.alloc, av)}) catch sub;
                        out.appendSlice(s) catch return raw_val;
                    } else {
                        out.appendSlice(sub) catch return raw_val;
                    }
                } else {
                    out.appendSlice(sub) catch return raw_val;
                }
            } else if (!has_len && has_pct) {
                if (lv := wpEvalCssLengthExpr(wctx, sub, 100.0, font_size, null)) {
                    if (!std.math.isNan(lv) && !std.math.isInf(lv)) {
                        const s = std.fmt.allocPrint(wctx.alloc, "{s}%", .{wpFmtNum6(wctx.alloc, lv)}) catch sub;
                        out.appendSlice(s) catch return raw_val;
                    } else {
                        out.appendSlice(sub) catch return raw_val;
                    }
                } else {
                    out.appendSlice(sub) catch return raw_val;
                }
            } else {
                if (lv := wpEvalCssLengthExpr(wctx, sub, 0.0, font_size, null)) {
                    if (!std.math.isNan(lv) && !std.math.isInf(lv)) {
                        const s = if (has_len)
                            (std.fmt.allocPrint(wctx.alloc, "{s}px", .{wpFmtNum6(wctx.alloc, lv)}) catch sub)
                        else
                            wpFmtNum6(wctx.alloc, lv);
                        out.appendSlice(s) catch return raw_val;
                    } else {
                        out.appendSlice(sub) catch return raw_val;
                    }
                } else {
                    out.appendSlice(sub) catch return raw_val;
                }
            }
            pos = i;
        } else {
            out.appendSlice(raw_val[pos..]) catch return raw_val;
            break;
        }
    }
    return out.toOwnedSlice() catch "";
}

fn wpFmtMat6(alloc: std.mem.Allocator, arr: [6]f64): []const u8 {
    let parts: [6][]const u8 = ["0", "0", "0", "0", "0", "0"];
    let i: usize = 0;
    while (i < 6) : (i += 1) {
        const n = arr[i];
        if (std.math.isNan(n) || std.math.isInf(n) || @abs(n) < 1.0e-12) {
            parts[i] = "0";
        } else {
            parts[i] = wpFmtPrecision6(alloc, n);
        }
    }
    return std.fmt.allocPrint(alloc, "matrix({s}, {s}, {s}, {s}, {s}, {s})", .{
        parts[0], parts[1], parts[2], parts[3], parts[4], parts[5],
    }) catch "none";
}

fn wpToRad(alloc: std.mem.Allocator, tok: []const u8): f64? {
    const t = wpTrim(tok);
    if (p := wpParseNumWithUnitAt(t, 0)) {
        if (p.end != t.len) return null;
        const u = if (p.unit.len == 0) "deg" else wpToLowerAlloc(alloc, p.unit);
        if (std.mem.eql(u8, u, "rad")) return p.num;
        if (std.mem.eql(u8, u, "grad")) return p.num * std.math.pi / 200.0;
        if (std.mem.eql(u8, u, "turn")) return p.num * 2.0 * std.math.pi;
        if (std.mem.eql(u8, u, "deg")) return p.num * std.math.pi / 180.0;
    }
    return null;
}

// =========================================================================
// 6. Core Part 1 Pipeline (lines 4811..6398)
// =========================================================================

fn wpApplySiblingFunctions(wctx: WpCtx) {
    const vals_fn = wpGetPropStr(wctx.ctx, wctx.computed_map, "values");
    defer JS_FreeValue(wctx.ctx, vals_fn);
    let has_sib_fn = false;
    if (JS_IsFunction(wctx.ctx, vals_fn)) {
        const it = JS_Call(wctx.ctx, vals_fn, wctx.computed_map, 0, unsafe { @ptrCast(&wctx.element) });
        if (!jsIsException(it)) {
            defer JS_FreeValue(wctx.ctx, it);
            const next_fn = wpGetPropStr(wctx.ctx, it, "next");
            defer JS_FreeValue(wctx.ctx, next_fn);
            if (JS_IsFunction(wctx.ctx, next_fn)) {
                while (true) {
                    const step = JS_Call(wctx.ctx, next_fn, it, 0, unsafe { @ptrCast(&wctx.element) });
                    if (jsIsException(step)) {
                        wpClearEx(wctx.ctx);
                        break;
                    }
                    defer JS_FreeValue(wctx.ctx, step);
                    const done_v = wpGetPropStr(wctx.ctx, step, "done");
                    const is_done = JS_ToBool(wctx.ctx, done_v) > 0;
                    JS_FreeValue(wctx.ctx, done_v);
                    if (is_done) break;
                    const val_v = wpGetPropStr(wctx.ctx, step, "value");
                    defer JS_FreeValue(wctx.ctx, val_v);
                    if (val_v.tag == JS_TAG_STRING) {
                        const s = wpJsToStr(wctx, val_v);
                        if (wpHasSiblingCall(s)) {
                            has_sib_fn = true;
                            break;
                        }
                    }
                }
            }
        } else {
            wpClearEx(wctx.ctx);
        }
    }
    if (!has_sib_fn) return;

    // CSS Values 5: sibling-index() and sibling-count() count element siblings in the DOM tree
    // (parentNode.children, or childNodes element filter for ShadowRoot/DocumentFragment),
    // not flat-tree / slotted order.
    const sib_info = wpGetSiblingIndexCount(wctx, wctx.element);
    const si: i32 = sib_info.si;
    const sc: i32 = sib_info.sc;

    const ent_fn = wpGetPropStr(wctx.ctx, wctx.computed_map, "entries");
    defer JS_FreeValue(wctx.ctx, ent_fn);
    if (!JS_IsFunction(wctx.ctx, ent_fn)) return;
    const it = JS_Call(wctx.ctx, ent_fn, wctx.computed_map, 0, unsafe { @ptrCast(&wctx.element) });
    if (jsIsException(it)) {
        wpClearEx(wctx.ctx);
        return;
    }
    defer JS_FreeValue(wctx.ctx, it);
    const next_fn = wpGetPropStr(wctx.ctx, it, "next");
    defer JS_FreeValue(wctx.ctx, next_fn);
    if (!JS_IsFunction(wctx.ctx, next_fn)) return;

    let updates_k = ManagedVec<[]const u8>.init(wctx.alloc);
    let updates_v = ManagedVec<[]const u8>.init(wctx.alloc);
    while (true) {
        const step = JS_Call(wctx.ctx, next_fn, it, 0, unsafe { @ptrCast(&wctx.element) });
        if (jsIsException(step)) {
            wpClearEx(wctx.ctx);
            break;
        }
        defer JS_FreeValue(wctx.ctx, step);
        const done_v = wpGetPropStr(wctx.ctx, step, "done");
        const is_done = JS_ToBool(wctx.ctx, done_v) > 0;
        JS_FreeValue(wctx.ctx, done_v);
        if (is_done) break;
        const pair = wpGetPropStr(wctx.ctx, step, "value");
        defer JS_FreeValue(wctx.ctx, pair);
        if (!wpIsObj(pair)) continue;
        const j_k = JS_GetPropertyUint32(wctx.ctx, pair, 0);
        const j_v = JS_GetPropertyUint32(wctx.ctx, pair, 1);
        defer JS_FreeValue(wctx.ctx, j_k);
        defer JS_FreeValue(wctx.ctx, j_v);
        if (j_v.tag == JS_TAG_STRING) {
            const raw_v = wpJsToStr(wctx, j_v);
            if (wpHasSiblingCall(raw_v)) {
                const key = wpJsToStr(wctx, j_k);
                let nv = wpReplaceSiblingCalls(wctx.alloc, raw_v, si, sc);
                nv = wpSimplifySibCalc(wctx.alloc, nv);
                updates_k.push(key) catch break;
                updates_v.push(nv) catch break;
            }
        }
    }
    let ui: usize = 0;
    while (ui < updates_k.items.len) : (ui += 1) {
        wpMapSet(wctx.ctx, wctx.computed_map, updates_k.items[ui], updates_v.items[ui]);
    }
}

fn wpFontAbsKwPx(kw: []const u8): f64? {
    if (std.mem.eql(u8, kw, "xx-small")) return 9.0;
    if (std.mem.eql(u8, kw, "x-small")) return 10.0;
    if (std.mem.eql(u8, kw, "small")) return 13.0;
    if (std.mem.eql(u8, kw, "medium")) return 16.0;
    if (std.mem.eql(u8, kw, "large")) return 18.0;
    if (std.mem.eql(u8, kw, "x-large")) return 24.0;
    if (std.mem.eql(u8, kw, "xx-large")) return 32.0;
    if (std.mem.eql(u8, kw, "xxx-large")) return 48.0;
    return null;
}

fn wpGetParentFontSize(wctx: WpCtx): f64 {
    let p_fs: f64 = 16.0;
    const p_el = wpGetParentEl(wctx.ctx, wctx.element);
    defer JS_FreeValue(wctx.ctx, p_el);
    if (wpIsObj(p_el) && wpGetIntProp(wctx.ctx, p_el, "nodeType", 0) == 1) {
        const p_map = wpCollectRawComputedMapReadonly(wctx, p_el, "");
        defer JS_FreeValue(wctx.ctx, p_map);
        const p_raw_opt = wpMapGetOpt(wctx, p_map, "font-size");
        if (p_raw_val := p_raw_opt) {
            const p_raw_trim = wpTrim(p_raw_val);
            if (px := wpParsePlainPx(p_raw_trim)) return px;
            const p_raw = wpToLowerAlloc(wctx.alloc, p_raw_trim);
            if (kw_px := wpFontAbsKwPx(p_raw)) return kw_px;
            if (p_val := wpEvalCssLengthExpr(wctx, p_raw, 16.0, 16.0, null)) {
                if (!std.math.isNan(p_val) && !std.math.isInf(p_val)) {
                    p_fs = if (p_val < 0.0) 0.0 else p_val;
                }
            }
        } else {
            return 16.0;
        }
    }
    return p_fs;
}

fn wpHasMathFnPrefix(s: []const u8): bool {
    const fns: [22][]const u8 = [
        "calc", "min", "max", "clamp", "round", "mod", "rem", "abs", "sign",
        "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "pow", "sqrt",
        "hypot", "log", "exp", "progress",
    ];
    let i: usize = 0;
    while (i < fns.len) : (i += 1) {
        if (wpStartsWithIgnoreCase(s, fns[i])) {
            let j = fns[i].len;
            while (j < s.len && wpIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') return true;
        }
    }
    return false;
}

fn wpBlockifyDisplay(disp: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, disp, "inline") ||
        std.mem.eql(u8, disp, "inline-block") ||
        std.mem.eql(u8, disp, "run-in") ||
        std.mem.eql(u8, disp, "table-row-group") ||
        std.mem.eql(u8, disp, "table-header-group") ||
        std.mem.eql(u8, disp, "table-footer-group") ||
        std.mem.eql(u8, disp, "table-row") ||
        std.mem.eql(u8, disp, "table-column-group") ||
        std.mem.eql(u8, disp, "table-column") ||
        std.mem.eql(u8, disp, "table-cell") ||
        std.mem.eql(u8, disp, "table-caption") ||
        std.mem.eql(u8, disp, "ruby") ||
        std.mem.eql(u8, disp, "ruby-base") ||
        std.mem.eql(u8, disp, "ruby-text") ||
        std.mem.eql(u8, disp, "ruby-base-container") ||
        std.mem.eql(u8, disp, "ruby-text-container"))
    {
        return "block";
    }
    if (std.mem.eql(u8, disp, "inline-flex")) return "flex";
    if (std.mem.eql(u8, disp, "inline-grid")) return "grid";
    if (std.mem.eql(u8, disp, "inline-grid-lanes") || std.mem.eql(u8, disp, "inline grid-lanes")) return "grid-lanes";
    if (std.mem.eql(u8, disp, "inline-table")) return "table";
    if (std.mem.eql(u8, disp, "inline list-item")) return "list-item";
    if (std.mem.eql(u8, disp, "inline flow-root list-item")) return "flow-root list-item";
    return null;
}

fn wpExtractFontSizeFromShorthand(font_str: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < font_str.len) : (i += 1) {
        const prev_ok = (i == 0) || wpIsWs(font_str[i - 1]);
        if (!prev_ok) continue;
        if (p := wpParseNumWithUnitAt(font_str, i)) {
            if (wpEqlIgnoreCase(p.unit, "px") ||
                wpEqlIgnoreCase(p.unit, "em") ||
                wpEqlIgnoreCase(p.unit, "rem") ||
                wpEqlIgnoreCase(p.unit, "pt") ||
                std.mem.eql(u8, p.unit, "%"))
            {
                const after_ok = (p.end == font_str.len) || wpIsWs(font_str[p.end]) || font_str[p.end] == '/';
                if (after_ok) return font_str[i..p.end];
            }
        }
    }
    return null;
}

fn wpCheckSheetHasContent(wctx: WpCtx): bool {
    const crcm = wpGetPropStr(wctx.ctx, wctx.global_obj, "collectRawComputedMap");
    defer JS_FreeValue(wctx.ctx, crcm);
    if (!wpIsObj(crcm)) return false;
    const sheets = wpGetPropStr(wctx.ctx, crcm, "_sheetTexts");
    defer JS_FreeValue(wctx.ctx, sheets);
    if (!wpIsArray(wctx.ctx, sheets)) return false;
    const len_i = wpGetIntProp(wctx.ctx, sheets, "length", 0);
    let i: i32 = 0;
    while (i < len_i) : (i += 1) {
        const item = JS_GetPropertyUint32(wctx.ctx, sheets, @as(u32, @intCast(i)));
        defer JS_FreeValue(wctx.ctx, item);
        const s = wpJsToStr(wctx, item);
        if (std.mem.indexOf(u8, s, "content") != null) return true;
    }
    return false;
}

fn wpGetCbW(wctx: WpCtx, st: *WpState): f64 {
    if (!st.has_cb_w) {
        if (wpIsObj(st.cb_el) && wpGetIntProp(wctx.ctx, st.cb_el, "nodeType", 0) == 1) {
            st.cb_w = wpComputeElementUsedWidthPx(wctx, st.cb_el, 0);
        } else {
            st.cb_w = wpGetViewportMetrics(wctx, wctx.element).vw;
        }
        st.has_cb_w = true;
    }
    return st.cb_w;
}

fn wpGetCbH(wctx: WpCtx, st: *WpState, parent_el: JSValue): f64 {
    if (!st.has_cb_h) {
        const vh = wpGetViewportMetrics(wctx, wctx.element).vh;
        if (wpIsObj(parent_el) && wpGetIntProp(wctx.ctx, parent_el, "nodeType", 0) == 1) {
            st.cb_h = wpComputeElementUsedHeightPx(wctx, parent_el, 0);
        } else {
            st.cb_h = vh;
        }
        st.has_cb_h = true;
    }
    return st.cb_h;
}

fn wpReplacePctDiv100(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        const prev_ok = (i == 0) || (!wpIsAlpha(s[i - 1]) && !wpIsDigit(s[i - 1]) && s[i - 1] != '.');
        if (prev_ok && (wpIsDigit(s[i]) || s[i] == '.' || s[i] == '+' || s[i] == '-')) {
            if (p := wpParseNumWithUnitAt(s, i)) {
                if (std.mem.eql(u8, p.unit, "%")) {
                    const num_s = std.fmt.allocPrint(alloc, "{d}", .{p.num / 100.0}) catch "0";
                    out.appendSlice(num_s) catch return s;
                    i = p.end;
                    continue;
                }
            }
        }
        out.appendByte(s[i]) catch return s;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn wpLookupRegisteredProp(wctx: WpCtx, reg_map: JSValue, prop: []const u8): JSValue {
    if (!wpIsObj(reg_map)) return jsNull();
    const gf = wpGetPropStr(wctx.ctx, reg_map, "get");
    defer JS_FreeValue(wctx.ctx, gf);
    if (!JS_IsFunction(wctx.ctx, gf)) return jsNull();
    const jp = jsNewString(wctx.ctx, prop);
    defer JS_FreeValue(wctx.ctx, jp);
    let args: [1]JSValue = [jp];
    const rv = JS_Call(wctx.ctx, gf, reg_map, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(rv)) {
        wpClearEx(wctx.ctx);
        return jsNull();
    }
    return rv;
}

fn wpEvalColorSrgbCalc(wctx: WpCtx, raw_v: []const u8, font_size: f64): ([]const u8)? {
    const t = wpTrim(raw_v);
    if (t.len < 13 || !wpStartsWithIgnoreCase(t, "color(srgb ") || t[t.len - 1] != ')') return null;
    const inner = wpTrim(t[11 .. t.len - 1]);
    if (inner.len == 0) return null;

    let slash_idx: usize? = null;
    let d: i32 = 0;
    let si: usize = 0;
    while (si < inner.len) : (si += 1) {
        if (inner[si] == '(') d += 1
        else if (inner[si] == ')' && d > 0) d -= 1
        else if (inner[si] == '/' && d == 0) {
            slash_idx = si;
            break;
        }
    }

    const rgb_part = if (idx := slash_idx) wpTrim(inner[0..idx]) else inner;
    const alpha_part: ([]const u8)? = if (idx := slash_idx) wpTrim(inner[idx + 1 ..]) else null;
    const toks = wpSplitTopLevelWs(wctx.alloc, rgb_part);
    if (toks.len != 3) return null;

    let ch_out: [3][]const u8 = ["0", "0", "0"];
    let ci: usize = 0;
    while (ci < 3) : (ci += 1) {
        const tk = wpTrim(toks[ci]);
        if (wpEqlIgnoreCase(tk, "none")) {
            ch_out[ci] = "none";
            continue;
        }
        const v_opt = wpEvalCssLengthExpr(wctx, tk, 1.0, font_size, null);
        if (v_opt == null) return null;
        const v = v_opt.?;
        if (std.math.isNan(v) || std.math.isInf(v)) return null;
        ch_out[ci] = wpFmtNum6(wctx.alloc, v);
    }

    if (ap := alpha_part) {
        if (ap.len > 0) {
            if (wpEqlIgnoreCase(ap, "none")) {
                return std.fmt.allocPrint(wctx.alloc, "color(srgb {s} {s} {s} / none)", .{ ch_out[0], ch_out[1], ch_out[2] }) catch null;
            }
            const av_opt = wpEvalCssLengthExpr(wctx, ap, 1.0, font_size, null);
            if (av_opt == null) return null;
            let av = av_opt.?;
            if (std.math.isNan(av) || std.math.isInf(av)) return null;
            if (av < 0.0) av = 0.0;
            if (av > 1.0) av = 1.0;
            if (av < 1.0) {
                return std.fmt.allocPrint(wctx.alloc, "color(srgb {s} {s} {s} / {s})", .{ ch_out[0], ch_out[1], ch_out[2], wpFmtNum6(wctx.alloc, av) }) catch null;
            }
        }
    }

    return std.fmt.allocPrint(wctx.alloc, "color(srgb {s} {s} {s})", .{ ch_out[0], ch_out[1], ch_out[2] }) catch null;
}

fn wpEvalRegisteredCustomProps(wctx: WpCtx, font_size: f64) {
    const reg_props = wpGetPropStr(wctx.ctx, wctx.global_obj, "__capsurf_registeredProperties");
    defer JS_FreeValue(wctx.ctx, reg_props);
    const at_props = wpGetPropStr(wctx.ctx, wctx.global_obj, "__capsurf_atProperties");
    defer JS_FreeValue(wctx.ctx, at_props);
    if (!wpIsObj(reg_props) && !wpIsObj(at_props)) return;

    const ent_fn = wpGetPropStr(wctx.ctx, wctx.computed_map, "entries");
    defer JS_FreeValue(wctx.ctx, ent_fn);
    if (!JS_IsFunction(wctx.ctx, ent_fn)) return;
    const it = JS_Call(wctx.ctx, ent_fn, wctx.computed_map, 0, unsafe { @ptrCast(&wctx.element) });
    if (jsIsException(it)) {
        wpClearEx(wctx.ctx);
        return;
    }
    defer JS_FreeValue(wctx.ctx, it);
    const next_fn = wpGetPropStr(wctx.ctx, it, "next");
    defer JS_FreeValue(wctx.ctx, next_fn);
    if (!JS_IsFunction(wctx.ctx, next_fn)) return;

    const canon_fn = wpGetPropStr(wctx.ctx, wctx.global_obj, "__capsurf_canonicalizeRegisteredPropVal");
    defer JS_FreeValue(wctx.ctx, canon_fn);

    let updates_k = ManagedVec<[]const u8>.init(wctx.alloc);
    let updates_v = ManagedVec<[]const u8>.init(wctx.alloc);
    while (true) {
        const step = JS_Call(wctx.ctx, next_fn, it, 0, unsafe { @ptrCast(&wctx.element) });
        if (jsIsException(step)) {
            wpClearEx(wctx.ctx);
            break;
        }
        defer JS_FreeValue(wctx.ctx, step);
        const done_v = wpGetPropStr(wctx.ctx, step, "done");
        const is_done = JS_ToBool(wctx.ctx, done_v) > 0;
        JS_FreeValue(wctx.ctx, done_v);
        if (is_done) break;
        const pair = wpGetPropStr(wctx.ctx, step, "value");
        defer JS_FreeValue(wctx.ctx, pair);
        if (!wpIsObj(pair)) continue;
        const j_k = JS_GetPropertyUint32(wctx.ctx, pair, 0);
        const j_v = JS_GetPropertyUint32(wctx.ctx, pair, 1);
        defer JS_FreeValue(wctx.ctx, j_k);
        defer JS_FreeValue(wctx.ctx, j_v);
        if (j_k.tag != JS_TAG_STRING || j_v.tag != JS_TAG_STRING) continue;
        const key = wpJsToStr(wctx, j_k);
        if (!std.mem.startsWith(u8, key, "--")) continue;
        const raw_v = wpTrim(wpJsToStr(wctx, j_v));
        if (raw_v.len == 0 || !wpContainsCssMathFn(raw_v)) continue;

        let reg = wpLookupRegisteredProp(wctx, reg_props, key);
        if (!wpIsObj(reg)) {
            JS_FreeValue(wctx.ctx, reg);
            reg = wpLookupRegisteredProp(wctx, at_props, key);
        }
        defer JS_FreeValue(wctx.ctx, reg);
        if (!wpIsObj(reg)) continue;

        const syn = wpTrim(wpGetStrProp(wctx, reg, "syntax"));
        if (syn.len == 0 || std.mem.eql(u8, syn, "*")) continue;

        if (std.mem.eql(u8, syn, "<time>")) {
            const norm = wpReplaceTimeUnitsForArith(wctx.alloc, raw_v);
            if (tv := wpEvalCssLengthExpr(wctx, norm, 0.0, font_size, null)) {
                if (!std.math.isNan(tv) && !std.math.isInf(tv)) {
                    const nv = std.fmt.allocPrint(wctx.alloc, "{s}s", .{wpFmtNum6(wctx.alloc, tv)}) catch raw_v;
                    if (!std.mem.eql(u8, nv, raw_v)) {
                        updates_k.push(key) catch break;
                        updates_v.push(nv) catch break;
                    }
                }
            }
        } else if (std.mem.eql(u8, syn, "<resolution>")) {
            const norm = wpReplaceResolutionUnitsForArith(wctx.alloc, raw_v);
            if (rv := wpEvalCssLengthExpr(wctx, norm, 0.0, font_size, null)) {
                if (!std.math.isNan(rv) && !std.math.isInf(rv)) {
                    const nv = std.fmt.allocPrint(wctx.alloc, "{s}dppx", .{wpFmtNum6(wctx.alloc, rv)}) catch raw_v;
                    if (!std.mem.eql(u8, nv, raw_v)) {
                        updates_k.push(key) catch break;
                        updates_v.push(nv) catch break;
                    }
                }
            }
        } else if (std.mem.eql(u8, syn, "<color>") && wpStartsWithIgnoreCase(raw_v, "color(srgb ")) {
            if (nv := wpEvalColorSrgbCalc(wctx, raw_v, font_size)) {
                if (!std.mem.eql(u8, nv, raw_v)) {
                    updates_k.push(key) catch break;
                    updates_v.push(nv) catch break;
                }
            }
        } else if (JS_IsFunction(wctx.ctx, canon_fn)) {
            const j_syn = jsNewString(wctx.ctx, syn);
            const j_val = jsNewString(wctx.ctx, raw_v);
            defer JS_FreeValue(wctx.ctx, j_syn);
            defer JS_FreeValue(wctx.ctx, j_val);
            let ca: [4]JSValue = [j_syn, j_val, jsFloat(font_size), wctx.element];
            const cr = JS_Call(wctx.ctx, canon_fn, wctx.global_obj, 4, unsafe { @ptrCast(&ca[0]) });
            if (!jsIsException(cr)) {
                defer JS_FreeValue(wctx.ctx, cr);
                if (cr.tag == JS_TAG_STRING) {
                    const nv = wpJsToStr(wctx, cr);
                    if (nv.len > 0 && !std.mem.eql(u8, nv, raw_v)) {
                        updates_k.push(key) catch break;
                        updates_v.push(nv) catch break;
                    }
                }
            } else {
                wpClearEx(wctx.ctx);
            }
        }
    }

    let ui: usize = 0;
    while (ui < updates_k.items.len) : (ui += 1) {
        wpMapSet(wctx.ctx, wctx.computed_map, updates_k.items[ui], updates_v.items[ui]);
    }
}

fn wpHasInheritCall(s: []const u8): bool {
    let i: usize = 0;
    while (i + 8 <= s.len) : (i += 1) {
        const prev_ok = (i == 0) || (!wpIsAlpha(s[i - 1]) && !wpIsDigit(s[i - 1]) && s[i - 1] != '_' && s[i - 1] != '-');
        if (prev_ok && wpStartsWithIgnoreCase(s[i..], "inherit(")) return true;
    }
    return false;
}

fn wpResolveInheritInStr(wctx: WpCtx, el: JSValue, raw: []const u8, depth: i32): []const u8 {
    if (depth > 8 || !wpHasInheritCall(raw)) return raw;
    const parent_el = wpGetParentEl(wctx.ctx, el);
    defer JS_FreeValue(wctx.ctx, parent_el);
    let parent_map = jsNull();
    let has_pmap = false;
    if (wpIsObj(parent_el)) {
        parent_map = wpCollectRawComputedMapReadonly(wctx, parent_el, "");
        has_pmap = wpIsObj(parent_map);
    }
    defer JS_FreeValue(wctx.ctx, parent_map);

    let out = OwnedBytes.init(wctx.alloc);
    let i: usize = 0;
    while (i < raw.len) {
        const prev_ok = (i == 0) || (!wpIsAlpha(raw[i - 1]) && !wpIsDigit(raw[i - 1]) && raw[i - 1] != '_' && raw[i - 1] != '-');
        if (prev_ok && wpStartsWithIgnoreCase(raw[i..], "inherit(")) {
            let j = i + 8;
            let d: i32 = 1;
            let comma_pos: usize? = null;
            while (j < raw.len && d > 0) : (j += 1) {
                if (raw[j] == '(') d += 1
                else if (raw[j] == ')') d -= 1
                else if (raw[j] == ',' && d == 1 && comma_pos == null) comma_pos = j;
            }
            if (d == 0) {
                const inside_end = j - 1;
                const prop_name = wpTrim(if (cp := comma_pos) raw[i + 8 .. cp] else raw[i + 8 .. inside_end]);
                const fallback_opt: ([]const u8)? = if (cp := comma_pos) wpTrim(raw[cp + 1 .. inside_end]) else null;
                let found_parent = false;
                if (has_pmap && prop_name.len > 0) {
                    if (pv := wpMapGetOpt(wctx, parent_map, prop_name)) {
                        const pvt = wpTrim(pv);
                        if (pvt.len > 0) {
                            const rv = wpResolveInheritInStr(wctx, parent_el, pvt, depth + 1);
                            out.appendSlice(rv) catch return raw;
                            found_parent = true;
                        }
                    }
                }
                if (!found_parent) {
                    if (fb := fallback_opt) {
                        out.appendSlice(wpResolveInheritInStr(wctx, el, fb, depth + 1)) catch return raw;
                    }
                }
                i = j;
                continue;
            }
        }
        out.appendByte(raw[i]) catch return raw;
        i += 1;
    }
    return wpTrim(out.toOwnedSlice() catch "");
}

fn wpEvalSimpleCssIf(wctx: WpCtx, raw: []const u8): ([]const u8)? {
    const t = wpTrim(raw);
    if (t.len < 5 || !wpStartsWithIgnoreCase(t, "if(") || t[t.len - 1] != ')') return null;
    const body = wpTrim(t[3 .. t.len - 1]);
    // Split top-level branches by ';'
    let b_start: usize = 0;
    let d: i32 = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i <= body.len) : (i += 1) {
        let is_sep = (i == body.len);
        if (!is_sep) {
            const ch = body[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < body.len) i += 1
                else if (ch == in_q) in_q = 0;
                continue;
            }
            if (ch == '"' || ch == '\'') in_q = ch
            else if (ch == '(') d += 1
            else if (ch == ')') { if (d > 0) d -= 1; }
            else if (ch == ';' && d == 0) is_sep = true;
        }
        if (!is_sep) continue;
        const branch = wpTrim(body[b_start..i]);
        b_start = i + 1;
        if (branch.len == 0) continue;
        // Find top-level ':'
        let col_pos: usize? = null;
        let cd: i32 = 0;
        let cq: u8 = 0;
        let ci: usize = 0;
        while (ci < branch.len) : (ci += 1) {
            const c = branch[ci];
            if (cq != 0) {
                if (c == '\\' && ci + 1 < branch.len) ci += 1
                else if (c == cq) cq = 0;
                continue;
            }
            if (c == '"' || c == '\'') cq = c
            else if (c == '(') cd += 1
            else if (c == ')') { if (cd > 0) cd -= 1; }
            else if (c == ':' && cd == 0) { col_pos = ci; break; }
        }
        const cp = col_pos ?? continue;
        const cond = wpTrim(branch[0..cp]);
        const val = wpTrim(branch[cp + 1 ..]);
        if (wpEqlIgnoreCase(cond, "else")) return val;
        if (cond.len > 7 && wpStartsWithIgnoreCase(cond, "style(") && cond[cond.len - 1] == ')') {
            const inner = wpTrim(cond[6 .. cond.len - 1]);
            // Support --prop > rhs, >=, <, <=, =, :
            if (wpStartsWithIgnoreCase(inner, "--")) {
                let k_end: usize = 2;
                while (k_end < inner.len && !wpIsWs(inner[k_end]) && inner[k_end] != ':' &&
                    inner[k_end] != '>' && inner[k_end] != '<' && inner[k_end] != '=') : (k_end += 1) {}
                const prop_k = inner[0..k_end];
                const cur_v_opt = wpMapGetOpt(wctx, wctx.computed_map, prop_k);
                const cur_v = wpTrim(cur_v_opt ?? "");
                const rest = wpTrim(inner[k_end..]);
                if (rest.len == 0) {
                    if (cur_v.len > 0) return val;
                } else if (rest[0] == ':') {
                    const rhs = wpTrim(rest[1..]);
                    if (std.mem.eql(u8, cur_v, rhs)) return val;
                } else {
                    let op_kind: u8 = 0;
                    let rhs_raw: []const u8 = "";
                    if (rest.len >= 2 && rest[0] == '>' && rest[1] == '=') { op_kind = 1; rhs_raw = wpTrim(rest[2..]); }
                    else if (rest.len >= 2 && rest[0] == '<' && rest[1] == '=') { op_kind = 2; rhs_raw = wpTrim(rest[2..]); }
                    else if (rest[0] == '>') { op_kind = 3; rhs_raw = wpTrim(rest[1..]); }
                    else if (rest[0] == '<') { op_kind = 4; rhs_raw = wpTrim(rest[1..]); }
                    else if (rest[0] == '=') { op_kind = 5; rhs_raw = wpTrim(rest[1..]); }
                    if (op_kind > 0) {
                        const lhs_n = std.fmt.parseFloat(f64, cur_v) catch null;
                        const rhs_n = std.fmt.parseFloat(f64, rhs_raw) catch null;
                        if (lhs_n != null && rhs_n != null) {
                            const ok = if (op_kind == 1) (lhs_n.? >= rhs_n.?)
                                else if (op_kind == 2) (lhs_n.? <= rhs_n.?)
                                else if (op_kind == 3) (lhs_n.? > rhs_n.?)
                                else if (op_kind == 4) (lhs_n.? < rhs_n.?)
                                else (lhs_n.? == rhs_n.?);
                            if (ok) return val;
                        }
                    }
                }
            }
        }
    }
    return null;
}

fn wpHasRandomItemCall(s: []const u8): bool {
    let i: usize = 0;
    while (i + 12 <= s.len) : (i += 1) {
        const prev_ok = (i == 0) || (!wpIsAlpha(s[i - 1]) && !wpIsDigit(s[i - 1]) && s[i - 1] != '_' && s[i - 1] != '-');
        if (prev_ok && wpStartsWithIgnoreCase(s[i..], "random-item(")) return true;
    }
    return false;
}

fn wpResolveRandomItemInStr(wctx: WpCtx, raw: []const u8, depth: i32): ([]const u8)? {
    if (depth > 8 || !wpHasRandomItemCall(raw)) return raw;
    let out = OwnedBytes.init(wctx.alloc);
    let i: usize = 0;
    while (i < raw.len) {
        const prev_ok = (i == 0) || (!wpIsAlpha(raw[i - 1]) && !wpIsDigit(raw[i - 1]) && raw[i - 1] != '_' && raw[i - 1] != '-');
        if (prev_ok && i + 12 <= raw.len && wpStartsWithIgnoreCase(raw[i..], "random-item(")) {
            let j: usize = i + 12;
            let d: i32 = 1;
            let in_q: u8 = 0;
            while (j < raw.len && d > 0) : (j += 1) {
                const ch = raw[j];
                if (in_q != 0) {
                    if (ch == '\\' && j + 1 < raw.len) j += 1
                    else if (ch == in_q) in_q = 0;
                    continue;
                }
                if (ch == '"' || ch == '\'') in_q = ch
                else if (ch == '(') d += 1
                else if (ch == ')') d -= 1;
            }
            if (d == 0) {
                const inner = raw[i + 12 .. j - 1];
                const parts = wpSplitTopLevelCommaLocal(wctx.alloc, inner);
                if (parts.len >= 2) {
                    const opt_s = wpTrim(parts[0]);
                    const n_items = parts.len - 1;
                    let pick_idx: usize = 0;
                    if (opt_s.len > 6 && wpStartsWithIgnoreCase(opt_s, "fixed") && wpIsWs(opt_s[5])) {
                        const num_s = wpTrim(opt_s[5..]);
                        let pv_opt: f64? = std.fmt.parseFloat(f64, num_s) catch null;
                        if (pv_opt == null && num_s.len > 6 && wpStartsWithIgnoreCase(num_s, "calc(") && num_s[num_s.len - 1] == ')') {
                            const calc_inner = wpTrim(num_s[5 .. num_s.len - 1]);
                            pv_opt = wpEvalArith(calc_inner);
                        }
                        if (pv := pv_opt) {
                            const clamped = @max(0.0, @min(1.0, pv));
                            const nf: f64 = @floatFromInt(n_items);
                            const raw_idx: usize = @intFromFloat(@floor(clamped * nf));
                            pick_idx = if (raw_idx >= n_items) (n_items - 1) else raw_idx;
                        }
                    }
                    let chosen = wpTrim(parts[1 + pick_idx]);
                    if (chosen.len >= 2 && chosen[0] == '{' && chosen[chosen.len - 1] == '}') {
                        chosen = wpTrim(chosen[1 .. chosen.len - 1]);
                    }
                    const sub = wpResolveRandomItemInStr(wctx, chosen, depth + 1) ?? return null;
                    if (wpContainsIgnoreCase(sub, "var(")) return null;
                    out.appendSlice(sub) catch return raw;
                    i = j;
                    continue;
                }
            }
        }
        out.appendByte(raw[i]) catch return raw;
        i += 1;
    }
    return wpTrim(out.toOwnedSlice() catch "");
}

fn wpApplyRandomItemFunctions(wctx: WpCtx) {
    const ent_fn = wpGetPropStr(wctx.ctx, wctx.computed_map, "entries");
    defer JS_FreeValue(wctx.ctx, ent_fn);
    if (!JS_IsFunction(wctx.ctx, ent_fn)) return;
    const it = JS_Call(wctx.ctx, ent_fn, wctx.computed_map, 0, unsafe { @ptrCast(&wctx.element) });
    if (jsIsException(it)) {
        wpClearEx(wctx.ctx);
        return;
    }
    defer JS_FreeValue(wctx.ctx, it);
    const next_fn = wpGetPropStr(wctx.ctx, it, "next");
    defer JS_FreeValue(wctx.ctx, next_fn);
    if (!JS_IsFunction(wctx.ctx, next_fn)) return;

    let updates_k = ManagedVec<[]const u8>.init(wctx.alloc);
    let updates_v = ManagedVec<[]const u8>.init(wctx.alloc);
    let deletes_k = ManagedVec<[]const u8>.init(wctx.alloc);
    while (true) {
        const step = JS_Call(wctx.ctx, next_fn, it, 0, unsafe { @ptrCast(&wctx.element) });
        if (jsIsException(step)) {
            wpClearEx(wctx.ctx);
            break;
        }
        defer JS_FreeValue(wctx.ctx, step);
        const done_v = wpGetPropStr(wctx.ctx, step, "done");
        const is_done = JS_ToBool(wctx.ctx, done_v) > 0;
        JS_FreeValue(wctx.ctx, done_v);
        if (is_done) break;
        const pair = wpGetPropStr(wctx.ctx, step, "value");
        defer JS_FreeValue(wctx.ctx, pair);
        if (!wpIsObj(pair)) continue;
        const j_k = JS_GetPropertyUint32(wctx.ctx, pair, 0);
        const j_v = JS_GetPropertyUint32(wctx.ctx, pair, 1);
        defer JS_FreeValue(wctx.ctx, j_k);
        defer JS_FreeValue(wctx.ctx, j_v);
        if (j_v.tag == JS_TAG_STRING) {
            const raw_v = wpJsToStr(wctx, j_v);
            if (wpHasRandomItemCall(raw_v)) {
                const key = wpJsToStr(wctx, j_k);
                if (std.mem.startsWith(u8, key, "--")) continue;
                if (nv := wpResolveRandomItemInStr(wctx, raw_v, 0)) {
                    updates_k.push(key) catch break;
                    updates_v.push(nv) catch break;
                } else {
                    deletes_k.push(key) catch break;
                }
            }
        }
    }
    let di: usize = 0;
    while (di < deletes_k.items.len) : (di += 1) {
        wpMapDelete(wctx.ctx, wctx.computed_map, deletes_k.items[di]);
    }
    let ui: usize = 0;
    while (ui < updates_k.items.len) : (ui += 1) {
        const k = updates_k.items[ui];
        const v = updates_v.items[ui];
        wpMapSet(wctx.ctx, wctx.computed_map, k, v);
        if (std.mem.eql(u8, k, "margin") || std.mem.eql(u8, k, "padding")) {
            const toks = wpSplitTopLevelWs(wctx.alloc, v);
            if (toks.len >= 1 && toks.len <= 4) {
                const t_v = toks[0];
                const r_v = if (toks.len >= 2) toks[1] else toks[0];
                const b_v = if (toks.len >= 3) toks[2] else toks[0];
                const l_v = if (toks.len >= 4) toks[3] else r_v;
                if (std.mem.eql(u8, k, "margin")) {
                    wpMapSet(wctx.ctx, wctx.computed_map, "margin-top", t_v);
                    wpMapSet(wctx.ctx, wctx.computed_map, "margin-right", r_v);
                    wpMapSet(wctx.ctx, wctx.computed_map, "margin-bottom", b_v);
                    wpMapSet(wctx.ctx, wctx.computed_map, "margin-left", l_v);
                } else {
                    wpMapSet(wctx.ctx, wctx.computed_map, "padding-top", t_v);
                    wpMapSet(wctx.ctx, wctx.computed_map, "padding-right", r_v);
                    wpMapSet(wctx.ctx, wctx.computed_map, "padding-bottom", b_v);
                    wpMapSet(wctx.ctx, wctx.computed_map, "padding-left", l_v);
                }
            }
        }
    }
}

fn wpApplyInheritFunctions(wctx: WpCtx) {
    const ent_fn = wpGetPropStr(wctx.ctx, wctx.computed_map, "entries");
    defer JS_FreeValue(wctx.ctx, ent_fn);
    if (!JS_IsFunction(wctx.ctx, ent_fn)) return;
    const it = JS_Call(wctx.ctx, ent_fn, wctx.computed_map, 0, unsafe { @ptrCast(&wctx.element) });
    if (jsIsException(it)) {
        wpClearEx(wctx.ctx);
        return;
    }
    defer JS_FreeValue(wctx.ctx, it);
    const next_fn = wpGetPropStr(wctx.ctx, it, "next");
    defer JS_FreeValue(wctx.ctx, next_fn);
    if (!JS_IsFunction(wctx.ctx, next_fn)) return;

    let updates_k = ManagedVec<[]const u8>.init(wctx.alloc);
    let updates_v = ManagedVec<[]const u8>.init(wctx.alloc);
    while (true) {
        const step = JS_Call(wctx.ctx, next_fn, it, 0, unsafe { @ptrCast(&wctx.element) });
        if (jsIsException(step)) {
            wpClearEx(wctx.ctx);
            break;
        }
        defer JS_FreeValue(wctx.ctx, step);
        const done_v = wpGetPropStr(wctx.ctx, step, "done");
        const is_done = JS_ToBool(wctx.ctx, done_v) > 0;
        JS_FreeValue(wctx.ctx, done_v);
        if (is_done) break;
        const pair = wpGetPropStr(wctx.ctx, step, "value");
        defer JS_FreeValue(wctx.ctx, pair);
        if (!wpIsObj(pair)) continue;
        const j_k = JS_GetPropertyUint32(wctx.ctx, pair, 0);
        const j_v = JS_GetPropertyUint32(wctx.ctx, pair, 1);
        defer JS_FreeValue(wctx.ctx, j_k);
        defer JS_FreeValue(wctx.ctx, j_v);
        if (j_v.tag == JS_TAG_STRING) {
            const raw_v = wpJsToStr(wctx, j_v);
            if (wpHasInheritCall(raw_v)) {
                const key = wpJsToStr(wctx, j_k);
                let nv = wpResolveInheritInStr(wctx, wctx.element, raw_v, 0);
                if (if_res := wpEvalSimpleCssIf(wctx, nv)) nv = if_res;
                nv = wpSimplifySibCalc(wctx.alloc, nv);
                updates_k.push(key) catch break;
                updates_v.push(nv) catch break;
            }
        }
    }
    let ui: usize = 0;
    while (ui < updates_k.items.len) : (ui += 1) {
        wpMapSet(wctx.ctx, wctx.computed_map, updates_k.items[ui], updates_v.items[ui]);
    }
}

const WpPseudoFlags = struct {
    has_before: bool,
    has_after: bool,
};

const WpStylePseudoScanSlot = struct {
    ctx_ptr: usize,
    sn_ptr: u64,
    dom_epoch: f64,
    cssom_epoch: f64,
    has_before: bool,
    has_after: bool,
};

const WpIntrinsicAxisCacheSlot = struct {
    ctx_ptr: usize,
    el_nid: i32,
    dom_epoch: f64,
    cssom_epoch: f64,
    fs_bits: u64,
    is_horiz: bool,
    val: f64,
};

const WpIntrinsicWCacheSlot = struct {
    ctx_ptr: usize,
    el_nid: i32,
    dom_epoch: f64,
    cssom_epoch: f64,
    fs_bits: u64,
    min_w: f64,
    max_w: f64,
};

@tls let wp_style_pseudo_cache: [32]WpStylePseudoScanSlot = undefined;
@tls let wp_style_pseudo_cache_inited: bool = false;
@tls let wp_intr_axis_cache: [64]WpIntrinsicAxisCacheSlot = undefined;
@tls let wp_intr_axis_cache_inited: bool = false;
@tls let wp_intr_w_cache: [64]WpIntrinsicWCacheSlot = undefined;
@tls let wp_intr_w_cache_inited: bool = false;

fn wpEnsureIntrinsicCachesInit() {
    if (!wp_style_pseudo_cache_inited) {
        let i: usize = 0;
        while (i < 32) : (i += 1) {
            wp_style_pseudo_cache[i] = WpStylePseudoScanSlot{
                ctx_ptr: 0,
                sn_ptr: 0,
                dom_epoch: -1.0,
                cssom_epoch: -1.0,
                has_before: false,
                has_after: false,
            };
        }
        wp_style_pseudo_cache_inited = true;
    }
    if (!wp_intr_axis_cache_inited) {
        let i: usize = 0;
        while (i < 64) : (i += 1) {
            wp_intr_axis_cache[i] = WpIntrinsicAxisCacheSlot{
                ctx_ptr: 0,
                el_nid: 0,
                dom_epoch: -1.0,
                cssom_epoch: -1.0,
                fs_bits: 0,
                is_horiz: false,
                val: 0.0,
            };
        }
        wp_intr_axis_cache_inited = true;
    }
    if (!wp_intr_w_cache_inited) {
        let i: usize = 0;
        while (i < 64) : (i += 1) {
            wp_intr_w_cache[i] = WpIntrinsicWCacheSlot{
                ctx_ptr: 0,
                el_nid: 0,
                dom_epoch: -1.0,
                cssom_epoch: -1.0,
                fs_bits: 0,
                min_w: 0.0,
                max_w: 0.0,
            };
        }
        wp_intr_w_cache_inited = true;
    }
}

fn wpGetFloatProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: f64): f64 {
    if (!wpIsObj(obj)) return fallback;
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (fv := wpJsToF64Opt(ctx, v)) return fv;
    return fallback;
}

fn wpNewEmptyJsMap(wctx: WpCtx): JSValue {
    const ctor = wpGetPropStr(wctx.ctx, wctx.global_obj, "Map");
    defer JS_FreeValue(wctx.ctx, ctor);
    if (!JS_IsFunction(wctx.ctx, ctor)) return JS_NewObject(wctx.ctx);
    let dummy: [1]JSValue = [jsUndefined()];
    const m = JS_CallConstructor(wctx.ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
    if (jsIsException(m)) {
        wpClearEx(wctx.ctx);
        return JS_NewObject(wctx.ctx);
    }
    return m;
}

fn wpScanJsStrForPseudos(ctx: *JSContext, jv: JSValue): WpPseudoFlags {
    if (jv.tag != JS_TAG_STRING) return WpPseudoFlags{ has_before: false, has_after: false };
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(ctx, &s_len, jv, 0);
    if (s_ptr == null) {
        wpClearEx(ctx);
        return WpPseudoFlags{ has_before: false, has_after: false };
    }
    defer JS_FreeCString(ctx, s_ptr);
    if (s_len < 5) return WpPseudoFlags{ has_before: false, has_after: false };
    const slice = unsafe { s_ptr.?[0..s_len] };
    return WpPseudoFlags{
        has_before: wpContainsIgnoreCase(slice, "before"),
        has_after: wpContainsIgnoreCase(slice, "after"),
    };
}

fn wpScanStyleNodePseudos(wctx: WpCtx, sn: JSValue, ctx_ptr: usize, dom_epoch: f64, cssom_epoch: f64): WpPseudoFlags {
    if (!wpIsObj(sn)) return WpPseudoFlags{ has_before: false, has_after: false };
    const sn_ptr = unsafe { sn.u.uint64 };
    const slot_idx = @as(usize, @intCast((sn_ptr >> 4) & 31));
    const slot = wp_style_pseudo_cache[slot_idx];
    if (slot.ctx_ptr == ctx_ptr && slot.sn_ptr == sn_ptr && slot.dom_epoch == dom_epoch && slot.cssom_epoch == cssom_epoch) {
        return WpPseudoFlags{ has_before: slot.has_before, has_after: slot.has_after };
    }

    let flags = WpPseudoFlags{ has_before: true, has_after: true };
    const tag = wpGetElementTagLow(wctx, sn);
    if (!std.mem.eql(u8, tag, "link")) {
        let checked = false;
        const sh = wpGetPropStr(wctx.ctx, sn, "_sheet");
        defer JS_FreeValue(wctx.ctx, sh);
        if (wpIsObj(sh)) {
            const has_mut_v = wpGetPropStr(wctx.ctx, sh, "_hasCssomMutation");
            const has_mut = JS_ToBool(wctx.ctx, has_mut_v) > 0;
            JS_FreeValue(wctx.ctx, has_mut_v);
            const ct = wpGetPropStr(wctx.ctx, sh, "_cascadeCssText");
            defer JS_FreeValue(wctx.ctx, ct);
            if (ct.tag == JS_TAG_STRING) {
                let ct_len: usize = 0;
                const ct_ptr = JS_ToCStringLen2(wctx.ctx, &ct_len, ct, 0);
                if (ct_ptr != null) {
                    if (has_mut || ct_len > 0) {
                        const ct_slice = unsafe { ct_ptr.?[0..ct_len] };
                        flags = WpPseudoFlags{
                            has_before: ct_len >= 6 && wpContainsIgnoreCase(ct_slice, "before"),
                            has_after: ct_len >= 5 && wpContainsIgnoreCase(ct_slice, "after"),
                        };
                        checked = true;
                    }
                    JS_FreeCString(wctx.ctx, ct_ptr);
                } else {
                    wpClearEx(wctx.ctx);
                }
            }
        }
        if (!checked) {
            const tc = wpGetPropStr(wctx.ctx, sn, "textContent");
            defer JS_FreeValue(wctx.ctx, tc);
            flags = wpScanJsStrForPseudos(wctx.ctx, tc);
        }
    }

    wp_style_pseudo_cache[slot_idx] = WpStylePseudoScanSlot{
        ctx_ptr: ctx_ptr,
        sn_ptr: sn_ptr,
        dom_epoch: dom_epoch,
        cssom_epoch: cssom_epoch,
        has_before: flags.has_before,
        has_after: flags.has_after,
    };
    return flags;
}

fn wpHasAdoptedSheetsForEl(wctx: WpCtx, el: JSValue): bool {
    const od = wpGetPropStr(wctx.ctx, el, "ownerDocument");
    const doc = if (wpIsObj(od)) od else blk_doc: {
        JS_FreeValue(wctx.ctx, od);
        break :blk_doc wpGetPropStr(wctx.ctx, wctx.global_obj, "document");
    };
    defer JS_FreeValue(wctx.ctx, doc);
    if (wpIsObj(doc)) {
        const ad = wpGetPropStr(wctx.ctx, doc, "adoptedStyleSheets");
        defer JS_FreeValue(wctx.ctx, ad);
        if (wpIsObj(ad) && wpGetIntProp(wctx.ctx, ad, "length", 0) > 0) return true;
    }
    const grn = wpGetPropStr(wctx.ctx, el, "getRootNode");
    defer JS_FreeValue(wctx.ctx, grn);
    if (JS_IsFunction(wctx.ctx, grn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const root = JS_Call(wctx.ctx, grn, el, 0, unsafe { @ptrCast(&dummy[0]) });
        if (jsIsException(root)) {
            wpClearEx(wctx.ctx);
        } else {
            defer JS_FreeValue(wctx.ctx, root);
            if (wpIsObj(root) && wpGetIntProp(wctx.ctx, root, "nodeType", 0) == 11) {
                const rad = wpGetPropStr(wctx.ctx, root, "adoptedStyleSheets");
                defer JS_FreeValue(wctx.ctx, rad);
                if (wpIsObj(rad) && wpGetIntProp(wctx.ctx, rad, "length", 0) > 0) return true;
            }
        }
    }
    return false;
}

fn wpIsPseudoValNeedsFullMap(v: []const u8): bool {
    if (v.len == 0) return false;
    if (wpContainsIgnoreCase(v, "var(")) return true;
    if (wpEqlIgnoreCase(v, "inherit") || wpEqlIgnoreCase(v, "unset") ||
        wpEqlIgnoreCase(v, "revert") || wpEqlIgnoreCase(v, "revert-layer")) return true;
    return false;
}

fn wpMeasurePseudoDimPx(
    wctx: WpCtx,
    ps: []const u8,
    is_before: bool,
    is_horiz: bool,
    font_size: f64,
    style_nodes: JSValue,
    has_adopted: bool,
    ua_has_pseudo: bool,
    ctx_ptr: usize,
    dom_epoch: f64,
    cssom_epoch: f64,
): f64 {
    const filtered = JS_NewArray(wctx.ctx);
    defer JS_FreeValue(wctx.ctx, filtered);
    let filt_len: u32 = 0;
    if (wpIsObj(style_nodes)) {
        const sn_len = wpGetIntProp(wctx.ctx, style_nodes, "length", 0);
        let si: i32 = 0;
        while (si < sn_len) : (si += 1) {
            const sn = JS_GetPropertyUint32(wctx.ctx, style_nodes, @as(u32, @intCast(si)));
            if (!wpIsObj(sn)) {
                JS_FreeValue(wctx.ctx, sn);
                continue;
            }
            const fl = wpScanStyleNodePseudos(wctx, sn, ctx_ptr, dom_epoch, cssom_epoch);
            const match_ps = if (is_before) fl.has_before else fl.has_after;
            if (match_ps) {
                * = JS_SetPropertyUint32(wctx.ctx, filtered, filt_len, sn);
                filt_len += 1;
            } else {
                JS_FreeValue(wctx.ctx, sn);
            }
        }
    }

    if (filt_len == 0 && !has_adopted && !ua_has_pseudo) {
        return 0.0;
    }

    const own_map = wpNewEmptyJsMap(wctx);
    defer JS_FreeValue(wctx.ctx, own_map);
    const j_ps = jsNewString(wctx.ctx, ps);
    defer JS_FreeValue(wctx.ctx, j_ps);
    let cargs: [4]JSValue = [wctx.element, filtered, j_ps, own_map];
    const cres = wpCallWinHelper(
        wctx.ctx,
        wctx.global_obj,
        "__capsurf_win_collectElementOwnDeclarations",
        "collectElementOwnDeclarations",
        4,
        unsafe { @ptrCast(&cargs[0]) },
    );
    JS_FreeValue(wctx.ctx, cres);

    const cont = wpTrim(wpMapGet(wctx, own_map, "content"));
    const prop_k = if (is_horiz) "width" else "height";
    const pv = wpTrim(wpMapGet(wctx, own_map, prop_k));

    if (wpIsPseudoValNeedsFullMap(cont) || wpIsPseudoValNeedsFullMap(pv)) {
        const pmap = wpCollectRawComputedMapReadonly(wctx, wctx.element, ps);
        defer JS_FreeValue(wctx.ctx, pmap);
        const f_cont = wpTrim(wpMapGet(wctx, pmap, "content"));
        if (f_cont.len > 0 && !wpEqlIgnoreCase(f_cont, "none") && !wpEqlIgnoreCase(f_cont, "normal")) {
            const f_pv = wpTrim(wpMapGet(wctx, pmap, prop_k));
            if (f_pv.len > 0) {
                if (px := wpEvalCssLengthExpr(wctx, f_pv, null, font_size, null)) {
                    return px;
                }
            }
        }
        return 0.0;
    }

    if (cont.len == 0 || wpEqlIgnoreCase(cont, "none") || wpEqlIgnoreCase(cont, "normal")) {
        return 0.0;
    }
    if (pv.len > 0) {
        if (px := wpEvalCssLengthExpr(wctx, pv, null, font_size, null)) {
            return px;
        }
    }
    return 0.0;
}

fn wpMeasureIntrinsicAxisPx(wctx: WpCtx, is_horiz: bool, font_size: f64): f64 {
    wpEnsureIntrinsicCachesInit();
    const ctx_ptr = unsafe { @intFromPtr(wctx.ctx) };
    const el_nid = wpGetIntProp(wctx.ctx, wctx.element, "_nid", 0);
    const inline_epoch = wpGetFloatProp(wctx.ctx, wctx.global_obj, "__capsurf_inlineStyleEpoch", 0.0);
    const dom_epoch = wpGetFloatProp(wctx.ctx, wctx.global_obj, "__capsurf_domMutationEpoch", 0.0);
    const cssom_epoch = wpGetFloatProp(wctx.ctx, wctx.global_obj, "__capsurf_cssom_epoch", 0.0);
    const eff_cssom_epoch = cssom_epoch - inline_epoch;
    const fs_bits = @as(u64, @bitCast(font_size));

    if (el_nid > 0) {
        const slot_idx = @as(usize, @intCast(((@as(u32, @intCast(el_nid)) *% 2654435761) ^ (if (is_horiz) @as(u32, 1) else @as(u32, 0))) & 63));
        const slot = wp_intr_axis_cache[slot_idx];
        if (slot.ctx_ptr == ctx_ptr && slot.el_nid == el_nid &&
            slot.dom_epoch == dom_epoch && slot.cssom_epoch == cssom_epoch &&
            slot.fs_bits == fs_bits && slot.is_horiz == is_horiz) {
            return slot.val;
        }
    }

    let total: f64 = 0.0;
    let sn_args: [1]JSValue = [wctx.element];
    const style_nodes = wpCallWinHelper(
        wctx.ctx,
        wctx.global_obj,
        "__capsurf_win_getStyleNodesForElement",
        "getStyleNodesForElement",
        1,
        unsafe { @ptrCast(&sn_args[0]) },
    );
    defer JS_FreeValue(wctx.ctx, style_nodes);
    const has_adopted = wpHasAdoptedSheetsForEl(wctx, wctx.element);
    const ua_v = wpGetPropStr(wctx.ctx, wctx.global_obj, "__capsurf_tty_ua_css_text");
    const ua_flags = wpScanJsStrForPseudos(wctx.ctx, ua_v);
    JS_FreeValue(wctx.ctx, ua_v);

    const b_px = wpMeasurePseudoDimPx(wctx, "::before", true, is_horiz, font_size, style_nodes, has_adopted, ua_flags.has_before, ctx_ptr, 0.0, eff_cssom_epoch);
    if (b_px > 0.0) {
        if (is_horiz) {
            if (b_px > total) total = b_px;
        } else {
            total += b_px;
        }
    }
    const a_px = wpMeasurePseudoDimPx(wctx, "::after", false, is_horiz, font_size, style_nodes, has_adopted, ua_flags.has_after, ctx_ptr, 0.0, eff_cssom_epoch);
    if (a_px > 0.0) {
        if (is_horiz) {
            if (a_px > total) total = a_px;
        } else {
            total += a_px;
        }
    }

    const ch = wpGetPropStr(wctx.ctx, wctx.element, "children");
    defer JS_FreeValue(wctx.ctx, ch);
    if (wpIsObj(ch)) {
        const c_len = wpGetIntProp(wctx.ctx, ch, "length", 0);
        let ci: i32 = 0;
        while (ci < c_len) : (ci += 1) {
            const c_el = JS_GetPropertyUint32(wctx.ctx, ch, @as(u32, @intCast(ci)));
            defer JS_FreeValue(wctx.ctx, c_el);
            const c_px = if (is_horiz) wpComputeElementUsedWidthPx(wctx, c_el, 0) else wpComputeElementUsedHeightPx(wctx, c_el, 0);
            if (is_horiz) {
                if (c_px > total) total = c_px;
            } else {
                total += c_px;
            }
        }
    }

    if (el_nid > 0) {
        const slot_idx = @as(usize, @intCast(((@as(u32, @intCast(el_nid)) *% 2654435761) ^ (if (is_horiz) @as(u32, 1) else @as(u32, 0))) & 63));
        wp_intr_axis_cache[slot_idx] = WpIntrinsicAxisCacheSlot{
            ctx_ptr: ctx_ptr,
            el_nid: el_nid,
            dom_epoch: dom_epoch,
            cssom_epoch: cssom_epoch,
            fs_bits: fs_bits,
            is_horiz: is_horiz,
            val: total,
        };
    }
    return total;
}

fn wpMeasureIntrinsicW(wctx: WpCtx, font_size: f64): WpIntrinsicW {
    wpEnsureIntrinsicCachesInit();
    const ctx_ptr = unsafe { @intFromPtr(wctx.ctx) };
    const el_nid = wpGetIntProp(wctx.ctx, wctx.element, "_nid", 0);
    const inline_epoch = wpGetFloatProp(wctx.ctx, wctx.global_obj, "__capsurf_inlineStyleEpoch", 0.0);
    const dom_epoch = wpGetFloatProp(wctx.ctx, wctx.global_obj, "__capsurf_domMutationEpoch", 0.0);
    const cssom_epoch = wpGetFloatProp(wctx.ctx, wctx.global_obj, "__capsurf_cssom_epoch", 0.0);
    const eff_cssom_epoch = cssom_epoch - inline_epoch;
    const fs_bits = @as(u64, @bitCast(font_size));

    if (el_nid > 0) {
        const slot_idx = @as(usize, @intCast((@as(u32, @intCast(el_nid)) *% 2654435761) & 63));
        const slot = wp_intr_w_cache[slot_idx];
        if (slot.ctx_ptr == ctx_ptr && slot.el_nid == el_nid &&
            slot.dom_epoch == dom_epoch && slot.cssom_epoch == cssom_epoch &&
            slot.fs_bits == fs_bits) {
            return WpIntrinsicW{ min_w: slot.min_w, max_w: slot.max_w };
        }
    }

    let min_w: f64 = 0.0;
    let max_w: f64 = 0.0;
    let sn_args: [1]JSValue = [wctx.element];
    const style_nodes = wpCallWinHelper(
        wctx.ctx,
        wctx.global_obj,
        "__capsurf_win_getStyleNodesForElement",
        "getStyleNodesForElement",
        1,
        unsafe { @ptrCast(&sn_args[0]) },
    );
    defer JS_FreeValue(wctx.ctx, style_nodes);
    const has_adopted = wpHasAdoptedSheetsForEl(wctx, wctx.element);
    const ua_v = wpGetPropStr(wctx.ctx, wctx.global_obj, "__capsurf_tty_ua_css_text");
    const ua_flags = wpScanJsStrForPseudos(wctx.ctx, ua_v);
    JS_FreeValue(wctx.ctx, ua_v);

    const b_px = wpMeasurePseudoDimPx(wctx, "::before", true, true, font_size, style_nodes, has_adopted, ua_flags.has_before, ctx_ptr, 0.0, eff_cssom_epoch);
    if (b_px > min_w) min_w = b_px;
    if (b_px > max_w) max_w = b_px;
    const a_px = wpMeasurePseudoDimPx(wctx, "::after", false, true, font_size, style_nodes, has_adopted, ua_flags.has_after, ctx_ptr, 0.0, eff_cssom_epoch);
    if (a_px > min_w) min_w = a_px;
    if (a_px > max_w) max_w = a_px;

    const ff_low = wpToLowerAlloc(wctx.alloc, wpMapGet(wctx, wctx.computed_map, "font-family"));
    const is_ahem = std.mem.indexOf(u8, ff_low, "ahem") != null;
    const char_w: f64 = if (is_ahem) font_size else font_size * 0.5;

    let ch = wpGetPropStr(wctx.ctx, wctx.element, "firstChild");
    let text_max_chars: usize = 0;
    let cur_word_chars: usize = 0;
    let max_word_chars: usize = 0;
    let prev_ws = true;
    while (wpIsObj(ch)) {
        const nt = wpGetIntProp(wctx.ctx, ch, "nodeType", 0);
        if (nt == 3) {
            const tv = wpGetStrProp(wctx, ch, "nodeValue");
            let i: usize = 0;
            while (i < tv.len) : (i += 1) {
                const c = tv[i];
                if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0c) {
                    if (!prev_ws) {
                        if (cur_word_chars > max_word_chars) max_word_chars = cur_word_chars;
                        cur_word_chars = 0;
                        prev_ws = true;
                        text_max_chars += 1;
                    }
                } else {
                    if ((c & 0xc0) != 0x80) {
                        prev_ws = false;
                        cur_word_chars += 1;
                        text_max_chars += 1;
                    }
                }
            }
        } else if (nt == 1) {
            const cw = wpComputeElementUsedWidthPx(wctx, ch, 0);
            if (cw > min_w) min_w = cw;
            if (cw > max_w) max_w = cw;
        }
        const nxt = wpGetPropStr(wctx.ctx, ch, "nextSibling");
        JS_FreeValue(wctx.ctx, ch);
        ch = nxt;
    }
    JS_FreeValue(wctx.ctx, ch);
    if (cur_word_chars > max_word_chars) max_word_chars = cur_word_chars;
    if (prev_ws && text_max_chars > 0) text_max_chars -= 1;

    const tw_min = @as(f64, @floatFromInt(max_word_chars)) * char_w;
    const tw_max = @as(f64, @floatFromInt(text_max_chars)) * char_w;
    if (tw_min > min_w) min_w = tw_min;
    if (tw_max > max_w) max_w = tw_max;

    if (el_nid > 0) {
        const slot_idx = @as(usize, @intCast((@as(u32, @intCast(el_nid)) *% 2654435761) & 63));
        wp_intr_w_cache[slot_idx] = WpIntrinsicWCacheSlot{
            ctx_ptr: ctx_ptr,
            el_nid: el_nid,
            dom_epoch: dom_epoch,
            cssom_epoch: cssom_epoch,
            fs_bits: fs_bits,
            min_w: min_w,
            max_w: max_w,
        };
    }
    return WpIntrinsicW{ min_w: min_w, max_w: max_w };
}

fn wpIsIndefiniteHeightKw(v: []const u8): bool {
    if (v.len == 0) return true;
    return wpEqlIgnoreCase(v, "auto") ||
        wpEqlIgnoreCase(v, "initial") ||
        wpEqlIgnoreCase(v, "unset") ||
        wpEqlIgnoreCase(v, "revert") ||
        wpEqlIgnoreCase(v, "revert-layer") ||
        wpEqlIgnoreCase(v, "min-content") ||
        wpEqlIgnoreCase(v, "max-content") ||
        wpEqlIgnoreCase(v, "fit-content") ||
        wpEqlIgnoreCase(v, "content");
}

fn wpHasDefiniteCbH(wctx: WpCtx, st: *WpState, parent_el: JSValue): bool {
    const pos = wpTrim(if (st.pos.len > 0) st.pos else wpMapGet(wctx, wctx.computed_map, "position"));
    if (wpEqlIgnoreCase(pos, "fixed") || wpEqlIgnoreCase(pos, "absolute")) return true;

    let cur = JS_DupValue(wctx.ctx, parent_el);
    defer JS_FreeValue(wctx.ctx, cur);

    let depth: u32 = 0;
    while (depth < 32) : (depth += 1) {
        if (!wpIsObj(cur) || wpGetIntProp(wctx.ctx, cur, "nodeType", 0) != 1) return true;
        const tag_v = wpGetPropStr(wctx.ctx, cur, "tagName");
        const is_html = if (wpIsObj(tag_v) || wpIsNullOrUndef(tag_v)) false else wpEqlIgnoreCase(wpTrim(wpJsToStr(wctx, tag_v)), "html");
        JS_FreeValue(wctx.ctx, tag_v);
        if (is_html) return true;

        const rmap = wpCollectRawComputedMapReadonly(wctx, cur, "");
        defer JS_FreeValue(wctx.ctx, rmap);
        const wm = wpTrim(wpMapGet(wctx, rmap, "writing-mode"));
        const is_vert = wpStartsWithIgnoreCase(wm, "vertical-") || wpStartsWithIgnoreCase(wm, "sideways-");
        const phys_h = wpTrim(wpMapGet(wctx, rmap, "height"));
        const log_h = wpTrim(wpMapGet(wctx, rmap, if (is_vert) "inline-size" else "block-size"));

        if (wpIsIndefiniteHeightKw(phys_h) && wpIsIndefiniteHeightKw(log_h)) return false;

        const eff = if (!wpIsIndefiniteHeightKw(phys_h)) phys_h else log_h;
        if (std.mem.indexOfScalar(u8, eff, '%') != null) {
            if (wpStartsWithIgnoreCase(eff, "calc-size(")) {
                if (cs_p := parseCalcSize(wctx.alloc, eff) catch null) {
                    let has_pct = false;
                    if (cs_p.base_kind == .LengthExpr) {
                        if (pbr := cs_p.base_root) {
                            if (cs_p.arena.subtreeContainsUnit(pbr, .Percent)) has_pct = true;
                        }
                    }
                    let li: usize = 0;
                    while (!has_pct && li < cs_p.layer_roots.len) : (li += 1) {
                        if (cs_p.arena.subtreeContainsUnit(cs_p.layer_roots.items[li], .Percent)) has_pct = true;
                    }
                    if (!has_pct) return true;
                }
            }
            const nxt = wpGetPropStr(wctx.ctx, cur, "parentNode");
            JS_FreeValue(wctx.ctx, cur);
            cur = nxt;
            continue;
        }
        return true;
    }
    return true;
}

fn wpEvalCalcSizeUsedPx(wctx: WpCtx, st: *WpState, parent_el: JSValue, raw: []const u8, is_horiz: bool, font_size: f64): f64? {
    const s = wpTrim(raw);
    if (!wpStartsWithIgnoreCase(s, "calc-size(") || s.len < 12 || s[s.len - 1] != ')') return null;
    const cs = parseCalcSize(wctx.alloc, s) catch return null;
    const definite_cb = if (is_horiz) true else wpHasDefiniteCbH(wctx, st, parent_el);
    if (!definite_cb) {
        if (cs.base_kind == .LengthExpr) {
            if (br := cs.base_root) {
                if (cs.arena.subtreeContainsUnit(br, .Percent)) {
                    return wpMeasureIntrinsicAxisPx(wctx, false, font_size);
                }
            }
        }
    }
    const cb_axis = if (is_horiz) wpGetCbW(wctx, st) else if (definite_cb) wpGetCbH(wctx, st, parent_el) else 0.0;
    let basis_px: f64 = 0.0;
    const bk: CssCalcSizeBasisKind = cs.base_kind;
    switch (bk) {
        .Any, .LengthExpr => { basis_px = 0.0; },
        .Stretch, .Contain => {
            basis_px = if (definite_cb) cb_axis else wpMeasureIntrinsicAxisPx(wctx, false, font_size);
        },
        .Auto => {
            basis_px = if (is_horiz) cb_axis else wpMeasureIntrinsicAxisPx(wctx, false, font_size);
        },
        .MinContent => {
            if (is_horiz) {
                const intr = wpMeasureIntrinsicW(wctx, font_size);
                basis_px = intr.min_w;
            } else {
                basis_px = wpMeasureIntrinsicAxisPx(wctx, false, font_size);
            }
        },
        .MaxContent, .Content => {
            if (is_horiz) {
                const intr = wpMeasureIntrinsicW(wctx, font_size);
                basis_px = intr.max_w;
            } else {
                basis_px = wpMeasureIntrinsicAxisPx(wctx, false, font_size);
            }
        },
        .FitContent => {
            if (is_horiz) {
                const intr = wpMeasureIntrinsicW(wctx, font_size);
                basis_px = @min(intr.max_w, @max(intr.min_w, cb_axis));
            } else {
                basis_px = wpMeasureIntrinsicAxisPx(wctx, false, font_size);
            }
        },
    }
    const ev_ctx = CssMathEvalContext{
        basis_px: basis_px,
        percent_base_px: cb_axis,
        font_size_px: font_size,
        root_font_size_px: font_size,
        viewport_width_px: cb_axis,
        viewport_height_px: cb_axis,
        container_width_px: cb_axis,
        container_height_px: cb_axis,
        has_percent_base: true,
    };
    let res = cs.evalPx(ev_ctx) catch return null;
    if (res < 0.0) res = 0.0;
    return res;
}

struct WpAnchorBox {
    left: f64,
    top: f64,
    right: f64,
    bottom: f64,
    w: f64,
    h: f64,
}

fn wpIsAnchorIdentChar(c: u8): bool {
    return wpIsAlpha(c) || wpIsDigit(c) || c == '-' || c == '_';
}

fn wpIsDashedIdent(s: []const u8): bool {
    return s.len > 2 && s[0] == '-' && s[1] == '-';
}

fn wpHasAnchorFnCall(s: []const u8): bool {
    return wpContainsIgnoreCase(s, "anchor(") || wpContainsIgnoreCase(s, "anchor-size(");
}

fn wpIsInsetPropName(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "top") ||
        std.mem.eql(u8, prop, "right") ||
        std.mem.eql(u8, prop, "bottom") ||
        std.mem.eql(u8, prop, "left") ||
        std.mem.eql(u8, prop, "inset-block-start") ||
        std.mem.eql(u8, prop, "inset-block-end") ||
        std.mem.eql(u8, prop, "inset-inline-start") ||
        std.mem.eql(u8, prop, "inset-inline-end");
}

fn wpIsMinMaxSizePropName(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "min-width") ||
        std.mem.eql(u8, prop, "min-height") ||
        std.mem.eql(u8, prop, "max-width") ||
        std.mem.eql(u8, prop, "max-height") ||
        std.mem.eql(u8, prop, "min-block-size") ||
        std.mem.eql(u8, prop, "min-inline-size") ||
        std.mem.eql(u8, prop, "max-block-size") ||
        std.mem.eql(u8, prop, "max-inline-size");
}

fn wpIsMarginPropName(prop: []const u8): bool {
    return std.mem.startsWith(u8, prop, "margin-");
}

fn wpHasAnchorNameToken(anchor_name_val: []const u8, target: []const u8): bool {
    if (anchor_name_val.len == 0 || target.len == 0) return false;
    let i: usize = 0;
    while (i < anchor_name_val.len) {
        while (i < anchor_name_val.len && (anchor_name_val[i] == ' ' || anchor_name_val[i] == '\t' || anchor_name_val[i] == '\n' || anchor_name_val[i] == '\r' || anchor_name_val[i] == ',')) : (i += 1) {}
        const start = i;
        while (i < anchor_name_val.len && anchor_name_val[i] != ' ' && anchor_name_val[i] != '\t' && anchor_name_val[i] != '\n' && anchor_name_val[i] != '\r' && anchor_name_val[i] != ',') : (i += 1) {}
        if (i > start && std.mem.eql(u8, anchor_name_val[start..i], target)) return true;
    }
    return false;
}

fn wpFindAnchorElementRec(wctx: WpCtx, root: JSValue, my_nid: i32, anchor_name: []const u8, depth: i32, visited: *i32): JSValue {
    if (depth > 32 || visited.* >= 256 || !wpIsObj(root)) return jsNull();
    const children = wpGetPropStr(wctx.ctx, root, "children");
    defer JS_FreeValue(wctx.ctx, children);
    if (!wpIsObj(children)) return jsNull();
    const len = wpGetIntProp(wctx.ctx, children, "length", 0);
    let i: i32 = 0;
    while (i < len && visited.* < 256) : (i += 1) {
        visited.* += 1;
        const child = JS_GetPropertyUint32(wctx.ctx, children, i as u32);
        if (jsIsException(child)) {
            wpClearEx(wctx.ctx);
            continue;
        }
        if (!wpIsObj(child) || wpGetIntProp(wctx.ctx, child, "nodeType", 0) != 1) {
            JS_FreeValue(wctx.ctx, child);
            continue;
        }
        const c_nid = wpGetIntProp(wctx.ctx, child, "_nid", 0);
        if (!(my_nid > 0 && c_nid > 0 && c_nid == my_nid)) {
            const c_map = wpCollectRawComputedMapReadonly(wctx, child, "");
            const an_val = wpTrim(wpMapGet(wctx, c_map, "anchor-name"));
            JS_FreeValue(wctx.ctx, c_map);
            if (wpHasAnchorNameToken(an_val, anchor_name)) {
                return child;
            }
        }
        const found = wpFindAnchorElementRec(wctx, child, my_nid, anchor_name, depth + 1, visited);
        JS_FreeValue(wctx.ctx, child);
        if (wpIsObj(found)) return found;
    }
    return jsNull();
}

fn wpResolveAnchorBox(wctx: WpCtx, st: *WpState, anchor_name: []const u8, cb_w: f64, cb_h: f64, font_size: f64): WpAnchorBox? {
    if (!wpIsDashedIdent(anchor_name)) return null;
    const my_nid = wpGetIntProp(wctx.ctx, wctx.element, "_nid", 0);
    let search_root = jsNull();
    if (wpIsObj(st.cb_el) && wpGetIntProp(wctx.ctx, st.cb_el, "nodeType", 0) == 1) {
        search_root = JS_DupValue(wctx.ctx, st.cb_el);
    } else {
        const doc = wpGetPropStr(wctx.ctx, wctx.global_obj, "document");
        if (wpIsObj(doc)) {
            const de = wpGetPropStr(wctx.ctx, doc, "documentElement");
            if (wpIsObj(de)) search_root = de else JS_FreeValue(wctx.ctx, de);
        }
        JS_FreeValue(wctx.ctx, doc);
    }
    defer JS_FreeValue(wctx.ctx, search_root);
    if (!wpIsObj(search_root)) return null;

    let visited: i32 = 0;
    const anc_el = wpFindAnchorElementRec(wctx, search_root, my_nid, anchor_name, 0, &visited);
    if (!wpIsObj(anc_el)) {
        JS_FreeValue(wctx.ctx, anc_el);
        return null;
    }
    defer JS_FreeValue(wctx.ctx, anc_el);

    const anc_map = wpCollectRawComputedMapReadonly(wctx, anc_el, "");
    defer JS_FreeValue(wctx.ctx, anc_map);

    const anc_w = wpComputeElementUsedWidthPx(wctx, anc_el, 0);
    const anc_h = wpComputeElementUsedHeightPx(wctx, anc_el, 0);
    const anc_fs_raw = wpTrim(wpMapGet(wctx, anc_map, "font-size"));
    const anc_fs = if (anc_fs_raw.len > 0) (wpEvalCssLengthExpr(wctx, anc_fs_raw, null, font_size, null) ?? font_size) else font_size;

    let anc_left: f64 = 0.0;
    let anc_top: f64 = 0.0;
    const l_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, anc_map, "left")));
    const r_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, anc_map, "right")));
    if (l_raw.len > 0 && !std.mem.eql(u8, l_raw, "auto")) {
        anc_left = wpEvalCssLengthExpr(wctx, l_raw, cb_w, anc_fs, null) ?? 0.0;
    } else if (r_raw.len > 0 && !std.mem.eql(u8, r_raw, "auto")) {
        const rv = wpEvalCssLengthExpr(wctx, r_raw, cb_w, anc_fs, null) ?? 0.0;
        anc_left = cb_w - rv - anc_w;
    }
    const t_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, anc_map, "top")));
    const b_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, anc_map, "bottom")));
    if (t_raw.len > 0 && !std.mem.eql(u8, t_raw, "auto")) {
        anc_top = wpEvalCssLengthExpr(wctx, t_raw, cb_h, anc_fs, null) ?? 0.0;
    } else if (b_raw.len > 0 && !std.mem.eql(u8, b_raw, "auto")) {
        const bv = wpEvalCssLengthExpr(wctx, b_raw, cb_h, anc_fs, null) ?? 0.0;
        anc_top = cb_h - bv - anc_h;
    }

    return WpAnchorBox{
        left: anc_left,
        top: anc_top,
        right: anc_left + anc_w,
        bottom: anc_top + anc_h,
        w: anc_w,
        h: anc_h,
    };
}

fn wpResolveAnchorSidePx(box: WpAnchorBox, prop: []const u8, side_raw: []const u8, cb_w: f64, cb_h: f64): f64? {
    const side = side_raw;
    const is_left = std.mem.eql(u8, prop, "left") || std.mem.eql(u8, prop, "inset-inline-start");
    const is_right = std.mem.eql(u8, prop, "right") || std.mem.eql(u8, prop, "inset-inline-end");
    const is_top = std.mem.eql(u8, prop, "top") || std.mem.eql(u8, prop, "inset-block-start");
    const is_bottom = std.mem.eql(u8, prop, "bottom") || std.mem.eql(u8, prop, "inset-block-end");

    if (is_left || is_right) {
        if (std.mem.eql(u8, side, "left") || std.mem.eql(u8, side, "start") || std.mem.eql(u8, side, "self-start") || std.mem.eql(u8, side, "inline-start") || std.mem.eql(u8, side, "self-inline-start")) {
            return if (is_right) (cb_w - box.left) else box.left;
        }
        if (std.mem.eql(u8, side, "right") || std.mem.eql(u8, side, "end") || std.mem.eql(u8, side, "self-end") || std.mem.eql(u8, side, "inline-end") || std.mem.eql(u8, side, "self-inline-end")) {
            return if (is_right) (cb_w - box.right) else box.right;
        }
        if (std.mem.eql(u8, side, "center")) {
            const mid = (box.left + box.right) * 0.5;
            return if (is_right) (cb_w - mid) else mid;
        }
        if (std.mem.eql(u8, side, "inside")) {
            return if (is_right) (cb_w - box.right) else box.left;
        }
        if (std.mem.eql(u8, side, "outside")) {
            return if (is_right) (cb_w - box.left) else box.right;
        }
        if (side.len > 1 && side[side.len - 1] == '%') {
            if (pct := std.fmt.parseFloat(f64, side[0 .. side.len - 1]) catch null) {
                const pos_x = box.left + box.w * (pct / 100.0);
                return if (is_right) (cb_w - pos_x) else pos_x;
            }
        }
        return null;
    }
    if (is_top || is_bottom) {
        if (std.mem.eql(u8, side, "top") || std.mem.eql(u8, side, "start") || std.mem.eql(u8, side, "self-start") || std.mem.eql(u8, side, "block-start") || std.mem.eql(u8, side, "self-block-start")) {
            return if (is_bottom) (cb_h - box.top) else box.top;
        }
        if (std.mem.eql(u8, side, "bottom") || std.mem.eql(u8, side, "end") || std.mem.eql(u8, side, "self-end") || std.mem.eql(u8, side, "block-end") || std.mem.eql(u8, side, "self-block-end")) {
            return if (is_bottom) (cb_h - box.bottom) else box.bottom;
        }
        if (std.mem.eql(u8, side, "center")) {
            const mid = (box.top + box.bottom) * 0.5;
            return if (is_bottom) (cb_h - mid) else mid;
        }
        if (std.mem.eql(u8, side, "inside")) {
            return if (is_bottom) (cb_h - box.bottom) else box.top;
        }
        if (std.mem.eql(u8, side, "outside")) {
            return if (is_bottom) (cb_h - box.top) else box.bottom;
        }
        if (side.len > 1 && side[side.len - 1] == '%') {
            if (pct := std.fmt.parseFloat(f64, side[0 .. side.len - 1]) catch null) {
                const pos_y = box.top + box.h * (pct / 100.0);
                return if (is_bottom) (cb_h - pos_y) else pos_y;
            }
        }
        return null;
    }
    return null;
}

fn wpResolveAnchorSizePx(box: WpAnchorBox, prop: []const u8, size_kw: []const u8): f64? {
    if (size_kw.len == 0) {
        const is_vert = std.mem.eql(u8, prop, "height") || std.mem.eql(u8, prop, "min-height") || std.mem.eql(u8, prop, "max-height") ||
            std.mem.eql(u8, prop, "block-size") || std.mem.eql(u8, prop, "min-block-size") || std.mem.eql(u8, prop, "max-block-size") ||
            std.mem.eql(u8, prop, "top") || std.mem.eql(u8, prop, "bottom") || std.mem.eql(u8, prop, "inset-block-start") || std.mem.eql(u8, prop, "inset-block-end") ||
            std.mem.eql(u8, prop, "margin-top") || std.mem.eql(u8, prop, "margin-bottom") || std.mem.eql(u8, prop, "margin-block-start") || std.mem.eql(u8, prop, "margin-block-end");
        return if (is_vert) box.h else box.w;
    }
    if (std.mem.eql(u8, size_kw, "width") || std.mem.eql(u8, size_kw, "inline") || std.mem.eql(u8, size_kw, "self-inline")) return box.w;
    if (std.mem.eql(u8, size_kw, "height") || std.mem.eql(u8, size_kw, "block") || std.mem.eql(u8, size_kw, "self-block")) return box.h;
    return null;
}

fn wpSubstituteAnchorCalls(
    wctx: WpCtx,
    st: *WpState,
    prop: []const u8,
    expr: []const u8,
    default_anchor: []const u8,
    cb_w: f64,
    cb_h: f64,
    font_size: f64,
    depth: i32,
): ([]const u8)? {
    if (depth > 8) return null;
    if (!wpHasAnchorFnCall(expr)) return expr;
    const is_inset = wpIsInsetPropName(prop);
    let out = OwnedBytes.init(wctx.alloc);
    let i: usize = 0;
    while (i < expr.len) {
        const at_boundary = (i == 0 || !wpIsAnchorIdentChar(expr[i - 1]));
        if (at_boundary) {
            let fn_len: usize = 0;
            let is_size = false;
            if (i + 12 <= expr.len && wpStartsWithIgnoreCase(expr[i..], "anchor-size(")) {
                fn_len = 12;
                is_size = true;
            } else if (i + 7 <= expr.len && wpStartsWithIgnoreCase(expr[i..], "anchor(")) {
                fn_len = 7;
                is_size = false;
            }
            if (fn_len > 0) {
                let pd: i32 = 1;
                let j: usize = i + fn_len;
                while (j < expr.len && pd > 0) : (j += 1) {
                    if (expr[j] == '(') pd += 1
                    else if (expr[j] == ')') pd -= 1;
                }
                if (pd != 0) return null;
                const inner = expr[i + fn_len .. j - 1];
                let pd2: i32 = 0;
                let comma_idx: usize? = null;
                let comma_count: usize = 0;
                let k: usize = 0;
                while (k < inner.len) : (k += 1) {
                    const ch = inner[k];
                    if (ch == '(') pd2 += 1
                    else if (ch == ')') pd2 -= 1
                    else if (ch == ',' && pd2 == 0) {
                        if (comma_count == 0) comma_idx = k;
                        comma_count += 1;
                    }
                }
                if (pd2 != 0 || comma_count > 1) return null;
                const head = wpTrim(if (ci := comma_idx) inner[0..ci] else inner);
                let resolved_px: f64? = null;
                if (is_size || is_inset) {
                    const htoks = wpSplitWs(wctx.alloc, head);
                    let anc_name: []const u8 = default_anchor;
                    let kw: []const u8 = "";
                    let args_ok = true;
                    if (is_size) {
                        if (htoks.len == 0) {
                            kw = "";
                        } else if (htoks.len == 1) {
                            if (wpIsDashedIdent(htoks[0])) anc_name = htoks[0]
                            else kw = wpToLowerAlloc(wctx.alloc, htoks[0]);
                        } else if (htoks.len == 2) {
                            if (wpIsDashedIdent(htoks[0])) {
                                anc_name = htoks[0];
                                kw = wpToLowerAlloc(wctx.alloc, htoks[1]);
                            } else if (wpIsDashedIdent(htoks[1])) {
                                kw = wpToLowerAlloc(wctx.alloc, htoks[0]);
                                anc_name = htoks[1];
                            } else {
                                args_ok = false;
                            }
                        } else {
                            args_ok = false;
                        }
                    } else {
                        if (htoks.len == 1) {
                            kw = wpToLowerAlloc(wctx.alloc, htoks[0]);
                        } else if (htoks.len == 2) {
                            if (wpIsDashedIdent(htoks[0])) {
                                anc_name = htoks[0];
                                kw = wpToLowerAlloc(wctx.alloc, htoks[1]);
                            } else if (wpIsDashedIdent(htoks[1])) {
                                kw = wpToLowerAlloc(wctx.alloc, htoks[0]);
                                anc_name = htoks[1];
                            } else {
                                args_ok = false;
                            }
                        } else {
                            args_ok = false;
                        }
                    }
                    if (args_ok && wpIsDashedIdent(anc_name)) {
                        if (box := wpResolveAnchorBox(wctx, st, anc_name, cb_w, cb_h, font_size)) {
                            if (is_size) {
                                resolved_px = wpResolveAnchorSizePx(box, prop, kw);
                            } else {
                                resolved_px = wpResolveAnchorSidePx(box, prop, kw, cb_w, cb_h);
                            }
                        }
                    }
                }
                if (px := resolved_px) {
                    out.appendSlice(wpFormatCssPx(wctx, px)) catch return null;
                } else if (ci := comma_idx) {
                    const fb_raw = wpTrim(inner[ci + 1 ..]);
                    if (fb_raw.len == 0) return null;
                    if (fb_res := wpSubstituteAnchorCalls(wctx, st, prop, fb_raw, default_anchor, cb_w, cb_h, font_size, depth + 1)) {
                        if (fb_res.len == 0 || wpHasAnchorFnCall(fb_res)) return null;
                        out.appendSlice(fb_res) catch return null;
                    } else {
                        return null;
                    }
                } else {
                    return null;
                }
                i = j;
                continue;
            }
        }
        out.appendByte(expr[i]) catch return null;
        i += 1;
    }
    return out.toOwnedSlice() catch null;
}

fn wpAnchorPropInitialValue(prop: []const u8): []const u8 {
    if (std.mem.eql(u8, prop, "max-width") ||
        std.mem.eql(u8, prop, "max-height") ||
        std.mem.eql(u8, prop, "max-block-size") ||
        std.mem.eql(u8, prop, "max-inline-size"))
    {
        return "none";
    }
    if (wpIsMarginPropName(prop)) return "0px";
    return "auto";
}

fn wpStripCssComments(alloc: std.mem.Allocator, css: []const u8): []const u8 {
    if (std.mem.indexOf(u8, css, "/*") == null) return css;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < css.len) {
        if (i + 1 < css.len && css[i] == '/' && css[i + 1] == '*') {
            i += 2;
            while (i + 1 < css.len && !(css[i] == '*' && css[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < css.len) i += 2 else i = css.len;
            continue;
        }
        out.appendByte(css[i]) catch return css;
        i += 1;
    }
    let res_css: []const u8 = css;
    if (o := out.toOwnedSlice() catch null) {
        res_css = o;
    }
    return res_css;
}

fn wpFindPositionTryDeclBlock(wctx: WpCtx, want_name: []const u8): []const u8 {
    if (!wpIsDashedIdent(want_name)) return "";
    let doc = jsUndefined();
    if (wpIsObj(wctx.element)) {
        doc = wpGetPropStr(wctx.ctx, wctx.element, "ownerDocument");
    }
    if (!wpIsObj(doc)) {
        JS_FreeValue(wctx.ctx, doc);
        doc = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "document");
    }
    defer JS_FreeValue(wctx.ctx, doc);
    if (!wpIsObj(doc)) return "";
    const root_el = wpGetPropStr(wctx.ctx, doc, "documentElement");
    defer JS_FreeValue(wctx.ctx, root_el);
    if (!wpIsObj(root_el)) return "";

    let found_body: []const u8 = "";
    let cur = JS_DupValue(wctx.ctx, root_el);
    defer JS_FreeValue(wctx.ctx, cur);
    let steps: usize = 0;
    while (wpIsObj(cur) && steps < 4096) : (steps += 1) {
        const tag_v = wpGetPropStr(wctx.ctx, cur, "tagName");
        const is_style = if (wpIsObj(tag_v) || wpIsNullOrUndef(tag_v)) false else wpEqlIgnoreCase(wpJsToStr(wctx, tag_v), "style");
        JS_FreeValue(wctx.ctx, tag_v);
        if (is_style) {
            const tc_v = wpGetPropStr(wctx.ctx, cur, "textContent");
            if (!wpIsObj(tc_v) && !wpIsNullOrUndef(tc_v)) {
                const raw_css = wpJsToStr(wctx, tc_v);
                if (wpContainsIgnoreCase(raw_css, "@position-try")) {
                    const clean = wpStripCssComments(wctx.alloc, raw_css);
                    let pos: usize = 0;
                    while (pos < clean.len) {
                        const open_opt = std.mem.indexOfScalarPos(u8, clean, pos, '{');
                        if (open_opt == null) break;
                        const open = open_opt.?;
                        const header = wpTrim(clean[pos..open]);
                        let depth: i32 = 1;
                        let close = open + 1;
                        while (close < clean.len && depth > 0) : (close += 1) {
                            if (clean[close] == '{') depth += 1 else if (clean[close] == '}') depth -= 1;
                        }
                        const body = if (close > open + 1) wpTrim(clean[(open + 1)..(close - 1)]) else "";
                        pos = close;
                        if (header.len > 13 && wpStartsWithIgnoreCase(header, "@position-try")) {
                            const rname = wpTrim(header[13..]);
                            if (std.mem.eql(u8, rname, want_name)) {
                                found_body = body;
                            }
                        }
                    }
                }
            }
            JS_FreeValue(wctx.ctx, tc_v);
        }
        const first = wpGetPropStr(wctx.ctx, cur, "firstElementChild");
        if (wpIsObj(first)) {
            JS_FreeValue(wctx.ctx, cur);
            cur = first;
            continue;
        }
        JS_FreeValue(wctx.ctx, first);
        let moved = false;
        while (wpIsObj(cur)) {
            const sib = wpGetPropStr(wctx.ctx, cur, "nextElementSibling");
            if (wpIsObj(sib)) {
                JS_FreeValue(wctx.ctx, cur);
                cur = sib;
                moved = true;
                break;
            }
            JS_FreeValue(wctx.ctx, sib);
            const par = wpGetPropStr(wctx.ctx, cur, "parentElement");
            JS_FreeValue(wctx.ctx, cur);
            cur = par;
            if (!wpIsObj(cur)) break;
        }
        if (!moved) break;
    }
    return found_body;
}

fn wpApplyTryTacticToProp(prop: []const u8, flip_block: bool, flip_inline: bool, flip_start: bool): []const u8 {
    let p = prop;
    if (flip_block) {
        if (std.mem.eql(u8, p, "top")) p = "bottom"
        else if (std.mem.eql(u8, p, "bottom")) p = "top"
        else if (std.mem.eql(u8, p, "margin-top")) p = "margin-bottom"
        else if (std.mem.eql(u8, p, "margin-bottom")) p = "margin-top"
        else if (std.mem.eql(u8, p, "inset-block-start")) p = "inset-block-end"
        else if (std.mem.eql(u8, p, "inset-block-end")) p = "inset-block-start";
    }
    if (flip_inline) {
        if (std.mem.eql(u8, p, "left")) p = "right"
        else if (std.mem.eql(u8, p, "right")) p = "left"
        else if (std.mem.eql(u8, p, "margin-left")) p = "margin-right"
        else if (std.mem.eql(u8, p, "margin-right")) p = "margin-left"
        else if (std.mem.eql(u8, p, "inset-inline-start")) p = "inset-inline-end"
        else if (std.mem.eql(u8, p, "inset-inline-end")) p = "inset-inline-start";
    }
    if (flip_start) {
        if (std.mem.eql(u8, p, "top")) p = "left"
        else if (std.mem.eql(u8, p, "left")) p = "top"
        else if (std.mem.eql(u8, p, "bottom")) p = "right"
        else if (std.mem.eql(u8, p, "right")) p = "bottom"
        else if (std.mem.eql(u8, p, "margin-top")) p = "margin-left"
        else if (std.mem.eql(u8, p, "margin-left")) p = "margin-top"
        else if (std.mem.eql(u8, p, "margin-bottom")) p = "margin-right"
        else if (std.mem.eql(u8, p, "margin-right")) p = "margin-bottom"
        else if (std.mem.eql(u8, p, "width")) p = "height"
        else if (std.mem.eql(u8, p, "height")) p = "width"
        else if (std.mem.eql(u8, p, "min-width")) p = "min-height"
        else if (std.mem.eql(u8, p, "min-height")) p = "min-width"
        else if (std.mem.eql(u8, p, "max-width")) p = "max-height"
        else if (std.mem.eql(u8, p, "max-height")) p = "max-width";
    }
    return p;
}

fn wpFlipAnchorSideKeywords(alloc: std.mem.Allocator, val: []const u8, flip_block: bool, flip_inline: bool): []const u8 {
    if ((!flip_block && !flip_inline) || !wpHasAnchorFnCall(val)) return val;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    let anchor_depth: i32 = 0;
    while (i < val.len) {
        if (i + 7 <= val.len && wpStartsWithIgnoreCase(val[i..], "anchor(")) {
            out.appendSlice(val[i..(i + 7)]) catch return val;
            i += 7;
            anchor_depth += 1;
            continue;
        }
        if (anchor_depth > 0) {
            if (val[i] == '(') {
                anchor_depth += 1;
                out.appendByte('(') catch return val;
                i += 1;
                continue;
            }
            if (val[i] == ')') {
                anchor_depth -= 1;
                out.appendByte(')') catch return val;
                i += 1;
                continue;
            }
            const ch = val[i];
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '-') {
                const start = i;
                while (i < val.len && ((val[i] >= 'a' && val[i] <= 'z') || (val[i] >= 'A' && val[i] <= 'Z') || val[i] == '-' || (val[i] >= '0' && val[i] <= '9'))) : (i += 1) {}
                const tok = val[start..i];
                if (flip_block && wpEqlIgnoreCase(tok, "top")) {
                    out.appendSlice("bottom") catch return val;
                } else if (flip_block && wpEqlIgnoreCase(tok, "bottom")) {
                    out.appendSlice("top") catch return val;
                } else if (flip_inline && wpEqlIgnoreCase(tok, "left")) {
                    out.appendSlice("right") catch return val;
                } else if (flip_inline && wpEqlIgnoreCase(tok, "right")) {
                    out.appendSlice("left") catch return val;
                } else {
                    out.appendSlice(tok) catch return val;
                }
                continue;
            }
        }
        out.appendByte(val[i]) catch return val;
        i += 1;
    }
    let res_val: []const u8 = val;
    if (o := out.toOwnedSlice() catch null) {
        res_val = o;
    }
    return res_val;
}

fn wpApplyPositionTryFallback(wctx: WpCtx, st: *WpState, font_size: f64, cb_w: f64, cb_h: f64): bool {
    if (!std.mem.eql(u8, st.pos, "absolute") && !std.mem.eql(u8, st.pos, "fixed")) return false;
    const ptf_raw = wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "position-try-fallbacks") ?? "none");
    if (ptf_raw.len == 0 || wpEqlIgnoreCase(ptf_raw, "none")) return false;

    const w_raw = wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "width") ?? "auto");
    const h_raw = wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "height") ?? "auto");
    const el_w = if (!wpEqlIgnoreCase(w_raw, "auto")) (wpEvalCssLengthExpr(wctx, w_raw, cb_w, font_size, null) ?? 0.0) else 0.0;
    const el_h = if (!wpEqlIgnoreCase(h_raw, "auto")) (wpEvalCssLengthExpr(wctx, h_raw, cb_h, font_size, null) ?? 0.0) else 0.0;

    let overflows = false;
    if (lv := wpMapGetOpt(wctx, wctx.computed_map, "left")) {
        const lt = wpTrim(lv);
        if (lt.len > 0 && !wpEqlIgnoreCase(lt, "auto")) {
            if (lpx := wpEvalCssLengthExpr(wctx, lt, cb_w, font_size, null)) {
                if (lpx < 0.0 || lpx + el_w > cb_w) overflows = true;
            }
        }
    }
    if (!overflows) {
        if (rv := wpMapGetOpt(wctx, wctx.computed_map, "right")) {
            const rt = wpTrim(rv);
            if (rt.len > 0 && !wpEqlIgnoreCase(rt, "auto")) {
                if (rpx := wpEvalCssLengthExpr(wctx, rt, cb_w, font_size, null)) {
                    if (rpx < 0.0 || rpx + el_w > cb_w) overflows = true;
                }
            }
        }
    }
    if (!overflows) {
        if (tv := wpMapGetOpt(wctx, wctx.computed_map, "top")) {
            const tt = wpTrim(tv);
            if (tt.len > 0 && !wpEqlIgnoreCase(tt, "auto")) {
                if (tpx := wpEvalCssLengthExpr(wctx, tt, cb_h, font_size, null)) {
                    if (tpx < 0.0 || tpx + el_h > cb_h) overflows = true;
                }
            }
        }
    }
    if (!overflows) {
        if (bv := wpMapGetOpt(wctx, wctx.computed_map, "bottom")) {
            const bt = wpTrim(bv);
            if (bt.len > 0 && !wpEqlIgnoreCase(bt, "auto")) {
                if (bpx := wpEvalCssLengthExpr(wctx, bt, cb_h, font_size, null)) {
                    if (bpx < 0.0 || bpx + el_h > cb_h) overflows = true;
                }
            }
        }
    }
    if (!overflows) return false;

    let entry_start: usize = 0;
    let ei: usize = 0;
    while (ei <= ptf_raw.len) : (ei += 1) {
        if (ei != ptf_raw.len && ptf_raw[ei] != ',') continue;
        const entry = wpTrim(ptf_raw[entry_start..ei]);
        entry_start = ei + 1;
        if (entry.len == 0) continue;

        let try_name: []const u8 = "";
        let flip_block = false;
        let flip_inline = false;
        let flip_start = false;
        const toks = wpSplitWs(wctx.alloc, entry);
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            const tok = toks[ti];
            if (wpIsDashedIdent(tok)) {
                try_name = tok;
            } else if (wpEqlIgnoreCase(tok, "flip-block")) {
                flip_block = true;
            } else if (wpEqlIgnoreCase(tok, "flip-inline")) {
                flip_inline = true;
            } else if (wpEqlIgnoreCase(tok, "flip-start")) {
                flip_start = true;
            }
        }
        if (try_name.len == 0) continue;
        const decls = wpFindPositionTryDeclBlock(wctx, try_name);
        if (decls.len == 0) continue;

        let ds: usize = 0;
        let di: usize = 0;
        let depth: i32 = 0;
        while (di <= decls.len) : (di += 1) {
            const at_end = di == decls.len;
            const c: u8 = if (at_end) ';' else decls[di];
            if (c == '(') depth += 1 else if (c == ')') depth -= 1 else if (c == ';' && depth == 0) {
                const stmt = wpTrim(decls[ds..di]);
                ds = di + 1;
                if (stmt.len == 0) continue;
                if (colon := std.mem.indexOfScalar(u8, stmt, ':')) {
                    const raw_prop = wpToLowerAlloc(wctx.alloc, wpTrim(stmt[0..colon]));
                    const raw_val = wpTrim(stmt[(colon + 1)..]);
                    if (raw_prop.len == 0 || raw_val.len == 0) continue;
                    const mapped_prop = wpApplyTryTacticToProp(raw_prop, flip_block, flip_inline, flip_start);
                    const mapped_val = wpFlipAnchorSideKeywords(wctx.alloc, raw_val, flip_block, flip_inline);
                    wpMapSet(wctx.ctx, wctx.computed_map, mapped_prop, mapped_val);
                }
            }
        }
        return true;
    }
    return false;
}

fn wpResolveAnchorFunctions(wctx: WpCtx, st: *WpState, font_size: f64) {
    const anchor_props: [24][]const u8 = [
        "top", "right", "bottom", "left",
        "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end",
        "width", "height", "min-width", "max-width", "min-height", "max-height",
        "block-size", "inline-size", "min-block-size", "max-block-size", "min-inline-size", "max-inline-size",
        "margin-top", "margin-right", "margin-bottom", "margin-left",
    ];
    let default_anchor: []const u8 = "";
    const pa_raw = wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "position-anchor") ?? "auto");
    if (wpIsDashedIdent(pa_raw)) default_anchor = pa_raw;

    let has_cb = false;
    let cb_w: f64 = 0.0;
    let cb_h: f64 = 0.0;

    let pass: i32 = 0;
    while (pass < 2) : (pass += 1) {
        let pi: usize = 0;
        while (pi < anchor_props.len) : (pi += 1) {
            const prop = anchor_props[pi];
            if (raw := wpMapGetOpt(wctx, wctx.computed_map, prop)) {
                if (raw.len == 0 || !wpHasAnchorFnCall(raw)) continue;
                if (!has_cb) {
                    cb_w = wpGetCbW(wctx, st);
                    const vh = wpGetViewportMetrics(wctx, wctx.element).vh;
                    cb_h = if (wpIsObj(st.cb_el) && wpGetIntProp(wctx.ctx, st.cb_el, "nodeType", 0) == 1)
                        wpComputeElementUsedHeightPx(wctx, st.cb_el, 0)
                    else
                        vh;
                    has_cb = true;
                }
                if (sub := wpSubstituteAnchorCalls(wctx, st, prop, raw, default_anchor, cb_w, cb_h, font_size, 0)) {
                    const sub_t = wpTrim(sub);
                    if (sub_t.len == 0 || wpHasAnchorFnCall(sub_t)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, prop, wpAnchorPropInitialValue(prop));
                        continue;
                    }
                    const is_min_max = wpIsMinMaxSizePropName(prop);
                    const is_margin = wpIsMarginPropName(prop);
                    const has_pct = std.mem.indexOfScalar(u8, sub_t, '%') != null;
                    if (is_min_max && has_pct) {
                        wpMapSet(wctx.ctx, wctx.computed_map, prop, sub_t);
                    } else {
                        const is_vert = std.mem.eql(u8, prop, "top") || std.mem.eql(u8, prop, "bottom") ||
                            std.mem.eql(u8, prop, "inset-block-start") || std.mem.eql(u8, prop, "inset-block-end") ||
                            std.mem.eql(u8, prop, "height") || std.mem.eql(u8, prop, "block-size") ||
                            std.mem.eql(u8, prop, "min-height") || std.mem.eql(u8, prop, "max-height") ||
                            std.mem.eql(u8, prop, "min-block-size") || std.mem.eql(u8, prop, "max-block-size");
                        const basis = if (is_margin) cb_w else if (is_vert) cb_h else cb_w;
                        if (px := wpEvalCssLengthExpr(wctx, sub_t, basis, font_size, null)) {
                            if (!std.math.isNan(px) && !std.math.isInf(px)) {
                                const is_sizing = std.mem.eql(u8, prop, "width") || std.mem.eql(u8, prop, "height") ||
                                    std.mem.eql(u8, prop, "block-size") || std.mem.eql(u8, prop, "inline-size") || is_min_max;
                                const final_px = if (is_sizing && px < 0.0) 0.0 else px;
                                wpMapSet(wctx.ctx, wctx.computed_map, prop, wpFormatCssPx(wctx, final_px));
                                if (std.mem.eql(u8, prop, "width")) {
                                    wpSetPropStr(wctx.ctx, wctx.computed_map, "_anchorResolvedWidth", jsBool(true));
                                    wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyWidth", jsBool(false));
                                } else if (std.mem.eql(u8, prop, "height")) {
                                    wpSetPropStr(wctx.ctx, wctx.computed_map, "_anchorResolvedHeight", jsBool(true));
                                    wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyHeight", jsBool(false));
                                } else if (std.mem.eql(u8, prop, "block-size")) {
                                    wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyBlockSize", jsBool(false));
                                } else if (std.mem.eql(u8, prop, "inline-size")) {
                                    wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyInlineSize", jsBool(false));
                                }
                            } else {
                                wpMapSet(wctx.ctx, wctx.computed_map, prop, sub_t);
                            }
                        } else {
                            wpMapSet(wctx.ctx, wctx.computed_map, prop, sub_t);
                        }
                    }
                } else {
                    wpMapSet(wctx.ctx, wctx.computed_map, prop, wpAnchorPropInitialValue(prop));
                }
            }
        }
        if (pass == 0) {
            const ptf_raw = wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "position-try-fallbacks") ?? "none");
            if (ptf_raw.len == 0 || wpEqlIgnoreCase(ptf_raw, "none")) break;
            if (!has_cb) {
                cb_w = wpGetCbW(wctx, st);
                const vh = wpGetViewportMetrics(wctx, wctx.element).vh;
                cb_h = if (wpIsObj(st.cb_el) && wpGetIntProp(wctx.ctx, st.cb_el, "nodeType", 0) == 1)
                    wpComputeElementUsedHeightPx(wctx, st.cb_el, 0)
                else
                    vh;
                has_cb = true;
            }
            if (!wpApplyPositionTryFallback(wctx, st, font_size, cb_w, cb_h)) break;
        }
    }
}

fn wpApplyUsedValuesPart1(wctx: WpCtx): bool {
    if (!wpIsObj(wctx.element) || wpGetIntProp(wctx.ctx, wctx.element, "nodeType", 0) != 1) return true;

    wpApplySiblingFunctions(wctx);
    wpApplyInheritFunctions(wctx);
    wpApplyRandomItemFunctions(wctx);

    if (wpMapHas(wctx.ctx, wctx.computed_map, "flow-tolerance")) {
        const ft = wpTrim(wpMapGet(wctx, wctx.computed_map, "flow-tolerance"));
        const ft_low = wpToLowerAlloc(wctx.alloc, ft);
        if (std.mem.eql(u8, ft_low, "normal") || std.mem.eql(u8, ft_low, "infinite")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "flow-tolerance", ft_low);
        } else if (std.mem.indexOfScalar(u8, ft, '%') == null) {
            const fs_opt = wpMapGetOpt(wctx, wctx.computed_map, "font-size");
            let fs_val: f64 = 16.0;
            if (fs_str := fs_opt) {
                fs_val = wpEvalCssLengthExpr(wctx, fs_str, 16.0, 16.0, null) ?? 16.0;
                if (fs_val == 0.0) fs_val = 16.0;
            }
            if (px := wpEvalCssLengthExpr(wctx, ft, null, fs_val, null)) {
                if (!std.math.isNan(px) && !std.math.isInf(px)) {
                    wpMapSet(wctx.ctx, wctx.computed_map, "flow-tolerance", wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px));
                }
            }
        }
    }

    if (wctx.normalized_pseudo.len > 0) {
        const fs_str = wpMapGetOpt(wctx, wctx.computed_map, "font-size") ?? "16px";
        let p_fs = wpEvalCssLengthExpr(wctx, fs_str, 16.0, 16.0, null) ?? 16.0;
        if (p_fs == 0.0) p_fs = 16.0;
        const sm_props: [4][]const u8 = [ "scroll-margin-top", "scroll-margin-right", "scroll-margin-bottom", "scroll-margin-left" ];
        let i: usize = 0;
        while (i < sm_props.len) : (i += 1) {
            const smp = sm_props[i];
            if (wpMapHas(wctx.ctx, wctx.computed_map, smp)) {
                const raw = wpTrim(wpMapGet(wctx, wctx.computed_map, smp));
                if (px := wpEvalCssLengthExpr(wctx, raw, null, p_fs, null)) {
                    if (!std.math.isNan(px) && !std.math.isInf(px)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, smp, wpFormatCssPx(wctx, px));
                    }
                }
            }
        }
        const np = wctx.normalized_pseudo;
        if (std.mem.eql(u8, np, "::first-letter") || std.mem.eql(u8, np, "::first-line")) {
            const flt_raw = wpMapGetOpt(wctx, wctx.computed_map, "float") ?? "none";
            const pos_raw = wpMapGetOpt(wctx, wctx.computed_map, "position") ?? "static";
            const disp_raw = wpMapGetOpt(wctx, wctx.computed_map, "display") ?? "inline";
            const flt = wpToLowerAlloc(wctx.alloc, wpTrim(flt_raw));
            const pos = wpToLowerAlloc(wctx.alloc, wpTrim(pos_raw));
            const disp = wpToLowerAlloc(wctx.alloc, wpTrim(disp_raw));
            if (std.mem.eql(u8, disp, "none")) {
                wpMapSet(wctx.ctx, wctx.computed_map, "display", "none");
            } else if (std.mem.eql(u8, np, "::first-letter") &&
                ((flt.len > 0 && !std.mem.eql(u8, flt, "none")) || std.mem.eql(u8, pos, "absolute") || std.mem.eql(u8, pos, "fixed")))
            {
                wpMapSet(wctx.ctx, wctx.computed_map, "display", "block");
            } else {
                wpMapSet(wctx.ctx, wctx.computed_map, "display", "inline");
            }
            wpMapSet(wctx.ctx, wctx.computed_map, "position", "static");
        } else if (std.mem.eql(u8, np, "::before") || std.mem.eql(u8, np, "::after")) {
            const disp = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "display")));
            if (std.mem.eql(u8, disp, "block math")) {
                wpMapSet(wctx.ctx, wctx.computed_map, "display", "block");
            } else if (std.mem.eql(u8, disp, "math") || std.mem.eql(u8, disp, "inline math")) {
                wpMapSet(wctx.ctx, wctx.computed_map, "display", "inline");
            }
        } else if (std.mem.eql(u8, np, "::backdrop")) {
            if (!wpMapHas(wctx.ctx, wctx.computed_map, "position")) {
                wpMapSet(wctx.ctx, wctx.computed_map, "position", "fixed");
            }
            const bps: [4][]const u8 = [ "top", "right", "bottom", "left" ];
            let bi: usize = 0;
            while (bi < bps.len) : (bi += 1) {
                if (!wpMapHas(wctx.ctx, wctx.computed_map, bps[bi])) {
                    wpMapSet(wctx.ctx, wctx.computed_map, bps[bi], "0px");
                }
            }
        }
        if (std.mem.eql(u8, np, "::marker")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "display", "inline");
            wpMapSet(wctx.ctx, wctx.computed_map, "position", "static");
            wpMapSet(wctx.ctx, wctx.computed_map, "float", "none");
            if (wpMapGet(wctx, wctx.computed_map, "list-style-image").len == 0) wpMapSet(wctx.ctx, wctx.computed_map, "list-style-image", "none");
            if (wpMapGet(wctx, wctx.computed_map, "list-style-position").len == 0) wpMapSet(wctx.ctx, wctx.computed_map, "list-style-position", "outside");
            if (wpMapGet(wctx, wctx.computed_map, "list-style-type").len == 0) wpMapSet(wctx.ctx, wctx.computed_map, "list-style-type", "disc");
        }
        const is_hl_p = std.mem.eql(u8, np, "::selection") ||
            std.mem.eql(u8, np, "::target-text") ||
            std.mem.eql(u8, np, "::search-text") ||
            std.mem.eql(u8, np, "::spelling-error") ||
            std.mem.eql(u8, np, "::grammar-error") ||
            std.mem.startsWith(u8, np, "::highlight(");
        if (is_hl_p) {
            const orig_map = wpCollectRawComputedMap(wctx, wctx.element, "");
            defer JS_FreeValue(wctx.ctx, orig_map);
            wpApplyUsedValuesRecursive(wctx, wctx.element, orig_map, "");
            const orig_col_opt = wpMapGetOpt(wctx, orig_map, "color");
            let orig_col: []const u8 = "rgb(0, 0, 0)";
            if (oc := orig_col_opt) {
                if (oc.len > 0) orig_col = oc;
            }
            const hl_col = wpTrim(wpMapGet(wctx, wctx.computed_map, "color"));
            const resolved_col = if (hl_col.len == 0 || wpEqlIgnoreCase(hl_col, "currentcolor"))
                orig_col
            else
                wpNormalizeSingleColor(wctx, hl_col);
            wpMapSet(wctx.ctx, wctx.computed_map, "color", resolved_col);
            const hl_bg = wpTrim(wpMapGet(wctx, wctx.computed_map, "background-color"));
            if (wpEqlIgnoreCase(hl_bg, "currentcolor")) {
                wpMapSet(wctx.ctx, wctx.computed_map, "background-color", resolved_col);
            } else if (hl_bg.len > 0) {
                wpMapSet(wctx.ctx, wctx.computed_map, "background-color", wpNormalizeSingleColor(wctx, hl_bg));
            }
            if (wpMapHas(wctx.ctx, wctx.computed_map, "text-shadow")) {
                const orig_fs_str = wpMapGetOpt(wctx, orig_map, "font-size") ?? "16px";
                let orig_fs = wpEvalCssLengthExpr(wctx, orig_fs_str, 16.0, 16.0, null) ?? 16.0;
                if (orig_fs == 0.0) orig_fs = 16.0;
                const ts_val = wpMapGet(wctx, wctx.computed_map, "text-shadow");
                wpMapSet(wctx.ctx, wctx.computed_map, "text-shadow", wpResolveTextShadowValue(wctx, ts_val, orig_fs, resolved_col));
            }
        }
        return true;
    }

    // font-size (lines 4948..4984)
    let cached_parent_fs: f64? = null;
    if (fs_raw := wpMapGetOpt(wctx, wctx.computed_map, "font-size")) {
        const fst = wpToLowerAlloc(wctx.alloc, wpTrim(fs_raw));
        if (std.mem.eql(u8, fst, "0")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "font-size", "0px");
        } else if (kw_px := wpFontAbsKwPx(fst)) {
            wpMapSet(wctx.ctx, wctx.computed_map, "font-size", std.fmt.allocPrint(wctx.alloc, "{d}px", .{@as(i32, @intFromFloat(kw_px))}) catch "16px");
        } else if (std.mem.eql(u8, fst, "larger")) {
            const p_fs = cached_parent_fs ?? wpGetParentFontSize(wctx);
            cached_parent_fs = p_fs;
            const val = @round(p_fs * 1.2 * 100.0) / 100.0;
            wpMapSet(wctx.ctx, wctx.computed_map, "font-size", wpFormatCssPx(wctx, val));
        } else if (std.mem.eql(u8, fst, "smaller")) {
            const p_fs = cached_parent_fs ?? wpGetParentFontSize(wctx);
            cached_parent_fs = p_fs;
            const val = @round((p_fs / 1.2) * 100.0) / 100.0;
            wpMapSet(wctx.ctx, wctx.computed_map, "font-size", wpFormatCssPx(wctx, val));
        } else if (!std.mem.eql(u8, fst, "inherit") &&
            !std.mem.eql(u8, fst, "initial") &&
            !std.mem.eql(u8, fst, "unset") &&
            !std.mem.eql(u8, fst, "revert") &&
            !std.mem.eql(u8, fst, "revert-layer"))
        {
            const parent_fs = cached_parent_fs ?? wpGetParentFontSize(wctx);
            cached_parent_fs = parent_fs;
            const fs_owner_doc = wpGetPropStr(wctx.ctx, wctx.element, "ownerDocument");
            defer JS_FreeValue(wctx.ctx, fs_owner_doc);
            const fs_doc_el = wpGetPropStr(wctx.ctx, fs_owner_doc, "documentElement");
            defer JS_FreeValue(wctx.ctx, fs_doc_el);
            const is_root_el = wpIsObj(fs_doc_el) && wpSameJs(wctx.element, fs_doc_el);
            const fs_lh_opt: f64? = if (is_root_el) 22.0 else null;
            if (fpx := wpEvalCssLengthExpr(wctx, wpTrim(fs_raw), parent_fs, parent_fs, fs_lh_opt)) {
                if (!std.math.isNan(fpx) && !std.math.isInf(fpx)) {
                    wpMapSet(wctx.ctx, wctx.computed_map, "font-size", wpFormatCssPx(wctx, if (fpx < 0.0) 0.0 else fpx));
                }
            }
        }
    } else {
        wpMapSet(wctx.ctx, wctx.computed_map, "font-size", "16px");
    }

    // z-index (lines 4985..5006)
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "z-index")) {
        wpMapSet(wctx.ctx, wctx.computed_map, "z-index", "auto");
    } else {
        const zi_raw = wpTrim(wpMapGet(wctx, wctx.computed_map, "z-index"));
        if (wpHasMathFnPrefix(zi_raw)) {
            let zi_fs: f64 = 16.0;
            if (fs_str := wpMapGetOpt(wctx, wctx.computed_map, "font-size")) {
                if (fsv := wpEvalCssLengthExpr(wctx, wpTrim(fs_str), 16.0, 16.0, null)) {
                    if (!std.math.isNan(fsv) && !std.math.isInf(fsv) && fsv >= 0.0) zi_fs = fsv;
                }
            }
            let zi_num: f64? = null;
            if (wpStartsWithIgnoreCase(zi_raw, "clamp(") && zi_raw[zi_raw.len - 1] == ')') {
                const inn = zi_raw[6 .. zi_raw.len - 1];
                let c1: usize? = null;
                let c2: usize? = null;
                let d: i32 = 0;
                let ci: usize = 0;
                while (ci < inn.len) : (ci += 1) {
                    if (inn[ci] == '(') d += 1
                    else if (inn[ci] == ')' && d > 0) d -= 1
                    else if (d == 0 && inn[ci] == ',') {
                        if (c1 == null) c1 = ci
                        else if (c2 == null) { c2 = ci; break; }
                    }
                }
                if (idx1 := c1) {
                    if (idx2 := c2) {
                        const s0 = wpTrim(inn[0..idx1]);
                        const s1 = wpTrim(inn[idx1 + 1 .. idx2]);
                        const s2 = wpTrim(inn[idx2 + 1 ..]);
                        const a0_opt: f64? = if (wpEqlIgnoreCase(s0, "none")) -std.math.inf(f64) else (std.fmt.parseFloat(f64, s0) catch null) ?? wpEvalCssLengthExpr(wctx, s0, 0.0, zi_fs, null);
                        const a1_opt: f64? = (std.fmt.parseFloat(f64, s1) catch null) ?? wpEvalCssLengthExpr(wctx, s1, 0.0, zi_fs, null);
                        const a2_opt: f64? = if (wpEqlIgnoreCase(s2, "none")) std.math.inf(f64) else (std.fmt.parseFloat(f64, s2) catch null) ?? wpEvalCssLengthExpr(wctx, s2, 0.0, zi_fs, null);
                        if (a0 := a0_opt) {
                            if (a1 := a1_opt) {
                                if (a2 := a2_opt) {
                                    if (!std.math.isNan(a0) && !std.math.isNan(a1) && !std.math.isNan(a2)) {
                                        const mn = if (a1 < a2) a1 else a2;
                                        zi_num = if (a0 > mn) a0 else mn;
                                    }
                                }
                            }
                        }
                    }
                }
            } else {
                zi_num = wpEvalCssLengthExpr(wctx, zi_raw, 0.0, zi_fs, null);
            }
            if (zn := zi_num) {
                if (!std.math.isNan(zn) && !std.math.isInf(zn)) {
                    const r_str = std.fmt.allocPrint(wctx.alloc, "{d}", .{@as(i64, @intFromFloat(@floor(zn + 0.5)))}) catch "0";
                    wpMapSet(wctx.ctx, wctx.computed_map, "z-index", r_str);
                }
            }
        }
    }

    // defaultAutoProps (lines 5007..5012)
    const default_auto_props: [5][]const u8 = [ "top", "right", "bottom", "left", "flex-basis" ];
    let ai: usize = 0;
    while (ai < default_auto_props.len) : (ai += 1) {
        if (!wpMapHas(wctx.ctx, wctx.computed_map, default_auto_props[ai])) {
            wpMapSet(wctx.ctx, wctx.computed_map, default_auto_props[ai], "auto");
        }
    }

    // position (lines 5013..5018)
    const raw_pos = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "position")));
    if (!std.mem.eql(u8, raw_pos, "static") &&
        !std.mem.eql(u8, raw_pos, "relative") &&
        !std.mem.eql(u8, raw_pos, "absolute") &&
        !std.mem.eql(u8, raw_pos, "fixed") &&
        !std.mem.eql(u8, raw_pos, "sticky"))
    {
        wpMapSet(wctx.ctx, wctx.computed_map, "position", "static");
    } else {
        wpMapSet(wctx.ctx, wctx.computed_map, "position", raw_pos);
    }

    if (!wpMapHas(wctx.ctx, wctx.computed_map, "flex-direction")) wpMapSet(wctx.ctx, wctx.computed_map, "flex-direction", "row");
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "flex-wrap")) wpMapSet(wctx.ctx, wctx.computed_map, "flex-wrap", "nowrap");
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "flex-grow")) wpMapSet(wctx.ctx, wctx.computed_map, "flex-grow", "0");
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "flex-shrink")) wpMapSet(wctx.ctx, wctx.computed_map, "flex-shrink", "1");

    const el_tag_low = wpGetElementTagLow(wctx, wctx.element);
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "white-space") &&
        !wpMapHas(wctx.ctx, wctx.computed_map, "white-space-collapse") &&
        !wpMapHas(wctx.ctx, wctx.computed_map, "text-wrap-mode"))
    {
        if (std.mem.eql(u8, el_tag_low, "pre") ||
            std.mem.eql(u8, el_tag_low, "xmp") ||
            std.mem.eql(u8, el_tag_low, "listing") ||
            std.mem.eql(u8, el_tag_low, "plaintext"))
        {
            wpMapSet(wctx.ctx, wctx.computed_map, "white-space-collapse", "preserve");
            wpMapSet(wctx.ctx, wctx.computed_map, "text-wrap-mode", "nowrap");
            wpMapSet(wctx.ctx, wctx.computed_map, "white-space", "pre");
        } else if (std.mem.eql(u8, el_tag_low, "textarea")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "white-space-collapse", "preserve");
            wpMapSet(wctx.ctx, wctx.computed_map, "text-wrap-mode", "wrap");
            wpMapSet(wctx.ctx, wctx.computed_map, "white-space", "pre-wrap");
        }
    }

    const default_zero_margins: [4][]const u8 = [ "margin-top", "margin-right", "margin-bottom", "margin-left" ];
    let mi: usize = 0;
    while (mi < default_zero_margins.len) : (mi += 1) {
        if (!wpMapHas(wctx.ctx, wctx.computed_map, default_zero_margins[mi])) {
            wpMapSet(wctx.ctx, wctx.computed_map, default_zero_margins[mi], "0px");
        }
    }

    if (wpMapHas(wctx.ctx, wctx.computed_map, "rotate")) {
        const rot_raw = wpTrim(wpMapGet(wctx, wctx.computed_map, "rotate"));
        if (!wpHasMathFnPrefix(rot_raw) && !wpContainsCssMathFn(rot_raw)) {
            if (deg := wpEvalCssAngleDeg(wctx, rot_raw)) {
                if (!std.math.isNan(deg) && !std.math.isInf(deg)) {
                    wpMapSet(wctx.ctx, wctx.computed_map, "rotate", std.fmt.allocPrint(wctx.alloc, "{s}deg", .{wpFmtNum6(wctx.alloc, deg)}) catch rot_raw);
                }
            }
        }
    }

    // display (lines 5048..5117)
    const disp_raw = wpMapGetOpt(wctx, wctx.computed_map, "display") ?? wpGetDefaultDisplay(wctx, wctx.element);
    let disp = wpToLowerAlloc(wctx.alloc, wpTrim(disp_raw));
    if (cd := wpCanonicalizeDisplay(wctx, disp)) {
        disp = cd;
        wpMapSet(wctx.ctx, wctx.computed_map, "display", disp);
    }
    const owner_doc = wpGetPropStr(wctx.ctx, wctx.element, "ownerDocument");
    defer JS_FreeValue(wctx.ctx, owner_doc);
    const doc_el = wpGetPropStr(wctx.ctx, owner_doc, "documentElement");
    defer JS_FreeValue(wctx.ctx, doc_el);
    const ns_uri = wpGetStrProp(wctx, wctx.element, "namespaceURI");

    if (std.mem.eql(u8, disp, "initial") || std.mem.eql(u8, disp, "unset")) {
        disp = "inline";
        wpMapSet(wctx.ctx, wctx.computed_map, "display", "inline");
    } else if (std.mem.eql(u8, disp, "contents") && wpSameJs(wctx.element, doc_el)) {
        disp = "block";
        wpMapSet(wctx.ctx, wctx.computed_map, "display", "block");
    } else if ((wctx.normalized_pseudo.len > 0 || ns_uri.len == 0 || std.mem.indexOf(u8, ns_uri, "MathML") == null) &&
        (std.mem.eql(u8, disp, "math") || std.mem.eql(u8, disp, "inline math") || std.mem.eql(u8, disp, "math inline") ||
        std.mem.eql(u8, disp, "block math") || std.mem.eql(u8, disp, "math block")))
    {
        disp = if (std.mem.eql(u8, disp, "block math") || std.mem.eql(u8, disp, "math block")) "block" else "inline";
        wpMapSet(wctx.ctx, wctx.computed_map, "display", disp);
    }
    if (std.mem.eql(u8, disp, "-webkit-box") || std.mem.eql(u8, disp, "-webkit-inline-box")) {
        const box_orient = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "-webkit-box-orient")));
        const wlc_raw = wpTrim(wpMapGet(wctx, wctx.computed_map, "-webkit-line-clamp"));
        const lc_raw = wpTrim(wpMapGet(wctx, wctx.computed_map, "line-clamp"));
        const cont_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "continue")));
        const has_wlc = wlc_raw.len > 0 && !std.mem.eql(u8, wlc_raw, "none");
        const has_lc = lc_raw.len > 0 && !std.mem.eql(u8, lc_raw, "none");
        const has_cont = std.mem.eql(u8, cont_raw, "discard");
        if (std.mem.eql(u8, box_orient, "vertical") && (has_wlc || has_lc || has_cont)) {
            disp = if (std.mem.eql(u8, disp, "-webkit-box")) "flow-root" else "inline-block";
            wpMapSet(wctx.ctx, wctx.computed_map, "display", disp);
        }
    }
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "display")) {
        wpMapSet(wctx.ctx, wctx.computed_map, "display", disp);
    }
    {
        const pos_raw2 = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "position") ?? "static"));
        const fl_raw2 = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "float") ?? "none"));
        let is_fg_child = false;
        if (!std.mem.eql(u8, disp, "none") && !std.mem.eql(u8, disp, "contents")) {
            let lp = wpGetPropStr(wctx.ctx, wctx.element, "parentElement");
            while (wpIsObj(lp) && wpGetIntProp(wctx.ctx, lp, "nodeType", 0) == 1) {
                const lp_map = wpCollectRawComputedMapReadonly(wctx, lp, "");
                defer JS_FreeValue(wctx.ctx, lp_map);
                const lp_disp_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, lp_map, "display") ?? wpGetDefaultDisplay(wctx, lp)));
                const lp_disp = wpCanonicalizeDisplay(wctx, lp_disp_raw) ?? lp_disp_raw;
                if (std.mem.eql(u8, lp_disp, "contents")) {
                    const next_lp = wpGetPropStr(wctx.ctx, lp, "parentElement");
                    JS_FreeValue(wctx.ctx, lp);
                    lp = next_lp;
                    continue;
                }
                if (std.mem.eql(u8, lp_disp, "flex") || std.mem.eql(u8, lp_disp, "inline-flex") ||
                    std.mem.eql(u8, lp_disp, "grid") || std.mem.eql(u8, lp_disp, "inline-grid") ||
                    std.mem.eql(u8, lp_disp, "grid-lanes") || std.mem.eql(u8, lp_disp, "inline-grid-lanes") ||
                    std.mem.eql(u8, lp_disp, "inline grid-lanes"))
                {
                    is_fg_child = true;
                }
                break;
            }
            JS_FreeValue(wctx.ctx, lp);
        }
        if (std.mem.eql(u8, pos_raw2, "absolute") || std.mem.eql(u8, pos_raw2, "fixed") ||
            (fl_raw2.len > 0 && !std.mem.eql(u8, fl_raw2, "none")) || is_fg_child)
        {
            if (b_disp := wpBlockifyDisplay(disp)) {
                disp = b_disp;
                wpMapSet(wctx.ctx, wctx.computed_map, "display", disp);
            }
        }
    }

    if (!wpMapHas(wctx.ctx, wctx.computed_map, "content-visibility")) wpMapSet(wctx.ctx, wctx.computed_map, "content-visibility", "visible");
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "visibility")) wpMapSet(wctx.ctx, wctx.computed_map, "visibility", "visible");
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "pointer-events") && !wpIsSvgElement(wctx, wctx.element)) {
        wpMapSet(wctx.ctx, wctx.computed_map, "pointer-events", "auto");
    }

    if (!wpMapHas(wctx.ctx, wctx.computed_map, "contain")) {
        wpMapSet(wctx.ctx, wctx.computed_map, "contain", "none");
    } else {
        const c_raw = wpTrim(wpMapGet(wctx, wctx.computed_map, "contain"));
        const toks = wpSplitCssTokens(wctx, c_raw);
        if (toks.len == 1 && (std.mem.eql(u8, toks[0], "none") || std.mem.eql(u8, toks[0], "strict") || std.mem.eql(u8, toks[0], "content"))) {
            wpMapSet(wctx.ctx, wctx.computed_map, "contain", toks[0]);
        } else {
            let has_size = false;
            let has_inline_size = false;
            let has_layout = false;
            let has_style = false;
            let has_paint = false;
            let ti: usize = 0;
            while (ti < toks.len) : (ti += 1) {
                const t = wpToLowerAlloc(wctx.alloc, toks[ti]);
                if (std.mem.eql(u8, t, "size")) has_size = true
                else if (std.mem.eql(u8, t, "inline-size")) has_inline_size = true
                else if (std.mem.eql(u8, t, "layout")) has_layout = true
                else if (std.mem.eql(u8, t, "style")) has_style = true
                else if (std.mem.eql(u8, t, "paint")) has_paint = true;
            }
            if (has_size && has_layout && has_style && has_paint) {
                wpMapSet(wctx.ctx, wctx.computed_map, "contain", "strict");
            } else if (!has_size && !has_inline_size && has_layout && has_style && has_paint) {
                wpMapSet(wctx.ctx, wctx.computed_map, "contain", "content");
            } else {
                let parts = ManagedVec<[]const u8>.init(wctx.alloc);
                if (has_size) parts.push("size") catch return true
                else if (has_inline_size) parts.push("inline-size") catch return true;
                if (has_layout) parts.push("layout") catch return true;
                if (has_style) parts.push("style") catch return true;
                if (has_paint) parts.push("paint") catch return true;
                wpMapSet(wctx.ctx, wctx.computed_map, "contain", if (parts.items.len > 0) wpJoin(wctx.alloc, parts.items, " ") else "none");
            }
        }
    }

    const intrinsic_props: [4][]const u8 = [ "contain-intrinsic-width", "contain-intrinsic-height", "contain-intrinsic-inline-size", "contain-intrinsic-block-size" ];
    let ip_i: usize = 0;
    while (ip_i < intrinsic_props.len) : (ip_i += 1) {
        const pk = intrinsic_props[ip_i];
        if (!wpMapHas(wctx.ctx, wctx.computed_map, pk)) {
            wpMapSet(wctx.ctx, wctx.computed_map, pk, "none");
        } else {
            const raw = wpTrim(wpMapGet(wctx, wctx.computed_map, pk));
            const toks = wpSplitWs(wctx.alloc, raw);
            if (toks.len == 1) {
                const t0 = wpToLowerAlloc(wctx.alloc, toks[0]);
                if (std.mem.eql(u8, t0, "none")) {
                    wpMapSet(wctx.ctx, wctx.computed_map, pk, "none");
                } else {
                    if (px := wpEvalCssLengthExpr(wctx, t0, 0.0, 16.0, null)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, pk, wpFormatCssPx(wctx, px));
                    } else {
                        wpMapSet(wctx.ctx, wctx.computed_map, pk, t0);
                    }
                }
            } else if (toks.len == 2 && wpEqlIgnoreCase(toks[0], "auto")) {
                const t1 = wpToLowerAlloc(wctx.alloc, toks[1]);
                if (std.mem.eql(u8, t1, "none")) {
                    wpMapSet(wctx.ctx, wctx.computed_map, pk, "auto none");
                } else {
                    if (px := wpEvalCssLengthExpr(wctx, t1, 0.0, 16.0, null)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, pk, std.fmt.allocPrint(wctx.alloc, "auto {s}", .{wpFormatCssPx(wctx, px)}) catch "auto none");
                    } else {
                        wpMapSet(wctx.ctx, wctx.computed_map, pk, std.fmt.allocPrint(wctx.alloc, "auto {s}", .{t1}) catch "auto none");
                    }
                }
            }
        }
    }

    if (wpMapHas(wctx.ctx, wctx.computed_map, "font")) {
        const f_low = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "font")));
        if (std.mem.eql(u8, f_low, "caption") ||
            std.mem.eql(u8, f_low, "icon") ||
            std.mem.eql(u8, f_low, "menu") ||
            std.mem.eql(u8, f_low, "message-box") ||
            std.mem.eql(u8, f_low, "small-caption") ||
            std.mem.eql(u8, f_low, "status-bar"))
        {
            wpMapDelete(wctx.ctx, wctx.computed_map, "font");
            if (!wpMapHas(wctx.ctx, wctx.computed_map, "font-style")) wpMapSet(wctx.ctx, wctx.computed_map, "font-style", "normal");
            if (!wpMapHas(wctx.ctx, wctx.computed_map, "font-variant-caps")) wpMapSet(wctx.ctx, wctx.computed_map, "font-variant-caps", "normal");
            if (!wpMapHas(wctx.ctx, wctx.computed_map, "font-weight")) wpMapSet(wctx.ctx, wctx.computed_map, "font-weight", "400");
            if (!wpMapHas(wctx.ctx, wctx.computed_map, "font-width")) wpMapSet(wctx.ctx, wctx.computed_map, "font-width", "100%");
            if (!wpMapHas(wctx.ctx, wctx.computed_map, "font-size")) wpMapSet(wctx.ctx, wctx.computed_map, "font-size", "16px");
            if (!wpMapHas(wctx.ctx, wctx.computed_map, "line-height")) wpMapSet(wctx.ctx, wctx.computed_map, "line-height", "normal");
            if (!wpMapHas(wctx.ctx, wctx.computed_map, "font-family")) wpMapSet(wctx.ctx, wctx.computed_map, "font-family", "sans-serif");
        }
    }
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "font-size") && wpMapHas(wctx.ctx, wctx.computed_map, "font")) {
        if (fm := wpExtractFontSizeFromShorthand(wpMapGet(wctx, wctx.computed_map, "font"))) {
            wpMapSet(wctx.ctx, wctx.computed_map, "font-size", fm);
        }
    }
    const fs_str = wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "font-size") ?? "16px");
    let font_size: f64 = 16.0;
    if (fs_px := wpParsePlainPx(fs_str)) {
        font_size = fs_px;
    } else {
        const parent_fs_resolved = cached_parent_fs ?? wpGetParentFontSize(wctx);
        cached_parent_fs = parent_fs_resolved;
        font_size = wpEvalCssLengthExpr(wctx, fs_str, parent_fs_resolved, parent_fs_resolved, null) ?? parent_fs_resolved;
        if (std.math.isNan(font_size) || std.math.isInf(font_size)) font_size = parent_fs_resolved;
        if (font_size < 0.0) font_size = 0.0;
    }
    wpMapSet(wctx.ctx, wctx.computed_map, "font-size", wpFormatCssPx(wctx, font_size));

    const is_dark_color_scheme = std.mem.eql(u8, wpResolveElementUsedColorScheme(wctx), "dark");

    // resolveMinMaxSizing & minMaxProps (lines 5571..5603)
    const min_max_props: [4][]const u8 = [ "min-width", "max-width", "min-height", "max-height" ];
    let mm_i: usize = 0;
    while (mm_i < min_max_props.len) : (mm_i += 1) {
        const mp = min_max_props[mm_i];
        if (mv := wpMapGetOpt(wctx, wctx.computed_map, mp)) {
            if (mv.len > 0) {
                wpMapSet(wctx.ctx, wctx.computed_map, mp, wpResolveMinMaxSizing(wctx, mv, font_size));
            }
        }
    }

    if (!wpMapHas(wctx.ctx, wctx.computed_map, "overflow-anchor")) wpMapSet(wctx.ctx, wctx.computed_map, "overflow-anchor", "auto");
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "scroll-snap-stop")) wpMapSet(wctx.ctx, wctx.computed_map, "scroll-snap-stop", "normal");
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "scroll-snap-type")) wpMapSet(wctx.ctx, wctx.computed_map, "scroll-snap-type", "none");
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "scroll-snap-align")) wpMapSet(wctx.ctx, wctx.computed_map, "scroll-snap-align", "none");

    if (!wpMapHas(wctx.ctx, wctx.computed_map, "shape-image-threshold")) {
        wpMapSet(wctx.ctx, wctx.computed_map, "shape-image-threshold", "0");
    } else {
        const raw = wpTrim(wpMapGet(wctx, wctx.computed_map, "shape-image-threshold"));
        let num: f64? = null;
        if (wpEndsWithIgnoreCase(raw, "%")) {
            if (v := std.fmt.parseFloat(f64, raw[0 .. raw.len - 1]) catch null) num = v / 100.0;
        } else if (wpIsPlainNumber(raw)) {
            num = std.fmt.parseFloat(f64, raw) catch null;
        } else if (wpStartsWithIgnoreCase(raw, "calc(") ||
            wpStartsWithIgnoreCase(raw, "min(") ||
            wpStartsWithIgnoreCase(raw, "max(") ||
            wpStartsWithIgnoreCase(raw, "clamp("))
        {
            num = wpEvalCssLengthExpr(wctx, raw, null, font_size, null);
        }
        if (n := num) {
            if (!std.math.isNan(n) && !std.math.isInf(n)) {
                let clamped = n;
                if (clamped < 0.0) clamped = 0.0;
                if (clamped > 1.0) clamped = 1.0;
                wpMapSet(wctx.ctx, wctx.computed_map, "shape-image-threshold", wpFmtNum6(wctx.alloc, clamped));
            }
        }
    }
    if (!wpMapHas(wctx.ctx, wctx.computed_map, "shape-margin")) {
        wpMapSet(wctx.ctx, wctx.computed_map, "shape-margin", "0px");
    } else {
        const raw = wpTrim(wpMapGet(wctx, wctx.computed_map, "shape-margin"));
        if (std.mem.indexOfScalar(u8, raw, '%') == null) {
            if (px := wpEvalCssLengthExpr(wctx, raw, null, font_size, null)) {
                if (!std.math.isNan(px) && !std.math.isInf(px)) {
                    wpMapSet(wctx.ctx, wctx.computed_map, "shape-margin", wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px));
                }
            }
        }
    }

    const scroll_margin_props: [8][]const u8 = [
        "scroll-margin-top", "scroll-margin-right", "scroll-margin-bottom", "scroll-margin-left",
        "scroll-margin-block-start", "scroll-margin-block-end",
        "scroll-margin-inline-start", "scroll-margin-inline-end",
    ];
    let sm_i: usize = 0;
    while (sm_i < scroll_margin_props.len) : (sm_i += 1) {
        const p = scroll_margin_props[sm_i];
        if (!wpMapHas(wctx.ctx, wctx.computed_map, p)) {
            wpMapSet(wctx.ctx, wctx.computed_map, p, "0px");
        } else {
            const raw = wpTrim(wpMapGet(wctx, wctx.computed_map, p));
            if (px := wpEvalCssLengthExpr(wctx, raw, null, font_size, null)) {
                if (!std.math.isNan(px) && !std.math.isInf(px)) {
                    wpMapSet(wctx.ctx, wctx.computed_map, p, wpFormatCssPx(wctx, px));
                }
            }
        }
    }

    const scroll_padding_props: [8][]const u8 = [
        "scroll-padding-top", "scroll-padding-right", "scroll-padding-bottom", "scroll-padding-left",
        "scroll-padding-block-start", "scroll-padding-block-end",
        "scroll-padding-inline-start", "scroll-padding-inline-end",
    ];
    let sp_i: usize = 0;
    while (sp_i < scroll_padding_props.len) : (sp_i += 1) {
        const p = scroll_padding_props[sp_i];
        if (!wpMapHas(wctx.ctx, wctx.computed_map, p)) {
            wpMapSet(wctx.ctx, wctx.computed_map, p, "auto");
        } else {
            const raw = wpTrim(wpMapGet(wctx, wctx.computed_map, p));
            if (wpEqlIgnoreCase(raw, "auto")) {
                wpMapSet(wctx.ctx, wctx.computed_map, p, "auto");
            } else if (std.mem.indexOfScalar(u8, raw, '%') == null) {
                if (px := wpEvalCssLengthExpr(wctx, raw, null, font_size, null)) {
                    if (!std.math.isNan(px) && !std.math.isInf(px)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, p, wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px));
                    }
                }
            }
        }
    }

    // isFlexOrGridItem -> min-width / min-height (lines 5681..5716)
    const parent_el = wpGetParentEl(wctx.ctx, wctx.element);
    defer JS_FreeValue(wctx.ctx, parent_el);
    const self_disp = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "display") ?? wpGetDefaultDisplay(wctx, wctx.element)));
    let parent_disp: []const u8 = "block";
    let cur_p = JS_DupValue(wctx.ctx, parent_el);
    while (wpIsObj(cur_p) && wpGetIntProp(wctx.ctx, cur_p, "nodeType", 0) == 1) {
        const p_map = wpCollectRawComputedMapReadonly(wctx, cur_p, "");
        defer JS_FreeValue(wctx.ctx, p_map);
        parent_disp = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, p_map, "display") ?? wpGetDefaultDisplay(wctx, cur_p)));
        if (!std.mem.eql(u8, parent_disp, "contents")) break;
        const next_cp = wpGetParentEl(wctx.ctx, cur_p);
        JS_FreeValue(wctx.ctx, cur_p);
        cur_p = next_cp;
    }
    let has_none_ancestor = false;
    let anc_disp_el = cur_p;
    while (wpIsObj(anc_disp_el) && wpGetIntProp(wctx.ctx, anc_disp_el, "nodeType", 0) == 1) {
        const a_map = wpCollectRawComputedMapReadonly(wctx, anc_disp_el, "");
        defer JS_FreeValue(wctx.ctx, a_map);
        const a_disp = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, a_map, "display") ?? wpGetDefaultDisplay(wctx, anc_disp_el)));
        if (std.mem.eql(u8, a_disp, "none")) {
            has_none_ancestor = true;
            break;
        }
        const next_a = wpGetParentEl(wctx.ctx, anc_disp_el);
        JS_FreeValue(wctx.ctx, anc_disp_el);
        anc_disp_el = next_a;
    }
    JS_FreeValue(wctx.ctx, anc_disp_el);

    const is_flex_or_grid_item = !std.mem.eql(u8, self_disp, "none") && !has_none_ancestor &&
        (std.mem.eql(u8, parent_disp, "flex") || std.mem.eql(u8, parent_disp, "inline-flex") ||
        std.mem.eql(u8, parent_disp, "grid") || std.mem.eql(u8, parent_disp, "inline-grid"));
    if (!is_flex_or_grid_item) {
        if (!wpMapHas(wctx.ctx, wctx.computed_map, "min-width") || wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, "min-width")), "auto")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "min-width", "0px");
        }
        if (!wpMapHas(wctx.ctx, wctx.computed_map, "min-height") || wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, "min-height")), "auto")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "min-height", "0px");
        }
        if (wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, "min-block-size")), "auto")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "min-block-size", "0px");
        }
        if (wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, "min-inline-size")), "auto")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "min-inline-size", "0px");
        }
    }

    // LOGICAL_BORDER_SIDES & border-spacing (lines 5718..5753)
    const logical_border_sides: [4][]const u8 = [ "border-block-start", "border-block-end", "border-inline-start", "border-inline-end" ];
    const el_color_norm = wpNormalizeSingleColor(wctx, wpMapGetOpt(wctx, wctx.computed_map, "color") ?? "rgb(0, 0, 0)");
    let bi: usize = 0;
    while (bi < logical_border_sides.len) : (bi += 1) {
        const side = logical_border_sides[bi];
        const st_key = std.fmt.allocPrint(wctx.alloc, "{s}-style", .{side}) catch continue;
        const w_key = std.fmt.allocPrint(wctx.alloc, "{s}-width", .{side}) catch continue;
        const c_key = std.fmt.allocPrint(wctx.alloc, "{s}-color", .{side}) catch continue;
        const st_val = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, st_key) ?? "none"));
        if (std.mem.eql(u8, st_val, "none") || std.mem.eql(u8, st_val, "hidden")) {
            wpMapSet(wctx.ctx, wctx.computed_map, w_key, "0px");
        } else {
            const wr = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, w_key) ?? "medium"));
            if (std.mem.eql(u8, wr, "thin") || std.mem.eql(u8, wr, "hairline")) wpMapSet(wctx.ctx, wctx.computed_map, w_key, "1px")
            else if (std.mem.eql(u8, wr, "medium")) wpMapSet(wctx.ctx, wctx.computed_map, w_key, "3px")
            else if (std.mem.eql(u8, wr, "thick")) wpMapSet(wctx.ctx, wctx.computed_map, w_key, "5px")
            else {
                if (px := wpEvalCssLengthExpr(wctx, wr, null, font_size, null)) {
                    if (!std.math.isNan(px) && !std.math.isInf(px)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, w_key, wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px));
                    }
                }
            }
        }
        const cr = wpTrim(wpMapGetOpt(wctx, wctx.computed_map, c_key) ?? "currentcolor");
        if (wpEqlIgnoreCase(cr, "currentcolor")) {
            wpMapSet(wctx.ctx, wctx.computed_map, c_key, el_color_norm);
        } else {
            wpMapSet(wctx.ctx, wctx.computed_map, c_key, wpNormalizeSingleColor(wctx, cr));
        }
    }
    if (wpMapHas(wctx.ctx, wctx.computed_map, "border-spacing")) {
        const bsp = wpSplitTopLevelWs(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "border-spacing")));
        let out_bsp = ManagedVec<[]const u8>.init(wctx.alloc);
        let bsi: usize = 0;
        while (bsi < bsp.len) : (bsi += 1) {
            if (px := wpEvalCssLengthExpr(wctx, bsp[bsi], null, font_size, null)) {
                if (!std.math.isNan(px) && !std.math.isInf(px)) {
                    out_bsp.push(wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px)) catch break;
                    continue;
                }
            }
            out_bsp.push(bsp[bsi]) catch break;
        }
        if (out_bsp.items.len == 2 && std.mem.eql(u8, out_bsp.items[0], out_bsp.items[1])) {
            * = out_bsp.pop();
        }
        wpMapSet(wctx.ctx, wctx.computed_map, "border-spacing", wpJoin(wctx.alloc, out_bsp.items, " "));
    }

    // !hasLayoutBox early return (lines 5755..5785)
    if (!wpHasLayoutBox(wctx, wctx.element, wctx.computed_map)) {
        const box_sizing_props: [12][]const u8 = [
            "width", "height", "min-width", "max-width", "min-height", "max-height",
            "block-size", "inline-size", "min-block-size", "max-block-size", "min-inline-size", "max-inline-size",
        ];
        let bpi: usize = 0;
        while (bpi < box_sizing_props.len) : (bpi += 1) {
            const bp = box_sizing_props[bpi];
            if (bv := wpMapGetOpt(wctx, wctx.computed_map, bp)) {
                if (bv.len > 0 && !std.mem.eql(u8, bv, "auto") && !std.mem.eql(u8, bv, "none") && std.mem.indexOfScalar(u8, bv, '%') == null) {
                    if (px := wpEvalCssLengthExpr(wctx, bv, null, font_size, null)) {
                        if (!std.math.isNan(px) && !std.math.isInf(px)) {
                            wpMapSet(wctx.ctx, wctx.computed_map, bp, wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px));
                        }
                    }
                } else if (bv.len > 0 && std.mem.indexOfScalar(u8, bv, '%') != null) {
                    const res = wpResolveMathArgsKeepingPct(wctx, bv, font_size);
                    if (!std.mem.eql(u8, res, bv)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, bp, res);
                    }
                }
            }
        }
        const nobox_inset_props: [8][]const u8 = [
            "top", "right", "bottom", "left",
            "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end",
        ];
        let nii: usize = 0;
        while (nii < nobox_inset_props.len) : (nii += 1) {
            const ik = nobox_inset_props[nii];
            if (iv := wpMapGetOpt(wctx, wctx.computed_map, ik)) {
                if (iv.len > 0 && !std.mem.eql(u8, iv, "auto") && std.mem.indexOfScalar(u8, iv, '%') == null) {
                    if (px := wpEvalCssLengthExpr(wctx, iv, 0.0, font_size, null)) {
                        if (!std.math.isNan(px) && !std.math.isInf(px)) {
                            wpMapSet(wctx.ctx, wctx.computed_map, ik, wpFormatCssPx(wctx, px));
                        }
                    }
                }
            }
        }
        wpResolveContentGradients(wctx, font_size, is_dark_color_scheme);
        return true;
    }

    // Containing block & inline/replaced state (lines 5787..5841)
    const tag = wpGetElementTagLow(wctx, wctx.element);
    const fl = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "float") ?? "none"));
    const pos = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "position") ?? "static"));
    const is_non_replaced_inline = std.mem.eql(u8, disp, "inline") &&
        !wpIsReplacedInlineTag(tag) &&
        std.mem.eql(u8, fl, "none") &&
        !std.mem.eql(u8, pos, "absolute") &&
        !std.mem.eql(u8, pos, "fixed");

    let cb_el = JS_DupValue(wctx.ctx, parent_el);
    if (std.mem.eql(u8, pos, "absolute")) {
        let anc = JS_DupValue(wctx.ctx, parent_el);
        JS_FreeValue(wctx.ctx, cb_el);
        cb_el = jsNull();
        while (wpIsObj(anc) && wpGetIntProp(wctx.ctx, anc, "nodeType", 0) == 1) {
            const a_map = wpCollectRawComputedMapReadonly(wctx, anc, "");
            defer JS_FreeValue(wctx.ctx, a_map);
            const a_pos = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, a_map, "position") ?? "static"));
            const a_tf = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, a_map, "transform") ?? "none"));
            const a_wc = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, a_map, "will-change") ?? "auto"));
            const a_cont = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, a_map, "contain") ?? "none"));
            if (!std.mem.eql(u8, a_pos, "static") ||
                !std.mem.eql(u8, a_tf, "none") ||
                std.mem.indexOf(u8, a_wc, "transform") != null ||
                std.mem.indexOf(u8, a_wc, "filter") != null ||
                std.mem.indexOf(u8, a_wc, "perspective") != null ||
                std.mem.indexOf(u8, a_cont, "layout") != null ||
                std.mem.indexOf(u8, a_cont, "paint") != null)
            {
                cb_el = anc;
                anc = jsNull();
                break;
            }
            const next_anc = wpGetParentEl(wctx.ctx, anc);
            JS_FreeValue(wctx.ctx, anc);
            anc = next_anc;
        }
        JS_FreeValue(wctx.ctx, anc);
    } else if (std.mem.eql(u8, pos, "fixed")) {
        JS_FreeValue(wctx.ctx, cb_el);
        cb_el = jsNull();
    }
    defer JS_FreeValue(wctx.ctx, cb_el);

    let is_inside_replaced_content = false;
    {
        const sheet_has_content = wpCheckSheetHasContent(wctx);
        let anc = wpGetParentEl(wctx.ctx, wctx.element);
        while (wpIsObj(anc) && wpGetIntProp(wctx.ctx, anc, "nodeType", 0) == 1) {
            let has_style_content = false;
            const ga = wpGetPropStr(wctx.ctx, anc, "getAttribute");
            if (JS_IsFunction(wctx.ctx, ga)) {
                const j_st = jsNewString(wctx.ctx, "style");
                let ga_args: [1]JSValue = [j_st];
                const st_v = JS_Call(wctx.ctx, ga, anc, 1, unsafe { @ptrCast(&ga_args[0]) });
                JS_FreeValue(wctx.ctx, j_st);
                if (!jsIsException(st_v)) {
                    const anc_st = wpJsToStr(wctx, st_v);
                    if (std.mem.indexOf(u8, anc_st, "content") != null) has_style_content = true;
                    JS_FreeValue(wctx.ctx, st_v);
                } else {
                    wpClearEx(wctx.ctx);
                }
            }
            JS_FreeValue(wctx.ctx, ga);
            if (sheet_has_content || has_style_content) {
                const anc_map = wpCollectRawComputedMapReadonly(wctx, anc, "");
                defer JS_FreeValue(wctx.ctx, anc_map);
                const anc_cnt = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, anc_map, "content")));
                if (anc_cnt.len > 0 && !std.mem.eql(u8, anc_cnt, "normal") && !std.mem.eql(u8, anc_cnt, "none") &&
                    (std.mem.startsWith(u8, anc_cnt, "url(") ||
                    wpStartsWithGradientFn(anc_cnt) ||
                    std.mem.startsWith(u8, anc_cnt, "image-set(") ||
                    std.mem.startsWith(u8, anc_cnt, "cross-fade(")))
                {
                    is_inside_replaced_content = true;
                    break;
                }
            }
            const next_anc = wpGetParentEl(wctx.ctx, anc);
            JS_FreeValue(wctx.ctx, anc);
            anc = next_anc;
        }
        JS_FreeValue(wctx.ctx, anc);
    }

    let st = WpState{
        font_size: font_size,
        is_dark_color_scheme: is_dark_color_scheme,
        pos: pos,
        fl: fl,
        tag: tag,
        disp: disp,
        is_non_replaced_inline: is_non_replaced_inline,
        is_inside_replaced_content: is_inside_replaced_content,
        cb_el: cb_el,
        has_cb_w: false,
        cb_w: 0.0,
        has_cb_h: false,
        cb_h: 0.0,
    };

    wpResolveAnchorFunctions(wctx, &st, font_size);
    if (!is_flex_or_grid_item) {
        if (wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, "min-width")), "auto")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "min-width", "0px");
        }
        if (wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, "min-height")), "auto")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "min-height", "0px");
        }
        if (wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, "min-block-size")), "auto")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "min-block-size", "0px");
        }
        if (wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, "min-inline-size")), "auto")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "min-inline-size", "0px");
        }
    }

    if (is_non_replaced_inline && !is_inside_replaced_content) {
        const inline_box_props: [4][]const u8 = [ "width", "height", "block-size", "inline-size" ];
        let ibi: usize = 0;
        while (ibi < inline_box_props.len) : (ibi += 1) {
            const bp = inline_box_props[ibi];
            if (bv := wpMapGetOpt(wctx, wctx.computed_map, bp)) {
                if (bv.len > 0 && !std.mem.eql(u8, bv, "auto") && !std.mem.eql(u8, bv, "none") && std.mem.indexOfScalar(u8, bv, '%') == null) {
                    if (px := wpEvalCssLengthExpr(wctx, bv, null, font_size, null)) {
                        if (!std.math.isNan(px) && !std.math.isInf(px)) {
                            wpMapSet(wctx.ctx, wctx.computed_map, bp, wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px));
                        }
                    }
                } else if (bv.len > 0 && std.mem.indexOfScalar(u8, bv, '%') != null) {
                    const res = wpResolveMathArgsKeepingPct(wctx, bv, font_size);
                    if (!std.mem.eql(u8, res, bv)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, bp, res);
                    }
                }
            }
        }
    }

    // padding-* (lines 5858..5869)
    const pad_props: [8][]const u8 = [
        "padding-top", "padding-right", "padding-bottom", "padding-left",
        "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end",
    ];
    let ppi: usize = 0;
    while (ppi < pad_props.len) : (ppi += 1) {
        const pk = pad_props[ppi];
        if (pv := wpMapGetOpt(wctx, wctx.computed_map, pk)) {
            if (pv.len > 0 && !wpIsPlainPx(pv)) {
                const cbw = wpGetCbW(wctx, &st);
                if (px := wpEvalCssLengthExpr(wctx, pv, cbw, font_size, null)) {
                    wpMapSet(wctx.ctx, wctx.computed_map, pk, wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px));
                }
            }
        }
    }

    // Box sizing & margins for non-inline elements (lines 5870..6043)
    if (!is_non_replaced_inline && !is_inside_replaced_content) {
        const is_replaced_img = std.mem.eql(u8, tag, "img");
        const w_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "width")));
        const arw_v = wpGetPropStr(wctx.ctx, wctx.computed_map, "_attrResolvedWidth");
        const is_arw = JS_ToBool(wctx.ctx, arw_v) > 0;
        JS_FreeValue(wctx.ctx, arw_v);
        if (w_raw.len >= 12 && wpStartsWithIgnoreCase(w_raw, "calc-size(")) {
            let defer_row_flex = false;
            if (wpIsObj(parent_el) && wpGetIntProp(wctx.ctx, parent_el, "nodeType", 0) == 1) {
                const p_rmap = wpCollectRawComputedMapReadonly(wctx, parent_el, "");
                defer JS_FreeValue(wctx.ctx, p_rmap);
                const pd_l = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, p_rmap, "display")));
                if (std.mem.eql(u8, pd_l, "flex") || std.mem.eql(u8, pd_l, "inline-flex")) {
                    const pfd_l = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, p_rmap, "flex-direction")));
                    if (pfd_l.len == 0 || std.mem.eql(u8, pfd_l, "row") || std.mem.eql(u8, pfd_l, "row-reverse")) {
                        defer_row_flex = true;
                    }
                }
            }
            if (defer_row_flex) {
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyWidth", jsBool(true));
            } else if (cs_px := wpEvalCalcSizeUsedPx(wctx, &st, parent_el, w_raw, true, font_size)) {
                wpMapSet(wctx.ctx, wctx.computed_map, "width", wpFormatCssPx(wctx, cs_px));
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyWidth", jsBool(false));
            } else {
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyWidth", jsBool(true));
            }
        } else if ((is_arw && w_raw.len > 0) || (wpStartsWithIgnoreCase(w_raw, "calc(") &&
            ((std.mem.indexOfScalar(u8, w_raw, '/') != null && std.mem.indexOfScalar(u8, w_raw, '*') != null) ||
             (w_raw.len > 5 && std.mem.indexOf(u8, w_raw[5..], "calc(") != null &&
              (wpMapGet(wctx, wctx.computed_map, "min-width").len == 0 || wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, "min-width")), "auto")) &&
              (wpMapGet(wctx, wctx.computed_map, "max-width").len == 0 || wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, "max-width")), "none")))))) {
            const cbw = wpGetCbW(wctx, &st);
            const lh_raw_w = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "line-height")));
            let el_lh_w = @round(font_size * (17.0 / 16.0)) + @round(font_size * (5.0 / 16.0));
            if (wpIsPlainNumber(lh_raw_w)) {
                if (n := std.fmt.parseFloat(f64, lh_raw_w) catch null) el_lh_w = n * font_size;
            } else if (lh_raw_w.len > 0 && !std.mem.eql(u8, lh_raw_w, "normal")) {
                if (lp := wpEvalCssLengthExpr(wctx, lh_raw_w, font_size, font_size, null)) {
                    if (!std.math.isNan(lp) && !std.math.isInf(lp)) el_lh_w = lp;
                }
            }
            if (w_px := wpEvalCssLengthExpr(wctx, w_raw, cbw, font_size, el_lh_w)) {
                if (!std.math.isNan(w_px) && !std.math.isInf(w_px)) {
                    let final_w = if (w_px < 0.0) 0.0 else w_px;
                    if (is_arw && std.mem.indexOfScalar(u8, w_raw, '%') != null) {
                        final_w = @round(final_w * 64.0) / 64.0;
                    }
                    wpMapSet(wctx.ctx, wctx.computed_map, "width", wpFormatCssPx(wctx, final_w));
                    wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyWidth", jsBool(false));
                } else {
                    wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyWidth", jsBool(true));
                }
            } else {
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyWidth", jsBool(true));
            }
        } else if ((w_raw.len == 0 && (std.mem.eql(u8, disp, "block") || is_replaced_img)) || w_raw.len > 0) {
            const cmw_v = wpGetPropStr(wctx.ctx, wctx.computed_map, "_calcMixWidth");
            const is_cmw = JS_ToBool(wctx.ctx, cmw_v) > 0;
            JS_FreeValue(wctx.ctx, cmw_v);
            const arw_anchor_v = wpGetPropStr(wctx.ctx, wctx.computed_map, "_anchorResolvedWidth");
            const is_anchor_w = JS_ToBool(wctx.ctx, arw_anchor_v) > 0;
            JS_FreeValue(wctx.ctx, arw_anchor_v);
            wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyWidth", jsBool(!is_cmw && !is_anchor_w));
        }
        const h_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "height")));
        if (h_raw.len >= 12 && wpStartsWithIgnoreCase(h_raw, "calc-size(")) {
            let defer_col_flex = false;
            if (wpIsObj(parent_el) && wpGetIntProp(wctx.ctx, parent_el, "nodeType", 0) == 1) {
                const p_rmap = wpCollectRawComputedMapReadonly(wctx, parent_el, "");
                defer JS_FreeValue(wctx.ctx, p_rmap);
                const pd_l = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, p_rmap, "display")));
                if (std.mem.eql(u8, pd_l, "flex") || std.mem.eql(u8, pd_l, "inline-flex")) {
                    const pfd_l = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, p_rmap, "flex-direction")));
                    if (std.mem.eql(u8, pfd_l, "column") || std.mem.eql(u8, pfd_l, "column-reverse")) {
                        defer_col_flex = true;
                    }
                }
            }
            if (defer_col_flex) {
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyHeight", jsBool(true));
            } else if (cs_px := wpEvalCalcSizeUsedPx(wctx, &st, parent_el, h_raw, false, font_size)) {
                wpMapSet(wctx.ctx, wctx.computed_map, "height", wpFormatCssPx(wctx, cs_px));
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyHeight", jsBool(false));
            } else {
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyHeight", jsBool(true));
            }
        } else if (std.mem.eql(u8, h_raw, "stretch")) {
            const cbh = wpGetCbH(wctx, &st, parent_el);
            wpMapSet(wctx.ctx, wctx.computed_map, "height", wpFormatCssPx(wctx, cbh));
            wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyHeight", jsBool(false));
        } else if ((h_raw.len == 0 && (std.mem.eql(u8, disp, "block") || std.mem.eql(u8, disp, "table-cell") || is_replaced_img)) || h_raw.len > 0) {
            const arh_anchor_v = wpGetPropStr(wctx.ctx, wctx.computed_map, "_anchorResolvedHeight");
            const is_anchor_h = JS_ToBool(wctx.ctx, arh_anchor_v) > 0;
            JS_FreeValue(wctx.ctx, arh_anchor_v);
            wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyHeight", jsBool(!is_anchor_h));
        }

        const wm_sz = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "writing-mode") ?? "horizontal-tb"));
        const is_vert_wm = wpStartsWithIgnoreCase(wm_sz, "vertical-") || wpStartsWithIgnoreCase(wm_sz, "sideways-");
        const phys_block = if (is_vert_wm) "width" else "height";
        const phys_inline = if (is_vert_wm) "height" else "width";
        const phys_min_block = if (is_vert_wm) "min-width" else "min-height";
        const phys_max_block = if (is_vert_wm) "max-width" else "max-height";
        const phys_min_inline = if (is_vert_wm) "min-height" else "min-width";
        const phys_max_inline = if (is_vert_wm) "max-height" else "max-width";

        if (wpTrim(wpMapGet(wctx, wctx.computed_map, "block-size")).len == 0) {
            const pb = wpTrim(wpMapGet(wctx, wctx.computed_map, phys_block));
            if (pb.len > 0) wpMapSet(wctx.ctx, wctx.computed_map, "block-size", pb);
        }
        if (wpTrim(wpMapGet(wctx, wctx.computed_map, "inline-size")).len == 0) {
            const pi = wpTrim(wpMapGet(wctx, wctx.computed_map, phys_inline));
            if (pi.len > 0) wpMapSet(wctx.ctx, wctx.computed_map, "inline-size", pi);
        }
        if (wpTrim(wpMapGet(wctx, wctx.computed_map, "min-block-size")).len == 0) {
            const pv = wpTrim(wpMapGet(wctx, wctx.computed_map, phys_min_block));
            if (pv.len > 0) wpMapSet(wctx.ctx, wctx.computed_map, "min-block-size", pv);
        }
        if (wpTrim(wpMapGet(wctx, wctx.computed_map, "max-block-size")).len == 0) {
            const pv = wpTrim(wpMapGet(wctx, wctx.computed_map, phys_max_block));
            if (pv.len > 0) wpMapSet(wctx.ctx, wctx.computed_map, "max-block-size", pv);
        }
        if (wpTrim(wpMapGet(wctx, wctx.computed_map, "min-inline-size")).len == 0) {
            const pv = wpTrim(wpMapGet(wctx, wctx.computed_map, phys_min_inline));
            if (pv.len > 0) wpMapSet(wctx.ctx, wctx.computed_map, "min-inline-size", pv);
        }
        if (wpTrim(wpMapGet(wctx, wctx.computed_map, "max-inline-size")).len == 0) {
            const pv = wpTrim(wpMapGet(wctx, wctx.computed_map, phys_max_inline));
            if (pv.len > 0) wpMapSet(wctx.ctx, wctx.computed_map, "max-inline-size", pv);
        }

        const bs_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "block-size")));
        if (bs_raw.len >= 12 && wpStartsWithIgnoreCase(bs_raw, "calc-size(")) {
            if (cs_px := wpEvalCalcSizeUsedPx(wctx, &st, parent_el, bs_raw, is_vert_wm, font_size)) {
                wpMapSet(wctx.ctx, wctx.computed_map, "block-size", wpFormatCssPx(wctx, cs_px));
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyBlockSize", jsBool(false));
            } else {
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyBlockSize", jsBool(true));
            }
        } else if (std.mem.eql(u8, bs_raw, "stretch")) {
            const cbh = if (is_vert_wm) wpGetCbW(wctx, &st) else wpGetCbH(wctx, &st, parent_el);
            wpMapSet(wctx.ctx, wctx.computed_map, "block-size", wpFormatCssPx(wctx, cbh));
            wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyBlockSize", jsBool(false));
        } else if (std.mem.eql(u8, bs_raw, "min-content") || std.mem.eql(u8, bs_raw, "max-content") || std.mem.eql(u8, bs_raw, "fit-content")) {
            const intr_bs = wpMeasureIntrinsicAxisPx(wctx, is_vert_wm, font_size);
            if (intr_bs > 0.0) {
                wpMapSet(wctx.ctx, wctx.computed_map, "block-size", wpFormatCssPx(wctx, intr_bs));
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyBlockSize", jsBool(false));
            } else {
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyBlockSize", jsBool(true));
            }
        } else if (bs_raw.len == 0 || std.mem.eql(u8, bs_raw, "auto")) {
            wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyBlockSize", jsBool(true));
        } else {
            const cbh = if (is_vert_wm) wpGetCbW(wctx, &st) else wpGetCbH(wctx, &st, parent_el);
            if (px := wpEvalCssLengthExpr(wctx, bs_raw, cbh, font_size, null)) {
                if (!std.math.isNan(px) && !std.math.isInf(px)) {
                    wpMapSet(wctx.ctx, wctx.computed_map, "block-size", wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px));
                    wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyBlockSize", jsBool(false));
                }
            }
        }
        const is_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, "inline-size")));
        if (is_raw.len >= 12 && wpStartsWithIgnoreCase(is_raw, "calc-size(")) {
            if (cs_px := wpEvalCalcSizeUsedPx(wctx, &st, parent_el, is_raw, !is_vert_wm, font_size)) {
                wpMapSet(wctx.ctx, wctx.computed_map, "inline-size", wpFormatCssPx(wctx, cs_px));
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyInlineSize", jsBool(false));
            } else {
                wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyInlineSize", jsBool(true));
            }
        } else if (std.mem.eql(u8, is_raw, "stretch")) {
            const cbw = if (is_vert_wm) wpGetCbH(wctx, &st, parent_el) else wpGetCbW(wctx, &st);
            wpMapSet(wctx.ctx, wctx.computed_map, "inline-size", wpFormatCssPx(wctx, cbw));
            wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyInlineSize", jsBool(false));
        } else if (is_raw.len == 0 || std.mem.eql(u8, is_raw, "auto")) {
            wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyInlineSize", jsBool(true));
        } else if (std.mem.eql(u8, is_raw, "min-content") || std.mem.eql(u8, is_raw, "max-content") || std.mem.eql(u8, is_raw, "fit-content")) {
            const max_w = wpMeasureIntrinsicAxisPx(wctx, !is_vert_wm, font_size);
            wpMapSet(wctx.ctx, wctx.computed_map, "inline-size", wpFormatCssPx(wctx, max_w));
            wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyInlineSize", jsBool(false));
        } else {
            const cbw = if (is_vert_wm) wpGetCbH(wctx, &st, parent_el) else wpGetCbW(wctx, &st);
            if (px := wpEvalCssLengthExpr(wctx, is_raw, cbw, font_size, null)) {
                if (!std.math.isNan(px) && !std.math.isInf(px)) {
                    wpMapSet(wctx.ctx, wctx.computed_map, "inline-size", wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px));
                    wpSetPropStr(wctx.ctx, wctx.computed_map, "_lazyInlineSize", jsBool(false));
                }
            }
        }
        const log_min_max: [4][]const u8 = [ "min-block-size", "max-block-size", "min-inline-size", "max-inline-size" ];
        let lmm_i: usize = 0;
        while (lmm_i < log_min_max.len) : (lmm_i += 1) {
            const lk = log_min_max[lmm_i];
            if (lv := wpMapGetOpt(wctx, wctx.computed_map, lk)) {
                if (lv.len > 0 && !std.mem.eql(u8, lv, "auto") && !std.mem.eql(u8, lv, "none") && std.mem.indexOfScalar(u8, lv, '%') == null) {
                    if (px := wpEvalCssLengthExpr(wctx, lv, null, font_size, null)) {
                        if (!std.math.isNan(px) && !std.math.isInf(px)) {
                            wpMapSet(wctx.ctx, wctx.computed_map, lk, wpFormatCssPx(wctx, if (px < 0.0) 0.0 else px));
                        }
                    }
                } else if (lv.len > 0 && std.mem.indexOfScalar(u8, lv, '%') != null) {
                    const res = wpResolveMathArgsKeepingPct(wctx, lv, font_size);
                    if (!std.mem.eql(u8, res, lv)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, lk, res);
                    }
                }
            }
        }

        const is_table_internal = std.mem.eql(u8, disp, "table-row") ||
            std.mem.eql(u8, disp, "table-row-group") ||
            std.mem.eql(u8, disp, "table-header-group") ||
            std.mem.eql(u8, disp, "table-footer-group") ||
            std.mem.eql(u8, disp, "table-column") ||
            std.mem.eql(u8, disp, "table-column-group") ||
            std.mem.eql(u8, disp, "table-cell");
        if (!is_table_internal) {
            if (std.mem.eql(u8, pos, "absolute") || std.mem.eql(u8, pos, "fixed")) {
                const pa_anc = wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "position-anchor") ?? "auto");
                const has_valid_anc = pa_anc.len > 2 && pa_anc[0] == '-' && pa_anc[1] == '-';
                if (has_valid_anc) {
                    const pa_area = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "position-area") ?? "none"));
                    const pa_js = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "justify-self") ?? "auto"));
                    const pa_as = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "align-self") ?? "auto"));
                    const has_pa = pa_area.len > 0 && !std.mem.eql(u8, pa_area, "none");
                    const zero_horiz = has_pa || std.mem.eql(u8, pa_js, "anchor-center");
                    const zero_vert = has_pa || std.mem.eql(u8, pa_as, "anchor-center");
                    if (zero_horiz) {
                        const h_props: [4][]const u8 = [ "left", "right", "margin-left", "margin-right" ];
                        for (hk of h_props) {
                            const hv = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, hk) ?? "auto"));
                            if (hv.len == 0 || std.mem.eql(u8, hv, "auto")) {
                                wpMapSet(wctx.ctx, wctx.computed_map, hk, "0px");
                            }
                        }
                    }
                    if (zero_vert) {
                        const v_props: [4][]const u8 = [ "top", "bottom", "margin-top", "margin-bottom" ];
                        for (vk of v_props) {
                            const vv = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, vk) ?? "auto"));
                            if (vv.len == 0 || std.mem.eql(u8, vv, "auto")) {
                                wpMapSet(wctx.ctx, wctx.computed_map, vk, "0px");
                            }
                        }
                    }
                }
            }
            const mar_props: [8][]const u8 = [
                "margin-top", "margin-right", "margin-bottom", "margin-left",
                "margin-block-start", "margin-block-end", "margin-inline-start", "margin-inline-end",
            ];
            let mpi: usize = 0;
            while (mpi < mar_props.len) : (mpi += 1) {
                const mk = mar_props[mpi];
                if (mv := wpMapGetOpt(wctx, wctx.computed_map, mk)) {
                    if (mv.len > 0 && !wpIsPlainPx(mv)) {
                        const cbw = wpGetCbW(wctx, &st);
                        if (px := wpEvalCssLengthExpr(wctx, mv, cbw, font_size, null)) {
                            wpMapSet(wctx.ctx, wctx.computed_map, mk, wpFormatCssPx(wctx, px));
                        }
                    }
                }
            }
            const nid = wpGetIntProp(wctx.ctx, wctx.element, "_nid", 0);
            if (nid > 0) {
                let has_auto_margin = false;
                mpi = 0;
                while (mpi < mar_props.len) : (mpi += 1) {
                    if (wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, mar_props[mpi])), "auto")) {
                        has_auto_margin = true;
                        break;
                    }
                }
                if (has_auto_margin) {
                    const glb_fn = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_get_layout_box");
                    defer JS_FreeValue(wctx.ctx, glb_fn);
                    if (JS_IsFunction(wctx.ctx, glb_fn)) {
                        let glb_args: [1]JSValue = [jsInt(nid)];
                        const lbox = JS_Call(wctx.ctx, glb_fn, wctx.global_obj, 1, unsafe { @ptrCast(&glb_args[0]) });
                        if (!jsIsException(lbox)) {
                            defer JS_FreeValue(wctx.ctx, lbox);
                            if (wpIsObj(lbox)) {
                                const vis_v = wpGetPropStr(wctx.ctx, lbox, "visible");
                                const not_hidden = vis_v.tag != JS_TAG_BOOL || JS_ToBool(wctx.ctx, vis_v) > 0;
                                JS_FreeValue(wctx.ctx, vis_v);
                                const mt_v = wpGetPropStr(wctx.ctx, lbox, "marginTop");
                                defer JS_FreeValue(wctx.ctx, mt_v);
                                if (not_hidden) {
                                    if (m_top_v := wpJsToF64Opt(wctx.ctx, mt_v)) {
                                        const mr_v = wpGetPropStr(wctx.ctx, lbox, "marginRight");
                                        const mb_v = wpGetPropStr(wctx.ctx, lbox, "marginBottom");
                                        const ml_v = wpGetPropStr(wctx.ctx, lbox, "marginLeft");
                                        defer JS_FreeValue(wctx.ctx, mr_v);
                                        defer JS_FreeValue(wctx.ctx, mb_v);
                                        defer JS_FreeValue(wctx.ctx, ml_v);
                                        const m_right_v = wpJsToF64Opt(wctx.ctx, mr_v) ?? 0.0;
                                        const m_bot_v = wpJsToF64Opt(wctx.ctx, mb_v) ?? 0.0;
                                        const m_left_v = wpJsToF64Opt(wctx.ctx, ml_v) ?? 0.0;
                                        const wm = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "writing-mode") ?? "horizontal-tb"));
                                        const dir = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "direction") ?? "ltr"));
                                        const is_vert_rl = std.mem.eql(u8, wm, "vertical-rl") || std.mem.eql(u8, wm, "sideways-rl");
                                        const is_vert_lr = std.mem.eql(u8, wm, "vertical-lr") || std.mem.eql(u8, wm, "sideways-lr");
                                        const is_rtl = std.mem.eql(u8, dir, "rtl");
                                        const mar_used: [8]f64 = [
                                            m_top_v,
                                            m_right_v,
                                            m_bot_v,
                                            m_left_v,
                                            if (is_vert_rl) m_right_v else if (is_vert_lr) m_left_v else m_top_v,
                                            if (is_vert_rl) m_left_v else if (is_vert_lr) m_right_v else m_bot_v,
                                            if (is_vert_rl || is_vert_lr) (if (is_rtl) m_bot_v else m_top_v) else (if (is_rtl) m_right_v else m_left_v),
                                            if (is_vert_rl || is_vert_lr) (if (is_rtl) m_top_v else m_bot_v) else (if (is_rtl) m_left_v else m_right_v),
                                        ];
                                        mpi = 0;
                                        while (mpi < mar_props.len) : (mpi += 1) {
                                            if (wpEqlIgnoreCase(wpTrim(wpMapGet(wctx, wctx.computed_map, mar_props[mpi])), "auto")) {
                                                wpMapSet(wctx.ctx, wctx.computed_map, mar_props[mpi], wpFormatCssPx(wctx, mar_used[mpi]));
                                            }
                                        }
                                    }
                                }
                            }
                        } else {
                            wpClearEx(wctx.ctx);
                        }
                    }
                }
            }

            if (std.mem.eql(u8, pos, "absolute") || std.mem.eql(u8, pos, "fixed")) {
                const m_top = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "margin-top") ?? "0px"));
                const m_bot = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "margin-bottom") ?? "0px"));
                const m_left = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "margin-left") ?? "0px"));
                const m_right = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "margin-right") ?? "0px"));
                const top_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "top") ?? "auto"));
                const bot_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "bottom") ?? "auto"));
                const left_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "left") ?? "auto"));
                const right_raw = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "right") ?? "auto"));
                const h_raw_a = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "height") ?? "auto"));
                const w_raw_a = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "width") ?? "auto"));

                if ((std.mem.eql(u8, m_top, "auto") || std.mem.eql(u8, m_bot, "auto")) &&
                    !std.mem.eql(u8, top_raw, "auto") && !std.mem.eql(u8, bot_raw, "auto") && !std.mem.eql(u8, h_raw_a, "auto"))
                {
                    const vh = wpGetViewportMetrics(wctx, wctx.element).vh;
                    const cbh = if (wpIsObj(cb_el) && wpGetIntProp(wctx.ctx, cb_el, "nodeType", 0) == 1)
                        wpComputeElementUsedHeightPx(wctx, cb_el, 0)
                    else
                        vh;
                    if (top_px := wpEvalCssLengthExpr(wctx, top_raw, cbh, font_size, null)) {
                        if (bot_px := wpEvalCssLengthExpr(wctx, bot_raw, cbh, font_size, null)) {
                            if (h_px := wpEvalCssLengthExpr(wctx, h_raw_a, cbh, font_size, null)) {
                                const cbw = wpGetCbW(wctx, &st);
                                const p_t = wpEvalCssLengthExpr(wctx, wpMapGetOpt(wctx, wctx.computed_map, "padding-top") ?? "0px", cbw, font_size, null) ?? 0.0;
                                const p_b = wpEvalCssLengthExpr(wctx, wpMapGetOpt(wctx, wctx.computed_map, "padding-bottom") ?? "0px", cbw, font_size, null) ?? 0.0;
                                const b_t = wpEvalCssLengthExpr(wctx, wpMapGetOpt(wctx, wctx.computed_map, "border-top-width") ?? "0px", cbw, font_size, null) ?? 0.0;
                                const b_b = wpEvalCssLengthExpr(wctx, wpMapGetOpt(wctx, wctx.computed_map, "border-bottom-width") ?? "0px", cbw, font_size, null) ?? 0.0;
                                const rem_y = cbh - top_px - bot_px - h_px - p_t - p_b - b_t - b_b;
                                if (std.mem.eql(u8, m_top, "auto") && std.mem.eql(u8, m_bot, "auto")) {
                                    wpMapSet(wctx.ctx, wctx.computed_map, "margin-top", wpFormatCssPx(wctx, rem_y * 0.5));
                                    wpMapSet(wctx.ctx, wctx.computed_map, "margin-bottom", wpFormatCssPx(wctx, rem_y * 0.5));
                                } else if (std.mem.eql(u8, m_top, "auto")) {
                                    const mb_px = wpEvalCssLengthExpr(wctx, m_bot, cbw, font_size, null) ?? 0.0;
                                    wpMapSet(wctx.ctx, wctx.computed_map, "margin-top", wpFormatCssPx(wctx, rem_y - mb_px));
                                } else {
                                    const mt_px = wpEvalCssLengthExpr(wctx, m_top, cbw, font_size, null) ?? 0.0;
                                    wpMapSet(wctx.ctx, wctx.computed_map, "margin-bottom", wpFormatCssPx(wctx, rem_y - mt_px));
                                }
                            }
                        }
                    }
                }
                if ((std.mem.eql(u8, m_left, "auto") || std.mem.eql(u8, m_right, "auto")) &&
                    !std.mem.eql(u8, left_raw, "auto") && !std.mem.eql(u8, right_raw, "auto") && !std.mem.eql(u8, w_raw_a, "auto"))
                {
                    const cbw = wpGetCbW(wctx, &st);
                    if (left_px := wpEvalCssLengthExpr(wctx, left_raw, cbw, font_size, null)) {
                        if (right_px := wpEvalCssLengthExpr(wctx, right_raw, cbw, font_size, null)) {
                            if (w_px := wpEvalCssLengthExpr(wctx, w_raw_a, cbw, font_size, null)) {
                                const p_l = wpEvalCssLengthExpr(wctx, wpMapGetOpt(wctx, wctx.computed_map, "padding-left") ?? "0px", cbw, font_size, null) ?? 0.0;
                                const p_r = wpEvalCssLengthExpr(wctx, wpMapGetOpt(wctx, wctx.computed_map, "padding-right") ?? "0px", cbw, font_size, null) ?? 0.0;
                                const b_l = wpEvalCssLengthExpr(wctx, wpMapGetOpt(wctx, wctx.computed_map, "border-left-width") ?? "0px", cbw, font_size, null) ?? 0.0;
                                const b_r = wpEvalCssLengthExpr(wctx, wpMapGetOpt(wctx, wctx.computed_map, "border-right-width") ?? "0px", cbw, font_size, null) ?? 0.0;
                                const rem_x = cbw - left_px - right_px - w_px - p_l - p_r - b_l - b_r;
                                const dir_a = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, "direction") ?? "ltr"));
                                if (std.mem.eql(u8, m_left, "auto") && std.mem.eql(u8, m_right, "auto")) {
                                    if (rem_x >= 0.0) {
                                        wpMapSet(wctx.ctx, wctx.computed_map, "margin-left", wpFormatCssPx(wctx, rem_x * 0.5));
                                        wpMapSet(wctx.ctx, wctx.computed_map, "margin-right", wpFormatCssPx(wctx, rem_x * 0.5));
                                    } else if (std.mem.eql(u8, dir_a, "rtl")) {
                                        wpMapSet(wctx.ctx, wctx.computed_map, "margin-right", "0px");
                                        wpMapSet(wctx.ctx, wctx.computed_map, "margin-left", wpFormatCssPx(wctx, rem_x));
                                    } else {
                                        wpMapSet(wctx.ctx, wctx.computed_map, "margin-left", "0px");
                                        wpMapSet(wctx.ctx, wctx.computed_map, "margin-right", wpFormatCssPx(wctx, rem_x));
                                    }
                                } else if (std.mem.eql(u8, m_left, "auto")) {
                                    const mr_px = wpEvalCssLengthExpr(wctx, m_right, cbw, font_size, null) ?? 0.0;
                                    wpMapSet(wctx.ctx, wctx.computed_map, "margin-left", wpFormatCssPx(wctx, rem_x - mr_px));
                                } else {
                                    const ml_px = wpEvalCssLengthExpr(wctx, m_left, cbw, font_size, null) ?? 0.0;
                                    wpMapSet(wctx.ctx, wctx.computed_map, "margin-right", wpFormatCssPx(wctx, rem_x - ml_px));
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // Sticky & inset properties (lines 6046..6080)
    if (std.mem.eql(u8, pos, "sticky")) {
        const sp_w = wpFindStickyScrollportSize(wctx, wctx.element, "x");
        const sp_h = wpFindStickyScrollportSize(wctx, wctx.element, "y");
        const x_props: [2][]const u8 = [ "left", "right" ];
        let xi: usize = 0;
        while (xi < x_props.len) : (xi += 1) {
            const k = x_props[xi];
            if (v := wpMapGetOpt(wctx, wctx.computed_map, k)) {
                if (v.len > 0 && !std.mem.eql(u8, v, "auto")) {
                    if (px := wpEvalCssLengthExpr(wctx, v, sp_w, font_size, null)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, k, wpFormatCssPx(wctx, px));
                    }
                }
            }
        }
        const y_props: [2][]const u8 = [ "top", "bottom" ];
        let yi: usize = 0;
        while (yi < y_props.len) : (yi += 1) {
            const k = y_props[yi];
            if (v := wpMapGetOpt(wctx, wctx.computed_map, k)) {
                if (v.len > 0 && !std.mem.eql(u8, v, "auto")) {
                    if (px := wpEvalCssLengthExpr(wctx, v, sp_h, font_size, null)) {
                        wpMapSet(wctx.ctx, wctx.computed_map, k, wpFormatCssPx(wctx, px));
                    }
                }
            }
        }
    } else {
        const is_abs_or_fixed = std.mem.eql(u8, pos, "absolute") || std.mem.eql(u8, pos, "fixed");
        let has_abs_cbw = false;
        let has_abs_cbh = false;
        let abs_cbw: f64 = 0.0;
        let abs_cbh: f64 = 0.0;
        const inset_props: [8][]const u8 = [
            "top", "right", "bottom", "left",
            "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end",
        ];
        let ii: usize = 0;
        while (ii < inset_props.len) : (ii += 1) {
            const k = inset_props[ii];
            if (v := wpMapGetOpt(wctx, wctx.computed_map, k)) {
                if (v.len > 0 && !std.mem.eql(u8, v, "auto")) {
                    const has_pct = std.mem.indexOfScalar(u8, v, '%') != null;
                    if (is_abs_or_fixed && has_pct) {
                        const is_horiz = std.mem.eql(u8, k, "left") || std.mem.eql(u8, k, "right") ||
                            std.mem.eql(u8, k, "inset-inline-start") || std.mem.eql(u8, k, "inset-inline-end");
                        let basis: f64 = 0.0;
                        if (is_horiz) {
                            if (!has_abs_cbw) {
                                abs_cbw = wpGetCbW(wctx, &st);
                                has_abs_cbw = true;
                            }
                            basis = abs_cbw;
                        } else {
                            if (!has_abs_cbh) {
                                const vh = wpGetViewportMetrics(wctx, wctx.element).vh;
                                abs_cbh = if (wpIsObj(cb_el) && wpGetIntProp(wctx.ctx, cb_el, "nodeType", 0) == 1)
                                    wpComputeElementUsedHeightPx(wctx, cb_el, 0)
                                else
                                    vh;
                                has_abs_cbh = true;
                            }
                            basis = abs_cbh;
                        }
                        if (basis > 0.0) {
                            if (px := wpEvalCssLengthExpr(wctx, v, basis, font_size, null)) {
                                wpMapSet(wctx.ctx, wctx.computed_map, k, wpFormatCssPx(wctx, px));
                            }
                        }
                    } else if (!has_pct) {
                        if (px := wpEvalCssLengthExpr(wctx, v, 0.0, font_size, null)) {
                            wpMapSet(wctx.ctx, wctx.computed_map, k, wpFormatCssPx(wctx, px));
                        }
                    }
                }
            }
        }
    }

    // opacity, scroll-initial-target, color (lines 6082..6119)
    const op_cur = wpMapGet(wctx, wctx.computed_map, "opacity");
    if (op_cur.len == 0) {
        wpMapSet(wctx.ctx, wctx.computed_map, "opacity", "1");
    } else {
        const op_raw = wpTrim(op_cur);
        let op_num: f64? = null;
        if (wpIsPlainNumber(op_raw)) {
            op_num = std.fmt.parseFloat(f64, op_raw) catch null;
        } else if (wpEndsWithIgnoreCase(op_raw, "%") && wpIsPlainNumber(op_raw[0 .. op_raw.len - 1])) {
            if (v := std.fmt.parseFloat(f64, op_raw[0 .. op_raw.len - 1]) catch null) op_num = v / 100.0;
        } else if (wpHasMathFnPrefix(op_raw)) {
            const op_low = wpToLowerAlloc(wctx.alloc, op_raw);
            if (wpStartsWithIgnoreCase(op_low, "calc(") && op_low[op_low.len - 1] == ')') {
                const inn = wpTrim(op_low[5 .. op_low.len - 1]);
                if (std.mem.eql(u8, inn, "-infinity")) op_num = 0.0
                else if (std.mem.eql(u8, inn, "infinity") || std.mem.eql(u8, inn, "+infinity")) op_num = 1.0
                else if (std.mem.eql(u8, inn, "nan")) op_num = 0.0
                else {
                    const norm = wpReplacePctDiv100(wctx.alloc, op_raw);
                    op_num = wpEvalCssLengthExpr(wctx, norm, 0.0, font_size, null);
                }
            } else {
                const norm = wpReplacePctDiv100(wctx.alloc, op_raw);
                op_num = wpEvalCssLengthExpr(wctx, norm, 0.0, font_size, null);
            }
        }
        if (on := op_num) {
            if (!std.math.isNan(on)) {
                let c = @round(on * 1000000.0) / 1000000.0;
                if (c < 0.0) c = 0.0;
                if (c > 1.0) c = 1.0;
                wpMapSet(wctx.ctx, wctx.computed_map, "opacity", wpFmtNum6(wctx.alloc, c));
            } else {
                wpMapSet(wctx.ctx, wctx.computed_map, "opacity", "0");
            }
        } else {
            wpMapSet(wctx.ctx, wctx.computed_map, "opacity", op_raw);
        }
    }

    if (wpMapGet(wctx, wctx.computed_map, "scroll-initial-target").len == 0) {
        wpMapSet(wctx.ctx, wctx.computed_map, "scroll-initial-target", "none");
    }

    const col_cur = wpMapGet(wctx, wctx.computed_map, "color");
    if (col_cur.len == 0) {
        wpMapSet(wctx.ctx, wctx.computed_map, "color", if (is_dark_color_scheme) "rgb(255, 255, 255)" else "rgb(0, 0, 0)");
    } else {
        const c_resolved = wpResolveSysColorForScheme(wctx, is_dark_color_scheme, col_cur);
        if (!wpContainsIgnoreCase(c_resolved, "sign(") && !wpContainsIgnoreCase(c_resolved, "currentcolor")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "color", wpNormalizeSingleColor(wctx, c_resolved));
        } else {
            wpMapSet(wctx.ctx, wctx.computed_map, "color", c_resolved);
        }
    }

    // -moz-transform, -webkit-transform, rotate, transform (lines 6120..6236)
    const moz_tf = wpTrim(wpMapGet(wctx, wctx.computed_map, "-moz-transform"));
    const wk_tf = wpTrim(wpMapGet(wctx, wctx.computed_map, "-webkit-transform"));
    if (moz_tf.len > 0) {
        wpMapSet(wctx.ctx, wctx.computed_map, "transform", moz_tf);
    } else {
        const cur_tf = wpMapGet(wctx, wctx.computed_map, "transform");
        if ((cur_tf.len == 0 || std.mem.eql(u8, cur_tf, "none")) && wk_tf.len > 0) {
            wpMapSet(wctx.ctx, wctx.computed_map, "transform", wk_tf);
        }
    }

    const rot_sign_raw = wpTrim(wpMapGet(wctx, wctx.computed_map, "rotate"));
    if (rot_sign_raw.len > 0) {
        if (wpHasMathFnPrefix(rot_sign_raw) && (
            wpContainsIgnoreCase(rot_sign_raw, "asin(") ||
            wpContainsIgnoreCase(rot_sign_raw, "acos(") ||
            wpContainsIgnoreCase(rot_sign_raw, "atan(") ||
            wpContainsIgnoreCase(rot_sign_raw, "atan2(") ||
            wpContainsIgnoreCase(rot_sign_raw, "sin(") ||
            wpContainsIgnoreCase(rot_sign_raw, "cos(") ||
            wpContainsIgnoreCase(rot_sign_raw, "tan(")))
        {
            const inp0 = if (wpContainsIgnoreCase(rot_sign_raw, "sign(") || wpHasSiblingCall(rot_sign_raw)) wpEvalSignCalls(wctx, rot_sign_raw, wctx.element) else rot_sign_raw;
            const inp = wpSimplifySibCalc(wctx.alloc, inp0);
            if (deg := wpEvalCssAngleDeg(wctx, inp)) {
                if (!std.math.isNan(deg) && !std.math.isInf(deg)) {
                    wpMapSet(wctx.ctx, wctx.computed_map, "rotate", std.fmt.allocPrint(wctx.alloc, "{s}deg", .{wpFmtNum6(wctx.alloc, deg)}) catch rot_sign_raw);
                }
            } else if (!std.mem.eql(u8, inp, rot_sign_raw)) {
                wpMapSet(wctx.ctx, wctx.computed_map, "rotate", wpEvalCssMathInValue(wctx, font_size, inp));
            }
        } else if (wpHasMathFnPrefix(rot_sign_raw) || wpContainsCssMathFn(rot_sign_raw)) {
            wpMapSet(wctx.ctx, wctx.computed_map, "rotate", wpEvalCssMathInValue(wctx, font_size, rot_sign_raw));
        }
    }

    if (wpMapHas(wctx.ctx, wctx.computed_map, "font-palette")) {
        const fp_raw = wpTrim(wpMapGet(wctx, wctx.computed_map, "font-palette"));
        if (fp_raw.len > 0 && wpContainsCssMathFn(fp_raw)) {
            const fp_eval = wpEvalCssMathInValue(wctx, font_size, fp_raw);
            if (!std.mem.eql(u8, fp_eval, fp_raw)) {
                wpMapSet(wctx.ctx, wctx.computed_map, "font-palette", fp_eval);
            }
        }
    }

    const tf_cur = wpMapGet(wctx, wctx.computed_map, "transform");
    if (tf_cur.len == 0) {
        wpMapSet(wctx.ctx, wctx.computed_map, "transform", "none");
    } else {
        let tf_val = wpTrim(tf_cur);
        while (tf_val.len > 0 && tf_val[tf_val.len - 1] == ';') : (tf_val = tf_val[0 .. tf_val.len - 1]) {}
        tf_val = wpTrim(tf_val);
        {
            let td: i32 = 0;
            let k: usize = 0;
            while (k < tf_val.len) : (k += 1) {
                if (tf_val[k] == '(') td += 1
                else if (tf_val[k] == ')' && td > 0) td -= 1;
            }
            if (td > 0) {
                let buf = OwnedBytes.init(wctx.alloc);
                buf.appendSlice(tf_val) catch return true;
                let p: i32 = 0;
                while (p < td) : (p += 1) buf.appendByte(')') catch break;
                tf_val = buf.toOwnedSlice() catch "";
            }
        }
        if (wpContainsIgnoreCase(tf_val, "calc(") ||
            wpContainsIgnoreCase(tf_val, "min(") ||
            wpContainsIgnoreCase(tf_val, "max(") ||
            wpContainsIgnoreCase(tf_val, "clamp(") ||
            wpContainsIgnoreCase(tf_val, "sign(") ||
            wpContainsIgnoreCase(tf_val, "abs(") ||
            wpContainsIgnoreCase(tf_val, "round(") ||
            wpContainsIgnoreCase(tf_val, "mod(") ||
            wpContainsIgnoreCase(tf_val, "rem(") ||
            wpContainsIgnoreCase(tf_val, "progress("))
        {
            tf_val = wpEvalCssMathInValue(wctx, font_size, tf_val);
            wpMapSet(wctx.ctx, wctx.computed_map, "transform", tf_val);
        }

        if (std.mem.eql(u8, tf_val, "perspective(none)")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "transform", "matrix(1, 0, 0, 1, 0, 0)");
        } else if (wpStartsWithIgnoreCase(tf_val, "skew(") && tf_val[tf_val.len - 1] == ')') {
            const inn = tf_val[5 .. tf_val.len - 1];
            if (comma := std.mem.indexOfScalar(u8, inn, ',')) {
                if (std.mem.indexOfScalar(u8, inn[comma + 1 ..], ',') == null) {
                    if (rx := wpToRad(wctx.alloc, inn[0..comma])) {
                        if (ry := wpToRad(wctx.alloc, inn[comma + 1 ..])) {
                            wpMapSet(wctx.ctx, wctx.computed_map, "transform", wpFmtMat6(wctx.alloc, [1.0, @tan(ry), @tan(rx), 1.0, 0.0, 0.0]));
                        }
                    }
                }
            } else {
                if (rx := wpToRad(wctx.alloc, inn)) {
                    wpMapSet(wctx.ctx, wctx.computed_map, "transform", wpFmtMat6(wctx.alloc, [1.0, 0.0, @tan(rx), 1.0, 0.0, 0.0]));
                }
            }
        } else if (wpStartsWithIgnoreCase(tf_val, "skewX(") && tf_val[tf_val.len - 1] == ')') {
            const inn = tf_val[6 .. tf_val.len - 1];
            if (rx := wpToRad(wctx.alloc, inn)) {
                wpMapSet(wctx.ctx, wctx.computed_map, "transform", wpFmtMat6(wctx.alloc, [1.0, 0.0, @tan(rx), 1.0, 0.0, 0.0]));
            }
        } else if (wpStartsWithIgnoreCase(tf_val, "skewY(") && tf_val[tf_val.len - 1] == ')') {
            const inn = tf_val[6 .. tf_val.len - 1];
            if (ry := wpToRad(wctx.alloc, inn)) {
                wpMapSet(wctx.ctx, wctx.computed_map, "transform", wpFmtMat6(wctx.alloc, [1.0, @tan(ry), 0.0, 1.0, 0.0, 0.0]));
            }
        } else if ((wpStartsWithIgnoreCase(tf_val, "rotate(") || wpStartsWithIgnoreCase(tf_val, "rotateZ(")) && tf_val[tf_val.len - 1] == ')') {
            const open_i = std.mem.indexOfScalar(u8, tf_val, '(') orelse 0;
            const inn = tf_val[open_i + 1 .. tf_val.len - 1];
            if (ra := wpToRad(wctx.alloc, inn)) {
                wpMapSet(wctx.ctx, wctx.computed_map, "transform", wpFmtMat6(wctx.alloc, [@cos(ra), @sin(ra), -@sin(ra), @cos(ra), 0.0, 0.0]));
            }
        } else if (wpStartsWithIgnoreCase(tf_val, "perspective(") && tf_val[tf_val.len - 1] == ')') {
            const inn = wpTrim(tf_val[12 .. tf_val.len - 1]);
            if (std.mem.indexOfScalar(u8, inn, ')') == null) {
                if (dpx := wpEvalCssLengthExpr(wctx, inn, 0.0, font_size, null)) {
                    if (dpx > 0.0) {
                        wpMapSet(wctx.ctx, wctx.computed_map, "transform", std.fmt.allocPrint(wctx.alloc, "matrix3d(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, {s}, 0, 0, 0, 1)", .{wpFmtNum6(wctx.alloc, -1.0 / dpx)}) catch tf_val);
                    }
                }
            }
        } else if (wpStartsWithIgnoreCase(tf_val, "matrix3d(") && tf_val[tf_val.len - 1] == ')') {
            const inn = tf_val[9 .. tf_val.len - 1];
            if (std.mem.indexOfScalar(u8, inn, ')') == null) {
                let vals: [16]f64 = [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0];
                let count: usize = 0;
                let it = std.mem.splitScalar(u8, inn, ',');
                let all_ok = true;
                while (part := it.next()) {
                    if (count >= 16) { all_ok = false; break; }
                    const pt = wpTrim(part);
                    const nv = std.fmt.parseFloat(f64, pt) catch { all_ok = false; break; };
                    if (std.math.isNan(nv) || std.math.isInf(nv)) { all_ok = false; break; }
                    vals[count] = nv;
                    count += 1;
                }
                if (all_ok && count == 16 &&
                    vals[2] == 0.0 && vals[3] == 0.0 && vals[6] == 0.0 && vals[7] == 0.0 &&
                    vals[8] == 0.0 && vals[9] == 0.0 && vals[10] == 1.0 && vals[11] == 0.0 &&
                    vals[14] == 0.0 && vals[15] == 1.0)
                {
                    wpMapSet(wctx.ctx, wctx.computed_map, "transform", wpFmtMat6(wctx.alloc, [vals[0], vals[1], vals[4], vals[5], vals[12], vals[13]]));
                }
            }
        }
    }

    // display fallback & field-sizing (lines 6237..6244)
    if (wpMapGet(wctx, wctx.computed_map, "display").len == 0) {
        const is_inl = std.mem.eql(u8, tag, "span") || std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "em") ||
            std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "i") ||
            std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "s") || std.mem.eql(u8, tag, "small") ||
            std.mem.eql(u8, tag, "code") || std.mem.eql(u8, tag, "label") || std.mem.eql(u8, tag, "abbr") ||
            std.mem.eql(u8, tag, "cite") || std.mem.eql(u8, tag, "q") || std.mem.eql(u8, tag, "sub") ||
            std.mem.eql(u8, tag, "sup") || std.mem.eql(u8, tag, "time");
        wpMapSet(wctx.ctx, wctx.computed_map, "display", if (is_inl) "inline" else "block");
    }
    if (wpMapGet(wctx, wctx.computed_map, "field-sizing").len == 0) {
        wpMapSet(wctx.ctx, wctx.computed_map, "field-sizing", "fixed");
    }

    // lwProps (lines 6245..6278)
    const lw_props: [8][]const u8 = [
        "outline-width", "border-top-width", "border-right-width", "border-bottom-width",
        "border-left-width", "column-rule-width", "row-rule-width", "rule-width",
    ];
    const anim_keys = wpGetPropStr(wctx.ctx, wctx.computed_map, "_animatedKeys");
    defer JS_FreeValue(wctx.ctx, anim_keys);
    let lwi: usize = 0;
    while (lwi < lw_props.len) : (lwi += 1) {
        const lk = lw_props[lwi];
        const bs_prop: []const u8 = if (std.mem.eql(u8, lk, "border-top-width")) "border-top-style"
        else if (std.mem.eql(u8, lk, "border-right-width")) "border-right-style"
        else if (std.mem.eql(u8, lk, "border-bottom-width")) "border-bottom-style"
        else if (std.mem.eql(u8, lk, "border-left-width")) "border-left-style"
        else "";
        const is_anim = wpMapHas(wctx.ctx, anim_keys, lk);
        if (bs_prop.len > 0 && !is_anim) {
            const bs_val = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGetOpt(wctx, wctx.computed_map, bs_prop) ?? "none"));
            if (std.mem.eql(u8, bs_val, "none") || std.mem.eql(u8, bs_val, "hidden")) {
                wpMapSet(wctx.ctx, wctx.computed_map, lk, "0px");
                continue;
            }
        }
        const lv = wpToLowerAlloc(wctx.alloc, wpTrim(wpMapGet(wctx, wctx.computed_map, lk)));
        if (lv.len == 0) {
            if (bs_prop.len > 0) wpMapSet(wctx.ctx, wctx.computed_map, lk, "3px");
            continue;
        }
        if (std.mem.eql(u8, lv, "thin") || std.mem.eql(u8, lv, "hairline")) wpMapSet(wctx.ctx, wctx.computed_map, lk, "1px")
        else if (std.mem.eql(u8, lv, "medium")) wpMapSet(wctx.ctx, wctx.computed_map, lk, "3px")
        else if (std.mem.eql(u8, lv, "thick")) wpMapSet(wctx.ctx, wctx.computed_map, lk, "5px")
        else {
            if (px := wpEvalCssLengthExpr(wctx, lv, 0.0, font_size, null)) {
                const pos_px = if (px < 0.0) 0.0 else px;
                const snapped: f64 = if (px > 0.0 && px < 1.0) 1.0 else @floor(pos_px + (if (is_anim) @as(f64, 1.0e-3) else @as(f64, 0.0)));
                wpMapSet(wctx.ctx, wctx.computed_map, lk, wpFormatCssPx(wctx, snapped));
            }
        }
    }

    // text-indent (lines 6279..6309)
    const ti_raw = wpTrim(wpMapGet(wctx, wctx.computed_map, "text-indent"));
    if (ti_raw.len > 0) {
        const ti_parts = wpSplitTopLevelWs(wctx.alloc, ti_raw);
        let ti_len: []const u8 = "";
        let has_hang = false;
        let has_each = false;
        let tii: usize = 0;
        while (tii < ti_parts.len) : (tii += 1) {
            const p = ti_parts[tii];
            const pl = wpToLowerAlloc(wctx.alloc, p);
            if (std.mem.eql(u8, pl, "hanging")) has_hang = true
            else if (std.mem.eql(u8, pl, "each-line")) has_each = true
            else ti_len = p;
        }
        if (ti_len.len > 0 && std.mem.indexOfScalar(u8, ti_len, '%') == null) {
            if (px := wpEvalCssLengthExpr(wctx, ti_len, 0.0, font_size, null)) {
                ti_len = wpFormatCssPx(wctx, px);
            }
        } else if (ti_len.len > 6 && wpStartsWithIgnoreCase(ti_len, "calc(") && ti_len[ti_len.len - 1] == ')') {
            const inner = wpTrim(ti_len[5 .. ti_len.len - 1]);
            const px_c = wpEvalArith(wpReplacePctEmPxForArith(wctx.alloc, inner, 0.0, 1.0, font_size));
            const pct_c = wpEvalArith(wpReplacePctEmPxForArith(wctx.alloc, inner, 1.0, 0.0, font_size));
            if (px_v := px_c) {
                if (pct_v := pct_c) {
                    const p_r = @round(pct_v * 1000000.0) / 1000000.0;
                    const x_r = @round(px_v * 1000000.0) / 1000000.0;
                    const had_pct = std.mem.indexOfScalar(u8, inner, '%') != null;
                    if (@abs(x_r) < 1.0e-9) {
                        ti_len = std.fmt.allocPrint(wctx.alloc, "{s}%", .{wpFmtNum6(wctx.alloc, p_r)}) catch ti_len;
                    } else if (@abs(p_r) < 1.0e-9 && !had_pct) {
                        ti_len = wpFormatCssPx(wctx, x_r);
                    } else if (x_r < 0.0) {
                        ti_len = std.fmt.allocPrint(wctx.alloc, "calc({s}% - {s})", .{ wpFmtNum6(wctx.alloc, p_r), wpFormatCssPx(wctx, -x_r) }) catch ti_len;
                    } else {
                        ti_len = std.fmt.allocPrint(wctx.alloc, "calc({s}% + {s})", .{ wpFmtNum6(wctx.alloc, p_r), wpFormatCssPx(wctx, x_r) }) catch ti_len;
                    }
                }
            }
        } else if (ti_len.len > 0 && std.mem.indexOfScalar(u8, ti_len, '%') != null) {
            ti_len = wpResolveMathArgsKeepingPct(wctx, ti_len, font_size);
        }
        if (ti_len.len > 0) {
            let out = OwnedBytes.init(wctx.alloc);
            out.appendSlice(ti_len) catch return true;
            if (has_hang) out.appendSlice(" hanging") catch return true;
            if (has_each) out.appendSlice(" each-line") catch return true;
            wpMapSet(wctx.ctx, wctx.computed_map, "text-indent", out.items);
        }
    }

    // color with sign() (lines 6370..6372)
    if (wpMapHas(wctx.ctx, wctx.computed_map, "color")) {
        const c_val = wpMapGet(wctx, wctx.computed_map, "color");
        if (wpContainsIgnoreCase(c_val, "sign(")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "color", wpNormCol(wctx, is_dark_color_scheme, c_val));
        }
    }

    // zoom (lines 6373..6398)
    const z_cur = wpMapGet(wctx, wctx.computed_map, "zoom");
    if (z_cur.len == 0) {
        wpMapSet(wctx.ctx, wctx.computed_map, "zoom", "1");
    } else {
        const z_raw = wpTrim(z_cur);
        const z_low = wpToLowerAlloc(wctx.alloc, z_raw);
        if (std.mem.eql(u8, z_low, "normal") || std.mem.eql(u8, z_low, "0") || std.mem.eql(u8, z_low, "0%")) {
            wpMapSet(wctx.ctx, wctx.computed_map, "zoom", "1");
        } else {
            let z_num: f64? = null;
            if (wpIsPlainNumber(z_raw) && z_raw[0] != '-') {
                z_num = std.fmt.parseFloat(f64, z_raw) catch null;
            } else if (wpEndsWithIgnoreCase(z_raw, "%") && wpIsPlainNumber(z_raw[0 .. z_raw.len - 1]) && z_raw[0] != '-') {
                if (v := std.fmt.parseFloat(f64, z_raw[0 .. z_raw.len - 1]) catch null) z_num = v / 100.0;
            } else if (wpHasMathFnPrefix(z_raw)) {
                const z_sig = wpEvalSignCalls(wctx, z_raw, wctx.element);
                const norm = wpReplacePctDiv100(wctx.alloc, z_sig);
                z_num = wpEvalCssLengthExpr(wctx, norm, 0.0, font_size, null);
            }
            if (zn := z_num) {
                if (!std.math.isNan(zn) && !std.math.isInf(zn)) {
                    if (zn == 0.0) {
                        wpMapSet(wctx.ctx, wctx.computed_map, "zoom", "1");
                    } else {
                        wpMapSet(wctx.ctx, wctx.computed_map, "zoom", wpFmtNum6(wctx.alloc, zn));
                    }
                } else {
                    wpMapSet(wctx.ctx, wctx.computed_map, "zoom", z_raw);
                }
            } else {
                wpMapSet(wctx.ctx, wctx.computed_map, "zoom", z_raw);
            }
        }
    }

    wpEvalRegisteredCustomProps(wctx, font_size);

    // Export shared state for Part 2 via stateObj
    if (wpIsObj(wctx.state_obj)) {
        wpSetPropStr(wctx.ctx, wctx.state_obj, "fontSize", jsFloat(font_size));
        wpSetPropStr(wctx.ctx, wctx.state_obj, "isDarkColorScheme", jsBool(is_dark_color_scheme));
        wpSetPropStr(wctx.ctx, wctx.state_obj, "pos", jsNewString(wctx.ctx, pos));
        wpSetPropStr(wctx.ctx, wctx.state_obj, "fl", jsNewString(wctx.ctx, fl));
        wpSetPropStr(wctx.ctx, wctx.state_obj, "tag", jsNewString(wctx.ctx, tag));
        wpSetPropStr(wctx.ctx, wctx.state_obj, "disp", jsNewString(wctx.ctx, disp));
        wpSetPropStr(wctx.ctx, wctx.state_obj, "isNonReplacedInline", jsBool(is_non_replaced_inline));
        wpSetPropStr(wctx.ctx, wctx.state_obj, "isInsideReplacedContent", jsBool(is_inside_replaced_content));
        wpSetPropStr(wctx.ctx, wctx.state_obj, "cbEl", JS_DupValue(wctx.ctx, cb_el));
        wpSetPropStr(wctx.ctx, wctx.state_obj, "cbW", if (st.has_cb_w) jsFloat(st.cb_w) else jsNull());
    }

    return false;
}

// =========================================================================
// 7. QuickJS Entrypoint & Registration
// =========================================================================

@c fn qjs_win_applyUsedValuesPart1(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(true);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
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
        if (!wpIsNullOrUndef(p_val)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, p_val, 0);
            if (ptr != null) {
                defer JS_FreeCString(ctx, ptr);
                const slice = unsafe { ptr.?[0..len] };
                norm_pseudo = unsafe { alloc.dupe(u8, slice) } catch "";
            } else {
                wpClearEx(ctx);
            }
        }
    }

    const wctx = WpCtx{
        ctx: ctx,
        global_obj: global_obj,
        alloc: alloc,
        element: element,
        computed_map: computed_map,
        normalized_pseudo: norm_pseudo,
        state_obj: state_obj,
    };

    const done = wpApplyUsedValuesPart1(wctx);
    return jsBool(done);
}

@c fn qjs_win_evalGradientComputed(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const g_val = unsafe { argv[0] };
    if (wpIsNullOrUndef(g_val)) return jsUndefined();
    let g_len: usize = 0;
    const g_ptr = JS_ToCStringLen2(ctx, &g_len, g_val, 0);
    if (g_ptr == null) {
        wpClearEx(ctx);
        return jsUndefined();
    }
    const grad_raw = unsafe { alloc.dupe(u8, g_ptr.?[0..g_len]) } catch "";
    JS_FreeCString(ctx, g_ptr);

    let font_size: f64 = 16.0;
    if (argc >= 2) {
        let fs_n: f64 = 0.0;
        if (JS_ToFloat64(ctx, &fs_n, unsafe { argv[1] }) == 0 && !std.math.isNan(fs_n) && fs_n > 0.0) {
            font_size = fs_n;
        }
    }
    let is_dark = false;
    if (argc >= 3) {
        const d_val = unsafe { argv[2] };
        if (!wpIsNullOrUndef(d_val)) {
            is_dark = JS_ToBool(ctx, d_val) != 0;
        }
    }
    const cmap = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    const element = if (argc >= 5) unsafe { argv[4] } else jsUndefined();

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    const wctx = WpCtx{
        ctx: ctx,
        global_obj: global_obj,
        alloc: alloc,
        element: element,
        computed_map: cmap,
        normalized_pseudo: "",
        state_obj: jsUndefined(),
    };
    const res = wpEvalGradientComputed(wctx, font_size, is_dark, grad_raw);
    return jsNewString(ctx, res);
}

@c fn qjs_win_resolveContentGradients(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const element = unsafe { argv[0] };
    const cmap = unsafe { argv[1] };
    let font_size: f64 = 16.0;
    if (argc >= 3) {
        let fs_n: f64 = 0.0;
        if (JS_ToFloat64(ctx, &fs_n, unsafe { argv[2] }) == 0 && !std.math.isNan(fs_n) && fs_n > 0.0) {
            font_size = fs_n;
        }
    }
    let is_dark = false;
    if (argc >= 4) {
        const d_val = unsafe { argv[3] };
        if (!wpIsNullOrUndef(d_val)) {
            is_dark = JS_ToBool(ctx, d_val) != 0;
        }
    }

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    const wctx = WpCtx{
        ctx: ctx,
        global_obj: global_obj,
        alloc: alloc,
        element: element,
        computed_map: cmap,
        normalized_pseudo: "",
        state_obj: jsUndefined(),
    };
    wpResolveContentGradients(wctx, font_size, is_dark);
    return jsUndefined();
}

pub fn registerWindowCssUsedP1(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_win_applyUsedValuesPart1", qjs_win_applyUsedValuesPart1, 4);
    defineMethod(ctx, global, "__capsurf_win_evalGradientComputed", qjs_win_evalGradientComputed, 5);
    defineMethod(ctx, global, "__capsurf_win_resolveContentGradients", qjs_win_resolveContentGradients, 4);
}
