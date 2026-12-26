// src/js/impl/window_css_used_geom_impl.cp
// Pure CP implementation of CSS length/angle/shadow/basic-shape evaluation
// and element used width/height computation.
// Sunk from src/js/shim/window.js:
// - formatCssPx
// - getViewportMetricsForElement
// - resolveComputedUrlString
// - evalCssLengthExpr
// - hasLayoutBox
// - syncAnimMapForUsedSize
// - computeElementUsedWidthPx
// - computeElementUsedHeightPx
// - findStickyScrollportSize
// - evalCssAngleDeg
// - resolveTextShadowValue
// - makeEvalLinLenPctTok
// - evalBasicShapeComputedWithCtx

import { OwnedBytes, ManagedVec } from "cap:col";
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
    JS_NewCFunctionData2,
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
// 1. Context, Re-entrancy Guards & Basic Helpers
// =========================================================================

const UgCtx = struct {
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
};

const UgViewport = struct {
    vw: f64,
    vh: f64,
    vi: f64,
    vb: f64,
};

const UgCacheEpoch = struct {
    ctx_ptr: usize,
    dom_epoch: f64,
    cssom_epoch: f64,
    glob_iw: f64,
    glob_ih: f64,
};

const UgViewportCacheSlot = struct {
    ctx_ptr: usize,
    doc_u64: u64,
    dom_epoch: f64,
    cssom_epoch: f64,
    glob_iw: f64,
    glob_ih: f64,
    vp: UgViewport,
};

const UgUsedGeomCacheSlot = struct {
    ctx_ptr: usize,
    el_nid: i32,
    el_u64: u64,
    dom_epoch: f64,
    cssom_epoch: f64,
    glob_iw: f64,
    glob_ih: f64,
    kind: u8, // 0 = width, 1 = height (!from_parent_walk), 2 = height (from_parent_walk)
    val: f64,
};

const UgUsedSizeMapResult = struct {
    map: JSValue,
    has_anim: bool,
};

const UgPctPx = struct {
    pct: f64,
    px: f64,
};

@tls let ug_in_root_wm: bool = false;
@tls let ug_in_root_fs: bool = false;
@tls let ug_in_root_lh: bool = false;
@tls let ug_vp_cache: [8]UgViewportCacheSlot = undefined;
@tls let ug_vp_cache_inited: bool = false;
@tls let ug_vp_cache_cursor: usize = 0;
@tls let ug_used_geom_cache: [64]UgUsedGeomCacheSlot = undefined;
@tls let ug_used_geom_cache_inited: bool = false;
@tls let ug_used_geom_no_cache: bool = false;

fn ugEnsureCachesInit() {
    if (!ug_vp_cache_inited) {
        let i: usize = 0;
        while (i < 8) : (i += 1) {
            ug_vp_cache[i] = UgViewportCacheSlot{
                ctx_ptr: 0,
                doc_u64: 0,
                dom_epoch: -1.0,
                cssom_epoch: -1.0,
                glob_iw: -1.0,
                glob_ih: -1.0,
                vp: UgViewport{ vw: 800.0, vh: 600.0, vi: 800.0, vb: 600.0 },
            };
        }
        ug_vp_cache_inited = true;
    }
    if (!ug_used_geom_cache_inited) {
        let i: usize = 0;
        while (i < 64) : (i += 1) {
            ug_used_geom_cache[i] = UgUsedGeomCacheSlot{
                ctx_ptr: 0,
                el_nid: 0,
                el_u64: 0,
                dom_epoch: -1.0,
                cssom_epoch: -1.0,
                glob_iw: -1.0,
                glob_ih: -1.0,
                kind: 255,
                val: 0.0,
            };
        }
        ug_used_geom_cache_inited = true;
    }
}

fn ugUsedGeomCacheIdx(el_u64: u64, el_nid: i32, kind: u8): usize {
    let h: u64 = (el_u64 >> 4) ^ @as(u64, @bitCast(@as(i64, el_nid)));
    h *%= 2654435761;
    h ^= @as(u64, kind) *% 17;
    h ^= h >> 16;
    return @as(usize, @intCast(h & 63));
}

fn ugReadCacheEpoch(uctx: UgCtx): UgCacheEpoch {
    return UgCacheEpoch{
        ctx_ptr: unsafe { @intFromPtr(uctx.ctx) },
        dom_epoch: ugGetF64Prop(uctx.ctx, uctx.global_obj, "__capsurf_domMutationEpoch") ?? 0.0,
        cssom_epoch: ugGetF64Prop(uctx.ctx, uctx.global_obj, "__capsurf_cssom_epoch") ?? 0.0,
        glob_iw: ugGetF64Prop(uctx.ctx, uctx.global_obj, "innerWidth") ?? -1.0,
        glob_ih: ugGetF64Prop(uctx.ctx, uctx.global_obj, "innerHeight") ?? -1.0,
    };
}

fn ugIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn ugTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn ugIsAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn ugIsDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn ugIsIdentChar(c: u8): bool {
    return ugIsAlpha(c) || ugIsDigit(c) || c == '_' || c == '-';
}

fn ugToLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn ugDupe(alloc: std.mem.Allocator, s: []const u8): ([]u8)! {
    let ob = OwnedBytes.fromSlice(alloc, s)?;
    defer ob.deinit();
    return ob.toOwnedSlice()?;
}

fn ugToLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    out.reserve(s.len) catch return s;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out.appendByte(ugToLowerAscii(s[i])) catch return s;
    }
    const owned = out.toOwnedSlice() catch return s;
    return owned;
}

fn ugEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (ugToLowerAscii(a[i]) != ugToLowerAscii(b[i])) return false;
    }
    return true;
}

fn ugStartsWith(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.mem.eql(u8, s[0..prefix.len], prefix);
}

fn ugStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return ugEqlIgnoreCase(s[0..prefix.len], prefix);
}

fn ugIndexOfIgnoreCase(haystack: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (haystack.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (ugEqlIgnoreCase(haystack[i .. i + needle.len], needle)) return i;
    }
    return null;
}

fn ugDupeZ(alloc: std.mem.Allocator, s: []const u8): [:0]const u8 {
    let ob = OwnedBytes.init(alloc);
    defer ob.deinit();
    ob.appendSlice(s) catch return "";
    ob.appendByte(0) catch return "";
    const raw = ob.toOwnedSlice() catch return "";
    return unsafe { raw[0..s.len :0] };
}

fn ugClearEx(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn ugIsNullOrUndef(val: JSValue): bool {
    return val.tag == JS_TAG_NULL || val.tag == JS_TAG_UNDEFINED;
}

fn ugIsValidObj(val: JSValue): bool {
    return val.tag == JS_TAG_OBJECT;
}

fn ugSameJsValue(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn ugJsToStr(uctx: UgCtx, val: JSValue): []const u8 {
    if (ugIsNullOrUndef(val)) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(uctx.ctx, &len, val, 0);
    if (ptr == null) return "";
    defer JS_FreeCString(uctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return ugDupe(uctx.alloc, slice) catch "";
}

fn ugJsToF64Opt(ctx: *JSContext, val: JSValue): f64? {
    if (ugIsNullOrUndef(val)) return null;
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, val) != 0) {
        ugClearEx(ctx);
        return null;
    }
    return out;
}

fn ugGetPropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8): JSValue {
    if (!ugIsValidObj(obj)) return jsUndefined();
    const res = JS_GetPropertyStr(ctx, obj, name);
    if (jsIsException(res)) {
        ugClearEx(ctx);
        return jsUndefined();
    }
    return res;
}

fn ugGetIntProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: i32): i32 {
    if (!ugIsValidObj(obj)) return fallback;
    const v = ugGetPropStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (ugIsNullOrUndef(v)) return fallback;
    let out: i32 = fallback;
    if (JS_ToInt32(ctx, &out, v) != 0) {
        ugClearEx(ctx);
        return fallback;
    }
    return out;
}

fn ugGetF64Prop(ctx: *JSContext, obj: JSValue, name: [*c]const u8): f64? {
    if (!ugIsValidObj(obj)) return null;
    const val = ugGetPropStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    if (val.tag != JS_TAG_INT && val.tag != JS_TAG_FLOAT64) return null;
    return ugJsToF64Opt(ctx, val);
}

fn ugGetStrProp(uctx: UgCtx, obj: JSValue, name: [*c]const u8): []const u8 {
    if (!ugIsValidObj(obj)) return "";
    const prop_val = ugGetPropStr(uctx.ctx, obj, name);
    defer JS_FreeValue(uctx.ctx, prop_val);
    if (ugIsNullOrUndef(prop_val)) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(uctx.ctx, &len, prop_val, 0);
    if (ptr == null) return "";
    defer JS_FreeCString(uctx.ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return ugDupe(uctx.alloc, slice) catch "";
}

fn ugCallWinHelper(ctx: *JSContext, global_obj: JSValue, primary: [*c]const u8, fallback: [*c]const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    let fn_val = ugGetPropStr(ctx, global_obj, primary);
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        fn_val = ugGetPropStr(ctx, global_obj, fallback);
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const res = JS_Call(ctx, fn_val, global_obj, argc, argv);
    if (jsIsException(res)) {
        ugClearEx(ctx);
        return jsUndefined();
    }
    return res;
}

fn ugMapHas(ctx: *JSContext, map_obj: JSValue, key: []const u8): bool {
    if (!ugIsValidObj(map_obj)) return false;
    const has_fn = ugGetPropStr(ctx, map_obj, "has");
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    const j_k = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_k);
    let args: [1]JSValue = [j_k];
    const res = JS_Call(ctx, has_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        ugClearEx(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn ugMapGetStr(uctx: UgCtx, map_obj: JSValue, key: []const u8): []const u8 {
    if (!ugIsValidObj(map_obj)) return "";
    const get_fn = ugGetPropStr(uctx.ctx, map_obj, "get");
    defer JS_FreeValue(uctx.ctx, get_fn);
    if (!JS_IsFunction(uctx.ctx, get_fn)) return "";
    const j_k = jsNewString(uctx.ctx, key);
    defer JS_FreeValue(uctx.ctx, j_k);
    let args: [1]JSValue = [j_k];
    const res = JS_Call(uctx.ctx, get_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        ugClearEx(uctx.ctx);
        return "";
    }
    defer JS_FreeValue(uctx.ctx, res);
    if (ugIsNullOrUndef(res)) return "";
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(uctx.ctx, &s_len, res, 0);
    if (s_ptr == null) return "";
    defer JS_FreeCString(uctx.ctx, s_ptr);
    const s_slice = unsafe { s_ptr.?[0..s_len] };
    return ugDupe(uctx.alloc, s_slice) catch "";
}

fn ugCollectRawComputedMap(uctx: UgCtx, el: JSValue, pseudo: []const u8): JSValue {
    const j_p = jsNewString(uctx.ctx, pseudo);
    defer JS_FreeValue(uctx.ctx, j_p);
    let args: [2]JSValue = [el, j_p];
    return ugCallWinHelper(uctx.ctx, uctx.global_obj, "__capsurf_win_collectRawComputedMap", "collectRawComputedMap", 2, unsafe { @ptrCast(&args[0]) });
}

fn ugCollectRawComputedMapReadonly(uctx: UgCtx, el: JSValue, pseudo: []const u8): JSValue {
    const j_p = jsNewString(uctx.ctx, pseudo);
    defer JS_FreeValue(uctx.ctx, j_p);
    let args: [2]JSValue = [el, j_p];
    return ugCallWinHelper(uctx.ctx, uctx.global_obj, "__capsurf_win_collectRawComputedMapReadonly", "collectRawComputedMapReadonly", 2, unsafe { @ptrCast(&args[0]) });
}

fn ugGetDefaultDisplay(uctx: UgCtx, el: JSValue): []const u8 {
    let args: [1]JSValue = [el];
    const res = ugCallWinHelper(uctx.ctx, uctx.global_obj, "__capsurf_win_getDefaultDisplayForElement", "getDefaultDisplayForElement", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(uctx.ctx, res);
    if (ugIsNullOrUndef(res)) return "inline";
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(uctx.ctx, &s_len, res, 0);
    if (s_ptr == null) return "inline";
    defer JS_FreeCString(uctx.ctx, s_ptr);
    if (s_len == 0) return "inline";
    const s_slice = unsafe { s_ptr.?[0..s_len] };
    return ugDupe(uctx.alloc, s_slice) catch "inline";
}

fn ugGetStyleNodesForElement(uctx: UgCtx, el: JSValue): JSValue {
    let args: [1]JSValue = [el];
    return ugCallWinHelper(uctx.ctx, uctx.global_obj, "__capsurf_win_getStyleNodesForElement", "getStyleNodesForElement", 1, unsafe { @ptrCast(&args[0]) });
}

fn ugResolveVarsInMap(uctx: UgCtx, r_map: JSValue) {
    let args: [1]JSValue = [r_map];
    const r = ugCallWinHelper(uctx.ctx, uctx.global_obj, "__capsurf_win_resolveVarsInMap", "resolveVarsInMap", 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(uctx.ctx, r);
}

fn ugGetComputedPropNative(uctx: UgCtx, el: JSValue, prop: []const u8): []const u8 {
    if (!ugIsValidObj(el)) return "";
    const nid = ugGetIntProp(uctx.ctx, el, "_nid", 0);
    if (nid <= 0) return "";
    const fn_val = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_get_computed_prop");
    defer JS_FreeValue(uctx.ctx, fn_val);
    if (!JS_IsFunction(uctx.ctx, fn_val)) return "";
    const j_prop = jsNewString(uctx.ctx, prop);
    defer JS_FreeValue(uctx.ctx, j_prop);
    let args: [2]JSValue = [jsInt(nid), j_prop];
    const res = JS_Call(uctx.ctx, fn_val, uctx.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        ugClearEx(uctx.ctx);
        return "";
    }
    defer JS_FreeValue(uctx.ctx, res);
    if (ugIsNullOrUndef(res)) return "";
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(uctx.ctx, &s_len, res, 0);
    if (s_ptr == null) return "";
    defer JS_FreeCString(uctx.ctx, s_ptr);
    const s_slice = unsafe { s_ptr.?[0..s_len] };
    return ugDupe(uctx.alloc, s_slice) catch "";
}

fn ugGetActiveComputedEl(uctx: UgCtx): JSValue {
    return ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_activeComputedEl");
}

fn ugSetActiveComputedEl(uctx: UgCtx, el: JSValue): JSValue {
    const prev = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_activeComputedEl");
    * = JS_SetPropertyStr(uctx.ctx, uctx.global_obj, "__capsurf_activeComputedEl", JS_DupValue(uctx.ctx, el));
    return prev;
}

fn ugRestoreActiveComputedEl(uctx: UgCtx, prev: JSValue) {
    * = JS_SetPropertyStr(uctx.ctx, uctx.global_obj, "__capsurf_activeComputedEl", prev);
}

fn ugGetParentElOrNode(ctx: *JSContext, el: JSValue): JSValue {
    if (!ugIsValidObj(el)) return jsNull();
    let p = ugGetPropStr(ctx, el, "parentElement");
    if (!ugIsNullOrUndef(p)) return p;
    JS_FreeValue(ctx, p);
    return ugGetPropStr(ctx, el, "parentNode");
}

fn ugHasAnchorFn(s_low: []const u8): bool {
    return std.mem.indexOf(u8, s_low, "anchor(") != null || std.mem.indexOf(u8, s_low, "anchor-size(") != null;
}

fn ugGetElTagLower(uctx: UgCtx, el: JSValue): []const u8 {
    if (!ugIsValidObj(el)) return "";
    const tn = ugGetStrProp(uctx, el, "tagName");
    if (tn.len > 0) return ugToLowerAlloc(uctx.alloc, tn);
    const ln = ugGetStrProp(uctx, el, "localName");
    if (ln.len > 0) return ugToLowerAlloc(uctx.alloc, ln);
    return "";
}

// =========================================================================
// 2. Number Formatting Helpers (formatCssPx, toFixed, toPrecision)
// =========================================================================

fn ugStripTrailingZeros(s: []const u8): []const u8 {
    if (std.mem.indexOfScalar(u8, s, '.') == null) return s;
    let end = s.len;
    while (end > 0 && s[end - 1] == '0') : (end -= 1) {}
    if (end > 0 && s[end - 1] == '.') end -= 1;
    const trimmed = s[0..end];
    if (std.mem.eql(u8, trimmed, "-0")) return "0";
    return trimmed;
}

fn ugFmtFixed4(alloc: std.mem.Allocator, n: f64): []const u8 {
    if (std.math.isNan(n) || std.math.isInf(n) || @abs(n) < 1.0e-9) return "0";
    const scaled = @round(n * 10000.0) / 10000.0;
    if (@abs(scaled) < 1.0e-9) return "0";
    const raw = std.fmt.allocPrint(alloc, "{d:.4}", .{scaled}) catch return "0";
    if (std.mem.indexOfScalar(u8, raw, '.') == null) return raw;
    let end = raw.len;
    while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
    if (end > 0 && raw[end - 1] == '.') end -= 1;
    const trimmed = raw[0..end];
    if (std.mem.eql(u8, trimmed, "-0")) return "0";
    return trimmed;
}

fn ugFmtFixed6(alloc: std.mem.Allocator, n: f64): []const u8 {
    if (std.math.isNan(n) || std.math.isInf(n) || @abs(n) < 1.0e-12) return "0";
    const scaled = @round(n * 1000000.0) / 1000000.0;
    if (@abs(scaled) < 1.0e-12) return "0";
    const raw = std.fmt.allocPrint(alloc, "{d:.6}", .{scaled}) catch return "0";
    if (std.mem.indexOfScalar(u8, raw, '.') == null) return raw;
    let end = raw.len;
    while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
    if (end > 0 && raw[end - 1] == '.') end -= 1;
    const trimmed = raw[0..end];
    if (std.mem.eql(u8, trimmed, "-0")) return "0";
    return trimmed;
}

fn ugRoundHalfToEven(x: f64): f64 {
    const fl = @floor(x);
    const diff = x - fl;
    if (diff < 0.5) return fl;
    if (diff > 0.5) return fl + 1.0;
    const half = fl * 0.5;
    if (half == @floor(half)) return fl;
    return fl + 1.0;
}

fn ugFmtPrecision6(alloc: std.mem.Allocator, n: f64): []const u8 {
    if (std.math.isNan(n) || std.math.isInf(n) || @abs(n) < 1.0e-9) return "0";
    const a = @abs(n);
    const exp_f = @floor(@log10(a));
    const exp_i = @as(i32, @intFromFloat(exp_f));
    const dec_places_i = 5 - exp_i;
    if (dec_places_i <= 0) {
        const factor = std.math.pow(f64, 10.0, @as(f64, @floatFromInt(dec_places_i)));
        const rounded = ugRoundHalfToEven(n * factor) / factor;
        const raw = std.fmt.allocPrint(alloc, "{d:.0}", .{rounded}) catch return "0";
        if (std.mem.eql(u8, raw, "-0")) return "0";
        return raw;
    }
    if (dec_places_i > 12) {
        return ugFmtFixed6(alloc, n);
    }
    const factor = std.math.pow(f64, 10.0, @as(f64, @floatFromInt(dec_places_i)));
    const rounded = @round(n * factor) / factor;
    const raw = switch (dec_places_i) {
        1 => std.fmt.allocPrint(alloc, "{d:.1}", .{rounded}) catch return "0",
        2 => std.fmt.allocPrint(alloc, "{d:.2}", .{rounded}) catch return "0",
        3 => std.fmt.allocPrint(alloc, "{d:.3}", .{rounded}) catch return "0",
        4 => std.fmt.allocPrint(alloc, "{d:.4}", .{rounded}) catch return "0",
        5 => std.fmt.allocPrint(alloc, "{d:.5}", .{rounded}) catch return "0",
        6 => std.fmt.allocPrint(alloc, "{d:.6}", .{rounded}) catch return "0",
        7 => std.fmt.allocPrint(alloc, "{d:.7}", .{rounded}) catch return "0",
        8 => std.fmt.allocPrint(alloc, "{d:.8}", .{rounded}) catch return "0",
        9 => std.fmt.allocPrint(alloc, "{d:.9}", .{rounded}) catch return "0",
        10 => std.fmt.allocPrint(alloc, "{d:.10}", .{rounded}) catch return "0",
        11 => std.fmt.allocPrint(alloc, "{d:.11}", .{rounded}) catch return "0",
        else => std.fmt.allocPrint(alloc, "{d:.12}", .{rounded}) catch return "0",
    };
    if (std.mem.indexOfScalar(u8, raw, '.') == null) return raw;
    let end = raw.len;
    while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
    if (end > 0 && raw[end - 1] == '.') end -= 1;
    const trimmed = raw[0..end];
    if (std.mem.eql(u8, trimmed, "-0")) return "0";
    return trimmed;
}

fn ugFormatCssPx(alloc: std.mem.Allocator, n: f64): []const u8 {
    if (std.math.isInf(n)) return if (n < 0.0) "-10000000px" else "10000000px";
    if (std.math.isNan(n) || @abs(n) < 1.0e-9) return "0px";
    const num_s = ugFmtPrecision6(alloc, n);
    return std.fmt.allocPrint(alloc, "{s}px", .{num_s}) catch "0px";
}

// =========================================================================
// 3. Viewport Metrics & URL Resolution
// =========================================================================

fn ugGetViewportMetrics(uctx: UgCtx, el: JSValue): UgViewport {
    ugEnsureCachesInit();
    let od = jsUndefined();
    if (ugIsValidObj(el)) {
        od = ugGetPropStr(uctx.ctx, el, "ownerDocument");
    }
    defer JS_FreeValue(uctx.ctx, od);

    const doc_u64: u64 = if (ugIsValidObj(od)) unsafe { od.u.uint64 } else 0;
    let ep = UgCacheEpoch{
        ctx_ptr: 0,
        dom_epoch: -1.0,
        cssom_epoch: -1.0,
        glob_iw: -1.0,
        glob_ih: -1.0,
    };
    if (!ug_in_root_wm) {
        ep = ugReadCacheEpoch(uctx);
        let ci: usize = 0;
        while (ci < 8) : (ci += 1) {
            const slot = ug_vp_cache[ci];
            if (slot.ctx_ptr == ep.ctx_ptr &&
                slot.doc_u64 == doc_u64 &&
                slot.dom_epoch == ep.dom_epoch &&
                slot.cssom_epoch == ep.cssom_epoch &&
                slot.glob_iw == ep.glob_iw &&
                slot.glob_ih == ep.glob_ih)
            {
                return slot.vp;
            }
        }
    }

    let target_win = jsUndefined();
    if (ugIsValidObj(od)) {
        target_win = ugGetPropStr(uctx.ctx, od, "defaultView");
    }
    if (!ugIsValidObj(target_win)) {
        JS_FreeValue(uctx.ctx, target_win);
        target_win = JS_DupValue(uctx.ctx, uctx.global_obj);
    }
    defer JS_FreeValue(uctx.ctx, target_win);

    let vw: f64 = 800.0;
    if (w_win := ugGetF64Prop(uctx.ctx, target_win, "innerWidth")) {
        if (w_win > 0.0) vw = w_win;
    } else if (w_glob := ugGetF64Prop(uctx.ctx, uctx.global_obj, "innerWidth")) {
        if (w_glob > 0.0) vw = w_glob;
    }

    let vh: f64 = 600.0;
    if (h_win := ugGetF64Prop(uctx.ctx, target_win, "innerHeight")) {
        if (h_win > 0.0) vh = h_win;
    } else if (h_glob := ugGetF64Prop(uctx.ctx, uctx.global_obj, "innerHeight")) {
        if (h_glob > 0.0) vh = h_glob;
    }

    let is_vertical_root = false;
    let used_fallback_el = false;
    if (!ug_in_root_wm) {
        let root_el = jsNull();
        if (ugIsValidObj(od)) {
            root_el = ugGetPropStr(uctx.ctx, od, "documentElement");
        }
        if (!ugIsValidObj(root_el)) {
            JS_FreeValue(uctx.ctx, root_el);
            const doc = ugGetPropStr(uctx.ctx, uctx.global_obj, "document");
            defer JS_FreeValue(uctx.ctx, doc);
            if (ugIsValidObj(doc)) {
                root_el = ugGetPropStr(uctx.ctx, doc, "documentElement");
            }
        }
        if (!ugIsValidObj(root_el) && ugIsValidObj(el) && ugGetIntProp(uctx.ctx, el, "nodeType", 0) == 1) {
            JS_FreeValue(uctx.ctx, root_el);
            root_el = JS_DupValue(uctx.ctx, el);
            used_fallback_el = true;
        }
        defer JS_FreeValue(uctx.ctx, root_el);

        if (ugIsValidObj(root_el) && ugGetIntProp(uctx.ctx, root_el, "nodeType", 0) == 1) {
            ug_in_root_wm = true;
            defer ug_in_root_wm = false;
            let wm_low = ugGetSinglePropFast(uctx, root_el, "writing-mode");
            if (wm_low.len == 0) wm_low = "horizontal-tb";
            if (std.mem.eql(u8, wm_low, "vertical-rl") ||
                std.mem.eql(u8, wm_low, "vertical-lr") ||
                std.mem.eql(u8, wm_low, "sideways-rl") ||
                std.mem.eql(u8, wm_low, "sideways-lr")) {
                is_vertical_root = true;
            }

            // Deduct unconditional root scrollbar thickness (overflow: scroll / scrollbar-gutter: stable)
            let ox = ugGetSinglePropFast(uctx, root_el, "overflow-x");
            let oy = ugGetSinglePropFast(uctx, root_el, "overflow-y");
            const need_sb_check = ox.len == 0 || oy.len == 0 ||
                std.mem.eql(u8, ox, "scroll") || std.mem.eql(u8, ox, "auto") ||
                std.mem.eql(u8, oy, "scroll") || std.mem.eql(u8, oy, "auto");
            if (need_sb_check) {
                const r_map = ugCollectRawComputedMapReadonly(uctx, root_el, "");
                defer JS_FreeValue(uctx.ctx, r_map);
                if (ox.len == 0 || oy.len == 0) {
                    const ov = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, r_map, "overflow")));
                    if (ov.len > 0) {
                        let it = std.mem.tokenizeAny(u8, ov, " \t\r\n");
                        const first = it.next() ?? "";
                        const second = it.next() ?? first;
                        if (ox.len == 0) ox = first;
                        if (oy.len == 0) oy = second;
                    }
                }
                const sb_w_prop = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, r_map, "scrollbar-width")));
                let sb_thick: f64 = 15.0;
                if (std.mem.eql(u8, sb_w_prop, "none")) {
                    sb_thick = 0.0;
                } else if (std.mem.eql(u8, sb_w_prop, "thin")) {
                    sb_thick = 8.0;
                }
                if (sb_thick > 0.0) {
                    const sb_gutter = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, r_map, "scrollbar-gutter")));
                    const gutter_stable = std.mem.indexOf(u8, sb_gutter, "stable") != null;
                    const gutter_both = std.mem.indexOf(u8, sb_gutter, "both-edges") != null;
                    if (std.mem.eql(u8, oy, "scroll") || (gutter_stable && std.mem.eql(u8, oy, "auto"))) {
                        const deduct_x = if (gutter_both) sb_thick * 2.0 else sb_thick;
                        vw = @max(0.0, vw - deduct_x);
                    }
                    if (std.mem.eql(u8, ox, "scroll") || (gutter_stable && std.mem.eql(u8, ox, "auto"))) {
                        vh = @max(0.0, vh - sb_thick);
                    }
                }
            }
        }
    }

    const res_vp = UgViewport{
        vw: vw,
        vh: vh,
        vi: if (is_vertical_root) vh else vw,
        vb: if (is_vertical_root) vw else vh,
    };

    if (!ug_in_root_wm && !used_fallback_el && ep.ctx_ptr != 0) {
        let store_idx: usize = ug_vp_cache_cursor & 7;
        let found_slot = false;
        let si: usize = 0;
        while (si < 8) : (si += 1) {
            if (ug_vp_cache[si].ctx_ptr == ep.ctx_ptr && ug_vp_cache[si].doc_u64 == doc_u64) {
                store_idx = si;
                found_slot = true;
                break;
            }
        }
        if (!found_slot) {
            ug_vp_cache_cursor = (ug_vp_cache_cursor + 1) & 7;
        }
        ug_vp_cache[store_idx] = UgViewportCacheSlot{
            ctx_ptr: ep.ctx_ptr,
            doc_u64: doc_u64,
            dom_epoch: ep.dom_epoch,
            cssom_epoch: ep.cssom_epoch,
            glob_iw: ep.glob_iw,
            glob_ih: ep.glob_ih,
            vp: res_vp,
        };
    }

    return res_vp;
}

@c fn qjs_ug_url_resolver_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsNewString(ctx, "");
    const u_val = unsafe { argv[0] };
    const base_val = unsafe { func_data[0] };

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    let u_len: usize = 0;
    const u_ptr = JS_ToCStringLen2(ctx, &u_len, u_val, 0);
    if (u_ptr == null) return JS_DupValue(ctx, u_val);
    defer JS_FreeCString(ctx, u_ptr);
    const u_str = unsafe { u_ptr.?[0..u_len] };

    if (u_str.len == 0 ||
        u_str[0] == '#' ||
        ugStartsWithIgnoreCase(u_str, "data:") ||
        ugStartsWithIgnoreCase(u_str, "blob:") ||
        ugStartsWithIgnoreCase(u_str, "about:") ||
        ugStartsWithIgnoreCase(u_str, "javascript:") ||
        std.mem.indexOf(u8, u_str, "{{") != null) {
        return JS_DupValue(ctx, u_val);
    }

    let b_len: usize = 0;
    const b_ptr = JS_ToCStringLen2(ctx, &b_len, base_val, 0);
    if (b_ptr != null) {
        defer JS_FreeCString(ctx, b_ptr);
        const b_str = unsafe { b_ptr.?[0..b_len] };
        if (b_str.len > 0) {
            const global_obj = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global_obj);
            const url_ctor = ugGetPropStr(ctx, global_obj, "URL");
            defer JS_FreeValue(ctx, url_ctor);
            if (JS_IsFunction(ctx, url_ctor)) {
                let c_args: [2]JSValue = [u_val, base_val];
                const url_obj = JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&c_args[0]) });
                if (jsIsException(url_obj)) {
                    ugClearEx(ctx);
                } else {
                    defer JS_FreeValue(ctx, url_obj);
                    const href_val = ugGetPropStr(ctx, url_obj, "href");
                    if (href_val.tag == JS_TAG_STRING) return href_val;
                    JS_FreeValue(ctx, href_val);
                }
            }
        }
    }
    * = alloc;
    return JS_DupValue(ctx, u_val);
}

