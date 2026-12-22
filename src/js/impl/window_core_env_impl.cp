// src/js/impl/window_core_env_impl.cp
// Native CP implementation for window.js core environment (lines 1-1094):
// - lastQueriedNode & NativeEvent harness bridge
// - Window constructor, ActiveWindow, Window.prototype, checkGlobalThis, self/parent/top/frames/opener/frameElement, isSecureContext
// - URL.createObjectURL / URL.revokeObjectURL & blobUrlRegistry
// - navigatorObj, sendBeacon, bodyToPostBytes, setUserAgent, clientInformation, clipboard
// - Promise.prototype.then isolated-world wrapper
// - Fetch API front-end validation, signal abort racing, wrapFetchForHeaders & installFetchAccessor
// - Native subsystem registration calls (indexeddb, web_apis_misc, history_location, timers_raf, abort, highlight_scheduler, messaging, fetch_core, xhr_sse, performance, navigator)

import { OwnedBytes } from "cap:col";
import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_GetProperty,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_NewStringLen,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_ToInt32,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_Throw,
    JS_NewError,
    JS_IsArray,
    JS_IsFunction,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_NewUint8ArrayCopy,
    JS_NewPromiseCapability,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../qjs_engine.cp";

import {
    webidlThrowTypeError,
} from "../webidl_runtime.cp";

@c {
    "quickjs.h",
    fn JS_GetPrototype(ctx: *JSContext, val: JSValue): JSValue;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_HasProperty(ctx: *JSContext, obj: JSValue, prop: u32): i32;
}

const WCE_CFUNC_CONSTRUCTOR_OR_FUNC: i32 = 3;

// ============================================================================
// Common Helpers
// ============================================================================

fn wceClearExc(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn wceIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v);
}

fn wceSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn wceToSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        let empty = OwnedBytes.init(alloc);
        return empty.toOwnedSlice() catch unreachable;
    }
    defer JS_FreeCString(ctx, ptr);
    let owned = OwnedBytes.init(alloc);
    if (len > 0) {
        owned.appendSlice(unsafe { ptr.?[0..len] }) catch return owned.toOwnedSlice() catch unreachable;
    }
    return owned.toOwnedSlice() catch unreachable;
}

fn wceToSliceLower(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let s = wceToSlice(ctx, alloc, val);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        s[i] = std.ascii.toLower(s[i]);
    }
    return s;
}

fn wceToSliceUpper(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let s = wceToSlice(ctx, alloc, val);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        s[i] = std.ascii.toUpper(s[i]);
    }
    return s;
}

fn wceGetArrayLen(ctx: *JSContext, arr: JSValue): i32 {
    if (!wceIsObj(arr)) return 0;
    const lv = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) < 0) {
        wceClearExc(ctx);
        return 0;
    }
    if (n < 0) return 0;
    return n;
}

fn wceGetByteLen(ctx: *JSContext, obj: JSValue): i64 {
    if (!wceIsObj(obj)) return 0;
    const lv = unsafe { JS_GetPropertyStr(ctx, obj, "byteLength") };
    defer JS_FreeValue(ctx, lv);
    if (jsIsUndefined(lv) || jsIsNull(lv) || jsIsException(lv)) {
        if (jsIsException(lv)) wceClearExc(ctx);
        return -1;
    }
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, lv) < 0) {
        wceClearExc(ctx);
        return -1;
    }
    return @as(i64, @intFromFloat(f));
}

fn wceCall0(ctx: *JSContext, fn_val: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, fn_val, this_val, 0, @ptrCast(&dummy[0])) };
}

fn wceCall1(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_val, this_val, 1, @ptrCast(&args[0])) };
}

fn wceCall2(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_val, this_val, 2, @ptrCast(&args[0])) };
}

fn wceCall3(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    let args: [3]JSValue = [a0, a1, a2];
    return unsafe { JS_Call(ctx, fn_val, this_val, 3, @ptrCast(&args[0])) };
}

fn wceCall4(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue, a2: JSValue, a3: JSValue): JSValue {
    let args: [4]JSValue = [a0, a1, a2, a3];
    return unsafe { JS_Call(ctx, fn_val, this_val, 4, @ptrCast(&args[0])) };
}

fn wceCallCtor1(ctx: *JSContext, ctor: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
}

fn wceCallCtor2(ctx: *JSContext, ctor: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
}

fn wceCallCtor3(ctx: *JSContext, ctor: JSValue, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    let args: [3]JSValue = [a0, a1, a2];
    return unsafe { JS_CallConstructor(ctx, ctor, 3, @ptrCast(&args[0])) };
}

fn wceCallGlobalIfFn(ctx: *JSContext, target: JSValue, name: [*:0]const u8) {
    if (!wceIsObj(target)) return;
    const fn_val = unsafe { JS_GetPropertyStr(ctx, target, name) };
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        const res = wceCall0(ctx, fn_val, target);
        if (jsIsException(res)) wceClearExc(ctx) else JS_FreeValue(ctx, res);
    }
}

fn wceMarkNative(ctx: *JSContext, val: JSValue, name: []const u8) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let mn = unsafe { JS_GetPropertyStr(ctx, g, "markNative") };
    if (!JS_IsFunction(ctx, mn)) {
        JS_FreeValue(ctx, mn);
        mn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_markNative") };
    }
    defer JS_FreeValue(ctx, mn);
    if (JS_IsFunction(ctx, mn)) {
        const s_val = jsNewString(ctx, name);
        defer JS_FreeValue(ctx, s_val);
        const r = wceCall2(ctx, mn, g, val, s_val);
        if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
    }
}

fn wceObjectCreate(ctx: *JSContext, proto: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    if (!wceIsObj(obj_ctor)) return JS_NewObject(ctx);
    const create_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "create") };
    defer JS_FreeValue(ctx, create_fn);
    if (!JS_IsFunction(ctx, create_fn)) return JS_NewObject(ctx);
    const res = wceCall1(ctx, create_fn, obj_ctor, proto);
    if (jsIsException(res)) {
        wceClearExc(ctx);
        return JS_NewObject(ctx);
    }
    return res;
}

fn wceObjectAssign2(ctx: *JSContext, dst: JSValue, src: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const assign_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "assign") };
    defer JS_FreeValue(ctx, assign_fn);
    if (!JS_IsFunction(ctx, assign_fn)) return JS_DupValue(ctx, dst);
    const res = wceCall2(ctx, assign_fn, obj_ctor, dst, src);
    if (jsIsException(res)) {
        wceClearExc(ctx);
        return JS_DupValue(ctx, dst);
    }
    return res;
}

fn wceObjectKeys(ctx: *JSContext, obj: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
    defer JS_FreeValue(ctx, keys_fn);
    if (!JS_IsFunction(ctx, keys_fn)) return JS_NewArray(ctx);
    const res = wceCall1(ctx, keys_fn, obj_ctor, obj);
    if (jsIsException(res)) {
        wceClearExc(ctx);
        return JS_NewArray(ctx);
    }
    return res;
}

fn wceHasOwnProp(ctx: *JSContext, obj: JSValue, key_val: JSValue): bool {
    if (!wceIsObj(obj)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const obj_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
    defer JS_FreeValue(ctx, obj_proto);
    const has_fn = unsafe { JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty") };
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    const r = wceCall1(ctx, has_fn, obj, key_val);
    if (jsIsException(r)) {
        wceClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, r);
    return jsToBool(ctx, r);
}

fn wceHasOwnPropStr(ctx: *JSContext, obj: JSValue, name: []const u8): bool {
    const k = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, k);
    return wceHasOwnProp(ctx, obj, k);
}

fn wceGetOwnPropDesc(ctx: *JSContext, obj: JSValue, name: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const k = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, k);
    const res = wceCall2(ctx, fn_val, obj_ctor, obj, k);
    if (jsIsException(res)) {
        wceClearExc(ctx);
        return jsUndefined();
    }
    return res;
}

fn wceDefinePropDesc(ctx: *JSContext, obj: JSValue, key_val: JSValue, desc: JSValue): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "defineProperty") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    const res = wceCall3(ctx, fn_val, obj_ctor, obj, key_val, desc);
    if (jsIsException(res)) {
        wceClearExc(ctx);
        return false;
    }
    JS_FreeValue(ctx, res);
    return true;
}

fn wceIsInstanceOfGlobal(ctx: *JSContext, val: JSValue, ctor_name: [*:0]const u8): bool {
    if (!wceIsObj(val)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return false;
    const r = JS_IsInstanceOf(ctx, val, ctor);
    if (r < 0) {
        wceClearExc(ctx);
        return false;
    }
    return r != 0;
}

fn wcePromiseReject(ctx: *JSContext, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const prom = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, prom);
    const rej_fn = unsafe { JS_GetPropertyStr(ctx, prom, "reject") };
    defer JS_FreeValue(ctx, rej_fn);
    if (!JS_IsFunction(ctx, rej_fn)) return jsUndefined();
    return wceCall1(ctx, rej_fn, prom, val);
}

fn wcePromiseResolve(ctx: *JSContext, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const prom = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, prom);
    const res_fn = unsafe { JS_GetPropertyStr(ctx, prom, "resolve") };
    defer JS_FreeValue(ctx, res_fn);
    if (!JS_IsFunction(ctx, res_fn)) return jsUndefined();
    return wceCall1(ctx, res_fn, prom, val);
}

fn wceNewTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const te_ctor = unsafe { JS_GetPropertyStr(ctx, g, "TypeError") };
    defer JS_FreeValue(ctx, te_ctor);
    if (!JS_IsFunction(ctx, te_ctor)) return JS_NewError(ctx);
    const m = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, m);
    return wceCallCtor1(ctx, te_ctor, m);
}

fn wcePromiseRejectTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    const err_val = wceNewTypeError(ctx, msg);
    defer JS_FreeValue(ctx, err_val);
    return wcePromiseReject(ctx, err_val);
}

fn wceGetGlobalWindowTargets(ctx: *JSContext, global: JSValue, out: *[3]JSValue): usize {
    out[0] = JS_DupValue(ctx, global);
    let count: usize = 1;
    const win_val = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (wceIsObj(win_val) && !wceSameObj(win_val, global)) {
        out[count] = win_val;
        count += 1;
    } else {
        JS_FreeValue(ctx, win_val);
    }
    const gt_val = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (wceIsObj(gt_val) && !wceSameObj(gt_val, global) && (count < 2 || !wceSameObj(gt_val, out[1]))) {
        out[count] = gt_val;
        count += 1;
    } else {
        JS_FreeValue(ctx, gt_val);
    }
    return count;
}

fn wceCheckGlobalThis(ctx: *JSContext, this_val: JSValue): bool {
    if (jsIsUndefined(this_val) || jsIsNull(this_val)) return true;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (wceSameObj(this_val, global)) return true;

    const gt_val = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt_val);
    if (wceIsObj(gt_val) && wceSameObj(this_val, gt_val)) return true;

    const win_val = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    defer JS_FreeValue(ctx, win_val);
    if (wceIsObj(win_val) && wceSameObj(this_val, win_val)) return true;

    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return false;
}

@c fn wceCheckGlobalThisFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!wceCheckGlobalThis(ctx, arg)) return jsException();
    if (jsIsUndefined(arg) || jsIsNull(arg)) return JS_GetGlobalObject(ctx);
    return JS_DupValue(ctx, arg);
}

// ============================================================================
// 1. lastQueriedNode & NativeEvent
// ============================================================================

@c fn wceSetLastQueriedNodeFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const val = if (argc >= 1) unsafe { JS_DupValue(ctx, argv[0]) } else jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_last_queried_node_val", val); }
    return jsUndefined();
}

@c fn wceGetLastQueriedNodeFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_last_queried_node_val") };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) wceClearExc(ctx); else JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn wceNativeEventMicrotaskFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    // func_data: [0] = target, [1] = ev_type, [2] = init
    const target = unsafe { func_data[0] };
    const ev_type = unsafe { func_data[1] };
    const init_val = unsafe { func_data[2] };

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let mouse_ctor = jsUndefined();
    const ne = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_nativeEvents") };
    if (wceIsObj(ne)) {
        mouse_ctor = unsafe { JS_GetPropertyStr(ctx, ne, "MouseEvent") };
    }
    JS_FreeValue(ctx, ne);
    if (!JS_IsFunction(ctx, mouse_ctor)) {
        JS_FreeValue(ctx, mouse_ctor);
        mouse_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MouseEvent") };
    }
    defer JS_FreeValue(ctx, mouse_ctor);

    const extra = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, extra);
    unsafe {
        * = JS_SetPropertyStr(ctx, extra, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, extra, "cancelable", jsBool(true));
    }
    const merged_init = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, merged_init);
    if (wceIsObj(init_val)) {
        const t1 = wceObjectAssign2(ctx, merged_init, init_val);
        JS_FreeValue(ctx, t1);
    }
    const t2 = wceObjectAssign2(ctx, merged_init, extra);
    JS_FreeValue(ctx, t2);

    const tev = wceCallCtor2(ctx, mouse_ctor, ev_type, merged_init);
    if (jsIsException(tev)) {
        wceClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, tev);

    let disp_fn = unsafe { JS_GetPropertyStr(ctx, global, "dispatchTrustedEvent") };
    if (!JS_IsFunction(ctx, disp_fn)) {
        JS_FreeValue(ctx, disp_fn);
        disp_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_dispatchTrustedEvent") };
    }
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, disp_fn)) {
        const r = wceCall2(ctx, disp_fn, global, target, tev);
        if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wceNativeEventScheduleFallbackFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    // func_data: [0] = state_obj, [1] = target, [2] = ev_type, [3] = init
    const state_obj = unsafe { func_data[0] };
    const target = unsafe { func_data[1] };
    const ev_type = unsafe { func_data[2] };
    const init_val = unsafe { func_data[3] };

    const disp_v = unsafe { JS_GetPropertyStr(ctx, state_obj, "_dispatched") };
    const already = jsToBool(ctx, disp_v);
    JS_FreeValue(ctx, disp_v);
    if (already || !jsToBool(ctx, target)) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "_dispatched", jsBool(true)); }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const qm_fn = unsafe { JS_GetPropertyStr(ctx, global, "queueMicrotask") };
    defer JS_FreeValue(ctx, qm_fn);
    if (JS_IsFunction(ctx, qm_fn)) {
        let cb_data: [3]JSValue = [target, ev_type, init_val];
        const cb = unsafe { JS_NewCFunctionData2(ctx, wceNativeEventMicrotaskFn, "", 0, 0, 3, @ptrCast(&cb_data[0])) };
        defer JS_FreeValue(ctx, cb);
        const r = wceCall1(ctx, qm_fn, global, cb);
        if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wceNativeEventCtor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ev_type = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const init_val = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let native_ev_ctor = jsUndefined();
    const ne = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_nativeEvents") };
    if (wceIsObj(ne)) {
        native_ev_ctor = unsafe { JS_GetPropertyStr(ctx, ne, "Event") };
    }
    JS_FreeValue(ctx, ne);
    if (!JS_IsFunction(ctx, native_ev_ctor)) {
        JS_FreeValue(ctx, native_ev_ctor);
        native_ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    }
    defer JS_FreeValue(ctx, native_ev_ctor);

    let inst = jsUndefined();
    if (JS_IsFunction(ctx, native_ev_ctor)) {
        let cargs: [2]JSValue = [ev_type, init_val];
        const call_argc: i32 = if (argc >= 2) 2 else if (argc >= 1) 1 else 0;
        inst = JS_CallConstructor(ctx, native_ev_ctor, call_argc, unsafe { @ptrCast(&cargs[0]) });
        if (jsIsException(inst)) return inst;
    }
    if (!wceIsObj(inst)) {
        JS_FreeValue(ctx, inst);
        inst = JS_NewObject(ctx);
    }
    if (wceIsObj(this_val)) {
        const proto = unsafe { JS_GetPropertyStr(ctx, this_val, "prototype") };
        if (wceIsObj(proto)) * = JS_SetPrototype(ctx, inst, proto);
        JS_FreeValue(ctx, proto);
    }

    unsafe { * = JS_SetPropertyStr(ctx, inst, "_isHarnessEvent", jsBool(true)); }

    const target = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_last_queried_node_val") };
    defer JS_FreeValue(ctx, target);

    const state_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, state_obj);
    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "_dispatched", jsBool(false)); }

    let sched_data: [4]JSValue = [state_obj, target, ev_type, init_val];
    const sched_fn = unsafe { JS_NewCFunctionData2(ctx, wceNativeEventScheduleFallbackFn, "_scheduleTrustedFallback", 0, 0, 4, @ptrCast(&sched_data[0])) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "_scheduleTrustedFallback", sched_fn, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }

    return inst;
}

