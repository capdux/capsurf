// src/js/impl/observer_impl.cp
// Native CP implementation for IntersectionObserverEntry, IntersectionObserver, and ResizeObserver.

import { OwnedBytes, ManagedVec } from "cap:col";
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
@tls pub let g_io_in_boxless: bool = false;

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
    // Owned slice returned to caller; freed by caller or stored in IoTargetInfo.last_key
    const copy = unsafe { std.heap.c_allocator.dupe(u8, slice) } catch {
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

fn getNowMsForObserver(ctx: *JSContext, obs_val: JSValue): f64 {
    if (isJsObject(obs_val)) {
        const ow = JS_GetPropertyStr(ctx, obs_val, "__capsurf_ownerWindow");
        if (!jsIsException(ow) && isJsObject(ow)) {
            const perf = JS_GetPropertyStr(ctx, ow, "performance");
            JS_FreeValue(ctx, ow);
            if (!jsIsException(perf) && isJsObject(perf)) {
                const now_fn = JS_GetPropertyStr(ctx, perf, "now");
                if (JS_IsFunction(ctx, now_fn)) {
                    let empty_args: [0]JSValue = [];
                    const res = unsafe { JS_Call(ctx, now_fn, perf, 0, @ptrCast(&empty_args)) };
                    JS_FreeValue(ctx, now_fn);
                    JS_FreeValue(ctx, perf);
                    if (!jsIsException(res)) {
                        const v = toFiniteFloat(ctx, res, 0.0);
                        JS_FreeValue(ctx, res);
                        return v;
                    }
                    clearPendingException(ctx);
                } else {
                    JS_FreeValue(ctx, now_fn);
                    JS_FreeValue(ctx, perf);
                }
            } else {
                if (jsIsException(perf)) clearPendingException(ctx) else JS_FreeValue(ctx, perf);
            }
        } else {
            if (jsIsException(ow)) clearPendingException(ctx) else JS_FreeValue(ctx, ow);
        }
    }
    return getNowMs(ctx);
}

fn getPerfTimeOrigin(ctx: *JSContext, win_obj: JSValue): f64? {
    if (!isJsObject(win_obj)) return null;
    const perf = JS_GetPropertyStr(ctx, win_obj, "performance");
    if (jsIsException(perf)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, perf);
    if (!isJsObject(perf)) return null;
    const to_v = JS_GetPropertyStr(ctx, perf, "timeOrigin");
    if (jsIsException(to_v)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, to_v);
    if (jsIsUndefined(to_v) || jsIsNull(to_v)) return null;
    const v = toFiniteFloat(ctx, to_v, std.math.nan(f64));
    if (std.math.isNan(v)) return null;
    return v;
}

fn getNowMsForObserverFromFrame(ctx: *JSContext, obs_val: JSValue, frame_top_now: f64, has_top_origin: bool, top_origin: f64): f64 {
    if (isJsObject(obs_val)) {
        const ow = JS_GetPropertyStr(ctx, obs_val, "__capsurf_ownerWindow");
        if (!jsIsException(ow) && isJsObject(ow)) {
            defer JS_FreeValue(ctx, ow);
            const perf = JS_GetPropertyStr(ctx, ow, "performance");
            if (!jsIsException(perf) && isJsObject(perf)) {
                defer JS_FreeValue(ctx, perf);
                const sp_v = JS_GetPropertyStr(ctx, perf, "__capsurf_startPerfNow");
                if (!jsIsException(sp_v)) {
                    defer JS_FreeValue(ctx, sp_v);
                    if (!jsIsUndefined(sp_v) && !jsIsNull(sp_v)) {
                        const sp = toFiniteFloat(ctx, sp_v, std.math.nan(f64));
                        if (!std.math.isNan(sp)) {
                            const diff = frame_top_now - sp;
                            return if (diff > 0.0) diff else 0.0;
                        }
                    }
                } else {
                    clearPendingException(ctx);
                }
                if (has_top_origin) {
                    const ow_to_v = JS_GetPropertyStr(ctx, perf, "timeOrigin");
                    if (!jsIsException(ow_to_v)) {
                        defer JS_FreeValue(ctx, ow_to_v);
                        if (!jsIsUndefined(ow_to_v) && !jsIsNull(ow_to_v)) {
                            const ow_to = toFiniteFloat(ctx, ow_to_v, std.math.nan(f64));
                            if (!std.math.isNan(ow_to)) {
                                const diff = frame_top_now - (ow_to - top_origin);
                                return if (diff > 0.0) diff else 0.0;
                            }
                        }
                    } else {
                        clearPendingException(ctx);
                    }
                }
            } else {
                if (jsIsException(perf)) clearPendingException(ctx) else JS_FreeValue(ctx, perf);
            }
            return getNowMsForObserver(ctx, obs_val);
        } else {
            if (jsIsException(ow)) clearPendingException(ctx) else JS_FreeValue(ctx, ow);
        }
    }
    return frame_top_now;
}

fn reportObserverError(ctx: *JSContext, callback: JSValue, err_val: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let target_win = jsNull();
    if (isJsObject(callback)) {
        const direct_realm = JS_GetPropertyStr(ctx, callback, "__capsurf_realm");
        if (!jsIsException(direct_realm) && isJsObject(direct_realm)) {
            target_win = direct_realm;
        } else {
            if (jsIsException(direct_realm)) clearPendingException(ctx) else JS_FreeValue(ctx, direct_realm);
            const wpt_realm = JS_GetPropertyStr(ctx, callback, "__capsurfWptRealmWin");
            if (!jsIsException(wpt_realm) && isJsObject(wpt_realm)) {
                target_win = wpt_realm;
            } else {
                if (jsIsException(wpt_realm)) clearPendingException(ctx) else JS_FreeValue(ctx, wpt_realm);
                const getter = JS_GetPropertyStr(ctx, global, "__capsurf_getCallbackRealm");
                if (!jsIsException(getter) && JS_IsFunction(ctx, getter)) {
                    let gargs: [1]JSValue = [callback];
                    const rwin = unsafe { JS_Call(ctx, getter, global, 1, @ptrCast(&gargs)) };
                    if (!jsIsException(rwin) && isJsObject(rwin)) {
                        target_win = rwin;
                    } else {
                        if (jsIsException(rwin)) clearPendingException(ctx) else JS_FreeValue(ctx, rwin);
                    }
                }
                if (jsIsException(getter)) clearPendingException(ctx) else JS_FreeValue(ctx, getter);
            }
        }
    }
    defer JS_FreeValue(ctx, target_win);

    const rep_target = if (isJsObject(target_win)) target_win else global;
    const rep_fn = JS_GetPropertyStr(ctx, rep_target, "reportError");
    defer JS_FreeValue(ctx, rep_fn);
    if (JS_IsFunction(ctx, rep_fn)) {
        let args: [1]JSValue = [err_val];
        const r = unsafe { JS_Call(ctx, rep_fn, rep_target, 1, @ptrCast(&args)) };
        if (jsIsException(r)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
        return;
    }
    if (isJsObject(target_win)) {
        const onerr = JS_GetPropertyStr(ctx, target_win, "onerror");
        defer JS_FreeValue(ctx, onerr);
        if (JS_IsFunction(ctx, onerr)) {
            const msg_v = JS_GetPropertyStr(ctx, err_val, "message");
            const msg = if (!jsIsException(msg_v) && !jsIsUndefined(msg_v)) msg_v else jsNewString(ctx, "Error");
            if (jsIsException(msg_v)) clearPendingException(ctx);
            let eargs: [5]JSValue = [msg, jsNewString(ctx, ""), jsInt(0), jsInt(0), err_val];
            const er = unsafe { JS_Call(ctx, onerr, target_win, 5, @ptrCast(&eargs)) };
            if (jsIsException(er)) clearPendingException(ctx) else JS_FreeValue(ctx, er);
            JS_FreeValue(ctx, eargs[0]);
            JS_FreeValue(ctx, eargs[1]);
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
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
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
    // QuickJS opaque state freed by qjs_io_entry_finalizer
    let data = unsafe { std.heap.c_allocator.create(IoEntryData) } catch {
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

fn formatMarginToken(buf: *OwnedBytes, tok: IoMarginToken): bool {
    const unit: []const u8 = if (tok.is_percent) "%" else "px";
    let v = tok.value;
    if (v == 0.0) v = 0.0;
    buf.appendFmt("{d}{s}", .{ v, unit }) catch return false;
    return true;
}

fn parseIoMarginTokens(raw: []const u8): IoMarginParsed? {
    // Strip /* ... */ comments and replace with single space
    let cleaned = OwnedBytes.init(std.heap.c_allocator);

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
                cleaned.appendByte(raw[i]) catch return null;
                i += 1;
            } else {
                cleaned.appendByte(' ') catch return null;
            }
        } else {
            cleaned.appendByte(raw[i]) catch return null;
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

    let text_buf = OwnedBytes.init(std.heap.c_allocator);
    let ti: usize = 0;
    while (ti < 4) : (ti += 1) {
        if (ti > 0) {
            text_buf.appendByte(' ') catch return null;
        }
        if (!formatMarginToken(&text_buf, expanded[ti])) {
            return null;
        }
    }
    const owned_text = text_buf.toOwnedSlice() catch return null;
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
    targets: ManagedVec<IoTargetInfo>;
    records: ManagedVec<JSValue>;
    pending_microtask: bool;
    poll_scheduled: bool;
    poll_count: u32;
    last_eval_ms: f64;
}

@c fn qjs_io_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_io_class_id)) {
        const data = unsafe { @as(*IoData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.callback);
        JS_FreeValueRT(rt, data.root);
        JS_FreeValueRT(rt, data.thresholds_val);
        unsafe {
            // Owned slices stored in QuickJS opaque IoData, freed by GC finalizer
            std.heap.c_allocator.free(data.root_margin.text);
            std.heap.c_allocator.free(data.scroll_margin.text);
            std.heap.c_allocator.free(data.thresholds);
        }
        for (t of data.targets.items) {
            JS_FreeValueRT(rt, t.target);
            if (lk := t.last_key) {
                unsafe { std.heap.c_allocator.free(lk); }
            }
        }
        data.targets.deinit();
        for (rec of data.records.items) {
            JS_FreeValueRT(rt, rec);
        }
        data.records.deinit();
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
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
    if (g_io_in_boxless) return false;
    g_io_in_boxless = true;
    defer g_io_in_boxless = false;
    const dbg = std.c.getenv("WPT_DEBUG_IO") != null;
    let cur = JS_DupValue(ctx, el);
    let depth: usize = 0;
    while (isJsObject(cur) && depth < 128) : (depth += 1) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        let nt: f64 = 0.0;
        if (jsIsException(nt_v)) {
            clearPendingException(ctx);
        } else {
            nt = toFiniteFloat(ctx, nt_v, 0.0);
            JS_FreeValue(ctx, nt_v);
        }
        if (dbg) {
            std.debug.print("[WPT_IO] boxless depth={d} nt={d:.0}\n", .{ depth, nt });
        }
        if (nt != 1.0) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        if (dbg) {
            std.debug.print("[WPT_IO] boxless depth={d} before gcs\n", .{depth});
        }
        const cs = callGetComputedStyle(ctx, cur);
        if (dbg) {
            std.debug.print("[WPT_IO] boxless depth={d} after gcs is_obj={any}\n", .{ depth, isJsObject(cs) });
        }
        if (isJsObject(cs)) {
            let dbuf: [24]u8 = undefined;
            const disp = getCssPropTrimmedLower(ctx, cs, "display", dbuf[0..]);
            if (dbg) {
                std.debug.print("[WPT_IO] boxless depth={d} disp='{s}'\n", .{ depth, disp });
            }
            if (std.mem.eql(u8, disp, "none")) {
                JS_FreeValue(ctx, cs);
                JS_FreeValue(ctx, cur);
                return true;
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
        if (sameJsObject(next, cur)) {
            JS_FreeValue(ctx, next);
            break;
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
    let buf: [16]u8 = undefined;
    const val = getCssPropTrimmedLower(ctx, cs, prop, buf[0..]);
    return std.mem.eql(u8, val, "hidden") ||
        std.mem.eql(u8, val, "scroll") ||
        std.mem.eql(u8, val, "auto") ||
        std.mem.eql(u8, val, "clip");
}

fn parseClipPathInsetStr(raw: []const u8, ref_w: f64, ref_h: f64, out: *[4]f64): bool {
    const trimmed = std.mem.trim(u8, raw, " \t\n\r");
    if (trimmed.len < 7 || !eqIgnoreCase(trimmed[0..6], "inset(")) return false;
    let end_idx: usize = 6;
    while (end_idx < trimmed.len && trimmed[end_idx] != ')') : (end_idx += 1) {}
    if (end_idx >= trimmed.len) return false;
    const inner = std.mem.trim(u8, trimmed[6..end_idx], " \t\n\r");
    if (inner.len == 0) return false;

    let vals: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    let is_pct: [4]bool = [false, false, false, false];
    let count: usize = 0;
    let pos: usize = 0;
    while (pos < inner.len && count < 4) {
        while (pos < inner.len && isAsciiSpace(inner[pos])) : (pos += 1) {}
        if (pos >= inner.len) break;
        const start = pos;
        while (pos < inner.len && !isAsciiSpace(inner[pos])) : (pos += 1) {}
        const tok = inner[start..pos];
        if (eqIgnoreCase(tok, "round")) break;
        let num_end: usize = 0;
        if (num_end < tok.len && (tok[num_end] == '+' || tok[num_end] == '-')) num_end += 1;
        while (num_end < tok.len && (isAsciiDigit(tok[num_end]) || tok[num_end] == '.')) : (num_end += 1) {}
        if (num_end > 0) {
            vals[count] = std.fmt.parseFloat(f64, tok[0..num_end]) catch 0.0;
            const unit = tok[num_end..];
            if (unit.len > 0 && unit[0] == '%') {
                is_pct[count] = true;
            }
        }
        count += 1;
    }
    if (count == 0) return false;
    const iT_raw = vals[0];
    const iR_raw = if (count > 1) vals[1] else iT_raw;
    const iB_raw = if (count > 2) vals[2] else iT_raw;
    const iL_raw = if (count > 3) vals[3] else iR_raw;
    const pT = is_pct[0];
    const pR = if (count > 1) is_pct[1] else pT;
    const pB = if (count > 2) is_pct[2] else pT;
    const pL = if (count > 3) is_pct[3] else pR;

    out.*[0] = if (pT) (iT_raw * ref_h / 100.0) else iT_raw;
    out.*[1] = if (pR) (iR_raw * ref_w / 100.0) else iR_raw;
    out.*[2] = if (pB) (iB_raw * ref_h / 100.0) else iB_raw;
    out.*[3] = if (pL) (iL_raw * ref_w / 100.0) else iL_raw;
    return true;
}

fn parseClipPathInset(ctx: *JSContext, cs: JSValue, ref_w: f64, ref_h: f64, out: *[4]f64): bool {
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
    defer unsafe { std.heap.c_allocator.free(s); }
    return parseClipPathInsetStr(s, ref_w, ref_h, out);
}

fn findKeyframeClipPathInsetInCss(css: []const u8, anim_name: []const u8, ref_w: f64, ref_h: f64, out: *[4]f64): bool {
    if (anim_name.len == 0 || css.len < 12) return false;
    let i: usize = 0;
    while (i + 10 < css.len) : (i += 1) {
        if (css[i] != '@') continue;
        if (i + 10 <= css.len && eqIgnoreCase(css[i..i + 10], "@keyframes")) {
            let p = i + 10;
            while (p < css.len && isAsciiSpace(css[p])) : (p += 1) {}
            const nstart = p;
            while (p < css.len && !isAsciiSpace(css[p]) && css[p] != '{') : (p += 1) {}
            const found_name = std.mem.trim(u8, css[nstart..p], "\"'");
            if (std.mem.eql(u8, found_name, anim_name)) {
                while (p < css.len && css[p] != '{') : (p += 1) {}
                if (p >= css.len) return false;
                p += 1;
                let depth: i32 = 1;
                const block_start = p;
                while (p < css.len && depth > 0) : (p += 1) {
                    if (css[p] == '{') depth += 1
                    else if (css[p] == '}') depth -= 1;
                }
                const block_end = if (p > 0) p - 1 else p;
                if (block_end > block_start) {
                    const body = css[block_start..block_end];
                    let j: usize = 0;
                    while (j + 6 < body.len) : (j += 1) {
                        if (eqIgnoreCase(body[j..j + 6], "inset(")) {
                            let k = j + 6;
                            while (k < body.len && body[k] != ')') : (k += 1) {}
                            if (k < body.len) {
                                if (parseClipPathInsetStr(body[j..k + 1], ref_w, ref_h, out)) {
                                    return true;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return false;
}

fn isCssAnimKeyword(tok: []const u8): bool {
    return eqIgnoreCase(tok, "none") ||
        eqIgnoreCase(tok, "normal") ||
        eqIgnoreCase(tok, "reverse") ||
        eqIgnoreCase(tok, "alternate") ||
        eqIgnoreCase(tok, "alternate-reverse") ||
        eqIgnoreCase(tok, "forwards") ||
        eqIgnoreCase(tok, "backwards") ||
        eqIgnoreCase(tok, "both") ||
        eqIgnoreCase(tok, "running") ||
        eqIgnoreCase(tok, "paused") ||
        eqIgnoreCase(tok, "infinite") ||
        eqIgnoreCase(tok, "linear") ||
        eqIgnoreCase(tok, "ease") ||
        eqIgnoreCase(tok, "ease-in") ||
        eqIgnoreCase(tok, "ease-out") ||
        eqIgnoreCase(tok, "ease-in-out") ||
        eqIgnoreCase(tok, "step-start") ||
        eqIgnoreCase(tok, "step-end");
}

fn extractAnimNameFromShorthand(sh: []const u8): []const u8 {
    let pos: usize = 0;
    while (pos < sh.len) {
        while (pos < sh.len && isAsciiSpace(sh[pos])) : (pos += 1) {}
        if (pos >= sh.len || sh[pos] == ',') break;
        const start = pos;
        let depth: i32 = 0;
        while (pos < sh.len) : (pos += 1) {
            const c = sh[pos];
            if (c == '(') {
                depth += 1;
            } else if (c == ')') {
                if (depth > 0) depth -= 1;
            } else if (depth == 0 && (isAsciiSpace(c) || c == ',')) {
                break;
            }
        }
        const tok = sh[start..pos];
        if (tok.len == 0) continue;
        const c0 = tok[0];
        if (isAsciiDigit(c0) || c0 == '+' || c0 == '-' || c0 == '.') continue;
        if (std.mem.indexOfScalar(u8, tok, '(') != null) continue;
        if (isCssAnimKeyword(tok)) continue;
        return tok;
    }
    return "";
}

fn parseAnimatedClipPathInset(ctx: *JSContext, cs: JSValue, doc_obj: JSValue, ref_w: f64, ref_h: f64, out: *[4]f64): bool {
    if (parseClipPathInset(ctx, cs, ref_w, ref_h, out)) return true;
    if (!isJsObject(doc_obj)) return false;

    let anim_name_buf: [128]u8 = undefined;
    let anim_name: []const u8 = "";

    let an_v = JS_GetPropertyStr(ctx, cs, "animationName");
    if (jsIsException(an_v) || jsIsUndefined(an_v)) {
        if (jsIsException(an_v)) clearPendingException(ctx);
        else JS_FreeValue(ctx, an_v);
        an_v = JS_GetPropertyStr(ctx, cs, "animation-name");
    }
    if (jsIsException(an_v)) {
        clearPendingException(ctx);
    } else {
        defer JS_FreeValue(ctx, an_v);
        if (an_full := jsValToAllocString(ctx, an_v)) {
            defer unsafe { std.heap.c_allocator.free(an_full); }
            let first_end = an_full.len;
            let ci: usize = 0;
            while (ci < an_full.len) : (ci += 1) {
                if (an_full[ci] == ',') {
                    first_end = ci;
                    break;
                }
            }
            const trimmed = std.mem.trim(u8, an_full[0..first_end], " \t\n\r");
            if (trimmed.len > 0 && !eqIgnoreCase(trimmed, "none")) {
                const n = @min(trimmed.len, anim_name_buf.len);
                @memcpy(anim_name_buf[0..n], trimmed[0..n]);
                anim_name = anim_name_buf[0..n];
            }
        }
    }

    if (anim_name.len == 0) {
        const sh_v = JS_GetPropertyStr(ctx, cs, "animation");
        if (jsIsException(sh_v)) {
            clearPendingException(ctx);
        } else {
            defer JS_FreeValue(ctx, sh_v);
            if (sh_full := jsValToAllocString(ctx, sh_v)) {
                defer unsafe { std.heap.c_allocator.free(sh_full); }
                const found = extractAnimNameFromShorthand(sh_full);
                if (found.len > 0) {
                    const n = @min(found.len, anim_name_buf.len);
                    @memcpy(anim_name_buf[0..n], found[0..n]);
                    anim_name = anim_name_buf[0..n];
                }
            }
        }
    }

    if (anim_name.len == 0 || eqIgnoreCase(anim_name, "none")) return false;

    const get_fn = JS_GetPropertyStr(ctx, doc_obj, "getElementsByTagName");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return false;
    let tag_arg: [1]JSValue = [jsNewString(ctx, "style")];
    defer JS_FreeValue(ctx, tag_arg[0]);
    const styles = unsafe { JS_Call(ctx, get_fn, doc_obj, 1, @ptrCast(&tag_arg)) };
    if (jsIsException(styles) || !isJsObject(styles)) {
        if (jsIsException(styles)) clearPendingException(ctx) else JS_FreeValue(ctx, styles);
        return false;
    }
    defer JS_FreeValue(ctx, styles);

    const slen_f = getPropFloat(ctx, styles, "length", 0.0);
    const slen: u32 = if (slen_f > 0.0) u32(slen_f) else 0;
    let si: u32 = 0;
    while (si < slen) : (si += 1) {
        const st_el = JS_GetPropertyUint32(ctx, styles, si);
        if (jsIsException(st_el) || !isJsObject(st_el)) {
            if (jsIsException(st_el)) clearPendingException(ctx) else JS_FreeValue(ctx, st_el);
            continue;
        }
        const tc_v = JS_GetPropertyStr(ctx, st_el, "textContent");
        JS_FreeValue(ctx, st_el);
        if (jsIsException(tc_v)) {
            clearPendingException(ctx);
            continue;
        }
        if (css_str := jsValToAllocString(ctx, tc_v)) {
            const ok = findKeyframeClipPathInsetInCss(css_str, anim_name, ref_w, ref_h, out);
            unsafe { std.heap.c_allocator.free(css_str); }
            JS_FreeValue(ctx, tc_v);
            if (ok) return true;
        } else {
            JS_FreeValue(ctx, tc_v);
        }
    }
    return false;
}

fn ioExtractOriginFromUrl(raw: []const u8): []const u8 {
    const s = std.mem.trim(u8, raw, " \t\n\r");
    if (s.len == 0) return "";
    if (s.len >= 6 && eqIgnoreCase(s[0..6], "about:")) return "";
    let i: usize = 0;
    while (i + 2 < s.len) : (i += 1) {
        if (s[i] == ':' && s[i + 1] == '/' && s[i + 2] == '/') {
            let end = i + 3;
            while (end < s.len && s[end] != '/' && s[end] != '?' && s[end] != '#') : (end += 1) {}
            if (end > i + 3) return s[0..end];
            return "";
        }
    }
    return "";
}

fn ioIframeHasOpaqueSandbox(ctx: *JSContext, fe: JSValue): bool {
    if (!isJsObject(fe)) return false;
    const get_fn = JS_GetPropertyStr(ctx, fe, "getAttribute");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return false;
    let arg: [1]JSValue = [jsNewString(ctx, "sandbox")];
    defer JS_FreeValue(ctx, arg[0]);
    const val = unsafe { JS_Call(ctx, get_fn, fe, 1, @ptrCast(&arg)) };
    if (jsIsException(val)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsNull(val) || jsIsUndefined(val)) return false;
    const s_opt = jsValToAllocString(ctx, val);
    if (s_opt == null) return true;
    const s = s_opt.?;
    defer unsafe { std.heap.c_allocator.free(s); }
    let pos: usize = 0;
    while (pos < s.len) {
        while (pos < s.len && isAsciiSpace(s[pos])) : (pos += 1) {}
        if (pos >= s.len) break;
        const start = pos;
        while (pos < s.len && !isAsciiSpace(s[pos])) : (pos += 1) {}
        if (eqIgnoreCase(s[start..pos], "allow-same-origin")) {
            return false;
        }
    }
    return true;
}

fn ioGetDocEffectiveOrigin(ctx: *JSContext, doc_obj: JSValue, buf: []u8): ([]const u8)? {
    let cur = JS_DupValue(ctx, doc_obj);
    let depth: u32 = 0;
    while (isJsObject(cur) && depth < 16) : (depth += 1) {
        const fe = getIframeElementForDoc(ctx, cur);
        if (isJsObject(fe) && ioIframeHasOpaqueSandbox(ctx, fe)) {
            JS_FreeValue(ctx, fe);
            JS_FreeValue(ctx, cur);
            return null;
        }

        // 1. Try defaultView.location.origin
        const dv = JS_GetPropertyStr(ctx, cur, "defaultView");
        if (!jsIsException(dv) && isJsObject(dv)) {
            const loc = JS_GetPropertyStr(ctx, dv, "location");
            if (!jsIsException(loc) && isJsObject(loc)) {
                const orig_v = JS_GetPropertyStr(ctx, loc, "origin");
                if (!jsIsException(orig_v) && !jsIsNull(orig_v) && !jsIsUndefined(orig_v)) {
                    if (os := jsValToAllocString(ctx, orig_v)) {
                        const trimmed = std.mem.trim(u8, os, " \t\n\r");
                        if (eqIgnoreCase(trimmed, "null")) {
                            unsafe { std.heap.c_allocator.free(os); }
                            JS_FreeValue(ctx, orig_v);
                            JS_FreeValue(ctx, loc);
                            JS_FreeValue(ctx, dv);
                            JS_FreeValue(ctx, fe);
                            JS_FreeValue(ctx, cur);
                            return null;
                        }
                        const ext = ioExtractOriginFromUrl(trimmed);
                        if (ext.len > 0 && ext.len <= buf.len) {
                            @memcpy(buf[0..ext.len], ext);
                            const out_len = ext.len;
                            unsafe { std.heap.c_allocator.free(os); }
                            JS_FreeValue(ctx, orig_v);
                            JS_FreeValue(ctx, loc);
                            JS_FreeValue(ctx, dv);
                            JS_FreeValue(ctx, fe);
                            JS_FreeValue(ctx, cur);
                            return buf[0..out_len];
                        }
                        unsafe { std.heap.c_allocator.free(os); }
                    }
                }
                if (jsIsException(orig_v)) clearPendingException(ctx) else JS_FreeValue(ctx, orig_v);
            }
            if (jsIsException(loc)) clearPendingException(ctx) else JS_FreeValue(ctx, loc);
        }
        if (jsIsException(dv)) clearPendingException(ctx) else JS_FreeValue(ctx, dv);

        // 2. Try doc.URL
        const url_v = JS_GetPropertyStr(ctx, cur, "URL");
        if (!jsIsException(url_v) && !jsIsNull(url_v) && !jsIsUndefined(url_v)) {
            if (us := jsValToAllocString(ctx, url_v)) {
                const ext = ioExtractOriginFromUrl(us);
                if (ext.len > 0 && ext.len <= buf.len) {
                    @memcpy(buf[0..ext.len], ext);
                    const out_len = ext.len;
                    unsafe { std.heap.c_allocator.free(us); }
                    JS_FreeValue(ctx, url_v);
                    JS_FreeValue(ctx, fe);
                    JS_FreeValue(ctx, cur);
                    return buf[0..out_len];
                }
                unsafe { std.heap.c_allocator.free(us); }
            }
        }
        if (jsIsException(url_v)) clearPendingException(ctx) else JS_FreeValue(ctx, url_v);

        // 3. Inherit from parent document if about:blank / srcdoc
        if (isJsObject(fe)) {
            const pdoc = JS_GetPropertyStr(ctx, fe, "ownerDocument");
            JS_FreeValue(ctx, fe);
            JS_FreeValue(ctx, cur);
            if (!jsIsException(pdoc) && isJsObject(pdoc)) {
                cur = pdoc;
                continue;
            }
            if (jsIsException(pdoc)) clearPendingException(ctx) else JS_FreeValue(ctx, pdoc);
            return buf[0..0];
        }
        JS_FreeValue(ctx, fe);
        JS_FreeValue(ctx, cur);
        return buf[0..0];
    }
    JS_FreeValue(ctx, cur);
    return buf[0..0];
}

fn isSameOriginDocs(ctx: *JSContext, doc_a: JSValue, doc_b: JSValue): bool {
    if (sameJsObject(doc_a, doc_b)) return true;
    let buf_a: [256]u8 = undefined;
    let buf_b: [256]u8 = undefined;
    const orig_a = ioGetDocEffectiveOrigin(ctx, doc_a, buf_a[0..]);
    if (orig_a == null) return false;
    const orig_b = ioGetDocEffectiveOrigin(ctx, doc_b, buf_b[0..]);
    if (orig_b == null) return false;
    if (orig_a.?.len == 0 || orig_b.?.len == 0) return false;
    return eqIgnoreCase(orig_a.?, orig_b.?);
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
    const wc = getCssPropTrimmedLower(ctx, cs, "willChange", b[0..]);
    if (std.mem.indexOf(u8, wc, "transform") != null ||
        std.mem.indexOf(u8, wc, "perspective") != null ||
        std.mem.indexOf(u8, wc, "filter") != null ||
        std.mem.indexOf(u8, wc, "backdrop-filter") != null ||
        std.mem.indexOf(u8, wc, "contain") != null)
    {
        return true;
    }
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
        if (sameJsObject(next, cur)) {
            JS_FreeValue(ctx, next);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn isDisplayTable(ctx: *JSContext, cs: JSValue): bool {
    if (!isJsObject(cs)) return false;
    let buf: [64]u8 = undefined;
    const disp = getCssPropTrimmedLower(ctx, cs, "display", buf[0..]);
    return std.mem.eql(u8, disp, "table") || std.mem.eql(u8, disp, "inline-table");
}

fn isOverflowPropagatedToViewport(ctx: *JSContext, el: JSValue, doc_obj: JSValue): bool {
    if (!isJsObject(el) || !isJsObject(doc_obj)) return false;
    const de = JS_GetPropertyStr(ctx, doc_obj, "documentElement");
    if (jsIsException(de)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, de);
    if (isJsObject(de) && sameJsObject(el, de)) return true;

    const body = JS_GetPropertyStr(ctx, doc_obj, "body");
    if (jsIsException(body)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, body);
    if (isJsObject(body) && sameJsObject(el, body)) {
        if (!isJsObject(de)) return true;
        const de_cs = callGetComputedStyle(ctx, de);
        defer JS_FreeValue(ctx, de_cs);
        if (!isJsObject(de_cs)) return true;
        const de_clips = isOverflowClipped(ctx, de_cs, "overflow") ||
            isOverflowClipped(ctx, de_cs, "overflowX") ||
            isOverflowClipped(ctx, de_cs, "overflowY");
        return !de_clips;
    }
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

fn getIframeElementForDoc(ctx: *JSContext, doc_obj: JSValue): JSValue {
    if (!isJsObject(doc_obj)) return jsNull();
    const fe = JS_GetPropertyStr(ctx, doc_obj, "_iframeElement");
    if (!jsIsException(fe) && isJsObject(fe)) {
        return fe;
    }
    if (jsIsException(fe)) clearPendingException(ctx) else JS_FreeValue(ctx, fe);
    const dv = JS_GetPropertyStr(ctx, doc_obj, "defaultView");
    if (!jsIsException(dv) && isJsObject(dv)) {
        const wfe_priv = JS_GetPropertyStr(ctx, dv, "_frameElement");
        if (!jsIsException(wfe_priv) && isJsObject(wfe_priv)) {
            JS_FreeValue(ctx, dv);
            return wfe_priv;
        }
        if (jsIsException(wfe_priv)) clearPendingException(ctx) else JS_FreeValue(ctx, wfe_priv);
        const wfe = JS_GetPropertyStr(ctx, dv, "frameElement");
        JS_FreeValue(ctx, dv);
        if (!jsIsException(wfe) && isJsObject(wfe)) {
            return wfe;
        }
        if (jsIsException(wfe)) clearPendingException(ctx) else JS_FreeValue(ctx, wfe);
        return jsNull();
    }
    if (jsIsException(dv)) clearPendingException(ctx) else JS_FreeValue(ctx, dv);
    return jsNull();
}

fn hasActiveBrowsingContext(ctx: *JSContext, doc_obj: JSValue, main_doc: JSValue): bool {
    if (!isJsObject(doc_obj)) return false;
    if (sameJsObject(doc_obj, main_doc)) return true;
    const fe = getIframeElementForDoc(ctx, doc_obj);
    if (isJsObject(fe)) {
        JS_FreeValue(ctx, fe);
        return true;
    }
    JS_FreeValue(ctx, fe);
    const dv = JS_GetPropertyStr(ctx, doc_obj, "defaultView");
    const has_dv = !jsIsException(dv) && isJsObject(dv);
    if (jsIsException(dv)) clearPendingException(ctx) else JS_FreeValue(ctx, dv);
    return has_dv;
}

fn ioGetParentDocForIframe(ctx: *JSContext, fe: JSValue, cur_doc: JSValue): JSValue {
    let parent_doc = JS_GetPropertyStr(ctx, fe, "_parentDoc");
    if (!jsIsException(parent_doc) && isJsObject(parent_doc)) return parent_doc;
    if (jsIsException(parent_doc)) clearPendingException(ctx) else JS_FreeValue(ctx, parent_doc);

    parent_doc = JS_GetPropertyStr(ctx, fe, "_ownerDocument");
    if (!jsIsException(parent_doc) && isJsObject(parent_doc)) return parent_doc;
    if (jsIsException(parent_doc)) clearPendingException(ctx) else JS_FreeValue(ctx, parent_doc);

    parent_doc = JS_GetPropertyStr(ctx, cur_doc, "_parentDocument");
    if (!jsIsException(parent_doc) && isJsObject(parent_doc)) return parent_doc;
    if (jsIsException(parent_doc)) clearPendingException(ctx) else JS_FreeValue(ctx, parent_doc);

    parent_doc = JS_GetPropertyStr(ctx, fe, "ownerDocument");
    if (!jsIsException(parent_doc) && isJsObject(parent_doc)) return parent_doc;
    if (jsIsException(parent_doc)) clearPendingException(ctx) else JS_FreeValue(ctx, parent_doc);
    return jsNull();
}

fn ioGetElemInlineOrAttrLen(ctx: *JSContext, el: JSValue, prop: [*c]const u8, attr: []const u8, ref_pct: f64, vw: f64, vh: f64): f64? {
    const st = JS_GetPropertyStr(ctx, el, "style");
    if (!jsIsException(st) && isJsObject(st)) {
        let buf: [64]u8 = undefined;
        let parsed: f64? = null;
        let has_val = false;
        {
            const sv = getCssPropTrimmedLower(ctx, st, prop, buf[0..]);
            if (sv.len > 0 && !std.mem.eql(u8, sv, "auto")) {
                parsed = ioParseCssLenStr(sv, ref_pct, vw, vh);
                has_val = true;
            }
        }
        JS_FreeValue(ctx, st);
        if (has_val) return parsed;
    } else if (jsIsException(st)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, st);
    }
    return ioParseSvgLenAttr(ctx, el, attr, ref_pct, vw, vh);
}

fn ioResolveFrameVpWithParent(ctx: *JSContext, fe: JSValue, cur_doc: JSValue, parent_vp: IoRect, fallback_w: f64, fallback_h: f64): IoRect {
    const pw = if (parent_vp.width > 0.0) parent_vp.width else fallback_w;
    const ph = if (parent_vp.height > 0.0) parent_vp.height else fallback_h;
    let w_opt = ioGetElemInlineOrAttrLen(ctx, fe, "width", "width", pw, pw, ph);
    let h_opt = ioGetElemInlineOrAttrLen(ctx, fe, "height", "height", ph, pw, ph);
    if (w_opt == null || h_opt == null) {
        const cs = callGetComputedStyle(ctx, fe);
        if (isJsObject(cs)) {
            let is_abs = false;
            {
                let pbuf: [64]u8 = undefined;
                const pos = getCssPropTrimmedLower(ctx, cs, "position", pbuf[0..]);
                is_abs = std.mem.eql(u8, pos, "absolute") || std.mem.eql(u8, pos, "fixed");
            }
            if (w_opt == null) {
                let has_l = false;
                let has_r = false;
                let lv: f64 = 0.0;
                let rv: f64 = 0.0;
                if (is_abs) {
                    {
                        let lbuf: [64]u8 = undefined;
                        const ls = getCssPropTrimmedLower(ctx, cs, "left", lbuf[0..]);
                        if (ls.len > 0 && !std.mem.eql(u8, ls, "auto")) {
                            has_l = true;
                            lv = ioParseCssLenStr(ls, pw, pw, ph) ?? 0.0;
                        }
                    }
                    {
                        let rbuf: [64]u8 = undefined;
                        const rs = getCssPropTrimmedLower(ctx, cs, "right", rbuf[0..]);
                        if (rs.len > 0 && !std.mem.eql(u8, rs, "auto")) {
                            has_r = true;
                            rv = ioParseCssLenStr(rs, pw, pw, ph) ?? 0.0;
                        }
                    }
                }
                if (is_abs && has_l && has_r) {
                    const iw = pw - lv - rv;
                    if (iw > 0.0) w_opt = iw;
                } else {
                    let wbuf: [64]u8 = undefined;
                    const ws = getCssPropTrimmedLower(ctx, cs, "width", wbuf[0..]);
                    if (ws.len > 0 && !std.mem.eql(u8, ws, "auto")) {
                        w_opt = ioParseCssLenStr(ws, pw, pw, ph);
                    }
                }
            }
            if (h_opt == null) {
                let has_t = false;
                let has_b = false;
                let tv: f64 = 0.0;
                let bv: f64 = 0.0;
                if (is_abs) {
                    {
                        let tbuf: [64]u8 = undefined;
                        const ts = getCssPropTrimmedLower(ctx, cs, "top", tbuf[0..]);
                        if (ts.len > 0 && !std.mem.eql(u8, ts, "auto")) {
                            has_t = true;
                            tv = ioParseCssLenStr(ts, ph, pw, ph) ?? 0.0;
                        }
                    }
                    {
                        let bbuf: [64]u8 = undefined;
                        const bs = getCssPropTrimmedLower(ctx, cs, "bottom", bbuf[0..]);
                        if (bs.len > 0 && !std.mem.eql(u8, bs, "auto")) {
                            has_b = true;
                            bv = ioParseCssLenStr(bs, ph, pw, ph) ?? 0.0;
                        }
                    }
                }
                if (is_abs && has_t && has_b) {
                    const ih = ph - tv - bv;
                    if (ih > 0.0) h_opt = ih;
                } else {
                    let hbuf: [64]u8 = undefined;
                    const hs = getCssPropTrimmedLower(ctx, cs, "height", hbuf[0..]);
                    if (hs.len > 0 && !std.mem.eql(u8, hs, "auto")) {
                        h_opt = ioParseCssLenStr(hs, ph, pw, ph);
                    }
                }
            }
        }
        JS_FreeValue(ctx, cs);
    }
    const base_vp = getDocViewportRect(ctx, cur_doc, fallback_w, fallback_h);
    let w = base_vp.width;
    if (wv := w_opt) {
        if (wv > 0.0) w = wv;
    }
    let h = base_vp.height;
    if (hv := h_opt) {
        if (hv > 0.0) h = hv;
    }
    return IoRect{ left: 0.0, top: 0.0, right: w, bottom: h, width: w, height: h };
}

fn getDocViewportRect(ctx: *JSContext, doc_obj: JSValue, fallback_w: f64, fallback_h: f64): IoRect {
    const vp_g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, vp_g);
    const prev_vp_v = JS_GetPropertyStr(ctx, vp_g, "__capsurf_in_vp_dims");
    const prev_vp = !jsIsException(prev_vp_v) && jsToBool(ctx, prev_vp_v);
    if (jsIsException(prev_vp_v)) clearPendingException(ctx) else JS_FreeValue(ctx, prev_vp_v);
    * = JS_SetPropertyStr(ctx, vp_g, "__capsurf_in_vp_dims", jsBool(true));
    defer { * = JS_SetPropertyStr(ctx, vp_g, "__capsurf_in_vp_dims", jsBool(prev_vp)); }

    let w: f64 = 0.0;
    let h: f64 = 0.0;
    if (isJsObject(doc_obj)) {
        const fe_check = getIframeElementForDoc(ctx, doc_obj);
        const is_iframe_doc = isJsObject(fe_check);
        if (is_iframe_doc) {
            const fw = getPropFloat(ctx, fe_check, "clientWidth", 0.0);
            if (fw > 0.0) w = fw;
            const fh = getPropFloat(ctx, fe_check, "clientHeight", 0.0);
            if (fh > 0.0) h = fh;
            if (w <= 0.0 || h <= 0.0) {
                const dv = JS_GetPropertyStr(ctx, doc_obj, "defaultView");
                if (!jsIsException(dv) && isJsObject(dv)) {
                    if (w <= 0.0) {
                        const iw = getPropFloat(ctx, dv, "innerWidth", 0.0);
                        if (iw > 0.0) w = iw;
                    }
                    if (h <= 0.0) {
                        const ih = getPropFloat(ctx, dv, "innerHeight", 0.0);
                        if (ih > 0.0) h = ih;
                    }
                } else if (jsIsException(dv)) {
                    clearPendingException(ctx);
                }
                if (!jsIsException(dv)) JS_FreeValue(ctx, dv);
            }
        }
        JS_FreeValue(ctx, fe_check);

        if (w <= 0.0 || h <= 0.0) {
            const de = JS_GetPropertyStr(ctx, doc_obj, "documentElement");
            if (!jsIsException(de) && isJsObject(de)) {
                if (w <= 0.0) {
                    const cw = getPropFloat(ctx, de, "clientWidth", 0.0);
                    if (cw > 0.0) w = cw;
                }
                if (h <= 0.0) {
                    const ch = getPropFloat(ctx, de, "clientHeight", 0.0);
                    if (ch > 0.0) h = ch;
                }
            } else if (jsIsException(de)) {
                clearPendingException(ctx);
            }
            if (!jsIsException(de)) JS_FreeValue(ctx, de);
        }

        if (w <= 0.0 || h <= 0.0) {
            const dv = JS_GetPropertyStr(ctx, doc_obj, "defaultView");
            if (!jsIsException(dv) && isJsObject(dv)) {
                if (w <= 0.0) {
                    const iw = getPropFloat(ctx, dv, "innerWidth", 0.0);
                    if (iw > 0.0) w = iw;
                }
                if (h <= 0.0) {
                    const ih = getPropFloat(ctx, dv, "innerHeight", 0.0);
                    if (ih > 0.0) h = ih;
                }
            } else if (jsIsException(dv)) {
                clearPendingException(ctx);
            }
            if (!jsIsException(dv)) JS_FreeValue(ctx, dv);
        }
    }
    if (w <= 0.0) w = fallback_w;
    if (h <= 0.0) h = fallback_h;
    return IoRect{ left: 0.0, top: 0.0, right: w, bottom: h, width: w, height: h };
}

// ---------------------------------------------------------------------------
// SVG & Sub-document Geometry Helpers (Pure CP)
// ---------------------------------------------------------------------------

struct IoBBox2D {
    valid: bool;
    x1: f64;
    y1: f64;
    x2: f64;
    y2: f64;
}

struct IoSvgTransform2D {
    tx: f64;
    ty: f64;
    sx: f64;
    sy: f64;
}

fn ioGetLowerTagLen(ctx: *JSContext, el: JSValue, buf: []u8): usize {
    if (!isJsObject(el)) return 0;
    let v = JS_GetPropertyStr(ctx, el, "localName");
    if (jsIsException(v) || jsIsUndefined(v) || jsIsNull(v)) {
        if (jsIsException(v)) clearPendingException(ctx) else JS_FreeValue(ctx, v);
        v = JS_GetPropertyStr(ctx, el, "tagName");
    }
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, v);
    let len: usize = 0;
    const ptr_opt = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr_opt == null) {
        clearPendingException(ctx);
        return 0;
    }
    defer JS_FreeCString(ctx, ptr_opt);
    const slice = unsafe { ptr_opt.?[0..len] };
    const n = @min(slice.len, buf.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        buf[i] = std.ascii.toLower(slice[i]);
    }
    return n;
}

fn ioIsSvgElemTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "svg") ||
        std.mem.eql(u8, tag, "rect") ||
        std.mem.eql(u8, tag, "circle") ||
        std.mem.eql(u8, tag, "ellipse") ||
        std.mem.eql(u8, tag, "line") ||
        std.mem.eql(u8, tag, "polyline") ||
        std.mem.eql(u8, tag, "polygon") ||
        std.mem.eql(u8, tag, "path") ||
        std.mem.eql(u8, tag, "image") ||
        std.mem.eql(u8, tag, "g") ||
        std.mem.eql(u8, tag, "a") ||
        std.mem.eql(u8, tag, "use") ||
        std.mem.eql(u8, tag, "text") ||
        std.mem.eql(u8, tag, "tspan") ||
        std.mem.eql(u8, tag, "clippath");
}

fn ioGetElemAttrLen(ctx: *JSContext, el: JSValue, attr_name: []const u8, buf: []u8): usize? {
    if (!isJsObject(el)) return null;
    const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return null;
    const k = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, k);
    let args: [1]JSValue = [k];
    const res = unsafe { JS_Call(ctx, ga, el, 1, @ptrCast(&args)) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) return null;
    let len: usize = 0;
    const ptr_opt = JS_ToCStringLen2(ctx, &len, res, 0);
    if (ptr_opt == null) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, ptr_opt);
    const trimmed = std.mem.trim(u8, unsafe { ptr_opt.?[0..len] }, " \t\n\r");
    const n = @min(trimmed.len, buf.len);
    std.mem.copyForwards(u8, buf[0..n], trimmed[0..n]);
    return n;
}

fn ioParseCssLenStr(raw: []const u8, ref_pct: f64, vw: f64, vh: f64): f64? {
    const s = std.mem.trim(u8, raw, " \t\n\r");
    if (s.len == 0) return null;
    let num_end: usize = 0;
    if (num_end < s.len && (s[num_end] == '+' || s[num_end] == '-')) num_end += 1;
    let has_digit = false;
    while (num_end < s.len && isAsciiDigit(s[num_end])) : (num_end += 1) { has_digit = true; }
    if (num_end < s.len && s[num_end] == '.') {
        num_end += 1;
        while (num_end < s.len && isAsciiDigit(s[num_end])) : (num_end += 1) { has_digit = true; }
    }
    if (has_digit && num_end < s.len && (s[num_end] == 'e' || s[num_end] == 'E')) {
        let ep = num_end + 1;
        if (ep < s.len && (s[ep] == '+' || s[ep] == '-')) ep += 1;
        let ed = false;
        while (ep < s.len && isAsciiDigit(s[ep])) : (ep += 1) { ed = true; }
        if (ed) num_end = ep;
    }
    if (!has_digit) return null;
    const v = std.fmt.parseFloat(f64, s[0..num_end]) catch return null;
    const unit = std.mem.trim(u8, s[num_end..], " \t\n\r");
    if (unit.len == 0 || eqIgnoreCase(unit, "px")) return v;
    if (eqIgnoreCase(unit, "vh")) return (v / 100.0) * vh;
    if (eqIgnoreCase(unit, "vw")) return (v / 100.0) * vw;
    if (std.mem.eql(u8, unit, "%")) return (v / 100.0) * ref_pct;
    if (eqIgnoreCase(unit, "em") || eqIgnoreCase(unit, "rem")) return v * 16.0;
    return v;
}

fn ioParseSvgLenAttr(ctx: *JSContext, el: JSValue, attr: []const u8, ref_pct: f64, vw: f64, vh: f64): f64? {
    let buf: [64]u8 = undefined;
    if (n := ioGetElemAttrLen(ctx, el, attr, buf[0..])) {
        return ioParseCssLenStr(buf[0..n], ref_pct, vw, vh);
    }
    return null;
}

fn ioParseSvgViewBox(ctx: *JSContext, svg_el: JSValue, out_vb: *[4]f64): bool {
    let buf: [128]u8 = undefined;
    const n_opt = ioGetElemAttrLen(ctx, svg_el, "viewBox", buf[0..]);
    if (n_opt == null) return false;
    const raw = buf[0..n_opt.?];
    let pos: usize = 0;
    let count: usize = 0;
    while (pos < raw.len && count < 4) {
        while (pos < raw.len && (isAsciiSpace(raw[pos]) || raw[pos] == ',')) : (pos += 1) {}
        if (pos >= raw.len) break;
        const start = pos;
        while (pos < raw.len && !isAsciiSpace(raw[pos]) && raw[pos] != ',') : (pos += 1) {}
        const v = std.fmt.parseFloat(f64, raw[start..pos]) catch return false;
        out_vb.*[count] = v;
        count += 1;
    }
    return count == 4 && out_vb.*[2] > 0.0 && out_vb.*[3] > 0.0;
}

fn ioParseTransform2DStr(raw: []const u8): IoSvgTransform2D {
    let out = IoSvgTransform2D{ tx: 0.0, ty: 0.0, sx: 1.0, sy: 1.0 };
    const s = std.mem.trim(u8, raw, " \t\n\r");
    if (s.len == 0 || eqIgnoreCase(s, "none")) return out;
    let pos: usize = 0;
    while (pos < s.len) {
        while (pos < s.len && (isAsciiSpace(s[pos]) || s[pos] == ',')) : (pos += 1) {}
        if (pos >= s.len) break;
        const name_start = pos;
        while (pos < s.len && s[pos] != '(' && !isAsciiSpace(s[pos])) : (pos += 1) {}
        const name = s[name_start..pos];
        while (pos < s.len && s[pos] != '(') : (pos += 1) {}
        if (pos >= s.len) break;
        pos += 1;
        const inner_start = pos;
        let depth: i32 = 1;
        while (pos < s.len && depth > 0) : (pos += 1) {
            if (s[pos] == '(') depth += 1 else if (s[pos] == ')') depth -= 1;
        }
        const inner_end = if (pos > inner_start && s[pos - 1] == ')') pos - 1 else pos;
        const inner = s[inner_start..inner_end];
        let args: [16][]const u8 = undefined;
        const n = ioSplitArgs(inner, &args);
        if (eqIgnoreCase(name, "translate") && n >= 1) {
            const dx = ioParseLenPx(args[0]);
            const dy = if (n >= 2) ioParseLenPx(args[1]) else 0.0;
            out.tx += dx * out.sx;
            out.ty += dy * out.sy;
        } else if (eqIgnoreCase(name, "translatex") && n >= 1) {
            out.tx += ioParseLenPx(args[0]) * out.sx;
        } else if (eqIgnoreCase(name, "translatey") && n >= 1) {
            out.ty += ioParseLenPx(args[0]) * out.sy;
        } else if (eqIgnoreCase(name, "scale") && n >= 1) {
            const sx = std.fmt.parseFloat(f64, args[0]) catch 1.0;
            const sy = if (n >= 2) (std.fmt.parseFloat(f64, args[1]) catch sx) else sx;
            out.sx *= sx;
            out.sy *= sy;
        } else if (eqIgnoreCase(name, "scalex") && n >= 1) {
            out.sx *= std.fmt.parseFloat(f64, args[0]) catch 1.0;
        } else if (eqIgnoreCase(name, "scaley") && n >= 1) {
            out.sy *= std.fmt.parseFloat(f64, args[0]) catch 1.0;
        } else if (eqIgnoreCase(name, "matrix") && n >= 6) {
            const a = std.fmt.parseFloat(f64, args[0]) catch 1.0;
            const d = std.fmt.parseFloat(f64, args[3]) catch 1.0;
            const e = std.fmt.parseFloat(f64, args[4]) catch 0.0;
            const f = std.fmt.parseFloat(f64, args[5]) catch 0.0;
            out.tx += e * out.sx;
            out.ty += f * out.sy;
            out.sx *= a;
            out.sy *= d;
        }
    }
    return out;
}

fn ioGetSvgElemTransform2D(ctx: *JSContext, el: JSValue): IoSvgTransform2D {
    let out = IoSvgTransform2D{ tx: 0.0, ty: 0.0, sx: 1.0, sy: 1.0 };
    // Check inline style.transform first (highest priority, instant after style.transform = ...)
    let got_css = false;
    const st = JS_GetPropertyStr(ctx, el, "style");
    if (!jsIsException(st) && isJsObject(st)) {
        let sbuf: [256]u8 = undefined;
        const stf = getCssPropTrimmedLower(ctx, st, "transform", sbuf[0..]);
        if (stf.len > 0 && !std.mem.eql(u8, stf, "none")) {
            out = ioParseTransform2DStr(stf);
            got_css = true;
        }
    }
    if (jsIsException(st)) clearPendingException(ctx) else JS_FreeValue(ctx, st);

    if (!got_css) {
        const cs = callGetComputedStyle(ctx, el);
        if (isJsObject(cs)) {
            let cbuf: [256]u8 = undefined;
            const ctf = getCssPropTrimmedLower(ctx, cs, "transform", cbuf[0..]);
            if (ctf.len > 0 && !std.mem.eql(u8, ctf, "none")) {
                out = ioParseTransform2DStr(ctf);
                got_css = true;
            }
        }
        JS_FreeValue(ctx, cs);
    }

    if (!got_css) {
        let abuf: [256]u8 = undefined;
        if (an := ioGetElemAttrLen(ctx, el, "transform", abuf[0..])) {
            out = ioParseTransform2DStr(abuf[0..an]);
        }
    }
    return out;
}

fn ioApplyTransform2DToBBox(bb: IoBBox2D, tf: IoSvgTransform2D): IoBBox2D {
    if (!bb.valid) return bb;
    const ax1 = bb.x1 * tf.sx + tf.tx;
    const ax2 = bb.x2 * tf.sx + tf.tx;
    const ay1 = bb.y1 * tf.sy + tf.ty;
    const ay2 = bb.y2 * tf.sy + tf.ty;
    return IoBBox2D{
        valid: true,
        x1: if (ax1 < ax2) ax1 else ax2,
        y1: if (ay1 < ay2) ay1 else ay2,
        x2: if (ax1 > ax2) ax1 else ax2,
        y2: if (ay1 > ay2) ay1 else ay2,
    };
}

fn ioUnionBBox2D(a: IoBBox2D, b: IoBBox2D): IoBBox2D {
    if (!a.valid) return b;
    if (!b.valid) return a;
    return IoBBox2D{
        valid: true,
        x1: if (a.x1 < b.x1) a.x1 else b.x1,
        y1: if (a.y1 < b.y1) a.y1 else b.y1,
        x2: if (a.x2 > b.x2) a.x2 else b.x2,
        y2: if (a.y2 > b.y2) a.y2 else b.y2,
    };
}

fn ioGetSvgStrokeHalfWidth(ctx: *JSContext, el: JSValue, vw: f64, vh: f64): f64 {
    let sbuf: [64]u8 = undefined;
    let has_stroke = false;
    if (sn := ioGetElemAttrLen(ctx, el, "stroke", sbuf[0..])) {
        const sa = sbuf[0..sn];
        if (sa.len > 0 && !eqIgnoreCase(sa, "none")) has_stroke = true;
    }
    if (!has_stroke) {
        const cs = callGetComputedStyle(ctx, el);
        if (isJsObject(cs)) {
            const sc = getCssPropTrimmedLower(ctx, cs, "stroke", sbuf[0..]);
            if (sc.len > 0 && !std.mem.eql(u8, sc, "none")) has_stroke = true;
        }
        JS_FreeValue(ctx, cs);
    }
    if (!has_stroke) return 0.0;
    if (sw := ioParseSvgLenAttr(ctx, el, "stroke-width", 100.0, vw, vh)) {
        if (sw > 0.0) return sw * 0.5;
        return 0.0;
    }
    const cs2 = callGetComputedStyle(ctx, el);
    defer JS_FreeValue(ctx, cs2);
    if (isJsObject(cs2)) {
        const sws = getCssPropTrimmedLower(ctx, cs2, "strokeWidth", sbuf[0..]);
        if (swv := ioParseCssLenStr(sws, 100.0, vw, vh)) {
            if (swv > 0.0) return swv * 0.5;
        }
    }
    return 0.0;
}

fn ioComputeSvgLocalBBox(
    ctx: *JSContext,
    el: JSValue,
    vw: f64,
    vh: f64,
    ref_w: f64,
    ref_h: f64,
    depth: u32,
    include_stroke: bool,
): IoBBox2D {
    const empty = IoBBox2D{ valid: false, x1: 0.0, y1: 0.0, x2: 0.0, y2: 0.0 };
    if (depth > 16 || !isJsObject(el)) return empty;
    let tbuf: [32]u8 = undefined;
    const tlen = ioGetLowerTagLen(ctx, el, tbuf[0..]);
    const tag = tbuf[0..tlen];

    let bb = empty;
    if (std.mem.eql(u8, tag, "rect") || std.mem.eql(u8, tag, "image") || std.mem.eql(u8, tag, "svg")) {
        const x = ioParseSvgLenAttr(ctx, el, "x", ref_w, vw, vh) ?? 0.0;
        const y = ioParseSvgLenAttr(ctx, el, "y", ref_h, vw, vh) ?? 0.0;
        const w_opt = ioParseSvgLenAttr(ctx, el, "width", ref_w, vw, vh);
        const h_opt = ioParseSvgLenAttr(ctx, el, "height", ref_h, vw, vh);
        if (w_opt != null || h_opt != null) {
            const w = w_opt ?? 0.0;
            const h = h_opt ?? 0.0;
            bb = IoBBox2D{ valid: true, x1: x, y1: y, x2: x + w, y2: y + h };
        }
    } else if (std.mem.eql(u8, tag, "circle")) {
        const cx = ioParseSvgLenAttr(ctx, el, "cx", ref_w, vw, vh) ?? 0.0;
        const cy = ioParseSvgLenAttr(ctx, el, "cy", ref_h, vw, vh) ?? 0.0;
        const r = ioParseSvgLenAttr(ctx, el, "r", ref_w, vw, vh) ?? 0.0;
        bb = IoBBox2D{ valid: true, x1: cx - r, y1: cy - r, x2: cx + r, y2: cy + r };
    } else if (std.mem.eql(u8, tag, "ellipse")) {
        const cx = ioParseSvgLenAttr(ctx, el, "cx", ref_w, vw, vh) ?? 0.0;
        const cy = ioParseSvgLenAttr(ctx, el, "cy", ref_h, vw, vh) ?? 0.0;
        const rx = ioParseSvgLenAttr(ctx, el, "rx", ref_w, vw, vh) ?? 0.0;
        const ry = ioParseSvgLenAttr(ctx, el, "ry", ref_h, vw, vh) ?? 0.0;
        bb = IoBBox2D{ valid: true, x1: cx - rx, y1: cy - ry, x2: cx + rx, y2: cy + ry };
    } else if (std.mem.eql(u8, tag, "line")) {
        const x1 = ioParseSvgLenAttr(ctx, el, "x1", ref_w, vw, vh) ?? 0.0;
        const y1 = ioParseSvgLenAttr(ctx, el, "y1", ref_h, vw, vh) ?? 0.0;
        const x2 = ioParseSvgLenAttr(ctx, el, "x2", ref_w, vw, vh) ?? 0.0;
        const y2 = ioParseSvgLenAttr(ctx, el, "y2", ref_h, vw, vh) ?? 0.0;
        bb = IoBBox2D{
            valid: true,
            x1: if (x1 < x2) x1 else x2,
            y1: if (y1 < y2) y1 else y2,
            x2: if (x1 > x2) x1 else x2,
            y2: if (y1 > y2) y1 else y2,
        };
    } else if (std.mem.eql(u8, tag, "g") || std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "clippath")) {
        const kids = JS_GetPropertyStr(ctx, el, "children");
        if (!jsIsException(kids) && isJsObject(kids)) {
            const len_f = getPropFloat(ctx, kids, "length", 0.0);
            const len: u32 = if (len_f > 0.0) u32(len_f) else 0;
            let ci: u32 = 0;
            while (ci < len) : (ci += 1) {
                const ch = JS_GetPropertyUint32(ctx, kids, ci);
                if (!jsIsException(ch) && isJsObject(ch)) {
                    let cbb = ioComputeSvgLocalBBox(ctx, ch, vw, vh, ref_w, ref_h, depth + 1, include_stroke);
                    if (cbb.valid) {
                        const ctf = ioGetSvgElemTransform2D(ctx, ch);
                        cbb = ioApplyTransform2DToBBox(cbb, ctf);
                        bb = ioUnionBBox2D(bb, cbb);
                    }
                }
                if (jsIsException(ch)) clearPendingException(ctx) else JS_FreeValue(ctx, ch);
            }
        }
        if (jsIsException(kids)) clearPendingException(ctx) else JS_FreeValue(ctx, kids);
    }

    if (bb.valid && include_stroke && !std.mem.eql(u8, tag, "g") && !std.mem.eql(u8, tag, "svg") && !std.mem.eql(u8, tag, "clippath")) {
        const sw_half = ioGetSvgStrokeHalfWidth(ctx, el, vw, vh);
        if (sw_half > 0.0) {
            bb.x1 -= sw_half;
            bb.y1 -= sw_half;
            bb.x2 += sw_half;
            bb.y2 += sw_half;
        }
    }
    return bb;
}

fn ioCallRawOrigGbr(ctx: *JSContext, el: JSValue, orig_gbr: JSValue): IoRect {
    let empty_args: [0]JSValue = [];
    const r = unsafe { JS_Call(ctx, orig_gbr, el, 0, @ptrCast(&empty_args)) };
    if (jsIsException(r)) {
        clearPendingException(ctx);
        return IoRect{ left: 0.0, top: 0.0, right: 0.0, bottom: 0.0, width: 0.0, height: 0.0 };
    }
    defer JS_FreeValue(ctx, r);
    const left = getPropFloat(ctx, r, "left", 0.0);
    const top = getPropFloat(ctx, r, "top", 0.0);
    const width = getPropFloat(ctx, r, "width", 0.0);
    const height = getPropFloat(ctx, r, "height", 0.0);
    const right = getPropFloat(ctx, r, "right", left + width);
    const bottom = getPropFloat(ctx, r, "bottom", top + height);
    return IoRect{ left: left, top: top, right: right, bottom: bottom, width: width, height: height };
}

fn ioGetSvgViewportTransform(ctx: *JSContext, svg_el: JSValue, svg_w: f64, svg_h: f64): IoSvgTransform2D {
    let vb: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    if (!ioParseSvgViewBox(ctx, svg_el, &vb)) {
        return IoSvgTransform2D{ tx: 0.0, ty: 0.0, sx: 1.0, sy: 1.0 };
    }
    let par_buf: [64]u8 = undefined;
    const par_opt = ioGetElemAttrLen(ctx, svg_el, "preserveAspectRatio", par_buf[0..]);
    if (par_opt != null && eqIgnoreCase(par_buf[0..par_opt.?], "none")) {
        const sx = svg_w / vb[2];
        const sy = svg_h / vb[3];
        return IoSvgTransform2D{ tx: -vb[0] * sx, ty: -vb[1] * sy, sx: sx, sy: sy };
    }
    const sx_raw = svg_w / vb[2];
    const sy_raw = svg_h / vb[3];
    const sc = if (sx_raw < sy_raw) sx_raw else sy_raw;
    const off_x = (svg_w - vb[2] * sc) * 0.5 - vb[0] * sc;
    const off_y = (svg_h - vb[3] * sc) * 0.5 - vb[1] * sc;
    return IoSvgTransform2D{ tx: off_x, ty: off_y, sx: sc, sy: sc };
}

fn ioComputeOuterSvgRect(ctx: *JSContext, svg_el: JSValue, orig_gbr: JSValue, vw: f64, vh: f64): IoRect {
    let sr = ioCallRawOrigGbr(ctx, svg_el, orig_gbr);
    const attr_w = ioParseSvgLenAttr(ctx, svg_el, "width", vw, vw, vh);
    const attr_h = ioParseSvgLenAttr(ctx, svg_el, "height", vh, vw, vh);
    let vb: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    const has_vb = ioParseSvgViewBox(ctx, svg_el, &vb);
    if (attr_w != null && attr_h == null && has_vb) {
        sr.width = attr_w.?;
        sr.height = sr.width * (vb[3] / vb[2]);
        sr.right = sr.left + sr.width;
        sr.bottom = sr.top + sr.height;
    } else if (attr_h != null && attr_w == null && has_vb) {
        sr.height = attr_h.?;
        sr.width = sr.height * (vb[2] / vb[3]);
        sr.right = sr.left + sr.width;
        sr.bottom = sr.top + sr.height;
    } else if (attr_w != null && attr_h != null && (sr.width <= 0.0 || sr.height <= 0.0)) {
        sr.width = attr_w.?;
        sr.height = attr_h.?;
        sr.right = sr.left + sr.width;
        sr.bottom = sr.top + sr.height;
    }

    // Compensate inline baseline offset when SVG has presentation attribute display="block"
    // that layout treated as inline.
    let disp_attr_buf: [32]u8 = undefined;
    if (da_len := ioGetElemAttrLen(ctx, svg_el, "display", disp_attr_buf[0..])) {
        if (eqIgnoreCase(disp_attr_buf[0..da_len], "block")) {
            const svg_cs = callGetComputedStyle(ctx, svg_el);
            let cs_is_inline = false;
            let mt_zero = true;
            if (isJsObject(svg_cs)) {
                let dbuf: [32]u8 = undefined;
                const d_s = getCssPropTrimmedLower(ctx, svg_cs, "display", dbuf[0..]);
                if (std.mem.eql(u8, d_s, "inline")) cs_is_inline = true;
                let mbuf: [32]u8 = undefined;
                const mt_s = getCssPropTrimmedLower(ctx, svg_cs, "marginTop", mbuf[0..]);
                if (mt_s.len > 0 && !std.mem.eql(u8, mt_s, "0px") && !std.mem.eql(u8, mt_s, "0")) {
                    mt_zero = false;
                }
            }
            JS_FreeValue(ctx, svg_cs);
            if (cs_is_inline && mt_zero) {
                const prev = JS_GetPropertyStr(ctx, svg_el, "previousElementSibling");
                if (!jsIsException(prev) && isJsObject(prev)) {
                    const pr = ioCallRawOrigGbr(ctx, prev, orig_gbr);
                    if (pr.height > 0.0 && sr.top > pr.bottom && (sr.top - pr.bottom) <= 24.0) {
                        sr.top = pr.bottom;
                        sr.bottom = sr.top + sr.height;
                    }
                }
                if (jsIsException(prev)) clearPendingException(ctx) else JS_FreeValue(ctx, prev);
            }
        }
    }
    return sr;
}

fn ioComputeSvgElementScreenRect(ctx: *JSContext, el: JSValue, include_stroke: bool, orig_gbr: JSValue): IoRect? {
    let tbuf: [32]u8 = undefined;
    const tlen = ioGetLowerTagLen(ctx, el, tbuf[0..]);
    const tag = tbuf[0..tlen];
    if (!ioIsSvgElemTag(tag)) return null;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const vw = getPropFloat(ctx, global, "innerWidth", 800.0);
    const vh = getPropFloat(ctx, global, "innerHeight", 600.0);

    // Find chain of ancestors up to outermost <svg>
    let chain: [16]JSValue = undefined;
    let chain_len: usize = 0;
    let outer_svg_idx: i32 = -1;
    let cur = JS_DupValue(ctx, el);
    while (isJsObject(cur) && chain_len < 16) {
        let cbuf: [32]u8 = undefined;
        const clen = ioGetLowerTagLen(ctx, cur, cbuf[0..]);
        const ctag = cbuf[0..clen];
        if (!ioIsSvgElemTag(ctag)) {
            JS_FreeValue(ctx, cur);
            break;
        }
        chain[chain_len] = cur;
        if (std.mem.eql(u8, ctag, "svg")) {
            outer_svg_idx = i32(chain_len);
        }
        chain_len += 1;
        const p = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (jsIsException(p)) {
            clearPendingException(ctx);
            break;
        }
        cur = p;
    }
    defer {
        let di: usize = 0;
        while (di < chain_len) : (di += 1) {
            JS_FreeValue(ctx, chain[di]);
        }
    }

    if (outer_svg_idx < 0) return null;
    const outer_svg = chain[usize(outer_svg_idx)];
    const outer_rect = ioComputeOuterSvgRect(ctx, outer_svg, orig_gbr, vw, vh);

    // If target IS the outermost <svg> itself
    if (outer_svg_idx == 0) {
        return outer_rect;
    }

    let bb = ioComputeSvgLocalBBox(ctx, el, vw, vh, outer_rect.width, outer_rect.height, 0, include_stroke);
    if (!bb.valid) return null;

    // Apply self transform, then walk ancestors up to outer_svg
    let idx: usize = 0;
    while (idx <= usize(outer_svg_idx)) : (idx += 1) {
        const node = chain[idx];
        let nbuf: [32]u8 = undefined;
        const nlen = ioGetLowerTagLen(ctx, node, nbuf[0..]);
        const ntag = nbuf[0..nlen];
        if (idx == usize(outer_svg_idx)) {
            // Apply outer <svg> viewBox transform
            const vb_tf = ioGetSvgViewportTransform(ctx, node, outer_rect.width, outer_rect.height);
            bb = ioApplyTransform2DToBBox(bb, vb_tf);
        } else {
            const tf = ioGetSvgElemTransform2D(ctx, node);
            bb = ioApplyTransform2DToBBox(bb, tf);
            if (idx > 0 && std.mem.eql(u8, ntag, "svg")) {
                // Nested <svg> ancestor: apply its viewBox + (x, y) offset
                const nw = ioParseSvgLenAttr(ctx, node, "width", outer_rect.width, vw, vh) ?? outer_rect.width;
                const nh = ioParseSvgLenAttr(ctx, node, "height", outer_rect.height, vw, vh) ?? outer_rect.height;
                const nvb_tf = ioGetSvgViewportTransform(ctx, node, nw, nh);
                bb = ioApplyTransform2DToBBox(bb, nvb_tf);
                const nx = ioParseSvgLenAttr(ctx, node, "x", outer_rect.width, vw, vh) ?? 0.0;
                const ny = ioParseSvgLenAttr(ctx, node, "y", outer_rect.height, vw, vh) ?? 0.0;
                bb.x1 += nx;
                bb.x2 += nx;
                bb.y1 += ny;
                bb.y2 += ny;
            }
        }
    }

    const left = outer_rect.left + bb.x1;
    const top = outer_rect.top + bb.y1;
    const right = outer_rect.left + bb.x2;
    const bottom = outer_rect.top + bb.y2;
    return IoRect{
        left: left,
        top: top,
        right: right,
        bottom: bottom,
        width: right - left,
        height: bottom - top,
    };
}

fn ioGetSvgClipPathRect(ctx: *JSContext, el: JSValue, target_doc: JSValue, orig_gbr: JSValue): IoRect? {
    let raw_buf: [128]u8 = undefined;
    let raw_len: usize = 0;
    if (an := ioGetElemAttrLen(ctx, el, "clip-path", raw_buf[0..])) {
        raw_len = an;
    } else {
        const cs = callGetComputedStyle(ctx, el);
        if (isJsObject(cs)) {
            const s = getCssPropTrimmedLower(ctx, cs, "clipPath", raw_buf[0..]);
            raw_len = s.len;
        }
        JS_FreeValue(ctx, cs);
    }
    const raw_slice = raw_buf[0..raw_len];
    if (raw_slice.len < 6) return null;
    const hash_idx_opt = std.mem.indexOf(u8, raw_slice, "#");
    if (hash_idx_opt == null) return null;
    const id_start = hash_idx_opt.? + 1;
    let id_end = id_start;
    while (id_end < raw_slice.len && raw_slice[id_end] != ')' && raw_slice[id_end] != '"' && raw_slice[id_end] != '\'' && !isAsciiSpace(raw_slice[id_end])) : (id_end += 1) {}
    if (id_end <= id_start) return null;
    const clip_id = raw_slice[id_start..id_end];

    const gebi = JS_GetPropertyStr(ctx, target_doc, "getElementById");
    defer JS_FreeValue(ctx, gebi);
    if (!JS_IsFunction(ctx, gebi)) return null;
    const id_v = jsNewString(ctx, clip_id);
    defer JS_FreeValue(ctx, id_v);
    let args: [1]JSValue = [id_v];
    const cp_el = unsafe { JS_Call(ctx, gebi, target_doc, 1, @ptrCast(&args)) };
    if (jsIsException(cp_el)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, cp_el);
    if (!isJsObject(cp_el)) return null;
    return ioComputeSvgElementScreenRect(ctx, cp_el, false, orig_gbr);
}

fn ioGetOrigGbrFn(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const f = JS_GetPropertyStr(ctx, global, "__capsurf_orig_el_gbr");
    if (jsIsException(f)) {
        clearPendingException(ctx);
        return jsNull();
    }
    return f;
}

fn ioSubdocParseStyleLen(ctx: *JSContext, el: JSValue, prop: [*c]const u8, ref_pct: f64, vw: f64, vh: f64): f64? {
    const st = JS_GetPropertyStr(ctx, el, "style");
    if (!jsIsException(st) && isJsObject(st)) {
        let buf: [64]u8 = undefined;
        let parsed: f64? = null;
        let has_val = false;
        {
            const sv = getCssPropTrimmedLower(ctx, st, prop, buf[0..]);
            if (sv.len > 0 && !std.mem.eql(u8, sv, "auto")) {
                parsed = ioParseCssLenStr(sv, ref_pct, vw, vh);
                has_val = true;
            }
        }
        JS_FreeValue(ctx, st);
        if (has_val) return parsed;
    } else if (jsIsException(st)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, st);
    }

    const cs = callGetComputedStyle(ctx, el);
    defer JS_FreeValue(ctx, cs);
    if (isJsObject(cs)) {
        let buf: [64]u8 = undefined;
        const cv = getCssPropTrimmedLower(ctx, cs, prop, buf[0..]);
        if (cv.len > 0 && !std.mem.eql(u8, cv, "auto")) {
            return ioParseCssLenStr(cv, ref_pct, vw, vh);
        }
    }
    return null;
}

fn ioSubdocGetBodyMargins(ctx: *JSContext, body: JSValue, vw: f64, vh: f64): [2]f64 {
    let ml: f64 = 8.0;
    let mt: f64 = 8.0;
    if (!isJsObject(body)) {
        const z: [2]f64 = [0.0, 0.0];
        return z;
    }
    if (v := ioSubdocParseStyleLen(ctx, body, "marginLeft", vw, vw, vh)) {
        ml = v;
    } else if (v2 := ioSubdocParseStyleLen(ctx, body, "margin", vw, vw, vh)) {
        ml = v2;
    }
    if (v := ioSubdocParseStyleLen(ctx, body, "marginTop", vh, vw, vh)) {
        mt = v;
    } else if (v2 := ioSubdocParseStyleLen(ctx, body, "margin", vh, vw, vh)) {
        mt = v2;
    }
    const out_m: [2]f64 = [ml, mt];
    return out_m;
}

fn ioSubdocGetScroll(ctx: *JSContext, doc_obj: JSValue): [2]f64 {
    let sx: f64 = 0.0;
    let sy: f64 = 0.0;
    const se = JS_GetPropertyStr(ctx, doc_obj, "scrollingElement");
    if (!jsIsException(se) && isJsObject(se)) {
        sx = getPropFloat(ctx, se, "_scrollLeft", 0.0);
        sy = getPropFloat(ctx, se, "_scrollTop", 0.0);
        if (sx == 0.0) sx = getPropFloat(ctx, se, "scrollLeft", 0.0);
        if (sy == 0.0) sy = getPropFloat(ctx, se, "scrollTop", 0.0);
    }
    if (jsIsException(se)) clearPendingException(ctx) else JS_FreeValue(ctx, se);
    if (sx == 0.0 && sy == 0.0) {
        const de = JS_GetPropertyStr(ctx, doc_obj, "documentElement");
        if (!jsIsException(de) && isJsObject(de)) {
            sx = getPropFloat(ctx, de, "_scrollLeft", 0.0);
            sy = getPropFloat(ctx, de, "_scrollTop", 0.0);
        }
        if (jsIsException(de)) clearPendingException(ctx) else JS_FreeValue(ctx, de);
    }
    if (sx == 0.0 && sy == 0.0) {
        const dv = JS_GetPropertyStr(ctx, doc_obj, "defaultView");
        if (!jsIsException(dv) && isJsObject(dv)) {
            sx = getPropFloat(ctx, dv, "scrollX", 0.0);
            sy = getPropFloat(ctx, dv, "scrollY", 0.0);
        }
        if (jsIsException(dv)) clearPendingException(ctx) else JS_FreeValue(ctx, dv);
    }
    const out_s: [2]f64 = [sx, sy];
    return out_s;
}

fn ioCollapseMargins(a: f64, b: f64): f64 {
    if (a >= 0.0 && b >= 0.0) return @max(a, b);
    if (a <= 0.0 && b <= 0.0) return @min(a, b);
    return a + b;
}

fn ioSubdocIsOutOfFlow(ctx: *JSContext, el: JSValue): bool {
    const cs = callGetComputedStyle(ctx, el);
    let skip = false;
    if (isJsObject(cs)) {
        let pbuf: [32]u8 = undefined;
        {
            const pos = getCssPropTrimmedLower(ctx, cs, "position", pbuf[0..]);
            if (std.mem.eql(u8, pos, "absolute") || std.mem.eql(u8, pos, "fixed")) {
                skip = true;
            }
        }
        if (!skip) {
            const disp = getCssPropTrimmedLower(ctx, cs, "display", pbuf[0..]);
            if (std.mem.eql(u8, disp, "none")) {
                skip = true;
            }
        }
    }
    JS_FreeValue(ctx, cs);
    return skip;
}

fn ioSubdocGetVertMargins(ctx: *JSContext, el: JSValue, parent_h: f64, vw: f64, vh: f64): [2]f64 {
    let mt: f64 = 0.0;
    let mb: f64 = 0.0;
    let tbuf: [32]u8 = undefined;
    const tlen = ioGetLowerTagLen(ctx, el, tbuf[0..]);
    const tag = tbuf[0..tlen];
    if (std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "figure") ||
        std.mem.eql(u8, tag, "ul") ||
        std.mem.eql(u8, tag, "ol") ||
        std.mem.eql(u8, tag, "dl") ||
        std.mem.eql(u8, tag, "pre")) {
        mt = 16.0;
        mb = 16.0;
    }
    const mt_opt = ioSubdocParseStyleLen(ctx, el, "marginTop", parent_h, vw, vh);
    const mb_opt = ioSubdocParseStyleLen(ctx, el, "marginBottom", parent_h, vw, vh);
    let m_sh: f64? = null;
    if (mt_opt == null || mb_opt == null) {
        m_sh = ioSubdocParseStyleLen(ctx, el, "margin", parent_h, vw, vh);
    }
    if (v := mt_opt) {
        mt = v;
    } else if (v2 := m_sh) {
        mt = v2;
    }
    if (v := mb_opt) {
        mb = v;
    } else if (v2 := m_sh) {
        mb = v2;
    }
    const out_m: [2]f64 = [mt, mb];
    return out_m;
}

fn ioSubdocGetLineHeight(ctx: *JSContext, el: JSValue, vw: f64, vh: f64): f64 {
    const fs = ioSubdocParseStyleLen(ctx, el, "fontSize", 16.0, vw, vh) ?? 16.0;
    if (lh := ioSubdocParseStyleLen(ctx, el, "lineHeight", fs, vw, vh)) {
        if (lh > 0.0) return lh;
    }
    return fs * 1.2;
}

fn ioSubdocMeasureElemHeight(ctx: *JSContext, el: JSValue, parent_w: f64, parent_h: f64, vw: f64, vh: f64, depth: u32): f64 {
    if (depth > 8 || !isJsObject(el)) return 0.0;
    if (ioSubdocIsOutOfFlow(ctx, el)) return 0.0;
    if (h := ioSubdocParseStyleLen(ctx, el, "height", parent_h, vw, vh)) {
        return h;
    }
    let sum: f64 = 0.0;
    let prev_mb: f64 = 0.0;
    let child_count: u32 = 0;
    const kids = JS_GetPropertyStr(ctx, el, "children");
    if (!jsIsException(kids) && isJsObject(kids)) {
        const len_f = getPropFloat(ctx, kids, "length", 0.0);
        const len: u32 = if (len_f > 0.0) u32(len_f) else 0;
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, kids, i);
            if (!jsIsException(ch) && isJsObject(ch)) {
                if (!ioSubdocIsOutOfFlow(ctx, ch)) {
                    const cm = ioSubdocGetVertMargins(ctx, ch, parent_h, vw, vh);
                    const ch_h = ioSubdocMeasureElemHeight(ctx, ch, parent_w, parent_h, vw, vh, depth + 1);
                    if (child_count == 0) {
                        sum += ch_h;
                    } else {
                        sum += ioCollapseMargins(prev_mb, cm[0]) + ch_h;
                    }
                    prev_mb = cm[1];
                    child_count += 1;
                }
            }
            if (jsIsException(ch)) clearPendingException(ctx) else JS_FreeValue(ctx, ch);
        }
    }
    if (jsIsException(kids)) clearPendingException(ctx) else JS_FreeValue(ctx, kids);
    if (child_count == 0) {
        let tbuf: [32]u8 = undefined;
        const tlen = ioGetLowerTagLen(ctx, el, tbuf[0..]);
        if (std.mem.eql(u8, tbuf[0..tlen], "p")) {
            let txt_buf: [64]u8 = undefined;
            if (getCssPropTrimmedLower(ctx, el, "textContent", txt_buf[0..]).len > 0) {
                return ioSubdocGetLineHeight(ctx, el, vw, vh);
            }
        }
    }
    return sum;
}

fn ioApplyAncestorCssTransform(ctx: *JSContext, el: JSValue, de: JSValue, rect: IoRect): IoRect {
    const dbg = std.c.getenv("WPT_DEBUG_SUBDOC_TF") != null;
    let sx: f64 = 1.0;
    let sy: f64 = 1.0;
    let tx: f64 = 0.0;
    let ty: f64 = 0.0;
    let any_tf = false;

    let cur = JS_DupValue(ctx, el);
    let depth: u32 = 0;
    while (isJsObject(cur) && depth < 32) : (depth += 1) {
        let tf = IoSvgTransform2D{ tx: 0.0, ty: 0.0, sx: 1.0, sy: 1.0 };
        let got_tf = false;
        let sbuf: [256]u8 = undefined;
        let stf: []const u8 = "";
        const st = JS_GetPropertyStr(ctx, cur, "style");
        if (!jsIsException(st) && isJsObject(st)) {
            stf = getCssPropTrimmedLower(ctx, st, "transform", sbuf[0..]);
            if (stf.len > 0 && !std.mem.eql(u8, stf, "none") && !std.mem.eql(u8, stf, "undefined") && std.mem.indexOfScalar(u8, stf, '(') != null) {
                tf = ioParseTransform2DStr(stf);
                got_tf = true;
            }
        }
        if (jsIsException(st)) clearPendingException(ctx) else JS_FreeValue(ctx, st);

        const is_de = isJsObject(de) && sameJsObject(cur, de);
        if (dbg) {
            let tbuf: [64]u8 = undefined;
            const tag = getCssPropTrimmedLower(ctx, cur, "tagName", tbuf[0..]);
            std.debug.print("[SUBDOC_TF] depth={} is_de={} tag={s} stf={s} got_tf={} tf_sx={d} tf_sy={d}\n", .{ depth, is_de, tag, stf, got_tf, tf.sx, tf.sy });
        }

        if (got_tf) {
            any_tf = true;
            tx = tx * tf.sx + tf.tx;
            ty = ty * tf.sy + tf.ty;
            sx *= tf.sx;
            sy *= tf.sy;
        }

        if (is_de) break;
        const par = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (jsIsException(par)) {
            clearPendingException(ctx);
            break;
        }
        if (!isJsObject(par) || sameJsObject(cur, par)) {
            JS_FreeValue(ctx, par);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = par;
    }
    JS_FreeValue(ctx, cur);

    if (!any_tf) {
        if (dbg) {
            std.debug.print("[SUBDOC_TF] done any_tf=false out_sx={d} out_sy={d} width={d} -> {d}\n", .{ sx, sy, rect.width, rect.width });
        }
        return rect;
    }
    const nw = rect.width * @abs(sx);
    const nh = rect.height * @abs(sy);
    const nl = rect.left * sx + tx;
    const nt = rect.top * sy + ty;
    if (dbg) {
        std.debug.print("[SUBDOC_TF] done any_tf=true out_sx={d} out_sy={d} width={d} -> {d}\n", .{ sx, sy, rect.width, nw });
    }
    return IoRect{ left: nl, top: nt, right: nl + nw, bottom: nt + nh, width: nw, height: nh };
}

fn ioComputeSubdocElementRect(ctx: *JSContext, el: JSValue, owner_doc: JSValue): IoRect {
    const vp = getDocViewportRect(ctx, owner_doc, 300.0, 150.0);
    const fw = vp.width;
    const fh = vp.height;

    const de = JS_GetPropertyStr(ctx, owner_doc, "documentElement");
    defer JS_FreeValue(ctx, de);
    if (isJsObject(de) && sameJsObject(el, de)) {
        return ioApplyAncestorCssTransform(ctx, el, de, IoRect{ left: 0.0, top: 0.0, right: fw, bottom: fh, width: fw, height: fh });
    }

    const body = JS_GetPropertyStr(ctx, owner_doc, "body");
    defer JS_FreeValue(ctx, body);
    const bm = ioSubdocGetBodyMargins(ctx, body, fw, fh);
    const sc = ioSubdocGetScroll(ctx, owner_doc);

    if (isJsObject(body) && sameJsObject(el, body)) {
        const bw = ioSubdocParseStyleLen(ctx, body, "width", fw, fw, fh) ?? @max(0.0, fw - bm[0] * 2.0);
        const bh = ioSubdocParseStyleLen(ctx, body, "height", fh, fw, fh) ?? ioSubdocMeasureElemHeight(ctx, body, bw, fh, fw, fh, 0);
        const l = bm[0] - sc[0];
        const t = bm[1] - sc[1];
        return ioApplyAncestorCssTransform(ctx, el, de, IoRect{ left: l, top: t, right: l + bw, bottom: t + bh, width: bw, height: bh });
    }

    // Check position of target
    let is_abs = false;
    let is_fixed = false;
    let is_inline_disp = false;
    const cs = callGetComputedStyle(ctx, el);
    if (isJsObject(cs)) {
        let pbuf: [32]u8 = undefined;
        {
            const pos = getCssPropTrimmedLower(ctx, cs, "position", pbuf[0..]);
            if (std.mem.eql(u8, pos, "absolute")) is_abs = true
            else if (std.mem.eql(u8, pos, "fixed")) is_fixed = true;
        }
        {
            const disp = getCssPropTrimmedLower(ctx, cs, "display", pbuf[0..]);
            if (std.mem.eql(u8, disp, "inline")) is_inline_disp = true;
        }
    }
    JS_FreeValue(ctx, cs);

    const body_w = if (isJsObject(body)) (ioSubdocParseStyleLen(ctx, body, "width", fw, fw, fh) ?? @max(0.0, fw - bm[0] * 2.0)) else fw;
    const body_h = if (isJsObject(body)) (ioSubdocParseStyleLen(ctx, body, "height", fh, fw, fh) ?? fh) else fh;

    let is_inline_fallback_obj = false;
    let is_inline_fallback_auto_h = false;
    let is_iframe_el = false;
    {
        let tbuf: [32]u8 = undefined;
        const tlen = ioGetLowerTagLen(ctx, el, tbuf[0..]);
        const tag = tbuf[0..tlen];
        if (std.mem.eql(u8, tag, "iframe")) {
            is_iframe_el = true;
        } else if (std.mem.eql(u8, tag, "object")) {
            const st_obj = JS_GetPropertyStr(ctx, el, "style");
            if (!jsIsException(st_obj) && isJsObject(st_obj)) {
                let sd_inline = false;
                let sd_empty = false;
                let sw_empty_or_auto = false;
                let sh_empty_or_auto = false;
                {
                    let dbuf: [32]u8 = undefined;
                    const sd = getCssPropTrimmedLower(ctx, st_obj, "display", dbuf[0..]);
                    sd_inline = std.mem.eql(u8, sd, "inline");
                    sd_empty = sd.len == 0;
                }
                {
                    let wbuf: [32]u8 = undefined;
                    const sw = getCssPropTrimmedLower(ctx, st_obj, "width", wbuf[0..]);
                    sw_empty_or_auto = sw.len == 0 || std.mem.eql(u8, sw, "auto");
                }
                {
                    let hbuf: [32]u8 = undefined;
                    const sh = getCssPropTrimmedLower(ctx, st_obj, "height", hbuf[0..]);
                    sh_empty_or_auto = sh.len == 0 || std.mem.eql(u8, sh, "auto");
                }
                const eff_inline = sd_inline || (sd_empty && is_inline_disp);
                if (eff_inline && sw_empty_or_auto) {
                    is_inline_fallback_obj = true;
                    if (sh_empty_or_auto) {
                        is_inline_fallback_auto_h = true;
                    }
                }
            }
            if (jsIsException(st_obj)) clearPendingException(ctx) else JS_FreeValue(ctx, st_obj);
        }
    }
    const w_opt: f64? = if (is_inline_fallback_obj)
        0.0
    else if (is_iframe_el)
        (ioSubdocParseStyleLen(ctx, el, "width", body_w, fw, fh) ?? ioParseSvgLenAttr(ctx, el, "width", body_w, fw, fh))
    else
        ioSubdocParseStyleLen(ctx, el, "width", body_w, fw, fh);
    const w = w_opt ?? (if (is_iframe_el) 300.0 else body_w);
    const h = if (is_inline_fallback_auto_h)
        ioSubdocMeasureElemHeight(ctx, el, body_w, body_h, fw, fh, 0)
    else if (is_iframe_el)
        (ioSubdocParseStyleLen(ctx, el, "height", body_h, fw, fh) ?? ioParseSvgLenAttr(ctx, el, "height", body_h, fw, fh) ?? 150.0)
    else
        (ioSubdocParseStyleLen(ctx, el, "height", body_h, fw, fh) ?? ioSubdocMeasureElemHeight(ctx, el, body_w, body_h, fw, fh, 0));

    if (is_fixed || is_abs) {
        const left_opt = ioSubdocParseStyleLen(ctx, el, "left", fw, fw, fh);
        const right_opt = ioSubdocParseStyleLen(ctx, el, "right", fw, fw, fh);
        let ax: f64 = bm[0];
        if (lv := left_opt) {
            ax = lv;
        } else if (rv := right_opt) {
            ax = fw - rv - w;
        }
        const top_opt = ioSubdocParseStyleLen(ctx, el, "top", fh, fw, fh);
        const bottom_opt = ioSubdocParseStyleLen(ctx, el, "bottom", fh, fw, fh);
        let ay: f64 = bm[1];
        if (tv := top_opt) {
            ay = tv;
        } else if (bv := bottom_opt) {
            ay = fh - bv - h;
        }
        const l = if (is_fixed) ax else ax - sc[0];
        const t = if (is_fixed) ay else ay - sc[1];
        return ioApplyAncestorCssTransform(ctx, el, de, IoRect{ left: l, top: t, right: l + w, bottom: t + h, width: w, height: h });
    }

    // Walk up from el to body accumulating preceding sibling heights & collapsed margins
    let acc_x: f64 = bm[0];
    let acc_y: f64 = 0.0;
    let cur = JS_DupValue(ctx, el);
    let depth: u32 = 0;
    while (isJsObject(cur) && depth < 32) : (depth += 1) {
        if (isJsObject(body) && sameJsObject(cur, body)) break;
        if (isJsObject(de) && sameJsObject(cur, de)) break;
        const ml = ioSubdocParseStyleLen(ctx, cur, "marginLeft", body_w, fw, fh) ?? 0.0;
        const cur_vm = ioSubdocGetVertMargins(ctx, cur, body_h, fw, fh);
        acc_x += ml;
        let pending_mt: f64 = cur_vm[0];

        let prev = JS_GetPropertyStr(ctx, cur, "previousElementSibling");
        let sib_guard: u32 = 0;
        while (!jsIsException(prev) && isJsObject(prev) && sib_guard < 256) : (sib_guard += 1) {
            if (!ioSubdocIsOutOfFlow(ctx, prev)) {
                const pm = ioSubdocGetVertMargins(ctx, prev, body_h, fw, fh);
                const ph = ioSubdocMeasureElemHeight(ctx, prev, body_w, body_h, fw, fh, 0);
                acc_y += ioCollapseMargins(pm[1], pending_mt) + ph;
                pending_mt = pm[0];
            }
            const np = JS_GetPropertyStr(ctx, prev, "previousElementSibling");
            JS_FreeValue(ctx, prev);
            prev = np;
        }
        if (jsIsException(prev)) clearPendingException(ctx) else JS_FreeValue(ctx, prev);

        const par = JS_GetPropertyStr(ctx, cur, "parentElement");
        JS_FreeValue(ctx, cur);
        if (jsIsException(par)) {
            clearPendingException(ctx);
            acc_y += pending_mt;
            cur = jsNull();
        } else {
            const par_is_body = isJsObject(par) && isJsObject(body) && sameJsObject(par, body);
            const par_is_de = isJsObject(par) && isJsObject(de) && sameJsObject(par, de);
            if (par_is_body) {
                acc_y += ioCollapseMargins(bm[1], pending_mt);
            } else {
                acc_y += pending_mt;
                if (isJsObject(par) && !par_is_de) {
                    acc_x -= getPropFloat(ctx, par, "_scrollLeft", 0.0);
                    acc_y -= getPropFloat(ctx, par, "_scrollTop", 0.0);
                }
            }
            cur = par;
        }
    }
    JS_FreeValue(ctx, cur);

    const l = acc_x - sc[0];
    const t = acc_y - sc[1];
    return ioApplyAncestorCssTransform(ctx, el, de, IoRect{ left: l, top: t, right: l + w, bottom: t + h, width: w, height: h });
}

@c fn qjs_obs_get_bounding_client_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const orig_gbr = ioGetOrigGbrFn(ctx);
    defer JS_FreeValue(ctx, orig_gbr);
    if (!JS_IsFunction(ctx, orig_gbr)) {
        return makeDOMRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);
    }

    // 1. Inner SVG graphics element (including nested <svg>) fast check
    //    (preserve outer <svg> CSS/transform via orig_gbr)
    let tbuf: [32]u8 = undefined;
    const tlen = ioGetLowerTagLen(ctx, this_val, tbuf[0..]);
    const tag = tbuf[0..tlen];
    let is_inner_svg = ioIsSvgElemTag(tag);
    if (is_inner_svg && std.mem.eql(u8, tag, "svg")) {
        is_inner_svg = false;
        const pe = JS_GetPropertyStr(ctx, this_val, "parentElement");
        if (!jsIsException(pe) && isJsObject(pe)) {
            let pbuf: [32]u8 = undefined;
            const plen = ioGetLowerTagLen(ctx, pe, pbuf[0..]);
            if (ioIsSvgElemTag(pbuf[0..plen])) {
                is_inner_svg = true;
            }
        }
        if (jsIsException(pe)) clearPendingException(ctx) else JS_FreeValue(ctx, pe);
    }
    if (is_inner_svg) {
        const conn_v = JS_GetPropertyStr(ctx, this_val, "isConnected");
        const is_conn = !jsIsException(conn_v) && jsToBool(ctx, conn_v);
        if (jsIsException(conn_v)) clearPendingException(ctx) else JS_FreeValue(ctx, conn_v);
        if (is_conn) {
            if (!g_io_in_boxless && isIoNodeBoxless(ctx, this_val)) {
                return makeDOMRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);
            }
            if (sr := ioComputeSvgElementScreenRect(ctx, this_val, false, orig_gbr)) {
                return makeDOMRectReadOnly(ctx, sr.left, sr.top, sr.width, sr.height);
            }
        }
    }

    // 2. Sub-document (iframe / popup) element check
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const main_doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, main_doc);
    const od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    const is_subdoc = !jsIsException(od) && isJsObject(od) && isJsObject(main_doc) && !sameJsObject(od, main_doc);
    if (is_subdoc) {
        const dv = JS_GetPropertyStr(ctx, od, "defaultView");
        const has_view = !jsIsException(dv) && isJsObject(dv);
        if (jsIsException(dv)) clearPendingException(ctx) else JS_FreeValue(ctx, dv);
        const conn_v = JS_GetPropertyStr(ctx, this_val, "isConnected");
        const is_conn = !jsIsException(conn_v) && jsToBool(ctx, conn_v);
        if (jsIsException(conn_v)) clearPendingException(ctx) else JS_FreeValue(ctx, conn_v);
        if (!has_view || !is_conn || (!g_io_in_boxless && isIoNodeBoxless(ctx, this_val))) {
            JS_FreeValue(ctx, od);
            return makeDOMRectReadOnly(ctx, 0.0, 0.0, 0.0, 0.0);
        }
        const sr = ioComputeSubdocElementRect(ctx, this_val, od);
        JS_FreeValue(ctx, od);
        return makeDOMRectReadOnly(ctx, sr.left, sr.top, sr.width, sr.height);
    }
    if (jsIsException(od)) clearPendingException(ctx) else JS_FreeValue(ctx, od);

    // 3. Default main-document path via orig_gbr
    let empty_args: [0]JSValue = [];
    const res = unsafe { JS_Call(ctx, orig_gbr, this_val, 0, @ptrCast(&empty_args)) };
    if (jsIsException(res) || !isJsObject(res)) return res;

    // Compensate dom_binding.cp pre-added win_x/win_y for main-doc native position:fixed elements
    const win_x = getPropFloat(ctx, global, "scrollX", 0.0);
    const win_y = getPropFloat(ctx, global, "scrollY", 0.0);
    if (win_x != 0.0 || win_y != 0.0) {
        const nid_v = JS_GetPropertyStr(ctx, this_val, "_nid");
        const has_nid = !jsIsException(nid_v) && toFiniteFloat(ctx, nid_v, 0.0) > 0.0;
        if (jsIsException(nid_v)) clearPendingException(ctx) else JS_FreeValue(ctx, nid_v);
        if (has_nid) {
            const cs = callGetComputedStyle(ctx, this_val);
            let is_fixed = false;
            if (isJsObject(cs)) {
                let pbuf: [24]u8 = undefined;
                const pos = getCssPropTrimmedLower(ctx, cs, "position", pbuf[0..]);
                is_fixed = std.mem.eql(u8, pos, "fixed");
            }
            JS_FreeValue(ctx, cs);
            if (is_fixed) {
                const cb = getContainingBlockParent(ctx, this_val);
                const has_cb = isJsObject(cb);
                JS_FreeValue(ctx, cb);
                if (!has_cb) {
                    const vw = getPropFloat(ctx, global, "innerWidth", 800.0);
                    const vh = getPropFloat(ctx, global, "innerHeight", 600.0);
                    let max_sx: f64 = win_x;
                    let max_sy: f64 = win_y;
                    if (isJsObject(main_doc)) {
                        const de = JS_GetPropertyStr(ctx, main_doc, "documentElement");
                        if (!jsIsException(de) && isJsObject(de)) {
                            const sw = getPropFloat(ctx, de, "scrollWidth", 0.0);
                            const sh = getPropFloat(ctx, de, "scrollHeight", 0.0);
                            if (sw > vw) max_sx = @min(win_x, sw - vw);
                            if (sh > vh) max_sy = @min(win_y, sh - vh);
                        }
                        if (jsIsException(de)) clearPendingException(ctx) else JS_FreeValue(ctx, de);
                    }
                    const rx = getPropFloat(ctx, res, "left", 0.0) - max_sx;
                    const ry = getPropFloat(ctx, res, "top", 0.0) - max_sy;
                    const rw = getPropFloat(ctx, res, "width", 0.0);
                    const rh = getPropFloat(ctx, res, "height", 0.0);
                    JS_FreeValue(ctx, res);
                    return makeDOMRectReadOnly(ctx, rx, ry, rw, rh);
                }
            }
        }
    }
    return res;
}

// 4x4 column-major matrix for CSS transform projection across iframes
struct IoMat4 {
    m: [16]f64;
}

fn ioMat4Identity(): IoMat4 {
    return IoMat4{
        m: [
            1.0, 0.0, 0.0, 0.0,
            0.0, 1.0, 0.0, 0.0,
            0.0, 0.0, 1.0, 0.0,
            0.0, 0.0, 0.0, 1.0,
        ],
    };
}

fn ioMat4Mul(a: IoMat4, b: IoMat4): IoMat4 {
    let out = IoMat4{ m: [0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0] };
    let col: usize = 0;
    while (col < 4) : (col += 1) {
        let row: usize = 0;
        while (row < 4) : (row += 1) {
            let sum: f64 = 0.0;
            let k: usize = 0;
            while (k < 4) : (k += 1) {
                sum += a.m[k * 4 + row] * b.m[col * 4 + k];
            }
            out.m[col * 4 + row] = sum;
        }
    }
    return out;
}

fn ioParseAngleRad(tok: []const u8): f64 {
    const t = std.mem.trim(u8, tok, " \t\n\r");
    if (t.len == 0) return 0.0;
    let num_end: usize = 0;
    if (num_end < t.len && (t[num_end] == '+' || t[num_end] == '-')) num_end += 1;
    while (num_end < t.len && (isAsciiDigit(t[num_end]) || t[num_end] == '.' || t[num_end] == 'e' || t[num_end] == 'E' ||
        ((t[num_end] == '+' || t[num_end] == '-') && num_end > 0 && (t[num_end - 1] == 'e' || t[num_end - 1] == 'E')))) : (num_end += 1) {}
    if (num_end == 0) return 0.0;
    const val = std.fmt.parseFloat(f64, t[0..num_end]) catch 0.0;
    const unit = std.mem.trim(u8, t[num_end..], " \t\n\r");
    if (eqIgnoreCase(unit, "rad")) return val;
    if (eqIgnoreCase(unit, "grad")) return val * (std.math.pi / 200.0);
    if (eqIgnoreCase(unit, "turn")) return val * (2.0 * std.math.pi);
    return val * (std.math.pi / 180.0);
}

fn ioParseLenPx(tok: []const u8): f64 {
    const t = std.mem.trim(u8, tok, " \t\n\r");
    if (t.len == 0) return 0.0;
    let num_end: usize = 0;
    if (num_end < t.len && (t[num_end] == '+' || t[num_end] == '-')) num_end += 1;
    while (num_end < t.len && (isAsciiDigit(t[num_end]) || t[num_end] == '.' || t[num_end] == 'e' || t[num_end] == 'E' ||
        ((t[num_end] == '+' || t[num_end] == '-') && num_end > 0 && (t[num_end - 1] == 'e' || t[num_end - 1] == 'E')))) : (num_end += 1) {}
    if (num_end == 0) return 0.0;
    return std.fmt.parseFloat(f64, t[0..num_end]) catch 0.0;
}

fn ioSplitArgs(inner: []const u8, out: *[16][]const u8): usize {
    let count: usize = 0;
    let pos: usize = 0;
    while (pos < inner.len && count < 16) {
        while (pos < inner.len && (isAsciiSpace(inner[pos]) || inner[pos] == ',')) : (pos += 1) {}
        if (pos >= inner.len) break;
        const start = pos;
        while (pos < inner.len && inner[pos] != ',' && !isAsciiSpace(inner[pos])) : (pos += 1) {}
        out.*[count] = inner[start..pos];
        count += 1;
    }
    return count;
}

fn parseCssTransform4x4(raw: []const u8, out_mat: *IoMat4): bool {
    const s = std.mem.trim(u8, raw, " \t\n\r");
    if (s.len == 0 || eqIgnoreCase(s, "none")) return false;
    let mat = ioMat4Identity();
    let parsed_any = false;
    let pos: usize = 0;
    while (pos < s.len) {
        while (pos < s.len && isAsciiSpace(s[pos])) : (pos += 1) {}
        if (pos >= s.len) break;
        const fn_start = pos;
        while (pos < s.len && s[pos] != '(' && !isAsciiSpace(s[pos])) : (pos += 1) {}
        const fn_name = s[fn_start..pos];
        while (pos < s.len && s[pos] != '(') : (pos += 1) {}
        if (pos >= s.len) break;
        pos += 1; // skip '('
        const arg_start = pos;
        let depth: usize = 1;
        while (pos < s.len && depth > 0) : (pos += 1) {
            if (s[pos] == '(') depth += 1 else if (s[pos] == ')') depth -= 1;
        }
        const arg_end = if (depth == 0) pos - 1 else pos;
        const inner = s[arg_start..arg_end];
        let args: [16][]const u8 = undefined;
        const argc = ioSplitArgs(inner, &args);

        let cur = ioMat4Identity();
        if (eqIgnoreCase(fn_name, "matrix3d") && argc >= 16) {
            let k: usize = 0;
            while (k < 16) : (k += 1) {
                cur.m[k] = ioParseLenPx(args[k]);
            }
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "matrix") && argc >= 6) {
            cur.m[0] = ioParseLenPx(args[0]);
            cur.m[1] = ioParseLenPx(args[1]);
            cur.m[4] = ioParseLenPx(args[2]);
            cur.m[5] = ioParseLenPx(args[3]);
            cur.m[12] = ioParseLenPx(args[4]);
            cur.m[13] = ioParseLenPx(args[5]);
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "perspective") && argc >= 1) {
            const d = ioParseLenPx(args[0]);
            if (d > 0.0) {
                cur.m[11] = -1.0 / d;
            }
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "rotatex") && argc >= 1) {
            const a = ioParseAngleRad(args[0]);
            const cs_val = @cos(a);
            const sn = @sin(a);
            cur.m[5] = cs_val;
            cur.m[6] = sn;
            cur.m[9] = -sn;
            cur.m[10] = cs_val;
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "rotatey") && argc >= 1) {
            const a = ioParseAngleRad(args[0]);
            const cs_val = @cos(a);
            const sn = @sin(a);
            cur.m[0] = cs_val;
            cur.m[2] = -sn;
            cur.m[8] = sn;
            cur.m[10] = cs_val;
            parsed_any = true;
        } else if ((eqIgnoreCase(fn_name, "rotatez") || eqIgnoreCase(fn_name, "rotate")) && argc >= 1) {
            const a = ioParseAngleRad(args[0]);
            const cs_val = @cos(a);
            const sn = @sin(a);
            cur.m[0] = cs_val;
            cur.m[1] = sn;
            cur.m[4] = -sn;
            cur.m[5] = cs_val;
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "translatex") && argc >= 1) {
            cur.m[12] = ioParseLenPx(args[0]);
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "translatey") && argc >= 1) {
            cur.m[13] = ioParseLenPx(args[0]);
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "translatez") && argc >= 1) {
            cur.m[14] = ioParseLenPx(args[0]);
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "translate") && argc >= 1) {
            cur.m[12] = ioParseLenPx(args[0]);
            if (argc >= 2) cur.m[13] = ioParseLenPx(args[1]);
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "translate3d") && argc >= 3) {
            cur.m[12] = ioParseLenPx(args[0]);
            cur.m[13] = ioParseLenPx(args[1]);
            cur.m[14] = ioParseLenPx(args[2]);
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "scale") && argc >= 1) {
            const sx = ioParseLenPx(args[0]);
            const sy = if (argc >= 2) ioParseLenPx(args[1]) else sx;
            cur.m[0] = sx;
            cur.m[5] = sy;
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "scalex") && argc >= 1) {
            cur.m[0] = ioParseLenPx(args[0]);
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "scaley") && argc >= 1) {
            cur.m[5] = ioParseLenPx(args[0]);
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "scale3d") && argc >= 3) {
            cur.m[0] = ioParseLenPx(args[0]);
            cur.m[5] = ioParseLenPx(args[1]);
            cur.m[10] = ioParseLenPx(args[2]);
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "skew") && argc >= 1) {
            cur.m[4] = @tan(ioParseAngleRad(args[0]));
            if (argc >= 2) cur.m[1] = @tan(ioParseAngleRad(args[1]));
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "skewx") && argc >= 1) {
            cur.m[4] = @tan(ioParseAngleRad(args[0]));
            parsed_any = true;
        } else if (eqIgnoreCase(fn_name, "skewy") && argc >= 1) {
            cur.m[1] = @tan(ioParseAngleRad(args[0]));
            parsed_any = true;
        }
        mat = ioMat4Mul(mat, cur);
    }
    if (!parsed_any) return false;
    out_mat.* = mat;
    return true;
}