fn ugResolveComputedUrlString(uctx: UgCtx, raw_str: []const u8, element: JSValue): []const u8 {
    if (raw_str.len == 0) return raw_str;
    if (ugIndexOfIgnoreCase(raw_str, "url(") == null) return raw_str;

    let j_base = jsUndefined();
    if (ugIsValidObj(element)) {
        const od = ugGetPropStr(uctx.ctx, element, "ownerDocument");
        defer JS_FreeValue(uctx.ctx, od);
        if (ugIsValidObj(od)) {
            const b1 = ugGetPropStr(uctx.ctx, od, "baseURI");
            if (b1.tag == JS_TAG_STRING && ugJsToStr(uctx, b1).len > 0) {
                j_base = b1;
            } else {
                JS_FreeValue(uctx.ctx, b1);
                const b2 = ugGetPropStr(uctx.ctx, od, "URL");
                if (b2.tag == JS_TAG_STRING && ugJsToStr(uctx, b2).len > 0) {
                    j_base = b2;
                } else {
                    JS_FreeValue(uctx.ctx, b2);
                }
            }
        }
    }
    if (ugIsNullOrUndef(j_base)) {
        const doc = ugGetPropStr(uctx.ctx, uctx.global_obj, "document");
        defer JS_FreeValue(uctx.ctx, doc);
        if (ugIsValidObj(doc)) {
            const b1 = ugGetPropStr(uctx.ctx, doc, "baseURI");
            if (b1.tag == JS_TAG_STRING && ugJsToStr(uctx, b1).len > 0) {
                j_base = b1;
            } else {
                JS_FreeValue(uctx.ctx, b1);
                const b2 = ugGetPropStr(uctx.ctx, doc, "URL");
                if (b2.tag == JS_TAG_STRING && ugJsToStr(uctx, b2).len > 0) {
                    j_base = b2;
                } else {
                    JS_FreeValue(uctx.ctx, b2);
                }
            }
        }
    }
    if (ugIsNullOrUndef(j_base)) {
        const loc = ugGetPropStr(uctx.ctx, uctx.global_obj, "location");
        defer JS_FreeValue(uctx.ctx, loc);
        if (ugIsValidObj(loc)) {
            const b1 = ugGetPropStr(uctx.ctx, loc, "href");
            if (b1.tag == JS_TAG_STRING && ugJsToStr(uctx, b1).len > 0) {
                j_base = b1;
            } else {
                JS_FreeValue(uctx.ctx, b1);
            }
        }
    }
    if (ugIsNullOrUndef(j_base)) {
        const b1 = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurfWptBaseUrl");
        if (b1.tag == JS_TAG_STRING && ugJsToStr(uctx, b1).len > 0) {
            j_base = b1;
        } else {
            JS_FreeValue(uctx.ctx, b1);
            j_base = jsNewString(uctx.ctx, "");
        }
    }
    defer JS_FreeValue(uctx.ctx, j_base);

    const norm_fn = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_normalizeCssUrlCalls");
    defer JS_FreeValue(uctx.ctx, norm_fn);
    if (!JS_IsFunction(uctx.ctx, norm_fn)) return raw_str;

    let fdata: [1]JSValue = [j_base];
    const cb = JS_NewCFunctionData2(uctx.ctx, qjs_ug_url_resolver_cb, "urlResolve", 1, 0, 1, unsafe { @ptrCast(&fdata[0]) });
    defer JS_FreeValue(uctx.ctx, cb);

    const j_raw = jsNewString(uctx.ctx, raw_str);
    defer JS_FreeValue(uctx.ctx, j_raw);
    let args: [2]JSValue = [j_raw, cb];
    const res = JS_Call(uctx.ctx, norm_fn, uctx.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        ugClearEx(uctx.ctx);
        return raw_str;
    }
    defer JS_FreeValue(uctx.ctx, res);
    if (ugIsNullOrUndef(res)) return raw_str;
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(uctx.ctx, &s_len, res, 0);
    if (s_ptr == null) return raw_str;
    defer JS_FreeCString(uctx.ctx, s_ptr);
    const s_slice = unsafe { s_ptr.?[0..s_len] };
    const owned = ugDupe(uctx.alloc, s_slice) catch return raw_str;
    return owned;
}

// =========================================================================
// 4. CSS Number & Unit Parsing + Math Level 4 / Recursive Descent
// =========================================================================

const UgNumUnit = struct {
    num: f64,
    unit: []const u8,
    end_pos: usize,
};

fn ugParseNumberPrefix(s: []const u8, start: usize): UgNumUnit? {
    let i = start;
    if (i >= s.len) return null;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digits = false;
    while (i < s.len && ugIsDigit(s[i])) : (i += 1) {
        has_digits = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && ugIsDigit(s[i])) : (i += 1) {
            has_digits = true;
        }
    }
    if (!has_digits) return null;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        let j = i + 1;
        if (j < s.len && (s[j] == '+' || s[j] == '-')) j += 1;
        if (j < s.len && ugIsDigit(s[j])) {
            i = j;
            while (i < s.len && ugIsDigit(s[i])) : (i += 1) {}
        }
    }
    const num_str = s[start..i];
    const num = std.fmt.parseFloat(f64, num_str) catch return null;
    if (s[start..i].len == 0) return null;

    let u_end = i;
    if (i < s.len && s[i] == '%') {
        u_end = i + 1;
    } else {
        while (u_end < s.len && ugIsAlpha(s[u_end])) : (u_end += 1) {}
    }
    return UgNumUnit{
        num: num,
        unit: s[i..u_end],
        end_pos: u_end,
    };
}

fn ugIsKnownLengthUnit(u: []const u8): bool {
    if (u.len == 0) return false;
    if (std.mem.eql(u8, u, "%")) return true;
    const ul = u;
    return ugEqlIgnoreCase(ul, "px") || ugEqlIgnoreCase(ul, "em") || ugEqlIgnoreCase(ul, "rem") ||
        ugEqlIgnoreCase(ul, "pt") || ugEqlIgnoreCase(ul, "pc") || ugEqlIgnoreCase(ul, "in") ||
        ugEqlIgnoreCase(ul, "cm") || ugEqlIgnoreCase(ul, "mm") || ugEqlIgnoreCase(ul, "q") ||
        ugEqlIgnoreCase(ul, "vw") || ugEqlIgnoreCase(ul, "vh") || ugEqlIgnoreCase(ul, "vi") ||
        ugEqlIgnoreCase(ul, "vb") || ugEqlIgnoreCase(ul, "vmin") || ugEqlIgnoreCase(ul, "vmax") ||
        ugEqlIgnoreCase(ul, "svw") || ugEqlIgnoreCase(ul, "svh") || ugEqlIgnoreCase(ul, "svi") ||
        ugEqlIgnoreCase(ul, "svb") || ugEqlIgnoreCase(ul, "svmin") || ugEqlIgnoreCase(ul, "svmax") ||
        ugEqlIgnoreCase(ul, "lvw") || ugEqlIgnoreCase(ul, "lvh") || ugEqlIgnoreCase(ul, "lvi") ||
        ugEqlIgnoreCase(ul, "lvb") || ugEqlIgnoreCase(ul, "lvmin") || ugEqlIgnoreCase(ul, "lvmax") ||
        ugEqlIgnoreCase(ul, "dvw") || ugEqlIgnoreCase(ul, "dvh") || ugEqlIgnoreCase(ul, "dvi") ||
        ugEqlIgnoreCase(ul, "dvb") || ugEqlIgnoreCase(ul, "dvmin") || ugEqlIgnoreCase(ul, "dvmax") ||
        ugEqlIgnoreCase(ul, "ex") || ugEqlIgnoreCase(ul, "rex") || ugEqlIgnoreCase(ul, "cap") ||
        ugEqlIgnoreCase(ul, "rcap") || ugEqlIgnoreCase(ul, "ch") || ugEqlIgnoreCase(ul, "rch") ||
        ugEqlIgnoreCase(ul, "ic") || ugEqlIgnoreCase(ul, "ric") || ugEqlIgnoreCase(ul, "lh") ||
        ugEqlIgnoreCase(ul, "rlh") || ugEqlIgnoreCase(ul, "cqw") || ugEqlIgnoreCase(ul, "cqi") ||
        ugEqlIgnoreCase(ul, "cqh") || ugEqlIgnoreCase(ul, "cqb") || ugEqlIgnoreCase(ul, "cqmin") ||
        ugEqlIgnoreCase(ul, "cqmax");
}

fn ugHasRootAnim(uctx: UgCtx, root_el: JSValue, r_map: JSValue): bool {
    if (!ugIsValidObj(root_el) || !ugIsValidObj(r_map)) return false;
    if (ugMapHas(uctx.ctx, r_map, "animation") ||
        ugMapHas(uctx.ctx, r_map, "animation-name") ||
        ugMapHas(uctx.ctx, r_map, "transition") ||
        ugMapHas(uctx.ctx, r_map, "transition-property"))
    {
        return true;
    }
    const has_fn = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_hasCssAnimState");
    defer JS_FreeValue(uctx.ctx, has_fn);
    if (JS_IsFunction(uctx.ctx, has_fn)) {
        const j_empty = jsNewString(uctx.ctx, "");
        defer JS_FreeValue(uctx.ctx, j_empty);
        let h_args: [2]JSValue = [root_el, j_empty];
        const h_res = JS_Call(uctx.ctx, has_fn, uctx.global_obj, 2, unsafe { @ptrCast(&h_args[0]) });
        if (jsIsException(h_res)) {
            ugClearEx(uctx.ctx);
        } else {
            defer JS_FreeValue(uctx.ctx, h_res);
            return JS_ToBool(uctx.ctx, h_res) > 0;
        }
    }
    return false;
}

fn ugSyncRootAnimMapCore(uctx: UgCtx, root_el: JSValue, r_map: JSValue) {
    if (!ugIsValidObj(root_el) || !ugIsValidObj(r_map)) return;
    const sync_fn = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_syncCssTransitionsAndAnimations");
    defer JS_FreeValue(uctx.ctx, sync_fn);
    if (!JS_IsFunction(uctx.ctx, sync_fn)) return;

    const sn = ugGetStyleNodesForElement(uctx, root_el);
    defer JS_FreeValue(uctx.ctx, sn);
    const j_empty = jsNewString(uctx.ctx, "");
    defer JS_FreeValue(uctx.ctx, j_empty);
    let s_args: [5]JSValue = [root_el, r_map, sn, j_empty, r_map];
    const s_res = JS_Call(uctx.ctx, sync_fn, uctx.global_obj, 5, unsafe { @ptrCast(&s_args[0]) });
    if (jsIsException(s_res)) {
        ugClearEx(uctx.ctx);
    } else {
        JS_FreeValue(uctx.ctx, s_res);
    }
}

fn ugCollectRootMapForRead(uctx: UgCtx, root_el: JSValue): JSValue {
    const ro_map = ugCollectRawComputedMapReadonly(uctx, root_el, "");
    if (!ugHasRootAnim(uctx, root_el, ro_map)) return ro_map;
    JS_FreeValue(uctx.ctx, ro_map);
    const w_map = ugCollectRawComputedMap(uctx, root_el, "");
    ugSyncRootAnimMapCore(uctx, root_el, w_map);
    return w_map;
}

fn ugNormalLineHeightPx(fs: f64): f64 {
    return @round(fs * (17.0 / 16.0)) + @round(fs * (5.0 / 16.0));
}

fn ugGetRootFontSize(uctx: UgCtx): f64 {
    let r_fs: f64 = 16.0;
    if (!ug_in_root_fs) {
        const doc = ugGetPropStr(uctx.ctx, uctx.global_obj, "document");
        defer JS_FreeValue(uctx.ctx, doc);
        if (ugIsValidObj(doc)) {
            const doc_el = ugGetPropStr(uctx.ctx, doc, "documentElement");
            defer JS_FreeValue(uctx.ctx, doc_el);
            if (ugIsValidObj(doc_el) && ugGetIntProp(uctx.ctx, doc_el, "nodeType", 0) == 1) {
                ug_in_root_fs = true;
                defer ug_in_root_fs = false;
                const r_map = ugCollectRootMapForRead(uctx, doc_el);
                defer JS_FreeValue(uctx.ctx, r_map);
                let r_raw = ugMapGetStr(uctx, r_map, "font-size");
                r_raw = ugTrim(r_raw);
                if (r_raw.len == 0) r_raw = "16px";
                if (r_val := ugEvalCssLengthExpr(uctx, r_raw, 16.0, 16.0, ugNormalLineHeightPx(16.0))) {
                    if (r_val > 0.0) r_fs = r_val;
                }
            }
        }
    }
    return r_fs;
}

fn ugContainsLhOrRlhUnit(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (ugIsDigit(s[i]) || s[i] == '.') {
            while (i < s.len && (ugIsDigit(s[i]) || s[i] == '.')) : (i += 1) {}
            if (i < s.len && ugIsAlpha(s[i])) {
                const us = i;
                while (i < s.len && ugIsAlpha(s[i])) : (i += 1) {}
                const u = s[us..i];
                if (ugEqlIgnoreCase(u, "lh") || ugEqlIgnoreCase(u, "rlh")) return true;
            }
        }
    }
    return false;
}

fn ugHasNonAsciiWs(s: []const u8): bool {
    for (c of s) {
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0c && c != 0x0b) {
            return true;
        }
    }
    return false;
}

fn ugGetRootLineHeightPx(uctx: UgCtx): f64 {
    if (ug_in_root_lh || ug_in_root_fs) return ugNormalLineHeightPx(16.0);
    const r_fs = ugGetRootFontSize(uctx);
    let r_lh = ugNormalLineHeightPx(r_fs);
    const doc = ugGetPropStr(uctx.ctx, uctx.global_obj, "document");
    defer JS_FreeValue(uctx.ctx, doc);
    if (ugIsValidObj(doc)) {
        const doc_el = ugGetPropStr(uctx.ctx, doc, "documentElement");
        defer JS_FreeValue(uctx.ctx, doc_el);
        if (ugIsValidObj(doc_el) && ugGetIntProp(uctx.ctx, doc_el, "nodeType", 0) == 1) {
            ug_in_root_lh = true;
            defer ug_in_root_lh = false;
            r_lh = ugNormalLineHeightPxForEl(uctx, doc_el, r_fs);
            const r_map = ugCollectRootMapForRead(uctx, doc_el);
            defer JS_FreeValue(uctx.ctx, r_map);
            let r_lh_raw = ugMapGetStr(uctx, r_map, "line-height");
            r_lh_raw = ugToLowerAlloc(uctx.alloc, ugTrim(r_lh_raw));
            if (r_lh_raw.len > 0 && !std.mem.eql(u8, r_lh_raw, "normal")) {
                if (nu := ugParseNumberPrefix(r_lh_raw, 0)) {
                    if (nu.end_pos == r_lh_raw.len && nu.unit.len == 0) {
                        if (!std.math.isNan(nu.num) && !std.math.isInf(nu.num) && nu.num >= 0.0) {
                            return nu.num * r_fs;
                        }
                    }
                }
                const uses_lh = ugContainsLhOrRlhUnit(r_lh_raw);
                const eval_fs = if (uses_lh) 16.0 else r_fs;
                const eval_lh = if (uses_lh) ugNormalLineHeightPx(16.0) else ugNormalLineHeightPx(r_fs);
                if (v := ugEvalCssLengthExpr(uctx, r_lh_raw, r_fs, eval_fs, eval_lh)) {
                    if (!std.math.isNan(v) && !std.math.isInf(v) && v >= 0.0) {
                        r_lh = v;
                    }
                }
            }
        }
    }
    return r_lh;
}

fn ugHasWordAhem(s: []const u8): bool {
    let i: usize = 0;
    while (i + 4 <= s.len) : (i += 1) {
        if (ugEqlIgnoreCase(s[i .. i + 4], "ahem")) {
            const left_ok = i == 0 || (!ugIsAlpha(s[i - 1]) && !ugIsDigit(s[i - 1]) && s[i - 1] != '_');
            const right_ok = (i + 4 == s.len) || (!ugIsAlpha(s[i + 4]) && !ugIsDigit(s[i + 4]) && s[i + 4] != '_');
            if (left_ok && right_ok) return true;
        }
    }
    return false;
}

fn ugStripFontShorthandPrefix(s_raw: []const u8): []const u8 {
    const s = ugTrim(s_raw);
    let i: usize = 0;
    let found_px = false;
    while (i < s.len) : (i += 1) {
        if (i + 2 <= s.len && ugEqlIgnoreCase(s[i .. i + 2], "px")) {
            i += 2;
            found_px = true;
            break;
        }
    }
    if (!found_px) return s;
    if (i < s.len && s[i] == '/') {
        i += 1;
        while (i < s.len && s[i] != ' ' && s[i] != '\t') : (i += 1) {}
    }
    return ugTrim(s[i..]);
}

fn ugActiveElHasLoadedAhem(uctx: UgCtx, active_el: JSValue): bool {
    if (!ugIsValidObj(active_el)) return false;
    const tbl = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_loaded_ahem_families");
    defer JS_FreeValue(uctx.ctx, tbl);
    if (!ugIsValidObj(tbl)) return false;

    const st = ugGetPropStr(uctx.ctx, active_el, "style");
    defer JS_FreeValue(uctx.ctx, st);
    let ff = ugGetStrProp(uctx, st, "fontFamily");
    if (ff.len == 0) ff = ugGetComputedPropNative(uctx, active_el, "font-family");
    if (ff.len == 0) {
        const fsh = ugGetComputedPropNative(uctx, active_el, "font");
        if (fsh.len > 0) ff = ugStripFontShorthandPrefix(fsh);
    }
    let pmap = jsNull();
    defer JS_FreeValue(uctx.ctx, pmap);
    if (ff.len == 0) {
        pmap = ugCollectRawComputedMapReadonly(uctx, active_el, "");
        ff = ugMapGetStr(uctx, pmap, "font-family");
        if (ff.len == 0) {
            const fsh2 = ugMapGetStr(uctx, pmap, "font");
            if (fsh2.len > 0) ff = ugStripFontShorthandPrefix(fsh2);
        }
    }
    if (ff.len == 0) return false;

    let start: usize = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i <= ff.len) : (i += 1) {
        let is_sep = (i == ff.len);
        if (!is_sep) {
            const c = ff[i];
            if (in_q != 0) {
                if (c == '\\' && i + 1 < ff.len) { i += 1; } else if (c == in_q) { in_q = 0; }
                continue;
            }
            if (c == '"' || c == '\'') { in_q = c; continue; }
            if (c == ',') is_sep = true;
        }
        if (!is_sep) continue;
        let fam = ugTrim(ff[start..i]);
        start = i + 1;
        if (fam.len >= 2 && ((fam[0] == '"' && fam[fam.len - 1] == '"') || (fam[0] == '\'' && fam[fam.len - 1] == '\''))) {
            fam = ugTrim(fam[1 .. fam.len - 1]);
        }
        if (fam.len == 0) continue;
        const low = ugToLowerAlloc(uctx.alloc, fam);
        let z_ob = OwnedBytes.init(uctx.alloc);
        defer z_ob.deinit();
        z_ob.appendSlice(low) catch continue;
        z_ob.appendByte(0) catch continue;
        const v = unsafe { JS_GetPropertyStr(uctx.ctx, tbl, @ptrCast(z_ob.items.ptr)) };
        const is_hit = JS_ToBool(uctx.ctx, v) != 0;
        JS_FreeValue(uctx.ctx, v);
        if (is_hit) return true;
    }
    return false;
}

fn ugNormalLineHeightPxForEl(uctx: UgCtx, active_el: JSValue, fs: f64): f64 {
    if (!ugIsValidObj(active_el)) return ugNormalLineHeightPx(fs);
    const tbl = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_loaded_webfont_metrics");
    defer JS_FreeValue(uctx.ctx, tbl);
    if (!ugIsValidObj(tbl)) return ugNormalLineHeightPx(fs);

    const st = ugGetPropStr(uctx.ctx, active_el, "style");
    defer JS_FreeValue(uctx.ctx, st);
    let ff = ugGetStrProp(uctx, st, "fontFamily");
    if (ff.len == 0) ff = ugGetComputedPropNative(uctx, active_el, "font-family");
    if (ff.len == 0) {
        const fsh = ugGetComputedPropNative(uctx, active_el, "font");
        if (fsh.len > 0) ff = ugStripFontShorthandPrefix(fsh);
    }
    let pmap = jsNull();
    defer JS_FreeValue(uctx.ctx, pmap);
    if (ff.len == 0) {
        pmap = ugCollectRawComputedMapReadonly(uctx, active_el, "");
        ff = ugMapGetStr(uctx, pmap, "font-family");
        if (ff.len == 0) {
            const fsh2 = ugMapGetStr(uctx, pmap, "font");
            if (fsh2.len > 0) ff = ugStripFontShorthandPrefix(fsh2);
        }
    }
    if (ff.len == 0) return ugNormalLineHeightPx(fs);

    let start: usize = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i <= ff.len) : (i += 1) {
        let is_sep = (i == ff.len);
        if (!is_sep) {
            const c = ff[i];
            if (in_q != 0) {
                if (c == '\\' && i + 1 < ff.len) { i += 1; } else if (c == in_q) { in_q = 0; }
                continue;
            }
            if (c == '"' || c == '\'') { in_q = c; continue; }
            if (c == ',') is_sep = true;
        }
        if (!is_sep) continue;
        let fam = ugTrim(ff[start..i]);
        start = i + 1;
        if (fam.len >= 2 && ((fam[0] == '"' && fam[fam.len - 1] == '"') || (fam[0] == '\'' && fam[fam.len - 1] == '\''))) {
            fam = ugTrim(fam[1 .. fam.len - 1]);
        }
        if (fam.len == 0) continue;
        const low = ugToLowerAlloc(uctx.alloc, fam);
        let z_ob = OwnedBytes.init(uctx.alloc);
        defer z_ob.deinit();
        z_ob.appendSlice(low) catch continue;
        z_ob.appendByte(0) catch continue;
        const entry = unsafe { JS_GetPropertyStr(uctx.ctx, tbl, @ptrCast(z_ob.items.ptr)) };
        let hit_ratio: f64? = null;
        if (ugIsValidObj(entry)) {
            hit_ratio = ugGetF64Prop(uctx.ctx, entry, "normalLineHeightRatio");
        }
        JS_FreeValue(uctx.ctx, entry);
        if (r := hit_ratio) {
            if (!std.math.isNan(r) && !std.math.isInf(r) && r > 0.0) {
                return fs * r;
            }
        }
    }
    return ugNormalLineHeightPx(fs);
}