fn installNativeEventBridge(ctx: *JSContext, global: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_last_queried_node_val", jsNull()); }

    const set_fn = JS_NewCFunction2(ctx, wceSetLastQueriedNodeFn, "__capsurf_setLastQueriedNode", 1, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_setLastQueriedNode", set_fn); }

    const get_fn = JS_NewCFunction2(ctx, wceGetLastQueriedNodeFn, "__capsurf_getLastQueriedNode", 0, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_getLastQueriedNode", get_fn); }

    const ne_ctor = JS_NewCFunction2(ctx, wceNativeEventCtor, "NativeEvent", 2, WCE_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    const ev_proto = unsafe { JS_GetPropertyStr(ctx, ev_ctor, "prototype") };
    const ne_proto = wceObjectCreate(ctx, ev_proto);
    unsafe { * = JS_SetPropertyStr(ctx, ne_proto, "constructor", JS_DupValue(ctx, ne_ctor)); }
    * = JS_SetConstructor(ctx, ne_ctor, ne_proto);
    JS_FreeValue(ctx, ne_proto);
    JS_FreeValue(ctx, ev_proto);
    JS_FreeValue(ctx, ev_ctor);

    unsafe { * = JS_SetPropertyStr(ctx, global, "__NativeEvent", JS_DupValue(ctx, ne_ctor)); }
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (wceIsObj(gt) && !wceSameObj(gt, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, "__NativeEvent", JS_DupValue(ctx, ne_ctor)); }
    }
    JS_FreeValue(ctx, gt);
    JS_FreeValue(ctx, ne_ctor);
}

// ============================================================================
// 2. Window Constructor, ActiveWindow, Window.prototype & Global Properties
// ============================================================================

@c fn wceWindowIllegalCtorFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn wceWindowEventGetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const v = unsafe { JS_GetPropertyStr(ctx, g, "_currentEvent") };
    if (jsIsException(v)) {
        wceClearExc(ctx);
        return jsUndefined();
    }
    return v;
}

@c fn wceWindowEventSetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const v = if (argc >= 1) unsafe { JS_DupValue(ctx, argv[0]) } else jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, g, "_currentEvent", v); }
    return jsUndefined();
}

@c fn wceIsSecureContextGetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!wceCheckGlobalThis(ctx, this_val)) return jsException();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    defer JS_FreeValue(ctx, loc);
    if (!wceIsObj(loc)) {
        if (jsIsException(loc)) wceClearExc(ctx);
        return jsBool(true);
    }

    let alloc_buf: [2048]u8 = undefined;
    let fba = std.heap.FixedBufferAllocator.init(&alloc_buf);
    const alloc = fba.allocator();

    const proto_v = unsafe { JS_GetPropertyStr(ctx, loc, "protocol") };
    defer JS_FreeValue(ctx, proto_v);
    if (jsIsException(proto_v)) {
        wceClearExc(ctx);
        return jsBool(true);
    }
    const proto_s = if (jsIsUndefined(proto_v) || jsIsNull(proto_v)) "" else wceToSliceLower(ctx, alloc, proto_v);
    if (std.mem.eql(u8, proto_s, "https:") || std.mem.eql(u8, proto_s, "file:")) {
        return jsBool(true);
    }

    const host_v = unsafe { JS_GetPropertyStr(ctx, loc, "hostname") };
    defer JS_FreeValue(ctx, host_v);
    if (jsIsException(host_v)) {
        wceClearExc(ctx);
        return jsBool(true);
    }
    const host_s = if (jsIsUndefined(host_v) || jsIsNull(host_v)) "" else wceToSliceLower(ctx, alloc, host_v);
    if (std.mem.eql(u8, host_s, "127.0.0.1") ||
        std.mem.eql(u8, host_s, "localhost") ||
        std.mem.eql(u8, host_s, "[::1]") ||
        std.mem.endsWith(u8, host_s, ".localhost")) {
        return jsBool(true);
    }
    return jsBool(false);
}

fn wceShouldDefineWindowProp(ctx: *JSContext, target: JSValue): bool {
    const desc = wceGetOwnPropDesc(ctx, target, "Window");
    defer JS_FreeValue(ctx, desc);
    if (!wceIsObj(desc)) return true;
    const ev = unsafe { JS_GetPropertyStr(ctx, desc, "enumerable") };
    const cv = unsafe { JS_GetPropertyStr(ctx, desc, "configurable") };
    const is_enum = jsToBool(ctx, ev);
    const is_conf = jsToBool(ctx, cv);
    JS_FreeValue(ctx, ev);
    JS_FreeValue(ctx, cv);
    return is_enum && is_conf;
}

fn wceDefineWindowEventProp(ctx: *JSContext, target: JSValue, desc_obj: JSValue) {
    const k = jsNewString(ctx, "event");
    defer JS_FreeValue(ctx, k);
    * = wceDefinePropDesc(ctx, target, k, desc_obj);
}

fn wceSetFalsyPropToTarget(ctx: *JSContext, target: JSValue, prop: [*:0]const u8, val: JSValue) {
    const cur = unsafe { JS_GetPropertyStr(ctx, target, prop) };
    const falsy = !jsToBool(ctx, cur);
    JS_FreeValue(ctx, cur);
    if (falsy) {
        unsafe { * = JS_SetPropertyStr(ctx, target, prop, JS_DupValue(ctx, val)); }
    }
}

fn wceSetUndefinedPropNull(ctx: *JSContext, target: JSValue, prop: [*:0]const u8) {
    const cur = unsafe { JS_GetPropertyStr(ctx, target, prop) };
    const is_undef = jsIsUndefined(cur);
    JS_FreeValue(ctx, cur);
    if (is_undef) {
        unsafe { * = JS_SetPropertyStr(ctx, target, prop, jsNull()); }
    }
}

@c fn wceFrameElementGetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsNull();
}