fn ioMat4ProjectPoint(mat: IoMat4, x: f64, y: f64, out_x: *f64, out_y: *f64): bool {
    const px = mat.m[0] * x + mat.m[4] * y + mat.m[12];
    const py = mat.m[1] * x + mat.m[5] * y + mat.m[13];
    const pw = mat.m[3] * x + mat.m[7] * y + mat.m[15];
    if (pw <= 1.0e-6) return false;
    out_x.* = px / pw;
    out_y.* = py / pw;
    return true;
}

struct IoVec4 {
    x: f64;
    y: f64;
    z: f64;
    w: f64;
}

fn projectRectThroughIframeTransform(
    mat: IoMat4,
    local_rect: IoRect,
    frame_w: f64,
    frame_h: f64,
    fe_rect: IoRect,
): IoRect? {
    const ox = frame_w * 0.5;
    const oy = frame_h * 0.5;

    // Project the 4 corners of the iframe itself to check if any corner is behind the camera
    const fx: [4]f64 = [-ox, frame_w - ox, frame_w - ox, -ox];
    const fy: [4]f64 = [-oy, -oy, frame_h - oy, frame_h - oy];
    let all_frame_in_front = true;
    let fmin_x: f64 = 1.0e30;
    let fmax_x: f64 = -1.0e30;
    let fmin_y: f64 = 1.0e30;
    let fmax_y: f64 = -1.0e30;
    let fpx: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    let fpy: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    let fi: usize = 0;
    while (fi < 4) : (fi += 1) {
        if (!ioMat4ProjectPoint(mat, fx[fi], fy[fi], &fpx[fi], &fpy[fi])) {
            all_frame_in_front = false;
            break;
        }
        if (fpx[fi] < fmin_x) fmin_x = fpx[fi];
        if (fpx[fi] > fmax_x) fmax_x = fpx[fi];
        if (fpy[fi] < fmin_y) fmin_y = fpy[fi];
        if (fpy[fi] > fmax_y) fmax_y = fpy[fi];
    }

    const lx: [4]f64 = [local_rect.left - ox, local_rect.right - ox, local_rect.right - ox, local_rect.left - ox];
    const ly: [4]f64 = [local_rect.top - oy, local_rect.top - oy, local_rect.bottom - oy, local_rect.bottom - oy];

    if (all_frame_in_front) {
        const f_cross1 = (fpx[1] - fpx[0]) * (fpy[2] - fpy[0]) - (fpy[1] - fpy[0]) * (fpx[2] - fpx[0]);
        const f_cross2 = (fpx[2] - fpx[0]) * (fpy[3] - fpy[0]) - (fpy[2] - fpy[0]) * (fpx[3] - fpx[0]);
        const f_area = 0.5 * @abs(f_cross1 + f_cross2);
        if (f_area < 1.0e-3) return null;

        let min_x: f64 = 1.0e30;
        let max_x: f64 = -1.0e30;
        let min_y: f64 = 1.0e30;
        let max_y: f64 = -1.0e30;
        let ppx: [4]f64 = [0.0, 0.0, 0.0, 0.0];
        let ppy: [4]f64 = [0.0, 0.0, 0.0, 0.0];
        let i: usize = 0;
        while (i < 4) : (i += 1) {
            if (!ioMat4ProjectPoint(mat, lx[i], ly[i], &ppx[i], &ppy[i])) return null;
            if (ppx[i] < min_x) min_x = ppx[i];
            if (ppx[i] > max_x) max_x = ppx[i];
            if (ppy[i] < min_y) min_y = ppy[i];
            if (ppy[i] > max_y) max_y = ppy[i];
        }

        const fe_cx = fe_rect.left + fe_rect.width * 0.5;
        const fe_cy = fe_rect.top + fe_rect.height * 0.5;
        const proj_cx = (fmin_x + fmax_x) * 0.5;
        const proj_cy = (fmin_y + fmax_y) * 0.5;

        const out_left = fe_cx + (min_x - proj_cx);
        const out_right = fe_cx + (max_x - proj_cx);
        const out_top = fe_cy + (min_y - proj_cy);
        const out_bottom = fe_cy + (max_y - proj_cy);
        return IoRect{
            left: out_left,
            top: out_top,
            right: out_right,
            bottom: out_bottom,
            width: if (out_right > out_left) out_right - out_left else 0.0,
            height: if (out_bottom > out_top) out_bottom - out_top else 0.0,
        };
    }

    // Perspective near-plane clipping (w >= 1e-3) for 3D transforms crossing w = 0
    const w_eps: f64 = 1.0e-3;
    let v_in: [4]IoVec4 = undefined;
    let vi: usize = 0;
    while (vi < 4) : (vi += 1) {
        const vx = lx[vi];
        const vy = ly[vi];
        v_in[vi] = IoVec4{
            x: mat.m[0] * vx + mat.m[4] * vy + mat.m[12],
            y: mat.m[1] * vx + mat.m[5] * vy + mat.m[13],
            z: mat.m[2] * vx + mat.m[6] * vy + mat.m[14],
            w: mat.m[3] * vx + mat.m[7] * vy + mat.m[15],
        };
    }
    let v_out: [8]IoVec4 = undefined;
    let out_len: usize = 0;
    let ei: usize = 0;
    while (ei < 4) : (ei += 1) {
        const a = v_in[ei];
        const b = v_in[(ei + 1) % 4];
        const a_in = a.w >= w_eps;
        const b_in = b.w >= w_eps;
        if (a_in && b_in) {
            if (out_len < 8) {
                v_out[out_len] = b;
                out_len += 1;
            }
        } else if (a_in && !b_in) {
            const denom = a.w - b.w;
            const t = if (@abs(denom) > 1.0e-12) (a.w - w_eps) / denom else 0.0;
            if (out_len < 8) {
                v_out[out_len] = IoVec4{
                    x: a.x + t * (b.x - a.x),
                    y: a.y + t * (b.y - a.y),
                    z: a.z + t * (b.z - a.z),
                    w: w_eps,
                };
                out_len += 1;
            }
        } else if (!a_in && b_in) {
            const denom = a.w - b.w;
            const t = if (@abs(denom) > 1.0e-12) (a.w - w_eps) / denom else 0.0;
            if (out_len < 8) {
                v_out[out_len] = IoVec4{
                    x: a.x + t * (b.x - a.x),
                    y: a.y + t * (b.y - a.y),
                    z: a.z + t * (b.z - a.z),
                    w: w_eps,
                };
                out_len += 1;
            }
            if (out_len < 8) {
                v_out[out_len] = b;
                out_len += 1;
            }
        }
    }
    if (out_len == 0) return null;

    let cmin_x: f64 = 1.0e30;
    let cmax_x: f64 = -1.0e30;
    let cmin_y: f64 = 1.0e30;
    let cmax_y: f64 = -1.0e30;
    let ci: usize = 0;
    while (ci < out_len) : (ci += 1) {
        const px = v_out[ci].x / v_out[ci].w;
        const py = v_out[ci].y / v_out[ci].w;
        if (px < cmin_x) cmin_x = px;
        if (px > cmax_x) cmax_x = px;
        if (py < cmin_y) cmin_y = py;
        if (py > cmax_y) cmax_y = py;
    }

    const orig_x = fe_rect.left + ox;
    const orig_y = fe_rect.top + oy;
    const cl_left = orig_x + cmin_x;
    const cl_right = orig_x + cmax_x;
    const cl_top = orig_y + cmin_y;
    const cl_bottom = orig_y + cmax_y;
    return IoRect{
        left: cl_left,
        top: cl_top,
        right: cl_right,
        bottom: cl_bottom,
        width: if (cl_right > cl_left) cl_right - cl_left else 0.0,
        height: if (cl_bottom > cl_top) cl_bottom - cl_top else 0.0,
    };
}

