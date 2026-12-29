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
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetRuntime,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_NewPromiseCapability,
    JS_GetException,
    JS_Call,
    JS_CallConstructor,
    JS_ToInt32,
    JS_ToFloat64,
    JS_ToBool,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    jsBool,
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
let g_audio_node_class_id: u32 = 0;
let g_audio_buffer_class_id: u32 = 0;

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
// AudioBuffer / AudioNode / AudioContext
// ---------------------------------------------------------------------------

fn gaIsStateString(ctx: *JSContext, obj: JSValue, expected: []const u8): bool {
    const sv = unsafe { JS_GetPropertyStr(ctx, obj, "state") };
    defer JS_FreeValue(ctx, sv);
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, sv, 0);
    if (sptr == null) return false;
    defer JS_FreeCString(ctx, sptr);
    return std.mem.eql(u8, unsafe { sptr.?[0..slen] }, expected);
}

fn gaGetArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (arr.tag != JS_TAG_OBJECT || jsIsNull(arr)) return 0;
    const lv = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (unsafe { JS_ToInt32(ctx, &n, lv) } != 0) {
        gaClearException(ctx);
        return 0;
    }
    if (n <= 0) return 0;
    return @as(u32, @intCast(n));
}

fn gaNewFloat32Array(ctx: *JSContext, length: i32): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const f32_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Float32Array") };
    defer JS_FreeValue(ctx, f32_ctor);
    if (JS_IsFunction(ctx, f32_ctor)) {
        let args: [1]JSValue = [jsInt(length)];
        const arr = unsafe { JS_CallConstructor(ctx, f32_ctor, 1, @ptrCast(&args[0])) };
        if (!jsIsException(arr)) return arr;
        gaClearException(ctx);
    }
    return JS_NewArray(ctx);
}

fn gaCreateAudioBuffer(ctx: *JSContext, num_channels: i32, length: i32, sample_rate: f64): JSValue {
    const ch = if (num_channels > 0) num_channels else 1;
    const len = if (length > 0) length else 0;
    const sr = if (sample_rate > 0.0) sample_rate else 44100.0;
    let buf = JS_NewObjectClass(ctx, g_audio_buffer_class_id);
    if (jsIsException(buf)) {
        gaClearException(ctx);
        buf = JS_NewObject(ctx);
    }
    if (jsIsException(buf)) return buf;

    const channels_arr = JS_NewArray(ctx);
    if (jsIsException(channels_arr)) {
        JS_FreeValue(ctx, buf);
        return channels_arr;
    }
    let i: i32 = 0;
    while (i < ch) : (i += 1) {
        const ch_data = gaNewFloat32Array(ctx, len);
        * = JS_SetPropertyUint32(ctx, channels_arr, @as(u32, @intCast(i)), ch_data);
    }

    const dur = @as(f64, @floatFromInt(len)) / sr;
    unsafe {
        * = JS_SetPropertyStr(ctx, buf, "numberOfChannels", jsInt(ch));
        * = JS_SetPropertyStr(ctx, buf, "length", jsInt(len));
        * = JS_SetPropertyStr(ctx, buf, "sampleRate", jsFloat(sr));
        * = JS_SetPropertyStr(ctx, buf, "duration", jsFloat(dur));
        * = JS_SetPropertyStr(ctx, buf, "_channels", channels_arr);
    }
    return buf;
}

@c fn qjs_audio_buffer_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || unsafe { argv[0] }.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to construct 'AudioBuffer': 1 argument required.");
    }
    const opts = unsafe { argv[0] };
    let num_ch: i32 = 1;
    let len: i32 = 0;
    let sr: f64 = 44100.0;
    const ch_v = unsafe { JS_GetPropertyStr(ctx, opts, "numberOfChannels") };
    if (!jsIsUndefined(ch_v)) {
        if (unsafe { JS_ToInt32(ctx, &num_ch, ch_v) } != 0) gaClearException(ctx);
    }
    JS_FreeValue(ctx, ch_v);
    const len_v = unsafe { JS_GetPropertyStr(ctx, opts, "length") };
    if (!jsIsUndefined(len_v)) {
        if (unsafe { JS_ToInt32(ctx, &len, len_v) } != 0) gaClearException(ctx);
    }
    JS_FreeValue(ctx, len_v);
    const sr_v = unsafe { JS_GetPropertyStr(ctx, opts, "sampleRate") };
    if (!jsIsUndefined(sr_v)) {
        if (unsafe { JS_ToFloat64(ctx, &sr, sr_v) } != 0) gaClearException(ctx);
    }
    JS_FreeValue(ctx, sr_v);
    return gaCreateAudioBuffer(ctx, num_ch, len, sr);
}