fn wceDefineReadonlyNullGetter(ctx: *JSContext, target: JSValue, prop: [*:0]const u8) {
    const cur = unsafe { JS_GetPropertyStr(ctx, target, prop) };
    const is_undef = jsIsUndefined(cur);
    JS_FreeValue(ctx, cur);
    if (is_undef) {
        const atom = unsafe { JS_NewAtom(ctx, prop) };
        defer JS_FreeAtom(ctx, atom);
        const getter = unsafe { JS_NewCFunction2(ctx, wceFrameElementGetterFn, prop, 0, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyGetSet(ctx, target, atom, getter, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }
}

fn installWindowConstructorAndGlobals(ctx: *JSContext, global: JSValue) {
    const check_fn = JS_NewCFunction2(ctx, wceCheckGlobalThisFn, "__capsurf_checkGlobalThis", 1, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_checkGlobalThis", check_fn); }

    const win_ctor = JS_NewCFunction2(ctx, wceWindowIllegalCtorFn, "Window", 0, WCE_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    wceMarkNative(ctx, win_ctor, "Window");
    defer JS_FreeValue(ctx, win_ctor);

    const existing_win = unsafe { JS_GetPropertyStr(ctx, global, "Window") };
    const active_win_ctor = if (JS_IsFunction(ctx, existing_win)) existing_win else JS_DupValue(ctx, win_ctor);
    if (!JS_IsFunction(ctx, existing_win)) JS_FreeValue(ctx, existing_win);
    defer JS_FreeValue(ctx, active_win_ctor);

    if (wceShouldDefineWindowProp(ctx, global)) {
        unsafe {
            * = JS_DefinePropertyValueStr(
                ctx,
                global,
                "Window",
                JS_DupValue(ctx, active_win_ctor),
                JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE,
            );
        }
    }

    const active_window = unsafe { JS_GetPropertyStr(ctx, global, "Window") };
    defer JS_FreeValue(ctx, active_window);

    if (wceIsObj(active_window) || JS_IsFunction(ctx, active_window)) {
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
        const obj_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
        const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
        const et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
        defer JS_FreeValue(ctx, obj_ctor);
        defer JS_FreeValue(ctx, obj_proto);
        defer JS_FreeValue(ctx, et_ctor);
        defer JS_FreeValue(ctx, et_proto);

        if (JS_IsFunction(ctx, et_ctor)) {
            if (JS_SetPrototype(ctx, active_window, et_ctor) < 0) wceClearExc(ctx);
        }

        let aw_proto = unsafe { JS_GetPropertyStr(ctx, active_window, "prototype") };
        if (!wceIsObj(aw_proto) || wceSameObj(aw_proto, obj_proto)) {
            JS_FreeValue(ctx, aw_proto);
            const win_props = wceObjectCreate(ctx, et_proto);
            const sym_ctor_wp = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
            const tag_sym_wp = unsafe { JS_GetPropertyStr(ctx, sym_ctor_wp, "toStringTag") };
            if (!jsIsUndefined(tag_sym_wp) && !jsIsException(tag_sym_wp)) {
                const tag_desc_wp = JS_NewObject(ctx);
                unsafe {
                    * = JS_SetPropertyStr(ctx, tag_desc_wp, "value", jsNewString(ctx, "WindowProperties"));
                    * = JS_SetPropertyStr(ctx, tag_desc_wp, "writable", jsBool(false));
                    * = JS_SetPropertyStr(ctx, tag_desc_wp, "enumerable", jsBool(false));
                    * = JS_SetPropertyStr(ctx, tag_desc_wp, "configurable", jsBool(true));
                }
                * = wceDefinePropDesc(ctx, win_props, tag_sym_wp, tag_desc_wp);
                JS_FreeValue(ctx, tag_desc_wp);
            }
            JS_FreeValue(ctx, tag_sym_wp);
            JS_FreeValue(ctx, sym_ctor_wp);
            aw_proto = wceObjectCreate(ctx, win_props);
            JS_FreeValue(ctx, win_props);
            unsafe { * = JS_SetPropertyStr(ctx, active_window, "prototype", JS_DupValue(ctx, aw_proto)); }
        } else if (JS_IsFunction(ctx, et_ctor) && wceIsObj(et_proto)) {
            const cur_p = JS_GetPrototype(ctx, aw_proto);
            if (wceSameObj(cur_p, obj_proto) || wceSameObj(cur_p, et_proto)) {
                const win_props = wceObjectCreate(ctx, et_proto);
                const sym_ctor_wp = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
                const tag_sym_wp = unsafe { JS_GetPropertyStr(ctx, sym_ctor_wp, "toStringTag") };
                if (!jsIsUndefined(tag_sym_wp) && !jsIsException(tag_sym_wp)) {
                    const tag_desc_wp = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, tag_desc_wp, "value", jsNewString(ctx, "WindowProperties"));
                        * = JS_SetPropertyStr(ctx, tag_desc_wp, "writable", jsBool(false));
                        * = JS_SetPropertyStr(ctx, tag_desc_wp, "enumerable", jsBool(false));
                        * = JS_SetPropertyStr(ctx, tag_desc_wp, "configurable", jsBool(true));
                    }
                    * = wceDefinePropDesc(ctx, win_props, tag_sym_wp, tag_desc_wp);
                    JS_FreeValue(ctx, tag_desc_wp);
                }
                JS_FreeValue(ctx, tag_sym_wp);
                JS_FreeValue(ctx, sym_ctor_wp);
                if (JS_SetPrototype(ctx, aw_proto, win_props) < 0) wceClearExc(ctx);
                JS_FreeValue(ctx, win_props);
            }
            JS_FreeValue(ctx, cur_p);
        }
        defer JS_FreeValue(ctx, aw_proto);

        unsafe {
            * = JS_DefinePropertyValueStr(
                ctx,
                aw_proto,
                "constructor",
                JS_DupValue(ctx, active_window),
                JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE,
            );
        }

        // Symbol.toStringTag = "Window"
        const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
        const tag_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "toStringTag") };
        let tag_atom: u32 = 0;
        if (!jsIsUndefined(tag_sym) && !jsIsException(tag_sym)) {
            // Use Object.defineProperty for symbol key
            const tag_desc = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, tag_desc, "value", jsNewString(ctx, "Window"));
                * = JS_SetPropertyStr(ctx, tag_desc, "configurable", jsBool(true));
            }
            * = wceDefinePropDesc(ctx, aw_proto, tag_sym, tag_desc);
            JS_FreeValue(ctx, tag_desc);
            tag_atom = JS_NewAtom(ctx, "toStringTag");
            JS_FreeAtom(ctx, tag_atom);
        }
        JS_FreeValue(ctx, sym_ctor);

        // _windowEventDesc
        const ev_get = JS_NewCFunction2(ctx, wceWindowEventGetterFn, "get event", 0, JS_CFUNC_generic, 0);
        const ev_set = JS_NewCFunction2(ctx, wceWindowEventSetterFn, "set event", 1, JS_CFUNC_generic, 0);
        const ev_desc = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, ev_desc, "get", ev_get);
            * = JS_SetPropertyStr(ctx, ev_desc, "set", ev_set);
            * = JS_SetPropertyStr(ctx, ev_desc, "configurable", jsBool(true));
            * = JS_SetPropertyStr(ctx, ev_desc, "enumerable", jsBool(false));
        }
        defer JS_FreeValue(ctx, ev_desc);

        wceDefineWindowEventProp(ctx, aw_proto, ev_desc);

        let targets: [3]JSValue = [jsUndefined(), jsUndefined(), jsUndefined()];
        const tcount = wceGetGlobalWindowTargets(ctx, global, &targets);
        let ti: usize = 0;
        while (ti < tcount) : (ti += 1) {
            const wt = targets[ti];
            wceDefineWindowEventProp(ctx, wt, ev_desc);
            if (JS_SetPrototype(ctx, wt, aw_proto) < 0) wceClearExc(ctx);
            if (wceHasOwnPropStr(ctx, wt, "constructor")) {
                const c_atom = JS_NewAtom(ctx, "constructor");
                * = JS_DeleteProperty(ctx, wt, c_atom, 0);
                JS_FreeAtom(ctx, c_atom);
            }
            if (JS_IsFunction(ctx, et_ctor) && wceIsObj(et_proto)) {
                const et_methods: [3][:0]const u8 = ["addEventListener", "removeEventListener", "dispatchEvent"];
                for (mname of et_methods) {
                    if (wceHasOwnPropStr(ctx, wt, mname)) {
                        const pfn = unsafe { JS_GetPropertyStr(ctx, et_proto, mname) };
                        const is_fn = JS_IsFunction(ctx, pfn);
                        JS_FreeValue(ctx, pfn);
                        if (is_fn) {
                            const m_atom = JS_NewAtom(ctx, mname);
                            * = JS_DeleteProperty(ctx, wt, m_atom, 0);
                            JS_FreeAtom(ctx, m_atom);
                        }
                    }
                }
            }
            if (!jsIsUndefined(tag_sym) && wceHasOwnProp(ctx, wt, tag_sym)) {
                const ref_obj = unsafe { JS_GetPropertyStr(ctx, global, "Reflect") };
                const del_fn = unsafe { JS_GetPropertyStr(ctx, ref_obj, "deleteProperty") };
                if (JS_IsFunction(ctx, del_fn)) {
                    const dr = wceCall2(ctx, del_fn, ref_obj, wt, tag_sym);
                    if (jsIsException(dr)) wceClearExc(ctx) else JS_FreeValue(ctx, dr);
                }
                JS_FreeValue(ctx, del_fn);
                JS_FreeValue(ctx, ref_obj);
            }
            JS_FreeValue(ctx, wt);
        }
        JS_FreeValue(ctx, tag_sym);
    }

    // Ensure window.Window and globalThis.Window
    let win_targets: [3]JSValue = [jsUndefined(), jsUndefined(), jsUndefined()];
    const wt_count = wceGetGlobalWindowTargets(ctx, global, &win_targets);
    let wi: usize = 1;
    while (wi < wt_count) : (wi += 1) {
        const wt = win_targets[wi];
        if (wceShouldDefineWindowProp(ctx, wt)) {
            const val_to_set = if (!jsIsUndefined(active_window) && !jsIsNull(active_window)) active_window else win_ctor;
            unsafe {
                * = JS_DefinePropertyValueStr(
                    ctx,
                    wt,
                    "Window",
                    JS_DupValue(ctx, val_to_set),
                    JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE,
                );
            }
        }
        JS_FreeValue(ctx, wt);
    }
    JS_FreeValue(ctx, win_targets[0]);

    // self, parent, top, frames, opener, frameElement
    let all_targets: [3]JSValue = [jsUndefined(), jsUndefined(), jsUndefined()];
    const all_count = wceGetGlobalWindowTargets(ctx, global, &all_targets);
    let ai: usize = 0;
    while (ai < all_count) : (ai += 1) {
        const wt = all_targets[ai];
        wceSetFalsyPropToTarget(ctx, wt, "self", wt);
        if (ai == 0 || wceSameObj(wt, unsafe { JS_GetPropertyStr(ctx, global, "window") })) {
            wceSetFalsyPropToTarget(ctx, wt, "parent", wt);
            wceSetFalsyPropToTarget(ctx, wt, "top", wt);
            wceSetFalsyPropToTarget(ctx, wt, "frames", wt);
            wceSetUndefinedPropNull(ctx, wt, "opener");
            wceDefineReadonlyNullGetter(ctx, wt, "frameElement");
        }
        JS_FreeValue(ctx, wt);
    }

    // isSecureContext
    const cur_isc = unsafe { JS_GetPropertyStr(ctx, global, "isSecureContext") };
    const has_isc = !jsIsUndefined(cur_isc);
    JS_FreeValue(ctx, cur_isc);
    if (!has_isc) {
        const isc_get = JS_NewCFunction2(ctx, wceIsSecureContextGetterFn, "get isSecureContext", 0, JS_CFUNC_generic, 0);
        const isc_desc = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, isc_desc, "get", isc_get);
            * = JS_SetPropertyStr(ctx, isc_desc, "configurable", jsBool(true));
            * = JS_SetPropertyStr(ctx, isc_desc, "enumerable", jsBool(true));
        }
        defer JS_FreeValue(ctx, isc_desc);
        const k = jsNewString(ctx, "isSecureContext");
        defer JS_FreeValue(ctx, k);

        let isc_targets: [3]JSValue = [jsUndefined(), jsUndefined(), jsUndefined()];
        const ic = wceGetGlobalWindowTargets(ctx, global, &isc_targets);
        let ii: usize = 0;
        while (ii < ic) : (ii += 1) {
            * = wceDefinePropDesc(ctx, isc_targets[ii], k, isc_desc);
            JS_FreeValue(ctx, isc_targets[ii]);
        }
    }
}

// ============================================================================
// 3. blobUrlRegistry & URL.createObjectURL / revokeObjectURL
// ============================================================================

@c fn wceCreateObjectURLFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || !wceIsObj(unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createObjectURL' on 'URL': Overload resolution failed.");
    }
    const obj = unsafe { argv[0] };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let alloc_buf: [1024]u8 = undefined;
    let fba = std.heap.FixedBufferAllocator.init(&alloc_buf);
    const alloc = fba.allocator();

    let orig: []const u8 = "null";
    const stack = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    defer JS_FreeValue(ctx, stack);
    if (JS_IsArray(stack)) {
        const slen = wceGetArrayLen(ctx, stack);
        if (slen > 0) {
            const top_win = JS_GetPropertyUint32(ctx, stack, @as(u32, @intCast(slen - 1)));
            defer JS_FreeValue(ctx, top_win);
            if (wceIsObj(top_win)) {
                const os1 = unsafe { JS_GetPropertyStr(ctx, top_win, "_opaqueSandbox") };
                let is_opaque = jsToBool(ctx, os1);
                JS_FreeValue(ctx, os1);
                if (!is_opaque) {
                    const fe = unsafe { JS_GetPropertyStr(ctx, top_win, "frameElement") };
                    if (wceIsObj(fe)) {
                        const os2 = unsafe { JS_GetPropertyStr(ctx, fe, "_opaqueSandbox") };
                        is_opaque = jsToBool(ctx, os2);
                        JS_FreeValue(ctx, os2);
                    }
                    JS_FreeValue(ctx, fe);
                }
                if (!is_opaque) {
                    const loc = unsafe { JS_GetPropertyStr(ctx, top_win, "location") };
                    if (wceIsObj(loc)) {
                        const ov = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
                        if (!jsIsUndefined(ov) && !jsIsNull(ov)) {
                            const os = wceToSlice(ctx, alloc, ov);
                            if (os.len > 0 && !std.mem.eql(u8, os, "null") && !std.mem.eql(u8, os, "about:")) {
                                orig = os;
                            }
                        }
                        JS_FreeValue(ctx, ov);
                    }
                    JS_FreeValue(ctx, loc);
                }
            }
        } else {
            const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
            if (wceIsObj(loc)) {
                const ov = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
                if (!jsIsUndefined(ov) && !jsIsNull(ov)) {
                    const os = wceToSlice(ctx, alloc, ov);
                    if (os.len > 0 && !std.mem.eql(u8, os, "null") && !std.mem.eql(u8, os, "about:")) {
                        orig = os;
                    }
                }
                JS_FreeValue(ctx, ov);
            }
            JS_FreeValue(ctx, loc);
        }
    } else {
        const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
        if (wceIsObj(loc)) {
            const ov = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
            if (!jsIsUndefined(ov) && !jsIsNull(ov)) {
                const os = wceToSlice(ctx, alloc, ov);
                if (os.len > 0 && !std.mem.eql(u8, os, "null") && !std.mem.eql(u8, os, "about:")) {
                    orig = os;
                }
            }
            JS_FreeValue(ctx, ov);
        }
        JS_FreeValue(ctx, loc);
    }

    const cnt_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_blob_url_counter") };
    let cnt: i32 = 1;
    if (JS_ToInt32(ctx, &cnt, cnt_v) < 0) {
        wceClearExc(ctx);
        cnt = 1;
    }
    JS_FreeValue(ctx, cnt_v);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_blob_url_counter", jsInt(cnt + 1)); }

    const url_str = std.fmt.allocPrint(alloc, "blob:{s}/00000000-0000-4000-8000-{d:0>12}", .{ orig, @as(u32, @intCast(cnt)) }) catch return jsNull();
    const url_val = jsNewString(ctx, url_str);

    const reg = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_blob_registry") };
    defer JS_FreeValue(ctx, reg);
    if (wceIsObj(reg)) {
        const set_fn = unsafe { JS_GetPropertyStr(ctx, reg, "set") };
        defer JS_FreeValue(ctx, set_fn);
        if (JS_IsFunction(ctx, set_fn)) {
            const r = wceCall2(ctx, set_fn, reg, url_val, obj);
            if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
        }
    }
    return url_val;
}

@c fn wceRevokeObjectURLFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const reg = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_blob_registry") };
    defer JS_FreeValue(ctx, reg);
    if (wceIsObj(reg)) {
        const del_fn = unsafe { JS_GetPropertyStr(ctx, reg, "delete") };
        defer JS_FreeValue(ctx, del_fn);
        if (JS_IsFunction(ctx, del_fn)) {
            let alloc_buf: [1024]u8 = undefined;
            let fba = std.heap.FixedBufferAllocator.init(&alloc_buf);
            const raw = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
            const s = wceToSlice(ctx, fba.allocator(), raw);
            const s_val = jsNewString(ctx, s);
            defer JS_FreeValue(ctx, s_val);
            const r = wceCall1(ctx, del_fn, reg, s_val);
            if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

fn installBlobUrlRegistry(ctx: *JSContext, global: JSValue) {
    const map_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Map") };
    let empty: [1]JSValue = [jsUndefined()];
    const reg = if (JS_IsFunction(ctx, map_ctor)) unsafe { JS_CallConstructor(ctx, map_ctor, 0, @ptrCast(&empty[0])) } else JS_NewObject(ctx);
    JS_FreeValue(ctx, map_ctor);

    unsafe {
        * = JS_SetPropertyStr(ctx, global, "__capsurf_blob_url_counter", jsInt(1));
        * = JS_SetPropertyStr(ctx, global, "__capsurf_blob_registry", JS_DupValue(ctx, reg));
    }
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (wceIsObj(gt) && !wceSameObj(gt, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, "__capsurf_blob_registry", JS_DupValue(ctx, reg)); }
    }
    JS_FreeValue(ctx, gt);
    JS_FreeValue(ctx, reg);

    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (wceIsObj(url_ctor) || JS_IsFunction(ctx, url_ctor)) {
        const create_fn = JS_NewCFunction2(ctx, wceCreateObjectURLFn, "createObjectURL", 1, JS_CFUNC_generic, 0);
        wceMarkNative(ctx, create_fn, "createObjectURL");
        unsafe { * = JS_SetPropertyStr(ctx, url_ctor, "createObjectURL", create_fn); }

        const revoke_fn = JS_NewCFunction2(ctx, wceRevokeObjectURLFn, "revokeObjectURL", 1, JS_CFUNC_generic, 0);
        wceMarkNative(ctx, revoke_fn, "revokeObjectURL");
        unsafe { * = JS_SetPropertyStr(ctx, url_ctor, "revokeObjectURL", revoke_fn); }

        wceMarkNative(ctx, url_ctor, "URL");

        let targets: [3]JSValue = [jsUndefined(), jsUndefined(), jsUndefined()];
        const tc = wceGetGlobalWindowTargets(ctx, global, &targets);
        let i: usize = 0;
        while (i < tc) : (i += 1) {
            unsafe { * = JS_SetPropertyStr(ctx, targets[i], "URL", JS_DupValue(ctx, url_ctor)); }
            JS_FreeValue(ctx, targets[i]);
        }
    }
}

// ============================================================================
// 5. Navigator, sendBeacon, bodyToPostBytes, setUserAgent
// ============================================================================

fn wceEncodePostUtf8(ctx: *JSContext, str_val: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const te_ctor = unsafe { JS_GetPropertyStr(ctx, global, "TextEncoder") };
    if (JS_IsFunction(ctx, te_ctor)) {
        let empty: [1]JSValue = [jsUndefined()];
        const te = unsafe { JS_CallConstructor(ctx, te_ctor, 0, @ptrCast(&empty[0])) };
        JS_FreeValue(ctx, te_ctor);
        if (!jsIsException(te)) {
            defer JS_FreeValue(ctx, te);
            const enc_fn = unsafe { JS_GetPropertyStr(ctx, te, "encode") };
            defer JS_FreeValue(ctx, enc_fn);
            if (JS_IsFunction(ctx, enc_fn)) {
                const res = wceCall1(ctx, enc_fn, te, str_val);
                if (!jsIsException(res)) return res;
                wceClearExc(ctx);
            }
        } else {
            wceClearExc(ctx);
        }
    } else {
        JS_FreeValue(ctx, te_ctor);
    }

    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, str_val, 0);
    if (sptr == null) return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast("".ptr), 0) };
    defer JS_FreeCString(ctx, sptr);
    return unsafe { JS_NewUint8ArrayCopy(ctx, sptr.?, slen) };
}

