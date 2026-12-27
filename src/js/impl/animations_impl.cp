// src/js/impl/animations_impl.cp
// Native CP implementation for Web Animations API (web-animations-1):
// AnimationTimeline, DocumentTimeline, AnimationEffect, KeyframeEffect,
// Animation, AnimationPlaybackEvent, AnimationEvent.

import { getHostMilliTimestamp } from "../../eval/host_clock.cp";
import {
    JSRuntime,
    JSContext,
    JSGCObjectHeader,
    JSClassDef,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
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
    JS_CFUNC_generic,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_MarkValue,
    JS_Call,
    JS_CallConstructor,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    JS_GetException,
    JS_ToFloat64,
    JS_NewPromiseCapability,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    jsNull,
    jsUndefined,
    jsBool,
    jsInt,
    jsFloat,
    jsException,
    jsToBool,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlToDouble,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

pub let g_anim_timeline_class_id: u32 = 0;
pub let g_doc_timeline_class_id: u32 = 0;
pub let g_anim_effect_class_id: u32 = 0;
pub let g_keyframe_effect_class_id: u32 = 0;
pub let g_animation_class_id: u32 = 0;
pub let g_anim_playback_event_class_id: u32 = 0;
pub let g_anim_event_class_id: u32 = 0;

let g_empty_u8: [0]u8 = [];

pub fn getAnimationClassId(): u32 {
    return g_animation_class_id;
}

let g_timeline_base_ms: f64 = 0.0;
let g_timeline_base_init: bool = false;
let g_timeline_turn_now_ms: f64 = 0.0;
let g_timeline_has_turn_now: bool = false;

// ---------------------------------------------------------------------------
// Shared Helpers
// ---------------------------------------------------------------------------

fn getTimelineNowMs(): f64 {
    const now = @as(f64, @floatFromInt(getHostMilliTimestamp()));
    if (!g_timeline_base_init) {
        g_timeline_base_ms = now;
        g_timeline_base_init = true;
    }
    return now - g_timeline_base_ms;
}

@c fn qjs_reset_timeline_turn_now(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    g_timeline_has_turn_now = false;
    return jsUndefined();
}

fn scheduleTimelineMicrotask(ctx: *JSContext, cb: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const qmt = unsafe { JS_GetPropertyStr(ctx, global, "queueMicrotask") };
    if (JS_IsFunction(ctx, qmt)) {
        let args: [1]JSValue = [cb];
        const res = unsafe { JS_Call(ctx, qmt, global, 1, @ptrCast(&args[0])) };
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, qmt);
        return;
    }
    JS_FreeValue(ctx, qmt);
    const prom = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, prom);
    if (prom.tag == JS_TAG_OBJECT) {
        const res_fn = unsafe { JS_GetPropertyStr(ctx, prom, "resolve") };
        defer JS_FreeValue(ctx, res_fn);
        if (JS_IsFunction(ctx, res_fn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const p_obj = unsafe { JS_Call(ctx, res_fn, prom, 0, @ptrCast(&dummy[0])) };
            if (!jsIsException(p_obj)) {
                defer JS_FreeValue(ctx, p_obj);
                const then_fn = unsafe { JS_GetPropertyStr(ctx, p_obj, "then") };
                defer JS_FreeValue(ctx, then_fn);
                if (JS_IsFunction(ctx, then_fn)) {
                    let targs: [1]JSValue = [cb];
                    const tres = unsafe { JS_Call(ctx, then_fn, p_obj, 1, @ptrCast(&targs[0])) };
                    if (jsIsException(tres)) clearPendingException(ctx) else JS_FreeValue(ctx, tres);
                }
            } else {
                clearPendingException(ctx);
            }
        }
    }
}

fn getSampledTimelineNowMs(ctx: *JSContext): f64 {
    if (!g_timeline_has_turn_now) {
        g_timeline_turn_now_ms = getTimelineNowMs();
        g_timeline_has_turn_now = true;
        const cb = unsafe { JS_NewCFunction2(ctx, qjs_reset_timeline_turn_now, "resetTimelineTurnNow", 0, JS_CFUNC_generic, 0) };
        scheduleTimelineMicrotask(ctx, cb);
        JS_FreeValue(ctx, cb);
    }
    return g_timeline_turn_now_ms;
}

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) return unsafe { JS_NewStringLen(ctx, "", 0) };
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

// Opaque string slices stored inside QuickJS animation objects and freed by GC finalizers.
fn freeSlice(alloc: std.mem.Allocator, s: []u8) {
    if (s.len > 0) unsafe { alloc.free(s); }
}

fn freeOptSlice(alloc: std.mem.Allocator, opt: ([]u8)?) {
    if (s := opt) {
        if (s.len > 0) unsafe { alloc.free(s); }
    }
}

fn dupeStr(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    if (s.len == 0) return "";
    const copy = unsafe { alloc.alloc(u8, s.len) } catch return null;
    @memcpy(copy, s);
    return copy;
}

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn dupeJsValueToString(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator, ok: *bool): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        ok.* = false;
        return "";
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return "";
    // Owned string slice stored in QuickJS opaque object and freed by GC finalizer.
    const copy = unsafe { alloc.alloc(u8, len) } catch {
        ok.* = false;
        return "";
    };
    @memcpy(copy, unsafe { ptr.?[0..len] });
    return copy;
}

fn readPropStringOrEmpty(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, alloc: std.mem.Allocator, ok: *bool): []u8 {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) return "";
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return "";
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val)) return "";
    return dupeJsValueToString(ctx, val, alloc, ok);
}

fn readPropNullableDouble(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, has_out: *bool, val_out: *f64, ok: *bool) {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) {
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val) || jsIsNull(val)) {
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    let d: f64 = 0.0;
    if (!webidlToDouble(ctx, val, &d)) {
        ok.* = false;
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    has_out.* = true;
    val_out.* = d;
}

fn createSubclassInstance(ctx: *JSContext, class_id: u32, new_target: JSValue): JSValue {
    const obj = JS_NewObjectClass(ctx, class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) return jsException();
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto) && nt_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    return obj;
}

fn callBaseEventCtor(ctx: *JSContext, this_obj: JSValue, argc: i32, argv: [*]const JSValue!): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const event_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, event_ctor);
    if (jsIsUndefined(event_ctor) || jsIsException(event_ctor)) return true;
    const res = JS_Call(ctx, event_ctor, this_obj, argc, argv);
    if (jsIsException(res)) return false;
    JS_FreeValue(ctx, res);
    return true;
}

fn createDOMExceptionValue(ctx: *JSContext, msg: []const u8, dom_name: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, ctor);
    if (jsIsUndefined(ctor) || jsIsException(ctor)) {
        return newJsStr(ctx, msg);
    }
    const msg_val = newJsStr(ctx, msg);
    const name_val = newJsStr(ctx, dom_name);
    let args: [2]JSValue = [msg_val, name_val];
    const obj = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, msg_val);
    JS_FreeValue(ctx, name_val);
    if (jsIsException(obj)) {
        clearPendingException(ctx);
        return newJsStr(ctx, msg);
    }
    return obj;
}

fn callJsZeroArg(ctx: *JSContext, fn_val: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, fn_val, this_val, 0, @ptrCast(&dummy[0])) };
}

fn callResolveOrReject(ctx: *JSContext, fn_val: JSValue, arg: JSValue) {
    if (!JS_IsFunction(ctx, fn_val)) return;
    let args: [1]JSValue = [arg];
    const res = unsafe { JS_Call(ctx, fn_val, jsUndefined(), 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn bumpDomEpoch(ctx: *JSContext) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const cur = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_domMutationEpoch") };
    let next_val: i64 = 1;
    if (!jsIsException(cur) && !jsIsUndefined(cur) && !jsIsNull(cur)) {
        let d: f64 = 0.0;
        if (JS_ToFloat64(ctx, &d, cur) >= 0 && std.math.isFinite(d)) {
            next_val = @as(i64, @intFromFloat(d)) + 1;
        }
    }
    if (jsIsException(cur)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, cur);
    }
    * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_domMutationEpoch", jsFloat(@as(f64, @floatFromInt(next_val)))) };
}

fn isValidFillMode(s: []const u8): bool {
    return std.mem.eql(u8, s, "none") ||
        std.mem.eql(u8, s, "forwards") ||
        std.mem.eql(u8, s, "backwards") ||
        std.mem.eql(u8, s, "both") ||
        std.mem.eql(u8, s, "auto");
}

fn isValidDirection(s: []const u8): bool {
    return std.mem.eql(u8, s, "normal") ||
        std.mem.eql(u8, s, "reverse") ||
        std.mem.eql(u8, s, "alternate") ||
        std.mem.eql(u8, s, "alternate-reverse");
}

fn isValidComposite(s: []const u8): bool {
    return std.mem.eql(u8, s, "replace") ||
        std.mem.eql(u8, s, "add") ||
        std.mem.eql(u8, s, "accumulate");
}

fn isValidIterationComposite(s: []const u8): bool {
    return std.mem.eql(u8, s, "replace") ||
        std.mem.eql(u8, s, "accumulate");
}

fn trimAscii(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\r\n");
}

fn asciiLowerBuf(s: []const u8, buf: []u8): []const u8 {
    const n = @min(s.len, buf.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        buf[i] = std.ascii.toLower(s[i]);
    }
    return buf[0..n];
}

fn parseCubicBezierParams(s: []const u8, x1: *f64, y1: *f64, x2: *f64, y2: *f64): bool {
    if (!std.mem.startsWith(u8, s, "cubic-bezier(") || !std.mem.endsWith(u8, s, ")")) return false;
    const body = s[13 .. s.len - 1];
    let it = std.mem.splitScalar(u8, body, ',');
    let vals: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    let count: usize = 0;
    while (part := it.next()) {
        if (count >= 4) return false;
        const t = trimAscii(part);
        if (t.len == 0) return false;
        const v = std.fmt.parseFloat(f64, t) catch return false;
        if (!std.math.isFinite(v)) return false;
        vals[count] = v;
        count += 1;
    }
    if (count != 4) return false;
    if (vals[0] < 0.0 || vals[0] > 1.0 || vals[2] < 0.0 || vals[2] > 1.0) return false;
    x1.* = vals[0];
    y1.* = vals[1];
    x2.* = vals[2];
    y2.* = vals[3];
    return true;
}

fn validateAndNormalizeEasing(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (jsIsUndefined(val) || jsIsNull(val)) {
        return dupeStr(alloc, "linear");
    }
    let ok = true;
    const raw = dupeJsValueToString(ctx, val, alloc, &ok);
    if (!ok) return null;
    defer freeSlice(alloc, raw);

    const trimmed = trimAscii(raw);
    let lower_buf: [256]u8 = [0; 256];
    const lower = asciiLowerBuf(trimmed, &lower_buf);

    if (std.mem.eql(u8, lower, "linear") ||
        std.mem.eql(u8, lower, "ease") ||
        std.mem.eql(u8, lower, "ease-in") ||
        std.mem.eql(u8, lower, "ease-out") ||
        std.mem.eql(u8, lower, "ease-in-out") ||
        std.mem.eql(u8, lower, "step-start") ||
        std.mem.eql(u8, lower, "step-end"))
    {
        return dupeStr(alloc, lower);
    }

    let x1: f64 = 0.0;
    let y1: f64 = 0.0;
    let x2: f64 = 0.0;
    let y2: f64 = 0.0;
    if (parseCubicBezierParams(lower, &x1, &y1, &x2, &y2)) {
        return dupeStr(alloc, lower);
    }

    if (std.mem.startsWith(u8, lower, "steps(") && std.mem.endsWith(u8, lower, ")")) {
        return dupeStr(alloc, lower);
    }
    if (std.mem.startsWith(u8, lower, "linear(") && std.mem.endsWith(u8, lower, ")")) {
        const body = trimAscii(lower[7 .. lower.len - 1]);
        if (body.len > 0) {
            return dupeStr(alloc, lower);
        }
    }

    // Check host easing validator if registered
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const vfn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_validate_easing") };
    defer JS_FreeValue(ctx, vfn);
    if (JS_IsFunction(ctx, vfn)) {
        const s_val = newJsStr(ctx, lower);
        let args: [1]JSValue = [s_val];
        const res = unsafe { JS_Call(ctx, vfn, global, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, s_val);
        if (!jsIsException(res)) {
            const valid = jsToBool(ctx, res);
            JS_FreeValue(ctx, res);
            if (valid) return dupeStr(alloc, lower);
        } else {
            clearPendingException(ctx);
        }
    }

    * = webidlThrowTypeError(ctx, "Failed to parse easing: Invalid timing function.");
    return null;
}

fn evalCubicBezier(x1: f64, y1: f64, x2: f64, y2: f64, x: f64): f64 {
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    // Newton-Raphson + binary subdivision on t in [0, 1]
    let lo: f64 = 0.0;
    let hi: f64 = 1.0;
    let t: f64 = x;
    let iter: usize = 0;
    while (iter < 48) : (iter += 1) {
        const mt = 1.0 - t;
        const bx = 3.0 * mt * mt * t * x1 + 3.0 * mt * t * t * x2 + t * t * t;
        const diff = bx - x;
        if (@abs(diff) < 1.0e-12) break;
        if (diff < 0.0) lo = t else hi = t;
        t = 0.5 * (lo + hi);
    }
    const mt = 1.0 - t;
    return 3.0 * mt * mt * t * y1 + 3.0 * mt * t * t * y2 + t * t * t;
}

fn evalStepsEasing(easing: []const u8, t: f64): f64? {
    if (!std.mem.startsWith(u8, easing, "steps(") || !std.mem.endsWith(u8, easing, ")")) return null;
    const body = trimAscii(easing[6 .. easing.len - 1]);
    if (body.len == 0) return null;
    let n_str = body;
    let pos_str: []const u8 = "end";
    if (comma_idx := std.mem.indexOfScalar(u8, body, ',')) {
        n_str = trimAscii(body[0..comma_idx]);
        pos_str = trimAscii(body[comma_idx + 1 ..]);
    }
    const n_int = std.fmt.parseInt(i64, n_str, 10) catch return null;
    if (n_int <= 0) return null;
    const n = @as(f64, @floatFromInt(n_int));
    if (std.mem.eql(u8, pos_str, "start") || std.mem.eql(u8, pos_str, "jump-start")) {
        if (t < 0.0) return 0.0;
        if (t >= 1.0) return 1.0;
        return @min(1.0, (@floor(t * n) + 1.0) / n);
    }
    if (std.mem.eql(u8, pos_str, "jump-none")) {
        if (n_int <= 1) return 0.0;
        if (t < 0.0) return 0.0;
        if (t >= 1.0) return 1.0;
        return @min(n - 1.0, @floor(t * n)) / (n - 1.0);
    }
    if (std.mem.eql(u8, pos_str, "jump-both")) {
        if (t < 0.0) return 0.0;
        if (t >= 1.0) return 1.0;
        return (@floor(t * n) + 1.0) / (n + 1.0);
    }
    // "end" or "jump-end"
    if (t < 0.0) return 0.0;
    if (t >= 1.0) return 1.0;
    return @floor(t * n) / n;
}

fn evaluateEasing(easing: []const u8, t: f64): f64 {
    if (easing.len == 0 || std.mem.eql(u8, easing, "linear")) return t;
    if (std.mem.eql(u8, easing, "ease")) return evalCubicBezier(0.25, 0.1, 0.25, 1.0, t);
    if (std.mem.eql(u8, easing, "ease-in")) return evalCubicBezier(0.42, 0.0, 1.0, 1.0, t);
    if (std.mem.eql(u8, easing, "ease-out")) return evalCubicBezier(0.0, 0.0, 0.58, 1.0, t);
    if (std.mem.eql(u8, easing, "ease-in-out")) return evalCubicBezier(0.42, 0.0, 0.58, 1.0, t);
    if (std.mem.eql(u8, easing, "step-start")) return if (t >= 0.0) 1.0 else 0.0;
    if (std.mem.eql(u8, easing, "step-end")) return if (t >= 1.0) 1.0 else 0.0;
    if (sv := evalStepsEasing(easing, t)) return sv;
    let x1: f64 = 0.0;
    let y1: f64 = 0.0;
    let x2: f64 = 0.0;
    let y2: f64 = 0.0;
    if (parseCubicBezierParams(easing, &x1, &y1, &x2, &y2)) {
        return evalCubicBezier(x1, y1, x2, y2, t);
    }
    return t;
}

// ---------------------------------------------------------------------------
// 1. AnimationTimeline & DocumentTimeline
// ---------------------------------------------------------------------------

struct DocumentTimelineData {
    origin_time: f64,
}

@c fn qjs_anim_timeline_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_anim_timeline_get_current_time(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_anim_timeline_class_id);
    if (ptr == null) return jsException();
    return jsNull();
}

@c fn qjs_anim_timeline_get_duration(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_anim_timeline_class_id);
    if (ptr == null) return jsException();
    return jsNull();
}

