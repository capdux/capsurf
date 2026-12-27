// src/js/impl/geo_audio_impl.cp
// Native CP implementation for Geolocation, GeolocationPositionError,
// __capsurf_geolocation_instance, and AudioContext / webkitAudioContext.

import { ManagedVec } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetRuntime,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_NewPromiseCapability,
    JS_GetException,
    JS_Call,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    jsInt,
    jsFloat,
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
    webidlThrowTypeError,
    webidlDefineMethod,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";
import { getHostMilliTimestamp } from "../../eval/host_clock.cp";

let g_geo_pos_err_class_id: u32 = 0;
let g_geolocation_class_id: u32 = 0;
let g_audio_ctx_class_id: u32 = 0;

struct WatchTimerEntry {
    id: i32;
    timer_val: JSValue;
}

struct GeolocationData {
    next_watch_id: i32;
    watch_timers: ManagedVec<WatchTimerEntry>;
}

// ---------------------------------------------------------------------------
// Generic helpers
// ---------------------------------------------------------------------------

fn gaGetArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) return unsafe { argv[idx] };
    return jsUndefined();
}

fn gaClearException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn gaMountGlobal(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: JSValue) {
    * = unsafe { JS_SetPropertyStr(ctx, global, name, JS_DupValue(ctx, val)) };
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (!jsIsUndefined(gt) && !jsIsException(gt) && gt.tag == JS_TAG_OBJECT) {
        * = unsafe { JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val)) };
    }
    JS_FreeValue(ctx, gt);
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (!jsIsUndefined(win) && !jsIsException(win) && win.tag == JS_TAG_OBJECT) {
        * = unsafe { JS_SetPropertyStr(ctx, win, name, JS_DupValue(ctx, val)) };
    }
    JS_FreeValue(ctx, win);
}

fn gaReadNumber(ctx: *JSContext, val: JSValue): f64? {
    if (val.tag != JS_TAG_INT && val.tag != JS_TAG_FLOAT64) return null;
    let out: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &out, val) } != 0) {
        gaClearException(ctx);
        return null;
    }
    return out;
}

fn gaScheduleTimeout0(ctx: *JSContext, cb: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const st = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
    defer JS_FreeValue(ctx, st);
    if (JS_IsFunction(ctx, st)) {
        let args: [2]JSValue = [cb, jsInt(0)];
        const r = unsafe { JS_Call(ctx, st, jsUndefined(), 2, @ptrCast(&args[0])) };
        if (jsIsException(r)) {
            gaClearException(ctx);
            return jsUndefined();
        }
        return r;
    }
    return jsUndefined();
}