fn wceBodyToPostBytes(ctx: *JSContext, data: JSValue): JSValue {
    if (jsIsUndefined(data) || jsIsNull(data)) return jsNull();
    if (data.tag == JS_TAG_STRING) return JS_DupValue(ctx, data);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (wceIsInstanceOfGlobal(ctx, data, "Uint8Array")) {
        return JS_DupValue(ctx, data);
    }

    if (wceIsObj(data)) {
        const bytes_prop = unsafe { JS_GetPropertyStr(ctx, data, "_bytes") };
        if (wceIsObj(bytes_prop)) {
            const bpe = unsafe { JS_GetPropertyStr(ctx, bytes_prop, "BYTES_PER_ELEMENT") };
            const has_bpe = jsToBool(ctx, bpe);
            JS_FreeValue(ctx, bpe);
            if (has_bpe) {
                if (wceIsInstanceOfGlobal(ctx, bytes_prop, "Uint8Array")) {
                    return bytes_prop;
                }
                const u8_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Uint8Array") };
                const buf = unsafe { JS_GetPropertyStr(ctx, bytes_prop, "buffer") };
                const bo = unsafe { JS_GetPropertyStr(ctx, bytes_prop, "byteOffset") };
                const bl = unsafe { JS_GetPropertyStr(ctx, bytes_prop, "byteLength") };
                const u8_arr = wceCallCtor3(ctx, u8_ctor, buf, bo, bl);
                JS_FreeValue(ctx, u8_ctor);
                JS_FreeValue(ctx, buf);
                JS_FreeValue(ctx, bo);
                JS_FreeValue(ctx, bl);
                JS_FreeValue(ctx, bytes_prop);
                return u8_arr;
            }
        }
        JS_FreeValue(ctx, bytes_prop);
    }

    const ab_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ArrayBuffer") };
    defer JS_FreeValue(ctx, ab_ctor);
    const is_view_fn = unsafe { JS_GetPropertyStr(ctx, ab_ctor, "isView") };
    defer JS_FreeValue(ctx, is_view_fn);
    if (JS_IsFunction(ctx, is_view_fn)) {
        const iv = wceCall1(ctx, is_view_fn, ab_ctor, data);
        const is_v = jsToBool(ctx, iv);
        JS_FreeValue(ctx, iv);
        if (is_v) {
            const u8_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Uint8Array") };
            const buf = unsafe { JS_GetPropertyStr(ctx, data, "buffer") };
            const bo = unsafe { JS_GetPropertyStr(ctx, data, "byteOffset") };
            const bl = unsafe { JS_GetPropertyStr(ctx, data, "byteLength") };
            const u8_arr = wceCallCtor3(ctx, u8_ctor, buf, bo, bl);
            JS_FreeValue(ctx, u8_ctor);
            JS_FreeValue(ctx, buf);
            JS_FreeValue(ctx, bo);
            JS_FreeValue(ctx, bl);
            return u8_arr;
        }
    }

    if (wceIsInstanceOfGlobal(ctx, data, "ArrayBuffer")) {
        const u8_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Uint8Array") };
        defer JS_FreeValue(ctx, u8_ctor);
        return wceCallCtor1(ctx, u8_ctor, data);
    }

    if (wceIsInstanceOfGlobal(ctx, data, "Blob")) {
        const txt = unsafe { JS_GetPropertyStr(ctx, data, "_text") };
        defer JS_FreeValue(ctx, txt);
        if (!jsIsUndefined(txt)) {
            return wceEncodePostUtf8(ctx, txt);
        }
        return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast("".ptr), 0) };
    }

    if (wceIsInstanceOfGlobal(ctx, data, "FormData")) {
        // Fallback: serialize FormData via JS helper or basic string
        const for_each = unsafe { JS_GetPropertyStr(ctx, data, "forEach") };
        if (JS_IsFunction(ctx, for_each)) {
            // Simple serialization via JS_NewUint8ArrayCopy of empty if complex, or delegate to TextEncoder
            JS_FreeValue(ctx, for_each);
            const bnd_v = unsafe { JS_GetPropertyStr(ctx, data, "_boundary") };
            defer JS_FreeValue(ctx, bnd_v);
            let alloc_buf: [512]u8 = undefined;
            let fba = std.heap.FixedBufferAllocator.init(&alloc_buf);
            const bnd = if (jsIsUndefined(bnd_v) || jsIsNull(bnd_v)) "----CapSurfFormBoundary7d9f" else wceToSlice(ctx, fba.allocator(), bnd_v);
            const end_str = std.fmt.allocPrint(fba.allocator(), "--{s}--\r\n", .{bnd}) catch "--\r\n";
            return unsafe { JS_NewUint8ArrayCopy(ctx, @ptrCast(end_str.ptr), end_str.len) };
        }
        JS_FreeValue(ctx, for_each);
    }

    let len: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &len, data, 0);
    if (sptr == null) {
        wceClearExc(ctx);
        return jsNewString(ctx, "");
    }
    defer JS_FreeCString(ctx, sptr);
    return unsafe { JS_NewStringLen(ctx, sptr.?, len) };
}

@c fn wceBeaconDecrementFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let dec_n: i32 = 0;
    * = JS_ToInt32(ctx, &dec_n, unsafe { func_data[0] });
    const cur_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_inFlightBeaconBytes") };
    let cur_n: i32 = 0;
    if (JS_ToInt32(ctx, &cur_n, cur_v) < 0) {
        wceClearExc(ctx);
        cur_n = 0;
    }
    JS_FreeValue(ctx, cur_v);
    const next_n = if (cur_n > dec_n) cur_n - dec_n else 0;
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_inFlightBeaconBytes", jsInt(next_n)); }
    return jsUndefined();
}

@c fn wceRegisterProtocolHandlerFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'registerProtocolHandler' on 'Navigator': 2 arguments required, but fewer present.");
    }
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (sptr == null) return jsException();
    JS_FreeCString(ctx, sptr);
    let ulen: usize = 0;
    const uptr = JS_ToCStringLen2(ctx, &ulen, unsafe { argv[1] }, 0);
    if (uptr == null) return jsException();
    JS_FreeCString(ctx, uptr);
    return jsUndefined();
}

@c fn wceUnregisterProtocolHandlerFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'unregisterProtocolHandler' on 'Navigator': 2 arguments required, but fewer present.");
    }
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (sptr == null) return jsException();
    JS_FreeCString(ctx, sptr);
    let ulen: usize = 0;
    const uptr = JS_ToCStringLen2(ctx, &ulen, unsafe { argv[1] }, 0);
    if (uptr == null) return jsException();
    JS_FreeCString(ctx, uptr);
    return jsUndefined();
}

@c fn wceSendBeaconFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'sendBeacon' on 'Navigator': 1 argument required, but only 0 present.");
    }
    const url_arg = unsafe { argv[0] };
    const data_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let base_val = jsUndefined();
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (wceIsObj(doc)) {
        base_val = unsafe { JS_GetPropertyStr(ctx, doc, "URL") };
    }
    JS_FreeValue(ctx, doc);
    if (!jsToBool(ctx, base_val)) {
        JS_FreeValue(ctx, base_val);
        const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
        if (wceIsObj(loc)) {
            base_val = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        }
        JS_FreeValue(ctx, loc);
    }
    if (!jsToBool(ctx, base_val)) {
        JS_FreeValue(ctx, base_val);
        base_val = jsNewString(ctx, "about:blank");
    }
    defer JS_FreeValue(ctx, base_val);

    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, url_arg, 0);
    if (url_ptr == null) return jsException();
    const url_str_val = unsafe { JS_NewStringLen(ctx, url_ptr.?, url_len) };
    JS_FreeCString(ctx, url_ptr);
    defer JS_FreeValue(ctx, url_str_val);

    const u_obj = wceCallCtor2(ctx, url_ctor, url_str_val, base_val);
    if (jsIsException(u_obj)) return u_obj;
    defer JS_FreeValue(ctx, u_obj);

    const full_url = unsafe { JS_GetPropertyStr(ctx, u_obj, "href") };
    if (jsIsException(full_url)) return full_url;
    defer JS_FreeValue(ctx, full_url);

    const body_bytes = wceBodyToPostBytes(ctx, data_arg);
    defer JS_FreeValue(ctx, body_bytes);

    let byte_len: i64 = 0;
    if (body_bytes.tag == JS_TAG_STRING) {
        const enc = wceEncodePostUtf8(ctx, body_bytes);
        defer JS_FreeValue(ctx, enc);
        const bl = wceGetByteLen(ctx, enc);
        if (bl >= 0) byte_len = bl;
    } else if (wceIsObj(body_bytes)) {
        const bl = wceGetByteLen(ctx, body_bytes);
        if (bl >= 0) {
            byte_len = bl;
        } else {
            byte_len = @as(i64, wceGetArrayLen(ctx, body_bytes));
        }
    }

    const cur_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_inFlightBeaconBytes") };
    let cur_in_flight: i32 = 0;
    if (JS_ToInt32(ctx, &cur_in_flight, cur_v) < 0) {
        wceClearExc(ctx);
        cur_in_flight = 0;
    }
    JS_FreeValue(ctx, cur_v);

    if (@as(i64, cur_in_flight) + byte_len > 65536) {
        return jsBool(false);
    }

    const new_in_flight = cur_in_flight + @as(i32, @intCast(byte_len));
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_inFlightBeaconBytes", jsInt(new_in_flight)); }

    const qm_fn = unsafe { JS_GetPropertyStr(ctx, global, "queueMicrotask") };
    if (JS_IsFunction(ctx, qm_fn)) {
        let cb_data: [1]JSValue = [jsInt(@as(i32, @intCast(byte_len)))];
        const cb = unsafe { JS_NewCFunctionData2(ctx, wceBeaconDecrementFn, "", 0, 0, 1, @ptrCast(&cb_data[0])) };
        const r = wceCall1(ctx, qm_fn, global, cb);
        if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, cb);
    } else {
        const st_fn = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
        if (JS_IsFunction(ctx, st_fn)) {
            let cb_data: [1]JSValue = [jsInt(@as(i32, @intCast(byte_len)))];
            const cb = unsafe { JS_NewCFunctionData2(ctx, wceBeaconDecrementFn, "", 0, 0, 1, @ptrCast(&cb_data[0])) };
            const r = wceCall2(ctx, st_fn, global, cb, jsInt(0));
            if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, cb);
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_inFlightBeaconBytes", jsInt(cur_in_flight)); }
        }
        JS_FreeValue(ctx, st_fn);
    }
    JS_FreeValue(ctx, qm_fn);

    const rec_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_native_record_fetch") };
    defer JS_FreeValue(ctx, rec_fn);
    if (JS_IsFunction(ctx, rec_fn)) {
        const ct = jsNewString(ctx, "text/plain");
        const m = jsNewString(ctx, "POST");
        const r = wceCall4(ctx, rec_fn, global, full_url, ct, m, body_bytes);
        JS_FreeValue(ctx, ct);
        JS_FreeValue(ctx, m);
        if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    return jsBool(true);
}

@c fn wceUadToJsonFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const res = JS_NewObject(ctx);
    const brands = unsafe { JS_GetPropertyStr(ctx, this_val, "brands") };
    const mobile = unsafe { JS_GetPropertyStr(ctx, this_val, "mobile") };
    const platform = unsafe { JS_GetPropertyStr(ctx, this_val, "platform") };
    unsafe {
        * = JS_SetPropertyStr(ctx, res, "brands", brands);
        * = JS_SetPropertyStr(ctx, res, "mobile", mobile);
        * = JS_SetPropertyStr(ctx, res, "platform", platform);
    }
    return res;
}

@c fn wceUadGetHighEntropyValuesFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    // func_data: [0] = brands, [1] = mobile, [2] = platform, [3] = arch, [4] = fullVersion, [5] = fullVersionList
    const res = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, res);
    unsafe {
        * = JS_SetPropertyStr(ctx, res, "brands", JS_DupValue(ctx, func_data[0]));
        * = JS_SetPropertyStr(ctx, res, "mobile", JS_DupValue(ctx, func_data[1]));
        * = JS_SetPropertyStr(ctx, res, "platform", JS_DupValue(ctx, func_data[2]));
        * = JS_SetPropertyStr(ctx, res, "architecture", JS_DupValue(ctx, func_data[3]));
        * = JS_SetPropertyStr(ctx, res, "bitness", jsNewString(ctx, "64"));
        * = JS_SetPropertyStr(ctx, res, "model", jsNewString(ctx, ""));
        * = JS_SetPropertyStr(ctx, res, "platformVersion", jsNewString(ctx, "6.5.0"));
        * = JS_SetPropertyStr(ctx, res, "uaFullVersion", JS_DupValue(ctx, func_data[4]));
        * = JS_SetPropertyStr(ctx, res, "fullVersionList", JS_DupValue(ctx, func_data[5]));
    }
    return wcePromiseResolve(ctx, res);
}

fn wceMakeBrandObj(ctx: *JSContext, brand: []const u8, version: []const u8): JSValue {
    const o = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, o, "brand", jsNewString(ctx, brand));
        * = JS_SetPropertyStr(ctx, o, "version", jsNewString(ctx, version));
    }
    return o;
}