fn ugResolveCqAxis(uctx: UgCtx, active_el: JSValue, need_block: bool, vp: UgViewport): f64 {
    let cur = if (ugIsValidObj(active_el)) ugGetPropStr(uctx.ctx, active_el, "parentElement") else jsNull();
    while (ugIsValidObj(cur)) {
        const ct_low = ugGetSinglePropFast(uctx, cur, "container-type");
        const is_match = if (need_block)
            std.mem.eql(u8, ct_low, "size")
        else
            (std.mem.indexOf(u8, ct_low, "inline-size") != null || std.mem.eql(u8, ct_low, "size"));
        if (is_match) {
            const p_map = ugCollectRawComputedMapReadonly(uctx, cur, "");
            const prop_s: []const u8 = if (need_block) "height" else "width";
            let raw = ugTrim(ugMapGetStr(uctx, p_map, prop_s));
            JS_FreeValue(uctx.ctx, p_map);
            if (raw.len == 0) raw = ugTrim(ugGetComputedPropNative(uctx, cur, prop_s));
            if (nu := ugParseNumberPrefix(raw, 0)) {
                if (nu.end_pos == raw.len && ugEqlIgnoreCase(nu.unit, "px")) {
                    JS_FreeValue(uctx.ctx, cur);
                    return nu.num;
                }
            }
            if (!need_block) {
                const uw = ugComputeElementUsedWidthPx(uctx, cur, 0, jsNull());
                if (!std.math.isNan(uw) && !std.math.isInf(uw) && uw >= 0.0) {
                    JS_FreeValue(uctx.ctx, cur);
                    return uw;
                }
            } else {
                const uh = ugComputeElementUsedHeightPx(uctx, cur, 0, false);
                if (!std.math.isNan(uh) && !std.math.isInf(uh) && uh >= 0.0) {
                    JS_FreeValue(uctx.ctx, cur);
                    return uh;
                }
            }
        }
        const nxt = ugGetPropStr(uctx.ctx, cur, "parentElement");
        JS_FreeValue(uctx.ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(uctx.ctx, cur);
    return if (need_block) vp.vh else vp.vw;
}

fn ugResolveUnitPx(uctx: UgCtx, num: f64, unit_raw: []const u8, ref_px_opt: f64?, font_size_px: f64, lh_px_opt: f64?): f64? {
    const unit = ugToLowerAlloc(uctx.alloc, unit_raw);
    const fs = if (!std.math.isNan(font_size_px) && font_size_px != 0.0) font_size_px else 16.0;
    if (unit.len == 0 || std.mem.eql(u8, unit, "px")) return num;
    if (std.mem.eql(u8, unit, "%")) {
        if (rp := ref_px_opt) return (num / 100.0) * rp;
        return null;
    }
    if (std.mem.eql(u8, unit, "em")) return num * fs;
    if (std.mem.eql(u8, unit, "rem")) return num * ugGetRootFontSize(uctx);
    if (std.mem.eql(u8, unit, "pt")) return num * (96.0 / 72.0);
    if (std.mem.eql(u8, unit, "pc")) return num * 16.0;
    if (std.mem.eql(u8, unit, "in")) return num * 96.0;
    if (std.mem.eql(u8, unit, "cm")) return num * (96.0 / 2.54);
    if (std.mem.eql(u8, unit, "mm")) return num * (96.0 / 25.4);
    if (std.mem.eql(u8, unit, "q")) return num * (96.0 / 101.6);

    const active_el = ugGetActiveComputedEl(uctx);
    defer JS_FreeValue(uctx.ctx, active_el);
    const vp = ugGetViewportMetrics(uctx, active_el);

    if (std.mem.eql(u8, unit, "vw") || std.mem.eql(u8, unit, "svw") || std.mem.eql(u8, unit, "lvw") || std.mem.eql(u8, unit, "dvw")) return @trunc(((num / 100.0) * vp.vw) * 64.0) / 64.0;
    if (std.mem.eql(u8, unit, "vh") || std.mem.eql(u8, unit, "svh") || std.mem.eql(u8, unit, "lvh") || std.mem.eql(u8, unit, "dvh")) return @trunc(((num / 100.0) * vp.vh) * 64.0) / 64.0;
    if (std.mem.eql(u8, unit, "vi") || std.mem.eql(u8, unit, "svi") || std.mem.eql(u8, unit, "lvi") || std.mem.eql(u8, unit, "dvi")) return @trunc(((num / 100.0) * vp.vi) * 64.0) / 64.0;
    if (std.mem.eql(u8, unit, "vb") || std.mem.eql(u8, unit, "svb") || std.mem.eql(u8, unit, "lvb") || std.mem.eql(u8, unit, "dvb")) return @trunc(((num / 100.0) * vp.vb) * 64.0) / 64.0;
    if (std.mem.eql(u8, unit, "vmin") || std.mem.eql(u8, unit, "svmin") || std.mem.eql(u8, unit, "lvmin") || std.mem.eql(u8, unit, "dvmin")) return @trunc(((num / 100.0) * @min(vp.vw, vp.vh)) * 64.0) / 64.0;
    if (std.mem.eql(u8, unit, "vmax") || std.mem.eql(u8, unit, "svmax") || std.mem.eql(u8, unit, "lvmax") || std.mem.eql(u8, unit, "dvmax")) return @trunc(((num / 100.0) * @max(vp.vw, vp.vh)) * 64.0) / 64.0;

    if (std.mem.eql(u8, unit, "ex")) {
        let ex_factor: f64 = 0.5;
        if (ugIsValidObj(active_el)) {
            const st = ugGetPropStr(uctx.ctx, active_el, "style");
            defer JS_FreeValue(uctx.ctx, st);
            let ff = ugGetStrProp(uctx, st, "fontFamily");
            if (ff.len == 0) ff = ugGetComputedPropNative(uctx, active_el, "font-family");
            if (ugHasWordAhem(ff)) ex_factor = 0.8;
        }
        return num * fs * ex_factor;
    }
    if (std.mem.eql(u8, unit, "rex")) return num * ugGetRootFontSize(uctx) * 0.5;
    if (std.mem.eql(u8, unit, "cap")) return num * fs * 0.7;
    if (std.mem.eql(u8, unit, "rcap")) return num * ugGetRootFontSize(uctx) * 0.7;
    if (std.mem.eql(u8, unit, "ic")) return num * fs;
    if (std.mem.eql(u8, unit, "ric")) return num * ugGetRootFontSize(uctx);

    if (std.mem.eql(u8, unit, "cqw") || std.mem.eql(u8, unit, "cqi")) return (num / 100.0) * ugResolveCqAxis(uctx, active_el, false, vp);
    if (std.mem.eql(u8, unit, "cqh") || std.mem.eql(u8, unit, "cqb")) return (num / 100.0) * ugResolveCqAxis(uctx, active_el, true, vp);
    if (std.mem.eql(u8, unit, "cqmin") || std.mem.eql(u8, unit, "cqmax")) {
        const cw_axis = ugResolveCqAxis(uctx, active_el, false, vp);
        const ch_axis = ugResolveCqAxis(uctx, active_el, true, vp);
        return (num / 100.0) * (if (std.mem.eql(u8, unit, "cqmin")) @min(cw_axis, ch_axis) else @max(cw_axis, ch_axis));
    }

    if (std.mem.eql(u8, unit, "ch")) {
        let cw = fs * 0.5;
        if (ugActiveElHasLoadedAhem(uctx, active_el)) {
            cw = fs;
        } else if (gw := ugGetF64Prop(uctx.ctx, uctx.global_obj, "__capsurf_tty_cell_w")) {
            if (gw > 0.0) cw = gw;
        }
        return num * cw;
    }
    if (std.mem.eql(u8, unit, "rch")) {
        let cw = ugGetRootFontSize(uctx) * 0.5;
        if (gw := ugGetF64Prop(uctx.ctx, uctx.global_obj, "__capsurf_tty_cell_w")) {
            if (gw > 0.0) cw = gw;
        }
        return num * cw;
    }
    if (std.mem.eql(u8, unit, "lh")) {
        let ch = ugNormalLineHeightPxForEl(uctx, active_el, fs);
        if (lh := lh_px_opt) {
            if (lh > 0.0) ch = lh;
        } else if (gh := ugGetF64Prop(uctx.ctx, uctx.global_obj, "__capsurf_tty_cell_h")) {
            if (gh > 0.0) ch = gh;
        }
        return num * ch;
    }
    if (std.mem.eql(u8, unit, "rlh")) return num * ugGetRootLineHeightPx(uctx);
    return null;
}

fn ugHasMathLevel4Keyword(s: []const u8): bool {
    const kws: [18][]const u8 = [
        "round", "mod", "rem", "sin", "cos", "tan", "asin", "acos", "atan",
        "atan2", "pow", "sqrt", "hypot", "log", "exp", "pi", "infinity", "nan",
    ];
    let i: usize = 0;
    while (i < s.len) {
        if (ugIsAlpha(s[i])) {
            let j = i + 1;
            while (j < s.len && ugIsIdentChar(s[j])) : (j += 1) {}
            const word = s[i..j];
            if (ugEqlIgnoreCase(word, "e")) {
                const left_ok = i == 0 || !ugIsDigit(s[i - 1]);
                if (left_ok) return true;
            }
            for (kw of kws) {
                if (ugEqlIgnoreCase(word, kw)) return true;
            }
            i = j;
        } else {
            i += 1;
        }
    }
    return false;
}

const UgExprParser = struct {
    uctx: UgCtx,
    s: []const u8,
    pos: usize,
    ref_px_opt: f64?,
    font_size_px: f64,
    lh_px_opt: f64?,
    allow_typed_units: bool,
};

fn ugSkipWs(p: *UgExprParser) {
    while (p.pos < p.s.len && ugIsWs(p.s[p.pos])) : (p.pos += 1) {}
}

fn ugParseAddSub(p: *UgExprParser): f64? {
    let left_opt = ugParseMulDiv(p);
    if (left_opt == null) return null;
    let left = left_opt.?;
    while (true) {
        ugSkipWs(p);
        if (p.pos < p.s.len && (p.s[p.pos] == '+' || p.s[p.pos] == '-')) {
            const op = p.s[p.pos];
            p.pos += 1;
            const right_opt = ugParseMulDiv(p);
            if (right_opt == null) return null;
            const right = right_opt.?;
            left = if (op == '+') (left + right) else (left - right);
        } else {
            break;
        }
    }
    return left;
}

fn ugParseMulDiv(p: *UgExprParser): f64? {
    let left_opt = ugParsePrimary(p);
    if (left_opt == null) return null;
    let left = left_opt.?;
    while (true) {
        ugSkipWs(p);
        if (p.pos < p.s.len && (p.s[p.pos] == '*' || p.s[p.pos] == '/')) {
            const op = p.s[p.pos];
            p.pos += 1;
            const right_opt = ugParsePrimary(p);
            if (right_opt == null) return null;
            const right = right_opt.?;
            left = if (op == '*') (left * right) else (left / right);
        } else {
            break;
        }
    }
    return left;
}

fn ugParsePrimary(p: *UgExprParser): f64? {
    ugSkipWs(p);
    if (p.pos >= p.s.len) return null;

    if (p.s[p.pos] == '+' || p.s[p.pos] == '-') {
        const nxt_is_num = (p.pos + 1 < p.s.len) && (ugIsDigit(p.s[p.pos + 1]) || p.s[p.pos + 1] == '.');
        if (!nxt_is_num) {
            const sign: f64 = if (p.s[p.pos] == '-') -1.0 else 1.0;
            p.pos += 1;
            const v_opt = ugParsePrimary(p);
            if (v_opt == null) return null;
            return sign * v_opt.?;
        }
    }

    if (p.s[p.pos] == '(') {
        p.pos += 1;
        const v_opt = ugParseAddSub(p);
        ugSkipWs(p);
        if (p.pos < p.s.len && p.s[p.pos] == ')') p.pos += 1;
        return v_opt;
    }

    if (ugIsAlpha(p.s[p.pos])) {
        const id_start = p.pos;
        let id_end = p.pos;
        while (id_end < p.s.len && (ugIsAlpha(p.s[id_end]) || ugIsDigit(p.s[id_end]))) : (id_end += 1) {}
        const fn_name = ugToLowerAlloc(p.uctx.alloc, p.s[id_start..id_end]);
        let after_ws = id_end;
        while (after_ws < p.s.len && ugIsWs(p.s[after_ws])) : (after_ws += 1) {}
        if (after_ws < p.s.len && p.s[after_ws] == '(') {
            p.pos = after_ws + 1;
            let round_strat: u8 = 0; // 0=nearest, 1=up, 2=down, 3=to-zero
            let progress_no_clamp = false;
            if (std.mem.eql(u8, fn_name, "progress")) {
                ugSkipWs(p);
                if (p.pos + 8 < p.s.len && std.ascii.eqlIgnoreCase(p.s[p.pos .. p.pos + 8], "no-clamp") && ugIsWs(p.s[p.pos + 8])) {
                    progress_no_clamp = true;
                    p.pos += 8;
                    ugSkipWs(p);
                }
            }
            if (std.mem.eql(u8, fn_name, "round")) {
                ugSkipWs(p);
                if (p.pos < p.s.len && ugIsAlpha(p.s[p.pos])) {
                    const kw_start = p.pos;
                    let kw_end = p.pos;
                    while (kw_end < p.s.len && (ugIsAlpha(p.s[kw_end]) || p.s[kw_end] == '-')) : (kw_end += 1) {}
                    let after_kw = kw_end;
                    while (after_kw < p.s.len && ugIsWs(p.s[after_kw])) : (after_kw += 1) {}
                    if (after_kw < p.s.len && p.s[after_kw] == ',') {
                        const kw = ugToLowerAlloc(p.uctx.alloc, p.s[kw_start..kw_end]);
                        if (std.mem.eql(u8, kw, "nearest")) { round_strat = 0; p.pos = after_kw + 1; }
                        else if (std.mem.eql(u8, kw, "up")) { round_strat = 1; p.pos = after_kw + 1; }
                        else if (std.mem.eql(u8, kw, "down")) { round_strat = 2; p.pos = after_kw + 1; }
                        else if (std.mem.eql(u8, kw, "to-zero")) { round_strat = 3; p.pos = after_kw + 1; }
                    }
                }
            }
            let args = ManagedVec<f64>.init(p.uctx.alloc);
            defer args.deinit();
            while (p.pos < p.s.len) {
                ugSkipWs(p);
                let pushed_none = false;
                if (std.mem.eql(u8, fn_name, "clamp") && (args.items.len == 0 || args.items.len == 2)) {
                    if (p.pos + 4 <= p.s.len && std.ascii.eqlIgnoreCase(p.s[p.pos .. p.pos + 4], "none")) {
                        let nw = p.pos + 4;
                        while (nw < p.s.len && ugIsWs(p.s[nw])) : (nw += 1) {}
                        if (nw < p.s.len && ((args.items.len == 0 && p.s[nw] == ',') || (args.items.len == 2 && p.s[nw] == ')'))) {
                            const bound_v = if (args.items.len == 0) -std.math.inf(f64) else std.math.inf(f64);
                            args.push(bound_v) catch return null;
                            p.pos = nw;
                            pushed_none = true;
                        }
                    }
                }
                if (!pushed_none) {
                    const v_opt = ugParseAddSub(p);
                    if (v_opt == null) return null;
                    args.push(v_opt.?) catch return null;
                }
                ugSkipWs(p);
                if (p.pos < p.s.len && p.s[p.pos] == ',') {
                    p.pos += 1;
                    continue;
                }
                if (p.pos < p.s.len && p.s[p.pos] == ')') {
                    p.pos += 1;
                    break;
                }
                return null;
            }
            const a = args.items;
            if (std.mem.eql(u8, fn_name, "calc")) return if (a.len == 1) a[0] else null;
            if (std.mem.eql(u8, fn_name, "sign")) {
                if (a.len != 1) return null;
                if (std.math.isNan(a[0])) return std.math.nan(f64);
                if (a[0] > 0.0) return 1.0;
                if (a[0] < 0.0) return -1.0;
                return a[0];
            }
            if (std.mem.eql(u8, fn_name, "abs")) return if (a.len == 1) @abs(a[0]) else null;
            if (std.mem.eql(u8, fn_name, "min")) {
                if (a.len == 0) return null;
                let m = a[0];
                for (v of a[1..]) {
                    if (std.math.isNan(v)) return std.math.nan(f64);
                    if (v < m) m = v;
                }
                return m;
            }
            if (std.mem.eql(u8, fn_name, "max")) {
                if (a.len == 0) return null;
                let m = a[0];
                for (v of a[1..]) {
                    if (std.math.isNan(v)) return std.math.nan(f64);
                    if (v > m) m = v;
                }
                return m;
            }
            if (std.mem.eql(u8, fn_name, "clamp")) {
                if (a.len != 3) return null;
                if (std.math.isNan(a[0]) || std.math.isNan(a[1]) || std.math.isNan(a[2])) return std.math.nan(f64);
                const mn = if (a[1] < a[2]) a[1] else a[2];
                return if (a[0] > mn) a[0] else mn;
            }
            if (std.mem.eql(u8, fn_name, "progress")) {
                if (a.len != 3) return null;
                if (std.math.isNan(a[0]) || std.math.isNan(a[1]) || std.math.isNan(a[2])) return std.math.nan(f64);
                if (a[2] == a[1]) {
                    if (!progress_no_clamp) return 0.0;
                    if (a[0] > a[1]) return std.math.inf(f64);
                    if (a[0] < a[1]) return -std.math.inf(f64);
                    return 0.0;
                }
                let r = (a[0] - a[1]) / (a[2] - a[1]);
                if (!progress_no_clamp) {
                    if (r < 0.0) r = 0.0;
                    if (r > 1.0) r = 1.0;
                }
                return r;
            }
            if (std.mem.eql(u8, fn_name, "pow")) return if (a.len == 2) std.math.pow(f64, a[0], a[1]) else null;
            if (std.mem.eql(u8, fn_name, "sqrt")) return if (a.len == 1) std.math.sqrt(a[0]) else null;
            if (std.mem.eql(u8, fn_name, "hypot")) {
                if (a.len == 0) return null;
                let sum: f64 = 0.0;
                for (v of a) sum += v * v;
                return std.math.sqrt(sum);
            }
            if (std.mem.eql(u8, fn_name, "exp")) return if (a.len == 1) std.math.exp(a[0]) else null;
            if (std.mem.eql(u8, fn_name, "log")) {
                if (a.len == 1) return std.math.log(f64, std.math.e, a[0]);
                if (a.len == 2) return std.math.log(f64, std.math.e, a[0]) / std.math.log(f64, std.math.e, a[1]);
                return null;
            }
            if (std.mem.eql(u8, fn_name, "sin")) return if (a.len == 1) std.math.sin(a[0]) else null;
            if (std.mem.eql(u8, fn_name, "cos")) return if (a.len == 1) std.math.cos(a[0]) else null;
            if (std.mem.eql(u8, fn_name, "tan")) return if (a.len == 1) std.math.tan(a[0]) else null;
            if (std.mem.eql(u8, fn_name, "asin")) return if (a.len == 1) std.math.asin(a[0]) else null;
            if (std.mem.eql(u8, fn_name, "acos")) return if (a.len == 1) std.math.acos(a[0]) else null;
            if (std.mem.eql(u8, fn_name, "atan")) return if (a.len == 1) std.math.atan(a[0]) else null;
            if (std.mem.eql(u8, fn_name, "atan2")) return if (a.len == 2) std.math.atan2(a[0], a[1]) else null;
            if (std.mem.eql(u8, fn_name, "round")) {
                if (a.len == 0 || a.len > 2) return null;
                const x = a[0];
                const step = if (a.len == 2) a[1] else 1.0;
                if (step == 0.0 || std.math.isNan(x) || std.math.isNan(step)) return std.math.nan(f64);
                const b = @abs(step);
                if (std.math.isInf(x) && std.math.isInf(b)) return std.math.nan(f64);
                if (std.math.isInf(x)) return x;
                if (std.math.isInf(b)) {
                    const neg_zero = @as(f64, -0.0);
                    if (round_strat == 1) return if (x > 0.0) std.math.inf(f64) else if (x < 0.0 || std.math.signbit(x)) neg_zero else 0.0;
                    if (round_strat == 2) return if (x < 0.0) -std.math.inf(f64) else if (std.math.signbit(x)) neg_zero else 0.0;
                    return if (x < 0.0 || std.math.signbit(x)) neg_zero else 0.0;
                }
                const q = x / b;
                let r: f64 = 0.0;
                if (round_strat == 0) r = @floor(q + 0.5)
                else if (round_strat == 1) r = @ceil(q)
                else if (round_strat == 2) r = @floor(q)
                else r = @trunc(q);
                return r * b;
            }
            if (std.mem.eql(u8, fn_name, "mod")) {
                if (a.len == 2) {
                    if (a[1] == 0.0) return std.math.nan(f64);
                    return a[0] - @floor(a[0] / a[1]) * a[1];
                }
                return null;
            }
            if (std.mem.eql(u8, fn_name, "rem")) {
                if (a.len == 2) {
                    if (a[1] == 0.0) return std.math.nan(f64);
                    return @rem(a[0], a[1]);
                }
                return null;
            }
            return null;
        }

        // Math constants: pi, e, infinity, nan
        const next_ok = id_end >= p.s.len || !ugIsIdentChar(p.s[id_end]);
        if (next_ok) {
            if (std.mem.eql(u8, fn_name, "pi")) { p.pos = id_end; return std.math.pi; }
            if (std.mem.eql(u8, fn_name, "e")) { p.pos = id_end; return std.math.e; }
            if (std.mem.eql(u8, fn_name, "infinity")) { p.pos = id_end; return std.math.inf(f64); }
            if (std.mem.eql(u8, fn_name, "nan")) { p.pos = id_end; return std.math.nan(f64); }
        }
        return null;
    }

    if (nu := ugParseNumberPrefix(p.s, p.pos)) {
        if (nu.unit.len == 0 || ugIsKnownLengthUnit(nu.unit)) {
            p.pos = nu.end_pos;
            return ugResolveUnitPx(p.uctx, nu.num, nu.unit, p.ref_px_opt, p.font_size_px, p.lh_px_opt);
        }
        if (p.allow_typed_units && nu.unit.len > 0) {
            if (ugEqlIgnoreCase(nu.unit, "deg")) { p.pos = nu.end_pos; return nu.num; }
            if (ugEqlIgnoreCase(nu.unit, "grad")) { p.pos = nu.end_pos; return nu.num * 0.9; }
            if (ugEqlIgnoreCase(nu.unit, "rad")) { p.pos = nu.end_pos; return nu.num * (180.0 / std.math.pi); }
            if (ugEqlIgnoreCase(nu.unit, "turn")) { p.pos = nu.end_pos; return nu.num * 360.0; }
            if (ugEqlIgnoreCase(nu.unit, "s")) { p.pos = nu.end_pos; return nu.num; }
            if (ugEqlIgnoreCase(nu.unit, "ms")) { p.pos = nu.end_pos; return nu.num * 0.001; }
        }
        return null;
    }
    return null;
}

fn ugEvalCssLengthExpr(uctx: UgCtx, expr_raw: []const u8, ref_px_opt: f64?, font_size_px: f64, lh_px_opt: f64?): f64? {
    const s = ugTrim(expr_raw);
    if (s.len == 0) return null;
    if (std.mem.eql(u8, s, "0")) return 0.0;

    if (nu := ugParseNumberPrefix(s, 0)) {
        if (nu.end_pos == s.len) {
            if (nu.unit.len == 0) {
                return if (nu.num == 0.0) 0.0 else null;
            }
            if (ugIsKnownLengthUnit(nu.unit)) {
                return ugResolveUnitPx(uctx, nu.num, nu.unit, ref_px_opt, font_size_px, lh_px_opt);
            }
        }
    }

    const math_fn = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_eval_css_math");
    defer JS_FreeValue(uctx.ctx, math_fn);
    if (JS_IsFunction(uctx.ctx, math_fn) && ugHasMathLevel4Keyword(s) && ugIndexOfIgnoreCase(s, "progress(") == null) {
        let trimmed_semi = s;
        while (trimmed_semi.len > 0 && trimmed_semi[trimmed_semi.len - 1] == ';') {
            trimmed_semi = trimmed_semi[0 .. trimmed_semi.len - 1];
        }
        let norm_buf = OwnedBytes.init(uctx.alloc);
        defer norm_buf.deinit();
        let has_unresolved = false;
        let idx: usize = 0;
        while (idx < trimmed_semi.len) {
            const left_ok = idx == 0 || (!ugIsAlpha(trimmed_semi[idx - 1]) && !ugIsDigit(trimmed_semi[idx - 1]));
            if (left_ok) {
                if (nu := ugParseNumberPrefix(trimmed_semi, idx)) {
                    if (nu.unit.len > 0 && ugIsKnownLengthUnit(nu.unit)) {
                        if (px := ugResolveUnitPx(uctx, nu.num, nu.unit, ref_px_opt, font_size_px, lh_px_opt)) {
                            const ps = std.fmt.allocPrint(uctx.alloc, "{d}", .{px}) catch "";
                            norm_buf.appendSlice(ps) catch {};
                        } else {
                            has_unresolved = true;
                            norm_buf.appendSlice(trimmed_semi[idx..nu.end_pos]) catch {};
                        }
                        idx = nu.end_pos;
                        continue;
                    } else if (nu.unit.len > 0) {
                        let unit_val: f64? = null;
                        if (ugEqlIgnoreCase(nu.unit, "deg")) unit_val = nu.num
                        else if (ugEqlIgnoreCase(nu.unit, "grad")) unit_val = nu.num * 0.9
                        else if (ugEqlIgnoreCase(nu.unit, "rad")) unit_val = nu.num * (180.0 / std.math.pi)
                        else if (ugEqlIgnoreCase(nu.unit, "turn")) unit_val = nu.num * 360.0
                        else if (ugEqlIgnoreCase(nu.unit, "s")) unit_val = nu.num
                        else if (ugEqlIgnoreCase(nu.unit, "ms")) unit_val = nu.num * 0.001;
                        if (uv := unit_val) {
                            const ps = std.fmt.allocPrint(uctx.alloc, "{d}", .{uv}) catch "";
                            norm_buf.appendSlice(ps) catch {};
                            idx = nu.end_pos;
                            continue;
                        }
                    }
                }
            }
            norm_buf.appendByte(trimmed_semi[idx]) catch {};
            idx += 1;
        }
        if (!has_unresolved) {
            let open: usize = 0;
            for (c of norm_buf.items) {
                if (c == '(') open += 1 else if (c == ')' && open > 0) open -= 1;
            }
            while (open > 0) : (open -= 1) {
                norm_buf.appendByte(')') catch break;
            }
            const j_norm = jsNewString(uctx.ctx, norm_buf.items);
            defer JS_FreeValue(uctx.ctx, j_norm);
            let m_args: [1]JSValue = [j_norm];
            const m_res = JS_Call(uctx.ctx, math_fn, uctx.global_obj, 1, unsafe { @ptrCast(&m_args[0]) });
            if (jsIsException(m_res)) {
                ugClearEx(uctx.ctx);
            } else {
                defer JS_FreeValue(uctx.ctx, m_res);
                if (m_res.tag == JS_TAG_INT || m_res.tag == JS_TAG_FLOAT64) {
                    if (mv := ugJsToF64Opt(uctx.ctx, m_res)) return mv;
                }
            }
        }
    }

    let parser = UgExprParser{
        uctx: uctx,
        s: s,
        pos: 0,
        ref_px_opt: ref_px_opt,
        font_size_px: font_size_px,
        lh_px_opt: lh_px_opt,
        allow_typed_units: std.mem.indexOfAny(u8, s, "*/") != null,
    };
    const res_opt = ugParseAddSub(&parser);
    if (res_opt == null) return null;
    ugSkipWs(&parser);
    if (parser.pos < s.len) return null;
    return res_opt.?;
}

// =========================================================================
// 5. hasLayoutBox, syncAnimMapForUsedSize, Used Width & Height
// =========================================================================

fn ugHasLayoutBox(uctx: UgCtx, element: JSValue, raw_map: JSValue): bool {
    if (!ugIsValidObj(element) || ugGetIntProp(uctx.ctx, element, "nodeType", 0) != 1) return false;
    let own_disp = ugMapGetStr(uctx, raw_map, "display");
    if (own_disp.len == 0) own_disp = ugGetDefaultDisplay(uctx, element);
    const own_low = ugToLowerAlloc(uctx.alloc, ugTrim(own_disp));
    if (std.mem.eql(u8, own_low, "none") || std.mem.eql(u8, own_low, "contents")) return false;

    let p = ugGetParentElOrNode(uctx.ctx, element);
    while (ugIsValidObj(p) && ugGetIntProp(uctx.ctx, p, "nodeType", 0) == 1) {
        let p_low = ugGetSinglePropFast(uctx, p, "display");
        if (p_low.len == 0) p_low = ugToLowerAlloc(uctx.alloc, ugTrim(ugGetDefaultDisplay(uctx, p)));
        if (std.mem.eql(u8, p_low, "none")) {
            JS_FreeValue(uctx.ctx, p);
            return false;
        }
        const nxt = ugGetParentElOrNode(uctx.ctx, p);
        JS_FreeValue(uctx.ctx, p);
        p = nxt;
    }
    JS_FreeValue(uctx.ctx, p);
    return true;
}

@c fn qjs_ug_collect_custom_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsUndefined();
    const v = unsafe { argv[0] };
    const k = unsafe { argv[1] };
    const target_map = unsafe { func_data[0] };

    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, k, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    const ks = unsafe { ptr.?[0..len] };
    if (ugStartsWith(ks, "--")) {
        const set_fn = ugGetPropStr(ctx, target_map, "set");
        defer JS_FreeValue(ctx, set_fn);
        if (JS_IsFunction(ctx, set_fn)) {
            let args: [2]JSValue = [k, v];
            const r = JS_Call(ctx, set_fn, target_map, 2, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(r)) ugClearEx(ctx) else JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

@c fn qjs_ug_copy_all_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsUndefined();
    const v = unsafe { argv[0] };
    const k = unsafe { argv[1] };
    const target_map = unsafe { func_data[0] };
    const set_fn = ugGetPropStr(ctx, target_map, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (JS_IsFunction(ctx, set_fn)) {
        let args: [2]JSValue = [k, v];
        const r = JS_Call(ctx, set_fn, target_map, 2, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(r)) ugClearEx(ctx) else JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_ug_diff_custom_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsUndefined();
    const v = unsafe { argv[0] };
    const k = unsafe { argv[1] };
    const pre_map = unsafe { func_data[0] };
    const state_obj = unsafe { func_data[1] };

    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, k, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    const ks = unsafe { ptr.?[0..len] };
    if (ugStartsWith(ks, "--")) {
        const get_fn = ugGetPropStr(ctx, pre_map, "get");
        defer JS_FreeValue(ctx, get_fn);
        if (JS_IsFunction(ctx, get_fn)) {
            let args: [1]JSValue = [k];
            const prev_v = JS_Call(ctx, get_fn, pre_map, 1, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(prev_v)) {
                ugClearEx(ctx);
            } else {
                defer JS_FreeValue(ctx, prev_v);
                if (!ugSameJsValue(v, prev_v)) {
                    * = JS_SetPropertyStr(ctx, state_obj, "changed", jsBool(true));
                }
            }
        }
    }
    return jsUndefined();
}

fn ugHasUsedSizeAnim(uctx: UgCtx, el: JSValue, r_map: JSValue): bool {
    if (!ugIsValidObj(el) || !ugIsValidObj(r_map)) return false;
    if (ugMapHas(uctx.ctx, r_map, "transition-property") ||
        ugMapHas(uctx.ctx, r_map, "transition-duration") ||
        ugMapHas(uctx.ctx, r_map, "transition") ||
        ugMapHas(uctx.ctx, r_map, "animation-name") ||
        ugMapHas(uctx.ctx, r_map, "animation"))
    {
        return true;
    }
    const has_fn = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_hasCssAnimState");
    defer JS_FreeValue(uctx.ctx, has_fn);
    if (JS_IsFunction(uctx.ctx, has_fn)) {
        const j_empty = jsNewString(uctx.ctx, "");
        defer JS_FreeValue(uctx.ctx, j_empty);
        let h_args: [2]JSValue = [el, j_empty];
        const h_res = JS_Call(uctx.ctx, has_fn, uctx.global_obj, 2, unsafe { @ptrCast(&h_args[0]) });
        if (jsIsException(h_res)) {
            ugClearEx(uctx.ctx);
        } else {
            defer JS_FreeValue(uctx.ctx, h_res);
            return JS_ToBool(uctx.ctx, h_res) > 0;
        }
    }
    return false;
}

fn ugSyncAnimMapForUsedSizeCore(uctx: UgCtx, el: JSValue, r_map: JSValue) {
    if (!ugIsValidObj(el) || !ugIsValidObj(r_map)) return;
    const sync_fn = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_syncCssTransitionsAndAnimations");
    defer JS_FreeValue(uctx.ctx, sync_fn);
    if (!JS_IsFunction(uctx.ctx, sync_fn)) return;

    const map_ctor = ugGetPropStr(uctx.ctx, uctx.global_obj, "Map");
    defer JS_FreeValue(uctx.ctx, map_ctor);
    let pre_custom = jsNull();
    if (JS_IsFunction(uctx.ctx, map_ctor)) {
        let m_args: [1]JSValue = [jsUndefined()];
        pre_custom = JS_CallConstructor(uctx.ctx, map_ctor, 0, unsafe { @ptrCast(&m_args[0]) });
        if (jsIsException(pre_custom)) {
            ugClearEx(uctx.ctx);
            pre_custom = jsNull();
        }
    }
    defer JS_FreeValue(uctx.ctx, pre_custom);

    if (ugIsValidObj(pre_custom)) {
        const fe_fn = ugGetPropStr(uctx.ctx, r_map, "forEach");
        defer JS_FreeValue(uctx.ctx, fe_fn);
        if (JS_IsFunction(uctx.ctx, fe_fn)) {
            let fdata: [1]JSValue = [pre_custom];
            const cb = JS_NewCFunctionData2(uctx.ctx, qjs_ug_collect_custom_cb, "collectCustom", 2, 0, 1, unsafe { @ptrCast(&fdata[0]) });
            defer JS_FreeValue(uctx.ctx, cb);
            let fe_args: [1]JSValue = [cb];
            const r = JS_Call(uctx.ctx, fe_fn, r_map, 1, unsafe { @ptrCast(&fe_args[0]) });
            if (jsIsException(r)) ugClearEx(uctx.ctx) else JS_FreeValue(uctx.ctx, r);
        }
    }

    const sn = ugGetStyleNodesForElement(uctx, el);
    defer JS_FreeValue(uctx.ctx, sn);
    const j_empty = jsNewString(uctx.ctx, "");
    defer JS_FreeValue(uctx.ctx, j_empty);
    let s_args: [5]JSValue = [el, r_map, sn, j_empty, r_map];
    const s_res = JS_Call(uctx.ctx, sync_fn, uctx.global_obj, 5, unsafe { @ptrCast(&s_args[0]) });
    if (jsIsException(s_res)) {
        ugClearEx(uctx.ctx);
    } else {
        JS_FreeValue(uctx.ctx, s_res);
    }

    const var_tpls = ugGetPropStr(uctx.ctx, r_map, "_varTemplates");
    defer JS_FreeValue(uctx.ctx, var_tpls);
    if (ugIsValidObj(var_tpls) && ugIsValidObj(pre_custom)) {
        const state_obj = JS_NewObject(uctx.ctx);
        defer JS_FreeValue(uctx.ctx, state_obj);
        * = JS_SetPropertyStr(uctx.ctx, state_obj, "changed", jsBool(false));

        const fe_fn = ugGetPropStr(uctx.ctx, r_map, "forEach");
        defer JS_FreeValue(uctx.ctx, fe_fn);
        if (JS_IsFunction(uctx.ctx, fe_fn)) {
            let d_data: [2]JSValue = [pre_custom, state_obj];
            const d_cb = JS_NewCFunctionData2(uctx.ctx, qjs_ug_diff_custom_cb, "diffCustom", 2, 0, 2, unsafe { @ptrCast(&d_data[0]) });
            defer JS_FreeValue(uctx.ctx, d_cb);
            let fe_args: [1]JSValue = [d_cb];
            const r = JS_Call(uctx.ctx, fe_fn, r_map, 1, unsafe { @ptrCast(&fe_args[0]) });
            if (jsIsException(r)) ugClearEx(uctx.ctx) else JS_FreeValue(uctx.ctx, r);
        }

        const ch_v = ugGetPropStr(uctx.ctx, state_obj, "changed");
        defer JS_FreeValue(uctx.ctx, ch_v);
        if (JS_ToBool(uctx.ctx, ch_v) > 0) {
            const tpl_fe = ugGetPropStr(uctx.ctx, var_tpls, "forEach");
            defer JS_FreeValue(uctx.ctx, tpl_fe);
            if (JS_IsFunction(uctx.ctx, tpl_fe)) {
                let c_data: [1]JSValue = [r_map];
                const c_cb = JS_NewCFunctionData2(uctx.ctx, qjs_ug_copy_all_cb, "copyTpl", 2, 0, 1, unsafe { @ptrCast(&c_data[0]) });
                defer JS_FreeValue(uctx.ctx, c_cb);
                let t_args: [1]JSValue = [c_cb];
                const r = JS_Call(uctx.ctx, tpl_fe, var_tpls, 1, unsafe { @ptrCast(&t_args[0]) });
                if (jsIsException(r)) ugClearEx(uctx.ctx) else JS_FreeValue(uctx.ctx, r);
            }
            if (ugIsValidObj(el)) {
                * = JS_SetPropertyStr(uctx.ctx, r_map, "_element", JS_DupValue(uctx.ctx, el));
            }
            ugResolveVarsInMap(uctx, r_map);
            * = JS_SetPropertyStr(uctx.ctx, r_map, "_element", jsUndefined());
        }
    }
}

fn ugSyncAnimMapForUsedSize(uctx: UgCtx, el: JSValue, r_map: JSValue) {
    if (!ugHasUsedSizeAnim(uctx, el, r_map)) return;
    ugSyncAnimMapForUsedSizeCore(uctx, el, r_map);
}

fn ugCollectUsedSizeMapForReadEx(uctx: UgCtx, el: JSValue): UgUsedSizeMapResult {
    const ro_map = ugCollectRawComputedMapReadonly(uctx, el, "");
    if (!ugHasUsedSizeAnim(uctx, el, ro_map)) {
        return UgUsedSizeMapResult{ map: ro_map, has_anim: false };
    }
    JS_FreeValue(uctx.ctx, ro_map);
    const w_map = ugCollectRawComputedMap(uctx, el, "");
    ugSyncAnimMapForUsedSizeCore(uctx, el, w_map);
    return UgUsedSizeMapResult{ map: w_map, has_anim: true };
}

fn ugCollectUsedSizeMapForRead(uctx: UgCtx, el: JSValue): JSValue {
    return ugCollectUsedSizeMapForReadEx(uctx, el).map;
}

fn ugSetHas(ctx: *JSContext, set_obj: JSValue, item: JSValue): bool {
    if (!ugIsValidObj(set_obj)) return false;
    const has_fn = ugGetPropStr(ctx, set_obj, "has");
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    let args: [1]JSValue = [item];
    const res = JS_Call(ctx, has_fn, set_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) { ugClearEx(ctx); return false; }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn ugSetAdd(ctx: *JSContext, set_obj: JSValue, item: JSValue) {
    if (!ugIsValidObj(set_obj)) return;
    const add_fn = ugGetPropStr(ctx, set_obj, "add");
    defer JS_FreeValue(ctx, add_fn);
    if (!JS_IsFunction(ctx, add_fn)) return;
    let args: [1]JSValue = [item];
    const res = JS_Call(ctx, add_fn, set_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) ugClearEx(ctx) else JS_FreeValue(ctx, res);
}

fn ugSetDelete(ctx: *JSContext, set_obj: JSValue, item: JSValue) {
    if (!ugIsValidObj(set_obj)) return;
    const del_fn = ugGetPropStr(ctx, set_obj, "delete");
    defer JS_FreeValue(ctx, del_fn);
    if (!JS_IsFunction(ctx, del_fn)) return;
    let args: [1]JSValue = [item];
    const res = JS_Call(ctx, del_fn, set_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) ugClearEx(ctx) else JS_FreeValue(ctx, res);
}

struct UgCsLin {
    ok: bool,
    has_pct: bool,
    pct: f64,
    has_px: bool,
    px: f64,
    has_size: bool,
    size_coeff: f64,
    is_num: bool,
    num: f64,
}

struct UgIntrinsicW {
    min_w: f64,
    max_w: f64,
}

fn ugCsFail(): UgCsLin {
    return UgCsLin{ ok: false, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
}

fn ugCsParseAdd(s_raw: []const u8, font_size: f64): UgCsLin {
    const s = ugTrim(s_raw);
    if (s.len == 0) return ugCsFail();
    let depth: i32 = 0;
    let last_op_idx: usize? = null;
    let last_op_ch: u8 = '+';
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') depth += 1
        else if (c == ')' && depth > 0) depth -= 1
        else if (depth == 0 && (c == '+' || c == '-') && i > 0) {
            let p = i;
            while (p > 0 && (s[p - 1] == ' ' || s[p - 1] == '\t')) : (p -= 1) {}
            if (p > 0) {
                const prev = s[p - 1];
                const is_sci_exp = (p == i) && (prev == 'e' || prev == 'E') && p >= 2 && ((s[p - 2] >= '0' && s[p - 2] <= '9') || s[p - 2] == '.');
                if (prev != '(' && prev != '+' && prev != '-' && prev != '*' && prev != '/' && !is_sci_exp) {
                    last_op_idx = i;
                    last_op_ch = c;
                }
            }
        }
    }
    if (oi := last_op_idx) {
        const lhs = ugCsParseAdd(s[0..oi], font_size);
        const rhs = ugCsParseMul(s[(oi + 1)..], font_size);
        if (!lhs.ok || !rhs.ok || lhs.is_num != rhs.is_num) return ugCsFail();
        const sign: f64 = if (last_op_ch == '-') -1.0 else 1.0;
        if (lhs.is_num) {
            return UgCsLin{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num + sign * rhs.num };
        }
        return UgCsLin{
            ok: true,
            has_pct: lhs.has_pct || rhs.has_pct, pct: lhs.pct + sign * rhs.pct,
            has_px: lhs.has_px || rhs.has_px, px: lhs.px + sign * rhs.px,
            has_size: lhs.has_size || rhs.has_size, size_coeff: lhs.size_coeff + sign * rhs.size_coeff,
            is_num: false, num: 0.0,
        };
    }
    return ugCsParseMul(s, font_size);
}

fn ugCsParseMul(s_raw: []const u8, font_size: f64): UgCsLin {
    const s = ugTrim(s_raw);
    if (s.len == 0) return ugCsFail();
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
        const lhs = ugCsParseMul(s[0..oi], font_size);
        const rhs = ugCsParseAtom(s[(oi + 1)..], font_size);
        if (!lhs.ok || !rhs.ok) return ugCsFail();
        if (last_op_ch == '/') {
            if (!rhs.is_num || rhs.num == 0.0) return ugCsFail();
            if (lhs.is_num) {
                return UgCsLin{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num / rhs.num };
            }
            return UgCsLin{
                ok: true,
                has_pct: lhs.has_pct, pct: lhs.pct / rhs.num,
                has_px: lhs.has_px, px: lhs.px / rhs.num,
                has_size: lhs.has_size, size_coeff: lhs.size_coeff / rhs.num,
                is_num: false, num: 0.0,
            };
        } else {
            if (lhs.is_num && rhs.is_num) {
                return UgCsLin{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num * rhs.num };
            }
            if (lhs.is_num && !rhs.is_num) {
                return UgCsLin{
                    ok: true,
                    has_pct: rhs.has_pct, pct: rhs.pct * lhs.num,
                    has_px: rhs.has_px, px: rhs.px * lhs.num,
                    has_size: rhs.has_size, size_coeff: rhs.size_coeff * lhs.num,
                    is_num: false, num: 0.0,
                };
            }
            if (!lhs.is_num && rhs.is_num) {
                return UgCsLin{
                    ok: true,
                    has_pct: lhs.has_pct, pct: lhs.pct * rhs.num,
                    has_px: lhs.has_px, px: lhs.px * rhs.num,
                    has_size: lhs.has_size, size_coeff: lhs.size_coeff * rhs.num,
                    is_num: false, num: 0.0,
                };
            }
            return ugCsFail();
        }
    }
    return ugCsParseAtom(s, font_size);
}

fn ugCsParseAtom(s_raw: []const u8, font_size: f64): UgCsLin {
    const s = ugTrim(s_raw);
    if (s.len == 0) return ugCsFail();
    if (s.len >= 6 && ugStartsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
        return ugCsParseAdd(s[5 .. s.len - 1], font_size);
    }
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
        if (wraps && d == 0) return ugCsParseAdd(s[1 .. s.len - 1], font_size);
    }
    if (ugEqlIgnoreCase(s, "size")) {
        return UgCsLin{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: true, size_coeff: 1.0, is_num: false, num: 0.0 };
    }
    if (s.len > 1 && s[0] == '-' && ugEqlIgnoreCase(s[1..], "size")) {
        return UgCsLin{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: true, size_coeff: -1.0, is_num: false, num: 0.0 };
    }
    let end: usize = 0;
    if (end < s.len && (s[end] == '+' || s[end] == '-')) end += 1;
    let has_dig = false;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) has_dig = true;
    if (end < s.len && s[end] == '.') {
        end += 1;
        while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) has_dig = true;
    }
    if (!has_dig) return ugCsFail();
    if (end < s.len && (s[end] == 'e' || s[end] == 'E')) {
        let e_end = end + 1;
        if (e_end < s.len && (s[e_end] == '+' || s[e_end] == '-')) e_end += 1;
        let ed = false;
        while (e_end < s.len && s[e_end] >= '0' && s[e_end] <= '9') : (e_end += 1) ed = true;
        if (ed) end = e_end;
    }
    const num = std.fmt.parseFloat(f64, s[0..end]) catch return ugCsFail();
    const unit = s[end..];
    if (unit.len == 0) {
        return UgCsLin{ ok: true, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: num };
    }
    if (std.mem.eql(u8, unit, "%")) {
        return UgCsLin{ ok: true, has_pct: true, pct: num, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
    }
    let px_mult: f64? = null;
    if (ugEqlIgnoreCase(unit, "px")) px_mult = 1.0
    else if (ugEqlIgnoreCase(unit, "em") || ugEqlIgnoreCase(unit, "rem")) px_mult = font_size
    else if (ugEqlIgnoreCase(unit, "in")) px_mult = 96.0
    else if (ugEqlIgnoreCase(unit, "cm")) px_mult = 96.0 / 2.54
    else if (ugEqlIgnoreCase(unit, "mm")) px_mult = 96.0 / 25.4
    else if (ugEqlIgnoreCase(unit, "q")) px_mult = 96.0 / 101.6
    else if (ugEqlIgnoreCase(unit, "pt")) px_mult = 96.0 / 72.0
    else if (ugEqlIgnoreCase(unit, "pc")) px_mult = 16.0;
    if (m := px_mult) {
        return UgCsLin{ ok: true, has_pct: false, pct: 0.0, has_px: true, px: num * m, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
    }
    return ugCsFail();
}

fn ugMeasureElementIntrinsicW(uctx: UgCtx, element: JSValue, raw_map: JSValue, font_size: f64, depth: i32, visited: JSValue): UgIntrinsicW {
    const pseudo_w = ugMeasurePseudoAxisPx(uctx, element, true, font_size);
    let min_w: f64 = pseudo_w;
    let max_w: f64 = pseudo_w;

    const ff_low = ugToLowerAlloc(uctx.alloc, ugMapGetStr(uctx, raw_map, "font-family"));
    const is_ahem = std.mem.indexOf(u8, ff_low, "ahem") != null;
    const char_w: f64 = if (is_ahem) font_size else font_size * 0.5;

    let ch = ugGetPropStr(uctx.ctx, element, "firstChild");
    let text_max_chars: usize = 0;
    let cur_word_chars: usize = 0;
    let max_word_chars: usize = 0;
    let prev_ws = true;
    while (ugIsValidObj(ch)) {
        const nt = ugGetIntProp(uctx.ctx, ch, "nodeType", 0);
        if (nt == 3) {
            const tv = ugGetStrProp(uctx, ch, "nodeValue");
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
                    // Advance one UTF-8 character as 1 glyph
                    if ((c & 0xc0) != 0x80) {
                        prev_ws = false;
                        cur_word_chars += 1;
                        text_max_chars += 1;
                    }
                }
            }
        } else if (nt == 1) {
            const cw = ugComputeElementUsedWidthPx(uctx, ch, depth + 1, visited);
            if (cw > min_w) min_w = cw;
            if (cw > max_w) max_w = cw;
        }
        const nxt = ugGetPropStr(uctx.ctx, ch, "nextSibling");
        JS_FreeValue(uctx.ctx, ch);
        ch = nxt;
    }
    JS_FreeValue(uctx.ctx, ch);
    if (cur_word_chars > max_word_chars) max_word_chars = cur_word_chars;
    if (prev_ws && text_max_chars > 0) text_max_chars -= 1;

    const tw_min = @as(f64, @floatFromInt(max_word_chars)) * char_w;
    const tw_max = @as(f64, @floatFromInt(text_max_chars)) * char_w;
    if (tw_min > min_w) min_w = tw_min;
    if (tw_max > max_w) max_w = tw_max;
    return UgIntrinsicW{ min_w: min_w, max_w: max_w };
}

fn ugEvalCalcSizeWidthPx(
    uctx: UgCtx,
    element: JSValue,
    raw_map: JSValue,
    raw: []const u8,
    cb_w: f64,
    font_size: f64,
    lh_px: f64,
    auto_basis_px: f64,
    visited: JSValue,
    depth: i32,
): f64? {
    const s = ugTrim(raw);
    if (!ugStartsWithIgnoreCase(s, "calc-size(") || s.len < 12 || s[s.len - 1] != ')') return null;
    const inner = ugTrim(s[10 .. s.len - 1]);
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
    const ci = comma_idx orelse return null;
    const basis = ugTrim(inner[0..ci]);
    const expr = ugTrim(inner[(ci + 1)..]);
    const ev = ugCsParseAdd(expr, font_size);
    if (!ev.ok || ev.is_num) return null;

    let basis_px: f64 = 0.0;
    if (ev.has_size && @abs(ev.size_coeff) >= 1e-9) {
        if (ugEqlIgnoreCase(basis, "any")) {
            basis_px = 0.0;
        } else if (ugStartsWithIgnoreCase(basis, "calc-size(")) {
            basis_px = ugEvalCalcSizeWidthPx(uctx, element, raw_map, basis, cb_w, font_size, lh_px, auto_basis_px, visited, depth) ?? 0.0;
        } else if (ugEqlIgnoreCase(basis, "stretch")) {
            basis_px = cb_w;
        } else if (ugEqlIgnoreCase(basis, "auto")) {
            basis_px = auto_basis_px;
        } else if (ugEqlIgnoreCase(basis, "min-content")) {
            basis_px = ugMeasureElementIntrinsicW(uctx, element, raw_map, font_size, depth, visited).min_w;
        } else if (ugEqlIgnoreCase(basis, "max-content") || ugEqlIgnoreCase(basis, "content")) {
            basis_px = ugMeasureElementIntrinsicW(uctx, element, raw_map, font_size, depth, visited).max_w;
        } else if (ugEqlIgnoreCase(basis, "fit-content")) {
            const intr = ugMeasureElementIntrinsicW(uctx, element, raw_map, font_size, depth, visited);
            basis_px = @min(intr.max_w, @max(intr.min_w, cb_w));
        } else {
            basis_px = ugEvalCssLengthExpr(uctx, basis, cb_w, font_size, lh_px) ?? 0.0;
        }
    }
    let res = ev.px + ev.size_coeff * basis_px;
    if (ev.has_pct) res += (ev.pct / 100.0) * cb_w;
    if (res < 0.0) res = 0.0;
    return res;
}

fn ugGetSinglePropFast(uctx: UgCtx, el: JSValue, prop: []const u8): []const u8 {
    const nat = ugTrim(ugGetComputedPropNative(uctx, el, prop));
    if (nat.len > 0) return ugToLowerAlloc(uctx.alloc, nat);
    const pmap = ugCollectRawComputedMapReadonly(uctx, el, "");
    defer JS_FreeValue(uctx.ctx, pmap);
    return ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, pmap, prop)));
}