// ---------------------------------------------------------------------------
// IntersectionObserver V2 (trackVisibility) helpers
// ---------------------------------------------------------------------------

fn ioUnionRect(a: IoRect, b: IoRect): IoRect {
    const l = if (a.left < b.left) a.left else b.left;
    const t = if (a.top < b.top) a.top else b.top;
    const r = if (a.right > b.right) a.right else b.right;
    const bt = if (a.bottom > b.bottom) a.bottom else b.bottom;
    return IoRect{
        left: l,
        top: t,
        right: r,
        bottom: bt,
        width: if (r > l) r - l else 0.0,
        height: if (bt > t) bt - t else 0.0,
    };
}

fn ioExtractShadowNums(s: []const u8, out: *[4]f64): usize {
    let count: usize = 0;
    let pos: usize = 0;
    let paren_depth: usize = 0;
    while (pos < s.len && count < 4) {
        const ch = s[pos];
        if (ch == '(') {
            paren_depth += 1;
            pos += 1;
            continue;
        }
        if (ch == ')') {
            if (paren_depth > 0) paren_depth -= 1;
            pos += 1;
            continue;
        }
        if (paren_depth > 0 || isAsciiSpace(ch) || ch == ',') {
            pos += 1;
            continue;
        }
        const start = pos;
        while (pos < s.len && !isAsciiSpace(s[pos]) && s[pos] != ',' && s[pos] != '(' && s[pos] != ')') : (pos += 1) {}
        const tok = s[start..pos];
        if (tok.len == 0) continue;
        const c0 = tok[0];
        if (isAsciiDigit(c0) || c0 == '+' || c0 == '-' || c0 == '.') {
            let num_end: usize = 0;
            if (num_end < tok.len && (tok[num_end] == '+' || tok[num_end] == '-')) num_end += 1;
            while (num_end < tok.len && (isAsciiDigit(tok[num_end]) || tok[num_end] == '.')) : (num_end += 1) {}
            if (num_end > 0 && !(num_end == 1 && (tok[0] == '+' || tok[0] == '-' || tok[0] == '.'))) {
                out.*[count] = std.fmt.parseFloat(f64, tok[0..num_end]) catch 0.0;
                count += 1;
            }
        }
    }
    return count;
}