@c fn qjs_doc_timeline_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_doc_timeline_class_id)) {
        const data = unsafe { @as(*DocumentTimelineData, @ptrCast(ptr)) };
        // QuickJS opaque object freed in GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_doc_timeline_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'DocumentTimeline': Please use the 'new' operator.");
    }
    let origin_time: f64 = 0.0;
    if (argc >= 1) {
        const opts = unsafe { argv[0] };
        if (!jsIsUndefined(opts) && !jsIsNull(opts)) {
            if (opts.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to construct 'DocumentTimeline': parameter 1 ('options') is not an object.");
            }
            const ot_val = unsafe { JS_GetPropertyStr(ctx, opts, "originTime") };
            if (jsIsException(ot_val)) return jsException();
            defer JS_FreeValue(ctx, ot_val);
            if (!jsIsUndefined(ot_val)) {
                let d: f64 = 0.0;
                if (!webidlToDouble(ctx, ot_val, &d)) {
                    return jsException();
                }
                origin_time = d;
            }
        }
    }

    const obj = createSubclassInstance(ctx, g_doc_timeline_class_id, new_target);
    if (jsIsException(obj)) return jsException();

    const alloc = std.heap.c_allocator;
    // QuickJS opaque object freed in qjs_doc_timeline_finalizer.
    let data = unsafe { alloc.create(DocumentTimelineData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = DocumentTimelineData{
        origin_time: origin_time,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_doc_timeline_get_current_time(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_doc_timeline_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*DocumentTimelineData, @ptrCast(ptr.?)) };
    return jsFloat(getSampledTimelineNowMs(ctx) - data.origin_time);
}

fn createDefaultDocumentTimeline(ctx: *JSContext): JSValue {
    const obj = JS_NewObjectClass(ctx, g_doc_timeline_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    // QuickJS opaque object freed in qjs_doc_timeline_finalizer.
    let data = unsafe { alloc.create(DocumentTimelineData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = DocumentTimelineData{ origin_time: 0.0 };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

// ---------------------------------------------------------------------------
// 2. AnimationEffect & KeyframeEffect
// ---------------------------------------------------------------------------

struct KeyframeEffectData {
    target: JSValue,
    animation: JSValue,
    keyframes: JSValue,
    pseudo_element: ([]u8)?,
    composite: []u8,
    iteration_composite: []u8,
    delay: f64,
    end_delay: f64,
    fill: []u8,
    iteration_start: f64,
    iterations: f64,
    duration_is_auto: bool,
    duration: f64,
    direction: []u8,
    easing: []u8,
}

@c fn qjs_anim_effect_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_keyframe_effect_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_keyframe_effect_class_id)) {
        const data = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.target);
        JS_FreeValueRT(rt, data.animation);
        JS_FreeValueRT(rt, data.keyframes);
        const alloc = std.heap.c_allocator;
        freeOptSlice(alloc, data.pseudo_element);
        freeSlice(alloc, data.composite);
        freeSlice(alloc, data.iteration_composite);
        freeSlice(alloc, data.fill);
        freeSlice(alloc, data.direction);
        freeSlice(alloc, data.easing);
        // QuickJS opaque object freed in GC finalizer.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_keyframe_effect_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_keyframe_effect_class_id)) {
        const data = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.target, mark_func);
        JS_MarkValue(rt, data.animation, mark_func);
        JS_MarkValue(rt, data.keyframes, mark_func);
    }
}

fn cloneShallowObject(ctx: *JSContext, src: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const assign_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "assign") };
    defer JS_FreeValue(ctx, assign_fn);
    const out = JS_NewObject(ctx);
    if (jsIsException(out)) return out;
    if (JS_IsFunction(ctx, assign_fn) && src.tag == JS_TAG_OBJECT) {
        let args: [2]JSValue = [out, src];
        const res = unsafe { JS_Call(ctx, assign_fn, obj_ctor, 2, @ptrCast(&args[0])) };
        if (jsIsException(res)) {
            JS_FreeValue(ctx, out);
            return jsException();
        }
        JS_FreeValue(ctx, res);
    }
    return out;
}