fn ugIsRowFlexContainer(uctx: UgCtx, el: JSValue): bool {
    if (!ugIsValidObj(el) || ugGetIntProp(uctx.ctx, el, "nodeType", 0) != 1) return false;
    const pd_low = ugGetSinglePropFast(uctx, el, "display");
    if (!std.mem.eql(u8, pd_low, "flex") && !std.mem.eql(u8, pd_low, "inline-flex")) return false;
    const fd_low = ugGetSinglePropFast(uctx, el, "flex-direction");
    return fd_low.len == 0 || std.mem.eql(u8, fd_low, "row") || std.mem.eql(u8, fd_low, "row-reverse");
}

fn ugIsColFlexContainer(uctx: UgCtx, el: JSValue): bool {
    if (!ugIsValidObj(el) || ugGetIntProp(uctx.ctx, el, "nodeType", 0) != 1) return false;
    const pd_low = ugGetSinglePropFast(uctx, el, "display");
    if (!std.mem.eql(u8, pd_low, "flex") && !std.mem.eql(u8, pd_low, "inline-flex")) return false;
    const fd_low = ugGetSinglePropFast(uctx, el, "flex-direction");
    return std.mem.eql(u8, fd_low, "column") || std.mem.eql(u8, fd_low, "column-reverse");
}

fn ugMeasureElementIntrinsicH(uctx: UgCtx, element: JSValue, raw_map: JSValue, font_size: f64, lh_px: f64, depth: i32): f64 {
    let total: f64 = ugMeasurePseudoAxisPx(uctx, element, false, font_size);
    const ch_arr = ugGetPropStr(uctx.ctx, element, "children");
    defer JS_FreeValue(uctx.ctx, ch_arr);
    let elem_len: i32 = 0;
    if (ugIsValidObj(ch_arr)) {
        elem_len = ugGetIntProp(uctx.ctx, ch_arr, "length", 0);
        let i: i32 = 0;
        while (i < elem_len) : (i += 1) {
            const child = JS_GetPropertyUint32(uctx.ctx, ch_arr, @as(u32, @intCast(i)));
            defer JS_FreeValue(uctx.ctx, child);
            total += ugComputeElementUsedHeightPx(uctx, child, depth + 1, false);
        }
    }
    if (elem_len == 0 && total == 0.0) {
        const cn_arr = ugGetPropStr(uctx.ctx, element, "childNodes");
        defer JS_FreeValue(uctx.ctx, cn_arr);
        if (ugIsValidObj(cn_arr)) {
            const cn_len = ugGetIntProp(uctx.ctx, cn_arr, "length", 0);
            let has_non_ws_text = false;
            let ci: i32 = 0;
            while (ci < cn_len) : (ci += 1) {
                const cn = JS_GetPropertyUint32(uctx.ctx, cn_arr, @as(u32, @intCast(ci)));
                defer JS_FreeValue(uctx.ctx, cn);
                if (ugGetIntProp(uctx.ctx, cn, "nodeType", 0) == 3) {
                    const txt = ugGetStrProp(uctx, cn, "nodeValue");
                    if (ugHasNonAsciiWs(txt)) {
                        has_non_ws_text = true;
                        break;
                    }
                }
            }
            if (has_non_ws_text) {
                const lh_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "line-height")));
                const ff_low = ugToLowerAlloc(uctx.alloc, ugMapGetStr(uctx, raw_map, "font-family"));
                const is_ahem = std.mem.indexOf(u8, ff_low, "ahem") != null;
                if (is_ahem && (lh_raw.len == 0 || std.mem.eql(u8, lh_raw, "normal"))) {
                    return font_size;
                }
                return lh_px;
            }
        }
    }
    return total;
}

fn ugEvalCalcSizeHeightPx(
    uctx: UgCtx,
    element: JSValue,
    raw_map: JSValue,
    raw: []const u8,
    cb_h: f64,
    font_size: f64,
    lh_px: f64,
    auto_basis_px: f64,
    depth: i32,
): f64? {
    const s = ugTrim(raw);
    if (!ugStartsWithIgnoreCase(s, "calc-size(") || s.len < 12 || s[s.len - 1] != ')') return null;
    const inner = ugTrim(s[10 .. s.len - 1]);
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
    const ci = comma_idx orelse return null;
    const basis = ugTrim(inner[0..ci]);
    const expr = ugTrim(inner[(ci + 1)..]);
    const ev = ugCsParseAdd(expr, font_size);
    if (!ev.ok || ev.is_num) return null;

    let basis_px: f64 = 0.0;
    if (ev.has_size && @abs(ev.size_coeff) >= 1e-9) {
        if (ugEqlIgnoreCase(basis, "any")) {
            basis_px = 0.0;
        } else if (ugStartsWithIgnoreCase(basis, "calc-size(")) {
            basis_px = ugEvalCalcSizeHeightPx(uctx, element, raw_map, basis, cb_h, font_size, lh_px, auto_basis_px, depth) ?? 0.0;
        } else if (ugEqlIgnoreCase(basis, "stretch")) {
            basis_px = cb_h;
        } else if (ugEqlIgnoreCase(basis, "auto")) {
            basis_px = auto_basis_px;
        } else if (ugEqlIgnoreCase(basis, "min-content") || ugEqlIgnoreCase(basis, "max-content") || ugEqlIgnoreCase(basis, "content") || ugEqlIgnoreCase(basis, "fit-content")) {
            basis_px = ugMeasureElementIntrinsicH(uctx, element, raw_map, font_size, lh_px, depth);
        } else {
            basis_px = ugEvalCssLengthExpr(uctx, basis, cb_h, font_size, lh_px) ?? 0.0;
        }
    }
    let res = ev.px + ev.size_coeff * basis_px;
    if (ev.has_pct) res += (ev.pct / 100.0) * cb_h;
    if (res < 0.0) res = 0.0;
    return res;
}

fn ugComputeElementUsedWidthPx(uctx: UgCtx, element: JSValue, depth: i32, visited_in: JSValue): f64 {
    if (!ugIsValidObj(element) || depth > 24 || ugGetIntProp(uctx.ctx, element, "nodeType", 0) != 1) {
        if (depth > 24) ug_used_geom_no_cache = true;
        return ugGetViewportMetrics(uctx, element).vw;
    }
    if (ugIsValidObj(visited_in) && ugSetHas(uctx.ctx, visited_in, element)) {
        ug_used_geom_no_cache = true;
        return 0.0;
    }

    ugEnsureCachesInit();
    const el_nid = ugGetIntProp(uctx.ctx, element, "_nid", 0);
    const el_u64: u64 = unsafe { element.u.uint64 };
    const idx = ugUsedGeomCacheIdx(el_u64, el_nid, 0);
    let ep = UgCacheEpoch{
        ctx_ptr: 0,
        dom_epoch: -1.0,
        cssom_epoch: -1.0,
        glob_iw: -1.0,
        glob_ih: -1.0,
    };
    if (!ug_in_root_wm) {
        ep = ugReadCacheEpoch(uctx);
        const slot = ug_used_geom_cache[idx];
        if (slot.ctx_ptr == ep.ctx_ptr &&
            slot.el_nid == el_nid &&
            slot.el_u64 == el_u64 &&
            slot.dom_epoch == ep.dom_epoch &&
            slot.cssom_epoch == ep.cssom_epoch &&
            slot.glob_iw == ep.glob_iw &&
            slot.glob_ih == ep.glob_ih &&
            slot.kind == 0)
        {
            return slot.val;
        }
    }

    const prev_no_cache = ug_used_geom_no_cache;
    ug_used_geom_no_cache = false;
    const vp_w = ugGetViewportMetrics(uctx, element).vw;
    const res = ugComputeElementUsedWidthPxCore(uctx, element, depth, visited_in, vp_w);
    const my_no_cache = ug_used_geom_no_cache;
    ug_used_geom_no_cache = prev_no_cache || my_no_cache;

    if (!my_no_cache && !ug_in_root_wm && ep.ctx_ptr != 0 && !std.math.isNan(res)) {
        ug_used_geom_cache[idx] = UgUsedGeomCacheSlot{
            ctx_ptr: ep.ctx_ptr,
            el_nid: el_nid,
            el_u64: el_u64,
            dom_epoch: ep.dom_epoch,
            cssom_epoch: ep.cssom_epoch,
            glob_iw: ep.glob_iw,
            glob_ih: ep.glob_ih,
            kind: 0,
            val: res,
        };
    }
    return res;
}

fn ugComputeElementUsedWidthPxCore(uctx: UgCtx, element: JSValue, depth: i32, visited_in: JSValue, vp_w: f64): f64 {
    const prev_active = ugSetActiveComputedEl(uctx, element);
    defer ugRestoreActiveComputedEl(uctx, prev_active);

    let visited = jsNull();
    if (ugIsValidObj(visited_in)) {
        visited = JS_DupValue(uctx.ctx, visited_in);
    } else {
        const set_ctor = ugGetPropStr(uctx.ctx, uctx.global_obj, "Set");
        defer JS_FreeValue(uctx.ctx, set_ctor);
        if (JS_IsFunction(uctx.ctx, set_ctor)) {
            let s_args: [1]JSValue = [jsUndefined()];
            visited = JS_CallConstructor(uctx.ctx, set_ctor, 0, unsafe { @ptrCast(&s_args[0]) });
            if (jsIsException(visited)) {
                ugClearEx(uctx.ctx);
                visited = jsNull();
            }
        }
    }
    defer JS_FreeValue(uctx.ctx, visited);

    if (ugSetHas(uctx.ctx, visited, element)) {
        ug_used_geom_no_cache = true;
        return 0.0;
    }
    ugSetAdd(uctx.ctx, visited, element);
    defer ugSetDelete(uctx.ctx, visited, element);

    const map_res = ugCollectUsedSizeMapForReadEx(uctx, element);
    if (map_res.has_anim) ug_used_geom_no_cache = true;
    const raw_map = map_res.map;
    defer JS_FreeValue(uctx.ctx, raw_map);

    let disp = ugMapGetStr(uctx, raw_map, "display");
    if (disp.len == 0) disp = ugGetDefaultDisplay(uctx, element);
    const disp_low = ugToLowerAlloc(uctx.alloc, ugTrim(disp));
    if (std.mem.eql(u8, disp_low, "contents")) {
        const p_el = ugGetParentElOrNode(uctx.ctx, element);
        defer JS_FreeValue(uctx.ctx, p_el);
        return ugComputeElementUsedWidthPx(uctx, p_el, depth + 1, visited);
    }

    let fs_raw = ugMapGetStr(uctx, raw_map, "font-size");
    if (fs_raw.len == 0) fs_raw = "16px";
    let font_size: f64 = 16.0;
    if (fs_v := ugEvalCssLengthExpr(uctx, fs_raw, 16.0, 16.0, null)) {
        if (fs_v != 0.0 && !std.math.isNan(fs_v)) font_size = fs_v;
    }

    let lh_px = ugNormalLineHeightPxForEl(uctx, element, font_size);
    const lh_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "line-height")));
    if (lh_raw.len > 0 && !std.mem.eql(u8, lh_raw, "normal")) {
        let parsed_num = false;
        if (nu := ugParseNumberPrefix(lh_raw, 0)) {
            if (nu.end_pos == lh_raw.len && nu.unit.len == 0) {
                lh_px = nu.num * font_size;
                parsed_num = true;
            }
        }
        if (!parsed_num) {
            if (lp := ugEvalCssLengthExpr(uctx, lh_raw, font_size, font_size, null)) {
                if (lp > 0.0) lh_px = lp;
            }
        }
    }

    const parent_el = ugGetParentElOrNode(uctx.ctx, element);
    defer JS_FreeValue(uctx.ctx, parent_el);
    const cb_w = if (ugIsValidObj(parent_el) && ugGetIntProp(uctx.ctx, parent_el, "nodeType", 0) == 1)
        ugComputeElementUsedWidthPx(uctx, parent_el, depth + 1, visited)
    else
        vp_w;

    const w_phys = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "width")));
    const w_log = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "inline-size")));
    let w_raw = if (w_phys.len > 0) w_phys else w_log;
    if (w_raw.len == 0 ||
        ugHasAnchorFn(w_raw) ||
        std.mem.eql(u8, w_raw, "initial") ||
        std.mem.eql(u8, w_raw, "unset") ||
        std.mem.eql(u8, w_raw, "revert") ||
        std.mem.eql(u8, w_raw, "revert-layer")) {
        w_raw = "auto";
    }

    let pos_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "position")));
    if (pos_raw.len == 0) pos_raw = "static";
    const el_tag = ugGetElTagLower(uctx, element);
    const is_abs_auto = (std.mem.eql(u8, pos_raw, "absolute") || std.mem.eql(u8, pos_raw, "fixed")) &&
        (!ugMapHas(uctx.ctx, raw_map, "left") || !ugMapHas(uctx.ctx, raw_map, "right"));

    const is_row_flex_item = !std.mem.eql(u8, pos_raw, "absolute") && !std.mem.eql(u8, pos_raw, "fixed") &&
        ugIsRowFlexContainer(uctx, parent_el);

    let w: f64 = cb_w;
    if (is_row_flex_item) {
        let fb_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "flex-basis")));
        if (fb_raw.len == 0 ||
            std.mem.eql(u8, fb_raw, "initial") ||
            std.mem.eql(u8, fb_raw, "unset") ||
            std.mem.eql(u8, fb_raw, "revert") ||
            std.mem.eql(u8, fb_raw, "revert-layer")) {
            fb_raw = "auto";
        }
        const fg_raw = ugTrim(ugMapGetStr(uctx, raw_map, "flex-grow"));
        const fsh_raw = ugTrim(ugMapGetStr(uctx, raw_map, "flex-shrink"));
        const fg_val = if (fg_raw.len > 0) (std.fmt.parseFloat(f64, fg_raw) catch 0.0) else 0.0;
        const fsh_val = if (fsh_raw.len > 0) (std.fmt.parseFloat(f64, fsh_raw) catch 1.0) else 1.0;
        const flex_fixed = (@abs(fg_val) < 1e-9) && (@abs(fsh_val) < 1e-9);

        const intr = ugMeasureElementIntrinsicW(uctx, element, raw_map, font_size, depth, visited);
        const fit_w = @min(intr.max_w, @max(intr.min_w, cb_w));

        let width_resolved: f64 = cb_w;
        if (std.mem.eql(u8, el_tag, "img") && (std.mem.eql(u8, w_raw, "auto") || w_raw.len == 0)) {
            width_resolved = ugGetF64Prop(uctx.ctx, element, "naturalWidth") ?? 0.0;
            if (std.math.isNan(width_resolved)) width_resolved = 0.0;
        } else if (std.mem.eql(u8, w_raw, "auto")) {
            width_resolved = if (flex_fixed && intr.max_w > 0.0) intr.max_w else cb_w;
        } else if (std.mem.eql(u8, w_raw, "min-content")) {
            width_resolved = intr.min_w;
        } else if (std.mem.eql(u8, w_raw, "max-content")) {
            width_resolved = intr.max_w;
        } else if (std.mem.eql(u8, w_raw, "fit-content")) {
            width_resolved = fit_w;
        } else if (std.mem.eql(u8, w_raw, "stretch")) {
            width_resolved = cb_w;
        } else if (w_raw.len >= 12 && ugStartsWithIgnoreCase(w_raw, "calc-size(")) {
            const auto_b = if (intr.max_w > 0.0) intr.max_w else cb_w;
            width_resolved = ugEvalCalcSizeWidthPx(uctx, element, raw_map, w_raw, cb_w, font_size, lh_px, auto_b, visited, depth) ?? cb_w;
        } else {
            width_resolved = ugEvalCssLengthExpr(uctx, w_raw, cb_w, font_size, lh_px) ?? cb_w;
        }

        if (flex_fixed && !std.mem.eql(u8, fb_raw, "auto")) {
            if (fb_raw.len >= 12 && ugStartsWithIgnoreCase(fb_raw, "calc-size(")) {
                w = ugEvalCalcSizeWidthPx(uctx, element, raw_map, fb_raw, cb_w, font_size, lh_px, width_resolved, visited, depth) ?? width_resolved;
            } else if (std.mem.eql(u8, fb_raw, "min-content")) {
                w = intr.min_w;
            } else if (std.mem.eql(u8, fb_raw, "max-content") || std.mem.eql(u8, fb_raw, "content")) {
                w = intr.max_w;
            } else if (std.mem.eql(u8, fb_raw, "fit-content")) {
                w = fit_w;
            } else if (std.mem.eql(u8, fb_raw, "stretch")) {
                w = cb_w;
            } else {
                w = ugEvalCssLengthExpr(uctx, fb_raw, cb_w, font_size, lh_px) ?? width_resolved;
            }
        } else {
            w = width_resolved;
        }
    } else if (std.mem.eql(u8, el_tag, "img") && (std.mem.eql(u8, w_raw, "auto") || w_raw.len == 0)) {
        w = ugGetF64Prop(uctx.ctx, element, "naturalWidth") ?? 0.0;
        if (std.math.isNan(w)) w = 0.0;
    } else if (std.mem.eql(u8, w_raw, "auto") && !is_abs_auto) {
        let ml_raw = ugMapGetStr(uctx, raw_map, "margin-left");
        if (ml_raw.len == 0) ml_raw = "0px";
        let mr_raw = ugMapGetStr(uctx, raw_map, "margin-right");
        if (mr_raw.len == 0) mr_raw = "0px";
        const ml = ugEvalCssLengthExpr(uctx, ml_raw, cb_w, font_size, null) ?? 0.0;
        const mr = ugEvalCssLengthExpr(uctx, mr_raw, cb_w, font_size, null) ?? 0.0;
        w = @max(0.0, cb_w - ml - mr);
    } else if (std.mem.eql(u8, w_raw, "auto") || std.mem.eql(u8, w_raw, "min-content") || std.mem.eql(u8, w_raw, "max-content") || std.mem.eql(u8, w_raw, "fit-content")) {
        let max_child_w: f64 = ugMeasurePseudoAxisPx(uctx, element, true, font_size);
        let ch = ugGetPropStr(uctx.ctx, element, "firstChild");
        while (ugIsValidObj(ch)) {
            if (ugGetIntProp(uctx.ctx, ch, "nodeType", 0) == 1) {
                const cw = ugComputeElementUsedWidthPx(uctx, ch, depth + 1, visited);
                if (cw > max_child_w) max_child_w = cw;
            }
            const nxt = ugGetPropStr(uctx.ctx, ch, "nextSibling");
            JS_FreeValue(uctx.ctx, ch);
            ch = nxt;
        }
        JS_FreeValue(uctx.ctx, ch);
        if (max_child_w == 0.0 && is_abs_auto && std.mem.eql(u8, w_raw, "auto")) {
            const nid = ugGetIntProp(uctx.ctx, element, "_nid", 0);
            if (nid > 0) {
                const glb_fn = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_get_layout_box");
                defer JS_FreeValue(uctx.ctx, glb_fn);
                if (JS_IsFunction(uctx.ctx, glb_fn)) {
                    let glb_args: [1]JSValue = [jsInt(nid)];
                    const lbox = JS_Call(uctx.ctx, glb_fn, uctx.global_obj, 1, unsafe { @ptrCast(&glb_args[0]) });
                    if (!jsIsException(lbox)) {
                        defer JS_FreeValue(uctx.ctx, lbox);
                        if (ugIsValidObj(lbox)) {
                            const nb_v = ugGetPropStr(uctx.ctx, lbox, "noBox");
                            const is_no_box = nb_v.tag == JS_TAG_BOOL && JS_ToBool(uctx.ctx, nb_v) > 0;
                            JS_FreeValue(uctx.ctx, nb_v);
                            if (!is_no_box) {
                                if (lw := ugGetF64Prop(uctx.ctx, lbox, "width")) {
                                    if (!std.math.isNan(lw) && lw > 0.0) max_child_w = lw;
                                }
                            }
                        }
                    } else {
                        ugClearEx(uctx.ctx);
                    }
                }
            }
        }
        w = max_child_w;
    } else {
        w = ugEvalCssLengthExpr(uctx, w_raw, cb_w, font_size, lh_px) ?? cb_w;
    }

    const max_w_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "max-width")));
    if (max_w_raw.len > 0 && !std.mem.eql(u8, max_w_raw, "none") && !ugHasAnchorFn(max_w_raw)) {
        if (max_w := ugEvalCssLengthExpr(uctx, max_w_raw, cb_w, font_size, null)) {
            if (w > max_w) w = max_w;
        }
    }
    const min_w_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "min-width")));
    if (min_w_raw.len > 0 && !std.mem.eql(u8, min_w_raw, "auto") && !ugHasAnchorFn(min_w_raw)) {
        if (min_w := ugEvalCssLengthExpr(uctx, min_w_raw, cb_w, font_size, null)) {
            if (w < min_w) w = min_w;
        }
    }
    return w;
}