@c fn qjs_audio_buffer_get_channel_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let channel: i32 = 0;
    if (argc > 0 && unsafe { JS_ToInt32(ctx, &channel, argv[0]) } != 0) {
        gaClearException(ctx);
        channel = -1;
    }
    const nch_v = unsafe { JS_GetPropertyStr(ctx, this_val, "numberOfChannels") };
    let nch: i32 = 0;
    if (unsafe { JS_ToInt32(ctx, &nch, nch_v) } != 0) gaClearException(ctx);
    JS_FreeValue(ctx, nch_v);
    if (channel < 0 || channel >= nch) {
        return webidlThrowTypeError(ctx, "IndexSizeError: channel index out of range");
    }
    const arr = unsafe { JS_GetPropertyStr(ctx, this_val, "_channels") };
    defer JS_FreeValue(ctx, arr);
    return JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(channel)));
}

fn gaMakeAudioEvent(ctx: *JSContext, event_type: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (JS_IsFunction(ctx, ev_ctor)) {
        const t_val = jsNewString(ctx, event_type);
        defer JS_FreeValue(ctx, t_val);
        let args: [1]JSValue = [t_val];
        const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&args[0])) };
        if (!jsIsException(ev)) return ev;
        gaClearException(ctx);
    }
    const obj = JS_NewObject(ctx);
    if (!jsIsException(obj)) {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "type", jsNewString(ctx, event_type)); }
    }
    return obj;
}

fn gaU64(hi: u32, lo: u32): u64 {
    return (@as(u64, hi) << 32) | @as(u64, lo);
}

fn gaSplitmix64(x_in: u64): u64 {
    let z = x_in +% gaU64(0x9e3779b9, 0x7f4a7c15);
    z = (z ^ (z >> 30)) *% gaU64(0xbf58476d, 0x1ce4e5b9);
    z = (z ^ (z >> 27)) *% gaU64(0x94d049bb, 0x133111eb);
    return z ^ (z >> 31);
}

fn gaReadAudioNoiseSeed(ctx: *JSContext): u64 {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sv = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_audio_noise_seed") };
    defer JS_FreeValue(ctx, sv);
    if (jsIsUndefined(sv) || jsIsNull(sv)) return 0;
    let d: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &d, sv) } != 0) {
        gaClearException(ctx);
        return 0;
    }
    if (!std.math.isFinite(d) || d == 0.0) return 0;
    const iv = @as(i64, @intFromFloat(@trunc(d)));
    if (iv == 0) return 0;
    return @as(u64, @bitCast(iv));
}