fn normalizeKeyframes(ctx: *JSContext, input: JSValue, alloc: std.mem.Allocator): JSValue {
    const out_arr = JS_NewArray(ctx);
    if (jsIsException(out_arr)) return out_arr;
    if (jsIsUndefined(input) || jsIsNull(input)) return out_arr;

    if (JS_IsArray(input)) {
        const len_val = unsafe { JS_GetPropertyStr(ctx, input, "length") };
        if (jsIsException(len_val)) {
            JS_FreeValue(ctx, out_arr);
            return jsException();
        }
        let len_f: f64 = 0.0;
        * = JS_ToFloat64(ctx, &len_f, len_val);
        JS_FreeValue(ctx, len_val);
        const len: u32 = if (len_f > 0.0) @as(u32, @intFromFloat(len_f)) else 0;

        let prev_offset: f64 = -std.math.inf(f64);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, input, i);
            if (jsIsException(item)) {
                JS_FreeValue(ctx, out_arr);
                return jsException();
            }
            const frame = if (item.tag == JS_TAG_OBJECT) cloneShallowObject(ctx, item) else JS_NewObject(ctx);
            JS_FreeValue(ctx, item);
            if (jsIsException(frame)) {
                JS_FreeValue(ctx, out_arr);
                return jsException();
            }

            // Validate easing if present
            const easing_val = unsafe { JS_GetPropertyStr(ctx, frame, "easing") };
            if (jsIsException(easing_val)) {
                JS_FreeValue(ctx, frame);
                JS_FreeValue(ctx, out_arr);
                return jsException();
            }
            if (!jsIsUndefined(easing_val)) {
                const norm_opt = validateAndNormalizeEasing(ctx, easing_val, alloc);
                JS_FreeValue(ctx, easing_val);
                if (norm_opt == null) {
                    JS_FreeValue(ctx, frame);
                    JS_FreeValue(ctx, out_arr);
                    return jsException();
                }
                const norm = norm_opt.?;
                * = unsafe { JS_SetPropertyStr(ctx, frame, "easing", newJsStr(ctx, norm)) };
                freeSlice(alloc, norm);
            } else {
                JS_FreeValue(ctx, easing_val);
            }

            // Validate offset if present
            const off_val = unsafe { JS_GetPropertyStr(ctx, frame, "offset") };
            if (jsIsException(off_val)) {
                JS_FreeValue(ctx, frame);
                JS_FreeValue(ctx, out_arr);
                return jsException();
            }
            if (!jsIsUndefined(off_val) && !jsIsNull(off_val)) {
                let off: f64 = 0.0;
                if (JS_ToFloat64(ctx, &off, off_val) < 0) {
                    JS_FreeValue(ctx, off_val);
                    JS_FreeValue(ctx, frame);
                    JS_FreeValue(ctx, out_arr);
                    return jsException();
                }
                JS_FreeValue(ctx, off_val);
                if (std.math.isNan(off) || off < 0.0 || off > 1.0) {
                    JS_FreeValue(ctx, frame);
                    JS_FreeValue(ctx, out_arr);
                    return webidlThrowTypeError(ctx, "Offsets must be in the range [0, 1].");
                }
                if (off < prev_offset) {
                    JS_FreeValue(ctx, frame);
                    JS_FreeValue(ctx, out_arr);
                    return webidlThrowTypeError(ctx, "Keyframes with specified offsets are not loosely sorted.");
                }
                prev_offset = off;
                * = unsafe { JS_SetPropertyStr(ctx, frame, "offset", jsFloat(off)) };
            } else {
                JS_FreeValue(ctx, off_val);
            }

            * = JS_SetPropertyUint32(ctx, out_arr, i, frame);
        }
        return out_arr;
    }

    if (input.tag != JS_TAG_OBJECT) {
        return out_arr;
    }

    // Property-indexed keyframes: { color: ["red", "blue"], ... }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
    defer JS_FreeValue(ctx, keys_fn);
    if (!JS_IsFunction(ctx, keys_fn)) return out_arr;

    let keys_args: [1]JSValue = [input];
    const keys_arr = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&keys_args[0])) };
    if (jsIsException(keys_arr)) {
        JS_FreeValue(ctx, out_arr);
        return jsException();
    }
    defer JS_FreeValue(ctx, keys_arr);

    const klen_val = unsafe { JS_GetPropertyStr(ctx, keys_arr, "length") };
    let klen_f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &klen_f, klen_val);
    JS_FreeValue(ctx, klen_val);
    const klen: u32 = if (klen_f > 0.0) @as(u32, @intFromFloat(klen_f)) else 0;

    // Validate shared easing
    let shared_easing: ([]u8)? = null;
    defer freeOptSlice(alloc, shared_easing);
    const se_val = unsafe { JS_GetPropertyStr(ctx, input, "easing") };
    if (!jsIsException(se_val) && !jsIsUndefined(se_val)) {
        shared_easing = validateAndNormalizeEasing(ctx, se_val, alloc);
        JS_FreeValue(ctx, se_val);
        if (shared_easing == null) {
            JS_FreeValue(ctx, out_arr);
            return jsException();
        }
    } else {
        if (jsIsException(se_val)) clearPendingException(ctx) else JS_FreeValue(ctx, se_val);
    }

    let max_len: u32 = 0;
    let ki: u32 = 0;
    while (ki < klen) : (ki += 1) {
        const k_val = JS_GetPropertyUint32(ctx, keys_arr, ki);
        let k_len: usize = 0;
        const k_ptr = JS_ToCStringLen2(ctx, &k_len, k_val, 0);
        if (k_ptr != null) {
            const ks = unsafe { k_ptr.?[0..k_len] };
            if (!std.mem.eql(u8, ks, "easing") && !std.mem.eql(u8, ks, "composite") && !std.mem.eql(u8, ks, "offset")) {
                const pv = unsafe { JS_GetPropertyStr(ctx, input, @ptrCast(k_ptr.?)) };
                if (!jsIsException(pv)) {
                    if (JS_IsArray(pv)) {
                        const plen_val = unsafe { JS_GetPropertyStr(ctx, pv, "length") };
                        let plen_f: f64 = 0.0;
                        * = JS_ToFloat64(ctx, &plen_f, plen_val);
                        JS_FreeValue(ctx, plen_val);
                        const plen: u32 = if (plen_f > 0.0) @as(u32, @intFromFloat(plen_f)) else 0;
                        if (plen > max_len) max_len = plen;
                    } else if (!jsIsUndefined(pv)) {
                        if (max_len < 1) max_len = 1;
                    }
                    JS_FreeValue(ctx, pv);
                } else {
                    clearPendingException(ctx);
                }
            }
            JS_FreeCString(ctx, k_ptr);
        }
        JS_FreeValue(ctx, k_val);
    }

    if (max_len == 0) return out_arr;

    let fi: u32 = 0;
    while (fi < max_len) : (fi += 1) {
        const frame = JS_NewObject(ctx);
        if (jsIsException(frame)) {
            JS_FreeValue(ctx, out_arr);
            return jsException();
        }
        const computed_off: f64 = if (max_len > 1) @as(f64, @floatFromInt(fi)) / @as(f64, @floatFromInt(max_len - 1)) else 1.0;
        * = unsafe { JS_SetPropertyStr(ctx, frame, "offset", jsFloat(computed_off)) };
        if (se := shared_easing) {
            * = unsafe { JS_SetPropertyStr(ctx, frame, "easing", newJsStr(ctx, se)) };
        }
        let kj: u32 = 0;
        while (kj < klen) : (kj += 1) {
            const k_val = JS_GetPropertyUint32(ctx, keys_arr, kj);
            let k_len: usize = 0;
            const k_ptr = JS_ToCStringLen2(ctx, &k_len, k_val, 0);
            if (k_ptr != null) {
                const ks = unsafe { k_ptr.?[0..k_len] };
                if (!std.mem.eql(u8, ks, "easing") && !std.mem.eql(u8, ks, "composite") && !std.mem.eql(u8, ks, "offset")) {
                    const pv = unsafe { JS_GetPropertyStr(ctx, input, @ptrCast(k_ptr.?)) };
                    if (!jsIsException(pv)) {
                        if (JS_IsArray(pv)) {
                            const elem = JS_GetPropertyUint32(ctx, pv, fi);
                            if (!jsIsException(elem) && !jsIsUndefined(elem)) {
                                * = unsafe { JS_SetPropertyStr(ctx, frame, @ptrCast(k_ptr.?), elem) };
                            } else {
                                if (jsIsException(elem)) clearPendingException(ctx) else JS_FreeValue(ctx, elem);
                            }
                        } else if (fi == 0 && !jsIsUndefined(pv)) {
                            * = unsafe { JS_SetPropertyStr(ctx, frame, @ptrCast(k_ptr.?), JS_DupValue(ctx, pv)) };
                        }
                        JS_FreeValue(ctx, pv);
                    } else {
                        clearPendingException(ctx);
                    }
                }
                JS_FreeCString(ctx, k_ptr);
            }
            JS_FreeValue(ctx, k_val);
        }
        * = JS_SetPropertyUint32(ctx, out_arr, fi, frame);
    }

    return out_arr;
}

@c fn qjs_keyframe_effect_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'KeyframeEffect': Please use the 'new' operator.");
    }
    const alloc = std.heap.c_allocator;

    // Copy constructor: new KeyframeEffect(source)
    if (argc == 1) {
        const arg0 = unsafe { argv[0] };
        if (arg0.tag == JS_TAG_OBJECT) {
            if (src_ptr := JS_GetOpaque(arg0, g_keyframe_effect_class_id)) {
                const src = unsafe { @as(*KeyframeEffectData, @ptrCast(src_ptr)) };
                const obj = createSubclassInstance(ctx, g_keyframe_effect_class_id, new_target);
                if (jsIsException(obj)) return jsException();
                // QuickJS opaque object freed in qjs_keyframe_effect_finalizer.
    let data = unsafe { alloc.create(KeyframeEffectData) } catch {
                    JS_FreeValue(ctx, obj);
                    return jsException();
                };
                data.* = KeyframeEffectData{
                    target: JS_DupValue(ctx, src.target),
                    animation: jsNull(),
                    keyframes: normalizeKeyframes(ctx, src.keyframes, alloc),
                    pseudo_element: if (ps := src.pseudo_element) dupeStr(alloc, ps) else null,
                    composite: dupeStr(alloc, src.composite) ?? g_empty_u8[0..0],
                    iteration_composite: dupeStr(alloc, src.iteration_composite) ?? g_empty_u8[0..0],
                    delay: src.delay,
                    end_delay: src.end_delay,
                    fill: dupeStr(alloc, src.fill) ?? g_empty_u8[0..0],
                    iteration_start: src.iteration_start,
                    iterations: src.iterations,
                    duration_is_auto: src.duration_is_auto,
                    duration: src.duration,
                    direction: dupeStr(alloc, src.direction) ?? g_empty_u8[0..0],
                    easing: dupeStr(alloc, src.easing) ?? g_empty_u8[0..0],
                };
                * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
                return obj;
            }
        }
    }

    let target_val = jsNull();
    if (argc >= 1) {
        const raw_t = unsafe { argv[0] };
        if (!jsIsUndefined(raw_t) && !jsIsNull(raw_t)) {
            if (raw_t.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to construct 'KeyframeEffect': parameter 1 ('target') is not an object.");
            }
            target_val = JS_DupValue(ctx, raw_t);
        }
    }

    const kf_input = if (argc >= 2) unsafe { argv[1] } else jsNull();
    const norm_kfs = normalizeKeyframes(ctx, kf_input, alloc);
    if (jsIsException(norm_kfs)) {
        JS_FreeValue(ctx, target_val);
        return jsException();
    }

    // Parse options (number or object)
    let delay: f64 = 0.0;
    let end_delay: f64 = 0.0;
    let iteration_start: f64 = 0.0;
    let iterations: f64 = 1.0;
    let duration_is_auto = false;
    let duration: f64 = 0.0;
    let fill_str = dupeStr(alloc, "auto") ?? g_empty_u8[0..0];
    let dir_str = dupeStr(alloc, "normal") ?? g_empty_u8[0..0];
    let easing_str = dupeStr(alloc, "linear") ?? g_empty_u8[0..0];
    let comp_str = dupeStr(alloc, "replace") ?? g_empty_u8[0..0];
    let iter_comp_str = dupeStr(alloc, "replace") ?? g_empty_u8[0..0];
    let pseudo_str: ([]u8)? = null;

    if (argc >= 3) {
        const opts = unsafe { argv[2] };
        if (!jsIsUndefined(opts) && !jsIsNull(opts)) {
            if (opts.tag == JS_TAG_INT || opts.tag == JS_TAG_FLOAT64) {
                let d: f64 = 0.0;
                if (JS_ToFloat64(ctx, &d, opts) < 0 || std.math.isNan(d) || d < 0.0) {
                    freeSlice(alloc, fill_str);
                    freeSlice(alloc, dir_str);
                    freeSlice(alloc, easing_str);
                    freeSlice(alloc, comp_str);
                    freeSlice(alloc, iter_comp_str);
                    JS_FreeValue(ctx, target_val);
                    JS_FreeValue(ctx, norm_kfs);
                    return webidlThrowTypeError(ctx, "duration must be non-negative or 'auto'.");
                }
                duration = d;
            } else if (opts.tag == JS_TAG_OBJECT) {
                let ok = true;
                let has_d = false;
                let d_val: f64 = 0.0;

                // delay
                readPropNullableDouble(ctx, opts, "delay", &has_d, &d_val, &ok);
                if (!ok) {
                    freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                    JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                    return jsException();
                }
                if (has_d) delay = d_val;

                // endDelay
                readPropNullableDouble(ctx, opts, "endDelay", &has_d, &d_val, &ok);
                if (!ok) {
                    freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                    JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                    return jsException();
                }
                if (has_d) end_delay = d_val;

                // iterationStart
                readPropNullableDouble(ctx, opts, "iterationStart", &has_d, &d_val, &ok);
                if (!ok || (has_d && (std.math.isNan(d_val) || d_val < 0.0))) {
                    freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                    JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                    if (!ok) return jsException();
                    return webidlThrowTypeError(ctx, "iterationStart must be a non-negative number.");
                }
                if (has_d) iteration_start = d_val;

                // iterations
                const it_val = unsafe { JS_GetPropertyStr(ctx, opts, "iterations") };
                if (jsIsException(it_val)) {
                    freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                    JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                    return jsException();
                }
                if (!jsIsUndefined(it_val)) {
                    let it_f: f64 = 0.0;
                    if (JS_ToFloat64(ctx, &it_f, it_val) < 0 || std.math.isNan(it_f) || it_f < 0.0) {
                        JS_FreeValue(ctx, it_val);
                        freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                        JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                        return webidlThrowTypeError(ctx, "iterations must be a non-negative number.");
                    }
                    iterations = it_f;
                }
                JS_FreeValue(ctx, it_val);

                // duration
                const dur_val = unsafe { JS_GetPropertyStr(ctx, opts, "duration") };
                if (jsIsException(dur_val)) {
                    freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                    JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                    return jsException();
                }
                if (!jsIsUndefined(dur_val)) {
                    if (dur_val.tag == JS_TAG_STRING) {
                        const ds = dupeJsValueToString(ctx, dur_val, alloc, &ok);
                        if (std.mem.eql(u8, ds, "auto")) {
                            duration_is_auto = true;
                            duration = 0.0;
                            freeSlice(alloc, ds);
                        } else {
                            freeSlice(alloc, ds);
                            JS_FreeValue(ctx, dur_val);
                            freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                            JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                            return webidlThrowTypeError(ctx, "duration must be non-negative or 'auto'.");
                        }
                    } else {
                        let dur_f: f64 = 0.0;
                        if (JS_ToFloat64(ctx, &dur_f, dur_val) < 0 || std.math.isNan(dur_f) || dur_f < 0.0) {
                            JS_FreeValue(ctx, dur_val);
                            freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                            JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                            return webidlThrowTypeError(ctx, "duration must be non-negative or 'auto'.");
                        }
                        duration = dur_f;
                    }
                }
                JS_FreeValue(ctx, dur_val);

                // fill
                const fv = unsafe { JS_GetPropertyStr(ctx, opts, "fill") };
                if (!jsIsException(fv) && !jsIsUndefined(fv)) {
                    const fs = dupeJsValueToString(ctx, fv, alloc, &ok);
                    JS_FreeValue(ctx, fv);
                    if (!ok || !isValidFillMode(fs)) {
                        freeSlice(alloc, fs);
                        freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                        JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                        return webidlThrowTypeError(ctx, "Invalid FillMode.");
                    }
                    freeSlice(alloc, fill_str);
                    fill_str = fs;
                } else {
                    if (jsIsException(fv)) clearPendingException(ctx) else JS_FreeValue(ctx, fv);
                }

                // direction
                const dv = unsafe { JS_GetPropertyStr(ctx, opts, "direction") };
                if (!jsIsException(dv) && !jsIsUndefined(dv)) {
                    const ds = dupeJsValueToString(ctx, dv, alloc, &ok);
                    JS_FreeValue(ctx, dv);
                    if (!ok || !isValidDirection(ds)) {
                        freeSlice(alloc, ds);
                        freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                        JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                        return webidlThrowTypeError(ctx, "Invalid PlaybackDirection.");
                    }
                    freeSlice(alloc, dir_str);
                    dir_str = ds;
                } else {
                    if (jsIsException(dv)) clearPendingException(ctx) else JS_FreeValue(ctx, dv);
                }

                // easing
                const ev = unsafe { JS_GetPropertyStr(ctx, opts, "easing") };
                if (!jsIsException(ev) && !jsIsUndefined(ev)) {
                    const es_opt = validateAndNormalizeEasing(ctx, ev, alloc);
                    JS_FreeValue(ctx, ev);
                    if (es_opt == null) {
                        freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                        JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                        return jsException();
                    }
                    freeSlice(alloc, easing_str);
                    easing_str = es_opt.?;
                } else {
                    if (jsIsException(ev)) clearPendingException(ctx) else JS_FreeValue(ctx, ev);
                }

                // composite
                const cv = unsafe { JS_GetPropertyStr(ctx, opts, "composite") };
                if (!jsIsException(cv) && !jsIsUndefined(cv)) {
                    const cs = dupeJsValueToString(ctx, cv, alloc, &ok);
                    JS_FreeValue(ctx, cv);
                    if (!ok || !isValidComposite(cs)) {
                        freeSlice(alloc, cs);
                        freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                        JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                        return webidlThrowTypeError(ctx, "Invalid CompositeOperation.");
                    }
                    freeSlice(alloc, comp_str);
                    comp_str = cs;
                } else {
                    if (jsIsException(cv)) clearPendingException(ctx) else JS_FreeValue(ctx, cv);
                }

                // iterationComposite
                const icv = unsafe { JS_GetPropertyStr(ctx, opts, "iterationComposite") };
                if (!jsIsException(icv) && !jsIsUndefined(icv)) {
                    const ics = dupeJsValueToString(ctx, icv, alloc, &ok);
                    JS_FreeValue(ctx, icv);
                    if (!ok || !isValidIterationComposite(ics)) {
                        freeSlice(alloc, ics);
                        freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                        JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                        return webidlThrowTypeError(ctx, "Invalid IterationCompositeOperation.");
                    }
                    freeSlice(alloc, iter_comp_str);
                    iter_comp_str = ics;
                } else {
                    if (jsIsException(icv)) clearPendingException(ctx) else JS_FreeValue(ctx, icv);
                }

                // pseudoElement
                const pv = unsafe { JS_GetPropertyStr(ctx, opts, "pseudoElement") };
                if (!jsIsException(pv) && !jsIsUndefined(pv) && !jsIsNull(pv)) {
                    const ps = dupeJsValueToString(ctx, pv, alloc, &ok);
                    JS_FreeValue(ctx, pv);
                    if (!ok) {
                        freeSlice(alloc, ps);
                        freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
                        JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
                        return jsException();
                    }
                    pseudo_str = ps;
                } else {
                    if (jsIsException(pv)) clearPendingException(ctx) else JS_FreeValue(ctx, pv);
                }
            }
        }
    }

    const obj = createSubclassInstance(ctx, g_keyframe_effect_class_id, new_target);
    if (jsIsException(obj)) {
        freeOptSlice(alloc, pseudo_str);
        freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
        JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
        return jsException();
    }

    // QuickJS opaque object freed in qjs_keyframe_effect_finalizer.
    let data = unsafe { alloc.create(KeyframeEffectData) } catch {
        freeOptSlice(alloc, pseudo_str);
        freeSlice(alloc, fill_str); freeSlice(alloc, dir_str); freeSlice(alloc, easing_str); freeSlice(alloc, comp_str); freeSlice(alloc, iter_comp_str);
        JS_FreeValue(ctx, target_val); JS_FreeValue(ctx, norm_kfs);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = KeyframeEffectData{
        target: target_val,
        animation: jsNull(),
        keyframes: norm_kfs,
        pseudo_element: pseudo_str,
        composite: comp_str,
        iteration_composite: iter_comp_str,
        delay: delay,
        end_delay: end_delay,
        fill: fill_str,
        iteration_start: iteration_start,
        iterations: iterations,
        duration_is_auto: duration_is_auto,
        duration: duration,
        direction: dir_str,
        easing: easing_str,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_keyframe_effect_get_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyframe_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.target);
}