fn wceContainsCaseInsensitive(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn wceParseChromeVersion(ua: []const u8, major_out: *[]const u8, full_out: *[]const u8): bool {
    let i: usize = 0;
    const prefix = "Chrome/";
    while (i + prefix.len <= ua.len) : (i += 1) {
        const at_boundary = (i == 0) || (!std.ascii.isAlphanumeric(ua[i - 1]) && ua[i - 1] != '_');
        if (at_boundary && std.mem.eql(u8, ua[i .. i + prefix.len], prefix)) {
            const start = i + prefix.len;
            let end = start;
            while (end < ua.len && std.ascii.isDigit(ua[end])) : (end += 1) {}
            if (end > start) {
                major_out.* = ua[start..end];
                let fend = end;
                if (fend < ua.len && ua[fend] == '.') {
                    let j = fend + 1;
                    let has_more = false;
                    while (j < ua.len && (std.ascii.isDigit(ua[j]) || ua[j] == '.')) : (j += 1) {
                        has_more = true;
                    }
                    if (has_more) fend = j;
                }
                full_out.* = ua[start..fend];
                return true;
            }
        }
    }
    return false;
}

fn wceDeletePropOnNavigators(ctx: *JSContext, global: JSValue, nav_obj: JSValue, prop: [*:0]const u8) {
    const atom = JS_NewAtom(ctx, prop);
    defer JS_FreeAtom(ctx, atom);
    * = JS_DeleteProperty(ctx, nav_obj, atom, 0);

    let targets: [3]JSValue = [jsUndefined(), jsUndefined(), jsUndefined()];
    const tc = wceGetGlobalWindowTargets(ctx, global, &targets);
    let i: usize = 0;
    while (i < tc) : (i += 1) {
        const nav = unsafe { JS_GetPropertyStr(ctx, targets[i], "navigator") };
        if (wceIsObj(nav)) {
            * = JS_DeleteProperty(ctx, nav, atom, 0);
        }
        JS_FreeValue(ctx, nav);
        JS_FreeValue(ctx, targets[i]);
    }
}

fn wceSetPropOnNavigators(ctx: *JSContext, global: JSValue, nav_obj: JSValue, prop: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, nav_obj, prop, JS_DupValue(ctx, val)); }

    let targets: [3]JSValue = [jsUndefined(), jsUndefined(), jsUndefined()];
    const tc = wceGetGlobalWindowTargets(ctx, global, &targets);
    let i: usize = 0;
    while (i < tc) : (i += 1) {
        const nav = unsafe { JS_GetPropertyStr(ctx, targets[i], "navigator") };
        if (wceIsObj(nav) && !wceSameObj(nav, nav_obj)) {
            unsafe { * = JS_SetPropertyStr(ctx, nav, prop, JS_DupValue(ctx, val)); }
        }
        JS_FreeValue(ctx, nav);
        JS_FreeValue(ctx, targets[i]);
    }
}

@c fn wceSetUserAgentFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const nav_obj = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_navigator_obj") };
    defer JS_FreeValue(ctx, nav_obj);
    if (!wceIsObj(nav_obj)) return jsUndefined();

    let alloc_buf: [2048]u8 = undefined;
    let fba = std.heap.FixedBufferAllocator.init(&alloc_buf);
    const alloc = fba.allocator();

    const ua_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const raw_ua = if (jsToBool(ctx, ua_arg)) wceToSlice(ctx, alloc, ua_arg) else "";

    if (raw_ua.len == 0) {
        const def_ua = jsNewString(ctx, "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Safari/537.36 CapSurf/1.0.0");
        const def_ver = jsNewString(ctx, "5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Safari/537.36 CapSurf/1.0.0");
        defer JS_FreeValue(ctx, def_ua);
        defer JS_FreeValue(ctx, def_ver);
        wceSetPropOnNavigators(ctx, global, nav_obj, "userAgent", def_ua);
        wceSetPropOnNavigators(ctx, global, nav_obj, "appVersion", def_ver);
        wceDeletePropOnNavigators(ctx, global, nav_obj, "userAgentData");
        return jsUndefined();
    }

    const ua_val = jsNewString(ctx, raw_ua);
    const app_ver_slice = if (std.mem.startsWith(u8, raw_ua, "Mozilla/")) raw_ua[8..] else raw_ua;
    const app_ver_val = jsNewString(ctx, app_ver_slice);
    defer JS_FreeValue(ctx, ua_val);
    defer JS_FreeValue(ctx, app_ver_val);

    wceSetPropOnNavigators(ctx, global, nav_obj, "userAgent", ua_val);
    wceSetPropOnNavigators(ctx, global, nav_obj, "appVersion", app_ver_val);

    let major_ver: []const u8 = "";
    let full_ver: []const u8 = "";
    if (wceParseChromeVersion(raw_ua, &major_ver, &full_ver)) {
        let plat: []const u8 = "Linux";
        if (wceContainsCaseInsensitive(raw_ua, "Windows")) {
            plat = "Windows";
        } else if (wceContainsCaseInsensitive(raw_ua, "Mac OS X") || wceContainsCaseInsensitive(raw_ua, "Macintosh")) {
            plat = "macOS";
        } else if (wceContainsCaseInsensitive(raw_ua, "Android")) {
            plat = "Android";
        } else if (wceContainsCaseInsensitive(raw_ua, "CrOS")) {
            plat = "Chrome OS";
        }

        let arch: []const u8 = "x86";
        if (wceContainsCaseInsensitive(raw_ua, "aarch64") || wceContainsCaseInsensitive(raw_ua, "arm")) {
            arch = "arm";
        }
        const is_mobile = wceContainsCaseInsensitive(raw_ua, "Mobile") || wceContainsCaseInsensitive(raw_ua, "Android");

        const brands = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, brands, 0, wceMakeBrandObj(ctx, "Not A(Brand", "8"));
        * = JS_SetPropertyUint32(ctx, brands, 1, wceMakeBrandObj(ctx, "Chromium", major_ver));
        * = JS_SetPropertyUint32(ctx, brands, 2, wceMakeBrandObj(ctx, "Google Chrome", major_ver));

        const full_list = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, full_list, 0, wceMakeBrandObj(ctx, "Not A(Brand", "8.0.0.0"));
        * = JS_SetPropertyUint32(ctx, full_list, 1, wceMakeBrandObj(ctx, "Chromium", full_ver));
        * = JS_SetPropertyUint32(ctx, full_list, 2, wceMakeBrandObj(ctx, "Google Chrome", full_ver));

        const mobile_v = jsBool(is_mobile);
        const plat_v = jsNewString(ctx, plat);
        const arch_v = jsNewString(ctx, arch);
        const full_v = jsNewString(ctx, full_ver);

        const uad = JS_NewObject(ctx);
        const to_json = JS_NewCFunction2(ctx, wceUadToJsonFn, "toJSON", 0, JS_CFUNC_generic, 0);
        wceMarkNative(ctx, to_json, "toJSON");

        let ghev_data: [6]JSValue = [brands, mobile_v, plat_v, arch_v, full_v, full_list];
        const ghev_fn = unsafe { JS_NewCFunctionData2(ctx, wceUadGetHighEntropyValuesFn, "getHighEntropyValues", 1, 0, 6, @ptrCast(&ghev_data[0])) };
        wceMarkNative(ctx, ghev_fn, "getHighEntropyValues");

        unsafe {
            * = JS_SetPropertyStr(ctx, uad, "brands", brands);
            * = JS_SetPropertyStr(ctx, uad, "mobile", mobile_v);
            * = JS_SetPropertyStr(ctx, uad, "platform", plat_v);
            * = JS_SetPropertyStr(ctx, uad, "toJSON", to_json);
            * = JS_SetPropertyStr(ctx, uad, "getHighEntropyValues", ghev_fn);
        }
        JS_FreeValue(ctx, arch_v);
        JS_FreeValue(ctx, full_v);
        JS_FreeValue(ctx, full_list);

        wceSetPropOnNavigators(ctx, global, nav_obj, "userAgentData", uad);
        JS_FreeValue(ctx, uad);
    } else {
        wceDeletePropOnNavigators(ctx, global, nav_obj, "userAgentData");
    }

    return jsUndefined();
}

@c fn wceNavigatorGetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!wceCheckGlobalThis(ctx, this_val)) return jsException();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    return unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_navigator_obj") };
}

@c fn wceClientInfoGetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!wceCheckGlobalThis(ctx, this_val)) return jsException();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    return unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_navigator_obj") };
}

@c fn wceClientInfoSetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!wceCheckGlobalThis(ctx, this_val)) return jsException();
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const desc = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, desc);
    unsafe {
        * = JS_SetPropertyStr(ctx, desc, "value", JS_DupValue(ctx, val));
        * = JS_SetPropertyStr(ctx, desc, "writable", jsBool(true));
        * = JS_SetPropertyStr(ctx, desc, "enumerable", jsBool(true));
        * = JS_SetPropertyStr(ctx, desc, "configurable", jsBool(true));
    }
    const k = jsNewString(ctx, "clientInformation");
    defer JS_FreeValue(ctx, k);
    * = wceDefinePropDesc(ctx, this_val, k, desc);
    return jsUndefined();
}

@c fn wceClipboardGetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_clipboard_instance") };
    if (!jsToBool(ctx, v)) {
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

fn installNavigator(ctx: *JSContext, global: JSValue) {
    const nav_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Navigator") };
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    const proto = if (JS_IsFunction(ctx, nav_ctor))
        unsafe { JS_GetPropertyStr(ctx, nav_ctor, "prototype") }
    else
        unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
    JS_FreeValue(ctx, nav_ctor);
    JS_FreeValue(ctx, obj_ctor);

    const nav_obj = wceObjectCreate(ctx, proto);
    JS_FreeValue(ctx, proto);

    let locks_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_lock_manager") };
    if (!jsToBool(ctx, locks_val)) {
        JS_FreeValue(ctx, locks_val);
        locks_val = jsNull();
    }
    let geo_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_geolocation_instance") };
    if (!jsToBool(ctx, geo_val)) {
        JS_FreeValue(ctx, geo_val);
        geo_val = jsNull();
    }
    let sw_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_service_worker_instance") };
    if (!jsToBool(ctx, sw_val)) {
        JS_FreeValue(ctx, sw_val);
        sw_val = jsUndefined();
    }

    const langs = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, langs, 0, jsNewString(ctx, "en-US"));
    * = JS_SetPropertyUint32(ctx, langs, 1, jsNewString(ctx, "en"));

    const send_beacon_fn = JS_NewCFunction2(ctx, wceSendBeaconFn, "sendBeacon", 2, JS_CFUNC_generic, 0);
    wceMarkNative(ctx, send_beacon_fn, "sendBeacon");
    const reg_proto_fn = JS_NewCFunction2(ctx, wceRegisterProtocolHandlerFn, "registerProtocolHandler", 2, JS_CFUNC_generic, 0);
    wceMarkNative(ctx, reg_proto_fn, "registerProtocolHandler");
    const unreg_proto_fn = JS_NewCFunction2(ctx, wceUnregisterProtocolHandlerFn, "unregisterProtocolHandler", 2, JS_CFUNC_generic, 0);
    wceMarkNative(ctx, unreg_proto_fn, "unregisterProtocolHandler");

    unsafe {
        * = JS_SetPropertyStr(ctx, nav_obj, "locks", locks_val);
        * = JS_SetPropertyStr(ctx, nav_obj, "userAgent", jsNewString(ctx, "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Safari/537.36 CapSurf/1.0.0"));
        * = JS_SetPropertyStr(ctx, nav_obj, "appVersion", jsNewString(ctx, "5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Safari/537.36 CapSurf/1.0.0"));
        * = JS_SetPropertyStr(ctx, nav_obj, "platform", jsNewString(ctx, "Linux x86_64"));
        * = JS_SetPropertyStr(ctx, nav_obj, "appName", jsNewString(ctx, "Netscape"));
        * = JS_SetPropertyStr(ctx, nav_obj, "appCodeName", jsNewString(ctx, "Mozilla"));
        * = JS_SetPropertyStr(ctx, nav_obj, "product", jsNewString(ctx, "Gecko"));
        * = JS_SetPropertyStr(ctx, nav_obj, "productSub", jsNewString(ctx, "20030107"));
        * = JS_SetPropertyStr(ctx, nav_obj, "vendor", jsNewString(ctx, "Google Inc."));
        * = JS_SetPropertyStr(ctx, nav_obj, "vendorSub", jsNewString(ctx, ""));
        * = JS_SetPropertyStr(ctx, nav_obj, "language", jsNewString(ctx, "en-US"));
        * = JS_SetPropertyStr(ctx, nav_obj, "languages", langs);
        * = JS_SetPropertyStr(ctx, nav_obj, "onLine", jsBool(true));
        * = JS_SetPropertyStr(ctx, nav_obj, "cookieEnabled", jsBool(true));
        * = JS_SetPropertyStr(ctx, nav_obj, "hardwareConcurrency", jsInt(8));
        * = JS_SetPropertyStr(ctx, nav_obj, "deviceMemory", jsInt(8));
        * = JS_SetPropertyStr(ctx, nav_obj, "maxTouchPoints", jsInt(0));
        * = JS_SetPropertyStr(ctx, nav_obj, "webdriver", jsBool(true));
        * = JS_SetPropertyStr(ctx, nav_obj, "pdfViewerEnabled", jsBool(true));
        * = JS_SetPropertyStr(ctx, nav_obj, "geolocation", geo_val);
        * = JS_SetPropertyStr(ctx, nav_obj, "serviceWorker", sw_val);
        * = JS_SetPropertyStr(ctx, nav_obj, "sendBeacon", send_beacon_fn);
        * = JS_SetPropertyStr(ctx, nav_obj, "registerProtocolHandler", reg_proto_fn);
        * = JS_SetPropertyStr(ctx, nav_obj, "unregisterProtocolHandler", unreg_proto_fn);

        * = JS_SetPropertyStr(ctx, global, "__capsurf_navigator_obj", JS_DupValue(ctx, nav_obj));
    }

    // __capsurf_set_user_agent
    const sua_fn = JS_NewCFunction2(ctx, wceSetUserAgentFn, "setUserAgent", 1, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_set_user_agent", JS_DupValue(ctx, sua_fn)); }
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (wceIsObj(gt) && !wceSameObj(gt, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, "__capsurf_set_user_agent", JS_DupValue(ctx, sua_fn)); }
    }
    JS_FreeValue(ctx, gt);
    JS_FreeValue(ctx, sua_fn);

    // global.navigator
    const nav_get = JS_NewCFunction2(ctx, wceNavigatorGetterFn, "get navigator", 0, JS_CFUNC_generic, 0);
    const nav_desc = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, nav_desc, "get", nav_get);
        * = JS_SetPropertyStr(ctx, nav_desc, "configurable", jsBool(true));
        * = JS_SetPropertyStr(ctx, nav_desc, "enumerable", jsBool(true));
    }
    const nav_key = jsNewString(ctx, "navigator");
    if (!wceDefinePropDesc(ctx, global, nav_key, nav_desc)) {
        const cur_nav = unsafe { JS_GetPropertyStr(ctx, global, "navigator") };
        if (wceIsObj(cur_nav)) {
            const r = wceObjectAssign2(ctx, cur_nav, nav_obj);
            JS_FreeValue(ctx, r);
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, global, "navigator", JS_DupValue(ctx, nav_obj)); }
        }
        JS_FreeValue(ctx, cur_nav);
    }
    JS_FreeValue(ctx, nav_key);
    JS_FreeValue(ctx, nav_desc);

    // global.clientInformation
    const ci_get = JS_NewCFunction2(ctx, wceClientInfoGetterFn, "get clientInformation", 0, JS_CFUNC_generic, 0);
    const ci_set = JS_NewCFunction2(ctx, wceClientInfoSetterFn, "set clientInformation", 1, JS_CFUNC_generic, 0);
    const ci_desc = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, ci_desc, "get", ci_get);
        * = JS_SetPropertyStr(ctx, ci_desc, "set", ci_set);
        * = JS_SetPropertyStr(ctx, ci_desc, "configurable", jsBool(true));
        * = JS_SetPropertyStr(ctx, ci_desc, "enumerable", jsBool(true));
    }
    const ci_key = jsNewString(ctx, "clientInformation");
    * = wceDefinePropDesc(ctx, global, ci_key, ci_desc);
    JS_FreeValue(ctx, ci_key);
    JS_FreeValue(ctx, ci_desc);

    // navigatorObj.clipboard
    const cb_get = JS_NewCFunction2(ctx, wceClipboardGetterFn, "get clipboard", 0, JS_CFUNC_generic, 0);
    const cb_desc = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, cb_desc, "get", cb_get);
        * = JS_SetPropertyStr(ctx, cb_desc, "configurable", jsBool(true));
        * = JS_SetPropertyStr(ctx, cb_desc, "enumerable", jsBool(true));
    }
    const cb_key = jsNewString(ctx, "clipboard");
    * = wceDefinePropDesc(ctx, nav_obj, cb_key, cb_desc);
    JS_FreeValue(ctx, cb_key);
    JS_FreeValue(ctx, cb_desc);

    JS_FreeValue(ctx, nav_obj);
}