fn ugMeasurePseudoAxisPx(uctx: UgCtx, element: JSValue, is_horiz: bool, font_size: f64): f64 {
    let total: f64 = 0.0;
    const pseudos: [2][]const u8 = [ "::before", "::after" ];
    for (ps of pseudos) {
        const pmap = ugCollectRawComputedMapReadonly(uctx, element, ps);
        defer JS_FreeValue(uctx.ctx, pmap);
        const cont = ugTrim(ugMapGetStr(uctx, pmap, "content"));
        if (cont.len > 0 && !ugEqlIgnoreCase(cont, "none") && !ugEqlIgnoreCase(cont, "normal")) {
            const prop_k = if (is_horiz) "width" else "height";
            const pv = ugTrim(ugMapGetStr(uctx, pmap, prop_k));
            if (pv.len > 0) {
                if (px := ugEvalCssLengthExpr(uctx, pv, null, font_size, null)) {
                    if (is_horiz) {
                        if (px > total) total = px;
                    } else {
                        total += px;
                    }
                }
            }
        }
    }
    return total;
}

fn ugIsQuirksOrLimitedQuirks(uctx: UgCtx, element: JSValue): bool {
    let doc = ugGetPropStr(uctx.ctx, element, "ownerDocument");
    if (!ugIsValidObj(doc)) {
        JS_FreeValue(uctx.ctx, doc);
        doc = ugGetPropStr(uctx.ctx, uctx.global_obj, "document");
    }
    defer JS_FreeValue(uctx.ctx, doc);
    if (!ugIsValidObj(doc)) return false;

    const cm = ugGetStrProp(uctx, doc, "compatMode");
    if (std.mem.eql(u8, cm, "BackCompat")) return true;

    const reopen_dt = ugGetPropStr(uctx.ctx, doc, "_reopenDoctype");
    defer JS_FreeValue(uctx.ctx, reopen_dt);
    let doc_dt = jsNull();
    defer JS_FreeValue(uctx.ctx, doc_dt);
    let dt = reopen_dt;
    if (!ugIsValidObj(dt)) {
        doc_dt = ugGetPropStr(uctx.ctx, doc, "doctype");
        dt = doc_dt;
    }
    if (!ugIsValidObj(dt)) return false;

    const pub_id_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugGetStrProp(uctx, dt, "publicId")));
    if (pub_id_raw.len == 0) return false;
    if ((pub_id_raw.len >= 32 && std.mem.eql(u8, pub_id_raw[0..32], "-//w3c//dtd xhtml 1.0 frameset//")) ||
        (pub_id_raw.len >= 36 && std.mem.eql(u8, pub_id_raw[0..36], "-//w3c//dtd xhtml 1.0 transitional//"))) {
        return true;
    }
    if ((pub_id_raw.len >= 32 && std.mem.eql(u8, pub_id_raw[0..32], "-//w3c//dtd html 4.01 frameset//")) ||
        (pub_id_raw.len >= 36 && std.mem.eql(u8, pub_id_raw[0..36], "-//w3c//dtd html 4.01 transitional//"))) {
        const sys_id = ugTrim(ugGetStrProp(uctx, dt, "systemId"));
        if (sys_id.len > 0) return true;
    }
    return false;
}

fn ugGetChildDisplayLow(uctx: UgCtx, child: JSValue): []const u8 {
    const nat = ugTrim(ugGetComputedPropNative(uctx, child, "display"));
    if (nat.len > 0) return ugToLowerAlloc(uctx.alloc, nat);
    const c_map = ugCollectRawComputedMapReadonly(uctx, child, "");
    defer JS_FreeValue(uctx.ctx, c_map);
    let disp = ugMapGetStr(uctx, c_map, "display");
    if (disp.len == 0) disp = ugGetDefaultDisplay(uctx, child);
    return ugToLowerAlloc(uctx.alloc, ugTrim(disp));
}

fn ugIsInlineDisplayLow(disp_low: []const u8): bool {
    return std.mem.eql(u8, disp_low, "inline") ||
        std.mem.eql(u8, disp_low, "inline-block") ||
        std.mem.eql(u8, disp_low, "inline-flex") ||
        std.mem.eql(u8, disp_low, "inline-grid") ||
        std.mem.eql(u8, disp_low, "inline-table") ||
        std.mem.eql(u8, disp_low, "ruby");
}

fn ugComputeElLineHeightPx(uctx: UgCtx, raw_map: JSValue, element: JSValue, font_size: f64): f64 {
    let lh_px = ugNormalLineHeightPxForEl(uctx, element, font_size);
    const lh_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "line-height")));
    if (lh_raw.len > 0 && !std.mem.eql(u8, lh_raw, "normal")) {
        let parsed_num = false;
        if (nu := ugParseNumberPrefix(lh_raw, 0)) {
            if (nu.end_pos == lh_raw.len && nu.unit.len == 0) {
                lh_px = nu.num * font_size;
                parsed_num = true;
            }
        }
        if (!parsed_num) {
            if (lp := ugEvalCssLengthExpr(uctx, lh_raw, font_size, font_size, null)) {
                if (lp > 0.0) lh_px = lp;
            }
        }
    }
    return lh_px;
}

fn ugBorderSideWidthPx(uctx: UgCtx, raw: []const u8, font_size: f64): f64 {
    const low = ugToLowerAlloc(uctx.alloc, ugTrim(raw));
    if (low.len == 0 || std.mem.eql(u8, low, "medium")) return 3.0;
    if (std.mem.eql(u8, low, "thin")) return 1.0;
    if (std.mem.eql(u8, low, "thick")) return 5.0;
    return ugEvalCssLengthExpr(uctx, low, font_size, font_size, null) ?? 0.0;
}

fn ugMapHasHorizBox(uctx: UgCtx, c_map: JSValue, font_size: f64, include_margin: bool): bool {
    const pl = ugEvalCssLengthExpr(uctx, ugTrim(ugMapGetStr(uctx, c_map, "padding-left")), font_size, font_size, null) ?? 0.0;
    const pr = ugEvalCssLengthExpr(uctx, ugTrim(ugMapGetStr(uctx, c_map, "padding-right")), font_size, font_size, null) ?? 0.0;
    if (pl > 0.0 || pr > 0.0) return true;

    const bls = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, c_map, "border-left-style")));
    if (bls.len > 0 && !std.mem.eql(u8, bls, "none") && !std.mem.eql(u8, bls, "hidden")) {
        const blw = ugBorderSideWidthPx(uctx, ugMapGetStr(uctx, c_map, "border-left-width"), font_size);
        if (blw > 0.0) return true;
    }
    const brs = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, c_map, "border-right-style")));
    if (brs.len > 0 && !std.mem.eql(u8, brs, "none") && !std.mem.eql(u8, brs, "hidden")) {
        const brw = ugBorderSideWidthPx(uctx, ugMapGetStr(uctx, c_map, "border-right-width"), font_size);
        if (brw > 0.0) return true;
    }
    if (include_margin) {
        const ml = ugEvalCssLengthExpr(uctx, ugTrim(ugMapGetStr(uctx, c_map, "margin-left")), font_size, font_size, null) ?? 0.0;
        const mr = ugEvalCssLengthExpr(uctx, ugTrim(ugMapGetStr(uctx, c_map, "margin-right")), font_size, font_size, null) ?? 0.0;
        if (ml != 0.0 || mr != 0.0) return true;
    }
    return false;
}

fn ugElHasHorizBox(uctx: UgCtx, el: JSValue, font_size: f64, include_margin: bool): bool {
    const c_map = ugCollectRawComputedMapReadonly(uctx, el, "");
    defer JS_FreeValue(uctx.ctx, c_map);
    return ugMapHasHorizBox(uctx, c_map, font_size, include_margin);
}

fn ugComputePseudoInlineLineHeightPx(uctx: UgCtx, element: JSValue, font_size: f64, include_margin: bool): f64 {
    let max_lh: f64 = 0.0;
    const pseudos: [2][]const u8 = [ "::before", "::after" ];
    for (ps of pseudos) {
        const pmap = ugCollectRawComputedMapReadonly(uctx, element, ps);
        defer JS_FreeValue(uctx.ctx, pmap);
        const cont = ugTrim(ugMapGetStr(uctx, pmap, "content"));
        if (cont.len == 0 || ugEqlIgnoreCase(cont, "none") || ugEqlIgnoreCase(cont, "normal")) continue;
        const pdisp = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, pmap, "display")));
        if (std.mem.eql(u8, pdisp, "none")) continue;
        const pv = ugTrim(ugMapGetStr(uctx, pmap, "height"));
        if (pv.len > 0 && !ugEqlIgnoreCase(pv, "auto")) {
            if (px := ugEvalCssLengthExpr(uctx, pv, null, font_size, null)) {
                if (px > 0.0) continue;
            }
        }
        let p_fs: f64 = font_size;
        const p_fs_raw = ugTrim(ugMapGetStr(uctx, pmap, "font-size"));
        if (p_fs_raw.len > 0) {
            if (fs_v := ugEvalCssLengthExpr(uctx, p_fs_raw, font_size, font_size, null)) {
                if (fs_v > 0.0 && !std.math.isNan(fs_v)) p_fs = fs_v;
            }
        }
        const cont_empty = std.mem.eql(u8, cont, "\"\"") || std.mem.eql(u8, cont, "''");
        if (!cont_empty || ugMapHasHorizBox(uctx, pmap, p_fs, include_margin)) {
            const ps_lh = ugComputeElLineHeightPx(uctx, pmap, element, p_fs);
            if (ps_lh > max_lh) max_lh = ps_lh;
        }
    }
    return max_lh;
}

fn ugIsQuirksModeOnly(uctx: UgCtx, element: JSValue): bool {
    let doc = ugGetPropStr(uctx.ctx, element, "ownerDocument");
    if (!ugIsValidObj(doc)) {
        JS_FreeValue(uctx.ctx, doc);
        doc = ugGetPropStr(uctx.ctx, uctx.global_obj, "document");
    }
    defer JS_FreeValue(uctx.ctx, doc);
    if (!ugIsValidObj(doc)) return false;
    const cm = ugGetStrProp(uctx, doc, "compatMode");
    return std.mem.eql(u8, cm, "BackCompat");
}

fn ugIsAutoOrDefaultHeight(h_raw: []const u8): bool {
    return h_raw.len == 0 ||
        std.mem.eql(u8, h_raw, "auto") ||
        std.mem.eql(u8, h_raw, "initial") ||
        std.mem.eql(u8, h_raw, "unset") ||
        std.mem.eql(u8, h_raw, "revert") ||
        std.mem.eql(u8, h_raw, "revert-layer");
}

fn ugIsPurePercentageStr(s_raw: []const u8): bool {
    const s = ugTrim(s_raw);
    if (s.len < 2 || s[s.len - 1] != '%') return false;
    if (nu := ugParseNumberPrefix(s, 0)) {
        return nu.end_pos == s.len && std.mem.eql(u8, nu.unit, "%");
    }
    return false;
}

fn ugGetBorderWidthForQuirk(uctx: UgCtx, raw_map: JSValue, side: []const u8, font_size: f64, cb_w: f64): f64 {
    const style_prop = if (std.mem.eql(u8, side, "top")) "border-top-style" else "border-bottom-style";
    const width_prop = if (std.mem.eql(u8, side, "top")) "border-top-width" else "border-bottom-width";
    const st = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, style_prop)));
    if (st.len == 0 || std.mem.eql(u8, st, "none") || std.mem.eql(u8, st, "hidden")) return 0.0;
    const w_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, width_prop)));
    if (w_raw.len == 0 || std.mem.eql(u8, w_raw, "0") || std.mem.eql(u8, w_raw, "0px")) return 0.0;
    if (std.mem.eql(u8, w_raw, "thin")) return 1.0;
    if (std.mem.eql(u8, w_raw, "medium")) return 3.0;
    if (std.mem.eql(u8, w_raw, "thick")) return 5.0;
    if (v := ugEvalCssLengthExpr(uctx, w_raw, cb_w, font_size, null)) {
        if (!std.math.isNan(v) && v > 0.0) return v;
    }
    return 0.0;
}

fn ugGetBoxPropPxForQuirk(uctx: UgCtx, raw_map: JSValue, prop: []const u8, font_size: f64, cb_w: f64): f64 {
    const v_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, prop)));
    if (v_raw.len == 0 || std.mem.eql(u8, v_raw, "auto")) return 0.0;
    if (v := ugEvalCssLengthExpr(uctx, v_raw, cb_w, font_size, null)) {
        if (!std.math.isNan(v)) return v;
    }
    return 0.0;
}

fn ugGetElVertBoxLossPx(uctx: UgCtx, raw_map: JSValue, font_size: f64, cb_w: f64): f64 {
    const mt = ugGetBoxPropPxForQuirk(uctx, raw_map, "margin-top", font_size, cb_w);
    const mb = ugGetBoxPropPxForQuirk(uctx, raw_map, "margin-bottom", font_size, cb_w);
    const pt = @max(0.0, ugGetBoxPropPxForQuirk(uctx, raw_map, "padding-top", font_size, cb_w));
    const pb = @max(0.0, ugGetBoxPropPxForQuirk(uctx, raw_map, "padding-bottom", font_size, cb_w));
    const bt = ugGetBorderWidthForQuirk(uctx, raw_map, "top", font_size, cb_w);
    const bb = ugGetBorderWidthForQuirk(uctx, raw_map, "bottom", font_size, cb_w);
    return mt + mb + pt + pb + bt + bb;
}

fn ugResolveQuirksPctCbHeight(uctx: UgCtx, start_el: JSValue, depth: i32, vw: f64, vh: f64): f64 {
    let doc = ugGetPropStr(uctx.ctx, start_el, "ownerDocument");
    if (!ugIsValidObj(doc)) {
        JS_FreeValue(uctx.ctx, doc);
        doc = ugGetPropStr(uctx.ctx, uctx.global_obj, "document");
    }
    defer JS_FreeValue(uctx.ctx, doc);
    const doc_el = if (ugIsValidObj(doc)) ugGetPropStr(uctx.ctx, doc, "documentElement") else jsNull();
    defer JS_FreeValue(uctx.ctx, doc_el);

    let subtract: f64 = 0.0;
    let cur = ugGetParentElOrNode(uctx.ctx, start_el);
    let steps: i32 = 0;
    while (ugIsValidObj(cur) && ugGetIntProp(uctx.ctx, cur, "nodeType", 0) == 1 && steps < 64) {
        steps += 1;
        const c_map = ugCollectRawComputedMapReadonly(uctx, cur, "");
        const c_bs = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, c_map, "block-size")));
        const c_h = if (c_bs.len > 0) c_bs else ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, c_map, "height")));
        const c_pos = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, c_map, "position")));
        let c_disp = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, c_map, "display")));
        if (c_disp.len == 0) c_disp = ugToLowerAlloc(uctx.alloc, ugTrim(ugGetDefaultDisplay(uctx, cur)));
        let c_fs: f64 = 16.0;
        const c_fs_raw = ugTrim(ugMapGetStr(uctx, c_map, "font-size"));
        if (c_fs_raw.len > 0) {
            if (fs_v := ugEvalCssLengthExpr(uctx, c_fs_raw, 16.0, 16.0, null)) {
                if (fs_v > 0.0 && !std.math.isNan(fs_v)) c_fs = fs_v;
            }
        }

        if (!ugIsAutoOrDefaultHeight(c_h)) {
            const cur_used = ugComputeElementUsedHeightPx(uctx, cur, depth + 1, true);
            JS_FreeValue(uctx.ctx, c_map);
            JS_FreeValue(uctx.ctx, cur);
            return @max(0.0, cur_used - subtract);
        }

        if (std.mem.eql(u8, c_pos, "absolute") || std.mem.eql(u8, c_pos, "fixed")) {
            JS_FreeValue(uctx.ctx, c_map);
            JS_FreeValue(uctx.ctx, cur);
            return 0.0;
        }
        if (std.mem.eql(u8, c_disp, "flex") || std.mem.eql(u8, c_disp, "inline-flex") ||
            std.mem.eql(u8, c_disp, "grid") || std.mem.eql(u8, c_disp, "inline-grid")) {
            JS_FreeValue(uctx.ctx, c_map);
            JS_FreeValue(uctx.ctx, cur);
            return 0.0;
        }

        const is_doc_el = ugIsValidObj(doc_el) && ugSameJsValue(cur, doc_el);
        const cur_tag = ugGetElTagLower(uctx, cur);
        if (std.mem.eql(u8, cur_tag, "body") && !is_doc_el) {
            const cur_ns = ugGetStrProp(uctx, cur, "namespaceURI");
            const cur_ln = ugGetStrProp(uctx, cur, "localName");
            const is_html_ns = std.mem.eql(u8, cur_ns, "http://www.w3.org/1999/xhtml");
            const is_exact_body = if (cur_ln.len > 0) std.mem.eql(u8, cur_ln, "body") else true;
            const cur_par = ugGetParentElOrNode(uctx.ctx, cur);
            const par_is_doc_el = ugIsValidObj(doc_el) && ugIsValidObj(cur_par) && ugSameJsValue(cur_par, doc_el);
            JS_FreeValue(uctx.ctx, cur_par);
            if (!par_is_doc_el || !is_html_ns || !is_exact_body) {
                JS_FreeValue(uctx.ctx, c_map);
                JS_FreeValue(uctx.ctx, cur);
                return @max(0.0, vh);
            }
        }
        let step_loss: f64 = 0.0;
        if (is_doc_el || !std.mem.eql(u8, c_disp, "inline")) {
            step_loss = ugGetElVertBoxLossPx(uctx, c_map, c_fs, vw);
            subtract += step_loss;
        }
        JS_FreeValue(uctx.ctx, c_map);
        const nxt = ugGetParentElOrNode(uctx.ctx, cur);
        JS_FreeValue(uctx.ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(uctx.ctx, cur);
    return @max(0.0, vh - subtract);
}

fn ugInlineReplacedVertBoxExtraPx(uctx: UgCtx, el: JSValue, font_size: f64, cb_w: f64): f64 {
    const c_map = ugCollectRawComputedMapReadonly(uctx, el, "");
    defer JS_FreeValue(uctx.ctx, c_map);
    const mt = ugGetBoxPropPxForQuirk(uctx, c_map, "margin-top", font_size, cb_w);
    const mb = ugGetBoxPropPxForQuirk(uctx, c_map, "margin-bottom", font_size, cb_w);
    const box_sizing = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, c_map, "box-sizing")));
    if (std.mem.eql(u8, box_sizing, "border-box")) {
        return mt + mb;
    }
    const pt = @max(0.0, ugGetBoxPropPxForQuirk(uctx, c_map, "padding-top", font_size, cb_w));
    const pb = @max(0.0, ugGetBoxPropPxForQuirk(uctx, c_map, "padding-bottom", font_size, cb_w));
    const bt = ugGetBorderWidthForQuirk(uctx, c_map, "top", font_size, cb_w);
    const bb = ugGetBorderWidthForQuirk(uctx, c_map, "bottom", font_size, cb_w);
    return mt + mb + pt + pb + bt + bb;
}

fn ugIsReplacedInlineTag(ctag: []const u8, cdisp: []const u8): bool {
    return std.mem.eql(u8, ctag, "img") ||
        std.mem.eql(u8, ctag, "iframe") ||
        std.mem.eql(u8, ctag, "svg") ||
        std.mem.eql(u8, ctag, "canvas") ||
        std.mem.eql(u8, ctag, "video") ||
        std.mem.eql(u8, ctag, "object") ||
        std.mem.eql(u8, ctag, "embed") ||
        std.mem.eql(u8, ctag, "input") ||
        std.mem.eql(u8, ctag, "select") ||
        std.mem.eql(u8, ctag, "textarea") ||
        !std.mem.eql(u8, cdisp, "inline");
}

fn ugParseBorderSpacingY(uctx: UgCtx, raw_map: JSValue, font_size: f64): f64 {
    const raw = ugTrim(ugMapGetStr(uctx, raw_map, "border-spacing"));
    if (raw.len == 0) return 2.0;
    const sp = std.mem.indexOfAny(u8, raw, " \t");
    if (sp_idx := sp) {
        const y_part = ugTrim(raw[sp_idx + 1 ..]);
        if (y_part.len > 0) {
            if (vy := ugEvalCssLengthExpr(uctx, y_part, font_size, font_size, null)) {
                if (!std.math.isNan(vy) && vy >= 0.0) return vy;
            }
        }
        const x_part = ugTrim(raw[0..sp_idx]);
        if (vx := ugEvalCssLengthExpr(uctx, x_part, font_size, font_size, null)) {
            if (!std.math.isNan(vx) && vx >= 0.0) return vx;
        }
        return 2.0;
    }
    if (v := ugEvalCssLengthExpr(uctx, raw, font_size, font_size, null)) {
        if (!std.math.isNan(v) && v >= 0.0) return v;
    }
    return 2.0;
}

fn ugComputeTableRowHeightPx(uctx: UgCtx, tr_el: JSValue, depth: i32, collapsed: bool, parent_fs: f64): f64 {
    const cn_arr = ugGetPropStr(uctx.ctx, tr_el, "childNodes");
    defer JS_FreeValue(uctx.ctx, cn_arr);
    if (!ugIsValidObj(cn_arr)) return 0.0;
    const cn_len = ugGetIntProp(uctx.ctx, cn_arr, "length", 0);
    let max_h: f64 = 0.0;
    let ci: i32 = 0;
    while (ci < cn_len) : (ci += 1) {
        const cn = JS_GetPropertyUint32(uctx.ctx, cn_arr, @as(u32, @intCast(ci)));
        defer JS_FreeValue(uctx.ctx, cn);
        if (ugGetIntProp(uctx.ctx, cn, "nodeType", 0) != 1) continue;
        const ctag = ugGetElTagLower(uctx, cn);
        if (!std.mem.eql(u8, ctag, "td") && !std.mem.eql(u8, ctag, "th")) continue;
        const ch_h = ugComputeElementUsedHeightPx(uctx, cn, depth + 1, false);
        const c_map = ugCollectRawComputedMapReadonly(uctx, cn, "");
        defer JS_FreeValue(uctx.ctx, c_map);
        const pt_raw = ugTrim(ugMapGetStr(uctx, c_map, "padding-top"));
        const pb_raw = ugTrim(ugMapGetStr(uctx, c_map, "padding-bottom"));
        const pt: f64 = if (pt_raw.len == 0) 1.0 else @max(0.0, ugGetBoxPropPxForQuirk(uctx, c_map, "padding-top", parent_fs, 0.0));
        const pb: f64 = if (pb_raw.len == 0) 1.0 else @max(0.0, ugGetBoxPropPxForQuirk(uctx, c_map, "padding-bottom", parent_fs, 0.0));
        let bt: f64 = 0.0;
        let bb: f64 = 0.0;
        if (!collapsed) {
            bt = ugGetBorderWidthForQuirk(uctx, c_map, "top", parent_fs, 0.0);
            bb = ugGetBorderWidthForQuirk(uctx, c_map, "bottom", parent_fs, 0.0);
        }
        const total_cell_h = ch_h + pt + pb + bt + bb;
        if (total_cell_h > max_h) max_h = total_cell_h;
    }
    return max_h;
}

fn ugComputeAutoTableHeightPx(uctx: UgCtx, table_el: JSValue, raw_map: JSValue, font_size: f64, depth: i32): f64 {
    const bc = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "border-collapse")));
    const collapsed = std.mem.eql(u8, bc, "collapse");
    const bs_y: f64 = if (collapsed) 0.0 else ugParseBorderSpacingY(uctx, raw_map, font_size);
    const cn_arr = ugGetPropStr(uctx.ctx, table_el, "childNodes");
    defer JS_FreeValue(uctx.ctx, cn_arr);
    if (!ugIsValidObj(cn_arr)) return 0.0;
    const cn_len = ugGetIntProp(uctx.ctx, cn_arr, "length", 0);
    let sum: f64 = 0.0;
    let row_count: i32 = 0;
    let ci: i32 = 0;
    while (ci < cn_len) : (ci += 1) {
        const cn = JS_GetPropertyUint32(uctx.ctx, cn_arr, @as(u32, @intCast(ci)));
        defer JS_FreeValue(uctx.ctx, cn);
        if (ugGetIntProp(uctx.ctx, cn, "nodeType", 0) != 1) continue;
        const ctag = ugGetElTagLower(uctx, cn);
        if (std.mem.eql(u8, ctag, "tr")) {
            sum += ugComputeTableRowHeightPx(uctx, cn, depth + 1, collapsed, font_size);
            row_count += 1;
        } else if (std.mem.eql(u8, ctag, "tbody") || std.mem.eql(u8, ctag, "thead") || std.mem.eql(u8, ctag, "tfoot")) {
            const g_arr = ugGetPropStr(uctx.ctx, cn, "childNodes");
            defer JS_FreeValue(uctx.ctx, g_arr);
            if (ugIsValidObj(g_arr)) {
                const g_len = ugGetIntProp(uctx.ctx, g_arr, "length", 0);
                let gi: i32 = 0;
                while (gi < g_len) : (gi += 1) {
                    const gn = JS_GetPropertyUint32(uctx.ctx, g_arr, @as(u32, @intCast(gi)));
                    defer JS_FreeValue(uctx.ctx, gn);
                    if (ugGetIntProp(uctx.ctx, gn, "nodeType", 0) != 1) continue;
                    const gtag = ugGetElTagLower(uctx, gn);
                    if (std.mem.eql(u8, gtag, "tr")) {
                        sum += ugComputeTableRowHeightPx(uctx, gn, depth + 2, collapsed, font_size);
                        row_count += 1;
                    }
                }
            }
        }
    }
    if (row_count > 0 && !collapsed) {
        sum += @as(f64, @floatFromInt(row_count + 1)) * bs_y;
    }
    return sum;
}

fn ugComputeElementUsedHeightPx(uctx: UgCtx, element: JSValue, depth: i32, from_parent_walk: bool): f64 {
    if (!ugIsValidObj(element) || depth > 24 || ugGetIntProp(uctx.ctx, element, "nodeType", 0) != 1) {
        if (depth > 24) ug_used_geom_no_cache = true;
        return ugGetViewportMetrics(uctx, element).vh;
    }

    ugEnsureCachesInit();
    const kind: u8 = if (from_parent_walk) 2 else 1;
    const el_nid = ugGetIntProp(uctx.ctx, element, "_nid", 0);
    const el_u64: u64 = unsafe { element.u.uint64 };
    const idx = ugUsedGeomCacheIdx(el_u64, el_nid, kind);
    let ep = UgCacheEpoch{
        ctx_ptr: 0,
        dom_epoch: -1.0,
        cssom_epoch: -1.0,
        glob_iw: -1.0,
        glob_ih: -1.0,
    };
    if (!ug_in_root_wm) {
        ep = ugReadCacheEpoch(uctx);
        const slot = ug_used_geom_cache[idx];
        if (slot.ctx_ptr == ep.ctx_ptr &&
            slot.el_nid == el_nid &&
            slot.el_u64 == el_u64 &&
            slot.dom_epoch == ep.dom_epoch &&
            slot.cssom_epoch == ep.cssom_epoch &&
            slot.glob_iw == ep.glob_iw &&
            slot.glob_ih == ep.glob_ih &&
            slot.kind == kind)
        {
            return slot.val;
        }
    }

    const prev_no_cache = ug_used_geom_no_cache;
    ug_used_geom_no_cache = false;
    const vh = ugGetViewportMetrics(uctx, element).vh;
    const res = ugComputeElementUsedHeightPxCore(uctx, element, depth, from_parent_walk, vh);
    const my_no_cache = ug_used_geom_no_cache;
    ug_used_geom_no_cache = prev_no_cache || my_no_cache;

    if (!my_no_cache && !ug_in_root_wm && ep.ctx_ptr != 0 && !std.math.isNan(res)) {
        ug_used_geom_cache[idx] = UgUsedGeomCacheSlot{
            ctx_ptr: ep.ctx_ptr,
            el_nid: el_nid,
            el_u64: el_u64,
            dom_epoch: ep.dom_epoch,
            cssom_epoch: ep.cssom_epoch,
            glob_iw: ep.glob_iw,
            glob_ih: ep.glob_ih,
            kind: kind,
            val: res,
        };
    }
    return res;
}