@c fn qjs_keyframe_effect_set_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_keyframe_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    let next_target = jsNull();
    if (!jsIsUndefined(val) && !jsIsNull(val)) {
        if (val.tag != JS_TAG_OBJECT) {
            return webidlThrowTypeError(ctx, "Failed to set 'target' on 'KeyframeEffect': value is not an Element or null.");
        }
        next_target = JS_DupValue(ctx, val);
    }
    JS_FreeValue(ctx, d.target);
    d.target = next_target;
    bumpDomEpoch(ctx);
    return jsUndefined();
}

@c fn qjs_keyframe_effect_get_pseudoelement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyframe_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    if (ps := d.pseudo_element) {
        return newJsStr(ctx, ps);
    }
    return jsNull();
}

@c fn qjs_keyframe_effect_set_pseudoelement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_keyframe_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const alloc = std.heap.c_allocator;
    if (jsIsUndefined(val) || jsIsNull(val)) {
        freeOptSlice(alloc, d.pseudo_element);
        d.pseudo_element = null;
        return jsUndefined();
    }
    let ok = true;
    const s = dupeJsValueToString(ctx, val, alloc, &ok);
    if (!ok) return jsException();
    freeOptSlice(alloc, d.pseudo_element);
    d.pseudo_element = s;
    bumpDomEpoch(ctx);
    return jsUndefined();
}

@c fn qjs_keyframe_effect_get_composite(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyframe_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.composite);
}

@c fn qjs_keyframe_effect_set_composite(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_keyframe_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;
    const s = dupeJsValueToString(ctx, unsafe { argv[0] }, alloc, &ok);
    if (!ok) return jsException();
    if (!isValidComposite(s)) {
        freeSlice(alloc, s);
        return webidlThrowTypeError(ctx, "Invalid CompositeOperation.");
    }
    freeSlice(alloc, d.composite);
    d.composite = s;
    return jsUndefined();
}

@c fn qjs_keyframe_effect_get_iteration_composite(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyframe_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.iteration_composite);
}

@c fn qjs_keyframe_effect_set_iteration_composite(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_keyframe_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;
    const s = dupeJsValueToString(ctx, unsafe { argv[0] }, alloc, &ok);
    if (!ok) return jsException();
    if (!isValidIterationComposite(s)) {
        freeSlice(alloc, s);
        return webidlThrowTypeError(ctx, "Invalid IterationCompositeOperation.");
    }
    freeSlice(alloc, d.iteration_composite);
    d.iteration_composite = s;
    return jsUndefined();
}

@c fn qjs_keyframe_effect_get_keyframes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyframe_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    const out = JS_NewArray(ctx);
    if (jsIsException(out)) return out;
    if (!JS_IsArray(d.keyframes)) return out;
    const len_val = unsafe { JS_GetPropertyStr(ctx, d.keyframes, "length") };
    let len_f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &len_f, len_val);
    JS_FreeValue(ctx, len_val);
    const len: u32 = if (len_f > 0.0) @as(u32, @intFromFloat(len_f)) else 0;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, d.keyframes, i);
        const copy = cloneShallowObject(ctx, item);
        JS_FreeValue(ctx, item);
        * = JS_SetPropertyUint32(ctx, out, i, copy);
    }
    return out;
}

@c fn qjs_keyframe_effect_set_keyframes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_keyframe_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    const kf_in = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const norm = normalizeKeyframes(ctx, kf_in, std.heap.c_allocator);
    if (jsIsException(norm)) return jsException();
    JS_FreeValue(ctx, d.keyframes);
    d.keyframes = norm;
    bumpDomEpoch(ctx);
    return jsUndefined();
}

fn fillTimingObject(ctx: *JSContext, obj: JSValue, d: *KeyframeEffectData) {
    * = unsafe { JS_SetPropertyStr(ctx, obj, "delay", jsFloat(d.delay)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "endDelay", jsFloat(d.end_delay)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "fill", newJsStr(ctx, d.fill)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "iterationStart", jsFloat(d.iteration_start)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "iterations", jsFloat(d.iterations)) };
    if (d.duration_is_auto) {
        * = unsafe { JS_SetPropertyStr(ctx, obj, "duration", newJsStr(ctx, "auto")) };
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, obj, "duration", jsFloat(d.duration)) };
    }
    * = unsafe { JS_SetPropertyStr(ctx, obj, "direction", newJsStr(ctx, d.direction)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "easing", newJsStr(ctx, d.easing)) };
}

@c fn qjs_anim_effect_get_timing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_anim_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    const out = JS_NewObject(ctx);
    if (jsIsException(out)) return out;
    fillTimingObject(ctx, out, d);
    return out;
}

@c fn qjs_anim_effect_update_timing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_anim_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsUndefined();
    const timing = unsafe { argv[0] };
    if (jsIsUndefined(timing) || jsIsNull(timing)) return jsUndefined();
    if (timing.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'updateTiming' on 'AnimationEffect': parameter 1 ('timing') is not an object.");
    }

    const alloc = std.heap.c_allocator;
    let ok = true;
    let has_v = false;
    let v: f64 = 0.0;

    readPropNullableDouble(ctx, timing, "delay", &has_v, &v, &ok);
    if (!ok) return jsException();
    if (has_v) d.delay = v;

    readPropNullableDouble(ctx, timing, "endDelay", &has_v, &v, &ok);
    if (!ok) return jsException();
    if (has_v) d.end_delay = v;

    readPropNullableDouble(ctx, timing, "iterationStart", &has_v, &v, &ok);
    if (!ok) return jsException();
    if (has_v) {
        if (v < 0.0) return webidlThrowTypeError(ctx, "iterationStart must be a non-negative number.");
        d.iteration_start = v;
    }

    const it_val = unsafe { JS_GetPropertyStr(ctx, timing, "iterations") };
    if (jsIsException(it_val)) return jsException();
    if (!jsIsUndefined(it_val)) {
        let it_f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &it_f, it_val) < 0 || std.math.isNan(it_f) || it_f < 0.0) {
            JS_FreeValue(ctx, it_val);
            return webidlThrowTypeError(ctx, "iterations must be a non-negative number.");
        }
        d.iterations = it_f;
    }
    JS_FreeValue(ctx, it_val);

    const dur_val = unsafe { JS_GetPropertyStr(ctx, timing, "duration") };
    if (jsIsException(dur_val)) return jsException();
    if (!jsIsUndefined(dur_val)) {
        if (dur_val.tag == JS_TAG_STRING) {
            const ds = dupeJsValueToString(ctx, dur_val, alloc, &ok);
            JS_FreeValue(ctx, dur_val);
            if (!ok) {
                freeSlice(alloc, ds);
                return jsException();
            }
            if (std.mem.eql(u8, ds, "auto")) {
                d.duration_is_auto = true;
                d.duration = 0.0;
                freeSlice(alloc, ds);
            } else {
                freeSlice(alloc, ds);
                return webidlThrowTypeError(ctx, "duration must be non-negative or 'auto'.");
            }
        } else {
            let dur_f: f64 = 0.0;
            if (JS_ToFloat64(ctx, &dur_f, dur_val) < 0 || std.math.isNan(dur_f) || dur_f < 0.0) {
                JS_FreeValue(ctx, dur_val);
                return webidlThrowTypeError(ctx, "duration must be non-negative or 'auto'.");
            }
            JS_FreeValue(ctx, dur_val);
            d.duration_is_auto = false;
            d.duration = dur_f;
        }
    } else {
        JS_FreeValue(ctx, dur_val);
    }

    const fv = unsafe { JS_GetPropertyStr(ctx, timing, "fill") };
    if (!jsIsException(fv) && !jsIsUndefined(fv)) {
        const fs = dupeJsValueToString(ctx, fv, alloc, &ok);
        JS_FreeValue(ctx, fv);
        if (!ok || !isValidFillMode(fs)) {
            freeSlice(alloc, fs);
            return webidlThrowTypeError(ctx, "Invalid FillMode.");
        }
        freeSlice(alloc, d.fill);
        d.fill = fs;
    } else {
        if (jsIsException(fv)) clearPendingException(ctx) else JS_FreeValue(ctx, fv);
    }

    const dv = unsafe { JS_GetPropertyStr(ctx, timing, "direction") };
    if (!jsIsException(dv) && !jsIsUndefined(dv)) {
        const ds = dupeJsValueToString(ctx, dv, alloc, &ok);
        JS_FreeValue(ctx, dv);
        if (!ok || !isValidDirection(ds)) {
            freeSlice(alloc, ds);
            return webidlThrowTypeError(ctx, "Invalid PlaybackDirection.");
        }
        freeSlice(alloc, d.direction);
        d.direction = ds;
    } else {
        if (jsIsException(dv)) clearPendingException(ctx) else JS_FreeValue(ctx, dv);
    }

    const ev = unsafe { JS_GetPropertyStr(ctx, timing, "easing") };
    if (!jsIsException(ev) && !jsIsUndefined(ev)) {
        const es_opt = validateAndNormalizeEasing(ctx, ev, alloc);
        JS_FreeValue(ctx, ev);
        if (es_opt == null) return jsException();
        freeSlice(alloc, d.easing);
        d.easing = es_opt.?;
    } else {
        if (jsIsException(ev)) clearPendingException(ctx) else JS_FreeValue(ctx, ev);
    }

    bumpDomEpoch(ctx);
    return jsUndefined();
}

