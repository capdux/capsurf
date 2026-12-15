// src/js/impl/observer_impl.cp
// Native CP implementation for IntersectionObserverEntry, IntersectionObserver, and ResizeObserver.

import { getHostMilliTimestamp } from "../../eval/host_clock.cp";
import { registerObservableClasses } from "./observable_impl.cp";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_UNDEFINED,
    JS_TAG_NULL,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_IsFunction,
    JS_GetException,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsToBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowRangeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

@c {
    "quickjs.h",
    fn JS_EnqueueJob(
        ctx: *JSContext,
        job_func: (@c fn(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue),
        argc: i32,
        argv: [*]const JSValue!,
    ): i32;
}

pub let g_io_entry_class_id: u32 = 0;
pub let g_io_class_id: u32 = 0;
pub let g_ro_class_id: u32 = 0;

// ---------------------------------------------------------------------------
// Shared JS Helpers
// ---------------------------------------------------------------------------

fn isJsObject(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn sameJsObject(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn getArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) {
        return unsafe { argv[usize(idx)] };
    }
    return jsUndefined();
}

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn toFiniteFloat(ctx: *JSContext, val: JSValue, default_val: f64): f64 {
    if (jsIsUndefined(val)) return default_val;
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, val) < 0) {
        clearPendingException(ctx);
        return default_val;
    }
    if (std.math.isNan(out)) return default_val;
    return out;
}

fn toNumberStrict(ctx: *JSContext, val: JSValue): f64? {
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, val) < 0) {
        return null;
    }
    return out;
}

fn jsValToAllocString(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const cstr_opt = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr_opt == null) {
        clearPendingException(ctx);
        return null;
    }
    const cstr = cstr_opt.?;
    const slice = unsafe { cstr[0..len] };
    const copy = std.heap.c_allocator.dupe(u8, slice) catch {
        JS_FreeCString(ctx, cstr_opt);
        return null;
    };
    JS_FreeCString(ctx, cstr_opt);
    return copy;
}

fn getPropFloat(ctx: *JSContext, obj: JSValue, key: [*c]const u8, default_val: f64): f64 {
    const v = JS_GetPropertyStr(ctx, obj, key);
    defer JS_FreeValue(ctx, v);
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return default_val;
    }
    return toFiniteFloat(ctx, v, default_val);
}

fn getPropFloatOr(ctx: *JSContext, obj: JSValue, key1: [*c]const u8, key2: [*c]const u8, default_val: f64): f64 {
    const v1 = JS_GetPropertyStr(ctx, obj, key1);
    if (jsIsException(v1)) {
        clearPendingException(ctx);
        return default_val;
    }
    if (!jsIsUndefined(v1)) {
        const res = toFiniteFloat(ctx, v1, default_val);
        JS_FreeValue(ctx, v1);
        return res;
    }
    JS_FreeValue(ctx, v1);
    return getPropFloat(ctx, obj, key2, default_val);
}

fn makeDOMRectReadOnly(ctx: *JSContext, x: f64, y: f64, w: f64, h: f64): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = JS_GetPropertyStr(ctx, global, "DOMRectReadOnly");
    defer JS_FreeValue(ctx, ctor);
    if (!jsIsUndefined(ctor) && !jsIsException(ctor) && JS_IsFunction(ctx, ctor)) {
        let args: [4]JSValue = [jsFloat(x), jsFloat(y), jsFloat(w), jsFloat(h)];
        const rect = unsafe { JS_CallConstructor(ctx, ctor, 4, @ptrCast(&args)) };
        if (!jsIsException(rect)) {
            return rect;
        }
        clearPendingException(ctx);
    }
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;
    * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(x));
    * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(y));
    * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(w));
    * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(h));
    * = JS_SetPropertyStr(ctx, obj, "top", jsFloat(if (h >= 0.0) y else y + h));
    * = JS_SetPropertyStr(ctx, obj, "left", jsFloat(if (w >= 0.0) x else x + w));
    * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(if (w >= 0.0) x + w else x));
    * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(if (h >= 0.0) y + h else y));
    return obj;
}

fn toIoRectReadOnly(ctx: *JSContext, val: JSValue): JSValue {
    if (!isJsObject(val)) {
        return makeDOMRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);
    }
    const x = getPropFloatOr(ctx, val, "x", "left", 0.0);
    const y = getPropFloatOr(ctx, val, "y", "top", 0.0);

    let w: f64 = 0.0;
    const wv = JS_GetPropertyStr(ctx, val, "width");
    if (jsIsException(wv)) {
        clearPendingException(ctx);
    } else if (!jsIsUndefined(wv)) {
        w = toFiniteFloat(ctx, wv, 0.0);
        JS_FreeValue(ctx, wv);
    } else {
        JS_FreeValue(ctx, wv);
        w = getPropFloat(ctx, val, "right", 0.0) - x;
        if (std.math.isNan(w)) w = 0.0;
    }

    let h: f64 = 0.0;
    const hv = JS_GetPropertyStr(ctx, val, "height");
    if (jsIsException(hv)) {
        clearPendingException(ctx);
    } else if (!jsIsUndefined(hv)) {
        h = toFiniteFloat(ctx, hv, 0.0);
        JS_FreeValue(ctx, hv);
    } else {
        JS_FreeValue(ctx, hv);
        h = getPropFloat(ctx, val, "bottom", 0.0) - y;
        if (std.math.isNan(h)) h = 0.0;
    }

    return makeDOMRectReadOnly(ctx, x, y, w, h);
}

fn getNowMs(ctx: *JSContext): f64 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const perf = JS_GetPropertyStr(ctx, global, "performance");
    defer JS_FreeValue(ctx, perf);
    if (isJsObject(perf)) {
        const now_fn = JS_GetPropertyStr(ctx, perf, "now");
        defer JS_FreeValue(ctx, now_fn);
        if (JS_IsFunction(ctx, now_fn)) {
            let empty_args: [0]JSValue = [];
            const res = unsafe { JS_Call(ctx, now_fn, perf, 0, @ptrCast(&empty_args)) };
            if (!jsIsException(res)) {
                const v = toFiniteFloat(ctx, res, 0.0);
                JS_FreeValue(ctx, res);
                return v;
            }
            clearPendingException(ctx);
        }
    }
    const ms = getHostMilliTimestamp();
    return f64(ms);
}

fn reportObserverError(ctx: *JSContext, err_val: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const rep_fn = JS_GetPropertyStr(ctx, global, "reportError");
    defer JS_FreeValue(ctx, rep_fn);
    if (JS_IsFunction(ctx, rep_fn)) {
        let args: [1]JSValue = [err_val];
        const r = unsafe { JS_Call(ctx, rep_fn, global, 1, @ptrCast(&args)) };
        if (jsIsException(r)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

// ---------------------------------------------------------------------------
// 1. IntersectionObserverEntry
// ---------------------------------------------------------------------------

struct IoEntryData {
    time: f64;
    root_bounds: JSValue;
    bounding_client_rect: JSValue;
    intersection_rect: JSValue;
    is_intersecting: bool;
    is_visible: bool;
    intersection_ratio: f64;
    target: JSValue;
}

@c fn qjs_io_entry_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_io_entry_class_id)) {
        const data = unsafe { @as(*IoEntryData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.root_bounds);
        JS_FreeValueRT(rt, data.bounding_client_rect);
        JS_FreeValueRT(rt, data.intersection_rect);
        JS_FreeValueRT(rt, data.target);
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_io_entry_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_io_entry_class_id)) {
        const data = unsafe { @as(*IoEntryData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.root_bounds, mark_func);
        JS_MarkValue(rt, data.bounding_client_rect, mark_func);
        JS_MarkValue(rt, data.intersection_rect, mark_func);
        JS_MarkValue(rt, data.target, mark_func);
    }
}

fn createIoEntryObj(
    ctx: *JSContext,
    time: f64,
    root_bounds: JSValue,
    bounding_client_rect: JSValue,
    intersection_rect: JSValue,
    is_intersecting: bool,
    is_visible: bool,
    intersection_ratio: f64,
    target: JSValue,
): JSValue {
    const obj = JS_NewObjectClass(ctx, g_io_entry_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, root_bounds);
        JS_FreeValue(ctx, bounding_client_rect);
        JS_FreeValue(ctx, intersection_rect);
        JS_FreeValue(ctx, target);
        return obj;
    }
    let data = std.heap.c_allocator.create(IoEntryData) catch {
        JS_FreeValue(ctx, root_bounds);
        JS_FreeValue(ctx, bounding_client_rect);
        JS_FreeValue(ctx, intersection_rect);
        JS_FreeValue(ctx, target);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = IoEntryData{
        time: time,
        root_bounds: root_bounds,
        bounding_client_rect: bounding_client_rect,
        intersection_rect: intersection_rect,
        is_intersecting: is_intersecting,
        is_visible: is_visible,
        intersection_ratio: intersection_ratio,
        target: target,
    };
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_io_entry_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserverEntry': Please use the 'new' operator.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserverEntry': 1 argument required.");
    }
    const init_val = getArg(argc, argv, 0);
    if (!isJsObject(init_val)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserverEntry': 1 argument required.");
    }

    const time = getPropFloat(ctx, init_val, "time", 0.0);

    const rb_raw = JS_GetPropertyStr(ctx, init_val, "rootBounds");
    let root_bounds = jsNull();
    if (jsIsException(rb_raw)) {
        clearPendingException(ctx);
    } else {
        if (jsToBool(ctx, rb_raw)) {
            root_bounds = toIoRectReadOnly(ctx, rb_raw);
        }
        JS_FreeValue(ctx, rb_raw);
    }

    const bcr_raw = JS_GetPropertyStr(ctx, init_val, "boundingClientRect");
    let bcr = jsNull();
    if (jsIsException(bcr_raw)) {
        clearPendingException(ctx);
        bcr = makeDOMRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);
    } else {
        bcr = toIoRectReadOnly(ctx, bcr_raw);
        JS_FreeValue(ctx, bcr_raw);
    }

    const ir_raw = JS_GetPropertyStr(ctx, init_val, "intersectionRect");
    let ir = jsNull();
    if (jsIsException(ir_raw)) {
        clearPendingException(ctx);
        ir = makeDOMRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);
    } else {
        ir = toIoRectReadOnly(ctx, ir_raw);
        JS_FreeValue(ctx, ir_raw);
    }

    const is_int_v = JS_GetPropertyStr(ctx, init_val, "isIntersecting");
    const is_intersecting = if (jsIsException(is_int_v)) false else jsToBool(ctx, is_int_v);
    if (jsIsException(is_int_v)) clearPendingException(ctx); else JS_FreeValue(ctx, is_int_v);

    const is_vis_v = JS_GetPropertyStr(ctx, init_val, "isVisible");
    const is_visible = if (jsIsException(is_vis_v)) false else jsToBool(ctx, is_vis_v);
    if (jsIsException(is_vis_v)) clearPendingException(ctx); else JS_FreeValue(ctx, is_vis_v);

    const ratio = getPropFloat(ctx, init_val, "intersectionRatio", 0.0);

    const target_raw = JS_GetPropertyStr(ctx, init_val, "target");
    let target = jsNull();
    if (jsIsException(target_raw)) {
        clearPendingException(ctx);
    } else {
        if (jsToBool(ctx, target_raw)) {
            target = target_raw;
        } else {
            JS_FreeValue(ctx, target_raw);
        }
    }

    return createIoEntryObj(ctx, time, root_bounds, bcr, ir, is_intersecting, is_visible, ratio, target);
}