fn expandRectByShadowAndFilter(ctx: *JSContext, cs: JSValue, base_rect: IoRect, out_rect: *IoRect): bool {
    let cur = base_rect;
    let expanded = false;
    let buf: [256]u8 = undefined;

    // 1. box-shadow
    const bs = getCssPropTrimmedLower(ctx, cs, "boxShadow", buf[0..]);
    if (bs.len > 0 && !std.mem.eql(u8, bs, "none")) {
        let nums: [4]f64 = [0.0, 0.0, 0.0, 0.0];
        const cnt = ioExtractShadowNums(bs, &nums);
        if (cnt >= 2) {
            const dx = nums[0];
            const dy = nums[1];
            const blur = if (cnt >= 3) @abs(nums[2]) else 0.0;
            const spread = if (cnt >= 4) nums[3] else 0.0;
            const pad = spread + blur;
            const sr = IoRect{
                left: base_rect.left + dx - pad,
                top: base_rect.top + dy - pad,
                right: base_rect.right + dx + pad,
                bottom: base_rect.bottom + dy + pad,
                width: (base_rect.right + dx + pad) - (base_rect.left + dx - pad),
                height: (base_rect.bottom + dy + pad) - (base_rect.top + dy - pad),
            };
            if (sr.width > 0.0 && sr.height > 0.0) {
                cur = if (cur.width > 0.0 && cur.height > 0.0) ioUnionRect(cur, sr) else sr;
                expanded = true;
            }
        }
    }

    // 2. text-shadow
    const ts = getCssPropTrimmedLower(ctx, cs, "textShadow", buf[0..]);
    if (ts.len > 0 && !std.mem.eql(u8, ts, "none")) {
        let nums: [4]f64 = [0.0, 0.0, 0.0, 0.0];
        const cnt = ioExtractShadowNums(ts, &nums);
        if (cnt >= 2) {
            const dx = nums[0];
            const dy = nums[1];
            const blur = if (cnt >= 3) @abs(nums[2]) else 0.0;
            const sr = IoRect{
                left: base_rect.left + dx - blur,
                top: base_rect.top + dy - blur,
                right: base_rect.right + dx + blur,
                bottom: base_rect.bottom + dy + blur,
                width: (base_rect.right + dx + blur) - (base_rect.left + dx - blur),
                height: (base_rect.bottom + dy + blur) - (base_rect.top + dy - blur),
            };
            if (sr.width > 0.0 && sr.height > 0.0) {
                cur = if (cur.width > 0.0 && cur.height > 0.0) ioUnionRect(cur, sr) else sr;
                expanded = true;
            }
        }
    }

    // 3. filter (blur, drop-shadow, url(#...))
    const fl = getCssPropTrimmedLower(ctx, cs, "filter", buf[0..]);
    if (fl.len > 0 && !std.mem.eql(u8, fl, "none")) {
        if (idx := std.mem.indexOf(u8, fl, "blur(")) {
            const sub = fl[idx + 5 ..];
            let end_i: usize = 0;
            while (end_i < sub.len && sub[end_i] != ')') : (end_i += 1) {}
            const r = @abs(ioParseLenPx(sub[0..end_i]));
            if (r > 0.0) {
                const pad = r * 3.0;
                const fr = IoRect{
                    left: base_rect.left - pad,
                    top: base_rect.top - pad,
                    right: base_rect.right + pad,
                    bottom: base_rect.bottom + pad,
                    width: base_rect.width + 2.0 * pad,
                    height: base_rect.height + 2.0 * pad,
                };
                cur = if (cur.width > 0.0 && cur.height > 0.0) ioUnionRect(cur, fr) else fr;
                expanded = true;
            }
        }
        if (idx := std.mem.indexOf(u8, fl, "drop-shadow(")) {
            const sub = fl[idx + 12 ..];
            let end_i: usize = 0;
            let depth: usize = 1;
            while (end_i < sub.len && depth > 0) : (end_i += 1) {
                if (sub[end_i] == '(') depth += 1 else if (sub[end_i] == ')') depth -= 1;
            }
            const inner_end = if (depth == 0) end_i - 1 else end_i;
            let nums: [4]f64 = [0.0, 0.0, 0.0, 0.0];
            const cnt = ioExtractShadowNums(sub[0..inner_end], &nums);
            if (cnt >= 2) {
                const dx = nums[0];
                const dy = nums[1];
                const blur = if (cnt >= 3) @abs(nums[2]) * 3.0 else 0.0;
                const fr = IoRect{
                    left: base_rect.left + dx - blur,
                    top: base_rect.top + dy - blur,
                    right: base_rect.right + dx + blur,
                    bottom: base_rect.bottom + dy + blur,
                    width: (base_rect.right + dx + blur) - (base_rect.left + dx - blur),
                    height: (base_rect.bottom + dy + blur) - (base_rect.top + dy - blur),
                };
                if (fr.width > 0.0 && fr.height > 0.0) {
                    cur = if (cur.width > 0.0 && cur.height > 0.0) ioUnionRect(cur, fr) else fr;
                    expanded = true;
                }
            }
        }
        if (std.mem.indexOf(u8, fl, "url(") != null) {
            const base_dim = if (base_rect.width > base_rect.height) base_rect.width else base_rect.height;
            const pad = base_dim * 0.5 + 30.0;
            const fr = IoRect{
                left: base_rect.left - pad,
                top: base_rect.top - pad,
                right: base_rect.right + pad,
                bottom: base_rect.bottom + pad,
                width: base_rect.width + 2.0 * pad,
                height: base_rect.height + 2.0 * pad,
            };
            cur = if (cur.width > 0.0 && cur.height > 0.0) ioUnionRect(cur, fr) else fr;
            expanded = true;
        }
    }

    out_rect.* = cur;
    return expanded;
}