fn ugComputeElementUsedHeightPxCore(uctx: UgCtx, element: JSValue, depth: i32, from_parent_walk: bool, vh: f64): f64 {
    const prev_active = ugSetActiveComputedEl(uctx, element);
    defer ugRestoreActiveComputedEl(uctx, prev_active);

    const map_res = ugCollectUsedSizeMapForReadEx(uctx, element);
    if (map_res.has_anim) ug_used_geom_no_cache = true;
    const raw_map = map_res.map;
    defer JS_FreeValue(uctx.ctx, raw_map);

    let fs_raw = ugMapGetStr(uctx, raw_map, "font-size");
    if (fs_raw.len == 0) fs_raw = "16px";
    let font_size: f64 = 16.0;
    if (fs_v := ugEvalCssLengthExpr(uctx, fs_raw, 16.0, 16.0, null)) {
        if (fs_v != 0.0 && !std.math.isNan(fs_v)) font_size = fs_v;
    }

    const bs = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "block-size")));
    let h_raw = if (bs.len > 0) bs else ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "height")));
    if (h_raw.len == 0 ||
        std.mem.eql(u8, h_raw, "initial") ||
        std.mem.eql(u8, h_raw, "unset") ||
        std.mem.eql(u8, h_raw, "revert") ||
        std.mem.eql(u8, h_raw, "revert-layer")) {
        h_raw = "auto";
    }

    if (!from_parent_walk) {
        let pos_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "position")));
        if (pos_raw.len == 0) pos_raw = "static";
        const parent_el = ugGetParentElOrNode(uctx.ctx, element);
        defer JS_FreeValue(uctx.ctx, parent_el);
        const is_col_flex_item = !std.mem.eql(u8, pos_raw, "absolute") && !std.mem.eql(u8, pos_raw, "fixed") &&
            ugIsColFlexContainer(uctx, parent_el);
        if (is_col_flex_item) {
            const cb_h = if (ugIsValidObj(parent_el) && ugGetIntProp(uctx.ctx, parent_el, "nodeType", 0) == 1)
                ugComputeElementUsedHeightPx(uctx, parent_el, depth + 1, true)
            else
                vh;

            let lh_px = ugNormalLineHeightPxForEl(uctx, element, font_size);
            const lh_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "line-height")));
            if (lh_raw.len > 0 && !std.mem.eql(u8, lh_raw, "normal")) {
                let parsed_num = false;
                if (nu := ugParseNumberPrefix(lh_raw, 0)) {
                    if (nu.end_pos == lh_raw.len && nu.unit.len == 0) {
                        lh_px = nu.num * font_size;
                        parsed_num = true;
                    }
                }
                if (!parsed_num) {
                    if (lp := ugEvalCssLengthExpr(uctx, lh_raw, font_size, font_size, null)) {
                        if (lp > 0.0) lh_px = lp;
                    }
                }
            }

            let fb_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "flex-basis")));
            if (fb_raw.len == 0 ||
                std.mem.eql(u8, fb_raw, "initial") ||
                std.mem.eql(u8, fb_raw, "unset") ||
                std.mem.eql(u8, fb_raw, "revert") ||
                std.mem.eql(u8, fb_raw, "revert-layer")) {
                fb_raw = "auto";
            }
            const fg_raw = ugTrim(ugMapGetStr(uctx, raw_map, "flex-grow"));
            const fsh_raw = ugTrim(ugMapGetStr(uctx, raw_map, "flex-shrink"));
            const fg_val = if (fg_raw.len > 0) (std.fmt.parseFloat(f64, fg_raw) catch 0.0) else 0.0;
            const fsh_val = if (fsh_raw.len > 0) (std.fmt.parseFloat(f64, fsh_raw) catch 1.0) else 1.0;
            const flex_fixed = (@abs(fg_val) < 1e-9) && (@abs(fsh_val) < 1e-9);

            const el_tag = ugGetElTagLower(uctx, element);
            const intr_h = ugMeasureElementIntrinsicH(uctx, element, raw_map, font_size, lh_px, depth);

            let height_resolved: f64 = cb_h;
            if (std.mem.eql(u8, el_tag, "img") && (std.mem.eql(u8, h_raw, "auto") || h_raw.len == 0)) {
                height_resolved = ugGetF64Prop(uctx.ctx, element, "naturalHeight") ?? 0.0;
                if (std.math.isNan(height_resolved)) height_resolved = 0.0;
            } else if (std.mem.eql(u8, h_raw, "auto")) {
                height_resolved = if (flex_fixed && intr_h > 0.0) intr_h else cb_h;
            } else if (std.mem.eql(u8, h_raw, "min-content") || std.mem.eql(u8, h_raw, "max-content") || std.mem.eql(u8, h_raw, "fit-content") || std.mem.eql(u8, h_raw, "content")) {
                height_resolved = intr_h;
            } else if (std.mem.eql(u8, h_raw, "stretch")) {
                height_resolved = cb_h;
            } else if (h_raw.len >= 12 && ugStartsWithIgnoreCase(h_raw, "calc-size(")) {
                const auto_b = if (intr_h > 0.0) intr_h else cb_h;
                height_resolved = ugEvalCalcSizeHeightPx(uctx, element, raw_map, h_raw, cb_h, font_size, lh_px, auto_b, depth) ?? cb_h;
            } else {
                height_resolved = ugEvalCssLengthExpr(uctx, h_raw, cb_h, font_size, lh_px) ?? cb_h;
            }

            let h: f64 = height_resolved;
            if (flex_fixed && !std.mem.eql(u8, fb_raw, "auto")) {
                if (fb_raw.len >= 12 && ugStartsWithIgnoreCase(fb_raw, "calc-size(")) {
                    h = ugEvalCalcSizeHeightPx(uctx, element, raw_map, fb_raw, cb_h, font_size, lh_px, height_resolved, depth) ?? height_resolved;
                } else if (std.mem.eql(u8, fb_raw, "min-content") || std.mem.eql(u8, fb_raw, "max-content") || std.mem.eql(u8, fb_raw, "content") || std.mem.eql(u8, fb_raw, "fit-content")) {
                    h = intr_h;
                } else if (std.mem.eql(u8, fb_raw, "stretch")) {
                    h = cb_h;
                } else {
                    h = ugEvalCssLengthExpr(uctx, fb_raw, cb_h, font_size, lh_px) ?? height_resolved;
                }
            }

            const max_h_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "max-height")));
            if (max_h_raw.len > 0 && !std.mem.eql(u8, max_h_raw, "none") && !ugHasAnchorFn(max_h_raw)) {
                if (max_h := ugEvalCssLengthExpr(uctx, max_h_raw, cb_h, font_size, null)) {
                    if (h > max_h) h = max_h;
                }
            }
            const min_h_raw = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "min-height")));
            if (min_h_raw.len > 0 && !std.mem.eql(u8, min_h_raw, "auto") && !ugHasAnchorFn(min_h_raw)) {
                if (min_h := ugEvalCssLengthExpr(uctx, min_h_raw, cb_h, font_size, null)) {
                    if (h < min_h) h = min_h;
                }
            }
            return @max(0.0, h);
        }
    }

    if (std.mem.eql(u8, h_raw, "stretch")) {
        const parent_el = ugGetParentElOrNode(uctx.ctx, element);
        defer JS_FreeValue(uctx.ctx, parent_el);
        return if (ugIsValidObj(parent_el) && ugGetIntProp(uctx.ctx, parent_el, "nodeType", 0) == 1)
            ugComputeElementUsedHeightPx(uctx, parent_el, depth + 1, true)
        else
            vh;
    }

    if (h_raw.len > 0 &&
        !std.mem.eql(u8, h_raw, "auto") &&
        !std.mem.eql(u8, h_raw, "min-content") &&
        !std.mem.eql(u8, h_raw, "max-content") &&
        !std.mem.eql(u8, h_raw, "fit-content")) {
        let cb_h: f64 = 0.0;
        let fall_through_auto = false;
        if (std.mem.indexOfScalar(u8, h_raw, '%') != null) {
            const vp_m = ugGetViewportMetrics(uctx, element);
            const pos_self = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "position")));
            if (std.mem.eql(u8, pos_self, "fixed")) {
                cb_h = vp_m.vh;
            } else if (std.mem.eql(u8, pos_self, "absolute")) {
                let anc = ugGetParentElOrNode(uctx.ctx, element);
                let found_cb = false;
                let a_steps: i32 = 0;
                while (ugIsValidObj(anc) && ugGetIntProp(uctx.ctx, anc, "nodeType", 0) == 1 && a_steps < 64) {
                    a_steps += 1;
                    const a_pos = ugGetSinglePropFast(uctx, anc, "position");
                    if (a_pos.len > 0 && !std.mem.eql(u8, a_pos, "static")) {
                        cb_h = ugComputeElementUsedHeightPx(uctx, anc, depth + 1, true);
                        found_cb = true;
                        JS_FreeValue(uctx.ctx, anc);
                        break;
                    }
                    const nxt = ugGetParentElOrNode(uctx.ctx, anc);
                    JS_FreeValue(uctx.ctx, anc);
                    anc = nxt;
                }
                if (!found_cb) {
                    JS_FreeValue(uctx.ctx, anc);
                    cb_h = vp_m.vh;
                }
            } else if (ugIsQuirksModeOnly(uctx, element) && ugIsPurePercentageStr(h_raw)) {
                cb_h = ugResolveQuirksPctCbHeight(uctx, element, depth, vp_m.vw, vp_m.vh);
            } else {
                const parent_el = ugGetParentElOrNode(uctx.ctx, element);
                defer JS_FreeValue(uctx.ctx, parent_el);
                if (ugIsValidObj(parent_el) && ugGetIntProp(uctx.ctx, parent_el, "nodeType", 0) == 1) {
                    const p_map = ugCollectRawComputedMapReadonly(uctx, parent_el, "");
                    const p_bs = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, p_map, "block-size")));
                    const p_h = if (p_bs.len > 0) p_bs else ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, p_map, "height")));
                    JS_FreeValue(uctx.ctx, p_map);
                    if (ugIsAutoOrDefaultHeight(p_h)) {
                        fall_through_auto = true;
                    } else {
                        cb_h = ugComputeElementUsedHeightPx(uctx, parent_el, depth + 1, true);
                    }
                } else {
                    cb_h = vp_m.vh;
                }
            }
        }
        if (!fall_through_auto) {
            if (h := ugEvalCssLengthExpr(uctx, h_raw, cb_h, font_size, null)) {
                return @max(0.0, h);
            }
        }
    }

    const tag = ugGetElTagLower(uctx, element);
    if (from_parent_walk) {
        if (std.mem.eql(u8, tag, "html")) return vh;
        if (std.mem.eql(u8, tag, "body") && ugIsQuirksModeOnly(uctx, element)) return vh;
        return 0.0;
    }
    if (std.mem.eql(u8, tag, "img")) {
        const nh = ugGetF64Prop(uctx.ctx, element, "naturalHeight") ?? 0.0;
        return if (std.math.isNan(nh)) 0.0 else nh;
    }
    if (std.mem.eql(u8, tag, "table")) {
        return ugComputeAutoTableHeightPx(uctx, element, raw_map, font_size, depth);
    }

    const pseudo_sum: f64 = ugMeasurePseudoAxisPx(uctx, element, false, font_size);
    const is_quirks_ctx = ugIsQuirksOrLimitedQuirks(uctx, element);
    const pseudo_lh: f64 = ugComputePseudoInlineLineHeightPx(uctx, element, font_size, !is_quirks_ctx);
    let sum: f64 = pseudo_sum;
    const cn_arr = ugGetPropStr(uctx.ctx, element, "childNodes");
    defer JS_FreeValue(uctx.ctx, cn_arr);
    if (ugIsValidObj(cn_arr)) {
        const cn_len = ugGetIntProp(uctx.ctx, cn_arr, "length", 0);
        let has_non_ws_text = false;
        let has_br = false;
        let has_elem = false;
        let ci: i32 = 0;
        while (ci < cn_len) : (ci += 1) {
            const cn = JS_GetPropertyUint32(uctx.ctx, cn_arr, @as(u32, @intCast(ci)));
            defer JS_FreeValue(uctx.ctx, cn);
            const nt = ugGetIntProp(uctx.ctx, cn, "nodeType", 0);
            if (nt == 3) {
                const txt = ugGetStrProp(uctx, cn, "nodeValue");
                if (ugHasNonAsciiWs(txt)) has_non_ws_text = true;
            } else if (nt == 1) {
                has_elem = true;
                const ctag = ugGetElTagLower(uctx, cn);
                if (std.mem.eql(u8, ctag, "br")) has_br = true;
            }
        }

        if (has_non_ws_text || has_br) {
            const doc = ugGetPropStr(uctx.ctx, uctx.global_obj, "document");
            defer JS_FreeValue(uctx.ctx, doc);
            const doc_el = if (ugIsValidObj(doc)) ugGetPropStr(uctx.ctx, doc, "documentElement") else jsNull();
            defer JS_FreeValue(uctx.ctx, doc_el);
            const is_doc_el = ugIsValidObj(doc_el) && ugSameJsValue(element, doc_el);
            const self_lh = if (is_doc_el) ugGetRootLineHeightPx(uctx) else ugComputeElLineHeightPx(uctx, raw_map, element, font_size);
            const ignore_strut = !is_doc_el && is_quirks_ctx;

            let line_h: f64 = pseudo_lh;
            let line_has_content = pseudo_lh > 0.0;
            ci = 0;
            while (ci < cn_len) : (ci += 1) {
                const cn = JS_GetPropertyUint32(uctx.ctx, cn_arr, @as(u32, @intCast(ci)));
                defer JS_FreeValue(uctx.ctx, cn);
                const nt = ugGetIntProp(uctx.ctx, cn, "nodeType", 0);
                if (nt == 3) {
                    const txt = ugGetStrProp(uctx, cn, "nodeValue");
                    if (ugHasNonAsciiWs(txt)) {
                        line_has_content = true;
                        if (self_lh > line_h) line_h = self_lh;
                    }
                } else if (nt == 1) {
                    const ctag = ugGetElTagLower(uctx, cn);
                    if (std.mem.eql(u8, ctag, "br")) {
                        if (line_has_content) {
                            sum += if (!ignore_strut && self_lh > line_h) self_lh else line_h;
                            line_h = 0.0;
                            line_has_content = false;
                        }
                    } else {
                        const cdisp = ugGetChildDisplayLow(uctx, cn);
                        if (std.mem.eql(u8, cdisp, "none")) continue;
                        if (ugIsInlineDisplayLow(cdisp)) {
                            let ch_h = ugComputeElementUsedHeightPx(uctx, cn, depth + 1, false);
                            const ctag_in = ugGetElTagLower(uctx, cn);
                            if (ugIsReplacedInlineTag(ctag_in, cdisp)) {
                                ch_h += ugInlineReplacedVertBoxExtraPx(uctx, cn, font_size, 0.0);
                            }
                            line_has_content = true;
                            if (ch_h > line_h) {
                                line_h = ch_h;
                            } else if (ch_h == 0.0 && !ignore_strut) {
                                const c_map = ugCollectRawComputedMapReadonly(uctx, cn, "");
                                defer JS_FreeValue(uctx.ctx, c_map);
                                let c_fs: f64 = font_size;
                                const c_fs_raw = ugTrim(ugMapGetStr(uctx, c_map, "font-size"));
                                if (c_fs_raw.len > 0) {
                                    if (fs_v := ugEvalCssLengthExpr(uctx, c_fs_raw, font_size, font_size, null)) {
                                        if (fs_v > 0.0 && !std.math.isNan(fs_v)) c_fs = fs_v;
                                    }
                                }
                                if (ugMapHasHorizBox(uctx, c_map, c_fs, true)) {
                                    const ch_lh = ugComputeElLineHeightPx(uctx, c_map, cn, c_fs);
                                    if (ch_lh > line_h) line_h = ch_lh;
                                }
                            }
                        } else {
                            if (line_has_content) {
                                sum += if (!ignore_strut && self_lh > line_h) self_lh else line_h;
                                line_h = 0.0;
                                line_has_content = false;
                            }
                            sum += ugComputeElementUsedHeightPx(uctx, cn, depth + 1, false);
                        }
                    }
                }
            }
            if (line_has_content) {
                sum += if (!ignore_strut && self_lh > line_h) self_lh else line_h;
            }
            return sum;
        }

        if (has_elem) {
            const self_lh = ugComputeElLineHeightPx(uctx, raw_map, element, font_size);
            const ignore_strut = is_quirks_ctx;
            const ws_low = ugToLowerAlloc(uctx.alloc, ugTrim(ugMapGetStr(uctx, raw_map, "white-space")));
            const ws_pre = if (ws_low.len > 0)
                (std.mem.eql(u8, ws_low, "pre") || std.mem.eql(u8, ws_low, "pre-wrap") || std.mem.eql(u8, ws_low, "break-spaces"))
            else
                std.mem.eql(u8, tag, "pre");

            let line_h: f64 = pseudo_lh;
            let line_has_inline = pseudo_lh > 0.0;
            let line_has_strut = pseudo_lh > 0.0 && !ignore_strut;
            let prev_inline_ws = false;

            ci = 0;
            while (ci < cn_len) : (ci += 1) {
                const cn = JS_GetPropertyUint32(uctx.ctx, cn_arr, @as(u32, @intCast(ci)));
                defer JS_FreeValue(uctx.ctx, cn);
                const nt = ugGetIntProp(uctx.ctx, cn, "nodeType", 0);
                if (nt == 3) {
                    const txt = ugGetStrProp(uctx, cn, "nodeValue");
                    if (txt.len > 0) {
                        if (ws_pre) {
                            line_has_inline = true;
                            line_has_strut = true;
                        } else if (line_has_inline) {
                            prev_inline_ws = true;
                        }
                    }
                } else if (nt == 1) {
                    const cdisp = ugGetChildDisplayLow(uctx, cn);
                    if (std.mem.eql(u8, cdisp, "none")) continue;
                    if (ugIsInlineDisplayLow(cdisp)) {
                        if (prev_inline_ws) {
                            line_has_strut = true;
                            prev_inline_ws = false;
                        }
                        let ch_h = ugComputeElementUsedHeightPx(uctx, cn, depth + 1, false);
                        const ctag = ugGetElTagLower(uctx, cn);
                        const is_replaced = ugIsReplacedInlineTag(ctag, cdisp);
                        if (is_replaced) {
                            ch_h += ugInlineReplacedVertBoxExtraPx(uctx, cn, font_size, 0.0);
                        }
                        if (ch_h > 0.0) {
                            line_has_inline = true;
                            if (ch_h > line_h) line_h = ch_h;
                            if (!ignore_strut) line_has_strut = true;
                        } else if (is_replaced) {
                            line_has_inline = true;
                            if (!ignore_strut) line_has_strut = true;
                        } else {
                            const has_hb = ugElHasHorizBox(uctx, cn, font_size, !ignore_strut);
                            if (has_hb) {
                                line_has_inline = true;
                                line_has_strut = true;
                            }
                        }
                    } else {
                        if (line_has_inline) {
                            sum += if (line_has_strut && self_lh > line_h) self_lh else line_h;
                            line_h = 0.0;
                            line_has_inline = false;
                            line_has_strut = false;
                            prev_inline_ws = false;
                        }
                        sum += ugComputeElementUsedHeightPx(uctx, cn, depth + 1, false);
                    }
                }
            }
            if (line_has_inline) {
                sum += if (line_has_strut && self_lh > line_h) self_lh else line_h;
            }
            return sum;
        }
    }
    if (pseudo_lh > 0.0) {
        sum += pseudo_lh;
    }
    return sum;
}

fn ugFindStickyScrollportSize(uctx: UgCtx, element: JSValue, axis: []const u8): f64 {
    const is_x = std.mem.eql(u8, axis, "x");
    const prop: []const u8 = if (is_x) "overflow-x" else "overflow-y";
    let p = ugGetParentElOrNode(uctx.ctx, element);
    while (ugIsValidObj(p) && ugGetIntProp(uctx.ctx, p, "nodeType", 0) == 1) {
        let ov_low = ugGetSinglePropFast(uctx, p, prop);
        if (ov_low.len == 0) ov_low = "visible";
        if (std.mem.eql(u8, ov_low, "hidden") || std.mem.eql(u8, ov_low, "scroll") || std.mem.eql(u8, ov_low, "auto")) {
            const res = if (is_x)
                ugComputeElementUsedWidthPx(uctx, p, 0, jsNull())
            else
                ugComputeElementUsedHeightPx(uctx, p, 0, false);
            JS_FreeValue(uctx.ctx, p);
            return res;
        }
        const nxt = ugGetParentElOrNode(uctx.ctx, p);
        JS_FreeValue(uctx.ctx, p);
        p = nxt;
    }
    JS_FreeValue(uctx.ctx, p);
    return if (is_x) 800.0 else 600.0;
}

// =========================================================================
// 6. evalCssAngleDeg & resolveTextShadowValue
// =========================================================================

fn ugIsAngleMathUnit(u: []const u8): bool {
    return ugEqlIgnoreCase(u, "px") || ugEqlIgnoreCase(u, "em") || ugEqlIgnoreCase(u, "rem") ||
        ugEqlIgnoreCase(u, "ex") || ugEqlIgnoreCase(u, "ch") || ugEqlIgnoreCase(u, "pt") ||
        ugEqlIgnoreCase(u, "pc") || ugEqlIgnoreCase(u, "in") || ugEqlIgnoreCase(u, "cm") ||
        ugEqlIgnoreCase(u, "mm") || ugEqlIgnoreCase(u, "q") || ugEqlIgnoreCase(u, "vw") ||
        ugEqlIgnoreCase(u, "vh") || ugEqlIgnoreCase(u, "vi") || ugEqlIgnoreCase(u, "vb") ||
        ugEqlIgnoreCase(u, "vmin") || ugEqlIgnoreCase(u, "vmax") || ugEqlIgnoreCase(u, "svw") ||
        ugEqlIgnoreCase(u, "svh") || ugEqlIgnoreCase(u, "svi") || ugEqlIgnoreCase(u, "svb") ||
        ugEqlIgnoreCase(u, "svmin") || ugEqlIgnoreCase(u, "svmax") || ugEqlIgnoreCase(u, "lvw") ||
        ugEqlIgnoreCase(u, "lvh") || ugEqlIgnoreCase(u, "lvi") || ugEqlIgnoreCase(u, "lvb") ||
        ugEqlIgnoreCase(u, "lvmin") || ugEqlIgnoreCase(u, "lvmax") || ugEqlIgnoreCase(u, "dvw") ||
        ugEqlIgnoreCase(u, "dvh") || ugEqlIgnoreCase(u, "dvi") || ugEqlIgnoreCase(u, "dvb") ||
        ugEqlIgnoreCase(u, "dvmin") || ugEqlIgnoreCase(u, "dvmax") || ugEqlIgnoreCase(u, "ms") ||
        ugEqlIgnoreCase(u, "s");
}

fn ugEvalCssAngleDeg(uctx: UgCtx, expr_raw: []const u8): f64? {
    const s = ugToLowerAlloc(uctx.alloc, ugTrim(expr_raw));
    if (s.len == 0) return null;

    if (nu := ugParseNumberPrefix(s, 0)) {
        if (nu.end_pos == s.len) {
            if (std.mem.eql(u8, nu.unit, "deg")) return nu.num;
            if (std.mem.eql(u8, nu.unit, "grad")) return nu.num * 0.9;
            if (std.mem.eql(u8, nu.unit, "rad")) return nu.num * (180.0 / std.math.pi);
            if (std.mem.eql(u8, nu.unit, "turn")) return nu.num * 360.0;
        }
    }

    const math_fn = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_eval_css_math");
    defer JS_FreeValue(uctx.ctx, math_fn);
    if (JS_IsFunction(uctx.ctx, math_fn)) {
        let trimmed_semi = s;
        while (trimmed_semi.len > 0 && trimmed_semi[trimmed_semi.len - 1] == ';') {
            trimmed_semi = trimmed_semi[0 .. trimmed_semi.len - 1];
        }
        const active_el = ugGetActiveComputedEl(uctx);
        defer JS_FreeValue(uctx.ctx, active_el);
        const vp = ugGetViewportMetrics(uctx, active_el);

        let norm_ang = OwnedBytes.init(uctx.alloc);
        defer norm_ang.deinit();
        let idx: usize = 0;
        while (idx < trimmed_semi.len) {
            const left_ok = idx == 0 || (!ugIsAlpha(trimmed_semi[idx - 1]) && !ugIsDigit(trimmed_semi[idx - 1]));
            if (left_ok) {
                if (nu := ugParseNumberPrefix(trimmed_semi, idx)) {
                    if (nu.unit.len > 0 && ugIsAngleMathUnit(nu.unit)) {
                        const ul = nu.unit;
                        let val_rep: f64 = nu.num;
                        if (std.mem.eql(u8, ul, "px") || std.mem.eql(u8, ul, "s")) val_rep = nu.num
                        else if (std.mem.eql(u8, ul, "ms")) val_rep = nu.num / 1000.0
                        else if (std.mem.eql(u8, ul, "em") || std.mem.eql(u8, ul, "rem") || std.mem.eql(u8, ul, "pc")) val_rep = nu.num * 16.0
                        else if (std.mem.eql(u8, ul, "ex") || std.mem.eql(u8, ul, "ch")) val_rep = nu.num * 8.0
                        else if (std.mem.eql(u8, ul, "pt")) val_rep = nu.num * (96.0 / 72.0)
                        else if (std.mem.eql(u8, ul, "in")) val_rep = nu.num * 96.0
                        else if (std.mem.eql(u8, ul, "cm")) val_rep = nu.num * (96.0 / 2.54)
                        else if (std.mem.eql(u8, ul, "mm")) val_rep = nu.num * (96.0 / 25.4)
                        else if (std.mem.eql(u8, ul, "q")) val_rep = nu.num * (96.0 / 101.6)
                        else if (std.mem.eql(u8, ul, "vw") || std.mem.eql(u8, ul, "svw") || std.mem.eql(u8, ul, "lvw") || std.mem.eql(u8, ul, "dvw")) val_rep = (nu.num / 100.0) * vp.vw
                        else if (std.mem.eql(u8, ul, "vh") || std.mem.eql(u8, ul, "svh") || std.mem.eql(u8, ul, "lvh") || std.mem.eql(u8, ul, "dvh")) val_rep = (nu.num / 100.0) * vp.vh
                        else if (std.mem.eql(u8, ul, "vi") || std.mem.eql(u8, ul, "svi") || std.mem.eql(u8, ul, "lvi") || std.mem.eql(u8, ul, "dvi")) val_rep = (nu.num / 100.0) * vp.vi
                        else if (std.mem.eql(u8, ul, "vb") || std.mem.eql(u8, ul, "svb") || std.mem.eql(u8, ul, "lvb") || std.mem.eql(u8, ul, "dvb")) val_rep = (nu.num / 100.0) * vp.vb
                        else if (std.mem.eql(u8, ul, "vmax") || std.mem.eql(u8, ul, "svmax") || std.mem.eql(u8, ul, "lvmax") || std.mem.eql(u8, ul, "dvmax")) val_rep = (nu.num / 100.0) * @max(vp.vw, vp.vh)
                        else if (std.mem.eql(u8, ul, "vmin") || std.mem.eql(u8, ul, "svmin") || std.mem.eql(u8, ul, "lvmin") || std.mem.eql(u8, ul, "dvmin")) val_rep = (nu.num / 100.0) * @min(vp.vw, vp.vh);

                        const vs = std.fmt.allocPrint(uctx.alloc, "{d}", .{val_rep}) catch "";
                        norm_ang.appendSlice(vs) catch {};
                        idx = nu.end_pos;
                        continue;
                    }
                }
            }
            norm_ang.appendByte(trimmed_semi[idx]) catch {};
            idx += 1;
        }
        let open: usize = 0;
        for (c of norm_ang.items) {
            if (c == '(') open += 1 else if (c == ')' && open > 0) open -= 1;
        }
        while (open > 0) : (open -= 1) {
            norm_ang.appendByte(')') catch break;
        }
        const j_norm = jsNewString(uctx.ctx, norm_ang.items);
        defer JS_FreeValue(uctx.ctx, j_norm);
        let m_args: [1]JSValue = [j_norm];
        const m_res = JS_Call(uctx.ctx, math_fn, uctx.global_obj, 1, unsafe { @ptrCast(&m_args[0]) });
        if (jsIsException(m_res)) {
            ugClearEx(uctx.ctx);
        } else {
            defer JS_FreeValue(uctx.ctx, m_res);
            if (m_res.tag == JS_TAG_INT || m_res.tag == JS_TAG_FLOAT64) {
                if (rad := ugJsToF64Opt(uctx.ctx, m_res)) {
                    return rad * (180.0 / std.math.pi);
                }
            }
        }
    }

    const fns: [5][]const u8 = ["hypot(", "abs(", "min(", "max(", "calc("];
    for (prefix of fns) {
        if (ugStartsWith(s, prefix) && s[s.len - 1] == ')') {
            const fn_name = prefix[0 .. prefix.len - 1];
            const inner = s[prefix.len .. s.len - 1];
            let args = ManagedVec<f64>.init(uctx.alloc);
            defer args.deinit();
            let it = std.mem.splitScalar(u8, inner, ',');
            while (part := it.next()) {
                const av_opt = ugEvalCssAngleDeg(uctx, part);
                if (av_opt == null) return null;
                const av = av_opt.?;
                if (std.math.isNan(av)) return null;
                args.push(av) catch return null;
            }
            const a = args.items;
            if (a.len == 0) return null;
            if (std.mem.eql(u8, fn_name, "hypot")) {
                let sum: f64 = 0.0;
                for (v of a) sum += v * v;
                return std.math.sqrt(sum);
            }
            if (std.mem.eql(u8, fn_name, "abs")) return @abs(a[0]);
            if (std.mem.eql(u8, fn_name, "min")) {
                let m = a[0];
                for (v of a[1..]) { if (v < m) m = v; }
                return m;
            }
            if (std.mem.eql(u8, fn_name, "max")) {
                let m = a[0];
                for (v of a[1..]) { if (v > m) m = v; }
                return m;
            }
            if (std.mem.eql(u8, fn_name, "calc")) return a[0];
        }
    }
    return null;
}