@c fn qjs_io_entry_get_time(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_entry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoEntryData, @ptrCast(ptr.?)) };
    return jsFloat(data.time);
}

@c fn qjs_io_entry_get_root_bounds(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_entry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoEntryData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.root_bounds);
}

@c fn qjs_io_entry_get_bcr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_entry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoEntryData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.bounding_client_rect);
}

@c fn qjs_io_entry_get_intersection_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_entry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoEntryData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.intersection_rect);
}

@c fn qjs_io_entry_get_is_intersecting(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_entry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoEntryData, @ptrCast(ptr.?)) };
    return jsBool(data.is_intersecting);
}

@c fn qjs_io_entry_get_is_visible(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_entry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoEntryData, @ptrCast(ptr.?)) };
    return jsBool(data.is_visible);
}

@c fn qjs_io_entry_get_ratio(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_entry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoEntryData, @ptrCast(ptr.?)) };
    return jsFloat(data.intersection_ratio);
}

@c fn qjs_io_entry_get_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_entry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoEntryData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.target);
}

// ---------------------------------------------------------------------------
// 2. Margin Token Parser (parseIoMarginTokens)
// ---------------------------------------------------------------------------

struct IoMarginToken {
    value: f64;
    is_percent: bool;
}

struct IoMarginParsed {
    tokens: [4]IoMarginToken;
    text: []u8;
}

struct IoRect {
    left: f64;
    top: f64;
    right: f64;
    bottom: f64;
    width: f64;
    height: f64;
}

fn isAsciiSpace(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\x0c';
}

fn isAsciiDigit(ch: u8): bool {
    return ch >= '0' && ch <= '9';
}

fn toLowerAscii(ch: u8): u8 {
    if (ch >= 'A' && ch <= 'Z') return ch + 32;
    return ch;
}

fn eqIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (toLowerAscii(a[i]) != toLowerAscii(b[i])) return false;
    }
    return true;
}

fn parseSingleIoMarginToken(tok: []const u8): IoMarginToken? {
    if (tok.len == 0) return null;
    let idx: usize = 0;
    if (tok[idx] == '+' || tok[idx] == '-') {
        idx += 1;
    }
    let has_int_digits = false;
    while (idx < tok.len && isAsciiDigit(tok[idx])) : (idx += 1) {
        has_int_digits = true;
    }
    let has_frac_digits = false;
    if (idx < tok.len && tok[idx] == '.') {
        idx += 1;
        while (idx < tok.len && isAsciiDigit(tok[idx])) : (idx += 1) {
            has_frac_digits = true;
        }
        if (!has_frac_digits) return null;
    }
    if (!has_int_digits && !has_frac_digits) return null;

    if (idx < tok.len && (tok[idx] == 'e' || tok[idx] == 'E')) {
        const exp_start = idx;
        idx += 1;
        if (idx < tok.len && (tok[idx] == '+' || tok[idx] == '-')) {
            idx += 1;
        }
        let has_exp = false;
        while (idx < tok.len && isAsciiDigit(tok[idx])) : (idx += 1) {
            has_exp = true;
        }
        if (!has_exp) {
            idx = exp_start;
        }
    }

    const num_str = tok[0..idx];
    const unit_str = tok[idx..tok.len];
    if (unit_str.len == 0) return null;

    let val = std.fmt.parseFloat(f64, num_str) catch return null;
    let is_percent = false;

    if (eqIgnoreCase(unit_str, "px")) {
        // px
    } else if (eqIgnoreCase(unit_str, "%")) {
        is_percent = true;
    } else if (eqIgnoreCase(unit_str, "in")) {
        val *= 96.0;
    } else if (eqIgnoreCase(unit_str, "cm")) {
        val *= 96.0 / 2.54;
    } else if (eqIgnoreCase(unit_str, "mm")) {
        val *= 96.0 / 25.4;
    } else if (eqIgnoreCase(unit_str, "pt")) {
        val *= 96.0 / 72.0;
    } else if (eqIgnoreCase(unit_str, "pc")) {
        val *= 16.0;
    } else if (eqIgnoreCase(unit_str, "q")) {
        val *= 96.0 / 101.6;
    } else {
        return null;
    }

    if (!is_percent) {
        val = @trunc(val);
    }
    if (val == 0.0) {
        val = 0.0;
    }
    return IoMarginToken{ value: val, is_percent: is_percent };
}

fn formatMarginToken(buf: *std.ArrayListUnmanaged(u8), tok: IoMarginToken): bool {
    const unit: []const u8 = if (tok.is_percent) "%" else "px";
    let v = tok.value;
    if (v == 0.0) v = 0.0;
    const s = std.fmt.allocPrint(std.heap.c_allocator, "{d}{s}", .{ v, unit }) catch return false;
    defer std.heap.c_allocator.free(s);
    buf.appendSlice(std.heap.c_allocator, s) catch return false;
    return true;
}

fn parseIoMarginTokens(raw: []const u8): IoMarginParsed? {
    // Strip /* ... */ comments and replace with single space
    let cleaned = std.ArrayListUnmanaged(u8).empty;
    defer cleaned.deinit(std.heap.c_allocator);

    let i: usize = 0;
    while (i < raw.len) {
        if (i + 1 < raw.len && raw[i] == '/' && raw[i + 1] == '*') {
            let j = i + 2;
            let closed = false;
            while (j + 1 < raw.len) : (j += 1) {
                if (raw[j] == '*' && raw[j + 1] == '/') {
                    i = j + 2;
                    closed = true;
                    break;
                }
            }
            if (!closed) {
                cleaned.append(std.heap.c_allocator, raw[i]) catch return null;
                i += 1;
            } else {
                cleaned.append(std.heap.c_allocator, ' ') catch return null;
            }
        } else {
            cleaned.append(std.heap.c_allocator, raw[i]) catch return null;
            i += 1;
        }
    }

    // Split by whitespace
    let parts_buf: [5][]const u8 = undefined;
    let part_count: usize = 0;
    let pos: usize = 0;
    const cslice = cleaned.items;
    while (pos < cslice.len) {
        while (pos < cslice.len && isAsciiSpace(cslice[pos])) : (pos += 1) {}
        if (pos >= cslice.len) break;
        const start = pos;
        while (pos < cslice.len && !isAsciiSpace(cslice[pos])) : (pos += 1) {}
        if (part_count >= 4) {
            return null;
        }
        parts_buf[part_count] = cslice[start..pos];
        part_count += 1;
    }

    let parsed_raw: [4]IoMarginToken = undefined;
    if (part_count == 0) {
        const zero_tok = IoMarginToken{ value: 0.0, is_percent: false };
        parsed_raw[0] = zero_tok;
        parsed_raw[1] = zero_tok;
        parsed_raw[2] = zero_tok;
        parsed_raw[3] = zero_tok;
    } else {
        let p_idx: usize = 0;
        while (p_idx < part_count) : (p_idx += 1) {
            const opt_tok = parseSingleIoMarginToken(parts_buf[p_idx]);
            if (opt_tok == null) return null;
            parsed_raw[p_idx] = opt_tok.?;
        }
    }

    let expanded: [4]IoMarginToken = undefined;
    if (part_count <= 1) {
        expanded[0] = parsed_raw[0];
        expanded[1] = parsed_raw[0];
        expanded[2] = parsed_raw[0];
        expanded[3] = parsed_raw[0];
    } else if (part_count == 2) {
        expanded[0] = parsed_raw[0];
        expanded[1] = parsed_raw[1];
        expanded[2] = parsed_raw[0];
        expanded[3] = parsed_raw[1];
    } else if (part_count == 3) {
        expanded[0] = parsed_raw[0];
        expanded[1] = parsed_raw[1];
        expanded[2] = parsed_raw[2];
        expanded[3] = parsed_raw[1];
    } else {
        expanded[0] = parsed_raw[0];
        expanded[1] = parsed_raw[1];
        expanded[2] = parsed_raw[2];
        expanded[3] = parsed_raw[3];
    }

    let text_buf = std.ArrayListUnmanaged(u8).empty;
    let ti: usize = 0;
    while (ti < 4) : (ti += 1) {
        if (ti > 0) {
            text_buf.append(std.heap.c_allocator, ' ') catch {
                text_buf.deinit(std.heap.c_allocator);
                return null;
            };
        }
        if (!formatMarginToken(&text_buf, expanded[ti])) {
            text_buf.deinit(std.heap.c_allocator);
            return null;
        }
    }
    const owned_text = text_buf.toOwnedSlice(std.heap.c_allocator) catch {
        text_buf.deinit(std.heap.c_allocator);
        return null;
    };
    return IoMarginParsed{
        tokens: expanded,
        text: owned_text,
    };
}

fn evalIoMarginPx(tok: IoMarginToken, ref_size: f64): f64 {
    if (tok.is_percent) return (tok.value / 100.0) * ref_size;
    return tok.value;
}

fn clipIoRect(a: IoRect, b: IoRect): IoRect? {
    const left = if (a.left > b.left) a.left else b.left;
    const top = if (a.top > b.top) a.top else b.top;
    const right = if (a.right < b.right) a.right else b.right;
    const bottom = if (a.bottom < b.bottom) a.bottom else b.bottom;
    if (right < left || bottom < top) return null;
    return IoRect{
        left: left,
        top: top,
        right: right,
        bottom: bottom,
        width: right - left,
        height: bottom - top,
    };
}

// ---------------------------------------------------------------------------
// 3. IntersectionObserver
// ---------------------------------------------------------------------------

struct IoTargetInfo {
    target: JSValue;
    last_key: ([]u8)?;
}