fn gaApplyAudioBufferNoise(ctx: *JSContext, audio_buf: JSValue, seed: u64) {
    if (seed == 0 || audio_buf.tag != JS_TAG_OBJECT || jsIsNull(audio_buf)) return;
    const channels_arr = unsafe { JS_GetPropertyStr(ctx, audio_buf, "_channels") };
    defer JS_FreeValue(ctx, channels_arr);
    const nch = gaGetArrayLen(ctx, channels_arr);
    let ch_idx: u32 = 0;
    while (ch_idx < nch) : (ch_idx += 1) {
        const ch_val = JS_GetPropertyUint32(ctx, channels_arr, ch_idx);
        defer JS_FreeValue(ctx, ch_val);
        let byte_off: usize = 0;
        let byte_len: usize = 0;
        let bpe: usize = 0;
        const ab = JS_GetTypedArrayBuffer(ctx, ch_val, &byte_off, &byte_len, &bpe);
        if (jsIsException(ab)) {
            gaClearException(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, ab);
        if (bpe != 4 || byte_len < 4) continue;
        let full_len: usize = 0;
        if (raw_ptr := JS_GetArrayBuffer(ctx, &full_len, ab)) {
            if (byte_off + byte_len > full_len) continue;
            let bytes = unsafe { raw_ptr[byte_off .. byte_off + byte_len] };
            const sample_count = byte_len / 4;
            let s_idx: usize = 0;
            while (s_idx < sample_count) : (s_idx += 1) {
                const off = s_idx * 4;
                const raw_u32 = std.mem.readInt(u32, bytes[off..][0..4], .little);
                const val = @as(f32, @bitCast(raw_u32));
                if (val == 0.0 || !std.math.isFinite(val)) continue;
                const h = gaSplitmix64(
                    seed ^ (@as(u64, ch_idx) *% @as(u64, 73856093)) ^ (@as(u64, s_idx) *% @as(u64, 19349663)),
                );
                const sign: f32 = if ((h & 1) != 0) 1.0 else -1.0;
                const perturbed: f32 = val + sign * @as(f32, 1.0e-5);
                const out_u32 = @as(u32, @bitCast(perturbed));
                std.mem.writeInt(u32, bytes[off..][0..4], out_u32, .little);
            }
        }
    }
}

@c fn qjs_audio_process_cb(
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
    const audio_ctx = unsafe { func_data[0] };
    if (audio_ctx.tag != JS_TAG_OBJECT || jsIsNull(audio_ctx)) return jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, audio_ctx, "_processScheduled", jsBool(false)); }
    if (!gaIsStateString(ctx, audio_ctx, "running")) return jsUndefined();

    let sr: f64 = 44100.0;
    const sr_v = unsafe { JS_GetPropertyStr(ctx, audio_ctx, "sampleRate") };
    if (unsafe { JS_ToFloat64(ctx, &sr, sr_v) } != 0 || sr <= 0.0) {
        gaClearException(ctx);
        sr = 44100.0;
    }
    JS_FreeValue(ctx, sr_v);

    const procs = unsafe { JS_GetPropertyStr(ctx, audio_ctx, "_scriptProcessors") };
    defer JS_FreeValue(ctx, procs);
    const plen = gaGetArrayLen(ctx, procs);
    let i: u32 = 0;
    while (i < plen) : (i += 1) {
        const spn = JS_GetPropertyUint32(ctx, procs, i);
        defer JS_FreeValue(ctx, spn);
        if (spn.tag != JS_TAG_OBJECT || jsIsNull(spn)) continue;
        const conn_v = unsafe { JS_GetPropertyStr(ctx, spn, "_connectedToDestination") };
        const is_conn = JS_ToBool(ctx, conn_v) > 0;
        JS_FreeValue(ctx, conn_v);
        if (!is_conn) continue;

        let buf_size: i32 = 4096;
        const bs_v = unsafe { JS_GetPropertyStr(ctx, spn, "bufferSize") };
        if (unsafe { JS_ToInt32(ctx, &buf_size, bs_v) } != 0 || buf_size <= 0) {
            gaClearException(ctx);
            buf_size = 4096;
        }
        JS_FreeValue(ctx, bs_v);

        let in_ch: i32 = 2;
        const ic_v = unsafe { JS_GetPropertyStr(ctx, spn, "_inputChannels") };
        if (unsafe { JS_ToInt32(ctx, &in_ch, ic_v) } != 0 || in_ch <= 0) {
            gaClearException(ctx);
            in_ch = 2;
        }
        JS_FreeValue(ctx, ic_v);

        let out_ch: i32 = 2;
        const oc_v = unsafe { JS_GetPropertyStr(ctx, spn, "_outputChannels") };
        if (unsafe { JS_ToInt32(ctx, &out_ch, oc_v) } != 0 || out_ch <= 0) {
            gaClearException(ctx);
            out_ch = 2;
        }
        JS_FreeValue(ctx, oc_v);

        const in_buf = gaCreateAudioBuffer(ctx, in_ch, buf_size, sr);
        const out_buf = gaCreateAudioBuffer(ctx, out_ch, buf_size, sr);
        const ev = gaMakeAudioEvent(ctx, "audioprocess");
        if (jsIsException(ev)) {
            gaClearException(ctx);
            JS_FreeValue(ctx, in_buf);
            JS_FreeValue(ctx, out_buf);
            continue;
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, ev, "playbackTime", jsFloat(0.0));
            * = JS_SetPropertyStr(ctx, ev, "inputBuffer", in_buf);
            * = JS_SetPropertyStr(ctx, ev, "outputBuffer", out_buf);
        }

        const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, spn, "dispatchEvent") };
        if (JS_IsFunction(ctx, dispatch_fn)) {
            let dargs: [1]JSValue = [ev];
            const dr = unsafe { JS_Call(ctx, dispatch_fn, spn, 1, @ptrCast(&dargs[0])) };
            if (jsIsException(dr)) gaClearException(ctx) else JS_FreeValue(ctx, dr);
        }
        JS_FreeValue(ctx, dispatch_fn);

        const handler = unsafe { JS_GetPropertyStr(ctx, spn, "onaudioprocess") };
        if (JS_IsFunction(ctx, handler)) {
            let hargs: [1]JSValue = [ev];
            const hr = unsafe { JS_Call(ctx, handler, spn, 1, @ptrCast(&hargs[0])) };
            if (jsIsException(hr)) gaClearException(ctx) else JS_FreeValue(ctx, hr);
        }
        JS_FreeValue(ctx, handler);

        const audio_seed = gaReadAudioNoiseSeed(ctx);
        if (audio_seed != 0) {
            const ev_in = unsafe { JS_GetPropertyStr(ctx, ev, "inputBuffer") };
            gaApplyAudioBufferNoise(ctx, ev_in, audio_seed);
            JS_FreeValue(ctx, ev_in);
            const ev_out = unsafe { JS_GetPropertyStr(ctx, ev, "outputBuffer") };
            gaApplyAudioBufferNoise(ctx, ev_out, audio_seed);
            JS_FreeValue(ctx, ev_out);
        }
        JS_FreeValue(ctx, ev);
    }
    return jsUndefined();
}