fn computeEffectActiveDuration(d: *KeyframeEffectData): f64 {
    const iter_dur: f64 = if (d.duration_is_auto) 0.0 else d.duration;
    if (d.iterations == 0.0) return 0.0;
    if (std.math.isInf(d.iterations)) {
        return if (iter_dur > 0.0) std.math.inf(f64) else 0.0;
    }
    return iter_dur * d.iterations;
}

fn computeEffectEndTime(d: *KeyframeEffectData): f64 {
    const active = computeEffectActiveDuration(d);
    const total = d.delay + active + d.end_delay;
    return if (total > 0.0) total else 0.0;
}

fn isDirectedReverse(dir: []const u8, cur_iter: f64): bool {
    if (std.mem.eql(u8, dir, "reverse")) return true;
    const it_int = @as(i64, @intFromFloat(@floor(cur_iter)));
    const is_odd = @mod(it_int, 2) == 1;
    if (std.mem.eql(u8, dir, "alternate")) return is_odd;
    if (std.mem.eql(u8, dir, "alternate-reverse")) return !is_odd;
    return false;
}

@c fn qjs_anim_effect_get_computed_timing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_anim_effect_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyframeEffectData, @ptrCast(ptr.?)) };

    const out = JS_NewObject(ctx);
    if (jsIsException(out)) return out;
    fillTimingObject(ctx, out, d);

    const iter_dur: f64 = if (d.duration_is_auto) 0.0 else d.duration;
    const active_dur = computeEffectActiveDuration(d);
    const end_time = computeEffectEndTime(d);
    * = unsafe { JS_SetPropertyStr(ctx, out, "endTime", jsFloat(end_time)) };
    * = unsafe { JS_SetPropertyStr(ctx, out, "activeDuration", jsFloat(active_dur)) };

    // Read localTime from associated animation.currentTime
    let has_local_time = false;
    let local_time: f64 = 0.0;
    if (!jsIsNull(d.animation) && !jsIsUndefined(d.animation)) {
        const ct = unsafe { JS_GetPropertyStr(ctx, d.animation, "currentTime") };
        if (jsIsException(ct)) {
            clearPendingException(ctx);
        } else {
            if (!jsIsNull(ct) && !jsIsUndefined(ct)) {
                let ltf: f64 = 0.0;
                if (JS_ToFloat64(ctx, &ltf, ct) >= 0 && !std.math.isNan(ltf)) {
                    has_local_time = true;
                    local_time = ltf;
                }
            }
            JS_FreeValue(ctx, ct);
        }
    }

    if (has_local_time) {
        * = unsafe { JS_SetPropertyStr(ctx, out, "localTime", jsFloat(local_time)) };
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, out, "localTime", jsNull()) };
    }

    let has_progress = false;
    let progress: f64 = 0.0;
    let has_cur_iter = false;
    let cur_iter: f64 = 0.0;

    if (has_local_time) {
        const eff_fill: []const u8 = if (std.mem.eql(u8, d.fill, "auto")) "none" else d.fill;
        const active_time = local_time - d.delay;
        if (active_time < 0.0) {
            // Before phase
            if (std.mem.eql(u8, eff_fill, "backwards") || std.mem.eql(u8, eff_fill, "both")) {
                const overall = d.iteration_start;
                cur_iter = @floor(overall);
                has_cur_iter = true;
                const simple = overall - cur_iter;
                const rev = isDirectedReverse(d.direction, cur_iter);
                const directed = if (rev) 1.0 - simple else simple;
                progress = evaluateEasing(d.easing, directed);
                has_progress = true;
            }
        } else if (if (active_dur > 0.0) active_time >= active_dur else active_time >= 0.0) {
            // After phase
            if (std.mem.eql(u8, eff_fill, "forwards") || std.mem.eql(u8, eff_fill, "both")) {
                const overall = d.iteration_start + d.iterations;
                const rounded = @round(overall);
                const at_boundary = overall > 0.0 && @abs(overall - rounded) < 1.0e-12;
                cur_iter = if (at_boundary) rounded - 1.0 else @floor(overall);
                if (cur_iter < 0.0) cur_iter = 0.0;
                has_cur_iter = true;
                let simple: f64 = if (at_boundary) 1.0 else (overall - @floor(overall));
                if (d.iterations == 0.0) simple = 0.0;
                const rev = isDirectedReverse(d.direction, cur_iter);
                const directed = if (rev) 1.0 - simple else simple;
                progress = evaluateEasing(d.easing, directed);
                has_progress = true;
            }
        } else {
            // Active phase
            const overall = if (iter_dur > 0.0) (active_time / iter_dur) + d.iteration_start else d.iteration_start;
            cur_iter = @floor(overall);
            has_cur_iter = true;
            const simple = overall - cur_iter;
            const rev = isDirectedReverse(d.direction, cur_iter);
            const directed = if (rev) 1.0 - simple else simple;
            progress = evaluateEasing(d.easing, directed);
            has_progress = true;
        }
    }

    if (has_cur_iter) {
        * = unsafe { JS_SetPropertyStr(ctx, out, "currentIteration", jsFloat(cur_iter)) };
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, out, "currentIteration", jsNull()) };
    }
    if (has_progress) {
        * = unsafe { JS_SetPropertyStr(ctx, out, "progress", jsFloat(progress)) };
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, out, "progress", jsNull()) };
    }
    return out;
}

// ---------------------------------------------------------------------------
// 3. Animation (inherits EventTarget)
// ---------------------------------------------------------------------------

struct AnimationData {
    id: []u8,
    effect: JSValue,
    timeline: JSValue,
    has_start_time: bool,
    start_time: f64,
    has_hold_time: bool,
    hold_time: f64,
    playback_rate: f64,
    play_state: []u8,
    replace_state: []u8,
    pending: bool,
    ready_promise: JSValue,
    ready_resolve: JSValue,
    ready_reject: JSValue,
    finished_promise: JSValue,
    finished_resolve: JSValue,
    finished_reject: JSValue,
    onfinish: JSValue,
    oncancel: JSValue,
    onremove: JSValue,
    timer_gen: u64,
}

@c fn qjs_animation_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_animation_class_id)) {
        const data = unsafe { @as(*AnimationData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.effect);
        JS_FreeValueRT(rt, data.timeline);
        JS_FreeValueRT(rt, data.ready_promise);
        JS_FreeValueRT(rt, data.ready_resolve);
        JS_FreeValueRT(rt, data.ready_reject);
        JS_FreeValueRT(rt, data.finished_promise);
        JS_FreeValueRT(rt, data.finished_resolve);
        JS_FreeValueRT(rt, data.finished_reject);
        JS_FreeValueRT(rt, data.onfinish);
        JS_FreeValueRT(rt, data.oncancel);
        JS_FreeValueRT(rt, data.onremove);
        const alloc = std.heap.c_allocator;
        freeSlice(alloc, data.id);
        freeSlice(alloc, data.play_state);
        freeSlice(alloc, data.replace_state);
        // QuickJS opaque object freed in GC finalizer.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_animation_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_animation_class_id)) {
        const data = unsafe { @as(*AnimationData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.effect, mark_func);
        JS_MarkValue(rt, data.timeline, mark_func);
        JS_MarkValue(rt, data.ready_promise, mark_func);
        JS_MarkValue(rt, data.ready_resolve, mark_func);
        JS_MarkValue(rt, data.ready_reject, mark_func);
        JS_MarkValue(rt, data.finished_promise, mark_func);
        JS_MarkValue(rt, data.finished_resolve, mark_func);
        JS_MarkValue(rt, data.finished_reject, mark_func);
        JS_MarkValue(rt, data.onfinish, mark_func);
        JS_MarkValue(rt, data.oncancel, mark_func);
        JS_MarkValue(rt, data.onremove, mark_func);
    }
}

fn setAnimationPlayState(d: *AnimationData, state: []const u8) {
    const alloc = std.heap.c_allocator;
    const next = dupeStr(alloc, state) ?? g_empty_u8[0..0];
    freeSlice(alloc, d.play_state);
    d.play_state = next;
}

fn setAnimationReplaceState(d: *AnimationData, state: []const u8) {
    const alloc = std.heap.c_allocator;
    const next = dupeStr(alloc, state) ?? g_empty_u8[0..0];
    freeSlice(alloc, d.replace_state);
    d.replace_state = next;
}

fn getTimelineCurrentTime(ctx: *JSContext, timeline: JSValue, out: *f64): bool {
    if (jsIsNull(timeline) || jsIsUndefined(timeline)) return false;
    const ct = unsafe { JS_GetPropertyStr(ctx, timeline, "currentTime") };
    if (jsIsException(ct)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, ct);
    if (jsIsNull(ct) || jsIsUndefined(ct)) return false;
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, ct) < 0 || std.math.isNan(d)) return false;
    out.* = d;
    return true;
}

fn getAnimationEffectEndTime(d: *AnimationData): f64 {
    if (jsIsNull(d.effect) || jsIsUndefined(d.effect)) return 0.0;
    if (eff_ptr := JS_GetOpaque(d.effect, g_keyframe_effect_class_id)) {
        const eff = unsafe { @as(*KeyframeEffectData, @ptrCast(eff_ptr)) };
        return computeEffectEndTime(eff);
    }
    return 0.0;
}

fn attachEffectToAnimation(ctx: *JSContext, anim_obj: JSValue, d: *AnimationData, new_effect: JSValue) {
    if (!jsIsNull(d.effect) && !jsIsUndefined(d.effect)) {
        if (old_ptr := JS_GetOpaque(d.effect, g_keyframe_effect_class_id)) {
            const old_eff = unsafe { @as(*KeyframeEffectData, @ptrCast(old_ptr)) };
            JS_FreeValue(ctx, old_eff.animation);
            old_eff.animation = jsNull();
        }
        JS_FreeValue(ctx, d.effect);
        d.effect = jsNull();
    }
    if (!jsIsNull(new_effect) && !jsIsUndefined(new_effect)) {
        if (new_ptr := JS_GetOpaque(new_effect, g_keyframe_effect_class_id)) {
            const new_eff = unsafe { @as(*KeyframeEffectData, @ptrCast(new_ptr)) };
            JS_FreeValue(ctx, new_eff.animation);
            new_eff.animation = JS_DupValue(ctx, anim_obj);
        }
        d.effect = JS_DupValue(ctx, new_effect);
    }
}