struct IoData {
    callback: JSValue;
    root: JSValue;
    root_margin: IoMarginParsed;
    scroll_margin: IoMarginParsed;
    thresholds_val: JSValue;
    thresholds: []f64;
    delay: i64;
    track_visibility: bool;
    targets: std.ArrayListUnmanaged(IoTargetInfo);
    records: std.ArrayListUnmanaged(JSValue);
    pending_microtask: bool;
    poll_scheduled: bool;
    last_eval_ms: f64;
}

@c fn qjs_io_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_io_class_id)) {
        const data = unsafe { @as(*IoData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.callback);
        JS_FreeValueRT(rt, data.root);
        JS_FreeValueRT(rt, data.thresholds_val);
        std.heap.c_allocator.free(data.root_margin.text);
        std.heap.c_allocator.free(data.scroll_margin.text);
        std.heap.c_allocator.free(data.thresholds);
        for (t of data.targets.items) {
            JS_FreeValueRT(rt, t.target);
            if (lk := t.last_key) {
                std.heap.c_allocator.free(lk);
            }
        }
        data.targets.deinit(std.heap.c_allocator);
        for (rec of data.records.items) {
            JS_FreeValueRT(rt, rec);
        }
        data.records.deinit(std.heap.c_allocator);
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_io_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_io_class_id)) {
        const data = unsafe { @as(*IoData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.callback, mark_func);
        JS_MarkValue(rt, data.root, mark_func);
        JS_MarkValue(rt, data.thresholds_val, mark_func);
        for (t of data.targets.items) {
            JS_MarkValue(rt, t.target, mark_func);
        }
        for (rec of data.records.items) {
            JS_MarkValue(rt, rec, mark_func);
        }
    }
}

fn callGetComputedStyle(ctx: *JSContext, el: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return jsNull();
    let args: [1]JSValue = [el];
    const res = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&args)) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return jsNull();
    }
    return res;
}

fn callGetBoundingClientRect(ctx: *JSContext, el: JSValue): IoRect {
    const fn_val = JS_GetPropertyStr(ctx, el, "getBoundingClientRect");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) {
        return IoRect{ left: 0.0, top: 0.0, right: 0.0, bottom: 0.0, width: 0.0, height: 0.0 };
    }
    let empty_args: [0]JSValue = [];
    const rect_val = unsafe { JS_Call(ctx, fn_val, el, 0, @ptrCast(&empty_args)) };
    defer JS_FreeValue(ctx, rect_val);
    if (jsIsException(rect_val)) {
        clearPendingException(ctx);
        return IoRect{ left: 0.0, top: 0.0, right: 0.0, bottom: 0.0, width: 0.0, height: 0.0 };
    }
    const left = getPropFloat(ctx, rect_val, "left", 0.0);
    const top = getPropFloat(ctx, rect_val, "top", 0.0);
    const width = getPropFloat(ctx, rect_val, "width", 0.0);
    const height = getPropFloat(ctx, rect_val, "height", 0.0);
    const right = getPropFloat(ctx, rect_val, "right", left + width);
    const bottom = getPropFloat(ctx, rect_val, "bottom", top + height);
    return IoRect{
        left: left,
        top: top,
        right: right,
        bottom: bottom,
        width: width,
        height: height,
    };
}

fn isIoNodeBoxless(ctx: *JSContext, el: JSValue): bool {
    let cur = JS_DupValue(ctx, el);
    while (isJsObject(cur)) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        let nt: f64 = 0.0;
        if (jsIsException(nt_v)) {
            clearPendingException(ctx);
        } else {
            nt = toFiniteFloat(ctx, nt_v, 0.0);
            JS_FreeValue(ctx, nt_v);
        }
        if (nt != 1.0) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const cs = callGetComputedStyle(ctx, cur);
        if (isJsObject(cs)) {
            const disp = JS_GetPropertyStr(ctx, cs, "display");
            if (!jsIsException(disp)) {
                if (s := jsValToAllocString(ctx, disp)) {
                    const trimmed = std.mem.trim(u8, s, " \t\n\r");
                    const is_none = eqIgnoreCase(trimmed, "none");
                    std.heap.c_allocator.free(s);
                    if (is_none) {
                        JS_FreeValue(ctx, disp);
                        JS_FreeValue(ctx, cs);
                        JS_FreeValue(ctx, cur);
                        return true;
                    }
                }
                JS_FreeValue(ctx, disp);
            } else {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, cs);
        } else {
            JS_FreeValue(ctx, cs);
        }

        let next = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (jsIsException(next) || !isJsObject(next)) {
            if (jsIsException(next)) clearPendingException(ctx);
            else JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentNode");
            if (jsIsException(next)) {
                clearPendingException(ctx);
                next = jsNull();
            }
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn isOverflowClippedStr(s: []const u8): bool {
    const trimmed = std.mem.trim(u8, s, " \t\n\r");
    return eqIgnoreCase(trimmed, "hidden") ||
        eqIgnoreCase(trimmed, "scroll") ||
        eqIgnoreCase(trimmed, "auto") ||
        eqIgnoreCase(trimmed, "clip");
}

fn isOverflowClipped(ctx: *JSContext, cs: JSValue, prop: [*c]const u8): bool {
    const v = JS_GetPropertyStr(ctx, cs, prop);
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, v);
    if (s := jsValToAllocString(ctx, v)) {
        defer std.heap.c_allocator.free(s);
        return isOverflowClippedStr(s);
    }
    return false;
}

fn parseClipPathInset(ctx: *JSContext, cs: JSValue, out: *[4]f64): bool {
    let cp_v = JS_GetPropertyStr(ctx, cs, "clipPath");
    if (jsIsException(cp_v) || jsIsUndefined(cp_v)) {
        if (jsIsException(cp_v)) clearPendingException(ctx);
        else JS_FreeValue(ctx, cp_v);
        cp_v = JS_GetPropertyStr(ctx, cs, "clip-path");
    }
    if (jsIsException(cp_v)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, cp_v);
    const s_opt = jsValToAllocString(ctx, cp_v);
    if (s_opt == null) return false;
    const s = s_opt.?;
    defer std.heap.c_allocator.free(s);
    const trimmed = std.mem.trim(u8, s, " \t\n\r");
    if (trimmed.len < 7 || !eqIgnoreCase(trimmed[0..6], "inset(")) return false;
    let end_idx: usize = 6;
    while (end_idx < trimmed.len && trimmed[end_idx] != ')') : (end_idx += 1) {}
    if (end_idx >= trimmed.len) return false;
    const inner = std.mem.trim(u8, trimmed[6..end_idx], " \t\n\r");
    if (inner.len == 0) return false;

    let vals: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    let count: usize = 0;
    let pos: usize = 0;
    while (pos < inner.len && count < 4) {
        while (pos < inner.len && isAsciiSpace(inner[pos])) : (pos += 1) {}
        if (pos >= inner.len) break;
        const start = pos;
        while (pos < inner.len && !isAsciiSpace(inner[pos])) : (pos += 1) {}
        const tok = inner[start..pos];
        let num_end: usize = 0;
        if (num_end < tok.len && (tok[num_end] == '+' || tok[num_end] == '-')) num_end += 1;
        while (num_end < tok.len && (isAsciiDigit(tok[num_end]) || tok[num_end] == '.')) : (num_end += 1) {}
        if (num_end > 0) {
            vals[count] = std.fmt.parseFloat(f64, tok[0..num_end]) catch 0.0;
        }
        count += 1;
    }
    if (count == 0) return false;
    const iT = vals[0];
    const iR = if (count > 1) vals[1] else iT;
    const iB = if (count > 2) vals[2] else iT;
    const iL = if (count > 3) vals[3] else iR;
    out.*[0] = iT;
    out.*[1] = iR;
    out.*[2] = iB;
    out.*[3] = iL;
    return true;
}

fn getCssPropTrimmedLower(ctx: *JSContext, cs: JSValue, prop: [*c]const u8, buf: []u8): []const u8 {
    const v = JS_GetPropertyStr(ctx, cs, prop);
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return "";
    }
    defer JS_FreeValue(ctx, v);
    let len: usize = 0;
    const cstr_opt = JS_ToCStringLen2(ctx, &len, v, 0);
    if (cstr_opt == null) {
        clearPendingException(ctx);
        return "";
    }
    defer JS_FreeCString(ctx, cstr_opt);
    const trimmed = std.mem.trim(u8, unsafe { cstr_opt.?[0..len] }, " \t\n\r");
    const n = @min(trimmed.len, buf.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        buf[i] = std.ascii.toLower(trimmed[i]);
    }
    return buf[0..n];
}

fn establishesFixedContainingBlock(ctx: *JSContext, cs: JSValue): bool {
    let b: [64]u8 = undefined;
    const tf = getCssPropTrimmedLower(ctx, cs, "transform", b[0..]);
    if (tf.len > 0 && !std.mem.eql(u8, tf, "none")) return true;
    const fl = getCssPropTrimmedLower(ctx, cs, "filter", b[0..]);
    if (fl.len > 0 && !std.mem.eql(u8, fl, "none")) return true;
    const ps = getCssPropTrimmedLower(ctx, cs, "perspective", b[0..]);
    if (ps.len > 0 && !std.mem.eql(u8, ps, "none")) return true;
    const bf = getCssPropTrimmedLower(ctx, cs, "backdropFilter", b[0..]);
    if (bf.len > 0 && !std.mem.eql(u8, bf, "none")) return true;
    const ct = getCssPropTrimmedLower(ctx, cs, "contain", b[0..]);
    if (std.mem.indexOf(u8, ct, "paint") != null ||
        std.mem.indexOf(u8, ct, "layout") != null ||
        std.mem.indexOf(u8, ct, "strict") != null ||
        std.mem.indexOf(u8, ct, "content") != null)
    {
        return true;
    }
    return false;
}

fn getContainingBlockParent(ctx: *JSContext, el: JSValue): JSValue {
    let pos_buf: [32]u8 = undefined;
    let is_abs = false;
    let is_fixed = false;
    const el_cs = callGetComputedStyle(ctx, el);
    if (isJsObject(el_cs)) {
        const pos = getCssPropTrimmedLower(ctx, el_cs, "position", pos_buf[0..]);
        if (std.mem.eql(u8, pos, "absolute")) {
            is_abs = true;
        } else if (std.mem.eql(u8, pos, "fixed")) {
            is_fixed = true;
        }
    }
    JS_FreeValue(ctx, el_cs);

    let p = JS_GetPropertyStr(ctx, el, "parentElement");
    if (jsIsException(p)) {
        clearPendingException(ctx);
        return jsNull();
    }
    if (!is_abs && !is_fixed) {
        return p;
    }

    while (isJsObject(p)) {
        const p_cs = callGetComputedStyle(ctx, p);
        let is_cb = false;
        if (isJsObject(p_cs)) {
            if (is_fixed) {
                is_cb = establishesFixedContainingBlock(ctx, p_cs);
            } else {
                const p_pos = getCssPropTrimmedLower(ctx, p_cs, "position", pos_buf[0..]);
                if (p_pos.len > 0 && !std.mem.eql(u8, p_pos, "static")) {
                    is_cb = true;
                } else {
                    is_cb = establishesFixedContainingBlock(ctx, p_cs);
                }
            }
        }
        JS_FreeValue(ctx, p_cs);
        if (is_cb) {
            return p;
        }
        let next_p = JS_GetPropertyStr(ctx, p, "parentElement");
        if (jsIsException(next_p)) {
            clearPendingException(ctx);
            next_p = jsNull();
        }
        JS_FreeValue(ctx, p);
        p = next_p;
    }
    JS_FreeValue(ctx, p);
    return jsNull();
}