fn gaScheduleAudioProcess(ctx: *JSContext, audio_ctx: JSValue) {
    if (audio_ctx.tag != JS_TAG_OBJECT || jsIsNull(audio_ctx)) return;
    if (!gaIsStateString(ctx, audio_ctx, "running")) return;
    const sched_v = unsafe { JS_GetPropertyStr(ctx, audio_ctx, "_processScheduled") };
    const already = JS_ToBool(ctx, sched_v) > 0;
    JS_FreeValue(ctx, sched_v);
    if (already) return;
    unsafe { * = JS_SetPropertyStr(ctx, audio_ctx, "_processScheduled", jsBool(true)); }
    let fd: [1]JSValue = [audio_ctx];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_audio_process_cb, "audioProcessCb", 0, 0, 1, @ptrCast(&fd[0])) };
    const tid = gaScheduleTimeout0(ctx, cb);
    JS_FreeValue(ctx, tid);
    JS_FreeValue(ctx, cb);
}

fn gaRegisterScriptProcessor(ctx: *JSContext, audio_ctx: JSValue, spn: JSValue) {
    if (audio_ctx.tag != JS_TAG_OBJECT || jsIsNull(audio_ctx)) return;
    const procs = unsafe { JS_GetPropertyStr(ctx, audio_ctx, "_scriptProcessors") };
    defer JS_FreeValue(ctx, procs);
    if (procs.tag != JS_TAG_OBJECT || jsIsNull(procs)) return;
    const plen = gaGetArrayLen(ctx, procs);
    let i: u32 = 0;
    while (i < plen) : (i += 1) {
        const cur = JS_GetPropertyUint32(ctx, procs, i);
        const same = (cur.tag == spn.tag) && (cur.u.uint64 == spn.u.uint64);
        JS_FreeValue(ctx, cur);
        if (same) return;
    }
    * = JS_SetPropertyUint32(ctx, procs, plen, JS_DupValue(ctx, spn));
}