fn ugNormalizeSingleColor(uctx: UgCtx, col_tok: []const u8): []const u8 {
    const fn_val = ugGetPropStr(uctx.ctx, uctx.global_obj, "__capsurf_normalizeSingleColor");
    defer JS_FreeValue(uctx.ctx, fn_val);
    if (!JS_IsFunction(uctx.ctx, fn_val)) return col_tok;
    const j_col = jsNewString(uctx.ctx, col_tok);
    defer JS_FreeValue(uctx.ctx, j_col);
    let args: [1]JSValue = [j_col];
    const res = JS_Call(uctx.ctx, fn_val, uctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        ugClearEx(uctx.ctx);
        return col_tok;
    }
    defer JS_FreeValue(uctx.ctx, res);
    if (ugIsNullOrUndef(res)) return col_tok;
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(uctx.ctx, &s_len, res, 0);
    if (s_ptr == null) return col_tok;
    defer JS_FreeCString(uctx.ctx, s_ptr);
    const s_slice = unsafe { s_ptr.?[0..s_len] };
    const owned = ugDupe(uctx.alloc, s_slice) catch return col_tok;
    return owned;
}

fn ugResolveTextShadowValue(uctx: UgCtx, raw: []const u8, font_size: f64, el_color: []const u8): []const u8 {
    const tsh_raw = ugTrim(raw);
    if (tsh_raw.len == 0 ||
        ugEqlIgnoreCase(tsh_raw, "none") ||
        ugEqlIgnoreCase(tsh_raw, "initial") ||
        ugEqlIgnoreCase(tsh_raw, "revert") ||
        ugEqlIgnoreCase(tsh_raw, "revert-layer")) {
        return "none";
    }

    let layers = ManagedVec<[]const u8>.init(uctx.alloc);
    defer layers.deinit();
    let l_start: usize = 0;
    let l_d: usize = 0;
    let i: usize = 0;
    while (i < tsh_raw.len) : (i += 1) {
        const ch = tsh_raw[i];
        if (ch == '(') l_d += 1 else if (ch == ')' && l_d > 0) l_d -= 1;
        if (l_d == 0 && ch == ',') {
            layers.push(ugTrim(tsh_raw[l_start..i])) catch {};
            l_start = i + 1;
        }
    }
    const tail = ugTrim(tsh_raw[l_start..]);
    if (tail.len > 0) layers.push(tail) catch {};

    let out_layers = ManagedVec<[]const u8>.init(uctx.alloc);
    defer out_layers.deinit();
    for (layer of layers.items) {
        let toks = ManagedVec<[]const u8>.init(uctx.alloc);
        defer toks.deinit();
        let t_cur = OwnedBytes.init(uctx.alloc);
        defer t_cur.deinit();
        let td: usize = 0;
        for (ch of layer) {
            if (ch == '(') td += 1 else if (ch == ')' && td > 0) td -= 1;
            if (td == 0 && ugIsWs(ch)) {
                if (t_cur.items.len > 0) {
                    if (tok := t_cur.toOwnedSlice() catch null) {
                        toks.push(tok) catch {};
                    }
                }
            } else {
                t_cur.appendByte(ch) catch {};
            }
        }
        if (t_cur.items.len > 0) {
            if (tok := t_cur.toOwnedSlice() catch null) {
                toks.push(tok) catch {};
            }
        }

        let col = el_color;
        let lens = ManagedVec<[]const u8>.init(uctx.alloc);
        defer lens.deinit();
        for (t of toks.items) {
            const first_num = t.len > 0 && (ugIsDigit(t[0]) || t[0] == '.' ||
                ((t[0] == '+' || t[0] == '-') && t.len > 1 && (ugIsDigit(t[1]) || t[1] == '.')));
            if (first_num || ugStartsWithIgnoreCase(t, "calc(")) {
                if (px := ugEvalCssLengthExpr(uctx, t, 0.0, font_size, null)) {
                    lens.push(ugFormatCssPx(uctx.alloc, px)) catch {};
                } else {
                    lens.push(t) catch {};
                }
            } else {
                col = if (ugEqlIgnoreCase(t, "currentcolor")) el_color else ugNormalizeSingleColor(uctx, t);
            }
        }
        if (lens.items.len == 2) {
            lens.push("0px") catch {};
        }
        if (lens.items.len >= 3) {
            const l2 = lens.items[2];
            if (l2.len >= 4 && l2[0] == '-' && std.mem.endsWith(u8, l2, "px")) {
                let all_num = true;
                for (c of l2[1 .. l2.len - 2]) {
                    if (!ugIsDigit(c) && c != '.') { all_num = false; break; }
                }
                if (all_num) lens.items[2] = "0px";
            }
        }
        let line = OwnedBytes.init(uctx.alloc);
        defer line.deinit();
        line.appendSlice(col) catch {};
        for (l_item of lens.items) {
            line.appendByte(' ') catch {};
            line.appendSlice(l_item) catch {};
        }
        if (ln := line.toOwnedSlice() catch null) {
            out_layers.push(ln) catch {};
        }
    }
    return std.mem.join(uctx.alloc, ", ", out_layers.items) catch tsh_raw;
}

// =========================================================================
// 7. makeEvalLinLenPctTok & Pure Arithmetic Evaluator
// =========================================================================

const UgArithParser = struct {
    s: []const u8,
    pos: usize,
};

fn ugArithSkipWs(p: *UgArithParser) {
    while (p.pos < p.s.len && ugIsWs(p.s[p.pos])) : (p.pos += 1) {}
}

fn ugArithAddSub(p: *UgArithParser): f64? {
    let left_opt = ugArithMulDiv(p);
    if (left_opt == null) return null;
    let left = left_opt.?;
    while (true) {
        ugArithSkipWs(p);
        if (p.pos < p.s.len && (p.s[p.pos] == '+' || p.s[p.pos] == '-')) {
            const op = p.s[p.pos];
            p.pos += 1;
            const right_opt = ugArithMulDiv(p);
            if (right_opt == null) return null;
            const right = right_opt.?;
            left = if (op == '+') (left + right) else (left - right);
        } else {
            break;
        }
    }
    return left;
}

fn ugArithMulDiv(p: *UgArithParser): f64? {
    let left_opt = ugArithPrimary(p);
    if (left_opt == null) return null;
    let left = left_opt.?;
    while (true) {
        ugArithSkipWs(p);
        if (p.pos < p.s.len && (p.s[p.pos] == '*' || p.s[p.pos] == '/')) {
            const op = p.s[p.pos];
            p.pos += 1;
            const right_opt = ugArithPrimary(p);
            if (right_opt == null) return null;
            const right = right_opt.?;
            left = if (op == '*') (left * right) else (if (right != 0.0) (left / right) else std.math.nan(f64));
        } else {
            break;
        }
    }
    return left;
}

fn ugArithPrimary(p: *UgArithParser): f64? {
    ugArithSkipWs(p);
    if (p.pos >= p.s.len) return null;
    if (p.s[p.pos] == '+' || p.s[p.pos] == '-') {
        const sign: f64 = if (p.s[p.pos] == '-') -1.0 else 1.0;
        p.pos += 1;
        const v_opt = ugArithPrimary(p);
        if (v_opt == null) return null;
        return sign * v_opt.?;
    }
    if (p.s[p.pos] == '(') {
        p.pos += 1;
        const v_opt = ugArithAddSub(p);
        if (v_opt == null) return null;
        ugArithSkipWs(p);
        if (p.pos >= p.s.len || p.s[p.pos] != ')') return null;
        p.pos += 1;
        return v_opt.?;
    }
    if (nu := ugParseNumberPrefix(p.s, p.pos)) {
        if (nu.unit.len == 0) {
            p.pos = nu.end_pos;
            return nu.num;
        }
    }
    return null;
}

fn ugEvalArithExpr(s: []const u8): f64? {
    let p = UgArithParser{ s: s, pos: 0 };
    const v_opt = ugArithAddSub(&p);
    if (v_opt == null) return null;
    const val = v_opt.?;
    ugArithSkipWs(&p);
    if (p.pos < s.len) return null;
    if (std.math.isNan(val) || std.math.isInf(val)) return null;
    return val;
}

fn ugReplaceUnitScaled(alloc: std.mem.Allocator, s: []const u8, unit: []const u8, scale: f64): []const u8 {
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let i: usize = 0;
    while (i < s.len) {
        const left_ok = i == 0 || (!ugIsAlpha(s[i - 1]) && !ugIsDigit(s[i - 1]));
        if (left_ok) {
            if (nu := ugParseNumberPrefix(s, i)) {
                if (ugEqlIgnoreCase(nu.unit, unit)) {
                    const val = nu.num * scale;
                    const vs = std.fmt.allocPrint(alloc, "{d}", .{val}) catch "";
                    out.appendSlice(vs) catch {};
                    i = nu.end_pos;
                    continue;
                }
            }
        }
        out.appendByte(s[i]) catch {};
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return s;
    return owned;
}

fn ugReplaceChExWithPx(alloc: std.mem.Allocator, s: []const u8, ch_unit_text: f64, ex_unit_text: f64): []const u8 {
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let i: usize = 0;
    while (i < s.len) {
        const left_ok = i == 0 || (!ugIsAlpha(s[i - 1]) && !ugIsDigit(s[i - 1]));
        if (left_ok) {
            if (nu := ugParseNumberPrefix(s, i)) {
                if (ugEqlIgnoreCase(nu.unit, "ch")) {
                    const vs = std.fmt.allocPrint(alloc, "{d}px", .{nu.num * ch_unit_text}) catch "";
                    out.appendSlice(vs) catch {};
                    i = nu.end_pos;
                    continue;
                }
                if (ugEqlIgnoreCase(nu.unit, "ex")) {
                    const vs = std.fmt.allocPrint(alloc, "{d}px", .{nu.num * ex_unit_text}) catch "";
                    out.appendSlice(vs) catch {};
                    i = nu.end_pos;
                    continue;
                }
            }
        }
        out.appendByte(s[i]) catch {};
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return s;
    return owned;
}

fn ugResolveSignFns(uctx: UgCtx, s: []const u8, font_size: f64, ch_unit_text: f64, ex_unit_text: f64): []const u8 {
    if (ugIndexOfIgnoreCase(s, "sign(") == null) return s;
    let out = OwnedBytes.init(uctx.alloc);
    defer out.deinit();
    let i: usize = 0;
    while (i < s.len) {
        const left_ok = i == 0 || (!ugIsAlpha(s[i - 1]) && !ugIsDigit(s[i - 1]) && s[i - 1] != '-');
        if (left_ok && i + 5 <= s.len && ugEqlIgnoreCase(s[i .. i + 5], "sign(")) {
            let depth: usize = 1;
            let j: usize = i + 5;
            while (j < s.len && depth > 0) : (j += 1) {
                if (s[j] == '(') depth += 1
                else if (s[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const inner = s[i + 5 .. j - 1];
                const inner_res = ugResolveSignFns(uctx, inner, font_size, ch_unit_text, ex_unit_text);
                const inner_px = ugReplaceChExWithPx(uctx.alloc, inner_res, ch_unit_text, ex_unit_text);
                if (v := ugEvalCssLengthExpr(uctx, inner_px, null, font_size, null)) {
                    if (!std.math.isNan(v)) {
                        if (v > 0.0) out.appendSlice("1") catch {}
                        else if (v < 0.0) out.appendSlice("-1") catch {}
                        else if (std.math.signbit(v)) out.appendSlice("-0") catch {}
                        else out.appendSlice("0") catch {};
                        i = j;
                        continue;
                    }
                }
            }
        }
        out.appendByte(s[i]) catch {};
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return s;
    return owned;
}

fn ugEvalLinLenPctTok(uctx: UgCtx, tok: []const u8, font_size: f64, ch_unit_text: f64, ex_unit_text: f64): []const u8 {
    let tl = ugToLowerAlloc(uctx.alloc, tok);
    if (ugIndexOfIgnoreCase(tl, "sign(") != null) {
        tl = ugResolveSignFns(uctx, tl, font_size, ch_unit_text, ex_unit_text);
    }
    if (nu := ugParseNumberPrefix(tl, 0)) {
        if (nu.end_pos == tl.len && nu.unit.len == 0 && nu.num == 0.0) return "0px";
        if (nu.end_pos == tl.len && std.mem.eql(u8, nu.unit, "%")) return tl;
    }
    if (std.mem.indexOfScalar(u8, tl, '%') == null) {
        let rep = ugReplaceUnitScaled(uctx.alloc, tl, "ch", ch_unit_text);
        // Append "px" by multiplying and re-formatting with "px"
        let rep1 = OwnedBytes.init(uctx.alloc);
        defer rep1.deinit();
        let i: usize = 0;
        while (i < tl.len) {
            const left_ok = i == 0 || (!ugIsAlpha(tl[i - 1]) && !ugIsDigit(tl[i - 1]));
            if (left_ok) {
                if (nu := ugParseNumberPrefix(tl, i)) {
                    if (ugEqlIgnoreCase(nu.unit, "ch")) {
                        const vs = std.fmt.allocPrint(uctx.alloc, "{d}px", .{nu.num * ch_unit_text}) catch "";
                        rep1.appendSlice(vs) catch {};
                        i = nu.end_pos;
                        continue;
                    }
                    if (ugEqlIgnoreCase(nu.unit, "ex")) {
                        const vs = std.fmt.allocPrint(uctx.alloc, "{d}px", .{nu.num * ex_unit_text}) catch "";
                        rep1.appendSlice(vs) catch {};
                        i = nu.end_pos;
                        continue;
                    }
                }
            }
            rep1.appendByte(tl[i]) catch {};
            i += 1;
        }
        * = rep;
        if (px := ugEvalCssLengthExpr(uctx, rep1.items, 0.0, font_size, null)) {
            return ugFormatCssPx(uctx.alloc, px);
        }
    } else if (ugStartsWithIgnoreCase(tl, "calc(") && tl[tl.len - 1] == ')') {
        const inner = ugTrim(tl[5 .. tl.len - 1]);
        const eval_lin = struct {
            static fn eval(alloc: std.mem.Allocator, expr_in: []const u8, pct_v: f64, px_v: f64, fs: f64, ch_u: f64, ex_u: f64): f64? {
                let s = ugReplaceUnitScaled(alloc, expr_in, "%", pct_v);
                s = ugReplaceUnitScaled(alloc, s, "em", fs * px_v);
                s = ugReplaceUnitScaled(alloc, s, "ch", ch_u * px_v);
                s = ugReplaceUnitScaled(alloc, s, "ex", ex_u * px_v);
                s = ugReplaceUnitScaled(alloc, s, "px", px_v);
                return ugEvalArithExpr(s);
            }
        }.eval;

        const px_c_opt = eval_lin(uctx.alloc, inner, 0.0, 1.0, font_size, ch_unit_text, ex_unit_text);
        const pct_c_opt = eval_lin(uctx.alloc, inner, 1.0, 0.0, font_size, ch_unit_text, ex_unit_text);
        if (px_c := px_c_opt) {
            if (pct_c := pct_c_opt) {
                const p_r = @round(pct_c * 1000000.0) / 1000000.0;
                const x_r = @round(px_c * 1000000.0) / 1000000.0;
                const p_str = ugFmtFixed6(uctx.alloc, p_r);
                if (@abs(x_r) < 1.0e-12) return std.fmt.allocPrint(uctx.alloc, "{s}%", .{p_str}) catch tl;
                if (@abs(p_r) < 1.0e-12) {
                    const x_part = if (x_r < 0.0)
                        std.fmt.allocPrint(uctx.alloc, " - {s}", .{ugFormatCssPx(uctx.alloc, -x_r)}) catch ""
                    else
                        std.fmt.allocPrint(uctx.alloc, " + {s}", .{ugFormatCssPx(uctx.alloc, x_r)}) catch "";
                    return std.fmt.allocPrint(uctx.alloc, "calc(0%{s})", .{x_part}) catch tl;
                }
                const x_part = if (x_r < 0.0)
                    std.fmt.allocPrint(uctx.alloc, " - {s}", .{ugFormatCssPx(uctx.alloc, -x_r)}) catch ""
                else
                    std.fmt.allocPrint(uctx.alloc, " + {s}", .{ugFormatCssPx(uctx.alloc, x_r)}) catch "";
                return std.fmt.allocPrint(uctx.alloc, "calc({s}%{s})", .{p_str, x_part}) catch tl;
            }
        }
    }
    return tl;
}

@c fn qjs_ug_lin_len_pct_tok(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsNewString(ctx, "");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };

    const tok = ugJsToStr(uctx, unsafe { argv[0] });
    const fs = ugJsToF64Opt(ctx, unsafe { func_data[0] }) ?? 16.0;
    const ch_u = ugJsToF64Opt(ctx, unsafe { func_data[1] }) ?? 8.0;
    const ex_u = ugJsToF64Opt(ctx, unsafe { func_data[2] }) ?? 8.0;
    const res = ugEvalLinLenPctTok(uctx, tok, fs, ch_u, ex_u);
    return jsNewString(ctx, res);
}

// =========================================================================
// 8. evalBasicShapeComputedWithCtx
// =========================================================================

fn ugSplitWsTopLevel(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    defer out.deinit();
    let cur = OwnedBytes.init(alloc);
    defer cur.deinit();
    let pd: usize = 0;
    for (c of s) {
        if (c == '(') pd += 1 else if (c == ')' && pd > 0) pd -= 1;
        if (pd == 0 && ugIsWs(c)) {
            if (cur.items.len > 0) {
                if (tok := cur.toOwnedSlice() catch null) {
                    out.push(tok) catch {};
                }
            }
        } else {
            cur.appendByte(c) catch {};
        }
    }
    if (cur.items.len > 0) {
        if (tok := cur.toOwnedSlice() catch null) {
            out.push(tok) catch {};
        }
    }
    return out.toOwnedSlice() catch [];
}

fn ugCollapse4(alloc: std.mem.Allocator, arr: []const []const u8): [][]const u8 {
    let len = arr.len;
    if (len == 4 && std.mem.eql(u8, arr[1], arr[3])) len = 3;
    if (len == 3 && std.mem.eql(u8, arr[0], arr[2])) len = 2;
    if (len == 2 && std.mem.eql(u8, arr[0], arr[1])) len = 1;
    let out = ManagedVec<[]const u8>.init(alloc);
    defer out.deinit();
    out.appendSlice(arr[0..len]) catch return [];
    return out.toOwnedSlice() catch [];
}

fn ugParsePctPx(ev_in: []const u8): UgPctPx? {
    const ev = ugTrim(ev_in);
    if (nu := ugParseNumberPrefix(ev, 0)) {
        if (nu.end_pos == ev.len && std.mem.eql(u8, nu.unit, "%")) {
            return UgPctPx{ pct: nu.num, px: 0.0 };
        }
        if (nu.end_pos == ev.len && ugEqlIgnoreCase(nu.unit, "px")) {
            return UgPctPx{ pct: 0.0, px: nu.num };
        }
    }
    if (ugStartsWithIgnoreCase(ev, "calc(") && ev.len > 6 && ev[ev.len - 1] == ')') {
        const inner = ugTrim(ev[5 .. ev.len - 1]);
        if (nu1 := ugParseNumberPrefix(inner, 0)) {
            if (std.mem.eql(u8, nu1.unit, "%")) {
                let p = nu1.end_pos;
                while (p < inner.len && ugIsWs(inner[p])) : (p += 1) {}
                if (p < inner.len && (inner[p] == '+' || inner[p] == '-')) {
                    const sign: f64 = if (inner[p] == '-') -1.0 else 1.0;
                    p += 1;
                    while (p < inner.len && ugIsWs(inner[p])) : (p += 1) {}
                    if (nu2 := ugParseNumberPrefix(inner, p)) {
                        if (nu2.end_pos == inner.len && ugEqlIgnoreCase(nu2.unit, "px")) {
                            return UgPctPx{ pct: nu1.num, px: sign * nu2.num };
                        }
                    }
                }
            }
        }
    }
    return null;
}

fn ugSub100Sum(alloc: std.mem.Allocator, ev1: []const u8, ev2_opt: ([]const u8)?): []const u8 {
    const a_opt = ugParsePctPx(ev1);
    const b_opt: UgPctPx? = if (e2 := ev2_opt) ugParsePctPx(e2) else UgPctPx{ pct: 0.0, px: 0.0 };
    if (a := a_opt) {
        if (b := b_opt) {
            const p_rem = @round((100.0 - a.pct - b.pct) * 1000000.0) / 1000000.0;
            const x_rem = @round((-a.px - b.px) * 1000000.0) / 1000000.0;
            const p_s = ugFmtFixed6(alloc, p_rem);
            if (@abs(x_rem) < 1.0e-12) return std.fmt.allocPrint(alloc, "{s}%", .{p_s}) catch ev1;
            if (x_rem < 0.0) {
                return std.fmt.allocPrint(alloc, "calc({s}% - {s}px)", .{p_s, ugFmtFixed6(alloc, -x_rem)}) catch ev1;
            }
            return std.fmt.allocPrint(alloc, "calc({s}% + {s}px)", .{p_s, ugFmtFixed6(alloc, x_rem)}) catch ev1;
        }
    }
    if (ev2_opt != null) {
        return std.fmt.allocPrint(alloc, "calc(100% - ({s} + {s}))", .{ev1, ev2_opt.?}) catch ev1;
    }
    return std.fmt.allocPrint(alloc, "calc(100% - ({s}))", .{ev1}) catch ev1;
}

fn ugClamp0(t: []const u8): []const u8 {
    if (t.len >= 2 && t[0] == '-' && ugIsDigit(t[1])) return "0px";
    return t;
}

fn ugIsCalcZeroPctPx(t: []const u8): bool {
    if (pp := ugParsePctPx(t)) {
        return pp.pct == 0.0 && ugStartsWithIgnoreCase(ugTrim(t), "calc(");
    }
    return false;
}

fn ugReplaceSiblingFn(alloc: std.mem.Allocator, expr: []const u8, target: []const u8, val: usize): []const u8 {
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let i: usize = 0;
    while (i < expr.len) {
        if (i + target.len <= expr.len && ugEqlIgnoreCase(expr[i .. i + target.len], target)) {
            const vs = std.fmt.allocPrint(alloc, "{d}", .{val}) catch "1";
            out.appendSlice(vs) catch {};
            i += target.len;
        } else {
            out.appendByte(expr[i]) catch {};
            i += 1;
        }
    }
    const owned = out.toOwnedSlice() catch return expr;
    return owned;
}

fn ugShapeEvalTok(
    uctx: UgCtx,
    t: []const u8,
    element: JSValue,
    font_size: f64,
    ch_unit_text: f64,
    ex_unit_text: f64,
    eval_lin_fn: JSValue,
    eval_sign_fn: JSValue,
): []const u8 {
    const first_num = t.len > 0 && (ugIsDigit(t[0]) || t[0] == '.' ||
        ((t[0] == '+' || t[0] == '-') && t.len > 1 && (ugIsDigit(t[1]) || t[1] == '.')));
    if (!(first_num || ugStartsWithIgnoreCase(t, "calc(") || ugStartsWithIgnoreCase(t, "min(") ||
        ugStartsWithIgnoreCase(t, "max(") || ugStartsWithIgnoreCase(t, "clamp(") ||
        ugStartsWithIgnoreCase(t, "sibling-index(") || ugStartsWithIgnoreCase(t, "sibling-count("))) {
        return t;
    }

    let expr = t;
    const has_si = ugIndexOfIgnoreCase(expr, "sibling-index()") != null;
    const has_sc = ugIndexOfIgnoreCase(expr, "sibling-count()") != null;
    if (has_si || has_sc) {
        let si: usize = 1;
        let sc: usize = 1;
        if (ugIsValidObj(element)) {
            let pe = ugGetPropStr(uctx.ctx, element, "parentElement");
            if (!ugIsValidObj(pe)) {
                JS_FreeValue(uctx.ctx, pe);
                pe = ugGetPropStr(uctx.ctx, element, "parentNode");
            }
            defer JS_FreeValue(uctx.ctx, pe);
            if (ugIsValidObj(pe)) {
                const ch = ugGetPropStr(uctx.ctx, pe, "children");
                defer JS_FreeValue(uctx.ctx, ch);
                if (ugIsValidObj(ch)) {
                    const len = ugGetIntProp(uctx.ctx, ch, "length", 0);
                    if (len > 0) sc = @as(usize, @intCast(len));
                    if (has_si) {
                        let k: i32 = 0;
                        while (k < len) : (k += 1) {
                            const c = JS_GetPropertyUint32(uctx.ctx, ch, @as(u32, @intCast(k)));
                            defer JS_FreeValue(uctx.ctx, c);
                            if (ugSameJsValue(c, element)) {
                                si = @as(usize, @intCast(k + 1));
                                break;
                            }
                        }
                    }
                }
            }
        }
        if (has_si) expr = ugReplaceSiblingFn(uctx.alloc, expr, "sibling-index()", si);
        if (has_sc) expr = ugReplaceSiblingFn(uctx.alloc, expr, "sibling-count()", sc);
    }

    if (ugIndexOfIgnoreCase(expr, "sign(") != null) {
        if (JS_IsFunction(uctx.ctx, eval_sign_fn)) {
            const j_e = jsNewString(uctx.ctx, expr);
            defer JS_FreeValue(uctx.ctx, j_e);
            let s_args: [2]JSValue = [j_e, element];
            const s_res = JS_Call(uctx.ctx, eval_sign_fn, uctx.global_obj, 2, unsafe { @ptrCast(&s_args[0]) });
            if (jsIsException(s_res)) {
                ugClearEx(uctx.ctx);
            } else {
                defer JS_FreeValue(uctx.ctx, s_res);
                if (s_res.tag == JS_TAG_STRING) {
                    let s_len: usize = 0;
                    const s_ptr = JS_ToCStringLen2(uctx.ctx, &s_len, s_res, 0);
                    if (s_ptr != null) {
                        defer JS_FreeCString(uctx.ctx, s_ptr);
                        const s_slice = unsafe { s_ptr.?[0..s_len] };
                        if (expr_owned := ugDupe(uctx.alloc, s_slice) catch null) {
                            expr = expr_owned;
                        }
                    }
                }
            }
        } else {
            expr = ugResolveSignFns(uctx, expr, font_size, ch_unit_text, ex_unit_text);
        }
    }

    if (std.mem.indexOfScalar(u8, expr, '%') == null) {
        const low = ugToLowerAlloc(uctx.alloc, expr);
        let rep = OwnedBytes.init(uctx.alloc);
        defer rep.deinit();
        let i: usize = 0;
        while (i < low.len) {
            const left_ok = i == 0 || (!ugIsAlpha(low[i - 1]) && !ugIsDigit(low[i - 1]));
            if (left_ok) {
                if (nu := ugParseNumberPrefix(low, i)) {
                    if (ugEqlIgnoreCase(nu.unit, "ch")) {
                        const vs = std.fmt.allocPrint(uctx.alloc, "{d}px", .{nu.num * ch_unit_text}) catch "";
                        rep.appendSlice(vs) catch {};
                        i = nu.end_pos;
                        continue;
                    }
                    if (ugEqlIgnoreCase(nu.unit, "ex")) {
                        const vs = std.fmt.allocPrint(uctx.alloc, "{d}px", .{nu.num * ex_unit_text}) catch "";
                        rep.appendSlice(vs) catch {};
                        i = nu.end_pos;
                        continue;
                    }
                }
            }
            rep.appendByte(low[i]) catch {};
            i += 1;
        }
        if (px := ugEvalCssLengthExpr(uctx, rep.items, 0.0, font_size, null)) {
            if (!std.math.isNan(px) && !std.math.isInf(px)) {
                const p_s = if (@abs(px) < 1.0e-9) "0" else ugFmtPrecision6(uctx.alloc, px);
                return std.fmt.allocPrint(uctx.alloc, "{s}px", .{p_s}) catch t;
            }
        }
    }

    if (JS_IsFunction(uctx.ctx, eval_lin_fn)) {
        const j_e = jsNewString(uctx.ctx, expr);
        defer JS_FreeValue(uctx.ctx, j_e);
        let l_args: [1]JSValue = [j_e];
        const l_res = JS_Call(uctx.ctx, eval_lin_fn, uctx.global_obj, 1, unsafe { @ptrCast(&l_args[0]) });
        if (jsIsException(l_res)) {
            ugClearEx(uctx.ctx);
        } else {
            defer JS_FreeValue(uctx.ctx, l_res);
            if (!ugIsNullOrUndef(l_res)) {
                let s_len: usize = 0;
                const s_ptr = JS_ToCStringLen2(uctx.ctx, &s_len, l_res, 0);
                if (s_ptr != null) {
                    defer JS_FreeCString(uctx.ctx, s_ptr);
                    const s_slice = unsafe { s_ptr.?[0..s_len] };
                    const duped = ugDupe(uctx.alloc, s_slice) catch return expr;
                    return duped;
                }
            }
        }
    }
    return ugEvalLinLenPctTok(uctx, expr, font_size, ch_unit_text, ex_unit_text);
}

fn ugShapeResolvePos(
    uctx: UgCtx,
    pt: []const []const u8,
    element: JSValue,
    font_size: f64,
    ch_unit_text: f64,
    ex_unit_text: f64,
    eval_lin_fn: JSValue,
    eval_sign_fn: JSValue,
): []const u8 {
    const is_x = struct {
        static fn f(w: []const u8): bool { return std.mem.eql(u8, w, "left") || std.mem.eql(u8, w, "right"); }
    }.f;
    const is_y = struct {
        static fn f(w: []const u8): bool { return std.mem.eql(u8, w, "top") || std.mem.eql(u8, w, "bottom"); }
    }.f;
    const is_kw = struct {
        static fn f(w: []const u8): bool { return is_x(w) || is_y(w) || std.mem.eql(u8, w, "center"); }
    }.f;

    const axis_val = struct {
        static fn f(
            uc: UgCtx,
            kw: []const u8,
            off: ([]const u8)?,
            el: JSValue,
            fs: f64,
            ch_u: f64,
            ex_u: f64,
            lin_fn: JSValue,
            sign_fn: JSValue,
        ): []const u8 {
            if (off != null) {
                const ev = ugShapeEvalTok(uc, off.?, el, fs, ch_u, ex_u, lin_fn, sign_fn);
                if (std.mem.eql(u8, kw, "right") || std.mem.eql(u8, kw, "bottom")) {
                    return ugSub100Sum(uc.alloc, ev, null);
                }
                return ev;
            }
            if (std.mem.eql(u8, kw, "left") || std.mem.eql(u8, kw, "top")) return "0%";
            if (std.mem.eql(u8, kw, "center")) return "50%";
            if (std.mem.eql(u8, kw, "right") || std.mem.eql(u8, kw, "bottom")) return "100%";
            return ugShapeEvalTok(uc, kw, el, fs, ch_u, ex_u, lin_fn, sign_fn);
        }
    }.f;

    if (pt.len == 1) {
        const t0 = ugToLowerAlloc(uctx.alloc, pt[0]);
        const v0 = axis_val(uctx, t0, null, element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
        if (is_y(t0)) return std.fmt.allocPrint(uctx.alloc, "50% {s}", .{v0}) catch "";
        return std.fmt.allocPrint(uctx.alloc, "{s} 50%", .{v0}) catch "";
    }
    if (pt.len == 2) {
        const a = ugToLowerAlloc(uctx.alloc, pt[0]);
        const b = ugToLowerAlloc(uctx.alloc, pt[1]);
        const va = axis_val(uctx, a, null, element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
        const vb = axis_val(uctx, b, null, element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
        if (is_y(a) && (is_x(b) || std.mem.eql(u8, b, "center"))) {
            return std.fmt.allocPrint(uctx.alloc, "{s} {s}", .{vb, va}) catch "";
        }
        return std.fmt.allocPrint(uctx.alloc, "{s} {s}", .{va, vb}) catch "";
    }

    let x_kw: []const u8 = "center";
    let x_off: ([]const u8)? = null;
    let y_kw: []const u8 = "center";
    let y_off: ([]const u8)? = null;
    let idx: usize = 0;
    while (idx < pt.len) : (idx += 1) {
        const w = ugToLowerAlloc(uctx.alloc, pt[idx]);
        const nxt: ([]const u8)? = if (idx + 1 < pt.len) pt[idx + 1] else null;
        let nxt_is_off = false;
        if (nv := nxt) {
            nxt_is_off = !is_kw(ugToLowerAlloc(uctx.alloc, nv));
        }
        if (is_x(w)) {
            x_kw = w;
            if (nxt_is_off) { x_off = nxt; idx += 1; }
        } else if (is_y(w)) {
            y_kw = w;
            if (nxt_is_off) { y_off = nxt; idx += 1; }
        } else if (std.mem.eql(u8, w, "center")) {
            if (idx == 0) x_kw = "center" else y_kw = "center";
        }
    }
    const xv = axis_val(uctx, x_kw, x_off, element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
    const yv = axis_val(uctx, y_kw, y_off, element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
    return std.fmt.allocPrint(uctx.alloc, "{s} {s}", .{xv, yv}) catch "";
}

fn ugTokenizeSvgPath(alloc: std.mem.Allocator, raw_d: []const u8): [][]const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    defer out.deinit();
    let i: usize = 0;
    while (i < raw_d.len) {
        const c = raw_d[i];
        if (ugIsAlpha(c)) {
            out.push(raw_d[i .. i + 1]) catch {};
            i += 1;
            continue;
        }
        if (nu := ugParseNumberPrefix(raw_d, i)) {
            if (nu.unit.len == 0) {
                out.push(raw_d[i..nu.end_pos]) catch {};
                i = nu.end_pos;
                continue;
            }
        }
        i += 1;
    }
    return out.toOwnedSlice() catch [];
}

const UgShapeResult = struct {
    res: []const u8,
    tail: []const u8,
};

fn ugEvalBasicShapeComputedWithCtx(
    uctx: UgCtx,
    shape_input: []const u8,
    element: JSValue,
    font_size: f64,
    ch_unit_text: f64,
    ex_unit_text: f64,
    eval_lin_fn: JSValue,
    eval_sign_fn: JSValue,
): UgShapeResult {
    const fns: [8][]const u8 = ["inset(", "circle(", "ellipse(", "polygon(", "shape(", "rect(", "xywh(", "path("];
    let matched_fn: []const u8 = "";
    for (p of fns) {
        if (ugStartsWithIgnoreCase(shape_input, p)) {
            matched_fn = p[0 .. p.len - 1];
            break;
        }
    }
    if (matched_fn.len == 0) return UgShapeResult{ res: shape_input, tail: "" };
    const fn_name = ugToLowerAlloc(uctx.alloc, matched_fn);

    let d: usize = 1;
    let i: usize = matched_fn.len + 1;
    let q: u8 = 0;
    while (i < shape_input.len && d > 0) : (i += 1) {
        const ch = shape_input[i];
        if (q != 0) {
            if (ch == '\\' && i + 1 < shape_input.len) {
                i += 1;
            } else if (ch == q) {
                q = 0;
            }
            continue;
        }
        if (ch == '"' || ch == '\'') { q = ch; continue; }
        if (ch == '(') d += 1 else if (ch == ')') d -= 1;
    }
    if (d != 0) return UgShapeResult{ res: shape_input, tail: "" };

    const inner = ugTrim(shape_input[matched_fn.len + 1 .. i - 1]);
    const tail = ugTrim(shape_input[i..]);
    let res: []const u8 = shape_input;

    if (std.mem.eql(u8, fn_name, "circle") || std.mem.eql(u8, fn_name, "ellipse")) {
        const toks = ugSplitWsTopLevel(uctx.alloc, inner);
        let at_i: usize? = null;
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            if (ugEqlIgnoreCase(toks[ti], "at")) { at_i = ti; break; }
        }
        const pre_end = at_i ?? toks.len;
        let pre = ManagedVec<[]const u8>.init(uctx.alloc);
        defer pre.deinit();
        for (t of toks[0..pre_end]) {
            pre.push(ugClamp0(ugShapeEvalTok(uctx, t, element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn))) catch {};
        }
        let pos_str: []const u8 = "";
        if (ai := at_i) {
            if (ai + 1 < toks.len) {
                pos_str = ugShapeResolvePos(uctx, toks[ai + 1 ..], element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
            }
        }
        const pre_str = std.mem.join(uctx.alloc, " ", pre.items) catch "";
        if (pos_str.len > 0) {
            if (pre_str.len > 0) {
                res = std.fmt.allocPrint(uctx.alloc, "{s}({s} at {s})", .{fn_name, pre_str, pos_str}) catch shape_input;
            } else {
                res = std.fmt.allocPrint(uctx.alloc, "{s}(at {s})", .{fn_name, pos_str}) catch shape_input;
            }
        } else {
            res = std.fmt.allocPrint(uctx.alloc, "{s}({s})", .{fn_name, pre_str}) catch shape_input;
        }
    } else if (std.mem.eql(u8, fn_name, "inset")) {
        const toks = ugSplitWsTopLevel(uctx.alloc, inner);
        let r_i: usize? = null;
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            if (ugEqlIgnoreCase(toks[ti], "round")) { r_i = ti; break; }
        }
        const pre_end = r_i ?? toks.len;
        let pre_raw = ManagedVec<[]const u8>.init(uctx.alloc);
        defer pre_raw.deinit();
        for (t of toks[0..pre_end]) {
            const ev_t = if (ugIsCalcZeroPctPx(t)) t else ugShapeEvalTok(uctx, t, element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
            pre_raw.push(ev_t) catch {};
        }
        const pre = ugCollapse4(uctx.alloc, pre_raw.items);
        let post_str: []const u8 = "";
        if (ri := r_i) {
            let r_toks = ManagedVec<[]const u8>.init(uctx.alloc);
            defer r_toks.deinit();
            let all_zero_or_slash = true;
            let slash_idx: usize? = null;
            for (t of toks[ri + 1 ..]) {
                const rt = if (std.mem.eql(u8, t, "/")) "/" else ugClamp0(ugShapeEvalTok(uctx, t, element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn));
                if (!std.mem.eql(u8, rt, "0px") && !std.mem.eql(u8, rt, "0%") && !std.mem.eql(u8, rt, "/")) all_zero_or_slash = false;
                if (slash_idx == null && std.mem.eql(u8, rt, "/")) slash_idx = r_toks.items.len;
                r_toks.push(rt) catch {};
            }
            if (!all_zero_or_slash) {
                if (sl := slash_idx) {
                    const rx = std.mem.join(uctx.alloc, " ", ugCollapse4(uctx.alloc, r_toks.items[0..sl])) catch "";
                    const ry = std.mem.join(uctx.alloc, " ", ugCollapse4(uctx.alloc, r_toks.items[sl + 1 ..])) catch "";
                    if (std.mem.eql(u8, rx, ry)) {
                        post_str = std.fmt.allocPrint(uctx.alloc, " round {s}", .{rx}) catch "";
                    } else {
                        post_str = std.fmt.allocPrint(uctx.alloc, " round {s} / {s}", .{rx, ry}) catch "";
                    }
                } else {
                    const rj = std.mem.join(uctx.alloc, " ", ugCollapse4(uctx.alloc, r_toks.items)) catch "";
                    post_str = std.fmt.allocPrint(uctx.alloc, " round {s}", .{rj}) catch "";
                }
            }
        }
        const pre_j = std.mem.join(uctx.alloc, " ", pre) catch "";
        res = std.fmt.allocPrint(uctx.alloc, "inset({s}{s})", .{pre_j, post_str}) catch shape_input;
    } else if (std.mem.eql(u8, fn_name, "rect") || std.mem.eql(u8, fn_name, "xywh")) {
        const toks = ugSplitWsTopLevel(uctx.alloc, inner);
        let r_i: usize? = null;
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            if (ugEqlIgnoreCase(toks[ti], "round")) { r_i = ti; break; }
        }
        const raw4 = toks[0 .. r_i ?? toks.len];
        let t_val: []const u8 = "0%";
        let r_val: []const u8 = "0%";
        let b_val: []const u8 = "0%";
        let l_val: []const u8 = "0%";
        if (std.mem.eql(u8, fn_name, "rect") && raw4.len >= 4) {
            t_val = if (ugEqlIgnoreCase(raw4[0], "auto")) "0%" else ugShapeEvalTok(uctx, raw4[0], element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
            r_val = if (ugEqlIgnoreCase(raw4[1], "auto")) "0%" else ugSub100Sum(uctx.alloc, ugShapeEvalTok(uctx, raw4[1], element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn), null);
            b_val = if (ugEqlIgnoreCase(raw4[2], "auto")) "0%" else ugSub100Sum(uctx.alloc, ugShapeEvalTok(uctx, raw4[2], element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn), null);
            l_val = if (ugEqlIgnoreCase(raw4[3], "auto")) "0%" else ugShapeEvalTok(uctx, raw4[3], element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
        } else if (std.mem.eql(u8, fn_name, "xywh") && raw4.len >= 4) {
            const x_ev = ugShapeEvalTok(uctx, raw4[0], element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
            const y_ev = ugShapeEvalTok(uctx, raw4[1], element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
            const w_ev = ugShapeEvalTok(uctx, raw4[2], element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
            const h_ev = ugShapeEvalTok(uctx, raw4[3], element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn);
            l_val = x_ev;
            t_val = y_ev;
            r_val = ugSub100Sum(uctx.alloc, x_ev, w_ev);
            b_val = ugSub100Sum(uctx.alloc, y_ev, h_ev);
        }
        const sides_arr: [4][]const u8 = [t_val, r_val, b_val, l_val];
        const sides = ugCollapse4(uctx.alloc, &sides_arr);
        let post_str: []const u8 = "";
        if (ri := r_i) {
            let r_toks = ManagedVec<[]const u8>.init(uctx.alloc);
            defer r_toks.deinit();
            let all_zero_or_slash = true;
            for (t of toks[ri + 1 ..]) {
                const rt = if (std.mem.eql(u8, t, "/")) "/" else ugClamp0(ugShapeEvalTok(uctx, t, element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn));
                if (!std.mem.eql(u8, rt, "0px") && !std.mem.eql(u8, rt, "0%") && !std.mem.eql(u8, rt, "/")) all_zero_or_slash = false;
                r_toks.push(rt) catch {};
            }
            if (!all_zero_or_slash) {
                const rj = std.mem.join(uctx.alloc, " ", r_toks.items) catch "";
                post_str = std.fmt.allocPrint(uctx.alloc, " round {s}", .{rj}) catch "";
            }
        }
        const sj = std.mem.join(uctx.alloc, " ", sides) catch "";
        res = std.fmt.allocPrint(uctx.alloc, "inset({s}{s})", .{sj, post_str}) catch shape_input;
    } else if (std.mem.eql(u8, fn_name, "path")) {
        let is_evenodd = false;
        let str_tok = inner;
        if (ci := std.mem.indexOfScalar(u8, inner, ',')) {
            const p0 = ugTrim(inner[0..ci]);
            if (ugEqlIgnoreCase(p0, "nonzero") || ugEqlIgnoreCase(p0, "evenodd")) {
                if (ugEqlIgnoreCase(p0, "evenodd")) is_evenodd = true;
                str_tok = ugTrim(inner[ci + 1 ..]);
            }
        }
        let raw_d = str_tok;
        if (raw_d.len > 0 && (raw_d[0] == '\'' || raw_d[0] == '"')) raw_d = raw_d[1..];
        if (raw_d.len > 0 && (raw_d[raw_d.len - 1] == '\'' || raw_d[raw_d.len - 1] == '"')) raw_d = raw_d[0 .. raw_d.len - 1];
        raw_d = ugTrim(raw_d);

        const toks = ugTokenizeSvgPath(uctx.alloc, raw_d);
        let ti: usize = 0;
        let cmd: u8 = 0;
        let cx: f64 = 0.0;
        let cy: f64 = 0.0;
        let sx: f64 = 0.0;
        let sy: f64 = 0.0;
        let out = ManagedVec<[]const u8>.init(uctx.alloc);
        defer out.deinit();

        const is_num = struct {
            static fn f(tk_arr: []const []const u8, idx: usize): bool {
                if (idx >= tk_arr.len) return false;
                const s0 = tk_arr[idx];
                return !(s0.len == 1 && ugIsAlpha(s0[0]));
            }
        }.f;
        const next_n = struct {
            static fn f(tk_arr: []const []const u8, idx: *usize): f64 {
                const parsed_val = std.fmt.parseFloat(f64, tk_arr[idx.*]) catch 0.0;
                idx.* += 1;
                return parsed_val;
            }
        }.f;

        while (ti < toks.len) {
            if (toks[ti].len == 1 && ugIsAlpha(toks[ti][0])) {
                cmd = toks[ti][0];
                ti += 1;
            }
            if (cmd == 0) break;
            const up = if (cmd >= 'a' && cmd <= 'z') (cmd - 32) else cmd;
            const rel = cmd != up;
            if (up == 'Z') {
                cx = sx;
                cy = sy;
                out.push("Z") catch {};
                cmd = 0;
                continue;
            }
            if (!is_num(toks, ti)) break;
            if (up == 'M') {
                let first = true;
                while (is_num(toks, ti)) {
                    const x = next_n(toks, &ti);
                    const y = next_n(toks, &ti);
                    cx = if (rel) (cx + x) else x;
                    cy = if (rel) (cy + y) else y;
                    if (first) {
                        sx = cx;
                        sy = cy;
                        out.push("M") catch {};
                        out.push(ugFmtFixed6(uctx.alloc, cx)) catch {};
                        out.push(ugFmtFixed6(uctx.alloc, cy)) catch {};
                        first = false;
                        cmd = if (rel) 'l' else 'L';
                    } else {
                        out.push("L") catch {};
                        out.push(ugFmtFixed6(uctx.alloc, cx)) catch {};
                        out.push(ugFmtFixed6(uctx.alloc, cy)) catch {};
                    }
                }
            } else if (up == 'L' || up == 'T') {
                const op_s: []const u8 = if (up == 'L') "L" else "T";
                while (is_num(toks, ti)) {
                    const x = next_n(toks, &ti);
                    const y = next_n(toks, &ti);
                    cx = if (rel) (cx + x) else x;
                    cy = if (rel) (cy + y) else y;
                    out.push(op_s) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, cx)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, cy)) catch {};
                }
            } else if (up == 'H') {
                while (is_num(toks, ti)) {
                    const x = next_n(toks, &ti);
                    cx = if (rel) (cx + x) else x;
                    out.push("H") catch {};
                    out.push(ugFmtFixed6(uctx.alloc, cx)) catch {};
                }
            } else if (up == 'V') {
                while (is_num(toks, ti)) {
                    const y = next_n(toks, &ti);
                    cy = if (rel) (cy + y) else y;
                    out.push("V") catch {};
                    out.push(ugFmtFixed6(uctx.alloc, cy)) catch {};
                }
            } else if (up == 'C') {
                const op_s: []const u8 = if (rel) "c" else "C";
                while (is_num(toks, ti)) {
                    const x1 = next_n(toks, &ti);
                    const y1 = next_n(toks, &ti);
                    const x2 = next_n(toks, &ti);
                    const y2 = next_n(toks, &ti);
                    const x = next_n(toks, &ti);
                    const y = next_n(toks, &ti);
                    cx = if (rel) (cx + x) else x;
                    cy = if (rel) (cy + y) else y;
                    out.push(op_s) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, x1)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, y1)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, x2)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, y2)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, x)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, y)) catch {};
                }
            } else if (up == 'S' || up == 'Q') {
                const op_s: []const u8 = if (cmd == 's') "s" else if (cmd == 'S') "S" else if (cmd == 'q') "q" else "Q";
                while (is_num(toks, ti)) {
                    const x1 = next_n(toks, &ti);
                    const y1 = next_n(toks, &ti);
                    const x = next_n(toks, &ti);
                    const y = next_n(toks, &ti);
                    cx = if (rel) (cx + x) else x;
                    cy = if (rel) (cy + y) else y;
                    out.push(op_s) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, x1)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, y1)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, x)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, y)) catch {};
                }
            } else if (up == 'A') {
                const op_s: []const u8 = if (rel) "a" else "A";
                while (is_num(toks, ti)) {
                    const rx = next_n(toks, &ti);
                    const ry = next_n(toks, &ti);
                    const rot = next_n(toks, &ti);
                    const large = next_n(toks, &ti);
                    const sweep = next_n(toks, &ti);
                    const x = next_n(toks, &ti);
                    const y = next_n(toks, &ti);
                    cx = if (rel) (cx + x) else x;
                    cy = if (rel) (cy + y) else y;
                    out.push(op_s) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, rx)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, ry)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, rot)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, large)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, sweep)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, x)) catch {};
                    out.push(ugFmtFixed6(uctx.alloc, y)) catch {};
                }
            } else {
                break;
            }
        }
        const oj = std.mem.join(uctx.alloc, " ", out.items) catch "";
        const fr_prefix: []const u8 = if (is_evenodd) "evenodd, " else "";
        res = std.fmt.allocPrint(uctx.alloc, "path({s}\"{s}\")", .{fr_prefix, oj}) catch shape_input;
    } else {
        let segs = ManagedVec<[]const u8>.init(uctx.alloc);
        defer segs.deinit();
        let cur = OwnedBytes.init(uctx.alloc);
        defer cur.deinit();
        let pd: usize = 0;
        for (c of inner) {
            if (c == '(') pd += 1 else if (c == ')' && pd > 0) pd -= 1;
            if (pd == 0 && c == ',') {
                if (seg_s := cur.toOwnedSlice() catch null) {
                    segs.push(ugTrim(seg_s)) catch {};
                }
            } else {
                cur.appendByte(c) catch {};
            }
        }
        const last_seg = ugTrim(cur.items);
        if (last_seg.len > 0) {
            if (seg_s := ugDupe(uctx.alloc, last_seg) catch null) {
                segs.push(seg_s) catch {};
            }
        }

        let out_segs = ManagedVec<[]const u8>.init(uctx.alloc);
        defer out_segs.deinit();
        const is_shape = std.mem.eql(u8, fn_name, "shape");
        for (seg of segs.items) {
            const w_toks = ugSplitWsTopLevel(uctx.alloc, seg);
            let out_w = ManagedVec<[]const u8>.init(uctx.alloc);
            defer out_w.deinit();
            for (tk of w_toks) {
                if (is_shape) {
                    const tl = ugToLowerAlloc(uctx.alloc, tk);
                    if (std.mem.eql(u8, tl, "left") || std.mem.eql(u8, tl, "top") ||
                        std.mem.eql(u8, tl, "x-start") || std.mem.eql(u8, tl, "y-start")) {
                        out_w.push("0%") catch {};
                        continue;
                    }
                    if (std.mem.eql(u8, tl, "center")) {
                        out_w.push("50%") catch {};
                        continue;
                    }
                    if (std.mem.eql(u8, tl, "right") || std.mem.eql(u8, tl, "bottom") ||
                        std.mem.eql(u8, tl, "x-end") || std.mem.eql(u8, tl, "y-end")) {
                        out_w.push("100%") catch {};
                        continue;
                    }
                    if (nu := ugParseNumberPrefix(tl, 0)) {
                        if (nu.end_pos == tl.len && (std.mem.eql(u8, nu.unit, "deg") ||
                            std.mem.eql(u8, nu.unit, "rad") || std.mem.eql(u8, nu.unit, "grad") ||
                            std.mem.eql(u8, nu.unit, "turn"))) {
                            if (deg := ugEvalCssAngleDeg(uctx, tl)) {
                                if (!std.math.isNan(deg) && !std.math.isInf(deg)) {
                                    out_w.push(std.fmt.allocPrint(uctx.alloc, "{s}deg", .{ugFmtFixed6(uctx.alloc, deg)}) catch tk) catch {};
                                    continue;
                                }
                            }
                        }
                    }
                }
                out_w.push(ugShapeEvalTok(uctx, tk, element, font_size, ch_unit_text, ex_unit_text, eval_lin_fn, eval_sign_fn)) catch {};
            }
            out_segs.push(std.mem.join(uctx.alloc, " ", out_w.items) catch "") catch {};
        }

        let start_seg: usize = 0;
        if (std.mem.eql(u8, fn_name, "polygon") && out_segs.items.len > 1 && std.mem.eql(u8, out_segs.items[0], "round 0px")) {
            start_seg = 1;
        }
        const sj = std.mem.join(uctx.alloc, ", ", out_segs.items[start_seg..]) catch "";
        res = std.fmt.allocPrint(uctx.alloc, "{s}({s})", .{fn_name, sj}) catch shape_input;
    }

    return UgShapeResult{ res: res, tail: tail };
}