fn isInContainingBlockChain(ctx: *JSContext, target: JSValue, root: JSValue): bool {
    if (sameJsObject(target, root)) return false;
    let cur = getContainingBlockParent(ctx, target);
    while (isJsObject(cur)) {
        if (sameJsObject(cur, root)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const next = getContainingBlockParent(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn getOverflowClipBox(ctx: *JSContext, el: JSValue): IoRect {
    const rr = callGetBoundingClientRect(ctx, el);
    const cl = getPropFloat(ctx, el, "clientLeft", 0.0);
    const ct = getPropFloat(ctx, el, "clientTop", 0.0);
    const cw = getPropFloat(ctx, el, "clientWidth", rr.width);
    const ch = getPropFloat(ctx, el, "clientHeight", rr.height);
    const left = rr.left + cl;
    const top = rr.top + ct;
    return IoRect{
        left: left,
        top: top,
        right: left + cw,
        bottom: top + ch,
        width: cw,
        height: ch,
    };
}

fn getDocViewportRect(ctx: *JSContext, doc_obj: JSValue, fallback_w: f64, fallback_h: f64): IoRect {
    let w = fallback_w;
    let h = fallback_h;
    if (isJsObject(doc_obj)) {
        const de = JS_GetPropertyStr(ctx, doc_obj, "documentElement");
        if (!jsIsException(de) && isJsObject(de)) {
            const cw = getPropFloat(ctx, de, "clientWidth", 0.0);
            const ch = getPropFloat(ctx, de, "clientHeight", 0.0);
            if (cw > 0.0) w = cw;
            if (ch > 0.0) h = ch;
        } else if (jsIsException(de)) {
            clearPendingException(ctx);
        }
        if (!jsIsException(de)) JS_FreeValue(ctx, de);
    }
    return IoRect{ left: 0.0, top: 0.0, right: w, bottom: h, width: w, height: h };
}

fn getOrCreateActiveIoList(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const existing = JS_GetPropertyStr(ctx, global, "__capsurf_io_active");
    if (!jsIsException(existing) && JS_IsArray(existing)) {
        return existing;
    }
    if (jsIsException(existing)) clearPendingException(ctx) else JS_FreeValue(ctx, existing);
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) {
        clearPendingException(ctx);
        return jsNull();
    }
    * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_io_active", JS_DupValue(ctx, arr), 0);
    return arr;
}

fn registerActiveIo(ctx: *JSContext, obs_val: JSValue) {
    const arr = getOrCreateActiveIoList(ctx);
    if (!JS_IsArray(arr)) {
        JS_FreeValue(ctx, arr);
        return;
    }
    defer JS_FreeValue(ctx, arr);
    const len_f = getPropFloat(ctx, arr, "length", 0.0);
    const len: u32 = if (len_f > 0.0) u32(len_f) else 0;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const elem = JS_GetPropertyUint32(ctx, arr, i);
        if (jsIsException(elem)) {
            clearPendingException(ctx);
            continue;
        }
        const same = sameJsObject(elem, obs_val);
        JS_FreeValue(ctx, elem);
        if (same) return;
    }
    * = JS_SetPropertyUint32(ctx, arr, len, JS_DupValue(ctx, obs_val));
}

fn unregisterActiveIo(ctx: *JSContext, obs_val: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const arr = JS_GetPropertyStr(ctx, global, "__capsurf_io_active");
    if (jsIsException(arr)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, arr);
    if (!JS_IsArray(arr)) return;
    const len_f = getPropFloat(ctx, arr, "length", 0.0);
    const len: u32 = if (len_f > 0.0) u32(len_f) else 0;
    let write_idx: u32 = 0;
    let i: u32 = 0;
    let removed = false;
    while (i < len) : (i += 1) {
        const elem = JS_GetPropertyUint32(ctx, arr, i);
        if (jsIsException(elem)) {
            clearPendingException(ctx);
            continue;
        }
        if (sameJsObject(elem, obs_val)) {
            JS_FreeValue(ctx, elem);
            removed = true;
            continue;
        }
        if (write_idx != i) {
            * = JS_SetPropertyUint32(ctx, arr, write_idx, elem);
        } else {
            JS_FreeValue(ctx, elem);
        }
        write_idx += 1;
    }
    if (removed) {
        * = JS_SetPropertyStr(ctx, arr, "length", jsInt(i32(write_idx)));
    }
}

pub fn flushIntersectionObserversForCtx(ctx: *JSContext) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const arr = JS_GetPropertyStr(ctx, global, "__capsurf_io_active");
    if (jsIsException(arr)) {
        clearPendingException(ctx);
        return;
    }
    if (!JS_IsArray(arr)) {
        JS_FreeValue(ctx, arr);
        return;
    }
    const len_f = getPropFloat(ctx, arr, "length", 0.0);
    const len: u32 = if (len_f > 0.0) u32(len_f) else 0;
    if (len == 0) {
        JS_FreeValue(ctx, arr);
        return;
    }
    let snapshot = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        for (v of snapshot.items) {
            JS_FreeValue(ctx, v);
        }
        snapshot.deinit(std.heap.c_allocator);
    }
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const elem = JS_GetPropertyUint32(ctx, arr, i);
        if (jsIsException(elem)) {
            clearPendingException(ctx);
            continue;
        }
        if (isJsObject(elem)) {
            snapshot.append(std.heap.c_allocator, elem) catch {
                JS_FreeValue(ctx, elem);
            };
        } else {
            JS_FreeValue(ctx, elem);
        }
    }
    JS_FreeValue(ctx, arr);

    for (obs_val of snapshot.items) {
        if (ptr := JS_GetOpaque(obs_val, g_io_class_id)) {
            const data = unsafe { @as(*IoData, @ptrCast(ptr)) };
            if (data.targets.items.len > 0) {
                evaluateIntersectionObserver(ctx, obs_val, data);
            }
        }
    }
}