fn dispatchAnimationPlaybackEvent(
    ctx: *JSContext,
    anim_obj: JSValue,
    handler: JSValue,
    evt_type: []const u8,
    has_ct: bool,
    ct: f64,
    has_tt: bool,
    tt: f64,
) {
    const type_val = newJsStr(ctx, evt_type);
    const init_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "currentTime", if (has_ct) jsFloat(ct) else jsNull()) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "timelineTime", if (has_tt) jsFloat(tt) else jsNull()) };

    const global = JS_GetGlobalObject(ctx);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "AnimationPlaybackEvent") };
    let args: [2]JSValue = [type_val, init_obj];
    let ev = jsUndefined();
    if (JS_IsFunction(ctx, ctor)) {
        ev = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
    }
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, global);
    JS_FreeValue(ctx, type_val);
    JS_FreeValue(ctx, init_obj);

    if (jsIsException(ev)) {
        clearPendingException(ctx);
        return;
    }
    if (jsIsUndefined(ev)) return;
    defer JS_FreeValue(ctx, ev);

    // Dispatch via EventTarget.dispatchEvent (which also invokes onfinish/oncancel/onremove);
    // only invoke handler directly as a fallback if dispatchEvent is unavailable.
    const disp = unsafe { JS_GetPropertyStr(ctx, anim_obj, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (JS_IsFunction(ctx, disp)) {
        let d_args: [1]JSValue = [ev];
        const d_res = unsafe { JS_Call(ctx, disp, anim_obj, 1, @ptrCast(&d_args[0])) };
        if (jsIsException(d_res)) clearPendingException(ctx) else JS_FreeValue(ctx, d_res);
    } else if (JS_IsFunction(ctx, handler)) {
        let h_args: [1]JSValue = [ev];
        const h_res = unsafe { JS_Call(ctx, handler, anim_obj, 1, @ptrCast(&h_args[0])) };
        if (jsIsException(h_res)) clearPendingException(ctx) else JS_FreeValue(ctx, h_res);
    }
}

fn finishAnimationInternal(ctx: *JSContext, anim_obj: JSValue, d: *AnimationData) {
    d.timer_gen +%= 1;
    const end_time = getAnimationEffectEndTime(d);
    const target_time: f64 = if (d.playback_rate < 0.0) 0.0 else if (std.math.isFinite(end_time)) end_time else 0.0;
    setAnimationPlayState(d, "finished");
    d.pending = false;
    d.has_hold_time = true;
    d.hold_time = target_time;
    d.has_start_time = false;
    d.start_time = 0.0;
    bumpDomEpoch(ctx);

    if (JS_IsFunction(ctx, d.finished_resolve)) {
        const res_fn = d.finished_resolve;
        d.finished_resolve = jsUndefined();
        JS_FreeValue(ctx, d.finished_reject);
        d.finished_reject = jsUndefined();
        callResolveOrReject(ctx, res_fn, anim_obj);
        JS_FreeValue(ctx, res_fn);
    }

    let tt: f64 = 0.0;
    const has_tt = getTimelineCurrentTime(ctx, d.timeline, &tt);
    dispatchAnimationPlaybackEvent(ctx, anim_obj, d.onfinish, "finish", true, d.hold_time, has_tt, tt);
}

@c fn qjs_animation_auto_finish_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const anim_obj = unsafe { func_data[0] };
    const gen_val = unsafe { func_data[1] };
    let expected_gen_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &expected_gen_f, gen_val) < 0) return jsUndefined();
    const ptr = JS_GetOpaque(anim_obj, g_animation_class_id) orelse return jsUndefined();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr)) };
    if (@as(u64, @intFromFloat(expected_gen_f)) != d.timer_gen) return jsUndefined();
    if (!std.mem.eql(u8, d.play_state, "running")) return jsUndefined();
    scheduleAnimationFinishTimer(ctx, anim_obj, d);
    return jsUndefined();
}

fn scheduleAnimationFinishTimer(ctx: *JSContext, anim_obj: JSValue, d: *AnimationData) {
    d.timer_gen +%= 1;
    if (!std.mem.eql(u8, d.play_state, "running") || !d.has_start_time || d.playback_rate == 0.0) return;

    let tl_time: f64 = 0.0;
    if (!getTimelineCurrentTime(ctx, d.timeline, &tl_time)) return;
    const elapsed = (tl_time - d.start_time) * d.playback_rate;
    const end_time = getAnimationEffectEndTime(d);

    let remaining_ms: f64 = 0.0;
    if (d.playback_rate > 0.0) {
        if (!std.math.isFinite(end_time)) return;
        remaining_ms = (end_time - elapsed) / d.playback_rate;
    } else {
        remaining_ms = (0.0 - elapsed) / d.playback_rate;
    }

    if (remaining_ms <= 0.0) {
        finishAnimationInternal(ctx, anim_obj, d);
        return;
    }

    let delay_ms = @ceil(remaining_ms);
    if (delay_ms < 1.0) delay_ms = 1.0;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st_fn = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
    defer JS_FreeValue(ctx, st_fn);
    if (!JS_IsFunction(ctx, st_fn)) return;

    let fdata: [2]JSValue = [anim_obj, jsFloat(@as(f64, @floatFromInt(d.timer_gen)))];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_animation_auto_finish_cb, "animFinish", 0, 0, 2, @ptrCast(&fdata[0])) };
    defer JS_FreeValue(ctx, cb);
    let st_args: [2]JSValue = [cb, jsFloat(delay_ms)];
    const tid = unsafe { JS_Call(ctx, st_fn, global, 2, @ptrCast(&st_args[0])) };
    if (jsIsException(tid)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, tid);
    }
}

@c fn qjs_animation_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Animation': Please use the 'new' operator.");
    }

    const obj = createSubclassInstance(ctx, g_animation_class_id, new_target);
    if (jsIsException(obj)) return jsException();

    let resolving_ready: [2]JSValue = [jsUndefined(), jsUndefined()];
    const ready_p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&resolving_ready[0])) };
    if (jsIsException(ready_p)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    callResolveOrReject(ctx, resolving_ready[0], obj);

    let resolving_fin: [2]JSValue = [jsUndefined(), jsUndefined()];
    const fin_p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&resolving_fin[0])) };
    if (jsIsException(fin_p)) {
        JS_FreeValue(ctx, ready_p);
        JS_FreeValue(ctx, resolving_ready[0]);
        JS_FreeValue(ctx, resolving_ready[1]);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    let tl = jsNull();
    if (argc >= 2) {
        const tl_arg = unsafe { argv[1] };
        if (jsIsUndefined(tl_arg)) {
            tl = createDefaultDocumentTimeline(ctx);
        } else if (!jsIsNull(tl_arg)) {
            tl = JS_DupValue(ctx, tl_arg);
        }
    } else {
        tl = createDefaultDocumentTimeline(ctx);
    }

    const alloc = std.heap.c_allocator;
    // QuickJS opaque object freed in qjs_animation_finalizer.
    let data = unsafe { alloc.create(AnimationData) } catch {
        JS_FreeValue(ctx, tl);
        JS_FreeValue(ctx, ready_p);
        JS_FreeValue(ctx, resolving_ready[0]);
        JS_FreeValue(ctx, resolving_ready[1]);
        JS_FreeValue(ctx, fin_p);
        JS_FreeValue(ctx, resolving_fin[0]);
        JS_FreeValue(ctx, resolving_fin[1]);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = AnimationData{
        id: "",
        effect: jsNull(),
        timeline: tl,
        has_start_time: false,
        start_time: 0.0,
        has_hold_time: false,
        hold_time: 0.0,
        playback_rate: 1.0,
        play_state: dupeStr(alloc, "idle") ?? g_empty_u8[0..0],
        replace_state: dupeStr(alloc, "active") ?? g_empty_u8[0..0],
        pending: false,
        ready_promise: ready_p,
        ready_resolve: resolving_ready[0],
        ready_reject: resolving_ready[1],
        finished_promise: fin_p,
        finished_resolve: resolving_fin[0],
        finished_reject: resolving_fin[1],
        onfinish: jsNull(),
        oncancel: jsNull(),
        onremove: jsNull(),
        timer_gen: 0,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };

    if (argc >= 1) {
        const eff_arg = unsafe { argv[0] };
        if (!jsIsUndefined(eff_arg) && !jsIsNull(eff_arg)) {
            attachEffectToAnimation(ctx, obj, data, eff_arg);
        }
    }

    return obj;
}

@c fn qjs_animation_get_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.id);
}

@c fn qjs_animation_set_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;
    let ok = true;
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = dupeJsValueToString(ctx, arg0, alloc, &ok);
    if (!ok) return jsException();
    freeSlice(alloc, d.id);
    d.id = s;
    return jsUndefined();
}

@c fn qjs_animation_get_effect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.effect);
}

@c fn qjs_animation_set_effect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (!jsIsUndefined(val) && !jsIsNull(val)) {
        if (val.tag != JS_TAG_OBJECT || JS_GetOpaque(val, g_anim_effect_class_id) == null && JS_GetOpaque(val, g_keyframe_effect_class_id) == null) {
            return webidlThrowTypeError(ctx, "Failed to set 'effect' on 'Animation': value is not an AnimationEffect or null.");
        }
    }
    attachEffectToAnimation(ctx, this_val, d, val);
    scheduleAnimationFinishTimer(ctx, this_val, d);
    bumpDomEpoch(ctx);
    return jsUndefined();
}

@c fn qjs_animation_get_timeline(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.timeline);
}

@c fn qjs_animation_set_timeline(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    JS_FreeValue(ctx, d.timeline);
    d.timeline = if (jsIsUndefined(val) || jsIsNull(val)) jsNull() else JS_DupValue(ctx, val);
    return jsUndefined();
}

@c fn qjs_animation_get_starttime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    if (!d.has_start_time) return jsNull();
    return jsFloat(d.start_time);
}

@c fn qjs_animation_set_starttime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (jsIsUndefined(val) || jsIsNull(val)) {
        d.has_start_time = false;
        d.start_time = 0.0;
        return jsUndefined();
    }
    let st: f64 = 0.0;
    if (!webidlToDouble(ctx, val, &st)) return jsException();
    d.has_start_time = true;
    d.start_time = st;
    d.has_hold_time = false;
    bumpDomEpoch(ctx);
    return jsUndefined();
}

@c fn qjs_animation_get_currenttime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    if (d.has_hold_time) return jsFloat(d.hold_time);
    if (!d.has_start_time) return jsNull();
    let tl_time: f64 = 0.0;
    if (!getTimelineCurrentTime(ctx, d.timeline, &tl_time)) return jsNull();
    const elapsed = (tl_time - d.start_time) * d.playback_rate;
    const end_time = getAnimationEffectEndTime(d);
    if (std.mem.eql(u8, d.play_state, "running") && std.math.isFinite(end_time) && d.playback_rate > 0.0 && elapsed >= end_time) {
        finishAnimationInternal(ctx, this_val, d);
        return jsFloat(d.hold_time);
    }
    return jsFloat(elapsed);
}

@c fn qjs_animation_set_currenttime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (jsIsUndefined(val) || jsIsNull(val)) {
        d.has_hold_time = false;
        d.hold_time = 0.0;
        d.has_start_time = false;
        d.start_time = 0.0;
        bumpDomEpoch(ctx);
        return jsUndefined();
    }
    let t: f64 = 0.0;
    if (!webidlToDouble(ctx, val, &t)) return jsException();
    if (std.mem.eql(u8, d.play_state, "running")) {
        let tl_time: f64 = 0.0;
        if (getTimelineCurrentTime(ctx, d.timeline, &tl_time)) {
            d.has_hold_time = false;
            const rate: f64 = if (d.playback_rate != 0.0) d.playback_rate else 1.0;
            d.has_start_time = true;
            d.start_time = tl_time - t / rate;
        } else {
            d.has_hold_time = true;
            d.hold_time = t;
        }
    } else {
        d.has_hold_time = true;
        d.hold_time = t;
    }
    bumpDomEpoch(ctx);
    scheduleAnimationFinishTimer(ctx, this_val, d);
    return jsUndefined();
}

@c fn qjs_animation_get_playbackrate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return jsFloat(d.playback_rate);
}

fn updatePlaybackRateInternal(ctx: *JSContext, d: *AnimationData, rate: f64): bool {
    if (!std.math.isFinite(rate)) {
        * = webidlThrowTypeError(ctx, "playbackRate must be a finite number.");
        return false;
    }
    if (std.mem.eql(u8, d.play_state, "running") && d.has_start_time) {
        let tl_time: f64 = 0.0;
        if (getTimelineCurrentTime(ctx, d.timeline, &tl_time)) {
            const prev_time = (tl_time - d.start_time) * d.playback_rate;
            d.playback_rate = rate;
            if (rate == 0.0) {
                d.has_hold_time = true;
                d.hold_time = prev_time;
                d.has_start_time = false;
                d.start_time = 0.0;
            } else {
                d.has_hold_time = false;
                d.has_start_time = true;
                d.start_time = tl_time - prev_time / rate;
            }
            return true;
        }
    }
    d.playback_rate = rate;
    return true;
}

@c fn qjs_animation_set_playbackrate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsUndefined();
    let rate: f64 = 1.0;
    if (!webidlToDouble(ctx, unsafe { argv[0] }, &rate)) return jsException();
    if (!updatePlaybackRateInternal(ctx, d, rate)) return jsException();
    scheduleAnimationFinishTimer(ctx, this_val, d);
    return jsUndefined();
}

@c fn qjs_animation_get_playstate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.play_state);
}

@c fn qjs_animation_get_replacestate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.replace_state);
}

@c fn qjs_animation_get_pending(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return jsBool(d.pending);
}