fn gaClearTimeout(ctx: *JSContext, tid: JSValue) {
    if (jsIsUndefined(tid) || jsIsNull(tid)) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ct = unsafe { JS_GetPropertyStr(ctx, g, "clearTimeout") };
    defer JS_FreeValue(ctx, ct);
    if (JS_IsFunction(ctx, ct)) {
        let args: [1]JSValue = [tid];
        const r = unsafe { JS_Call(ctx, ct, jsUndefined(), 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) {
            gaClearException(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

fn gaPromiseResolve(ctx: *JSContext, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    if (!jsIsUndefined(p_ctor) && !jsIsException(p_ctor)) {
        const res_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") };
        defer JS_FreeValue(ctx, res_fn);
        if (JS_IsFunction(ctx, res_fn)) {
            let args: [1]JSValue = [val];
            return unsafe { JS_Call(ctx, res_fn, p_ctor, 1, @ptrCast(&args[0])) };
        }
    }
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) return p;
    let rargs: [1]JSValue = [val];
    const rr = unsafe { JS_Call(ctx, rf[0], jsUndefined(), 1, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, rr);
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

// ---------------------------------------------------------------------------
// GeolocationPositionError
// ---------------------------------------------------------------------------

@c fn qjs_geo_pos_err_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn gaMakeGeoPosError(ctx: *JSContext, code: i32, msg: []const u8): JSValue {
    let obj = JS_NewObjectClass(ctx, g_geo_pos_err_class_id);
    if (jsIsException(obj)) {
        gaClearException(ctx);
        obj = JS_NewObject(ctx);
    }
    if (jsIsException(obj)) return obj;
    * = unsafe { JS_SetPropertyStr(ctx, obj, "code", jsInt(code)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "message", jsNewString(ctx, msg)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "PERMISSION_DENIED", jsInt(1)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "POSITION_UNAVAILABLE", jsInt(2)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "TIMEOUT", jsInt(3)) };
    return obj;
}

// ---------------------------------------------------------------------------
// Geolocation
// ---------------------------------------------------------------------------

@c fn qjs_geolocation_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_geolocation_class_id)) {
        const d = unsafe { @as(*GeolocationData, @ptrCast(ptr)) };
        for (entry of d.watch_timers.items) {
            JS_MarkValue(rt, entry.timer_val, mark_func);
        }
    }
}

@c fn qjs_geolocation_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_geolocation_class_id)) {
        const d = unsafe { @as(*GeolocationData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        for (entry of d.watch_timers.items) {
            JS_FreeValueRT(rt, entry.timer_val);
        }
        d.watch_timers.deinit();
        // QuickJS GC opaque state lifetime is owned by this finalizer.
        unsafe { alloc.destroy(d); }
    }
}

fn gaCreateGeolocationInstance(ctx: *JSContext): JSValue {
    const obj = JS_NewObjectClass(ctx, g_geolocation_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    // QuickJS GC opaque state lifetime is owned by qjs_geolocation_finalizer.
    let d = unsafe { alloc.create(GeolocationData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    d.next_watch_id = 1;
    d.watch_timers = ManagedVec<WatchTimerEntry>.init(alloc);
    JS_SetOpaque(obj, unsafe { @ptrCast(d) });
    return obj;
}

@c fn qjs_geolocation_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn gaGetGeoOverride(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    if (!jsIsUndefined(gt) && !jsIsException(gt) && gt.tag == JS_TAG_OBJECT) {
        const ov = unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_geo_override") };
        if (!jsIsUndefined(ov) && !jsIsNull(ov) && !jsIsException(ov)) {
            JS_FreeValue(ctx, gt);
            return ov;
        }
        if (jsIsException(ov)) gaClearException(ctx);
        else JS_FreeValue(ctx, ov);
    } else if (jsIsException(gt)) {
        gaClearException(ctx);
    }
    JS_FreeValue(ctx, gt);

    const ov2 = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_geo_override") };
    if (jsIsException(ov2)) {
        gaClearException(ctx);
        return jsUndefined();
    }
    return ov2;
}

fn gaMakePositionObj(ctx: *JSContext, lat: f64, lon: f64, acc: f64, include_null_extras: bool): JSValue {
    const pos = JS_NewObject(ctx);
    if (jsIsException(pos)) return pos;
    const coords = JS_NewObject(ctx);
    if (jsIsException(coords)) {
        JS_FreeValue(ctx, pos);
        return coords;
    }
    * = unsafe { JS_SetPropertyStr(ctx, coords, "latitude", jsFloat(lat)) };
    * = unsafe { JS_SetPropertyStr(ctx, coords, "longitude", jsFloat(lon)) };
    * = unsafe { JS_SetPropertyStr(ctx, coords, "accuracy", jsFloat(acc)) };
    if (include_null_extras) {
        * = unsafe { JS_SetPropertyStr(ctx, coords, "altitude", jsNull()) };
        * = unsafe { JS_SetPropertyStr(ctx, coords, "altitudeAccuracy", jsNull()) };
        * = unsafe { JS_SetPropertyStr(ctx, coords, "heading", jsNull()) };
        * = unsafe { JS_SetPropertyStr(ctx, coords, "speed", jsNull()) };
    }
    * = unsafe { JS_SetPropertyStr(ctx, pos, "coords", coords) };
    const ts_ms = @as(f64, @floatFromInt(getHostMilliTimestamp()));
    * = unsafe { JS_SetPropertyStr(ctx, pos, "timestamp", jsFloat(ts_ms)) };
    return pos;
}

fn gaInvokeGeoCallbacks(ctx: *JSContext, success_fn: JSValue, error_fn: JSValue, fallback_success: bool) {
    const ov = gaGetGeoOverride(ctx);
    defer JS_FreeValue(ctx, ov);

    if (ov.tag == JS_TAG_OBJECT) {
        const lat_v = unsafe { JS_GetPropertyStr(ctx, ov, "latitude") };
        const lon_v = unsafe { JS_GetPropertyStr(ctx, ov, "longitude") };
        const lat_opt = gaReadNumber(ctx, lat_v);
        const lon_opt = gaReadNumber(ctx, lon_v);
        JS_FreeValue(ctx, lat_v);
        JS_FreeValue(ctx, lon_v);

        if (lat := lat_opt) {
            if (lon := lon_opt) {
                const acc_v = unsafe { JS_GetPropertyStr(ctx, ov, "accuracy") };
                const acc_opt = gaReadNumber(ctx, acc_v);
                JS_FreeValue(ctx, acc_v);
                const acc = acc_opt ?? 1.0;

                if (JS_IsFunction(ctx, success_fn)) {
                    const pos = gaMakePositionObj(ctx, lat, lon, acc, true);
                    if (!jsIsException(pos)) {
                        let args: [1]JSValue = [pos];
                        const r = unsafe { JS_Call(ctx, success_fn, jsUndefined(), 1, @ptrCast(&args[0])) };
                        if (jsIsException(r)) gaClearException(ctx);
                        else JS_FreeValue(ctx, r);
                        JS_FreeValue(ctx, pos);
                    } else {
                        gaClearException(ctx);
                    }
                }
                return;
            }
        }
    }

    if (JS_IsFunction(ctx, error_fn)) {
        const err_obj = gaMakeGeoPosError(ctx, 1, "User denied Geolocation");
        if (!jsIsException(err_obj)) {
            let args: [1]JSValue = [err_obj];
            const r = unsafe { JS_Call(ctx, error_fn, jsUndefined(), 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) gaClearException(ctx);
            else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, err_obj);
        } else {
            gaClearException(ctx);
        }
    } else if (fallback_success && JS_IsFunction(ctx, success_fn)) {
        const pos = gaMakePositionObj(ctx, 0.0, 0.0, 1.0, false);
        if (!jsIsException(pos)) {
            let args: [1]JSValue = [pos];
            const r = unsafe { JS_Call(ctx, success_fn, jsUndefined(), 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) gaClearException(ctx);
            else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, pos);
        } else {
            gaClearException(ctx);
        }
    }
}

@c fn qjs_geo_get_current_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const success_fn = unsafe { func_data[0] };
    const error_fn = unsafe { func_data[1] };
    gaInvokeGeoCallbacks(ctx, success_fn, error_fn, true);
    return jsUndefined();
}

@c fn qjs_geo_watch_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const geo_obj = unsafe { func_data[0] };
    const success_fn = unsafe { func_data[1] };
    const error_fn = unsafe { func_data[2] };
    const id_val = unsafe { func_data[3] };

    let watch_id: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &watch_id, id_val) };

    if (ptr := JS_GetOpaque(geo_obj, g_geolocation_class_id)) {
        const d = unsafe { @as(*GeolocationData, @ptrCast(ptr)) };
        let i: usize = 0;
        while (i < d.watch_timers.items.len) : (i += 1) {
            if (d.watch_timers.items[i].id == watch_id) {
                if (removed := d.watch_timers.swapRemove(i)) {
                    JS_FreeValue(ctx, removed.timer_val);
                }
                break;
            }
        }
    }

    gaInvokeGeoCallbacks(ctx, success_fn, error_fn, false);
    return jsUndefined();
}

@c fn qjs_geo_get_current_position(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const success_fn = gaGetArg(argc, argv, 0);
    const error_fn = gaGetArg(argc, argv, 1);
    let fd: [2]JSValue = [success_fn, error_fn];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_geo_get_current_cb, "geoCurrentCb", 0, 0, 2, @ptrCast(&fd[0])) };
    const tid = gaScheduleTimeout0(ctx, cb);
    JS_FreeValue(ctx, tid);
    JS_FreeValue(ctx, cb);
    return jsUndefined();
}