fn evaluateIntersectionObserver(ctx: *JSContext, obs_val: JSValue, data: *IoData) {
    if (data.targets.items.len == 0) return;

    const now_ms = getNowMs(ctx);
    if (data.delay > 0 && data.last_eval_ms > 0.0 && (now_ms - data.last_eval_ms) < f64(data.delay)) {
        return;
    }
    data.last_eval_ms = now_ms;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);

    const vw = getPropFloat(ctx, global, "innerWidth", 1920.0);
    const vh = getPropFloat(ctx, global, "innerHeight", 1080.0);

    let root_is_element = false;
    let base_root = getDocViewportRect(ctx, doc, vw, vh);
    if (isJsObject(data.root) && !sameJsObject(data.root, doc)) {
        const rnt_v = JS_GetPropertyStr(ctx, data.root, "nodeType");
        const rnt = if (jsIsException(rnt_v)) 0.0 else toFiniteFloat(ctx, rnt_v, 0.0);
        if (jsIsException(rnt_v)) clearPendingException(ctx); else JS_FreeValue(ctx, rnt_v);
        if (rnt == 9.0) {
            base_root = getDocViewportRect(ctx, data.root, vw, vh);
        } else if (rnt == 1.0) {
            root_is_element = true;
            const root_cs = callGetComputedStyle(ctx, data.root);
            const root_clipped = isJsObject(root_cs) && (isOverflowClipped(ctx, root_cs, "overflow") ||
                isOverflowClipped(ctx, root_cs, "overflowX") ||
                isOverflowClipped(ctx, root_cs, "overflowY"));
            JS_FreeValue(ctx, root_cs);
            if (root_clipped) {
                base_root = getOverflowClipBox(ctx, data.root);
            } else {
                base_root = callGetBoundingClientRect(ctx, data.root);
            }
        }
    }

    const mTop = evalIoMarginPx(data.root_margin.tokens[0], base_root.height);
    const mRight = evalIoMarginPx(data.root_margin.tokens[1], base_root.width);
    const mBottom = evalIoMarginPx(data.root_margin.tokens[2], base_root.height);
    const mLeft = evalIoMarginPx(data.root_margin.tokens[3], base_root.width);

    const exp_left = base_root.left - mLeft;
    const exp_top = base_root.top - mTop;
    let exp_right = base_root.right + mRight;
    let exp_bottom = base_root.bottom + mBottom;
    if (exp_right < exp_left && (exp_left - exp_right) < 1.0e-6) {
        exp_right = exp_left;
    }
    if (exp_bottom < exp_top && (exp_top - exp_bottom) < 1.0e-6) {
        exp_bottom = exp_top;
    }
    const exp_w = if (exp_right > exp_left) exp_right - exp_left else 0.0;
    const exp_h = if (exp_bottom > exp_top) exp_bottom - exp_top else 0.0;
    const expanded_root = IoRect{
        left: exp_left,
        top: exp_top,
        right: exp_right,
        bottom: exp_bottom,
        width: exp_w,
        height: exp_h,
    };

    const new_entries = JS_NewArray(ctx);
    if (jsIsException(new_entries)) {
        clearPendingException(ctx);
        return;
    }
    let entry_count: u32 = 0;

    let ti: usize = 0;
    while (ti < data.targets.items.len) : (ti += 1) {
        const target = data.targets.items[ti].target;
        if (!isJsObject(target)) continue;

        const conn_v = JS_GetPropertyStr(ctx, target, "isConnected");
        const is_conn = if (jsIsException(conn_v)) false else jsToBool(ctx, conn_v);
        if (jsIsException(conn_v)) clearPendingException(ctx); else JS_FreeValue(ctx, conn_v);

        if (!is_conn || isIoNodeBoxless(ctx, target)) {
            const key = "false|-1|false";
            let changed = true;
            if (lk := data.targets.items[ti].last_key) {
                if (std.mem.eql(u8, lk, key)) changed = false;
            }
            if (changed) {
                if (lk := data.targets.items[ti].last_key) {
                    std.heap.c_allocator.free(lk);
                }
                data.targets.items[ti].last_key = std.heap.c_allocator.dupe(u8, key) catch null;
                const zero1 = makeDOMRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);
                const zero2 = makeDOMRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);
                const zero3 = makeDOMRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);
                const ent = createIoEntryObj(
                    ctx,
                    now_ms,
                    zero1,
                    zero2,
                    zero3,
                    false,
                    false,
                    0.0,
                    JS_DupValue(ctx, target),
                );
                if (!jsIsException(ent)) {
                    * = JS_SetPropertyUint32(ctx, new_entries, entry_count, ent);
                    entry_count += 1;
                } else {
                    clearPendingException(ctx);
                }
            }
            continue;
        }

        // Check ownerDocument compatibility
        let target_doc = JS_GetPropertyStr(ctx, target, "ownerDocument");
        if (jsIsException(target_doc) || !isJsObject(target_doc)) {
            if (jsIsException(target_doc)) clearPendingException(ctx); else JS_FreeValue(ctx, target_doc);
            target_doc = JS_DupValue(ctx, doc);
        }
        if (isJsObject(data.root) && !sameJsObject(data.root, target_doc) && isJsObject(target_doc)) {
            const root_od = JS_GetPropertyStr(ctx, data.root, "ownerDocument");
            let doc_mismatch = false;
            if (!jsIsException(root_od) && isJsObject(root_od) && !sameJsObject(root_od, target_doc)) {
                doc_mismatch = true;
            }
            if (jsIsException(root_od)) clearPendingException(ctx); else JS_FreeValue(ctx, root_od);
            if (doc_mismatch) {
                JS_FreeValue(ctx, target_doc);
                continue;
            }
        }
        JS_FreeValue(ctx, target_doc);

        const target_rect = callGetBoundingClientRect(ctx, target);

        let in_root_tree = true;
        if (root_is_element) {
            in_root_tree = isInContainingBlockChain(ctx, target, data.root);
        }

        let clipped: IoRect? = if (in_root_tree) target_rect else null;
        if (clipped != null) {
            let anc = getContainingBlockParent(ctx, target);
            while (isJsObject(anc) && !sameJsObject(anc, data.root)) {
                const anc_nt_v = JS_GetPropertyStr(ctx, anc, "nodeType");
                const anc_nt = if (jsIsException(anc_nt_v)) 0.0 else toFiniteFloat(ctx, anc_nt_v, 0.0);
                if (jsIsException(anc_nt_v)) clearPendingException(ctx); else JS_FreeValue(ctx, anc_nt_v);
                if (anc_nt != 1.0) break;

                const anc_cs = callGetComputedStyle(ctx, anc);
                if (isJsObject(anc_cs)) {
                    const is_ov_clipped = isOverflowClipped(ctx, anc_cs, "overflow") ||
                        isOverflowClipped(ctx, anc_cs, "overflowX") ||
                        isOverflowClipped(ctx, anc_cs, "overflowY");
                    if (is_ov_clipped) {
                        const ar = getOverflowClipBox(ctx, anc);
                        const smT = evalIoMarginPx(data.scroll_margin.tokens[0], ar.height);
                        const smR = evalIoMarginPx(data.scroll_margin.tokens[1], ar.width);
                        const smB = evalIoMarginPx(data.scroll_margin.tokens[2], ar.height);
                        const smL = evalIoMarginPx(data.scroll_margin.tokens[3], ar.width);
                        const clip_box = IoRect{
                            left: ar.left - smL,
                            top: ar.top - smT,
                            right: ar.right + smR,
                            bottom: ar.bottom + smB,
                            width: (ar.right + smR) - (ar.left - smL),
                            height: (ar.bottom + smB) - (ar.top - smT),
                        };
                        clipped = clipIoRect(clipped.?, clip_box);
                        if (clipped == null) {
                            JS_FreeValue(ctx, anc_cs);
                            break;
                        }
                    }

                    let ins: [4]f64 = [0.0, 0.0, 0.0, 0.0];
                    if (parseClipPathInset(ctx, anc_cs, &ins)) {
                        const ar = callGetBoundingClientRect(ctx, anc);
                        const smT = evalIoMarginPx(data.scroll_margin.tokens[0], ar.height);
                        const smR = evalIoMarginPx(data.scroll_margin.tokens[1], ar.width);
                        const smB = evalIoMarginPx(data.scroll_margin.tokens[2], ar.height);
                        const smL = evalIoMarginPx(data.scroll_margin.tokens[3], ar.width);
                        const clip_box = IoRect{
                            left: ar.left + ins[3] - smL,
                            top: ar.top + ins[0] - smT,
                            right: ar.right - ins[1] + smR,
                            bottom: ar.bottom - ins[2] + smB,
                            width: (ar.right - ins[1] + smR) - (ar.left + ins[3] - smL),
                            height: (ar.bottom - ins[2] + smB) - (ar.top + ins[0] - smT),
                        };
                        clipped = clipIoRect(clipped.?, clip_box);
                        if (clipped == null) {
                            JS_FreeValue(ctx, anc_cs);
                            break;
                        }
                    }
                }
                JS_FreeValue(ctx, anc_cs);

                const next_anc = getContainingBlockParent(ctx, anc);
                JS_FreeValue(ctx, anc);
                anc = next_anc;
            }
            JS_FreeValue(ctx, anc);
        }

        if (c_box := clipped) {
            clipped = clipIoRect(c_box, expanded_root);
        }

        const is_intersecting = clipped != null;
        let ratio: f64 = 0.0;
        if (c_box := clipped) {
            const target_area = target_rect.width * target_rect.height;
            if (target_area > 0.0) {
                let r = (c_box.width * c_box.height) / target_area;
                if (r > 1.0) r = 1.0;
                if (r < 0.0) r = 0.0;
                ratio = r;
            } else {
                ratio = 1.0;
            }
        }

        let thresh_idx: i32 = -1;
        let thi: usize = 0;
        while (thi < data.thresholds.len) : (thi += 1) {
            const th = data.thresholds[thi];
            if (if (th == 0.0) is_intersecting else ratio >= th) {
                thresh_idx = i32(thi);
            }
        }

        const key_str = std.fmt.allocPrint(
            std.heap.c_allocator,
            "{}|{}|false",
            .{ is_intersecting, thresh_idx },
        ) catch null;

        let key_changed = true;
        if (ks := key_str) {
            if (lk := data.targets.items[ti].last_key) {
                if (std.mem.eql(u8, lk, ks)) {
                    key_changed = false;
                }
            }
        }

        if (key_changed) {
            if (lk := data.targets.items[ti].last_key) {
                std.heap.c_allocator.free(lk);
            }
            data.targets.items[ti].last_key = key_str;

            const rb_rect = makeDOMRectReadOnly(ctx, expanded_root.left, expanded_root.top, expanded_root.width, expanded_root.height);
            const bcr_rect = makeDOMRectReadOnly(ctx, target_rect.left, target_rect.top, target_rect.width, target_rect.height);
            const ir_rect = if (c_box := clipped)
                makeDOMRectReadOnly(ctx, c_box.left, c_box.top, c_box.width, c_box.height)
            else
                makeDOMRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);

            const ent = createIoEntryObj(
                ctx,
                now_ms,
                rb_rect,
                bcr_rect,
                ir_rect,
                is_intersecting,
                false,
                ratio,
                JS_DupValue(ctx, target),
            );
            if (!jsIsException(ent)) {
                * = JS_SetPropertyUint32(ctx, new_entries, entry_count, ent);
                entry_count += 1;
            } else {
                clearPendingException(ctx);
            }
        } else if (ks := key_str) {
            std.heap.c_allocator.free(ks);
        }
    }

    if (entry_count > 0) {
        let cb_args: [2]JSValue = [new_entries, obs_val];
        const res = unsafe { JS_Call(ctx, data.callback, obs_val, 2, @ptrCast(&cb_args)) };
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            reportObserverError(ctx, exc);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, res);
        }
    }
    JS_FreeValue(ctx, new_entries);
}

@c fn qjs_io_microtask_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsInt(0);
    const obs_val = getArg(argc, argv, 0);
    if (ptr := JS_GetOpaque(obs_val, g_io_class_id)) {
        const data = unsafe { @as(*IoData, @ptrCast(ptr)) };
        data.pending_microtask = false;
        evaluateIntersectionObserver(ctx, obs_val, data);
    }
    return jsInt(0);
}

@c fn qjs_io_poll_timer_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const obs_val = unsafe { func_data[0] };
    if (ptr := JS_GetOpaque(obs_val, g_io_class_id)) {
        const data = unsafe { @as(*IoData, @ptrCast(ptr)) };
        data.poll_scheduled = false;
        if (data.targets.items.len > 0) {
            evaluateIntersectionObserver(ctx, obs_val, data);
            if (data.targets.items.len > 0) {
                scheduleIoPollTimer(ctx, obs_val, data);
            }
        }
    }
    return jsUndefined();
}

fn scheduleIoPollTimer(ctx: *JSContext, obs_val: JSValue, data: *IoData) {
    if (data.poll_scheduled || data.targets.items.len == 0) return;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st_fn = JS_GetPropertyStr(ctx, global, "setTimeout");
    defer JS_FreeValue(ctx, st_fn);
    if (!JS_IsFunction(ctx, st_fn)) return;

    let fdata: [1]JSValue = [obs_val];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_io_poll_timer_cb, "ioPoll", 0, 0, 1, @ptrCast(&fdata)) };
    if (jsIsException(cb)) {
        clearPendingException(ctx);
        return;
    }
    data.poll_scheduled = true;
    let args: [2]JSValue = [cb, jsInt(50)];
    const r = unsafe { JS_Call(ctx, st_fn, global, 2, @ptrCast(&args)) };
    if (jsIsException(r)) {
        clearPendingException(ctx);
        data.poll_scheduled = false;
    } else {
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, cb);
}