@c fn qjs_animation_get_ready(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.ready_promise);
}

@c fn qjs_animation_get_finished(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.finished_promise);
}

@c fn qjs_animation_get_onfinish(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.onfinish);
}

@c fn qjs_animation_set_onfinish(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    JS_FreeValue(ctx, d.onfinish);
    d.onfinish = if (JS_IsFunction(ctx, v)) JS_DupValue(ctx, v) else jsNull();
    return jsUndefined();
}

@c fn qjs_animation_get_oncancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.oncancel);
}

@c fn qjs_animation_set_oncancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    JS_FreeValue(ctx, d.oncancel);
    d.oncancel = if (JS_IsFunction(ctx, v)) JS_DupValue(ctx, v) else jsNull();
    return jsUndefined();
}

@c fn qjs_animation_get_onremove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.onremove);
}

@c fn qjs_animation_set_onremove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    JS_FreeValue(ctx, d.onremove);
    d.onremove = if (JS_IsFunction(ctx, v)) JS_DupValue(ctx, v) else jsNull();
    return jsUndefined();
}

@c fn qjs_animation_play(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };

    const prev_time: f64 = if (d.has_hold_time) d.hold_time else 0.0;
    setAnimationPlayState(d, "running");
    d.pending = false;
    d.has_hold_time = false;
    d.hold_time = 0.0;

    let tl_time: f64 = 0.0;
    if (getTimelineCurrentTime(ctx, d.timeline, &tl_time)) {
        const rate: f64 = if (d.playback_rate != 0.0) d.playback_rate else 1.0;
        d.has_start_time = true;
        d.start_time = tl_time - prev_time / rate;
    } else {
        d.has_start_time = false;
        d.start_time = 0.0;
    }

    if (JS_IsFunction(ctx, d.ready_resolve)) {
        const res_fn = d.ready_resolve;
        d.ready_resolve = jsUndefined();
        JS_FreeValue(ctx, d.ready_reject);
        d.ready_reject = jsUndefined();
        callResolveOrReject(ctx, res_fn, this_val);
        JS_FreeValue(ctx, res_fn);
    }
    bumpDomEpoch(ctx);
    scheduleAnimationFinishTimer(ctx, this_val, d);
    return jsUndefined();
}

@c fn qjs_animation_pause(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };

    if (std.mem.eql(u8, d.play_state, "running")) {
        let cur: f64 = 0.0;
        if (d.has_start_time) {
            let tl_time: f64 = 0.0;
            if (getTimelineCurrentTime(ctx, d.timeline, &tl_time)) {
                cur = (tl_time - d.start_time) * d.playback_rate;
            }
        }
        d.has_hold_time = true;
        d.hold_time = cur;
        d.has_start_time = false;
        d.start_time = 0.0;
        setAnimationPlayState(d, "paused");
    } else if (std.mem.eql(u8, d.play_state, "idle")) {
        d.has_hold_time = true;
        d.hold_time = 0.0;
        setAnimationPlayState(d, "paused");
    } else {
        setAnimationPlayState(d, "paused");
    }
    d.pending = false;
    d.timer_gen +%= 1;
    bumpDomEpoch(ctx);
    return jsUndefined();
}

@c fn qjs_animation_finish(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    if (d.playback_rate == 0.0) {
        return webidlThrowDOMException(ctx, "Cannot finish an animation with a playbackRate of 0.", "InvalidStateError");
    }
    finishAnimationInternal(ctx, this_val, d);
    return jsUndefined();
}

@c fn qjs_animation_cancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };

    setAnimationPlayState(d, "idle");
    d.pending = false;
    d.timer_gen +%= 1;
    d.has_hold_time = false;
    d.hold_time = 0.0;
    d.has_start_time = false;
    d.start_time = 0.0;
    bumpDomEpoch(ctx);

    if (JS_IsFunction(ctx, d.finished_reject)) {
        const rej_fn = d.finished_reject;
        d.finished_reject = jsUndefined();
        JS_FreeValue(ctx, d.finished_resolve);
        d.finished_resolve = jsUndefined();
        const abort_err = createDOMExceptionValue(ctx, "Animation was cancelled.", "AbortError");
        callResolveOrReject(ctx, rej_fn, abort_err);
        JS_FreeValue(ctx, abort_err);
        JS_FreeValue(ctx, rej_fn);

        // Allocate a fresh pending finished promise
        let new_fin: [2]JSValue = [jsUndefined(), jsUndefined()];
        const new_p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&new_fin[0])) };
        if (!jsIsException(new_p)) {
            JS_FreeValue(ctx, d.finished_promise);
            d.finished_promise = new_p;
            d.finished_resolve = new_fin[0];
            d.finished_reject = new_fin[1];
        } else {
            clearPendingException(ctx);
        }
    }

    let tt: f64 = 0.0;
    const has_tt = getTimelineCurrentTime(ctx, d.timeline, &tt);
    dispatchAnimationPlaybackEvent(ctx, this_val, d.oncancel, "cancel", false, 0.0, has_tt, tt);
    return jsUndefined();
}

@c fn qjs_animation_update_playbackrate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'updatePlaybackRate' on 'Animation': 1 argument required.");
    }
    let rate: f64 = 1.0;
    if (!webidlToDouble(ctx, unsafe { argv[0] }, &rate)) return jsException();
    if (!updatePlaybackRateInternal(ctx, d, rate)) return jsException();
    scheduleAnimationFinishTimer(ctx, this_val, d);
    return jsUndefined();
}

@c fn qjs_animation_reverse(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    if (d.playback_rate == 0.0) return jsUndefined();
    if (!updatePlaybackRateInternal(ctx, d, -d.playback_rate)) return jsException();
    return qjs_animation_play(ctx, this_val, 0, argv);
}

@c fn qjs_animation_persist(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    setAnimationReplaceState(d, "persisted");
    return jsUndefined();
}

fn camelToKebab(src: []const u8, out: []u8): []const u8 {
    if (std.mem.eql(u8, src, "cssFloat")) return "float";
    if (src.len >= 2 && src[0] == '-' && src[1] == '-') return src;
    let wi: usize = 0;
    for (c of src) {
        if (c >= 'A' && c <= 'Z') {
            if (wi + 2 > out.len) break;
            out[wi] = '-';
            wi += 1;
            out[wi] = c + 32;
            wi += 1;
        } else {
            if (wi + 1 > out.len) break;
            out[wi] = c;
            wi += 1;
        }
    }
    return out[0..wi];
}

@c fn qjs_animation_commit_styles(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animation_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationData, @ptrCast(ptr.?)) };
    if (jsIsNull(d.effect) || jsIsUndefined(d.effect)) {
        return webidlThrowDOMException(ctx, "Target element is not rendered.", "InvalidStateError");
    }
    if (eff_ptr := JS_GetOpaque(d.effect, g_keyframe_effect_class_id)) {
        const eff = unsafe { @as(*KeyframeEffectData, @ptrCast(eff_ptr)) };
        if (jsIsNull(eff.target) || jsIsUndefined(eff.target)) {
            return webidlThrowDOMException(ctx, "Target element is not rendered.", "InvalidStateError");
        }
        if (!JS_IsArray(eff.keyframes)) return jsUndefined();
        const len_val = unsafe { JS_GetPropertyStr(ctx, eff.keyframes, "length") };
        if (jsIsException(len_val)) {
            clearPendingException(ctx);
            return jsUndefined();
        }
        let len_f: f64 = 0.0;
        * = JS_ToFloat64(ctx, &len_f, len_val);
        JS_FreeValue(ctx, len_val);
        const len: u32 = if (len_f > 0.0) @as(u32, @intFromFloat(len_f)) else 0;
        if (len == 0) return jsUndefined();

        const frame = JS_GetPropertyUint32(ctx, eff.keyframes, len - 1);
        if (jsIsException(frame)) {
            clearPendingException(ctx);
            return jsUndefined();
        }
        defer JS_FreeValue(ctx, frame);
        if (frame.tag != JS_TAG_OBJECT) return jsUndefined();

        const style_obj = unsafe { JS_GetPropertyStr(ctx, eff.target, "style") };
        if (jsIsException(style_obj)) {
            clearPendingException(ctx);
            return jsUndefined();
        }
        defer JS_FreeValue(ctx, style_obj);
        if (style_obj.tag != JS_TAG_OBJECT) return jsUndefined();

        const set_prop_fn = unsafe { JS_GetPropertyStr(ctx, style_obj, "setProperty") };
        if (jsIsException(set_prop_fn)) {
            clearPendingException(ctx);
            return jsUndefined();
        }
        defer JS_FreeValue(ctx, set_prop_fn);
        if (!JS_IsFunction(ctx, set_prop_fn)) return jsUndefined();

        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
        defer JS_FreeValue(ctx, obj_ctor);
        const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
        defer JS_FreeValue(ctx, keys_fn);
        if (!JS_IsFunction(ctx, keys_fn)) return jsUndefined();

        let keys_args: [1]JSValue = [frame];
        const keys_arr = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&keys_args[0])) };
        if (jsIsException(keys_arr)) {
            clearPendingException(ctx);
            return jsUndefined();
        }
        defer JS_FreeValue(ctx, keys_arr);

        const klen_val = unsafe { JS_GetPropertyStr(ctx, keys_arr, "length") };
        let klen_f: f64 = 0.0;
        * = JS_ToFloat64(ctx, &klen_f, klen_val);
        JS_FreeValue(ctx, klen_val);
        const klen: u32 = if (klen_f > 0.0) @as(u32, @intFromFloat(klen_f)) else 0;

        let prop_buf: [256]u8 = undefined;
        let ki: u32 = 0;
        while (ki < klen) : (ki += 1) {
            const k_val = JS_GetPropertyUint32(ctx, keys_arr, ki);
            let k_len: usize = 0;
            const k_ptr = JS_ToCStringLen2(ctx, &k_len, k_val, 0);
            if (k_ptr != null) {
                const ks = unsafe { k_ptr.?[0..k_len] };
                if (!std.mem.eql(u8, ks, "offset") &&
                    !std.mem.eql(u8, ks, "computedOffset") &&
                    !std.mem.eql(u8, ks, "easing") &&
                    !std.mem.eql(u8, ks, "composite"))
                {
                    const pv = unsafe { JS_GetPropertyStr(ctx, frame, @ptrCast(k_ptr.?)) };
                    if (!jsIsException(pv)) {
                        if (!jsIsUndefined(pv) && !jsIsNull(pv)) {
                            const kebab = camelToKebab(ks, prop_buf[0..]);
                            const prop_js = newJsStr(ctx, kebab);
                            let v_len: usize = 0;
                            const v_ptr = JS_ToCStringLen2(ctx, &v_len, pv, 0);
                            if (v_ptr != null) {
                                const vs = unsafe { v_ptr.?[0..v_len] };
                                const val_js = newJsStr(ctx, vs);
                                JS_FreeCString(ctx, v_ptr.?);
                                let sp_args: [2]JSValue = [prop_js, val_js];
                                const sp_res = unsafe { JS_Call(ctx, set_prop_fn, style_obj, 2, @ptrCast(&sp_args[0])) };
                                if (jsIsException(sp_res)) clearPendingException(ctx) else JS_FreeValue(ctx, sp_res);
                                JS_FreeValue(ctx, val_js);
                            }
                            JS_FreeValue(ctx, prop_js);
                        }
                        JS_FreeValue(ctx, pv);
                    } else {
                        clearPendingException(ctx);
                    }
                }
                JS_FreeCString(ctx, k_ptr.?);
            }
            JS_FreeValue(ctx, k_val);
        }
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 4. AnimationPlaybackEvent & AnimationEvent (inherit Event)
// ---------------------------------------------------------------------------

struct AnimationPlaybackEventData {
    has_current_time: bool,
    current_time: f64,
    has_timeline_time: bool,
    timeline_time: f64,
}