// ============================================================================
// 6. Promise.prototype.then Isolation Wrapper
// ============================================================================

@c fn wceIsoMicroCbFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const cb = unsafe { func_data[0] };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    if (!wceIsObj(gt)) {
        JS_FreeValue(ctx, gt);
        gt = JS_DupValue(ctx, g);
    }
    defer JS_FreeValue(ctx, gt);

    const prev_iso_v = unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_in_isolated") };
    const prev_iso = jsToBool(ctx, prev_iso_v);
    JS_FreeValue(ctx, prev_iso_v);

    let restored_node = false;
    unsafe { * = JS_SetPropertyStr(ctx, gt, "__capsurf_in_isolated", jsBool(true)); }
    const cur_node = unsafe { JS_GetPropertyStr(ctx, gt, "Node") };
    const orig_node = unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_orig_Node") };
    if (jsIsUndefined(cur_node) && !jsIsUndefined(orig_node)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, "Node", JS_DupValue(ctx, orig_node)); }
        restored_node = true;
    }
    JS_FreeValue(ctx, cur_node);
    JS_FreeValue(ctx, orig_node);

    const res = wceCall1(ctx, cb, this_val, v);

    if (restored_node) {
        const n_atom = JS_NewAtom(ctx, "Node");
        * = JS_DeleteProperty(ctx, gt, n_atom, 0);
        JS_FreeAtom(ctx, n_atom);
    }
    unsafe { * = JS_SetPropertyStr(ctx, gt, "__capsurf_in_isolated", jsBool(prev_iso)); }

    return res;
}

fn wceWrapIsoMicroCb(ctx: *JSContext, cb: JSValue): JSValue {
    if (!JS_IsFunction(ctx, cb)) return JS_DupValue(ctx, cb);
    let data: [1]JSValue = [cb];
    return unsafe { JS_NewCFunctionData2(ctx, wceIsoMicroCbFn, "", 1, 0, 1, @ptrCast(&data[0])) };
}

@c fn wceWinMicroCbFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const cb = unsafe { func_data[0] };
    const active_win = unsafe { func_data[1] };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const stk = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_active_window_stack") };
    defer JS_FreeValue(ctx, stk);
    let pushed = false;
    if (JS_IsArray(stk) && wceIsObj(active_win)) {
        const push_fn = unsafe { JS_GetPropertyStr(ctx, stk, "push") };
        if (JS_IsFunction(ctx, push_fn)) {
            const pr = wceCall1(ctx, push_fn, stk, active_win);
            JS_FreeValue(ctx, pr);
            pushed = true;
        }
        JS_FreeValue(ctx, push_fn);
    }

    const res = wceCall1(ctx, cb, this_val, v);

    if (pushed) {
        const pop_fn = unsafe { JS_GetPropertyStr(ctx, stk, "pop") };
        if (JS_IsFunction(ctx, pop_fn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const pop_r = unsafe { JS_Call(ctx, pop_fn, stk, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(pop_r)) wceClearExc(ctx) else JS_FreeValue(ctx, pop_r);
        }
        JS_FreeValue(ctx, pop_fn);
    }
    return res;
}

fn wceWrapWinMicroCb(ctx: *JSContext, cb: JSValue, active_win: JSValue): JSValue {
    if (!JS_IsFunction(ctx, cb) || !wceIsObj(active_win)) return JS_DupValue(ctx, cb);
    let data: [2]JSValue = [cb, active_win];
    return unsafe { JS_NewCFunctionData2(ctx, wceWinMicroCbFn, "", 1, 0, 2, @ptrCast(&data[0])) };
}

@c fn wcePromiseThenWrapperFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_then = unsafe { func_data[0] };
    const on_fulfilled = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const on_rejected = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    if (!wceIsObj(gt)) {
        JS_FreeValue(ctx, gt);
        gt = JS_DupValue(ctx, g);
    }
    defer JS_FreeValue(ctx, gt);

    const iso_v = unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_in_isolated") };
    const is_iso = jsToBool(ctx, iso_v);
    JS_FreeValue(ctx, iso_v);

    let active_win = jsUndefined();
    const stk = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_active_window_stack") };
    if (JS_IsArray(stk)) {
        const slen = wceGetArrayLen(ctx, stk);
        if (slen > 0) {
            active_win = JS_GetPropertyUint32(ctx, stk, @as(u32, @intCast(slen - 1)));
        }
    }
    JS_FreeValue(ctx, stk);
    defer JS_FreeValue(ctx, active_win);

    if (!is_iso && !wceIsObj(active_win)) {
        return wceCall2(ctx, orig_then, this_val, on_fulfilled, on_rejected);
    }

    let w_ful = if (is_iso) wceWrapIsoMicroCb(ctx, on_fulfilled) else JS_DupValue(ctx, on_fulfilled);
    let w_rej = if (is_iso) wceWrapIsoMicroCb(ctx, on_rejected) else JS_DupValue(ctx, on_rejected);
    if (wceIsObj(active_win)) {
        const wf2 = wceWrapWinMicroCb(ctx, w_ful, active_win);
        const wr2 = wceWrapWinMicroCb(ctx, w_rej, active_win);
        JS_FreeValue(ctx, w_ful);
        JS_FreeValue(ctx, w_rej);
        w_ful = wf2;
        w_rej = wr2;
    }
    defer JS_FreeValue(ctx, w_ful);
    defer JS_FreeValue(ctx, w_rej);
    return wceCall2(ctx, orig_then, this_val, w_ful, w_rej);
}

fn installPromiseThenWrapper(ctx: *JSContext, global: JSValue) {
    const prom_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, prom_ctor);
    if (!JS_IsFunction(ctx, prom_ctor)) return;
    const prom_proto = unsafe { JS_GetPropertyStr(ctx, prom_ctor, "prototype") };
    defer JS_FreeValue(ctx, prom_proto);
    if (!wceIsObj(prom_proto)) return;
    const orig_then = unsafe { JS_GetPropertyStr(ctx, prom_proto, "then") };
    defer JS_FreeValue(ctx, orig_then);
    if (!JS_IsFunction(ctx, orig_then)) return;

    let data: [1]JSValue = [orig_then];
    const wrapped_then = unsafe { JS_NewCFunctionData2(ctx, wcePromiseThenWrapperFn, "then", 2, 0, 1, @ptrCast(&data[0])) };
    wceMarkNative(ctx, wrapped_then, "then");
    unsafe { * = JS_SetPropertyStr(ctx, prom_proto, "then", wrapped_then); }
}

// ============================================================================
// 8. Fetch API Front-end, Signal Racing & Headers Wrapper
// ============================================================================

fn wceGetFetchAbortError(ctx: *JSContext, global: JSValue, signal: JSValue): JSValue {
    if (wceIsObj(signal)) {
        const reason = unsafe { JS_GetPropertyStr(ctx, signal, "reason") };
        if (!jsIsUndefined(reason)) return reason;
        JS_FreeValue(ctx, reason);
    }
    const de_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, de_ctor);
    if (JS_IsFunction(ctx, de_ctor)) {
        const msg = jsNewString(ctx, "This operation was aborted");
        const name = jsNewString(ctx, "AbortError");
        defer JS_FreeValue(ctx, msg);
        defer JS_FreeValue(ctx, name);
        return wceCallCtor2(ctx, de_ctor, msg, name);
    }
    return wceNewTypeError(ctx, "This operation was aborted");
}

@c fn wceFetchOnAbortFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    // func_data: [0] = state, [1] = reject, [2] = signal
    const state = unsafe { func_data[0] };
    const settled_v = unsafe { JS_GetPropertyStr(ctx, state, "settled") };
    const settled = jsToBool(ctx, settled_v);
    JS_FreeValue(ctx, settled_v);
    if (settled) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, state, "settled", jsBool(true)); }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const err_val = wceGetFetchAbortError(ctx, g, unsafe { func_data[2] });
    defer JS_FreeValue(ctx, err_val);
    const r = wceCall1(ctx, unsafe { func_data[1] }, jsUndefined(), err_val);
    if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn wceFetchOnResolveFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    // func_data: [0] = state, [1] = resolve, [2] = reject, [3] = signal
    const state = unsafe { func_data[0] };
    const settled_v = unsafe { JS_GetPropertyStr(ctx, state, "settled") };
    const settled = jsToBool(ctx, settled_v);
    JS_FreeValue(ctx, settled_v);
    if (settled) return jsUndefined();

    const sig = unsafe { func_data[3] };
    const ab_v = unsafe { JS_GetPropertyStr(ctx, sig, "aborted") };
    const aborted = jsToBool(ctx, ab_v);
    JS_FreeValue(ctx, ab_v);
    if (aborted) {
        unsafe { * = JS_SetPropertyStr(ctx, state, "settled", jsBool(true)); }
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const err_val = wceGetFetchAbortError(ctx, g, sig);
        defer JS_FreeValue(ctx, err_val);
        const r = wceCall1(ctx, unsafe { func_data[2] }, jsUndefined(), err_val);
        if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
        return jsUndefined();
    }

    unsafe { * = JS_SetPropertyStr(ctx, state, "settled", jsBool(true)); }
    const resp = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (wceIsObj(resp)) {
        unsafe { * = JS_SetPropertyStr(ctx, resp, "_signal", JS_DupValue(ctx, sig)); }
    }
    const r = wceCall1(ctx, unsafe { func_data[1] }, jsUndefined(), resp);
    if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn wceFetchOnRejectFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    // func_data: [0] = state, [1] = reject
    const state = unsafe { func_data[0] };
    const settled_v = unsafe { JS_GetPropertyStr(ctx, state, "settled") };
    const settled = jsToBool(ctx, settled_v);
    JS_FreeValue(ctx, settled_v);
    if (settled) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, state, "settled", jsBool(true)); }
    const err_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const r = wceCall1(ctx, unsafe { func_data[1] }, jsUndefined(), err_val);
    if (jsIsException(r)) wceClearExc(ctx) else JS_FreeValue(ctx, r);
    return jsUndefined();
}

fn wceGetHrefIfNotBlank(ctx: *JSContext, loc: JSValue): JSValue {
    if (!wceIsObj(loc)) return jsUndefined();
    const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
    if (jsIsException(href)) {
        wceClearExc(ctx);
        return jsUndefined();
    }
    if (!jsToBool(ctx, href)) {
        JS_FreeValue(ctx, href);
        return jsUndefined();
    }
    let alloc_buf: [512]u8 = undefined;
    let fba = std.heap.FixedBufferAllocator.init(&alloc_buf);
    const s = wceToSlice(ctx, fba.allocator(), href);
    if (std.mem.eql(u8, s, "about:blank")) {
        JS_FreeValue(ctx, href);
        return jsUndefined();
    }
    return href;
}