@c fn qjs_io_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserver': Please use the 'new' operator.");
    }
    if (argc < 1 || !JS_IsFunction(ctx, getArg(argc, argv, 0))) {
        return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserver': parameter 1 is not of type 'Function'.");
    }
    const callback = getArg(argc, argv, 0);
    const opts = if (argc >= 2 && isJsObject(getArg(argc, argv, 1))) getArg(argc, argv, 1) else jsUndefined();

    // root
    let root = jsNull();
    if (!jsIsUndefined(opts)) {
        const rv = JS_GetPropertyStr(ctx, opts, "root");
        if (jsIsException(rv)) return rv;
        if (!jsIsUndefined(rv) && !jsIsNull(rv)) {
            if (!isJsObject(rv)) {
                JS_FreeValue(ctx, rv);
                return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserver': Failed to read the 'root' property from 'IntersectionObserverInit': Failed to convert value to 'Element or Document'.");
            }
            const nt_v = JS_GetPropertyStr(ctx, rv, "nodeType");
            const nt = if (jsIsException(nt_v)) 0.0 else toFiniteFloat(ctx, nt_v, 0.0);
            if (jsIsException(nt_v)) clearPendingException(ctx); else JS_FreeValue(ctx, nt_v);
            if (nt != 1.0 && nt != 9.0) {
                JS_FreeValue(ctx, rv);
                return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserver': Failed to read the 'root' property from 'IntersectionObserverInit': Failed to convert value to 'Element or Document'.");
            }
            root = rv;
        } else {
            JS_FreeValue(ctx, rv);
        }
    }

    // threshold
    let thresh_list = std.ArrayListUnmanaged(f64).empty;
    let thresh_ok = true;
    if (!jsIsUndefined(opts)) {
        const tv = JS_GetPropertyStr(ctx, opts, "threshold");
        if (jsIsException(tv)) {
            JS_FreeValue(ctx, root);
            thresh_list.deinit(std.heap.c_allocator);
            return tv;
        }
        if (jsIsUndefined(tv) || jsIsNull(tv)) {
            * = thresh_list.append(std.heap.c_allocator, 0.0) catch { thresh_ok = false; };
        } else if (JS_IsArray(tv)) {
            const len_v = JS_GetPropertyStr(ctx, tv, "length");
            const len = if (jsIsException(len_v)) 0.0 else toFiniteFloat(ctx, len_v, 0.0);
            if (jsIsException(len_v)) clearPendingException(ctx); else JS_FreeValue(ctx, len_v);
            const n = usize(if (len > 0.0) len else 0.0);
            if (n == 0) {
                * = thresh_list.append(std.heap.c_allocator, 0.0) catch { thresh_ok = false; };
            } else {
                let idx: usize = 0;
                while (idx < n) : (idx += 1) {
                    const elem = JS_GetPropertyUint32(ctx, tv, u32(idx));
                    if (jsIsException(elem)) {
                        JS_FreeValue(ctx, tv);
                        JS_FreeValue(ctx, root);
                        thresh_list.deinit(std.heap.c_allocator);
                        return elem;
                    }
                    const num_opt = toNumberStrict(ctx, elem);
                    JS_FreeValue(ctx, elem);
                    if (num_opt == null) {
                        JS_FreeValue(ctx, tv);
                        JS_FreeValue(ctx, root);
                        thresh_list.deinit(std.heap.c_allocator);
                        return jsException();
                    }
                    const f = f64(f32(num_opt.?));
                    if (!std.math.isFinite(f)) {
                        JS_FreeValue(ctx, tv);
                        JS_FreeValue(ctx, root);
                        thresh_list.deinit(std.heap.c_allocator);
                        return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserver': The provided double value is non-finite.");
                    }
                    * = thresh_list.append(std.heap.c_allocator, f) catch { thresh_ok = false; };
                }
            }
        } else {
            const num_opt = toNumberStrict(ctx, tv);
            if (num_opt == null) {
                JS_FreeValue(ctx, tv);
                JS_FreeValue(ctx, root);
                thresh_list.deinit(std.heap.c_allocator);
                return jsException();
            }
            const f = f64(f32(num_opt.?));
            if (!std.math.isFinite(f)) {
                JS_FreeValue(ctx, tv);
                JS_FreeValue(ctx, root);
                thresh_list.deinit(std.heap.c_allocator);
                return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserver': The provided double value is non-finite.");
            }
            * = thresh_list.append(std.heap.c_allocator, f) catch { thresh_ok = false; };
        }
        JS_FreeValue(ctx, tv);
    } else {
        * = thresh_list.append(std.heap.c_allocator, 0.0) catch { thresh_ok = false; };
    }

    if (!thresh_ok) {
        JS_FreeValue(ctx, root);
        thresh_list.deinit(std.heap.c_allocator);
        return jsException();
    }

    // rootMargin & scrollMargin
    let rm_str: []u8 = std.heap.c_allocator.dupe(u8, "") catch {
        JS_FreeValue(ctx, root);
        thresh_list.deinit(std.heap.c_allocator);
        return jsException();
    };
    let sm_str: []u8 = std.heap.c_allocator.dupe(u8, "") catch {
        std.heap.c_allocator.free(rm_str);
        JS_FreeValue(ctx, root);
        thresh_list.deinit(std.heap.c_allocator);
        return jsException();
    };

    if (!jsIsUndefined(opts)) {
        const rmv = JS_GetPropertyStr(ctx, opts, "rootMargin");
        if (!jsIsException(rmv)) {
            if (!jsIsUndefined(rmv) && !jsIsNull(rmv)) {
                if (s := jsValToAllocString(ctx, rmv)) {
                    std.heap.c_allocator.free(rm_str);
                    rm_str = s;
                }
            }
            JS_FreeValue(ctx, rmv);
        } else {
            clearPendingException(ctx);
        }

        const smv = JS_GetPropertyStr(ctx, opts, "scrollMargin");
        if (!jsIsException(smv)) {
            if (!jsIsUndefined(smv) && !jsIsNull(smv)) {
                if (s := jsValToAllocString(ctx, smv)) {
                    std.heap.c_allocator.free(sm_str);
                    sm_str = s;
                }
            }
            JS_FreeValue(ctx, smv);
        } else {
            clearPendingException(ctx);
        }
    }

    const rm_parsed_opt = parseIoMarginTokens(rm_str);
    std.heap.c_allocator.free(rm_str);
    if (rm_parsed_opt == null) {
        std.heap.c_allocator.free(sm_str);
        JS_FreeValue(ctx, root);
        thresh_list.deinit(std.heap.c_allocator);
        return webidlThrowDOMException(ctx, "Failed to construct 'IntersectionObserver': Invalid rootMargin.", "SyntaxError");
    }
    const rm_parsed = rm_parsed_opt.?;

    const sm_parsed_opt = parseIoMarginTokens(sm_str);
    std.heap.c_allocator.free(sm_str);
    if (sm_parsed_opt == null) {
        std.heap.c_allocator.free(rm_parsed.text);
        JS_FreeValue(ctx, root);
        thresh_list.deinit(std.heap.c_allocator);
        return webidlThrowDOMException(ctx, "Failed to construct 'IntersectionObserver': Invalid scrollMargin.", "SyntaxError");
    }
    const sm_parsed = sm_parsed_opt.?;

    for (th of thresh_list.items) {
        if (th < 0.0 || th > 1.0) {
            std.heap.c_allocator.free(rm_parsed.text);
            std.heap.c_allocator.free(sm_parsed.text);
            JS_FreeValue(ctx, root);
            thresh_list.deinit(std.heap.c_allocator);
            return webidlThrowRangeError(ctx, "Failed to construct 'IntersectionObserver': Thresholds must be in the range [0, 1].");
        }
    }

    // Sort thresholds ascending
    let si: usize = 0;
    while (si < thresh_list.items.len) : (si += 1) {
        let sj = si + 1;
        while (sj < thresh_list.items.len) : (sj += 1) {
            if (thresh_list.items[sj] < thresh_list.items[si]) {
                const tmp = thresh_list.items[si];
                thresh_list.items[si] = thresh_list.items[sj];
                thresh_list.items[sj] = tmp;
            }
        }
    }

    const thresholds_slice = thresh_list.toOwnedSlice(std.heap.c_allocator) catch {
        std.heap.c_allocator.free(rm_parsed.text);
        std.heap.c_allocator.free(sm_parsed.text);
        JS_FreeValue(ctx, root);
        thresh_list.deinit(std.heap.c_allocator);
        return jsException();
    };

    // Build frozen JS array for thresholds
    const th_arr = JS_NewArray(ctx);
    if (jsIsException(th_arr)) {
        std.heap.c_allocator.free(thresholds_slice);
        std.heap.c_allocator.free(rm_parsed.text);
        std.heap.c_allocator.free(sm_parsed.text);
        JS_FreeValue(ctx, root);
        return th_arr;
    }
    let ai: usize = 0;
    while (ai < thresholds_slice.len) : (ai += 1) {
        * = JS_SetPropertyUint32(ctx, th_arr, u32(ai), jsFloat(thresholds_slice[ai]));
    }
    // Freeze via Object.freeze if available
    const global = JS_GetGlobalObject(ctx);
    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    if (isJsObject(obj_ctor)) {
        const freeze_fn = JS_GetPropertyStr(ctx, obj_ctor, "freeze");
        if (JS_IsFunction(ctx, freeze_fn)) {
            let fargs: [1]JSValue = [th_arr];
            const fr = unsafe { JS_Call(ctx, freeze_fn, obj_ctor, 1, @ptrCast(&fargs)) };
            if (jsIsException(fr)) clearPendingException(ctx); else JS_FreeValue(ctx, fr);
        }
        JS_FreeValue(ctx, freeze_fn);
    }
    JS_FreeValue(ctx, obj_ctor);
    JS_FreeValue(ctx, global);

    let delay_val: i64 = 0;
    let track_vis = false;
    if (!jsIsUndefined(opts)) {
        const dv = JS_GetPropertyStr(ctx, opts, "delay");
        if (!jsIsException(dv)) {
            const dnum = toFiniteFloat(ctx, dv, 0.0);
            const trunc_d = @as(i64, @intFromFloat(@trunc(dnum)));
            delay_val = if (trunc_d > 0) trunc_d else 0;
            JS_FreeValue(ctx, dv);
        } else {
            clearPendingException(ctx);
        }
        const tvv = JS_GetPropertyStr(ctx, opts, "trackVisibility");
        if (!jsIsException(tvv)) {
            track_vis = jsToBool(ctx, tvv);
            JS_FreeValue(ctx, tvv);
        } else {
            clearPendingException(ctx);
        }
    }

    const obj = JS_NewObjectClass(ctx, g_io_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, th_arr);
        std.heap.c_allocator.free(thresholds_slice);
        std.heap.c_allocator.free(rm_parsed.text);
        std.heap.c_allocator.free(sm_parsed.text);
        JS_FreeValue(ctx, root);
        return obj;
    }

    let data = std.heap.c_allocator.create(IoData) catch {
        JS_FreeValue(ctx, th_arr);
        std.heap.c_allocator.free(thresholds_slice);
        std.heap.c_allocator.free(rm_parsed.text);
        std.heap.c_allocator.free(sm_parsed.text);
        JS_FreeValue(ctx, root);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = IoData{
        callback: JS_DupValue(ctx, callback),
        root: root,
        root_margin: rm_parsed,
        scroll_margin: sm_parsed,
        thresholds_val: th_arr,
        thresholds: thresholds_slice,
        delay: delay_val,
        track_visibility: track_vis,
        targets: std.ArrayListUnmanaged(IoTargetInfo).empty,
        records: std.ArrayListUnmanaged(JSValue).empty,
        pending_microtask: false,
        poll_scheduled: false,
        last_eval_ms: 0.0,
    };
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_io_get_root(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.root);
}