@c fn qjs_anim_playback_event_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_anim_playback_event_class_id)) {
        const data = unsafe { @as(*AnimationPlaybackEventData, @ptrCast(ptr)) };
        // QuickJS opaque object freed in GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_anim_playback_event_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'AnimationPlaybackEvent': Please use the 'new' operator.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'AnimationPlaybackEvent': 1 argument required, but only 0 present.");
    }
    let opts = jsUndefined();
    if (argc >= 2) {
        const raw = unsafe { argv[1] };
        if (!jsIsUndefined(raw) && !jsIsNull(raw)) {
            if (raw.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to construct 'AnimationPlaybackEvent': parameter 2 ('eventInitDict') is not an object.");
            }
            opts = raw;
        }
    }

    let ok = true;
    let has_ct = false;
    let ct: f64 = 0.0;
    let has_tt = false;
    let tt: f64 = 0.0;
    readPropNullableDouble(ctx, opts, "currentTime", &has_ct, &ct, &ok);
    readPropNullableDouble(ctx, opts, "timelineTime", &has_tt, &tt, &ok);
    if (!ok) return jsException();

    const obj = createSubclassInstance(ctx, g_anim_playback_event_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const alloc = std.heap.c_allocator;
    // QuickJS opaque object freed in qjs_anim_playback_event_finalizer.
    let data = unsafe { alloc.create(AnimationPlaybackEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = AnimationPlaybackEventData{
        has_current_time: has_ct,
        current_time: ct,
        has_timeline_time: has_tt,
        timeline_time: tt,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_anim_playback_event_get_currenttime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_anim_playback_event_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationPlaybackEventData, @ptrCast(ptr.?)) };
    return if (d.has_current_time) jsFloat(d.current_time) else jsNull();
}

@c fn qjs_anim_playback_event_get_timelinetime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_anim_playback_event_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimationPlaybackEventData, @ptrCast(ptr.?)) };
    return if (d.has_timeline_time) jsFloat(d.timeline_time) else jsNull();
}

struct AnimEventData {
    animation_name: []u8,
    elapsed_time: f64,
    pseudo_element: []u8,
}

@c fn qjs_anim_event_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_anim_event_class_id)) {
        const data = unsafe { @as(*AnimEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeSlice(alloc, data.animation_name);
        freeSlice(alloc, data.pseudo_element);
        // QuickJS opaque object freed in GC finalizer.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_anim_event_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'AnimationEvent': Please use the 'new' operator.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'AnimationEvent': 1 argument required, but only 0 present.");
    }
    let opts = jsUndefined();
    if (argc >= 2) {
        const raw = unsafe { argv[1] };
        if (!jsIsUndefined(raw) && !jsIsNull(raw)) {
            if (raw.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to construct 'AnimationEvent': parameter 2 ('eventInitDict') is not an object.");
            }
            opts = raw;
        }
    }

    let ok = true;
    let has_et = false;
    let et: f64 = 0.0;
    readPropNullableDouble(ctx, opts, "elapsedTime", &has_et, &et, &ok);
    if (!ok) return jsException();

    const obj = createSubclassInstance(ctx, g_anim_event_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const alloc = std.heap.c_allocator;
    const anim_name = readPropStringOrEmpty(ctx, opts, "animationName", alloc, &ok);
    const pseudo_el = readPropStringOrEmpty(ctx, opts, "pseudoElement", alloc, &ok);
    if (!ok) {
        freeSlice(alloc, anim_name);
        freeSlice(alloc, pseudo_el);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque object freed in qjs_anim_event_finalizer.
    let data = unsafe { alloc.create(AnimEventData) } catch {
        freeSlice(alloc, anim_name);
        freeSlice(alloc, pseudo_el);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = AnimEventData{
        animation_name: anim_name,
        elapsed_time: if (has_et) et else 0.0,
        pseudo_element: pseudo_el,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_anim_event_get_animationname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_anim_event_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.animation_name);
}

@c fn qjs_anim_event_get_elapsedtime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_anim_event_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.elapsed_time);
}

@c fn qjs_anim_event_get_pseudoelement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_anim_event_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*AnimEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.pseudo_element);
}

// ---------------------------------------------------------------------------
// Registration Helper & Entry Point
// ---------------------------------------------------------------------------

fn registerAnimClass(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    base_proto: JSValue,
    parent_id: u32,
    class_id: *u32,
    name_c: [*c]const u8,
    name_s: []const u8,
    finalizer: (@c fn(rt: *JSRuntime, val: JSValue))?,
    gc_mark: (@c fn(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?))?,
    ctor_fn: (@c fn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    ctor_len: i32,
): JSValue {
    if (class_id.* == 0) {
        * = JS_NewClassID(rt, class_id);
    }
    let class_def = JSClassDef{
        class_name: name_c,
        finalizer: finalizer,
        gc_mark: gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, class_id.*, &class_def);
    webidlRegisterDescriptor(class_id.*, parent_id, name_s);

    const proto = JS_NewObject(ctx);
    if (!jsIsUndefined(base_proto) && !jsIsException(base_proto) && base_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, proto, base_proto);
    }
    webidlDefineToStringTag(ctx, proto, name_s);
    JS_SetClassProto(ctx, class_id.*, JS_DupValue(ctx, proto));

    const ctor = unsafe { JS_NewCFunction2(ctx, ctor_fn, name_c, ctor_len, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name_c, ctor, JS_PROP_C_W_E); }
    return proto;
}

pub fn registerAnimationsClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // Resolve EventTarget.prototype and Event.prototype
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    let et_proto = jsUndefined();
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    }
    JS_FreeValue(ctx, et_ctor);
    defer JS_FreeValue(ctx, et_proto);

    const event_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Event") };
    let event_proto = jsUndefined();
    if (!jsIsUndefined(event_ctor) && !jsIsException(event_ctor)) {
        event_proto = unsafe { JS_GetPropertyStr(ctx, event_ctor, "prototype") };
    }
    JS_FreeValue(ctx, event_ctor);
    defer JS_FreeValue(ctx, event_proto);

    // 1. AnimationTimeline
    const tl_proto = registerAnimClass(ctx, rt, global_obj, jsUndefined(), 0, &g_anim_timeline_class_id, "AnimationTimeline", "AnimationTimeline", null, null, qjs_anim_timeline_ctor, 0);
    webidlDefineGetterSetter(ctx, tl_proto, "currentTime", qjs_anim_timeline_get_current_time, null);
    webidlDefineGetterSetter(ctx, tl_proto, "duration", qjs_anim_timeline_get_duration, null);

    // 2. DocumentTimeline (inherits AnimationTimeline)
    const dtl_proto = registerAnimClass(ctx, rt, global_obj, tl_proto, g_anim_timeline_class_id, &g_doc_timeline_class_id, "DocumentTimeline", "DocumentTimeline", qjs_doc_timeline_finalizer, null, qjs_doc_timeline_ctor, 0);
    webidlDefineGetterSetter(ctx, dtl_proto, "currentTime", qjs_doc_timeline_get_current_time, null);
    JS_FreeValue(ctx, dtl_proto);
    JS_FreeValue(ctx, tl_proto);

    // 3. AnimationEffect
    const eff_proto = registerAnimClass(ctx, rt, global_obj, jsUndefined(), 0, &g_anim_effect_class_id, "AnimationEffect", "AnimationEffect", null, null, qjs_anim_effect_ctor, 0);
    webidlDefineMethod(ctx, eff_proto, "getTiming", qjs_anim_effect_get_timing, 0);
    webidlDefineMethod(ctx, eff_proto, "getComputedTiming", qjs_anim_effect_get_computed_timing, 0);
    webidlDefineMethod(ctx, eff_proto, "updateTiming", qjs_anim_effect_update_timing, 0);

    // 4. KeyframeEffect (inherits AnimationEffect)
    const kf_proto = registerAnimClass(ctx, rt, global_obj, eff_proto, g_anim_effect_class_id, &g_keyframe_effect_class_id, "KeyframeEffect", "KeyframeEffect", qjs_keyframe_effect_finalizer, qjs_keyframe_effect_gc_mark, qjs_keyframe_effect_ctor, 2);
    webidlDefineGetterSetter(ctx, kf_proto, "target", qjs_keyframe_effect_get_target, qjs_keyframe_effect_set_target);
    webidlDefineGetterSetter(ctx, kf_proto, "pseudoElement", qjs_keyframe_effect_get_pseudoelement, qjs_keyframe_effect_set_pseudoelement);
    webidlDefineGetterSetter(ctx, kf_proto, "composite", qjs_keyframe_effect_get_composite, qjs_keyframe_effect_set_composite);
    webidlDefineGetterSetter(ctx, kf_proto, "iterationComposite", qjs_keyframe_effect_get_iteration_composite, qjs_keyframe_effect_set_iteration_composite);
    webidlDefineMethod(ctx, kf_proto, "getKeyframes", qjs_keyframe_effect_get_keyframes, 0);
    webidlDefineMethod(ctx, kf_proto, "setKeyframes", qjs_keyframe_effect_set_keyframes, 1);
    JS_FreeValue(ctx, kf_proto);
    JS_FreeValue(ctx, eff_proto);

    // 5. Animation (inherits EventTarget)
    const anim_proto = registerAnimClass(ctx, rt, global_obj, et_proto, 0, &g_animation_class_id, "Animation", "Animation", qjs_animation_finalizer, qjs_animation_gc_mark, qjs_animation_ctor, 0);
    webidlDefineGetterSetter(ctx, anim_proto, "id", qjs_animation_get_id, qjs_animation_set_id);
    webidlDefineGetterSetter(ctx, anim_proto, "effect", qjs_animation_get_effect, qjs_animation_set_effect);
    webidlDefineGetterSetter(ctx, anim_proto, "timeline", qjs_animation_get_timeline, qjs_animation_set_timeline);
    webidlDefineGetterSetter(ctx, anim_proto, "startTime", qjs_animation_get_starttime, qjs_animation_set_starttime);
    webidlDefineGetterSetter(ctx, anim_proto, "currentTime", qjs_animation_get_currenttime, qjs_animation_set_currenttime);
    webidlDefineGetterSetter(ctx, anim_proto, "playbackRate", qjs_animation_get_playbackrate, qjs_animation_set_playbackrate);
    webidlDefineGetterSetter(ctx, anim_proto, "playState", qjs_animation_get_playstate, null);
    webidlDefineGetterSetter(ctx, anim_proto, "replaceState", qjs_animation_get_replacestate, null);
    webidlDefineGetterSetter(ctx, anim_proto, "pending", qjs_animation_get_pending, null);
    webidlDefineGetterSetter(ctx, anim_proto, "ready", qjs_animation_get_ready, null);
    webidlDefineGetterSetter(ctx, anim_proto, "finished", qjs_animation_get_finished, null);
    webidlDefineGetterSetter(ctx, anim_proto, "onfinish", qjs_animation_get_onfinish, qjs_animation_set_onfinish);
    webidlDefineGetterSetter(ctx, anim_proto, "oncancel", qjs_animation_get_oncancel, qjs_animation_set_oncancel);
    webidlDefineGetterSetter(ctx, anim_proto, "onremove", qjs_animation_get_onremove, qjs_animation_set_onremove);
    webidlDefineMethod(ctx, anim_proto, "cancel", qjs_animation_cancel, 0);
    webidlDefineMethod(ctx, anim_proto, "finish", qjs_animation_finish, 0);
    webidlDefineMethod(ctx, anim_proto, "play", qjs_animation_play, 0);
    webidlDefineMethod(ctx, anim_proto, "pause", qjs_animation_pause, 0);
    webidlDefineMethod(ctx, anim_proto, "updatePlaybackRate", qjs_animation_update_playbackrate, 1);
    webidlDefineMethod(ctx, anim_proto, "reverse", qjs_animation_reverse, 0);
    webidlDefineMethod(ctx, anim_proto, "persist", qjs_animation_persist, 0);
    webidlDefineMethod(ctx, anim_proto, "commitStyles", qjs_animation_commit_styles, 0);
    JS_FreeValue(ctx, anim_proto);

    // 6. AnimationPlaybackEvent (inherits Event)
    const ape_proto = registerAnimClass(ctx, rt, global_obj, event_proto, 0, &g_anim_playback_event_class_id, "AnimationPlaybackEvent", "AnimationPlaybackEvent", qjs_anim_playback_event_finalizer, null, qjs_anim_playback_event_ctor, 1);
    webidlDefineGetterSetter(ctx, ape_proto, "currentTime", qjs_anim_playback_event_get_currenttime, null);
    webidlDefineGetterSetter(ctx, ape_proto, "timelineTime", qjs_anim_playback_event_get_timelinetime, null);
    JS_FreeValue(ctx, ape_proto);

    // 7. AnimationEvent (inherits Event)
    const ae_proto = registerAnimClass(ctx, rt, global_obj, event_proto, 0, &g_anim_event_class_id, "AnimationEvent", "AnimationEvent", qjs_anim_event_finalizer, null, qjs_anim_event_ctor, 1);
    webidlDefineGetterSetter(ctx, ae_proto, "animationName", qjs_anim_event_get_animationname, null);
    webidlDefineGetterSetter(ctx, ae_proto, "elapsedTime", qjs_anim_event_get_elapsedtime, null);
    webidlDefineGetterSetter(ctx, ae_proto, "pseudoElement", qjs_anim_event_get_pseudoelement, null);
    JS_FreeValue(ctx, ae_proto);
}