@c fn qjs_audio_node_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_audio_node_connect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const dest = unsafe { argv[0] };
    if (dest.tag == JS_TAG_OBJECT && !jsIsNull(dest)) {
        unsafe { * = JS_SetPropertyStr(ctx, dest, "_connectedSource", JS_DupValue(ctx, this_val)); }
        const is_dest_v = unsafe { JS_GetPropertyStr(ctx, dest, "_isDestination") };
        const is_dest = JS_ToBool(ctx, is_dest_v) > 0;
        JS_FreeValue(ctx, is_dest_v);
        if (is_dest && this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_connectedToDestination", jsBool(true)); }
            const is_spn_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_isScriptProcessor") };
            const is_spn = JS_ToBool(ctx, is_spn_v) > 0;
            JS_FreeValue(ctx, is_spn_v);
            if (is_spn) {
                const audio_ctx = unsafe { JS_GetPropertyStr(ctx, this_val, "context") };
                defer JS_FreeValue(ctx, audio_ctx);
                gaRegisterScriptProcessor(ctx, audio_ctx, this_val);
                gaScheduleAudioProcess(ctx, audio_ctx);
            }
        }
    }
    return JS_DupValue(ctx, dest);
}

@c fn qjs_audio_node_disconnect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_connectedToDestination", jsBool(false)); }
    }
    return jsUndefined();
}

fn gaMakeAudioNode(ctx: *JSContext, audio_ctx: JSValue): JSValue {
    let node = JS_NewObjectClass(ctx, g_audio_node_class_id);
    if (jsIsException(node)) {
        gaClearException(ctx);
        node = JS_NewObject(ctx);
    }
    if (jsIsException(node)) return node;
    unsafe {
        * = JS_SetPropertyStr(ctx, node, "context", JS_DupValue(ctx, audio_ctx));
        * = JS_SetPropertyStr(ctx, node, "numberOfInputs", jsInt(1));
        * = JS_SetPropertyStr(ctx, node, "numberOfOutputs", jsInt(1));
        * = JS_SetPropertyStr(ctx, node, "channelCount", jsInt(2));
        * = JS_SetPropertyStr(ctx, node, "channelCountMode", jsNewString(ctx, "max"));
        * = JS_SetPropertyStr(ctx, node, "channelInterpretation", jsNewString(ctx, "speakers"));
    }
    return node;
}

@c fn qjs_audio_ctx_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const obj = JS_NewObjectClass(ctx, g_audio_ctx_class_id);
    if (!jsIsException(obj)) {
        const dest = gaMakeAudioNode(ctx, obj);
        if (!jsIsException(dest)) {
            unsafe {
                * = JS_SetPropertyStr(ctx, dest, "_isDestination", jsBool(true));
                * = JS_SetPropertyStr(ctx, dest, "maxChannelCount", jsInt(2));
                * = JS_SetPropertyStr(ctx, dest, "numberOfInputs", jsInt(1));
                * = JS_SetPropertyStr(ctx, dest, "numberOfOutputs", jsInt(0));
                * = JS_SetPropertyStr(ctx, dest, "channelCountMode", jsNewString(ctx, "explicit"));
                * = JS_SetPropertyStr(ctx, obj, "destination", dest);
            }
        } else {
            gaClearException(ctx);
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, obj, "state", jsNewString(ctx, "running"));
            * = JS_SetPropertyStr(ctx, obj, "sampleRate", jsFloat(44100.0));
            * = JS_SetPropertyStr(ctx, obj, "currentTime", jsFloat(0.0));
            * = JS_SetPropertyStr(ctx, obj, "baseLatency", jsFloat(0.0));
            * = JS_SetPropertyStr(ctx, obj, "outputLatency", jsFloat(0.0));
            * = JS_SetPropertyStr(ctx, obj, "onstatechange", jsNull());
            * = JS_SetPropertyStr(ctx, obj, "_scriptProcessors", JS_NewArray(ctx));
            * = JS_SetPropertyStr(ctx, obj, "_processScheduled", jsBool(false));
        }
    }
    return obj;
}

@c fn qjs_audio_ctx_create_buffer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let num_ch: i32 = 1;
    let len: i32 = 0;
    let sr: f64 = 44100.0;
    if (argc > 0 && unsafe { JS_ToInt32(ctx, &num_ch, argv[0]) } != 0) gaClearException(ctx);
    if (argc > 1 && unsafe { JS_ToInt32(ctx, &len, argv[1]) } != 0) gaClearException(ctx);
    if (argc > 2 && unsafe { JS_ToFloat64(ctx, &sr, argv[2]) } != 0) gaClearException(ctx);
    return gaCreateAudioBuffer(ctx, num_ch, len, sr);
}