@c fn qjs_io_get_root_margin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };
    return jsNewString(ctx, data.root_margin.text);
}

@c fn qjs_io_get_scroll_margin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };
    return jsNewString(ctx, data.scroll_margin.text);
}

@c fn qjs_io_get_thresholds(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.thresholds_val);
}

@c fn qjs_io_get_delay(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };
    return jsFloat(f64(data.delay));
}

@c fn qjs_io_get_track_visibility(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };
    return jsBool(data.track_visibility);
}

@c fn qjs_io_observe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'IntersectionObserver': 1 argument required, but only 0 present.");
    }
    const el = getArg(argc, argv, 0);
    if (!isJsObject(el)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'IntersectionObserver': parameter 1 is not of type 'Element'.");
    }
    const nt_v = JS_GetPropertyStr(ctx, el, "nodeType");
    const nt = if (jsIsException(nt_v)) 0.0 else toFiniteFloat(ctx, nt_v, 0.0);
    if (jsIsException(nt_v)) clearPendingException(ctx); else JS_FreeValue(ctx, nt_v);
    if (nt != 1.0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'IntersectionObserver': parameter 1 is not of type 'Element'.");
    }

    let found = false;
    for (t of data.targets.items) {
        if (sameJsObject(t.target, el)) {
            found = true;
            break;
        }
    }
    if (!found) {
        data.targets.append(std.heap.c_allocator, IoTargetInfo{
            target: JS_DupValue(ctx, el),
            last_key: null,
        }) catch {};
    }

    registerActiveIo(ctx, this_val);

    if (!data.pending_microtask) {
        data.pending_microtask = true;
        let job_args: [1]JSValue = [this_val];
        * = unsafe { JS_EnqueueJob(ctx, qjs_io_microtask_job, 1, @ptrCast(&job_args)) };
    }
    scheduleIoPollTimer(ctx, this_val, data);
    return jsUndefined();
}

@c fn qjs_io_unobserve(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsUndefined();
    const el = getArg(argc, argv, 0);

    let idx: usize = 0;
    while (idx < data.targets.items.len) : (idx += 1) {
        if (sameJsObject(data.targets.items[idx].target, el)) {
            const removed = data.targets.orderedRemove(idx);
            JS_FreeValue(ctx, removed.target);
            if (lk := removed.last_key) {
                std.heap.c_allocator.free(lk);
            }
            break;
        }
    }
    if (data.targets.items.len == 0) {
        unregisterActiveIo(ctx, this_val);
    }
    return jsUndefined();
}

@c fn qjs_io_disconnect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };
    for (t of data.targets.items) {
        JS_FreeValue(ctx, t.target);
        if (lk := t.last_key) {
            std.heap.c_allocator.free(lk);
        }
    }
    data.targets.clearRetainingCapacity();
    for (rec of data.records.items) {
        JS_FreeValue(ctx, rec);
    }
    data.records.clearRetainingCapacity();
    unregisterActiveIo(ctx, this_val);
    return jsUndefined();
}

@c fn qjs_io_take_records(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    let idx: usize = 0;
    while (idx < data.records.items.len) : (idx += 1) {
        * = JS_SetPropertyUint32(ctx, arr, u32(idx), data.records.items[idx]);
    }
    data.records.clearRetainingCapacity();
    return arr;
}

// ---------------------------------------------------------------------------
// 4. ResizeObserver
// ---------------------------------------------------------------------------

struct RoTargetInfo {
    target: JSValue;
    has_last: bool;
    last_width: f64;
    last_height: f64;
}

struct RoData {
    callback: JSValue;
    targets: std.ArrayListUnmanaged(RoTargetInfo);
    disconnected: bool;
    pending_microtask: bool;
    poll_scheduled: bool;
    last_eval_ms: f64;
}

struct RoMeasured {
    border_w: f64;
    border_h: f64;
    content_w: f64;
    content_h: f64;
    pad_left: f64;
    pad_top: f64;
}

@c fn qjs_ro_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_ro_class_id)) {
        const data = unsafe { @as(*RoData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.callback);
        for (t of data.targets.items) {
            JS_FreeValueRT(rt, t.target);
        }
        data.targets.deinit(std.heap.c_allocator);
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_ro_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_ro_class_id)) {
        const data = unsafe { @as(*RoData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.callback, mark_func);
        for (t of data.targets.items) {
            JS_MarkValue(rt, t.target, mark_func);
        }
    }
}

fn parseCssPxValue(s: []const u8): f64 {
    const trimmed = std.mem.trim(u8, s, " \t\n\r");
    if (eqIgnoreCase(trimmed, "thin") || eqIgnoreCase(trimmed, "hairline")) return 1.0;
    if (eqIgnoreCase(trimmed, "medium")) return 3.0;
    if (eqIgnoreCase(trimmed, "thick")) return 5.0;
    let num_end: usize = 0;
    if (num_end < trimmed.len && (trimmed[num_end] == '+' || trimmed[num_end] == '-')) num_end += 1;
    while (num_end < trimmed.len && (isAsciiDigit(trimmed[num_end]) || trimmed[num_end] == '.')) : (num_end += 1) {}
    if (num_end == 0) return 0.0;
    return std.fmt.parseFloat(f64, trimmed[0..num_end]) catch 0.0;
}

fn getCsPropPx(ctx: *JSContext, cs: JSValue, get_prop_fn: JSValue, prop: [*c]const u8): f64 {
    let args: [1]JSValue = [unsafe { JS_NewStringLen(ctx, prop, std.mem.len(prop)) }];
    const val = unsafe { JS_Call(ctx, get_prop_fn, cs, 1, @ptrCast(&args)) };
    JS_FreeValue(ctx, args[0]);
    if (jsIsException(val)) {
        clearPendingException(ctx);
        return 0.0;
    }
    defer JS_FreeValue(ctx, val);
    if (s := jsValToAllocString(ctx, val)) {
        defer std.heap.c_allocator.free(s);
        return parseCssPxValue(s);
    }
    return 0.0;
}

fn isBorderNoneOrHidden(ctx: *JSContext, cs: JSValue, get_prop_fn: JSValue, prop: [*c]const u8): bool {
    let args: [1]JSValue = [unsafe { JS_NewStringLen(ctx, prop, std.mem.len(prop)) }];
    const val = unsafe { JS_Call(ctx, get_prop_fn, cs, 1, @ptrCast(&args)) };
    JS_FreeValue(ctx, args[0]);
    if (jsIsException(val)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, val);
    if (s := jsValToAllocString(ctx, val)) {
        defer std.heap.c_allocator.free(s);
        const trimmed = std.mem.trim(u8, s, " \t\n\r");
        return eqIgnoreCase(trimmed, "none") || eqIgnoreCase(trimmed, "hidden");
    }
    return false;
}

fn measureResizeObserverTarget(ctx: *JSContext, el: JSValue): RoMeasured {
    const rect = callGetBoundingClientRect(ctx, el);
    const border_w = rect.width;
    const border_h = rect.height;
    if (border_w <= 0.0 && border_h <= 0.0) {
        return RoMeasured{ border_w: 0.0, border_h: 0.0, content_w: 0.0, content_h: 0.0, pad_left: 0.0, pad_top: 0.0 };
    }

    let pt: f64 = 0.0;
    let pr: f64 = 0.0;
    let pb: f64 = 0.0;
    let pl: f64 = 0.0;
    let bt: f64 = 0.0;
    let br: f64 = 0.0;
    let bb: f64 = 0.0;
    let bl: f64 = 0.0;

    const cs = callGetComputedStyle(ctx, el);
    if (isJsObject(cs)) {
        const gp = JS_GetPropertyStr(ctx, cs, "getPropertyValue");
        if (JS_IsFunction(ctx, gp)) {
            pt = getCsPropPx(ctx, cs, gp, "padding-top");
            pr = getCsPropPx(ctx, cs, gp, "padding-right");
            pb = getCsPropPx(ctx, cs, gp, "padding-bottom");
            pl = getCsPropPx(ctx, cs, gp, "padding-left");

            if (!isBorderNoneOrHidden(ctx, cs, gp, "border-top-style")) bt = getCsPropPx(ctx, cs, gp, "border-top-width");
            if (!isBorderNoneOrHidden(ctx, cs, gp, "border-right-style")) br = getCsPropPx(ctx, cs, gp, "border-right-width");
            if (!isBorderNoneOrHidden(ctx, cs, gp, "border-bottom-style")) bb = getCsPropPx(ctx, cs, gp, "border-bottom-width");
            if (!isBorderNoneOrHidden(ctx, cs, gp, "border-left-style")) bl = getCsPropPx(ctx, cs, gp, "border-left-width");
        }
        JS_FreeValue(ctx, gp);
    }
    JS_FreeValue(ctx, cs);

    const raw_cw = border_w - bl - br - pl - pr;
    const raw_ch = border_h - bt - bb - pt - pb;
    return RoMeasured{
        border_w: border_w,
        border_h: border_h,
        content_w: if (raw_cw > 0.0) raw_cw else 0.0,
        content_h: if (raw_ch > 0.0) raw_ch else 0.0,
        pad_left: pl,
        pad_top: pt,
    };
}

fn makeRoSizeArray(ctx: *JSContext, inline_size: f64, block_size: f64): JSValue {
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    const box = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, box, "inlineSize", jsFloat(inline_size));
    * = JS_SetPropertyStr(ctx, box, "blockSize", jsFloat(block_size));
    * = JS_SetPropertyUint32(ctx, arr, 0, box);
    return arr;
}