fn hasAncestorVisualEffect(ctx: *JSContext, el: JSValue): bool {
    let cur = JS_DupValue(ctx, el);
    let buf: [64]u8 = undefined;
    while (isJsObject(cur)) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        const nt = if (jsIsException(nt_v)) 0.0 else toFiniteFloat(ctx, nt_v, 0.0);
        if (jsIsException(nt_v)) clearPendingException(ctx) else JS_FreeValue(ctx, nt_v);
        if (nt != 1.0) break;

        const cs = callGetComputedStyle(ctx, cur);
        if (isJsObject(cs)) {
            const op_s = getCssPropTrimmedLower(ctx, cs, "opacity", buf[0..]);
            if (op_s.len > 0) {
                const op = std.fmt.parseFloat(f64, op_s) catch 1.0;
                if (op < 0.9999) {
                    JS_FreeValue(ctx, cs);
                    JS_FreeValue(ctx, cur);
                    return true;
                }
            }
            const vis_s = getCssPropTrimmedLower(ctx, cs, "visibility", buf[0..]);
            if (std.mem.eql(u8, vis_s, "hidden") || std.mem.eql(u8, vis_s, "collapse")) {
                JS_FreeValue(ctx, cs);
                JS_FreeValue(ctx, cur);
                return true;
            }
            const fl_s = getCssPropTrimmedLower(ctx, cs, "filter", buf[0..]);
            if (fl_s.len > 0 && !std.mem.eql(u8, fl_s, "none")) {
                JS_FreeValue(ctx, cs);
                JS_FreeValue(ctx, cur);
                return true;
            }
            const bf_s = getCssPropTrimmedLower(ctx, cs, "backdropFilter", buf[0..]);
            if (bf_s.len > 0 && !std.mem.eql(u8, bf_s, "none")) {
                JS_FreeValue(ctx, cs);
                JS_FreeValue(ctx, cur);
                return true;
            }
            const mb_s = getCssPropTrimmedLower(ctx, cs, "mixBlendMode", buf[0..]);
            if (mb_s.len > 0 && !std.mem.eql(u8, mb_s, "normal")) {
                JS_FreeValue(ctx, cs);
                JS_FreeValue(ctx, cur);
                return true;
            }
            let tf_buf: [256]u8 = undefined;
            const tf_s = getCssPropTrimmedLower(ctx, cs, "transform", tf_buf[0..]);
            if (tf_s.len > 0 && !std.mem.eql(u8, tf_s, "none")) {
                let mat = ioMat4Identity();
                if (parseCssTransform4x4(tf_s, &mat)) {
                    const is_pure_translation =
                        @abs(mat.m[0] - 1.0) <= 1.0e-4 &&
                        @abs(mat.m[1]) <= 1.0e-4 &&
                        @abs(mat.m[2]) <= 1.0e-4 &&
                        @abs(mat.m[3]) <= 1.0e-4 &&
                        @abs(mat.m[4]) <= 1.0e-4 &&
                        @abs(mat.m[5] - 1.0) <= 1.0e-4 &&
                        @abs(mat.m[6]) <= 1.0e-4 &&
                        @abs(mat.m[7]) <= 1.0e-4 &&
                        @abs(mat.m[8]) <= 1.0e-4 &&
                        @abs(mat.m[9]) <= 1.0e-4 &&
                        @abs(mat.m[10] - 1.0) <= 1.0e-4 &&
                        @abs(mat.m[11]) <= 1.0e-4 &&
                        @abs(mat.m[15] - 1.0) <= 1.0e-4;
                    if (!is_pure_translation) {
                        JS_FreeValue(ctx, cs);
                        JS_FreeValue(ctx, cur);
                        return true;
                    }
                }
            }
        }
        JS_FreeValue(ctx, cs);

        let next = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (jsIsException(next)) {
            clearPendingException(ctx);
            next = jsNull();
        }
        if (sameJsObject(next, cur)) {
            JS_FreeValue(ctx, next);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn getEffectiveZIndex(ctx: *JSContext, el: JSValue): i32 {
    let cur = JS_DupValue(ctx, el);
    let buf: [32]u8 = undefined;
    while (isJsObject(cur)) {
        const cs = callGetComputedStyle(ctx, cur);
        if (isJsObject(cs)) {
            const pos_s = getCssPropTrimmedLower(ctx, cs, "position", buf[0..]);
            const is_pos = pos_s.len > 0 && !std.mem.eql(u8, pos_s, "static");
            if (is_pos) {
                const zi_s = getCssPropTrimmedLower(ctx, cs, "zIndex", buf[0..]);
                if (zi_s.len > 0 && !std.mem.eql(u8, zi_s, "auto")) {
                    const zi = std.fmt.parseInt(i32, zi_s, 10) catch 0;
                    JS_FreeValue(ctx, cs);
                    JS_FreeValue(ctx, cur);
                    return zi;
                }
            }
        }
        JS_FreeValue(ctx, cs);
        let next = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (jsIsException(next)) {
            clearPendingException(ctx);
            next = jsNull();
        }
        if (sameJsObject(next, cur)) {
            JS_FreeValue(ctx, next);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return 0;
}

fn isNodeAncestorOf(ctx: *JSContext, anc: JSValue, desc: JSValue): bool {
    let cur = JS_DupValue(ctx, desc);
    while (isJsObject(cur)) {
        if (sameJsObject(cur, anc)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        let next = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (jsIsException(next)) {
            clearPendingException(ctx);
            next = jsNull();
        }
        if (sameJsObject(next, cur)) {
            JS_FreeValue(ctx, next);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn isSkippedOcclusionTag(ctx: *JSContext, el: JSValue): bool {
    let buf: [32]u8 = undefined;
    const tag = getCssPropTrimmedLower(ctx, el, "tagName", buf[0..]);
    if (std.mem.eql(u8, tag, "script") ||
        std.mem.eql(u8, tag, "style") ||
        std.mem.eql(u8, tag, "defs") ||
        std.mem.eql(u8, tag, "head") ||
        std.mem.eql(u8, tag, "meta") ||
        std.mem.eql(u8, tag, "title") ||
        std.mem.eql(u8, tag, "link") ||
        std.mem.eql(u8, tag, "pre"))
    {
        return true;
    }
    const id_s = getCssPropTrimmedLower(ctx, el, "id", buf[0..]);
    if (std.mem.eql(u8, id_s, "log")) return true;
    return false;
}

fn getNearestSvgRect(ctx: *JSContext, el: JSValue): IoRect {
    let cur = JS_GetPropertyStr(ctx, el, "parentElement");
    if (jsIsException(cur)) {
        clearPendingException(ctx);
        return IoRect{ left: 0.0, top: 0.0, right: 0.0, bottom: 0.0, width: 0.0, height: 0.0 };
    }
    let buf: [32]u8 = undefined;
    while (isJsObject(cur)) {
        const tag = getCssPropTrimmedLower(ctx, cur, "tagName", buf[0..]);
        if (std.mem.eql(u8, tag, "svg")) {
            const r = callGetBoundingClientRect(ctx, cur);
            JS_FreeValue(ctx, cur);
            return r;
        }
        let next = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (jsIsException(next)) {
            clearPendingException(ctx);
            next = jsNull();
        }
        if (sameJsObject(next, cur)) {
            JS_FreeValue(ctx, next);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return IoRect{ left: 0.0, top: 0.0, right: 0.0, bottom: 0.0, width: 0.0, height: 0.0 };
}

fn hasPreserve3dParent(ctx: *JSContext, el: JSValue): bool {
    const parent = JS_GetPropertyStr(ctx, el, "parentElement");
    if (jsIsException(parent)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, parent);
    if (!isJsObject(parent)) return false;
    const pcs = callGetComputedStyle(ctx, parent);
    defer JS_FreeValue(ctx, pcs);
    if (!isJsObject(pcs)) return false;
    let buf: [64]u8 = undefined;
    const ts = getCssPropTrimmedLower(ctx, pcs, "transformStyle", buf[0..]);
    return std.mem.eql(u8, ts, "preserve-3d");
}

fn getEl3dZRange(ctx: *JSContext, cs: JSValue, rect: IoRect): [2]f64 {
    let out: [2]f64 = [0.0, 0.0];
    if (!isJsObject(cs)) return out;
    let tf_buf: [256]u8 = undefined;
    const tf_s = getCssPropTrimmedLower(ctx, cs, "transform", tf_buf[0..]);
    let mat = ioMat4Identity();
    if (!parseCssTransform4x4(tf_s, &mat)) return out;

    const hw = rect.width * 0.5;
    const hh = rect.height * 0.5;
    const cx_arr: [4]f64 = [-hw, hw, hw, -hw];
    const cy_arr: [4]f64 = [-hh, -hh, hh, hh];
    let min_z: f64 = 1.0e30;
    let max_z: f64 = -1.0e30;
    let i: usize = 0;
    while (i < 4) : (i += 1) {
        const cx = cx_arr[i];
        const cy = cy_arr[i];
        const pz = mat.m[2] * cx + mat.m[6] * cy + mat.m[14];
        const pw = mat.m[3] * cx + mat.m[7] * cy + mat.m[15];
        const z = if (@abs(pw) > 1.0e-6) pz / pw else pz;
        if (z < min_z) min_z = z;
        if (z > max_z) max_z = z;
    }
    out[0] = min_z;
    out[1] = max_z;
    return out;
}

fn isOccludedInDoc(ctx: *JSContext, target: JSValue, target_doc: JSValue, target_rect: IoRect): bool {
    if (!isJsObject(target_doc) || target_rect.width <= 0.0 || target_rect.height <= 0.0) return false;
    const body = JS_GetPropertyStr(ctx, target_doc, "body");
    if (jsIsException(body) || !isJsObject(body)) {
        if (jsIsException(body)) clearPendingException(ctx) else JS_FreeValue(ctx, body);
        return false;
    }

    const target_z = getEffectiveZIndex(ctx, target);
    const target_preserve_3d = hasPreserve3dParent(ctx, target);
    let target_z_range: [2]f64 = [0.0, 0.0];
    if (target_preserve_3d) {
        const tcs = callGetComputedStyle(ctx, target);
        target_z_range = getEl3dZRange(ctx, tcs, target_rect);
        JS_FreeValue(ctx, tcs);
    }
    let stack = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer {
        for (v of stack.items) {
            JS_FreeValue(ctx, v);
        }
    }

    // Push body's children in reverse order for pre-order DFS
    const b_children = JS_GetPropertyStr(ctx, body, "children");
    JS_FreeValue(ctx, body);
    if (!jsIsException(b_children) && isJsObject(b_children)) {
        const blen_f = getPropFloat(ctx, b_children, "length", 0.0);
        const blen: u32 = if (blen_f > 0.0) u32(blen_f) else 0;
        let bi: u32 = blen;
        while (bi > 0) {
            bi -= 1;
            const ch = JS_GetPropertyUint32(ctx, b_children, bi);
            if (!jsIsException(ch) && isJsObject(ch)) {
                stack.push(ch) catch { JS_FreeValue(ctx, ch); };
            } else if (jsIsException(ch)) {
                clearPendingException(ctx);
            } else {
                JS_FreeValue(ctx, ch);
            }
        }
    } else if (jsIsException(b_children)) {
        clearPendingException(ctx);
    }
    if (!jsIsException(b_children)) JS_FreeValue(ctx, b_children);

    let seen_target = false;
    let visited: usize = 0;
    let buf: [64]u8 = undefined;
    while (stack.items.len > 0 && visited < 512) {
        const el = stack.pop().?;
        visited += 1;

        if (sameJsObject(el, target)) {
            seen_target = true;
            JS_FreeValue(ctx, el);
            continue;
        }

        if (isSkippedOcclusionTag(ctx, el)) {
            JS_FreeValue(ctx, el);
            continue;
        }

        const is_anc_of_target = isNodeAncestorOf(ctx, el, target);
        const cs = callGetComputedStyle(ctx, el);
        let skip_subtree = false;
        let is_vis_hidden = false;
        if (isJsObject(cs)) {
            const disp_s = getCssPropTrimmedLower(ctx, cs, "display", buf[0..]);
            if (std.mem.eql(u8, disp_s, "none")) {
                skip_subtree = true;
            } else {
                const op_s = getCssPropTrimmedLower(ctx, cs, "opacity", buf[0..]);
                if (op_s.len > 0) {
                    const op = std.fmt.parseFloat(f64, op_s) catch 1.0;
                    if (op <= 0.0) skip_subtree = true;
                }
            }
            const vis_s = getCssPropTrimmedLower(ctx, cs, "visibility", buf[0..]);
            if (std.mem.eql(u8, vis_s, "hidden") || std.mem.eql(u8, vis_s, "collapse")) {
                is_vis_hidden = true;
            }
        }

        if (skip_subtree) {
            JS_FreeValue(ctx, cs);
            JS_FreeValue(ctx, el);
            continue;
        }

        if (!is_anc_of_target && !is_vis_hidden) {
            const el_z = getEffectiveZIndex(ctx, el);
            let painted_after = (el_z > target_z) || (el_z == target_z && seen_target);
            let el_rect_loaded = false;
            let el_rect = IoRect{ left: 0.0, top: 0.0, right: 0.0, bottom: 0.0, width: 0.0, height: 0.0 };
            if (target_preserve_3d && isJsObject(cs) && hasPreserve3dParent(ctx, el)) {
                el_rect = callGetBoundingClientRect(ctx, el);
                el_rect_loaded = true;
                const el_z_range = getEl3dZRange(ctx, cs, el_rect);
                if (el_z_range[1] > target_z_range[0] + 1.0e-4) {
                    painted_after = true;
                } else if (el_z_range[1] < target_z_range[0] - 1.0e-4) {
                    painted_after = false;
                }
            }
            if (painted_after) {
                if (!el_rect_loaded) {
                    el_rect = callGetBoundingClientRect(ctx, el);
                }
                let paint_rect = el_rect;
                let has_effect = false;
                if (isJsObject(cs)) {
                    if (el_rect.width <= 0.0 && el_rect.height <= 0.0) {
                        const fl_s = getCssPropTrimmedLower(ctx, cs, "filter", buf[0..]);
                        if (fl_s.len > 0 && !std.mem.eql(u8, fl_s, "none")) {
                            const svg_r = getNearestSvgRect(ctx, el);
                            if (svg_r.width > 0.0 && svg_r.height > 0.0) {
                                el_rect = svg_r;
                                paint_rect = svg_r;
                            }
                        }
                    }
                    has_effect = expandRectByShadowAndFilter(ctx, cs, el_rect, &paint_rect);
                    let has_anim = false;
                    const anim_name = getCssPropTrimmedLower(ctx, cs, "animationName", buf[0..]);
                    if (anim_name.len > 0 && !std.mem.eql(u8, anim_name, "none")) {
                        has_anim = true;
                    } else {
                        const anim_sh = getCssPropTrimmedLower(ctx, cs, "animation", buf[0..]);
                        if (anim_sh.len > 0 && !std.mem.eql(u8, anim_sh, "none") && !std.mem.startsWith(u8, anim_sh, "none ")) {
                            has_anim = true;
                        }
                    }
                    if (has_anim && paint_rect.width > 0.0 && paint_rect.height > 0.0) {
                        const acx = (paint_rect.left + paint_rect.right) * 0.5;
                        const acy = (paint_rect.top + paint_rect.bottom) * 0.5;
                        const half_diag = 0.5 * @sqrt(paint_rect.width * paint_rect.width + paint_rect.height * paint_rect.height);
                        paint_rect = IoRect{
                            left: acx - half_diag,
                            top: acy - half_diag,
                            right: acx + half_diag,
                            bottom: acy + half_diag,
                            width: half_diag * 2.0,
                            height: half_diag * 2.0,
                        };
                    }
                }
                * = has_effect;
                if (paint_rect.width > 0.0 && paint_rect.height > 0.0) {
                    const overlaps = paint_rect.left < target_rect.right &&
                        paint_rect.right > target_rect.left &&
                        paint_rect.top < target_rect.bottom &&
                        paint_rect.bottom > target_rect.top;
                    if (overlaps) {
                        JS_FreeValue(ctx, cs);
                        JS_FreeValue(ctx, el);
                        return true;
                    }
                }
            }
        }
        JS_FreeValue(ctx, cs);

        // Push children in reverse order
        const children = JS_GetPropertyStr(ctx, el, "children");
        if (!jsIsException(children) && isJsObject(children)) {
            const clen_f = getPropFloat(ctx, children, "length", 0.0);
            const clen: u32 = if (clen_f > 0.0) u32(clen_f) else 0;
            let ci: u32 = clen;
            while (ci > 0) {
                ci -= 1;
                const ch = JS_GetPropertyUint32(ctx, children, ci);
                if (!jsIsException(ch) && isJsObject(ch)) {
                    stack.push(ch) catch { JS_FreeValue(ctx, ch); };
                } else if (jsIsException(ch)) {
                    clearPendingException(ctx);
                } else {
                    JS_FreeValue(ctx, ch);
                }
            }
        } else if (jsIsException(children)) {
            clearPendingException(ctx);
        }
        if (!jsIsException(children)) JS_FreeValue(ctx, children);
        JS_FreeValue(ctx, el);
    }

    return false;
}

fn computeTargetVisibility(ctx: *JSContext, target: JSValue, target_doc: JSValue, target_rect: IoRect): bool {
    if (hasAncestorVisualEffect(ctx, target)) return false;
    if (isOccludedInDoc(ctx, target, target_doc, target_rect)) return false;

    let cur_doc = JS_DupValue(ctx, target_doc);
    let depth: usize = 0;
    while (depth < 16 && isJsObject(cur_doc)) : (depth += 1) {
        const fe = getIframeElementForDoc(ctx, cur_doc);
        if (!isJsObject(fe)) {
            JS_FreeValue(ctx, fe);
            break;
        }
        if (hasAncestorVisualEffect(ctx, fe)) {
            JS_FreeValue(ctx, fe);
            JS_FreeValue(ctx, cur_doc);
            return false;
        }
        const parent_doc = JS_GetPropertyStr(ctx, fe, "ownerDocument");
        if (!jsIsException(parent_doc) && isJsObject(parent_doc)) {
            const fe_rect = callGetBoundingClientRect(ctx, fe);
            if (isOccludedInDoc(ctx, fe, parent_doc, fe_rect)) {
                JS_FreeValue(ctx, parent_doc);
                JS_FreeValue(ctx, fe);
                JS_FreeValue(ctx, cur_doc);
                return false;
            }
            JS_FreeValue(ctx, fe);
            JS_FreeValue(ctx, cur_doc);
            cur_doc = parent_doc;
        } else {
            if (jsIsException(parent_doc)) clearPendingException(ctx) else JS_FreeValue(ctx, parent_doc);
            JS_FreeValue(ctx, fe);
            break;
        }
    }
    JS_FreeValue(ctx, cur_doc);
    return true;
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
    let snapshot = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer {
        for (v of snapshot.items) {
            JS_FreeValue(ctx, v);
        }
    }
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const elem = JS_GetPropertyUint32(ctx, arr, i);
        if (jsIsException(elem)) {
            clearPendingException(ctx);
            continue;
        }
        if (isJsObject(elem)) {
            snapshot.push(elem) catch {
                JS_FreeValue(ctx, elem);
            };
        } else {
            JS_FreeValue(ctx, elem);
        }
    }
    JS_FreeValue(ctx, arr);

    const frame_top_now = getNowMs(ctx);
    let has_top_origin = false;
    let top_origin: f64 = 0.0;
    if (to_v := getPerfTimeOrigin(ctx, global)) {
        has_top_origin = true;
        top_origin = to_v;
    }

    for (obs_val of snapshot.items) {
        if (ptr := JS_GetOpaque(obs_val, g_io_class_id)) {
            const data = unsafe { @as(*IoData, @ptrCast(ptr)) };
            if (data.targets.items.len > 0) {
                const obs_now_ms = getNowMsForObserverFromFrame(ctx, obs_val, frame_top_now, has_top_origin, top_origin);
                evaluateIntersectionObserverWithTime(ctx, obs_val, data, obs_now_ms);
            }
        }
    }
}

fn evaluateIntersectionObserver(ctx: *JSContext, obs_val: JSValue, data: *IoData) {
    if (data.targets.items.len == 0) return;
    const now_ms = getNowMsForObserver(ctx, obs_val);
    evaluateIntersectionObserverWithTime(ctx, obs_val, data, now_ms);
}

fn evaluateIntersectionObserverWithTime(ctx: *JSContext, obs_val: JSValue, data: *IoData, now_ms: f64) {
    if (std.c.getenv("WPT_DEBUG_IO") != null) {
        std.debug.print("[WPT_IO] enter evaluateIO targets={d} delay={d} last={d:.1} now={d:.1}\n", .{ data.targets.items.len, data.delay, data.last_eval_ms, now_ms });
    }
    if (data.targets.items.len == 0) return;

    if (data.delay > 0 && data.last_eval_ms > 0.0 && (now_ms - data.last_eval_ms) <= f64(data.delay)) {
        return;
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);

    const vw = getPropFloat(ctx, global, "innerWidth", 1920.0);
    const vh = getPropFloat(ctx, global, "innerHeight", 1080.0);

    let root_is_element = false;
    let root_doc = JS_DupValue(ctx, doc);
    defer JS_FreeValue(ctx, root_doc);
    let base_root = getDocViewportRect(ctx, doc, vw, vh);
    if (isJsObject(data.root) && !sameJsObject(data.root, doc)) {
        const rnt_v = JS_GetPropertyStr(ctx, data.root, "nodeType");
        const rnt = if (jsIsException(rnt_v)) 0.0 else toFiniteFloat(ctx, rnt_v, 0.0);
        if (jsIsException(rnt_v)) clearPendingException(ctx); else JS_FreeValue(ctx, rnt_v);
        if (rnt == 9.0) {
            JS_FreeValue(ctx, root_doc);
            root_doc = JS_DupValue(ctx, data.root);
            base_root = getDocViewportRect(ctx, data.root, vw, vh);
        } else if (rnt == 1.0) {
            root_is_element = true;
            const r_od = JS_GetPropertyStr(ctx, data.root, "ownerDocument");
            if (!jsIsException(r_od) && isJsObject(r_od)) {
                JS_FreeValue(ctx, root_doc);
                root_doc = r_od;
            } else if (jsIsException(r_od)) {
                clearPendingException(ctx);
            } else {
                JS_FreeValue(ctx, r_od);
            }
            const root_cs = callGetComputedStyle(ctx, data.root);
            const root_clipped = isJsObject(root_cs) && !isDisplayTable(ctx, root_cs) &&
                (isOverflowClipped(ctx, root_cs, "overflow") ||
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

    // Document/viewport root is also a scroll container, so scrollMargin applies to clipping against it
    let root_clip_box = expanded_root;
    if (!root_is_element) {
        const rsmT = evalIoMarginPx(data.scroll_margin.tokens[0], base_root.height);
        const rsmR = evalIoMarginPx(data.scroll_margin.tokens[1], base_root.width);
        const rsmB = evalIoMarginPx(data.scroll_margin.tokens[2], base_root.height);
        const rsmL = evalIoMarginPx(data.scroll_margin.tokens[3], base_root.width);
        const rcl = expanded_root.left - rsmL;
        const rct = expanded_root.top - rsmT;
        const rcr = expanded_root.right + rsmR;
        const rcb = expanded_root.bottom + rsmB;
        root_clip_box = IoRect{
            left: rcl,
            top: rct,
            right: rcr,
            bottom: rcb,
            width: if (rcr > rcl) rcr - rcl else 0.0,
            height: if (rcb > rct) rcb - rct else 0.0,
        };
    }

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

        let target_doc = JS_GetPropertyStr(ctx, target, "ownerDocument");
        if (jsIsException(target_doc) || !isJsObject(target_doc)) {
            if (jsIsException(target_doc)) clearPendingException(ctx); else JS_FreeValue(ctx, target_doc);
            target_doc = JS_DupValue(ctx, doc);
        }

        // For implicit root, skip targets in detached documents (no active browsing context)
        if (!isJsObject(data.root) && !hasActiveBrowsingContext(ctx, target_doc, doc)) {
            if (std.c.getenv("WPT_DEBUG_IO") != null) {
                std.debug.print("[WPT_IO] skip no_active_bc ti={d}\n", .{ti});
            }
            JS_FreeValue(ctx, target_doc);
            continue;
        }

        if (std.c.getenv("WPT_DEBUG_IO") != null) {
            std.debug.print("[WPT_IO] pre-conn ti={d}\n", .{ti});
        }
        const conn_v = JS_GetPropertyStr(ctx, target, "isConnected");
        const is_conn = if (jsIsException(conn_v)) false else jsToBool(ctx, conn_v);
        if (jsIsException(conn_v)) clearPendingException(ctx); else JS_FreeValue(ctx, conn_v);
        if (std.c.getenv("WPT_DEBUG_IO") != null) {
            std.debug.print("[WPT_IO] post-conn ti={d} is_conn={any}\n", .{ ti, is_conn });
        }

        let doc_mismatch = false;
        if (isJsObject(data.root) && !sameJsObject(data.root, target_doc) && isJsObject(target_doc)) {
            if (!sameJsObject(root_doc, target_doc)) {
                doc_mismatch = true;
            }
        }

        const is_boxless = isIoNodeBoxless(ctx, target);
        if (std.c.getenv("WPT_DEBUG_IO") != null) {
            std.debug.print("[WPT_IO] post-boxless ti={d} boxless={any}\n", .{ ti, is_boxless });
        }
        if (!is_conn || doc_mismatch || is_boxless) {
            if (std.c.getenv("WPT_DEBUG_IO") != null) {
                std.debug.print("[WPT_IO] skip ti={d} is_conn={any} doc_mismatch={any} boxless={any}\n", .{ ti, is_conn, doc_mismatch, is_boxless });
            }
            JS_FreeValue(ctx, target_doc);
            const key = "false|-1|false";
            let changed = true;
            if (lk := data.targets.items[ti].last_key) {
                if (std.mem.eql(u8, lk, key)) changed = false;
            }
            if (changed) {
                if (lk := data.targets.items[ti].last_key) {
                    unsafe { std.heap.c_allocator.free(lk); }
                }
                data.targets.items[ti].last_key = unsafe { std.heap.c_allocator.dupe(u8, key) } catch null;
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

        const orig_gbr = ioGetOrigGbrFn(ctx);
        defer JS_FreeValue(ctx, orig_gbr);
        if (std.c.getenv("WPT_DEBUG_IO") != null) {
            std.debug.print("[WPT_IO] pre-target-gbr ti={d}\n", .{ti});
        }
        let target_rect = callGetBoundingClientRect(ctx, target);
        if (std.c.getenv("WPT_DEBUG_IO") != null) {
            std.debug.print("[WPT_IO] post-target-gbr ti={d} rect=[{d:.1},{d:.1},{d:.1},{d:.1}]\n", .{ ti, target_rect.left, target_rect.top, target_rect.width, target_rect.height });
        }
        {
            let ttbuf: [32]u8 = undefined;
            const ttlen = ioGetLowerTagLen(ctx, target, ttbuf[0..]);
            const ttag = ttbuf[0..ttlen];
            if (ioIsSvgElemTag(ttag) && JS_IsFunction(ctx, orig_gbr)) {
                if (sr := ioComputeSvgElementScreenRect(ctx, target, true, orig_gbr)) {
                    target_rect = sr;
                }
            }
        }

        let in_root_tree = true;
        if (root_is_element) {
            in_root_tree = isInContainingBlockChain(ctx, target, data.root);
        }

        if (std.c.getenv("WPT_DEBUG_IO") != null) {
            std.debug.print("[WPT_IO] pre-target-clip ti={d} in_root_tree={any}\n", .{ ti, in_root_tree });
        }
        let clipped: IoRect? = if (in_root_tree) target_rect else null;
        if (clipped != null) {
            const target_cs = callGetComputedStyle(ctx, target);
            if (isJsObject(target_cs)) {
                let t_ins: [4]f64 = [0.0, 0.0, 0.0, 0.0];
                if (parseAnimatedClipPathInset(ctx, target_cs, target_doc, target_rect.width, target_rect.height, &t_ins)) {
                    const t_clip_box = IoRect{
                        left: target_rect.left + t_ins[3],
                        top: target_rect.top + t_ins[0],
                        right: target_rect.right - t_ins[1],
                        bottom: target_rect.bottom - t_ins[2],
                        width: (target_rect.right - t_ins[1]) - (target_rect.left + t_ins[3]),
                        height: (target_rect.bottom - t_ins[2]) - (target_rect.top + t_ins[0]),
                    };
                    clipped = clipIoRect(clipped.?, t_clip_box);
                }
            }
            JS_FreeValue(ctx, target_cs);
        }
        if (clipped != null && JS_IsFunction(ctx, orig_gbr)) {
            if (cp_rect := ioGetSvgClipPathRect(ctx, target, target_doc, orig_gbr)) {
                clipped = clipIoRect(clipped.?, cp_rect);
            }
        }
        if (clipped != null) {
            let anc = getContainingBlockParent(ctx, target);
            while (isJsObject(anc) && !sameJsObject(anc, data.root)) {
                const anc_nt_v = JS_GetPropertyStr(ctx, anc, "nodeType");
                const anc_nt = if (jsIsException(anc_nt_v)) 0.0 else toFiniteFloat(ctx, anc_nt_v, 0.0);
                if (jsIsException(anc_nt_v)) clearPendingException(ctx); else JS_FreeValue(ctx, anc_nt_v);
                if (anc_nt != 1.0) break;

                let atbuf: [32]u8 = undefined;
                const atlen = ioGetLowerTagLen(ctx, anc, atbuf[0..]);
                const atag = atbuf[0..atlen];
                const anc_is_svg = std.mem.eql(u8, atag, "svg");

                const anc_cs = callGetComputedStyle(ctx, anc);
                if (isJsObject(anc_cs)) {
                    let clip_x = isOverflowClipped(ctx, anc_cs, "overflowX");
                    let clip_y = isOverflowClipped(ctx, anc_cs, "overflowY");
                    if (!clip_x && !clip_y && isOverflowClipped(ctx, anc_cs, "overflow")) {
                        clip_x = true;
                        clip_y = true;
                    }
                    if ((clip_x || clip_y) && (isDisplayTable(ctx, anc_cs) || isOverflowPropagatedToViewport(ctx, anc, target_doc))) {
                        clip_x = false;
                        clip_y = false;
                    }
                    if (anc_is_svg && !clip_x && !clip_y) {
                        // Per SVG 2 / HTML UA stylesheet, <svg> defaults to overflow: hidden
                        // unless explicitly overridden to visible via inline style.
                        let explicit_visible = false;
                        const st_obj = JS_GetPropertyStr(ctx, anc, "style");
                        if (!jsIsException(st_obj) && isJsObject(st_obj)) {
                            let obuf: [32]u8 = undefined;
                            const ov_i = getCssPropTrimmedLower(ctx, st_obj, "overflow", obuf[0..]);
                            if (std.mem.eql(u8, ov_i, "visible")) {
                                explicit_visible = true;
                            }
                        }
                        if (jsIsException(st_obj)) clearPendingException(ctx) else JS_FreeValue(ctx, st_obj);
                        if (!explicit_visible) {
                            clip_x = true;
                            clip_y = true;
                        }
                    }
                    if (clip_x || clip_y) {
                        const ar = if (anc_is_svg && JS_IsFunction(ctx, orig_gbr)) ioComputeOuterSvgRect(ctx, anc, orig_gbr, vw, vh) else if (anc_is_svg) callGetBoundingClientRect(ctx, anc) else getOverflowClipBox(ctx, anc);
                        const smT = evalIoMarginPx(data.scroll_margin.tokens[0], ar.height);
                        const smR = evalIoMarginPx(data.scroll_margin.tokens[1], ar.width);
                        const smB = evalIoMarginPx(data.scroll_margin.tokens[2], ar.height);
                        const smL = evalIoMarginPx(data.scroll_margin.tokens[3], ar.width);
                        const cl_l = if (clip_x) ar.left - smL else -1.0e15;
                        const cl_r = if (clip_x) ar.right + smR else 1.0e15;
                        const cl_t = if (clip_y) ar.top - smT else -1.0e15;
                        const cl_b = if (clip_y) ar.bottom + smB else 1.0e15;
                        const clip_box = IoRect{
                            left: cl_l,
                            top: cl_t,
                            right: cl_r,
                            bottom: cl_b,
                            width: cl_r - cl_l,
                            height: cl_b - cl_t,
                        };
                        clipped = clipIoRect(clipped.?, clip_box);
                        if (clipped == null) {
                            JS_FreeValue(ctx, anc_cs);
                            break;
                        }
                    }

                    let ins: [4]f64 = [0.0, 0.0, 0.0, 0.0];
                    const ar_cp = callGetBoundingClientRect(ctx, anc);
                    if (parseClipPathInset(ctx, anc_cs, ar_cp.width, ar_cp.height, &ins)) {
                        const smT = evalIoMarginPx(data.scroll_margin.tokens[0], ar_cp.height);
                        const smR = evalIoMarginPx(data.scroll_margin.tokens[1], ar_cp.width);
                        const smB = evalIoMarginPx(data.scroll_margin.tokens[2], ar_cp.height);
                        const smL = evalIoMarginPx(data.scroll_margin.tokens[3], ar_cp.width);
                        const clip_box = IoRect{
                            left: ar_cp.left + ins[3] - smL,
                            top: ar_cp.top + ins[0] - smT,
                            right: ar_cp.right - ins[1] + smR,
                            bottom: ar_cp.bottom - ins[2] + smB,
                            width: (ar_cp.right - ins[1] + smR) - (ar_cp.left + ins[3] - smL),
                            height: (ar_cp.bottom - ins[2] + smB) - (ar_cp.top + ins[0] - smT),
                        };
                        clipped = clipIoRect(clipped.?, clip_box);
                        if (clipped == null) {
                            JS_FreeValue(ctx, anc_cs);
                            break;
                        }
                    }
                }
                JS_FreeValue(ctx, anc_cs);

                if (clipped != null && JS_IsFunction(ctx, orig_gbr)) {
                    if (cp_rect := ioGetSvgClipPathRect(ctx, anc, target_doc, orig_gbr)) {
                        clipped = clipIoRect(clipped.?, cp_rect);
                        if (clipped == null) break;
                    }
                }

                const next_anc = getContainingBlockParent(ctx, anc);
                JS_FreeValue(ctx, anc);
                anc = next_anc;
            }
            JS_FreeValue(ctx, anc);
        }

        // Cross-frame (iframe) clipping & coordinate translation up to root_doc
        const is_cross_origin_target = !isJsObject(data.root) && !sameJsObject(target_doc, root_doc) && !isSameOriginDocs(ctx, target_doc, root_doc);
        let allow_scroll_margin = true;
        let accum_dx: f64 = 0.0;
        let accum_dy: f64 = 0.0;
        let had_frame_transform = false;
        let saved_local_clipped: IoRect? = null;
        if (std.c.getenv("WPT_DEBUG_IO") != null) {
            if (clipped == null || root_is_element || sameJsObject(target_doc, root_doc)) {
                std.debug.print("[WPT_IO] skip_cf ti={d} clipped_null={any} root_is_el={any} same_doc={any}\n", .{ ti, clipped == null, root_is_element, sameJsObject(target_doc, root_doc) });
            }
        }
        if (clipped != null && !root_is_element && !sameJsObject(target_doc, root_doc)) {
            // Pre-collect iframe chain so we can propagate outermost frame dimensions down
            // to nested width:100%/height:100%/inset:0 iframes without extra getBoundingClientRect calls.
            let chain_docs: [16]JSValue = undefined;
            let chain_fes: [16]JSValue = undefined;
            let chain_vps: [16]IoRect = undefined;
            let chain_has_vp: [16]bool = undefined;
            let chain_fe_rects: [16]IoRect = undefined;
            let chain_has_fe_rect: [16]bool = undefined;
            let chain_len: usize = 0;
            {
                let scan_doc = JS_DupValue(ctx, target_doc);
                while (chain_len < 16 && isJsObject(scan_doc) && !sameJsObject(scan_doc, root_doc)) {
                    const sfe = getIframeElementForDoc(ctx, scan_doc);
                    if (!isJsObject(sfe)) {
                        JS_FreeValue(ctx, sfe);
                        break;
                    }
                    chain_docs[chain_len] = scan_doc;
                    chain_fes[chain_len] = sfe;
                    chain_has_vp[chain_len] = false;
                    chain_has_fe_rect[chain_len] = false;
                    chain_len += 1;
                    const pdoc = ioGetParentDocForIframe(ctx, sfe, scan_doc);
                    if (!isJsObject(pdoc)) {
                        JS_FreeValue(ctx, pdoc);
                        break;
                    }
                    scan_doc = pdoc;
                }
                if (chain_len == 0 || !sameJsObject(scan_doc, chain_docs[chain_len - 1])) {
                    JS_FreeValue(ctx, scan_doc);
                }
            }
            if (chain_len > 1) {
                let top_i = chain_len;
                let has_parent_vp = false;
                let cur_parent_vp = IoRect{ left: 0.0, top: 0.0, right: vw, bottom: vh, width: vw, height: vh };
                while (top_i > 0) {
                    top_i -= 1;
                    if (!has_parent_vp) {
                        const r = callGetBoundingClientRect(ctx, chain_fes[top_i]);
                        chain_fe_rects[top_i] = r;
                        chain_has_fe_rect[top_i] = true;
                        if (r.width > 0.0 && r.height > 0.0) {
                            cur_parent_vp = IoRect{ left: 0.0, top: 0.0, right: r.width, bottom: r.height, width: r.width, height: r.height };
                        } else {
                            cur_parent_vp = getDocViewportRect(ctx, chain_docs[top_i], vw, vh);
                        }
                        chain_vps[top_i] = cur_parent_vp;
                        chain_has_vp[top_i] = true;
                        has_parent_vp = true;
                    } else {
                        const rvp = ioResolveFrameVpWithParent(ctx, chain_fes[top_i], chain_docs[top_i], cur_parent_vp, vw, vh);
                        chain_vps[top_i] = rvp;
                        chain_has_vp[top_i] = true;
                        cur_parent_vp = rvp;
                    }
                }
            }
            defer {
                let ci: usize = 0;
                while (ci < chain_len) : (ci += 1) {
                    JS_FreeValue(ctx, chain_docs[ci]);
                    JS_FreeValue(ctx, chain_fes[ci]);
                }
            }

            let cur_doc = JS_DupValue(ctx, target_doc);
            let fdepth: usize = 0;
            let tf_buf: [256]u8 = undefined;
            while (fdepth < 16 && clipped != null && isJsObject(cur_doc) && !sameJsObject(cur_doc, root_doc)) : (fdepth += 1) {
                const fe = getIframeElementForDoc(ctx, cur_doc);
                if (!isJsObject(fe)) {
                    if (std.c.getenv("WPT_DEBUG_IO") != null) {
                        std.debug.print("[WPT_IO] fdepth={d}->break no_fe\n", .{fdepth});
                    }
                    JS_FreeValue(ctx, fe);
                    break;
                }
                const fe_conn_v = JS_GetPropertyStr(ctx, fe, "isConnected");
                const fe_conn = if (jsIsException(fe_conn_v)) false else jsToBool(ctx, fe_conn_v);
                if (jsIsException(fe_conn_v)) clearPendingException(ctx) else JS_FreeValue(ctx, fe_conn_v);
                const fe_boxless = isIoNodeBoxless(ctx, fe);
                if (!fe_conn || fe_boxless) {
                    if (std.c.getenv("WPT_DEBUG_IO") != null) {
                        std.debug.print("[WPT_IO] fdepth={d}->break fe_conn={any} fe_boxless={any}\n", .{ fdepth, fe_conn, fe_boxless });
                    }
                    clipped = null;
                    JS_FreeValue(ctx, fe);
                    break;
                }

                // Clip against this iframe's viewport (expanded by scrollMargin while same-origin)
                const frame_vp = if (fdepth < chain_len && chain_has_vp[fdepth]) chain_vps[fdepth] else getDocViewportRect(ctx, cur_doc, vw, vh);
                const fsmT = if (allow_scroll_margin) evalIoMarginPx(data.scroll_margin.tokens[0], frame_vp.height) else 0.0;
                const fsmR = if (allow_scroll_margin) evalIoMarginPx(data.scroll_margin.tokens[1], frame_vp.width) else 0.0;
                const fsmB = if (allow_scroll_margin) evalIoMarginPx(data.scroll_margin.tokens[2], frame_vp.height) else 0.0;
                const fsmL = if (allow_scroll_margin) evalIoMarginPx(data.scroll_margin.tokens[3], frame_vp.width) else 0.0;
                const frame_clip = IoRect{
                    left: frame_vp.left - fsmL,
                    top: frame_vp.top - fsmT,
                    right: frame_vp.right + fsmR,
                    bottom: frame_vp.bottom + fsmB,
                    width: (frame_vp.right + fsmR) - (frame_vp.left - fsmL),
                    height: (frame_vp.bottom + fsmB) - (frame_vp.top - fsmT),
                };
                clipped = clipIoRect(clipped.?, frame_clip);
                if (clipped == null) {
                    if (std.c.getenv("WPT_DEBUG_IO") != null) {
                        std.debug.print("[WPT_IO] fdepth={d}->break frame_clip_null vp=[{d:.1},{d:.1},{d:.1},{d:.1}] t=[{d:.1},{d:.1},{d:.1},{d:.1}]\n", .{ fdepth, frame_vp.left, frame_vp.top, frame_vp.right, frame_vp.bottom, target_rect.left, target_rect.top, target_rect.right, target_rect.bottom });
                    }
                    JS_FreeValue(ctx, fe);
                    break;
                }
                if (fdepth == 0) saved_local_clipped = clipped;

                // Map from iframe coordinate space to parent document coordinate space
                const fe_rect = if (fdepth < chain_len && chain_has_fe_rect[fdepth]) chain_fe_rects[fdepth] else callGetBoundingClientRect(ctx, fe);
                const fe_cs = callGetComputedStyle(ctx, fe);
                let tf_mat = ioMat4Identity();
                let has_tf = false;
                if (isJsObject(fe_cs)) {
                    const tf_s = getCssPropTrimmedLower(ctx, fe_cs, "transform", tf_buf[0..]);
                    has_tf = parseCssTransform4x4(tf_s, &tf_mat);
                }
                JS_FreeValue(ctx, fe_cs);

                if (has_tf) {
                    had_frame_transform = true;
                    const fw = if (frame_vp.width > 0.0) frame_vp.width else fe_rect.width;
                    const fh = if (frame_vp.height > 0.0) frame_vp.height else fe_rect.height;
                    clipped = projectRectThroughIframeTransform(tf_mat, clipped.?, fw, fh, fe_rect);
                    if (clipped == null) {
                        JS_FreeValue(ctx, fe);
                        break;
                    }
                } else {
                    const fe_cl = getPropFloat(ctx, fe, "clientLeft", 0.0);
                    const fe_ct = getPropFloat(ctx, fe, "clientTop", 0.0);
                    const dx = fe_rect.left + fe_cl;
                    const dy = fe_rect.top + fe_ct;
                    accum_dx += dx;
                    accum_dy += dy;
                    if (std.c.getenv("WPT_DEBUG_IO") != null) {
                        std.debug.print("[WPT_IO] fdepth={d} vp=[{d:.1},{d:.1}] fe_rect=[{d:.1},{d:.1},{d:.1}] dx={d:.1} accum_dx={d:.1} clipped_r={d:.1}\n", .{ fdepth, frame_vp.left, frame_vp.right, fe_rect.left, fe_rect.top, fe_rect.width, dx, accum_dx, clipped.?.right });
                    }
                    const cr = clipped.?;
                    clipped = IoRect{
                        left: cr.left + dx,
                        top: cr.top + dy,
                        right: cr.right + dx,
                        bottom: cr.bottom + dy,
                        width: cr.width,
                        height: cr.height,
                    };
                }

                const dbg_io_pdoc = std.c.getenv("WPT_DEBUG_IO") != null;
                let pdoc_src: []const u8 = "none";

                let parent_doc_for_clip = JS_GetPropertyStr(ctx, fe, "_parentDoc");
                if (!jsIsException(parent_doc_for_clip) && isJsObject(parent_doc_for_clip)) {
                    pdoc_src = "fe._parentDoc";
                } else {
                    if (jsIsException(parent_doc_for_clip)) clearPendingException(ctx) else JS_FreeValue(ctx, parent_doc_for_clip);
                    parent_doc_for_clip = JS_GetPropertyStr(ctx, fe, "_ownerDocument");
                    if (!jsIsException(parent_doc_for_clip) && isJsObject(parent_doc_for_clip)) {
                        pdoc_src = "fe._ownerDocument";
                    } else {
                        if (jsIsException(parent_doc_for_clip)) clearPendingException(ctx) else JS_FreeValue(ctx, parent_doc_for_clip);
                        parent_doc_for_clip = JS_GetPropertyStr(ctx, cur_doc, "_parentDocument");
                        if (!jsIsException(parent_doc_for_clip) && isJsObject(parent_doc_for_clip)) {
                            pdoc_src = "cur._parentDocument";
                        } else {
                            if (jsIsException(parent_doc_for_clip)) clearPendingException(ctx) else JS_FreeValue(ctx, parent_doc_for_clip);
                            parent_doc_for_clip = JS_GetPropertyStr(ctx, fe, "ownerDocument");
                            if (!jsIsException(parent_doc_for_clip) && isJsObject(parent_doc_for_clip)) {
                                pdoc_src = "fe.ownerDocument";
                            }
                        }
                    }
                }
                if (dbg_io_pdoc) {
                    const chk_pd = JS_GetPropertyStr(ctx, fe, "_parentDoc");
                    const chk_pd_obj = !jsIsException(chk_pd) && isJsObject(chk_pd);
                    const chk_pd_exc = jsIsException(chk_pd);
                    if (chk_pd_exc) clearPendingException(ctx) else JS_FreeValue(ctx, chk_pd);
                    const chk_od = JS_GetPropertyStr(ctx, fe, "_ownerDocument");
                    const chk_od_obj = !jsIsException(chk_od) && isJsObject(chk_od);
                    const chk_od_exc = jsIsException(chk_od);
                    if (chk_od_exc) clearPendingException(ctx) else JS_FreeValue(ctx, chk_od);
                    const chk_cp = JS_GetPropertyStr(ctx, cur_doc, "_parentDocument");
                    const chk_cp_obj = !jsIsException(chk_cp) && isJsObject(chk_cp);
                    const chk_cp_exc = jsIsException(chk_cp);
                    if (chk_cp_exc) clearPendingException(ctx) else JS_FreeValue(ctx, chk_cp);
                    std.debug.print("[WPT_IO] fdepth={d} pdoc_src='{s}' fe._parentDoc={any}(exc={any}) fe._ownerDocument={any}(exc={any}) cur._parentDocument={any}(exc={any})\n", .{ fdepth, pdoc_src, chk_pd_obj, chk_pd_exc, chk_od_obj, chk_od_exc, chk_cp_obj, chk_cp_exc });
                }
                if (allow_scroll_margin) {
                    if (ioIframeHasOpaqueSandbox(ctx, fe)) {
                        allow_scroll_margin = false;
                    } else if (!jsIsException(parent_doc_for_clip) && isJsObject(parent_doc_for_clip) && !isSameOriginDocs(ctx, cur_doc, parent_doc_for_clip)) {
                        allow_scroll_margin = false;
                    }
                }
                // Walk overflow-clipped ancestors of iframe in parent document
                let panc = getContainingBlockParent(ctx, fe);
                while (clipped != null && isJsObject(panc)) {
                    const pnt_v = JS_GetPropertyStr(ctx, panc, "nodeType");
                    const pnt = if (jsIsException(pnt_v)) 0.0 else toFiniteFloat(ctx, pnt_v, 0.0);
                    if (jsIsException(pnt_v)) clearPendingException(ctx) else JS_FreeValue(ctx, pnt_v);
                    if (pnt != 1.0) break;
                    const panc_cs = callGetComputedStyle(ctx, panc);
                    if (isJsObject(panc_cs)) {
                        let p_clip_x = isOverflowClipped(ctx, panc_cs, "overflowX");
                        let p_clip_y = isOverflowClipped(ctx, panc_cs, "overflowY");
                        if (!p_clip_x && !p_clip_y && isOverflowClipped(ctx, panc_cs, "overflow")) {
                            p_clip_x = true;
                            p_clip_y = true;
                        }
                        if ((p_clip_x || p_clip_y) && (isDisplayTable(ctx, panc_cs) ||
                            (!jsIsException(parent_doc_for_clip) && isJsObject(parent_doc_for_clip) &&
                            isOverflowPropagatedToViewport(ctx, panc, parent_doc_for_clip)))) {
                            p_clip_x = false;
                            p_clip_y = false;
                        }
                        if (p_clip_x || p_clip_y) {
                            const par = getOverflowClipBox(ctx, panc);
                            const psmT = if (allow_scroll_margin) evalIoMarginPx(data.scroll_margin.tokens[0], par.height) else 0.0;
                            const psmR = if (allow_scroll_margin) evalIoMarginPx(data.scroll_margin.tokens[1], par.width) else 0.0;
                            const psmB = if (allow_scroll_margin) evalIoMarginPx(data.scroll_margin.tokens[2], par.height) else 0.0;
                            const psmL = if (allow_scroll_margin) evalIoMarginPx(data.scroll_margin.tokens[3], par.width) else 0.0;
                            const pcl_l = if (p_clip_x) par.left - psmL else -1.0e15;
                            const pcl_r = if (p_clip_x) par.right + psmR else 1.0e15;
                            const pcl_t = if (p_clip_y) par.top - psmT else -1.0e15;
                            const pcl_b = if (p_clip_y) par.bottom + psmB else 1.0e15;
                            const pclip_box = IoRect{
                                left: pcl_l,
                                top: pcl_t,
                                right: pcl_r,
                                bottom: pcl_b,
                                width: pcl_r - pcl_l,
                                height: pcl_b - pcl_t,
                            };
                            clipped = clipIoRect(clipped.?, pclip_box);
                        }
                    }
                    JS_FreeValue(ctx, panc_cs);
                    const next_panc = getContainingBlockParent(ctx, panc);
                    JS_FreeValue(ctx, panc);
                    panc = next_panc;
                }
                JS_FreeValue(ctx, panc);
                JS_FreeValue(ctx, fe);
                if (!jsIsException(parent_doc_for_clip) && isJsObject(parent_doc_for_clip)) {
                    if (std.c.getenv("WPT_DEBUG_IO") != null) {
                        const next_same_root = sameJsObject(parent_doc_for_clip, root_doc);
                        const next_fe = getIframeElementForDoc(ctx, parent_doc_for_clip);
                        const next_has_fe = isJsObject(next_fe);
                        JS_FreeValue(ctx, next_fe);
                        const cur_url_v = JS_GetPropertyStr(ctx, cur_doc, "URL");
                        const par_url_v = JS_GetPropertyStr(ctx, parent_doc_for_clip, "URL");
                        let clen: usize = 0;
                        let plen: usize = 0;
                        const cur_url_p = JS_ToCStringLen2(ctx, &clen, cur_url_v, 0);
                        const par_url_p = JS_ToCStringLen2(ctx, &plen, par_url_v, 0);
                        let cur_s: []const u8 = "";
                        let par_s: []const u8 = "";
                        if (p := cur_url_p) cur_s = unsafe { p[0..clen] };
                        if (p := par_url_p) par_s = unsafe { p[0..plen] };
                        std.debug.print("[WPT_IO] fdepth={d}->next same_root={any} has_fe={any} clipped_null={any} cur='{s}' par='{s}'\n", .{ fdepth, next_same_root, next_has_fe, clipped == null, cur_s, par_s });
                        if (p := cur_url_p) JS_FreeCString(ctx, p);
                        if (p := par_url_p) JS_FreeCString(ctx, p);
                        JS_FreeValue(ctx, cur_url_v);
                        JS_FreeValue(ctx, par_url_v);
                    }
                    JS_FreeValue(ctx, cur_doc);
                    cur_doc = parent_doc_for_clip;
                } else {
                    if (std.c.getenv("WPT_DEBUG_IO") != null) {
                        std.debug.print("[WPT_IO] fdepth={d}->break parent_doc_invalid exc={any}\n", .{ fdepth, jsIsException(parent_doc_for_clip) });
                    }
                    if (jsIsException(parent_doc_for_clip)) clearPendingException(ctx) else JS_FreeValue(ctx, parent_doc_for_clip);
                    break;
                }
            }
            JS_FreeValue(ctx, cur_doc);
        }

        if (c_box := clipped) {
            const eff_root_clip = if (is_cross_origin_target) base_root else if (!root_is_element && !allow_scroll_margin) expanded_root else root_clip_box;
            clipped = clipIoRect(c_box, eff_root_clip);
        }

        // Convert intersectionRect back to target's coordinate space if translated across iframes
        if (c_box := clipped) {
            if (had_frame_transform) {
                if (sl := saved_local_clipped) {
                    clipped = sl;
                }
            } else if (accum_dx != 0.0 || accum_dy != 0.0) {
                clipped = IoRect{
                    left: c_box.left - accum_dx,
                    top: c_box.top - accum_dy,
                    right: c_box.right - accum_dx,
                    bottom: c_box.bottom - accum_dy,
                    width: c_box.width,
                    height: c_box.height,
                };
            }
        }

        const geom_intersecting = clipped != null;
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
            if (if (th == 0.0) geom_intersecting else ratio >= th) {
                thresh_idx = i32(thi);
            }
        }

        const is_intersecting = thresh_idx >= 0;
        let is_visible = false;
        if (data.track_visibility && is_intersecting) {
            if (c_box := clipped) {
                is_visible = computeTargetVisibility(ctx, target, target_doc, c_box);
            }
        }
        JS_FreeValue(ctx, target_doc);

        const key_str = std.fmt.allocPrint(
            std.heap.c_allocator,
            "{}|{}|{}",
            .{ is_intersecting, thresh_idx, is_visible },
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
                unsafe { std.heap.c_allocator.free(lk); }
            }
            data.targets.items[ti].last_key = key_str;

            const rb_rect = if (is_cross_origin_target)
                jsNull()
            else
                makeDOMRectReadOnly(ctx, expanded_root.left, expanded_root.top, expanded_root.width, expanded_root.height);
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
                is_visible,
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
            unsafe { std.heap.c_allocator.free(ks); }
        }
    }

    if (entry_count > 0 || data.last_eval_ms == 0.0) {
        data.last_eval_ms = now_ms;
    }

    if (entry_count > 0) {
        let cb_args: [2]JSValue = [new_entries, obs_val];
        const res = unsafe { JS_Call(ctx, data.callback, obs_val, 2, @ptrCast(&cb_args)) };
        if (jsIsException(res)) {
            const exc = JS_GetException(ctx);
            reportObserverError(ctx, data.callback, exc);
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
    const ptr = JS_GetOpaque(obs_val, g_io_class_id);
    if (std.c.getenv("WPT_DEBUG_IO") != null) {
        std.debug.print("[WPT_IO] enter qjs_io_microtask_job has_ptr={any}\n", .{ptr != null});
    }
    if (p := ptr) {
        const data = unsafe { @as(*IoData, @ptrCast(p)) };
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
            data.poll_count += 1;
            flushIntersectionObserversForCtx(ctx);
            if (data.targets.items.len > 0 && data.poll_count < 30) {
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
    const poll_ms: i32 = if (data.delay > 0) 25 else 50;
    let args: [2]JSValue = [cb, jsInt(poll_ms)];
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
    let thresh_list = ManagedVec<f64>.init(std.heap.c_allocator);
    let thresh_ok = true;
    if (!jsIsUndefined(opts)) {
        const tv = JS_GetPropertyStr(ctx, opts, "threshold");
        if (jsIsException(tv)) {
            JS_FreeValue(ctx, root);
            return tv;
        }
        if (jsIsUndefined(tv) || jsIsNull(tv)) {
            * = thresh_list.push(0.0) catch { thresh_ok = false; };
        } else if (JS_IsArray(tv)) {
            const len_v = JS_GetPropertyStr(ctx, tv, "length");
            const len = if (jsIsException(len_v)) 0.0 else toFiniteFloat(ctx, len_v, 0.0);
            if (jsIsException(len_v)) clearPendingException(ctx); else JS_FreeValue(ctx, len_v);
            const n = usize(if (len > 0.0) len else 0.0);
            if (n == 0) {
                * = thresh_list.push(0.0) catch { thresh_ok = false; };
            } else {
                let idx: usize = 0;
                while (idx < n) : (idx += 1) {
                    const elem = JS_GetPropertyUint32(ctx, tv, u32(idx));
                    if (jsIsException(elem)) {
                        JS_FreeValue(ctx, tv);
                        JS_FreeValue(ctx, root);
                        return elem;
                    }
                    const num_opt = toNumberStrict(ctx, elem);
                    JS_FreeValue(ctx, elem);
                    if (num_opt == null) {
                        JS_FreeValue(ctx, tv);
                        JS_FreeValue(ctx, root);
                        return jsException();
                    }
                    const f = f64(f32(num_opt.?));
                    if (!std.math.isFinite(f)) {
                        JS_FreeValue(ctx, tv);
                        JS_FreeValue(ctx, root);
                        return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserver': The provided double value is non-finite.");
                    }
                    * = thresh_list.push(f) catch { thresh_ok = false; };
                }
            }
        } else {
            const num_opt = toNumberStrict(ctx, tv);
            if (num_opt == null) {
                JS_FreeValue(ctx, tv);
                JS_FreeValue(ctx, root);
                return jsException();
            }
            const f = f64(f32(num_opt.?));
            if (!std.math.isFinite(f)) {
                JS_FreeValue(ctx, tv);
                JS_FreeValue(ctx, root);
                return webidlThrowTypeError(ctx, "Failed to construct 'IntersectionObserver': The provided double value is non-finite.");
            }
            * = thresh_list.push(f) catch { thresh_ok = false; };
        }
        JS_FreeValue(ctx, tv);
    } else {
        * = thresh_list.push(0.0) catch { thresh_ok = false; };
    }

    if (!thresh_ok) {
        JS_FreeValue(ctx, root);
        return jsException();
    }

    // rootMargin & scrollMargin
    let rm_ob = OwnedBytes.init(std.heap.c_allocator);
    let sm_ob = OwnedBytes.init(std.heap.c_allocator);

    if (!jsIsUndefined(opts)) {
        const rmv = JS_GetPropertyStr(ctx, opts, "rootMargin");
        if (!jsIsException(rmv)) {
            if (!jsIsUndefined(rmv) && !jsIsNull(rmv)) {
                if (s := jsValToAllocString(ctx, rmv)) {
                    rm_ob.clear();
                    rm_ob.appendSlice(s) catch {};
                    unsafe { std.heap.c_allocator.free(s); }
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
                    sm_ob.clear();
                    sm_ob.appendSlice(s) catch {};
                    unsafe { std.heap.c_allocator.free(s); }
                }
            }
            JS_FreeValue(ctx, smv);
        } else {
            clearPendingException(ctx);
        }
    }

    const rm_parsed_opt = parseIoMarginTokens(rm_ob.asSlice());
    if (rm_parsed_opt == null) {
        JS_FreeValue(ctx, root);
        return webidlThrowDOMException(ctx, "Failed to construct 'IntersectionObserver': Invalid rootMargin.", "SyntaxError");
    }
    const rm_parsed = rm_parsed_opt.?;

    const sm_parsed_opt = parseIoMarginTokens(sm_ob.asSlice());
    if (sm_parsed_opt == null) {
        unsafe { std.heap.c_allocator.free(rm_parsed.text); }
        JS_FreeValue(ctx, root);
        return webidlThrowDOMException(ctx, "Failed to construct 'IntersectionObserver': Invalid scrollMargin.", "SyntaxError");
    }
    const sm_parsed = sm_parsed_opt.?;

    for (th of thresh_list.items) {
        if (th < 0.0 || th > 1.0) {
            unsafe {
                std.heap.c_allocator.free(rm_parsed.text);
                std.heap.c_allocator.free(sm_parsed.text);
            }
            JS_FreeValue(ctx, root);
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

    const thresholds_slice = thresh_list.toOwnedSlice() catch {
        unsafe {
            std.heap.c_allocator.free(rm_parsed.text);
            std.heap.c_allocator.free(sm_parsed.text);
        }
        JS_FreeValue(ctx, root);
        return jsException();
    };

    // Build frozen JS array for thresholds
    const th_arr = JS_NewArray(ctx);
    if (jsIsException(th_arr)) {
        unsafe {
            std.heap.c_allocator.free(thresholds_slice);
            std.heap.c_allocator.free(rm_parsed.text);
            std.heap.c_allocator.free(sm_parsed.text);
        }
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
        unsafe {
            std.heap.c_allocator.free(thresholds_slice);
            std.heap.c_allocator.free(rm_parsed.text);
            std.heap.c_allocator.free(sm_parsed.text);
        }
        JS_FreeValue(ctx, root);
        return obj;
    }

    // QuickJS opaque state freed by qjs_io_finalizer
    let data = unsafe { std.heap.c_allocator.create(IoData) } catch {
        JS_FreeValue(ctx, th_arr);
        unsafe {
            std.heap.c_allocator.free(thresholds_slice);
            std.heap.c_allocator.free(rm_parsed.text);
            std.heap.c_allocator.free(sm_parsed.text);
        }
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
        targets: ManagedVec<IoTargetInfo>.init(std.heap.c_allocator),
        records: ManagedVec<JSValue>.init(std.heap.c_allocator),
        pending_microtask: false,
        poll_scheduled: false,
        poll_count: 0,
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
        data.targets.push(IoTargetInfo{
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
    if (std.c.getenv("WPT_DEBUG_IO") != null) {
        std.debug.print("[WPT_IO] observe targets={d} pending_mt={any} poll_sched={any}\n", .{ data.targets.items.len, data.pending_microtask, data.poll_scheduled });
    }
    return jsUndefined();
}

@c fn qjs_io_unobserve(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_io_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*IoData, @ptrCast(ptr.?)) };
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'unobserve' on 'IntersectionObserver': 1 argument required, but only 0 present.");
    }
    const el = getArg(argc, argv, 0);
    if (!isJsObject(el)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'unobserve' on 'IntersectionObserver': parameter 1 is not of type 'Element'.");
    }
    const nt_v = JS_GetPropertyStr(ctx, el, "nodeType");
    const nt = if (jsIsException(nt_v)) 0.0 else toFiniteFloat(ctx, nt_v, 0.0);
    if (jsIsException(nt_v)) clearPendingException(ctx) else JS_FreeValue(ctx, nt_v);
    if (nt != 1.0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'unobserve' on 'IntersectionObserver': parameter 1 is not of type 'Element'.");
    }

    let idx: usize = 0;
    while (idx < data.targets.items.len) : (idx += 1) {
        if (sameJsObject(data.targets.items[idx].target, el)) {
            const removed = data.targets.orderedRemove(idx);
            JS_FreeValue(ctx, removed.target);
            if (lk := removed.last_key) {
                unsafe { std.heap.c_allocator.free(lk); }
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
            unsafe { std.heap.c_allocator.free(lk); }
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
    targets: ManagedVec<RoTargetInfo>;
    disconnected: bool;
    pending_microtask: bool;
    poll_scheduled: bool;
    poll_count: u32;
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
        data.targets.deinit();
        unsafe { std.heap.c_allocator.destroy(data); } // QuickJS GC finalizer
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
        defer unsafe { std.heap.c_allocator.free(s); }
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
        defer unsafe { std.heap.c_allocator.free(s); }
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

    // QuickJS opaque state freed by qjs_ro_finalizer
    let data = unsafe { std.heap.c_allocator.create(RoData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = RoData{
        callback: JS_DupValue(ctx, callback),
        targets: ManagedVec<RoTargetInfo>.init(std.heap.c_allocator),
        disconnected: false,
        pending_microtask: false,
        poll_scheduled: false,
        poll_count: 0,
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
        data.targets.push(RoTargetInfo{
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

    // Export qjs_obs_get_bounding_client_rect so qjs_install_element_extensions installs it as
    // the outermost wrapper (Layer 3 -> element_ext_impl Layer 2 -> dom_binding Layer 1).
    webidlDefineMethod(ctx, global_obj, "__capsurf_obs_gbr_fn", qjs_obs_get_bounding_client_rect, 0);

    registerObservableClasses(ctx, global_obj);
}