@c fn qjs_geo_watch_position(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_geolocation_class_id);
    if (ptr == null) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const d = unsafe { @as(*GeolocationData, @ptrCast(ptr)) };
    const id = d.next_watch_id;
    d.next_watch_id += 1;

    const success_fn = gaGetArg(argc, argv, 0);
    const error_fn = gaGetArg(argc, argv, 1);
    let fd: [4]JSValue = [this_val, success_fn, error_fn, jsInt(id)];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_geo_watch_cb, "geoWatchCb", 0, 0, 4, @ptrCast(&fd[0])) };
    const tid = gaScheduleTimeout0(ctx, cb);
    JS_FreeValue(ctx, cb);

    d.watch_timers.push(WatchTimerEntry{
        id: id,
        timer_val: tid,
    }) catch {
        JS_FreeValue(ctx, tid);
    };

    return jsInt(id);
}

@c fn qjs_geo_clear_watch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_geolocation_class_id);
    if (ptr == null) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) return jsUndefined();
    let watch_id: i32 = 0;
    if (unsafe { JS_ToInt32(ctx, &watch_id, argv[0]) } != 0) {
        gaClearException(ctx);
        return jsUndefined();
    }
    const d = unsafe { @as(*GeolocationData, @ptrCast(ptr)) };
    let i: usize = 0;
    while (i < d.watch_timers.items.len) : (i += 1) {
        if (d.watch_timers.items[i].id == watch_id) {
            if (removed := d.watch_timers.swapRemove(i)) {
                gaClearTimeout(ctx, removed.timer_val);
                JS_FreeValue(ctx, removed.timer_val);
            }
            break;
        }
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// AudioContext
// ---------------------------------------------------------------------------

@c fn qjs_audio_ctx_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const obj = JS_NewObjectClass(ctx, g_audio_ctx_class_id);
    if (!jsIsException(obj)) {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "state", jsNewString(ctx, "running")); }
    }
    return obj;
}