fn deliverResizeObserver(ctx: *JSContext, obs_val: JSValue, data: *RoData) {
    if (data.disconnected || data.targets.items.len == 0) return;

    const entries = JS_NewArray(ctx);
    if (jsIsException(entries)) {
        clearPendingException(ctx);
        return;
    }
    let entry_count: u32 = 0;

    let ti: usize = 0;
    while (ti < data.targets.items.len) : (ti += 1) {
        const el = data.targets.items[ti].target;
        const m = measureResizeObserverTarget(ctx, el);
        let changed = !data.targets.items[ti].has_last;
        if (!changed) {
            const dw = @abs(m.content_w - data.targets.items[ti].last_width);
            const dh = @abs(m.content_h - data.targets.items[ti].last_height);
            if (dw > 0.01 || dh > 0.01) changed = true;
        }
        if (changed) {
            data.targets.items[ti].has_last = true;
            data.targets.items[ti].last_width = m.content_w;
            data.targets.items[ti].last_height = m.content_h;

            const ent = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, ent, "target", JS_DupValue(ctx, el));
            * = JS_SetPropertyStr(ctx, ent, "contentRect", makeDOMRectReadOnly(ctx, m.pad_left, m.pad_top, m.content_w, m.content_h));
            * = JS_SetPropertyStr(ctx, ent, "borderBoxSize", makeRoSizeArray(ctx, m.border_w, m.border_h));
            * = JS_SetPropertyStr(ctx, ent, "contentBoxSize", makeRoSizeArray(ctx, m.content_w, m.content_h));
            * = JS_SetPropertyStr(ctx, ent, "devicePixelContentBoxSize", makeRoSizeArray(ctx, @round(m.content_w), @round(m.content_h)));
            * = JS_SetPropertyUint32(ctx, entries, entry_count, ent);
            entry_count += 1;
        }
    }

    if (entry_count > 0) {
        let cb_args: [2]JSValue = [entries, obs_val];
        const res = unsafe { JS_Call(ctx, data.callback, obs_val, 2, @ptrCast(&cb_args)) };
        if (jsIsException(res)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, res);
        }
    }
    JS_FreeValue(ctx, entries);
}

@c fn qjs_ro_microtask_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsInt(0);
    const obs_val = getArg(argc, argv, 0);
    if (ptr := JS_GetOpaque(obs_val, g_ro_class_id)) {
        const data = unsafe { @as(*RoData, @ptrCast(ptr)) };
        data.pending_microtask = false;
        deliverResizeObserver(ctx, obs_val, data);
    }
    return jsInt(0);
}

@c fn qjs_ro_poll_timer_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const obs_val = unsafe { func_data[0] };
    if (ptr := JS_GetOpaque(obs_val, g_ro_class_id)) {
        const data = unsafe { @as(*RoData, @ptrCast(ptr)) };
        data.poll_scheduled = false;
        if (!data.disconnected && data.targets.items.len > 0) {
            deliverResizeObserver(ctx, obs_val, data);
            if (!data.disconnected && data.targets.items.len > 0) {
                scheduleRoPollTimer(ctx, obs_val, data);
            }
        }
    }
    return jsUndefined();
}

fn scheduleRoPollTimer(ctx: *JSContext, obs_val: JSValue, data: *RoData) {
    if (data.poll_scheduled || data.disconnected || data.targets.items.len == 0) return;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st_fn = JS_GetPropertyStr(ctx, global, "setTimeout");
    defer JS_FreeValue(ctx, st_fn);
    if (!JS_IsFunction(ctx, st_fn)) return;

    let fdata: [1]JSValue = [obs_val];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ro_poll_timer_cb, "roPoll", 0, 0, 1, @ptrCast(&fdata)) };
    if (jsIsException(cb)) {
        clearPendingException(ctx);
        return;
    }
    data.poll_scheduled = true;
    let args: [2]JSValue = [cb, jsInt(100)];
    const r = unsafe { JS_Call(ctx, st_fn, global, 2, @ptrCast(&args)) };
    if (jsIsException(r)) {
        clearPendingException(ctx);
        data.poll_scheduled = false;
    } else {
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, cb);
}

@c fn qjs_ro_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'ResizeObserver': Please use the 'new' operator.");
    }
    if (argc < 1 || !JS_IsFunction(ctx, getArg(argc, argv, 0))) {
        return webidlThrowTypeError(ctx, "Callback required");
    }
    const callback = getArg(argc, argv, 0);

    const obj = JS_NewObjectClass(ctx, g_ro_class_id);
    if (jsIsException(obj)) return obj;

    let data = std.heap.c_allocator.create(RoData) catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = RoData{
        callback: JS_DupValue(ctx, callback),
        targets: std.ArrayListUnmanaged(RoTargetInfo).empty,
        disconnected: false,
        pending_microtask: false,
        poll_scheduled: false,
        last_eval_ms: 0.0,
    };
    unsafe { * = JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_ro_observe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_ro_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RoData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsUndefined();
    const el = getArg(argc, argv, 0);
    if (!jsToBool(ctx, el)) return jsUndefined();

    data.disconnected = false;
    let found = false;
    for (t of data.targets.items) {
        if (sameJsObject(t.target, el)) {
            found = true;
            break;
        }
    }
    if (!found) {
        data.targets.append(std.heap.c_allocator, RoTargetInfo{
            target: JS_DupValue(ctx, el),
            has_last: false,
            last_width: 0.0,
            last_height: 0.0,
        }) catch {};
    }

    if (!data.pending_microtask) {
        data.pending_microtask = true;
        let job_args: [1]JSValue = [this_val];
        * = unsafe { JS_EnqueueJob(ctx, qjs_ro_microtask_job, 1, @ptrCast(&job_args)) };
    }
    scheduleRoPollTimer(ctx, this_val, data);
    return jsUndefined();
}

@c fn qjs_ro_unobserve(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_ro_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RoData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsUndefined();
    const el = getArg(argc, argv, 0);

    let idx: usize = 0;
    while (idx < data.targets.items.len) : (idx += 1) {
        if (sameJsObject(data.targets.items[idx].target, el)) {
            const removed = data.targets.orderedRemove(idx);
            JS_FreeValue(ctx, removed.target);
            break;
        }
    }
    return jsUndefined();
}

@c fn qjs_ro_disconnect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_ro_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*RoData, @ptrCast(ptr.?)) };
    data.disconnected = true;
    for (t of data.targets.items) {
        JS_FreeValue(ctx, t.target);
    }
    data.targets.clearRetainingCapacity();
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerObserverClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. IntersectionObserverEntry
    if (g_io_entry_class_id == 0) * = JS_NewClassID(rt, &g_io_entry_class_id);
    let io_entry_def = JSClassDef{
        class_name: "IntersectionObserverEntry",
        finalizer: qjs_io_entry_finalizer,
        gc_mark: qjs_io_entry_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_io_entry_class_id, &io_entry_def);
    webidlRegisterDescriptor(g_io_entry_class_id, 0, "IntersectionObserverEntry");
    const io_entry_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, io_entry_proto, "time", qjs_io_entry_get_time, null);
    webidlDefineGetterSetter(ctx, io_entry_proto, "rootBounds", qjs_io_entry_get_root_bounds, null);
    webidlDefineGetterSetter(ctx, io_entry_proto, "boundingClientRect", qjs_io_entry_get_bcr, null);
    webidlDefineGetterSetter(ctx, io_entry_proto, "intersectionRect", qjs_io_entry_get_intersection_rect, null);
    webidlDefineGetterSetter(ctx, io_entry_proto, "isIntersecting", qjs_io_entry_get_is_intersecting, null);
    webidlDefineGetterSetter(ctx, io_entry_proto, "isVisible", qjs_io_entry_get_is_visible, null);
    webidlDefineGetterSetter(ctx, io_entry_proto, "intersectionRatio", qjs_io_entry_get_ratio, null);
    webidlDefineGetterSetter(ctx, io_entry_proto, "target", qjs_io_entry_get_target, null);
    webidlDefineToStringTag(ctx, io_entry_proto, "IntersectionObserverEntry");
    JS_SetClassProto(ctx, g_io_entry_class_id, JS_DupValue(ctx, io_entry_proto));

    const io_entry_ctor = unsafe { JS_NewCFunction2(ctx, qjs_io_entry_ctor, "IntersectionObserverEntry", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, io_entry_ctor, io_entry_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IntersectionObserverEntry", io_entry_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, io_entry_proto);

    // 2. IntersectionObserver
    if (g_io_class_id == 0) * = JS_NewClassID(rt, &g_io_class_id);
    let io_def = JSClassDef{
        class_name: "IntersectionObserver",
        finalizer: qjs_io_finalizer,
        gc_mark: qjs_io_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_io_class_id, &io_def);
    webidlRegisterDescriptor(g_io_class_id, 0, "IntersectionObserver");
    const io_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, io_proto, "root", qjs_io_get_root, null);
    webidlDefineGetterSetter(ctx, io_proto, "rootMargin", qjs_io_get_root_margin, null);
    webidlDefineGetterSetter(ctx, io_proto, "scrollMargin", qjs_io_get_scroll_margin, null);
    webidlDefineGetterSetter(ctx, io_proto, "thresholds", qjs_io_get_thresholds, null);
    webidlDefineGetterSetter(ctx, io_proto, "delay", qjs_io_get_delay, null);
    webidlDefineGetterSetter(ctx, io_proto, "trackVisibility", qjs_io_get_track_visibility, null);
    webidlDefineMethod(ctx, io_proto, "observe", qjs_io_observe, 1);
    webidlDefineMethod(ctx, io_proto, "unobserve", qjs_io_unobserve, 1);
    webidlDefineMethod(ctx, io_proto, "disconnect", qjs_io_disconnect, 0);
    webidlDefineMethod(ctx, io_proto, "takeRecords", qjs_io_take_records, 0);
    webidlDefineToStringTag(ctx, io_proto, "IntersectionObserver");
    JS_SetClassProto(ctx, g_io_class_id, JS_DupValue(ctx, io_proto));

    const io_ctor = unsafe { JS_NewCFunction2(ctx, qjs_io_ctor, "IntersectionObserver", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, io_ctor, io_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "IntersectionObserver", io_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, io_proto);

    // 3. ResizeObserver
    if (g_ro_class_id == 0) * = JS_NewClassID(rt, &g_ro_class_id);
    let ro_def = JSClassDef{
        class_name: "ResizeObserver",
        finalizer: qjs_ro_finalizer,
        gc_mark: qjs_ro_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_ro_class_id, &ro_def);
    webidlRegisterDescriptor(g_ro_class_id, 0, "ResizeObserver");
    const ro_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, ro_proto, "observe", qjs_ro_observe, 1);
    webidlDefineMethod(ctx, ro_proto, "unobserve", qjs_ro_unobserve, 1);
    webidlDefineMethod(ctx, ro_proto, "disconnect", qjs_ro_disconnect, 0);
    webidlDefineToStringTag(ctx, ro_proto, "ResizeObserver");
    JS_SetClassProto(ctx, g_ro_class_id, JS_DupValue(ctx, ro_proto));

    const ro_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ro_ctor, "ResizeObserver", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ro_ctor, ro_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ResizeObserver", ro_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ro_proto);

    registerObservableClasses(ctx, global_obj);
}