@c fn wceFetchFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const resource = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const raw_init = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const init_obj = if (jsToBool(ctx, raw_init)) JS_DupValue(ctx, raw_init) else JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_obj);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let alloc_buf: [2048]u8 = undefined;
    let fba = std.heap.FixedBufferAllocator.init(&alloc_buf);
    const alloc = fba.allocator();

    const is_req = wceIsInstanceOfGlobal(ctx, resource, "Request");

    // Determine fetchMethodCheck
    let method_str: []const u8 = "GET";
    const init_m = unsafe { JS_GetPropertyStr(ctx, init_obj, "method") };
    if (jsToBool(ctx, init_m)) {
        method_str = wceToSliceUpper(ctx, alloc, init_m);
    } else if (is_req) {
        const req_m = unsafe { JS_GetPropertyStr(ctx, resource, "method") };
        if (jsToBool(ctx, req_m)) {
            method_str = wceToSliceUpper(ctx, alloc, req_m);
        }
        JS_FreeValue(ctx, req_m);
    }
    JS_FreeValue(ctx, init_m);

    const init_body = unsafe { JS_GetPropertyStr(ctx, init_obj, "body") };
    defer JS_FreeValue(ctx, init_body);
    if ((std.mem.eql(u8, method_str, "GET") || std.mem.eql(u8, method_str, "HEAD")) && !jsIsUndefined(init_body) && !jsIsNull(init_body)) {
        return wcePromiseRejectTypeError(ctx, "Failed to execute 'fetch' on 'Window': Request with GET/HEAD method cannot have body.");
    }

    const prio_v = unsafe { JS_GetPropertyStr(ctx, init_obj, "priority") };
    if (!jsIsUndefined(prio_v)) {
        const pr = wceToSlice(ctx, alloc, prio_v);
        JS_FreeValue(ctx, prio_v);
        if (!std.mem.eql(u8, pr, "high") && !std.mem.eql(u8, pr, "low") && !std.mem.eql(u8, pr, "auto")) {
            const msg = std.fmt.allocPrint(alloc, "Failed to execute 'fetch' on 'Window': Invalid priority '{s}'.", .{pr}) catch "Invalid priority";
            return wcePromiseRejectTypeError(ctx, msg);
        }
    } else {
        JS_FreeValue(ctx, prio_v);
    }

    if (wceHasOwnPropStr(ctx, init_obj, "window")) {
        const win_v = unsafe { JS_GetPropertyStr(ctx, init_obj, "window") };
        const bad_win = !jsIsNull(win_v) && !jsIsUndefined(win_v);
        JS_FreeValue(ctx, win_v);
        if (bad_win) {
            return wcePromiseRejectTypeError(ctx, "Failed to execute 'fetch' on 'Window': 'window' option must be null.");
        }
    }

    const redir_v = unsafe { JS_GetPropertyStr(ctx, init_obj, "_redirected") };
    const is_redir = jsToBool(ctx, redir_v);
    JS_FreeValue(ctx, redir_v);
    const inter_v = unsafe { JS_GetPropertyStr(ctx, init_obj, "_intercepted") };
    const is_inter = jsToBool(ctx, inter_v);
    JS_FreeValue(ctx, inter_v);

    if (!is_req && !is_redir && !is_inter) {
        let f_base = jsUndefined();
        if (wceIsObj(this_val)) {
            const t_loc = unsafe { JS_GetPropertyStr(ctx, this_val, "location") };
            f_base = wceGetHrefIfNotBlank(ctx, t_loc);
            JS_FreeValue(ctx, t_loc);
            if (jsIsUndefined(f_base)) {
                const t_par = unsafe { JS_GetPropertyStr(ctx, this_val, "parent") };
                if (wceIsObj(t_par)) {
                    const p_loc = unsafe { JS_GetPropertyStr(ctx, t_par, "location") };
                    f_base = wceGetHrefIfNotBlank(ctx, p_loc);
                    JS_FreeValue(ctx, p_loc);
                }
                JS_FreeValue(ctx, t_par);
            }
        }
        if (jsIsUndefined(f_base)) {
            const g_loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
            f_base = wceGetHrefIfNotBlank(ctx, g_loc);
            JS_FreeValue(ctx, g_loc);
        }
        if (jsIsUndefined(f_base)) {
            f_base = jsNewString(ctx, "http://web-platform.test:8000/");
        }
        defer JS_FreeValue(ctx, f_base);

        const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
        defer JS_FreeValue(ctx, url_ctor);
        const res_str = if (jsToBool(ctx, resource)) wceToSlice(ctx, alloc, resource) else "";
        const res_sval = jsNewString(ctx, res_str);
        defer JS_FreeValue(ctx, res_sval);

        const chk_u = wceCallCtor2(ctx, url_ctor, res_sval, f_base);
        if (jsIsException(chk_u)) {
            wceClearExc(ctx);
            const msg = std.fmt.allocPrint(alloc, "Failed to execute 'fetch' on 'Window': Failed to parse URL from {s}", .{res_str}) catch "Failed to parse URL";
            return wcePromiseRejectTypeError(ctx, msg);
        }
        defer JS_FreeValue(ctx, chk_u);

        const uname = unsafe { JS_GetPropertyStr(ctx, chk_u, "username") };
        const upass = unsafe { JS_GetPropertyStr(ctx, chk_u, "password") };
        const has_creds = jsToBool(ctx, uname) || jsToBool(ctx, upass);
        JS_FreeValue(ctx, uname);
        JS_FreeValue(ctx, upass);
        if (has_creds) {
            return wcePromiseRejectTypeError(ctx, "Failed to execute 'fetch' on 'Window': Request cannot be constructed from a URL that includes credentials.");
        }

        const req_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Request") };
        defer JS_FreeValue(ctx, req_ctor);
        if (JS_IsFunction(ctx, req_ctor)) {
            const mode_v = unsafe { JS_GetPropertyStr(ctx, init_obj, "mode") };
            const mode_s = if (jsIsUndefined(mode_v)) "" else wceToSlice(ctx, alloc, mode_v);
            JS_FreeValue(ctx, mode_v);
            if (std.mem.eql(u8, mode_s, "no-cors") &&
                !std.mem.eql(u8, method_str, "GET") &&
                !std.mem.eql(u8, method_str, "HEAD") &&
                !std.mem.eql(u8, method_str, "POST")) {
                return wcePromiseRejectTypeError(ctx, "Failed to execute 'fetch': no-cors mode only supports GET, HEAD, POST.");
            }

            const val_init = JS_NewObject(ctx);
            defer JS_FreeValue(ctx, val_init);
            const t_assign = wceObjectAssign2(ctx, val_init, init_obj);
            JS_FreeValue(ctx, t_assign);
            unsafe {
                * = JS_SetPropertyStr(ctx, val_init, "body", jsUndefined());
                * = JS_SetPropertyStr(ctx, val_init, "signal", jsUndefined());
            }
            const is_nav_v = unsafe { JS_GetPropertyStr(ctx, val_init, "_isNavigation") };
            const is_nav = jsToBool(ctx, is_nav_v);
            JS_FreeValue(ctx, is_nav_v);
            if (is_nav && std.mem.eql(u8, mode_s, "navigate")) {
                const m_atom = JS_NewAtom(ctx, "mode");
                * = JS_DeleteProperty(ctx, val_init, m_atom, 0);
                JS_FreeAtom(ctx, m_atom);
            }
            const dummy_url = jsNewString(ctx, "http://localhost/");
            defer JS_FreeValue(ctx, dummy_url);
            const test_req = wceCallCtor2(ctx, req_ctor, dummy_url, val_init);
            if (jsIsException(test_req)) {
                const exc = JS_GetException(ctx);
                defer JS_FreeValue(ctx, exc);
                return wcePromiseReject(ctx, exc);
            }
            JS_FreeValue(ctx, test_req);
        }
    }

    if (is_req && !is_redir) {
        const r_body = unsafe { JS_GetPropertyStr(ctx, resource, "_body") };
        const has_r_body = !jsIsNull(r_body) && !jsIsUndefined(r_body);
        JS_FreeValue(ctx, r_body);
        if (has_r_body) {
            const bu = unsafe { JS_GetPropertyStr(ctx, resource, "bodyUsed") };
            const is_bu = jsToBool(ctx, bu);
            JS_FreeValue(ctx, bu);
            if (is_bu) {
                return wcePromiseRejectTypeError(ctx, "Failed to execute 'fetch' on 'Window': Cannot fetch with a Request whose body has already been used.");
            }
            unsafe { * = JS_SetPropertyStr(ctx, resource, "_bodyUsed", jsBool(true)); }
            const bs = unsafe { JS_GetPropertyStr(ctx, resource, "_bodyStream") };
            if (wceIsObj(bs)) {
                unsafe { * = JS_SetPropertyStr(ctx, bs, "_disturbed", jsBool(true)); }
            }
            JS_FreeValue(ctx, bs);
        }
    }

    let signal = jsNull();
    if (wceHasOwnPropStr(ctx, init_obj, "signal")) {
        const isig = unsafe { JS_GetPropertyStr(ctx, init_obj, "signal") };
        if (!jsIsUndefined(isig)) {
            JS_FreeValue(ctx, signal);
            signal = isig;
        } else {
            JS_FreeValue(ctx, isig);
        }
    } else if (is_req) {
        JS_FreeValue(ctx, signal);
        signal = unsafe { JS_GetPropertyStr(ctx, resource, "signal") };
    }
    defer JS_FreeValue(ctx, signal);

    if (wceIsObj(signal)) {
        const ab_v = unsafe { JS_GetPropertyStr(ctx, signal, "aborted") };
        const is_ab = jsToBool(ctx, ab_v);
        JS_FreeValue(ctx, ab_v);
        if (is_ab) {
            const abort_err = wceGetFetchAbortError(ctx, global, signal);
            defer JS_FreeValue(ctx, abort_err);
            let raw_body = jsNull();
            if (!jsIsUndefined(init_body)) {
                JS_FreeValue(ctx, raw_body);
                raw_body = JS_DupValue(ctx, init_body);
            } else if (is_req) {
                JS_FreeValue(ctx, raw_body);
                raw_body = unsafe { JS_GetPropertyStr(ctx, resource, "_body") };
            }
            if (wceIsInstanceOfGlobal(ctx, raw_body, "ReadableStream")) {
                const cfn = unsafe { JS_GetPropertyStr(ctx, raw_body, "cancel") };
                if (JS_IsFunction(ctx, cfn)) {
                    const cr = wceCall1(ctx, cfn, raw_body, abort_err);
                    if (jsIsException(cr)) wceClearExc(ctx) else JS_FreeValue(ctx, cr);
                }
                JS_FreeValue(ctx, cfn);
            }
            JS_FreeValue(ctx, raw_body);
            return wcePromiseReject(ctx, abort_err);
        }
    }

    // Call globalThis.__capsurf_native_fetch
    let gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (!wceIsObj(gt)) {
        JS_FreeValue(ctx, gt);
        gt = JS_DupValue(ctx, global);
    }
    defer JS_FreeValue(ctx, gt);

    const native_fetch = unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_native_fetch") };
    defer JS_FreeValue(ctx, native_fetch);
    if (!JS_IsFunction(ctx, native_fetch)) {
        return wcePromiseRejectTypeError(ctx, "fetch is not available");
    }

    const p = wceCall2(ctx, native_fetch, this_val, resource, init_obj);
    if (jsIsException(p)) return p;

    if (!wceIsObj(signal)) return p;
    const add_el = unsafe { JS_GetPropertyStr(ctx, signal, "addEventListener") };
    defer JS_FreeValue(ctx, add_el);
    if (!JS_IsFunction(ctx, add_el)) return p;

    // Wrap promise with signal abort listener
    defer JS_FreeValue(ctx, p);
    let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
    const out_p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&resolving[0])) };
    if (jsIsException(out_p)) return out_p;
    defer JS_FreeValue(ctx, resolving[0]);
    defer JS_FreeValue(ctx, resolving[1]);

    const state = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, state);
    unsafe { * = JS_SetPropertyStr(ctx, state, "settled", jsBool(false)); }

    let ab_data: [3]JSValue = [state, resolving[1], signal];
    const on_abort = unsafe { JS_NewCFunctionData2(ctx, wceFetchOnAbortFn, "onAbort", 0, 0, 3, @ptrCast(&ab_data[0])) };
    defer JS_FreeValue(ctx, on_abort);

    const once_opts = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, once_opts);
    unsafe { * = JS_SetPropertyStr(ctx, once_opts, "once", jsBool(true)); }
    const ev_name = jsNewString(ctx, "abort");
    defer JS_FreeValue(ctx, ev_name);
    const ael_r = wceCall3(ctx, add_el, signal, ev_name, on_abort, once_opts);
    if (jsIsException(ael_r)) wceClearExc(ctx) else JS_FreeValue(ctx, ael_r);

    const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
    defer JS_FreeValue(ctx, then_fn);
    if (JS_IsFunction(ctx, then_fn)) {
        let res_data: [4]JSValue = [state, resolving[0], resolving[1], signal];
        const on_res = unsafe { JS_NewCFunctionData2(ctx, wceFetchOnResolveFn, "", 1, 0, 4, @ptrCast(&res_data[0])) };
        let rej_data: [2]JSValue = [state, resolving[1]];
        const on_rej = unsafe { JS_NewCFunctionData2(ctx, wceFetchOnRejectFn, "", 1, 0, 2, @ptrCast(&rej_data[0])) };
        const tr = wceCall2(ctx, then_fn, p, on_res, on_rej);
        if (jsIsException(tr)) wceClearExc(ctx) else JS_FreeValue(ctx, tr);
        JS_FreeValue(ctx, on_res);
        JS_FreeValue(ctx, on_rej);
    }
    return out_p;
}

@c fn wceWrapFetchResHeadersFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const res = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!wceIsObj(res)) return JS_DupValue(ctx, res);

    const orig_hdrs = unsafe { JS_GetPropertyStr(ctx, res, "headers") };
    defer JS_FreeValue(ctx, orig_hdrs);
    if (!wceIsObj(orig_hdrs)) return JS_DupValue(ctx, res);

    const keys_fn = unsafe { JS_GetPropertyStr(ctx, orig_hdrs, "keys") };
    const has_keys = JS_IsFunction(ctx, keys_fn);
    JS_FreeValue(ctx, keys_fn);
    if (has_keys) return JS_DupValue(ctx, res);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const hdrs_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Headers") };
    defer JS_FreeValue(ctx, hdrs_ctor);
    if (!JS_IsFunction(ctx, hdrs_ctor)) return JS_DupValue(ctx, res);

    let empty: [1]JSValue = [jsUndefined()];
    const h = unsafe { JS_CallConstructor(ctx, hdrs_ctor, 0, @ptrCast(&empty[0])) };
    if (jsIsException(h)) {
        wceClearExc(ctx);
        return JS_DupValue(ctx, res);
    }
    defer JS_FreeValue(ctx, h);

    let alloc_buf: [512]u8 = undefined;
    let fba = std.heap.FixedBufferAllocator.init(&alloc_buf);
    const r_type_v = unsafe { JS_GetPropertyStr(ctx, res, "type") };
    const r_type = if (jsIsUndefined(r_type_v) || jsIsNull(r_type_v)) "" else wceToSlice(ctx, fba.allocator(), r_type_v);
    JS_FreeValue(ctx, r_type_v);

    if (!std.mem.eql(u8, r_type, "opaque") && !std.mem.eql(u8, r_type, "opaqueredirect")) {
        const h_append = unsafe { JS_GetPropertyStr(ctx, h, "append") };
        const h_set = unsafe { JS_GetPropertyStr(ctx, h, "set") };
        defer JS_FreeValue(ctx, h_append);
        defer JS_FreeValue(ctx, h_set);

        const entries_fn = unsafe { JS_GetPropertyStr(ctx, orig_hdrs, "entries") };
        if (JS_IsFunction(ctx, entries_fn)) {
            const it = wceCall0(ctx, entries_fn, orig_hdrs);
            if (!jsIsException(it) && wceIsObj(it)) {
                const next_fn = unsafe { JS_GetPropertyStr(ctx, it, "next") };
                if (JS_IsFunction(ctx, next_fn)) {
                    let guard: usize = 0;
                    while (guard < 4096) : (guard += 1) {
                        const step = wceCall0(ctx, next_fn, it);
                        if (jsIsException(step)) {
                            wceClearExc(ctx);
                            break;
                        }
                        const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
                        const done = jsToBool(ctx, done_v);
                        JS_FreeValue(ctx, done_v);
                        if (done) {
                            JS_FreeValue(ctx, step);
                            break;
                        }
                        const entry = unsafe { JS_GetPropertyStr(ctx, step, "value") };
                        if (wceIsObj(entry) && wceGetArrayLen(ctx, entry) >= 2) {
                            const ek = JS_GetPropertyUint32(ctx, entry, 0);
                            const ev = JS_GetPropertyUint32(ctx, entry, 1);
                            if (!jsIsNull(ev) && !jsIsUndefined(ev)) {
                                const ev_s = wceToSlice(ctx, fba.allocator(), ev);
                                const ev_val = jsNewString(ctx, ev_s);
                                const ar = wceCall2(ctx, h_append, h, ek, ev_val);
                                if (jsIsException(ar)) wceClearExc(ctx) else JS_FreeValue(ctx, ar);
                                JS_FreeValue(ctx, ev_val);
                            }
                            JS_FreeValue(ctx, ek);
                            JS_FreeValue(ctx, ev);
                        }
                        JS_FreeValue(ctx, entry);
                        JS_FreeValue(ctx, step);
                    }
                }
                JS_FreeValue(ctx, next_fn);
            } else if (jsIsException(it)) {
                wceClearExc(ctx);
            }
            JS_FreeValue(ctx, it);
        } else {
            const get_fn = unsafe { JS_GetPropertyStr(ctx, orig_hdrs, "get") };
            if (!JS_IsFunction(ctx, get_fn)) {
                const ks = wceObjectKeys(ctx, orig_hdrs);
                const klen = wceGetArrayLen(ctx, ks);
                let ki: i32 = 0;
                while (ki < klen) : (ki += 1) {
                    const kv = JS_GetPropertyUint32(ctx, ks, @as(u32, @intCast(ki)));
                    const katom = JS_ValueToAtom(ctx, kv);
                    const vv = JS_GetProperty(ctx, orig_hdrs, katom);
                    JS_FreeAtom(ctx, katom);
                    if (!jsIsNull(vv) && !jsIsUndefined(vv)) {
                        const vs = wceToSlice(ctx, fba.allocator(), vv);
                        const vs_val = jsNewString(ctx, vs);
                        const sr = wceCall2(ctx, h_set, h, kv, vs_val);
                        if (jsIsException(sr)) wceClearExc(ctx) else JS_FreeValue(ctx, sr);
                        JS_FreeValue(ctx, vs_val);
                    }
                    JS_FreeValue(ctx, kv);
                    JS_FreeValue(ctx, vv);
                }
                JS_FreeValue(ctx, ks);
            } else {
                let common: [6][]const u8 = [
                    "content-type",
                    "content-length",
                    "cache-control",
                    "location",
                    "etag",
                    "last-modified",
                ];
                let ci: usize = 0;
                while (ci < 6) : (ci += 1) {
                    const cname = common[ci];
                    const ck = jsNewString(ctx, cname);
                    const vv = wceCall1(ctx, get_fn, orig_hdrs, ck);
                    if (!jsIsException(vv) && !jsIsNull(vv) && !jsIsUndefined(vv)) {
                        const vs = wceToSlice(ctx, fba.allocator(), vv);
                        const vs_val = jsNewString(ctx, vs);
                        const sr = wceCall2(ctx, h_set, h, ck, vs_val);
                        if (jsIsException(sr)) wceClearExc(ctx) else JS_FreeValue(ctx, sr);
                        JS_FreeValue(ctx, vs_val);
                    } else if (jsIsException(vv)) {
                        wceClearExc(ctx);
                    }
                    JS_FreeValue(ctx, vv);
                    JS_FreeValue(ctx, ck);
                }
            }
            JS_FreeValue(ctx, get_fn);
        }
        JS_FreeValue(ctx, entries_fn);
    }

    unsafe { * = JS_SetPropertyStr(ctx, h, "_guard", jsNewString(ctx, "immutable")); }
    const set_r = unsafe { JS_SetPropertyStr(ctx, res, "headers", JS_DupValue(ctx, h)) };
    if (set_r < 0) {
        wceClearExc(ctx);
        const h_desc = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, h_desc, "value", JS_DupValue(ctx, h));
            * = JS_SetPropertyStr(ctx, h_desc, "configurable", jsBool(true));
            * = JS_SetPropertyStr(ctx, h_desc, "enumerable", jsBool(true));
        }
        const hk = jsNewString(ctx, "headers");
        * = wceDefinePropDesc(ctx, res, hk, h_desc);
        JS_FreeValue(ctx, hk);
        JS_FreeValue(ctx, h_desc);
    }

    return JS_DupValue(ctx, res);
}

@c fn wceFetchHeadersWrappedFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const fn_val = unsafe { func_data[0] };
    const resource = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const init_val = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    let sig = jsNull();
    if (wceIsObj(init_val) && wceHasOwnPropStr(ctx, init_val, "signal")) {
        const isig = unsafe { JS_GetPropertyStr(ctx, init_val, "signal") };
        if (!jsIsUndefined(isig)) {
            JS_FreeValue(ctx, sig);
            sig = isig;
        } else {
            JS_FreeValue(ctx, isig);
        }
    } else if (wceIsInstanceOfGlobal(ctx, resource, "Request")) {
        JS_FreeValue(ctx, sig);
        sig = unsafe { JS_GetPropertyStr(ctx, resource, "signal") };
    }
    defer JS_FreeValue(ctx, sig);

    if (wceIsObj(sig)) {
        const ab_v = unsafe { JS_GetPropertyStr(ctx, sig, "aborted") };
        const aborted = jsToBool(ctx, ab_v);
        JS_FreeValue(ctx, ab_v);
        if (aborted) {
            return unsafe { JS_Call(ctx, fn_val, this_val, argc, argv) };
        }
    }

    const p = unsafe { JS_Call(ctx, fn_val, this_val, argc, argv) };
    if (jsIsException(p) || !wceIsObj(p)) return p;
    const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
    defer JS_FreeValue(ctx, then_fn);
    if (!JS_IsFunction(ctx, then_fn)) return p;

    const wrap_cb = JS_NewCFunction2(ctx, wceWrapFetchResHeadersFn, "", 1, JS_CFUNC_generic, 0);
    defer JS_FreeValue(ctx, wrap_cb);
    const out_p = wceCall1(ctx, then_fn, p, wrap_cb);
    JS_FreeValue(ctx, p);
    return out_p;
}

fn wceWrapFetchForHeaders(ctx: *JSContext, fn_val: JSValue): JSValue {
    if (!JS_IsFunction(ctx, fn_val)) return JS_DupValue(ctx, fn_val);
    const hw = unsafe { JS_GetPropertyStr(ctx, fn_val, "__capsurf_headers_wrapped") };
    const is_hw = jsToBool(ctx, hw);
    JS_FreeValue(ctx, hw);
    if (is_hw) return JS_DupValue(ctx, fn_val);

    let data: [1]JSValue = [fn_val];
    const wrapped = unsafe { JS_NewCFunctionData2(ctx, wceFetchHeadersWrappedFn, "fetch", 1, 0, 1, @ptrCast(&data[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, wrapped, "__capsurf_headers_wrapped", jsBool(true)); }
    return wrapped;
}

@c fn wceFetchAccessorGetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    return unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_current_fetch_fn") };
}

@c fn wceFetchAccessorSetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const wrapped = wceWrapFetchForHeaders(ctx, v);
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_current_fetch_fn", wrapped); }
    return jsUndefined();
}

fn wceInstallFetchAccessor(ctx: *JSContext, obj: JSValue, default_fetch: JSValue) {
    if (!wceIsObj(obj)) return;
    const f_get = JS_NewCFunction2(ctx, wceFetchAccessorGetterFn, "get fetch", 0, JS_CFUNC_generic, 0);
    const f_set = JS_NewCFunction2(ctx, wceFetchAccessorSetterFn, "set fetch", 1, JS_CFUNC_generic, 0);
    const desc = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, desc, "get", f_get);
        * = JS_SetPropertyStr(ctx, desc, "set", f_set);
        * = JS_SetPropertyStr(ctx, desc, "configurable", jsBool(true));
        * = JS_SetPropertyStr(ctx, desc, "enumerable", jsBool(true));
    }
    const fk = jsNewString(ctx, "fetch");
    if (!wceDefinePropDesc(ctx, obj, fk, desc)) {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "fetch", JS_DupValue(ctx, default_fetch)); }
    }
    JS_FreeValue(ctx, fk);
    JS_FreeValue(ctx, desc);
}

fn installFetchEnv(ctx: *JSContext, global: JSValue) {
    const fetch_fn = JS_NewCFunction2(ctx, wceFetchFn, "fetch", 1, JS_CFUNC_generic, 0);
    wceMarkNative(ctx, fetch_fn, "fetch");
    defer JS_FreeValue(ctx, fetch_fn);

    wceCallGlobalIfFn(ctx, global, "__capsurf_register_fetch_core");

    let native_fetch = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_native_fetch") };
    if (!JS_IsFunction(ctx, native_fetch)) {
        JS_FreeValue(ctx, native_fetch);
        native_fetch = JS_DupValue(ctx, fetch_fn);
        unsafe {
            * = JS_SetPropertyStr(ctx, global, "__capsurf_native_fetch", JS_DupValue(ctx, native_fetch));
        }
    }
    defer JS_FreeValue(ctx, native_fetch);

    unsafe {
        * = JS_SetPropertyStr(ctx, global, "__capsurf_current_fetch_fn", JS_DupValue(ctx, fetch_fn));
    }

    let targets: [3]JSValue = [jsUndefined(), jsUndefined(), jsUndefined()];
    const tc = wceGetGlobalWindowTargets(ctx, global, &targets);
    let i: usize = 0;
    while (i < tc) : (i += 1) {
        wceInstallFetchAccessor(ctx, targets[i], fetch_fn);
        if (i > 0) {
            unsafe { * = JS_SetPropertyStr(ctx, targets[i], "__capsurf_native_fetch", JS_DupValue(ctx, native_fetch)); }
        }
        JS_FreeValue(ctx, targets[i]);
    }
}

// ============================================================================
// Entry Point
// ============================================================================

@c fn installWindowCoreEnvFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (!wceIsObj(gt)) {
        JS_FreeValue(ctx, gt);
        gt = jsUndefined();
    }
    defer JS_FreeValue(ctx, gt);

    // 1. lastQueriedNode & NativeEvent
    installNativeEventBridge(ctx, global);

    // 2. Window constructor, ActiveWindow, Window.prototype & global properties
    installWindowConstructorAndGlobals(ctx, global);

    // 3. blobUrlRegistry & URL.createObjectURL / revokeObjectURL
    installBlobUrlRegistry(ctx, global);

    // 4. IndexedDB & Web APIs Misc
    wceCallGlobalIfFn(ctx, global, "__capsurf_register_indexeddb_classes");
    wceCallGlobalIfFn(ctx, global, "__capsurf_register_web_apis_misc_classes");

    // 5. Navigator, sendBeacon, setUserAgent, clientInformation, clipboard
    installNavigator(ctx, global);

    // 6. History/Location, Timers/RAF, Promise.prototype.then wrapper, Abort, Highlight/Scheduler
    wceCallGlobalIfFn(ctx, gt, "__capsurf_register_history_location_classes");
    wceCallGlobalIfFn(ctx, global, "__capsurf_register_timers_raf");
    installPromiseThenWrapper(ctx, global);
    wceCallGlobalIfFn(ctx, gt, "__capsurf_register_abort_classes");
    wceCallGlobalIfFn(ctx, gt, "__capsurf_register_highlight_scheduler_classes");

    // 7. Messaging
    wceCallGlobalIfFn(ctx, gt, "__capsurf_register_messaging_classes");

    // 8. Fetch API
    installFetchEnv(ctx, global);

    // 9. XHR/SSE, Performance, Navigator classes
    wceCallGlobalIfFn(ctx, gt, "__capsurf_register_xhr_sse_classes");
    wceCallGlobalIfFn(ctx, gt, "__capsurf_register_performance_classes");
    wceCallGlobalIfFn(ctx, gt, "__capsurf_register_navigator_classes");
    {
        const nav_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Navigator") };
        const nav_obj = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_navigator_obj") };
        if (JS_IsFunction(ctx, nav_ctor) && wceIsObj(nav_obj)) {
            const nav_proto = unsafe { JS_GetPropertyStr(ctx, nav_ctor, "prototype") };
            if (wceIsObj(nav_proto)) {
                * = JS_SetPrototype(ctx, nav_obj, nav_proto);
            }
            JS_FreeValue(ctx, nav_proto);
        }
        JS_FreeValue(ctx, nav_obj);
        JS_FreeValue(ctx, nav_ctor);
    }

    return jsUndefined();
}

pub fn registerWindowCoreEnv(ctx: *JSContext, global: JSValue) {
    const fn_val = JS_NewCFunction2(ctx, installWindowCoreEnvFn, "__capsurf_install_window_core_env", 0, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_install_window_core_env", fn_val); }
}