// =========================================================================
// 9. QJS Entrypoints
// =========================================================================

@c fn qjs_win_formatCssPx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "0px");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const n_opt = ugJsToF64Opt(ctx, unsafe { argv[0] });
    if (n_opt == null) return jsNewString(ctx, "0px");
    return jsNewString(ctx, ugFormatCssPx(arena.allocator(), n_opt.?));
}

@c fn qjs_win_getViewportMetricsForElement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };
    const el = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const vp = ugGetViewportMetrics(uctx, el);
    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, obj, "vw", jsFloat(vp.vw));
    * = JS_SetPropertyStr(ctx, obj, "vh", jsFloat(vp.vh));
    * = JS_SetPropertyStr(ctx, obj, "vi", jsFloat(vp.vi));
    * = JS_SetPropertyStr(ctx, obj, "vb", jsFloat(vp.vb));
    return obj;
}

@c fn qjs_win_resolveComputedUrlString(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const raw_val = unsafe { argv[0] };
    if (raw_val.tag != JS_TAG_STRING) return JS_DupValue(ctx, raw_val);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };
    const raw_str = ugJsToStr(uctx, raw_val);
    const el = if (argc >= 2) unsafe { argv[1] } else jsNull();
    const res = ugResolveComputedUrlString(uctx, raw_str, el);
    return jsNewString(ctx, res);
}

@c fn qjs_win_evalCssLengthExpr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const expr_val = unsafe { argv[0] };
    if (expr_val.tag != JS_TAG_STRING) return jsNull();
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };

    const expr = ugJsToStr(uctx, expr_val);
    const ref_px_opt: f64? = if (argc >= 2) ugJsToF64Opt(ctx, unsafe { argv[1] }) else null;
    const fs_px: f64 = (if (argc >= 3) ugJsToF64Opt(ctx, unsafe { argv[2] }) else null) ?? 16.0;
    const lh_px_opt: f64? = if (argc >= 4) ugJsToF64Opt(ctx, unsafe { argv[3] }) else null;

    if (res := ugEvalCssLengthExpr(uctx, expr, ref_px_opt, fs_px, lh_px_opt)) {
        return jsFloat(res);
    }
    return jsNull();
}

@c fn qjs_win_hasLayoutBox(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };
    return jsBool(ugHasLayoutBox(uctx, unsafe { argv[0] }, unsafe { argv[1] }));
}

@c fn qjs_win_syncAnimMapForUsedSize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };
    ugSyncAnimMapForUsedSize(uctx, unsafe { argv[0] }, unsafe { argv[1] });
    return jsUndefined();
}

@c fn qjs_win_computeElementUsedWidthPx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };
    const el = if (argc >= 1) unsafe { argv[0] } else jsNull();
    let depth: i32 = 0;
    if (argc >= 2 && !ugIsNullOrUndef(unsafe { argv[1] })) {
        * = JS_ToInt32(ctx, &depth, unsafe { argv[1] });
    }
    const visited = if (argc >= 3) unsafe { argv[2] } else jsNull();
    return jsFloat(ugComputeElementUsedWidthPx(uctx, el, depth, visited));
}

@c fn qjs_win_computeElementUsedHeightPx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };
    const el = if (argc >= 1) unsafe { argv[0] } else jsNull();
    let depth: i32 = 0;
    if (argc >= 2 && !ugIsNullOrUndef(unsafe { argv[1] })) {
        * = JS_ToInt32(ctx, &depth, unsafe { argv[1] });
    }
    const from_pw = if (argc >= 3) (JS_ToBool(ctx, unsafe { argv[2] }) > 0) else false;
    return jsFloat(ugComputeElementUsedHeightPx(uctx, el, depth, from_pw));
}

@c fn qjs_win_findStickyScrollportSize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFloat(600.0);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };
    const axis = ugJsToStr(uctx, unsafe { argv[1] });
    return jsFloat(ugFindStickyScrollportSize(uctx, unsafe { argv[0] }, axis));
}

@c fn qjs_win_evalCssAngleDeg(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const expr_val = unsafe { argv[0] };
    if (expr_val.tag != JS_TAG_STRING) return jsNull();
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };
    const expr = ugJsToStr(uctx, expr_val);
    if (res := ugEvalCssAngleDeg(uctx, expr)) {
        return jsFloat(res);
    }
    return jsNull();
}

@c fn qjs_win_resolveTextShadowValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "none");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };
    const raw = ugJsToStr(uctx, unsafe { argv[0] });
    const fs = (if (argc >= 2) ugJsToF64Opt(ctx, unsafe { argv[1] }) else null) ?? 16.0;
    const el_color = if (argc >= 3) ugJsToStr(uctx, unsafe { argv[2] }) else "";
    return jsNewString(ctx, ugResolveTextShadowValue(uctx, raw, fs, el_color));
}

@c fn qjs_win_makeEvalLinLenPctTok(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const fs = (if (argc >= 1) ugJsToF64Opt(ctx, unsafe { argv[0] }) else null) ?? 16.0;
    const ch_u = (if (argc >= 2) ugJsToF64Opt(ctx, unsafe { argv[1] }) else null) ?? 8.0;
    const ex_u = (if (argc >= 3) ugJsToF64Opt(ctx, unsafe { argv[2] }) else null) ?? 8.0;
    let fdata: [3]JSValue = [jsFloat(fs), jsFloat(ch_u), jsFloat(ex_u)];
    return JS_NewCFunctionData2(ctx, qjs_ug_lin_len_pct_tok, "evalLinLenPctTok", 1, 0, 3, unsafe { @ptrCast(&fdata[0]) });
}

@c fn qjs_win_evalBasicShapeComputedWithCtx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const uctx = UgCtx{ ctx: ctx, global_obj: global_obj, alloc: arena.allocator() };

    const shape_input = if (argc >= 1) ugJsToStr(uctx, unsafe { argv[0] }) else "";
    const element = if (argc >= 2) unsafe { argv[1] } else jsNull();
    const fs = (if (argc >= 3) ugJsToF64Opt(ctx, unsafe { argv[2] }) else null) ?? 16.0;
    const ch_u = (if (argc >= 4) ugJsToF64Opt(ctx, unsafe { argv[3] }) else null) ?? 8.0;
    const ex_u = (if (argc >= 5) ugJsToF64Opt(ctx, unsafe { argv[4] }) else null) ?? 8.0;
    const lin_fn = if (argc >= 6) unsafe { argv[5] } else jsNull();
    const sign_fn = if (argc >= 7) unsafe { argv[6] } else jsNull();

    const r = ugEvalBasicShapeComputedWithCtx(uctx, shape_input, element, fs, ch_u, ex_u, lin_fn, sign_fn);
    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, obj, "res", jsNewString(ctx, r.res));
    * = JS_SetPropertyStr(ctx, obj, "tail", jsNewString(ctx, r.tail));
    return obj;
}

// =========================================================================
// 10. Registration Entrypoint
// =========================================================================

pub fn registerWindowCssUsedGeom(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_win_formatCssPx", qjs_win_formatCssPx, 1);
    defineMethod(ctx, global, "__capsurf_win_getViewportMetricsForElement", qjs_win_getViewportMetricsForElement, 1);
    defineMethod(ctx, global, "__capsurf_win_resolveComputedUrlString", qjs_win_resolveComputedUrlString, 2);
    defineMethod(ctx, global, "__capsurf_win_evalCssLengthExpr", qjs_win_evalCssLengthExpr, 4);
    defineMethod(ctx, global, "__capsurf_win_hasLayoutBox", qjs_win_hasLayoutBox, 2);
    defineMethod(ctx, global, "__capsurf_win_syncAnimMapForUsedSize", qjs_win_syncAnimMapForUsedSize, 2);
    defineMethod(ctx, global, "__capsurf_win_computeElementUsedWidthPx", qjs_win_computeElementUsedWidthPx, 3);
    defineMethod(ctx, global, "__capsurf_win_computeElementUsedHeightPx", qjs_win_computeElementUsedHeightPx, 3);
    defineMethod(ctx, global, "__capsurf_win_findStickyScrollportSize", qjs_win_findStickyScrollportSize, 2);
    defineMethod(ctx, global, "__capsurf_win_evalCssAngleDeg", qjs_win_evalCssAngleDeg, 1);
    defineMethod(ctx, global, "__capsurf_win_resolveTextShadowValue", qjs_win_resolveTextShadowValue, 3);
    defineMethod(ctx, global, "__capsurf_win_makeEvalLinLenPctTok", qjs_win_makeEvalLinLenPctTok, 3);
    defineMethod(ctx, global, "__capsurf_win_evalBasicShapeComputedWithCtx", qjs_win_evalBasicShapeComputedWithCtx, 7);
}