@c fn qjs_audio_node_connect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc > 0) return JS_DupValue(ctx, unsafe { argv[0] });
    return jsUndefined();
}

@c fn qjs_audio_node_disconnect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

fn gaMakeAudioNode(ctx: *JSContext, this_val: JSValue): JSValue {
    const node = JS_NewObject(ctx);
    if (jsIsException(node)) return node;
    unsafe { * = JS_SetPropertyStr(ctx, node, "context", JS_DupValue(ctx, this_val)); }
    webidlDefineMethod(ctx, node, "connect", qjs_audio_node_connect, 1);
    webidlDefineMethod(ctx, node, "disconnect", qjs_audio_node_disconnect, 0);
    return node;
}

@c fn qjs_audio_ctx_create_gain(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return JS_NewObject(ctx);
}

@c fn qjs_audio_ctx_create_media_element_source(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const node = gaMakeAudioNode(ctx, this_val);
    if (jsIsException(node)) return node;
    if (argc > 0) {
        unsafe { * = JS_SetPropertyStr(ctx, node, "mediaElement", JS_DupValue(ctx, argv[0])); }
    }
    return node;
}

@c fn qjs_audio_ctx_create_script_processor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const node = gaMakeAudioNode(ctx, this_val);
    if (jsIsException(node)) return node;
    let buf_size: i32 = 0;
    if (argc > 0 && unsafe { JS_ToInt32(ctx, &buf_size, argv[0]) } != 0) {
        gaClearException(ctx);
        buf_size = 0;
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, node, "bufferSize", jsInt(buf_size));
        * = JS_SetPropertyStr(ctx, node, "onaudioprocess", jsNull());
    }
    return node;
}

@c fn qjs_audio_ctx_decode_audio_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn qjs_audio_ctx_suspend(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "state", jsNewString(ctx, "suspended")); }
    }
    return gaPromiseResolve(ctx, jsUndefined());
}

@c fn qjs_audio_ctx_resume(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "state", jsNewString(ctx, "running")); }
    }
    return gaPromiseResolve(ctx, jsUndefined());
}

@c fn qjs_audio_ctx_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "state", jsNewString(ctx, "closed")); }
    }
    return gaPromiseResolve(ctx, jsUndefined());
}

// ---------------------------------------------------------------------------
// Public registration entrypoint
// ---------------------------------------------------------------------------