@c fn qjs_audio_ctx_create_gain(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const node = gaMakeAudioNode(ctx, this_val);
    if (jsIsException(node)) return node;
    const gain_param = JS_NewObject(ctx);
    if (!jsIsException(gain_param)) {
        unsafe {
            * = JS_SetPropertyStr(ctx, gain_param, "value", jsFloat(1.0));
            * = JS_SetPropertyStr(ctx, gain_param, "defaultValue", jsFloat(1.0));
            * = JS_SetPropertyStr(ctx, node, "gain", gain_param);
        }
    } else {
        gaClearException(ctx);
    }
    return node;
}

@c fn qjs_audio_ctx_create_media_element_source(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const node = gaMakeAudioNode(ctx, this_val);
    if (jsIsException(node)) return node;
    unsafe { * = JS_SetPropertyStr(ctx, node, "numberOfInputs", jsInt(0)); }
    if (argc > 0) {
        unsafe { * = JS_SetPropertyStr(ctx, node, "mediaElement", JS_DupValue(ctx, argv[0])); }
    }
    return node;
}

@c fn qjs_audio_ctx_create_script_processor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const node = gaMakeAudioNode(ctx, this_val);
    if (jsIsException(node)) return node;
    let buf_size: i32 = 4096;
    if (argc > 0) {
        let req_bs: i32 = 0;
        if (unsafe { JS_ToInt32(ctx, &req_bs, argv[0]) } != 0) {
            gaClearException(ctx);
        } else if (req_bs > 0) {
            buf_size = req_bs;
        }
    }
    let in_ch: i32 = 2;
    if (argc > 1) {
        let req_in: i32 = 2;
        if (unsafe { JS_ToInt32(ctx, &req_in, argv[1]) } != 0) {
            gaClearException(ctx);
        } else if (req_in >= 0) {
            in_ch = req_in;
        }
    }
    let out_ch: i32 = 2;
    if (argc > 2) {
        let req_out: i32 = 2;
        if (unsafe { JS_ToInt32(ctx, &req_out, argv[2]) } != 0) {
            gaClearException(ctx);
        } else if (req_out >= 0) {
            out_ch = req_out;
        }
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, node, "_isScriptProcessor", jsBool(true));
        * = JS_SetPropertyStr(ctx, node, "_connectedToDestination", jsBool(false));
        * = JS_SetPropertyStr(ctx, node, "bufferSize", jsInt(buf_size));
        * = JS_SetPropertyStr(ctx, node, "_inputChannels", jsInt(in_ch));
        * = JS_SetPropertyStr(ctx, node, "_outputChannels", jsInt(out_ch));
        * = JS_SetPropertyStr(ctx, node, "channelCount", jsInt(in_ch));
        * = JS_SetPropertyStr(ctx, node, "onaudioprocess", jsNull());
    }
    return node;
}

@c fn qjs_audio_ctx_decode_audio_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const buf = gaCreateAudioBuffer(ctx, 1, 1, 44100.0);
    const audio_seed = gaReadAudioNoiseSeed(ctx);
    if (audio_seed != 0) {
        gaApplyAudioBufferNoise(ctx, buf, audio_seed);
    }
    const p = gaPromiseResolve(ctx, buf);
    JS_FreeValue(ctx, buf);
    return p;
}

@c fn qjs_audio_ctx_suspend(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val) && !gaIsStateString(ctx, this_val, "closed")) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "state", jsNewString(ctx, "suspended")); }
    }
    return gaPromiseResolve(ctx, jsUndefined());
}