pub fn registerGeoAudioClasses(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };

    // 1. GeolocationPositionError
    if (g_geo_pos_err_class_id == 0) {
        * = JS_NewClassID(rt, &g_geo_pos_err_class_id);
    }
    let err_def = JSClassDef{
        class_name: "GeolocationPositionError",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_geo_pos_err_class_id, &err_def);
    webidlRegisterDescriptor(g_geo_pos_err_class_id, 0, "GeolocationPositionError");

    const err_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, err_proto, "GeolocationPositionError");
    JS_SetClassProto(ctx, g_geo_pos_err_class_id, err_proto);

    const err_ctor = unsafe { JS_NewCFunction2(ctx, qjs_geo_pos_err_ctor, "GeolocationPositionError", 0, JS_CFUNC_constructor, 0) };
    JS_SetConstructor(ctx, err_ctor, err_proto);
    webidlDefineConstant(ctx, err_ctor, err_proto, "PERMISSION_DENIED", 1);
    webidlDefineConstant(ctx, err_ctor, err_proto, "POSITION_UNAVAILABLE", 2);
    webidlDefineConstant(ctx, err_ctor, err_proto, "TIMEOUT", 3);
    gaMountGlobal(ctx, global, "GeolocationPositionError", err_ctor);
    JS_FreeValue(ctx, err_ctor);

    // 2. Geolocation & __capsurf_geolocation_instance
    if (g_geolocation_class_id == 0) {
        * = JS_NewClassID(rt, &g_geolocation_class_id);
    }
    let geo_def = JSClassDef{
        class_name: "Geolocation",
        finalizer: qjs_geolocation_finalizer,
        gc_mark: qjs_geolocation_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_geolocation_class_id, &geo_def);
    webidlRegisterDescriptor(g_geolocation_class_id, 0, "Geolocation");

    const geo_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, geo_proto, "getCurrentPosition", qjs_geo_get_current_position, 1);
    webidlDefineMethod(ctx, geo_proto, "watchPosition", qjs_geo_watch_position, 1);
    webidlDefineMethod(ctx, geo_proto, "clearWatch", qjs_geo_clear_watch, 1);
    webidlDefineToStringTag(ctx, geo_proto, "Geolocation");
    JS_SetClassProto(ctx, g_geolocation_class_id, geo_proto);

    const geo_ctor = unsafe { JS_NewCFunction2(ctx, qjs_geolocation_ctor, "Geolocation", 0, JS_CFUNC_constructor, 0) };
    JS_SetConstructor(ctx, geo_ctor, geo_proto);
    gaMountGlobal(ctx, global, "Geolocation", geo_ctor);
    JS_FreeValue(ctx, geo_ctor);

    const geo_instance = gaCreateGeolocationInstance(ctx);
    if (!jsIsException(geo_instance)) {
        gaMountGlobal(ctx, global, "__capsurf_geolocation_instance", geo_instance);
        JS_FreeValue(ctx, geo_instance);
    } else {
        gaClearException(ctx);
    }

    // 3. AudioContext & webkitAudioContext
    if (g_audio_ctx_class_id == 0) {
        * = JS_NewClassID(rt, &g_audio_ctx_class_id);
    }
    let audio_def = JSClassDef{
        class_name: "AudioContext",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_audio_ctx_class_id, &audio_def);
    webidlRegisterDescriptor(g_audio_ctx_class_id, 0, "AudioContext");

    const audio_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, audio_proto, "createGain", qjs_audio_ctx_create_gain, 0);
    webidlDefineMethod(ctx, audio_proto, "createMediaElementSource", qjs_audio_ctx_create_media_element_source, 1);
    webidlDefineMethod(ctx, audio_proto, "createScriptProcessor", qjs_audio_ctx_create_script_processor, 0);
    webidlDefineMethod(ctx, audio_proto, "decodeAudioData", qjs_audio_ctx_decode_audio_data, 0);
    webidlDefineMethod(ctx, audio_proto, "suspend", qjs_audio_ctx_suspend, 0);
    webidlDefineMethod(ctx, audio_proto, "resume", qjs_audio_ctx_resume, 0);
    webidlDefineMethod(ctx, audio_proto, "close", qjs_audio_ctx_close, 0);
    webidlDefineToStringTag(ctx, audio_proto, "AudioContext");
    JS_SetClassProto(ctx, g_audio_ctx_class_id, audio_proto);

    const audio_ctor = unsafe { JS_NewCFunction2(ctx, qjs_audio_ctx_ctor, "AudioContext", 0, JS_CFUNC_constructor, 0) };
    JS_SetConstructor(ctx, audio_ctor, audio_proto);
    gaMountGlobal(ctx, global, "AudioContext", audio_ctor);
    gaMountGlobal(ctx, global, "webkitAudioContext", audio_ctor);
    JS_FreeValue(ctx, audio_ctor);
}