@c fn qjs_audio_ctx_resume(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val) && !gaIsStateString(ctx, this_val, "closed")) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "state", jsNewString(ctx, "running")); }
        gaScheduleAudioProcess(ctx, this_val);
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

    // Resolve EventTarget.prototype for AudioNode and AudioContext inheritance
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    let et_proto = jsUndefined();
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    }
    defer JS_FreeValue(ctx, et_proto);

    // 3. AudioBuffer
    if (g_audio_buffer_class_id == 0) {
        * = JS_NewClassID(rt, &g_audio_buffer_class_id);
    }
    let abuf_def = JSClassDef{
        class_name: "AudioBuffer",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_audio_buffer_class_id, &abuf_def);
    webidlRegisterDescriptor(g_audio_buffer_class_id, 0, "AudioBuffer");

    const abuf_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, abuf_proto, "getChannelData", qjs_audio_buffer_get_channel_data, 1);
    webidlDefineToStringTag(ctx, abuf_proto, "AudioBuffer");
    JS_SetClassProto(ctx, g_audio_buffer_class_id, abuf_proto);

    const abuf_ctor = unsafe { JS_NewCFunction2(ctx, qjs_audio_buffer_ctor, "AudioBuffer", 1, JS_CFUNC_constructor, 0) };
    JS_SetConstructor(ctx, abuf_ctor, abuf_proto);
    gaMountGlobal(ctx, global, "AudioBuffer", abuf_ctor);
    JS_FreeValue(ctx, abuf_ctor);

    // 4. AudioNode (inherits EventTarget.prototype)
    if (g_audio_node_class_id == 0) {
        * = JS_NewClassID(rt, &g_audio_node_class_id);
    }
    let anode_def = JSClassDef{
        class_name: "AudioNode",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_audio_node_class_id, &anode_def);
    webidlRegisterDescriptor(g_audio_node_class_id, 0, "AudioNode");

    const anode_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, anode_proto, et_proto);
    }
    webidlDefineMethod(ctx, anode_proto, "connect", qjs_audio_node_connect, 1);
    webidlDefineMethod(ctx, anode_proto, "disconnect", qjs_audio_node_disconnect, 0);
    webidlDefineToStringTag(ctx, anode_proto, "AudioNode");
    JS_SetClassProto(ctx, g_audio_node_class_id, anode_proto);

    const anode_ctor = unsafe { JS_NewCFunction2(ctx, qjs_audio_node_ctor, "AudioNode", 0, JS_CFUNC_constructor, 0) };
    JS_SetConstructor(ctx, anode_ctor, anode_proto);
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor) && (et_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, et_ctor))) {
        * = JS_SetPrototype(ctx, anode_ctor, et_ctor);
    }
    gaMountGlobal(ctx, global, "AudioNode", anode_ctor);
    JS_FreeValue(ctx, anode_ctor);

    // 5. AudioContext & webkitAudioContext (inherits EventTarget.prototype)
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
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, audio_proto, et_proto);
    }
    webidlDefineMethod(ctx, audio_proto, "createBuffer", qjs_audio_ctx_create_buffer, 3);
    webidlDefineMethod(ctx, audio_proto, "createGain", qjs_audio_ctx_create_gain, 0);
    webidlDefineMethod(ctx, audio_proto, "createMediaElementSource", qjs_audio_ctx_create_media_element_source, 1);
    webidlDefineMethod(ctx, audio_proto, "createScriptProcessor", qjs_audio_ctx_create_script_processor, 0);
    webidlDefineMethod(ctx, audio_proto, "decodeAudioData", qjs_audio_ctx_decode_audio_data, 1);
    webidlDefineMethod(ctx, audio_proto, "suspend", qjs_audio_ctx_suspend, 0);
    webidlDefineMethod(ctx, audio_proto, "resume", qjs_audio_ctx_resume, 0);
    webidlDefineMethod(ctx, audio_proto, "close", qjs_audio_ctx_close, 0);
    webidlDefineToStringTag(ctx, audio_proto, "AudioContext");
    JS_SetClassProto(ctx, g_audio_ctx_class_id, audio_proto);

    const audio_ctor = unsafe { JS_NewCFunction2(ctx, qjs_audio_ctx_ctor, "AudioContext", 0, JS_CFUNC_constructor, 0) };
    JS_SetConstructor(ctx, audio_ctor, audio_proto);
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor) && (et_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, et_ctor))) {
        * = JS_SetPrototype(ctx, audio_ctor, et_ctor);
    }
    gaMountGlobal(ctx, global, "AudioContext", audio_ctor);
    gaMountGlobal(ctx, global, "webkitAudioContext", audio_ctor);
    JS_FreeValue(ctx, audio_ctor);
}
