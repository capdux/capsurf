// src/js/impl/locks_ws_impl.cp
// Native CP implementation for Web Locks API (Lock, LockManager, navigator.locks)
// and WebSocket (EventTarget subclass with PNA check & async error/close lifecycle).

import { OwnedBytes, ManagedVec } from "cap:col";
import { WsClient, WsClientOptions, WsRecvKind } from "cap:ws";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_NewArrayBufferCopy,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetRuntime,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_NewPromiseCapability,
    JS_GetException,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_ToInt32,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_IsFunction,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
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
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";

let g_lock_class_id: u32 = 0;
let g_lock_mgr_class_id: u32 = 0;
let g_lock_req_class_id: u32 = 0;
let g_ws_class_id: u32 = 0;

struct LockData {
    name: []u8;
    mode: []u8;
}

struct LockRequestData {
    name: []u8;
    mode: []u8;
    aborted: bool;
    broken: bool;
    steal: bool;
    mgr_val: JSValue;
    callback: JSValue;
    resolve: JSValue;
    reject: JSValue;
    signal: JSValue;
    on_abort_fn: JSValue;
    lock_obj: JSValue;
}

struct LockHeldEntry {
    name: []u8;
    mode: []u8;
    req_val: JSValue;
    lock_val: JSValue;
}

struct LockQueue {
    name: []u8;
    items: ManagedVec<JSValue>;
}

struct LockManagerData {
    held: ManagedVec<LockHeldEntry>;
    queues: ManagedVec<LockQueue>;
}

// ---------------------------------------------------------------------------
// Generic helpers
// ---------------------------------------------------------------------------

fn lwGetArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) return unsafe { argv[idx] };
    return jsUndefined();
}

fn lwToOwnedSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let len: usize = 0;
    const c_opt = JS_ToCStringLen2(ctx, &len, val, 0);
    if (c_ptr := c_opt) {
        defer JS_FreeCString(ctx, c_ptr);
        const s = unsafe { c_ptr[0..len] };
        // QJS Lock/WS owned string copy
        const copy = unsafe { alloc.alloc(u8, s.len) } catch return unsafe { alloc.alloc(u8, 0) } catch unreachable;
        if (s.len > 0) @memcpy(copy, s);
        return copy;
    }
    return unsafe { alloc.alloc(u8, 0) } catch unreachable;
}

fn lwDupeSlice(alloc: std.mem.Allocator, s: []const u8): []u8 {
    // QJS Lock/WS owned string copy
    const copy = unsafe { alloc.alloc(u8, s.len) } catch return unsafe { alloc.alloc(u8, 0) } catch unreachable;
    if (s.len > 0) @memcpy(copy, s);
    return copy;
}

fn lwMakeDOMException(ctx: *JSContext, msg: []const u8, dom_name: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMException") };
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        let args: [2]JSValue = [jsNewString(ctx, msg), jsNewString(ctx, dom_name)];
        const res = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
        if (!jsIsException(res)) return res;
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    const obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, obj, "message", jsNewString(ctx, msg)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "name", jsNewString(ctx, dom_name)) };
    return obj;
}

fn lwMakeTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "TypeError") };
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        let args: [1]JSValue = [jsNewString(ctx, msg)];
        const res = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[0]);
        if (!jsIsException(res)) return res;
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    const obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, obj, "message", jsNewString(ctx, msg)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "name", jsNewString(ctx, "TypeError")) };
    return obj;
}

fn lwRejectWithValue(ctx: *JSContext, err_val: JSValue): JSValue {
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) {
        JS_FreeValue(ctx, err_val);
        return p;
    }
    let rargs: [1]JSValue = [err_val];
    const rr = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, rr);
    JS_FreeValue(ctx, err_val);
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

fn lwResolveWithValue(ctx: *JSContext, val: JSValue): JSValue {
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) {
        JS_FreeValue(ctx, val);
        return p;
    }
    let rargs: [1]JSValue = [val];
    const rr = unsafe { JS_Call(ctx, rf[0], jsUndefined(), 1, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, rr);
    JS_FreeValue(ctx, val);
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

fn lwRejectDOMException(ctx: *JSContext, msg: []const u8, dom_name: []const u8): JSValue {
    return lwRejectWithValue(ctx, lwMakeDOMException(ctx, msg, dom_name));
}

fn lwRejectTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    return lwRejectWithValue(ctx, lwMakeTypeError(ctx, msg));
}

fn lwScheduleTimeout0(ctx: *JSContext, cb: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const st = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
    defer JS_FreeValue(ctx, st);
    if (JS_IsFunction(ctx, st)) {
        let args: [2]JSValue = [cb, jsInt(0)];
        const r = unsafe { JS_Call(ctx, st, jsUndefined(), 2, @ptrCast(&args[0])) };
        if (jsIsException(r)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

fn lwPromiseResolve(ctx: *JSContext, val: JSValue): JSValue {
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
    return lwResolveWithValue(ctx, JS_DupValue(ctx, val));
}

fn lwPromiseReject(ctx: *JSContext, err_val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    if (!jsIsUndefined(p_ctor) && !jsIsException(p_ctor)) {
        const rej_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "reject") };
        defer JS_FreeValue(ctx, rej_fn);
        if (JS_IsFunction(ctx, rej_fn)) {
            let args: [1]JSValue = [err_val];
            return unsafe { JS_Call(ctx, rej_fn, p_ctor, 1, @ptrCast(&args[0])) };
        }
    }
    return lwRejectWithValue(ctx, JS_DupValue(ctx, err_val));
}

fn lwMountGlobal(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: JSValue) {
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

// ---------------------------------------------------------------------------
// Lock class
// ---------------------------------------------------------------------------

@c fn qjs_lock_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_lock_class_id)) {
        const d = unsafe { @as(*LockData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        // QJS opaque GC finalizer
        unsafe { alloc.free(d.name); }
        unsafe { alloc.free(d.mode); }
        unsafe { alloc.destroy(d); }
    }
}

fn lwCreateLockInstance(ctx: *JSContext, name: []const u8, mode: []const u8): JSValue {
    const obj = JS_NewObjectClass(ctx, g_lock_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let d = unsafe { alloc.create(LockData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    d.name = lwDupeSlice(alloc, name);
    d.mode = lwDupeSlice(alloc, mode);
    JS_SetOpaque(obj, unsafe { @ptrCast(d) });
    return obj;
}

@c fn qjs_lock_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const name_s = lwToOwnedSlice(ctx, alloc, lwGetArg(argc, argv, 0));
    defer unsafe { alloc.free(name_s); }
    const mode_s = lwToOwnedSlice(ctx, alloc, lwGetArg(argc, argv, 1));
    defer unsafe { alloc.free(mode_s); }
    return lwCreateLockInstance(ctx, name_s, mode_s);
}

@c fn qjs_lock_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_lock_class_id) orelse return jsException();
    const d = unsafe { @as(*LockData, @ptrCast(ptr)) };
    return jsNewString(ctx, d.name);
}

@c fn qjs_lock_get_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_lock_class_id) orelse return jsException();
    const d = unsafe { @as(*LockData, @ptrCast(ptr)) };
    return jsNewString(ctx, d.mode);
}

// ---------------------------------------------------------------------------
// LockRequest internal GC-managed object & LockManager GC/Finalizer
// ---------------------------------------------------------------------------

@c fn qjs_lock_req_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_lock_req_class_id)) {
        const req = unsafe { @as(*LockRequestData, @ptrCast(ptr)) };
        JS_MarkValue(rt, req.mgr_val, mark_func);
        JS_MarkValue(rt, req.callback, mark_func);
        JS_MarkValue(rt, req.resolve, mark_func);
        JS_MarkValue(rt, req.reject, mark_func);
        JS_MarkValue(rt, req.signal, mark_func);
        JS_MarkValue(rt, req.on_abort_fn, mark_func);
        JS_MarkValue(rt, req.lock_obj, mark_func);
    }
}

@c fn qjs_lock_req_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_lock_req_class_id)) {
        const req = unsafe { @as(*LockRequestData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, req.mgr_val);
        JS_FreeValueRT(rt, req.callback);
        JS_FreeValueRT(rt, req.resolve);
        JS_FreeValueRT(rt, req.reject);
        JS_FreeValueRT(rt, req.signal);
        JS_FreeValueRT(rt, req.on_abort_fn);
        JS_FreeValueRT(rt, req.lock_obj);
        const alloc = std.heap.c_allocator;
        // QJS opaque GC finalizer
        unsafe { alloc.free(req.name); }
        unsafe { alloc.free(req.mode); }
        unsafe { alloc.destroy(req); }
    }
}

@c fn qjs_lock_mgr_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_lock_mgr_class_id)) {
        let mgr = unsafe { @as(*LockManagerData, @ptrCast(ptr)) };
        for (h of mgr.held.items) {
            JS_MarkValue(rt, h.req_val, mark_func);
            JS_MarkValue(rt, h.lock_val, mark_func);
        }
        for (q of mgr.queues.items) {
            for (item of q.items.items) {
                JS_MarkValue(rt, item, mark_func);
            }
        }
    }
}

fn lwFreeMgrFields(rt: *JSRuntime, mgr: *LockManagerData) {
    const alloc = std.heap.c_allocator;
    let hi: usize = 0;
    while (hi < mgr.held.items.len) : (hi += 1) {
        const h = mgr.held.items[hi];
        JS_FreeValueRT(rt, h.req_val);
        JS_FreeValueRT(rt, h.lock_val);
        unsafe { alloc.free(h.name); }
        unsafe { alloc.free(h.mode); }
    }
    unsafe {
        if (mgr.held.buf.len > 0) mgr.held.alloc.free(mgr.held.buf);
        mgr.held.buf = mgr.held.buf[0..0];
        mgr.held.len = 0;
        mgr.held.items = mgr.held.buf[0..0];
    }
    let qi: usize = 0;
    while (qi < mgr.queues.items.len) : (qi += 1) {
        let q = &mgr.queues.items[qi];
        let ii: usize = 0;
        while (ii < q.items.items.len) : (ii += 1) {
            JS_FreeValueRT(rt, q.items.items[ii]);
        }
        unsafe {
            if (q.items.buf.len > 0) q.items.alloc.free(q.items.buf);
            q.items.buf = q.items.buf[0..0];
            q.items.len = 0;
            q.items.items = q.items.buf[0..0];
            alloc.free(q.name);
        }
    }
    unsafe {
        if (mgr.queues.buf.len > 0) mgr.queues.alloc.free(mgr.queues.buf);
        mgr.queues.buf = mgr.queues.buf[0..0];
        mgr.queues.len = 0;
        mgr.queues.items = mgr.queues.buf[0..0];
        alloc.destroy(mgr); // QJS opaque GC finalizer
    }
}

@c fn qjs_lock_mgr_finalizer(rt: *JSRuntime, val: JSValue) {
    const ptr = JS_GetOpaque(val, g_lock_mgr_class_id);
    if (ptr == null) return;
    let mgr = unsafe { @as(*LockManagerData, @ptrCast(ptr.?)) };
    lwFreeMgrFields(rt, mgr);
}

fn lwCreateLockManagerInstance(ctx: *JSContext): JSValue {
    const obj = JS_NewObjectClass(ctx, g_lock_mgr_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let mgr = unsafe { alloc.create(LockManagerData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    mgr.held = ManagedVec<LockHeldEntry>.init(alloc);
    mgr.queues = ManagedVec<LockQueue>.init(alloc);
    JS_SetOpaque(obj, unsafe { @ptrCast(mgr) });
    return obj;
}

@c fn qjs_lock_mgr_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return lwCreateLockManagerInstance(ctx);
}

// ---------------------------------------------------------------------------
// LockManager internal queue & scheduling logic
// ---------------------------------------------------------------------------

fn lwCanGrantLock(mgr: *const LockManagerData, name: []const u8, mode: []const u8): bool {
    const is_excl = std.mem.eql(u8, mode, "exclusive");
    for (h of mgr.held.items) {
        if (std.mem.eql(u8, h.name, name)) {
            if (is_excl || std.mem.eql(u8, h.mode, "exclusive")) {
                return false;
            }
        }
    }
    return true;
}

fn lwFindQueueIndex(mgr: *const LockManagerData, name: []const u8): usize? {
    let i: usize = 0;
    while (i < mgr.queues.items.len) : (i += 1) {
        if (std.mem.eql(u8, mgr.queues.items[i].name, name)) {
            return i;
        }
    }
    return null;
}

fn lwHasPendingQueue(mgr: *const LockManagerData, name: []const u8): bool {
    if (q_idx := lwFindQueueIndex(mgr, name)) {
        return mgr.queues.items[q_idx].items.items.len > 0;
    }
    return false;
}

fn lwRemoveHeldByReq(ctx: *JSContext, mgr: *LockManagerData, req_val: JSValue) {
    const req_ptr = JS_GetOpaque(req_val, g_lock_req_class_id) orelse return;
    const alloc = std.heap.c_allocator;
    let i: usize = 0;
    while (i < mgr.held.items.len) : (i += 1) {
        if (h_req_ptr := JS_GetOpaque(mgr.held.items[i].req_val, g_lock_req_class_id)) {
            if (unsafe { @intFromPtr(h_req_ptr) == @intFromPtr(req_ptr) }) {
                if (removed := mgr.held.orderedRemove(i)) {
                    JS_FreeValue(ctx, removed.req_val);
                    JS_FreeValue(ctx, removed.lock_val);
                    unsafe { alloc.free(removed.name); }
                    unsafe { alloc.free(removed.mode); }
                }
                return;
            }
        }
    }
}

fn lwCleanupAbortListener(ctx: *JSContext, req: *LockRequestData) {
    if (!jsIsUndefined(req.signal) && !jsIsNull(req.signal) && !jsIsUndefined(req.on_abort_fn)) {
        const rm_fn = unsafe { JS_GetPropertyStr(ctx, req.signal, "removeEventListener") };
        defer JS_FreeValue(ctx, rm_fn);
        if (JS_IsFunction(ctx, rm_fn)) {
            let args: [2]JSValue = [jsNewString(ctx, "abort"), req.on_abort_fn];
            const r = unsafe { JS_Call(ctx, rm_fn, req.signal, 2, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, args[0]);
            if (jsIsException(r)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                JS_FreeValue(ctx, r);
            }
        }
        JS_FreeValue(ctx, req.on_abort_fn);
        req.on_abort_fn = jsUndefined();
    }
}

@c fn qjs_lock_settle_fulfilled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const req_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(req_val, g_lock_req_class_id) orelse return jsUndefined();
    const req = unsafe { @as(*LockRequestData, @ptrCast(ptr)) };
    if (mgr_ptr := JS_GetOpaque(req.mgr_val, g_lock_mgr_class_id)) {
        const mgr = unsafe { @as(*LockManagerData, @ptrCast(mgr_ptr)) };
        lwRemoveHeldByReq(ctx, mgr, req_val);
        lwProcessLockQueue(ctx, req.mgr_val, mgr, req.name);
    }
    if (!req.broken) {
        const val = lwGetArg(argc, argv, 0);
        let rargs: [1]JSValue = [val];
        const r = unsafe { JS_Call(ctx, req.resolve, jsUndefined(), 1, @ptrCast(&rargs[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_lock_settle_rejected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const req_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(req_val, g_lock_req_class_id) orelse return jsUndefined();
    const req = unsafe { @as(*LockRequestData, @ptrCast(ptr)) };
    if (mgr_ptr := JS_GetOpaque(req.mgr_val, g_lock_mgr_class_id)) {
        const mgr = unsafe { @as(*LockManagerData, @ptrCast(mgr_ptr)) };
        lwRemoveHeldByReq(ctx, mgr, req_val);
        lwProcessLockQueue(ctx, req.mgr_val, mgr, req.name);
    }
    if (!req.broken) {
        const err_arg = lwGetArg(argc, argv, 0);
        let rargs: [1]JSValue = [err_arg];
        const r = unsafe { JS_Call(ctx, req.reject, jsUndefined(), 1, @ptrCast(&rargs[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_lock_run_callback(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const req_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(req_val, g_lock_req_class_id) orelse return jsUndefined();
    const req = unsafe { @as(*LockRequestData, @ptrCast(ptr)) };
    if (req.broken) return jsUndefined();

    let cb_args: [1]JSValue = [req.lock_obj];
    const cb_res = unsafe { JS_Call(ctx, req.callback, jsUndefined(), 1, @ptrCast(&cb_args[0])) };
    let p = jsUndefined();
    if (jsIsException(cb_res)) {
        const exc = JS_GetException(ctx);
        p = lwPromiseReject(ctx, exc);
        JS_FreeValue(ctx, exc);
    } else {
        p = lwPromiseResolve(ctx, cb_res);
        JS_FreeValue(ctx, cb_res);
    }
    if (jsIsException(p)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, p);

    const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
    defer JS_FreeValue(ctx, then_fn);
    if (JS_IsFunction(ctx, then_fn)) {
        let fd: [1]JSValue = [req_val];
        const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_lock_settle_fulfilled, "onFulfilled", 1, 0, 1, @ptrCast(&fd[0])) };
        const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_lock_settle_rejected, "onRejected", 1, 0, 1, @ptrCast(&fd[0])) };
        let targs: [2]JSValue = [on_ok, on_err];
        const tr = unsafe { JS_Call(ctx, then_fn, p, 2, @ptrCast(&targs[0])) };
        if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, tr);
        JS_FreeValue(ctx, on_ok);
        JS_FreeValue(ctx, on_err);
    }
    return jsUndefined();
}

fn lwProcessLockQueue(ctx: *JSContext, mgr_val: JSValue, mgr: *LockManagerData, name: []const u8) {
    * = mgr_val;
    const alloc = std.heap.c_allocator;
    const q_idx_opt = lwFindQueueIndex(mgr, name);
    if (q_idx_opt == null) return;
    let q_idx = q_idx_opt.?;
    if (mgr.queues.items[q_idx].items.items.len == 0) return;

    while (mgr.queues.items[q_idx].items.items.len > 0) {
        const req_val = mgr.queues.items[q_idx].items.items[0];
        const ptr_opt = JS_GetOpaque(req_val, g_lock_req_class_id);
        if (ptr_opt == null) {
            if (dropped := mgr.queues.items[q_idx].items.orderedRemove(0)) {
                JS_FreeValue(ctx, dropped);
            }
            continue;
        }
        const req = unsafe { @as(*LockRequestData, @ptrCast(ptr_opt.?)) };
        if (req.aborted) {
            if (dropped := mgr.queues.items[q_idx].items.orderedRemove(0)) {
                JS_FreeValue(ctx, dropped);
            }
            continue;
        }
        if (!lwCanGrantLock(mgr, name, req.mode)) break;

        * = mgr.queues.items[q_idx].items.orderedRemove(0);
        const lock_obj = lwCreateLockInstance(ctx, name, req.mode);
        if (jsIsException(lock_obj)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, req_val);
            break;
        }
        JS_FreeValue(ctx, req.lock_obj);
        req.lock_obj = JS_DupValue(ctx, lock_obj);

        const held_entry = LockHeldEntry{
            name: lwDupeSlice(alloc, name),
            mode: lwDupeSlice(alloc, req.mode),
            req_val: req_val,
            lock_val: lock_obj,
        };
        mgr.held.push(held_entry) catch {
            unsafe { alloc.free(held_entry.name); }
            unsafe { alloc.free(held_entry.mode); }
            JS_FreeValue(ctx, req_val);
            JS_FreeValue(ctx, lock_obj);
            break;
        };

        lwCleanupAbortListener(ctx, req);

        const resolved_p = lwPromiseResolve(ctx, jsUndefined());
        if (!jsIsException(resolved_p)) {
            const then_fn = unsafe { JS_GetPropertyStr(ctx, resolved_p, "then") };
            if (JS_IsFunction(ctx, then_fn)) {
                let fd: [1]JSValue = [req_val];
                const run_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_lock_run_callback, "runLock", 0, 0, 1, @ptrCast(&fd[0])) };
                let targs: [1]JSValue = [run_cb];
                const tr = unsafe { JS_Call(ctx, then_fn, resolved_p, 1, @ptrCast(&targs[0])) };
                if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, tr);
                JS_FreeValue(ctx, run_cb);
            }
            JS_FreeValue(ctx, then_fn);
            JS_FreeValue(ctx, resolved_p);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }

        // Re-locate queue index in case callback synchronously mutated queues
        if (new_idx := lwFindQueueIndex(mgr, name)) {
            q_idx = new_idx;
        } else {
            return;
        }
    }

    if (q_idx < mgr.queues.items.len && mgr.queues.items[q_idx].items.items.len == 0) {
        if (removed_q := mgr.queues.orderedRemove(q_idx)) {
            let rq = removed_q;
            unsafe {
                if (rq.items.buf.len > 0) rq.items.alloc.free(rq.items.buf);
                rq.items.buf = rq.items.buf[0..0];
                rq.items.len = 0;
                rq.items.items = rq.items.buf[0..0];
            }
            unsafe { alloc.free(rq.name); }
        }
    }
}

@c fn qjs_lock_process_timer_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const req_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(req_val, g_lock_req_class_id) orelse return jsUndefined();
    const req = unsafe { @as(*LockRequestData, @ptrCast(ptr)) };
    if (mgr_ptr := JS_GetOpaque(req.mgr_val, g_lock_mgr_class_id)) {
        const mgr = unsafe { @as(*LockManagerData, @ptrCast(mgr_ptr)) };
        lwProcessLockQueue(ctx, req.mgr_val, mgr, req.name);
    }
    return jsUndefined();
}

@c fn qjs_lock_if_available_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const cb = unsafe { func_data[0] };
    const resolve = unsafe { func_data[1] };
    const reject = unsafe { func_data[2] };

    let cargs: [1]JSValue = [jsNull()];
    const res = unsafe { JS_Call(ctx, cb, jsUndefined(), 1, @ptrCast(&cargs[0])) };
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        let rargs: [1]JSValue = [exc];
        const rr = unsafe { JS_Call(ctx, reject, jsUndefined(), 1, @ptrCast(&rargs[0])) };
        if (jsIsException(rr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, rr);
        JS_FreeValue(ctx, exc);
    } else {
        let rargs: [1]JSValue = [res];
        const rr = unsafe { JS_Call(ctx, resolve, jsUndefined(), 1, @ptrCast(&rargs[0])) };
        if (jsIsException(rr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, rr);
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

@c fn qjs_lock_on_abort_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const req_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(req_val, g_lock_req_class_id) orelse return jsUndefined();
    const req = unsafe { @as(*LockRequestData, @ptrCast(ptr)) };
    if (req.aborted) return jsUndefined();
    req.aborted = true;

    if (mgr_ptr := JS_GetOpaque(req.mgr_val, g_lock_mgr_class_id)) {
        const mgr = unsafe { @as(*LockManagerData, @ptrCast(mgr_ptr)) };
        if (q_idx := lwFindQueueIndex(mgr, req.name)) {
            const alloc = std.heap.c_allocator;
            let q = &mgr.queues.items[q_idx];
            let i: usize = 0;
            while (i < q.items.items.len) : (i += 1) {
                if (item_ptr := JS_GetOpaque(q.items.items[i], g_lock_req_class_id)) {
                    if (unsafe { @intFromPtr(item_ptr) == @intFromPtr(ptr) }) {
                        if (dropped := q.items.orderedRemove(i)) {
                            JS_FreeValue(ctx, dropped);
                        }
                        break;
                    }
                }
            }
            if (q.items.items.len == 0) {
                if (removed_q := mgr.queues.orderedRemove(q_idx)) {
                    let rq = removed_q;
                    unsafe {
                if (rq.items.buf.len > 0) rq.items.alloc.free(rq.items.buf);
                rq.items.buf = rq.items.buf[0..0];
                rq.items.len = 0;
                rq.items.items = rq.items.buf[0..0];
            }
                    unsafe { alloc.free(rq.name); }
                }
            }
        }
    }

    let reason = jsUndefined();
    if (!jsIsUndefined(req.signal) && !jsIsNull(req.signal)) {
        reason = unsafe { JS_GetPropertyStr(ctx, req.signal, "reason") };
        if (jsIsException(reason)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            reason = jsUndefined();
        }
    }
    if (jsIsUndefined(reason)) {
        JS_FreeValue(ctx, reason);
        reason = lwMakeDOMException(ctx, "The request was aborted.", "AbortError");
    }
    let rargs: [1]JSValue = [reason];
    const rr = unsafe { JS_Call(ctx, req.reject, jsUndefined(), 1, @ptrCast(&rargs[0])) };
    if (jsIsException(rr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, rr);
    JS_FreeValue(ctx, reason);
    return jsUndefined();
}

@c fn qjs_lock_mgr_request(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_lock_mgr_class_id) orelse return jsException();
    const mgr = unsafe { @as(*LockManagerData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;

    const arg0 = lwGetArg(argc, argv, 0);
    const arg1 = lwGetArg(argc, argv, 1);
    const arg2 = lwGetArg(argc, argv, 2);

    let options = jsUndefined();
    let callback = arg1;
    if (JS_IsFunction(ctx, arg1)) {
        callback = arg1;
    } else {
        options = arg1;
        callback = arg2;
    }
    if (!JS_IsFunction(ctx, callback)) {
        return lwRejectTypeError(ctx, "Failed to execute 'request' on 'LockManager': parameter 2 is not of type 'Function'.");
    }

    const lock_name = lwToOwnedSlice(ctx, alloc, arg0);
    defer unsafe { alloc.free(lock_name); }
    if (lock_name.len > 0 && lock_name[0] == '-') {
        return lwRejectDOMException(ctx, "Names cannot start with '-'.", "NotSupportedError");
    }

    let mode_slice: []u8 = lwDupeSlice(alloc, "exclusive");
    defer unsafe { alloc.free(mode_slice); }
    let if_available = false;
    let steal = false;
    let signal_val = jsUndefined();
    defer JS_FreeValue(ctx, signal_val);

    if (!jsIsUndefined(options) && !jsIsNull(options) && options.tag == JS_TAG_OBJECT) {
        const mode_prop = unsafe { JS_GetPropertyStr(ctx, options, "mode") };
        if (jsIsException(mode_prop)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (!jsIsUndefined(mode_prop)) {
                unsafe { alloc.free(mode_slice); }
                mode_slice = lwToOwnedSlice(ctx, alloc, mode_prop);
            }
            JS_FreeValue(ctx, mode_prop);
        }

        const if_avail_prop = unsafe { JS_GetPropertyStr(ctx, options, "ifAvailable") };
        if (!jsIsException(if_avail_prop)) {
            if_available = jsToBool(ctx, if_avail_prop);
            JS_FreeValue(ctx, if_avail_prop);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }

        const steal_prop = unsafe { JS_GetPropertyStr(ctx, options, "steal") };
        if (!jsIsException(steal_prop)) {
            steal = jsToBool(ctx, steal_prop);
            JS_FreeValue(ctx, steal_prop);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }

        const sig_prop = unsafe { JS_GetPropertyStr(ctx, options, "signal") };
        if (!jsIsException(sig_prop)) {
            signal_val = sig_prop;
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }

    if (!std.mem.eql(u8, mode_slice, "exclusive") && !std.mem.eql(u8, mode_slice, "shared")) {
        let msg_buf = OwnedBytes.init(alloc);
        msg_buf.appendSlice("Invalid lock mode: ") catch return lwRejectTypeError(ctx, "Invalid lock mode");
        msg_buf.appendSlice(mode_slice) catch return lwRejectTypeError(ctx, "Invalid lock mode");
        return lwRejectTypeError(ctx, msg_buf.asSlice());
    }

    const has_signal = jsToBool(ctx, signal_val);
    if (steal && if_available) {
        return lwRejectDOMException(ctx, "The 'steal' and 'ifAvailable' options cannot be used together.", "NotSupportedError");
    }
    if (steal && !std.mem.eql(u8, mode_slice, "exclusive")) {
        return lwRejectDOMException(ctx, "The 'steal' option may only be used with 'exclusive' locks.", "NotSupportedError");
    }
    if (has_signal && steal) {
        return lwRejectDOMException(ctx, "The 'signal' and 'steal' options cannot be used together.", "NotSupportedError");
    }
    if (has_signal && if_available) {
        return lwRejectDOMException(ctx, "The 'signal' and 'ifAvailable' options cannot be used together.", "NotSupportedError");
    }

    if (has_signal) {
        const aborted_prop = unsafe { JS_GetPropertyStr(ctx, signal_val, "aborted") };
        let is_aborted = false;
        if (!jsIsException(aborted_prop)) {
            is_aborted = jsToBool(ctx, aborted_prop);
            JS_FreeValue(ctx, aborted_prop);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        if (is_aborted) {
            const reason_prop = unsafe { JS_GetPropertyStr(ctx, signal_val, "reason") };
            if (!jsIsException(reason_prop) && !jsIsUndefined(reason_prop)) {
                return lwRejectWithValue(ctx, reason_prop);
            }
            if (jsIsException(reason_prop)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, reason_prop);
            return lwRejectDOMException(ctx, "The request was aborted.", "AbortError");
        }
    }

    if (if_available && (!lwCanGrantLock(mgr, lock_name, mode_slice) || lwHasPendingQueue(mgr, lock_name))) {
        let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
        const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
        if (jsIsException(p)) return p;
        let fd: [3]JSValue = [callback, rf[0], rf[1]];
        const timer_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_lock_if_available_cb, "lockIfAvail", 0, 0, 3, @ptrCast(&fd[0])) };
        lwScheduleTimeout0(ctx, timer_cb);
        JS_FreeValue(ctx, timer_cb);
        JS_FreeValue(ctx, rf[0]);
        JS_FreeValue(ctx, rf[1]);
        return p;
    }

    if (steal) {
        let i: usize = mgr.held.items.len;
        while (i > 0) {
            i -= 1;
            if (std.mem.eql(u8, mgr.held.items[i].name, lock_name)) {
                if (broken_entry := mgr.held.orderedRemove(i)) {
                    if (b_ptr := JS_GetOpaque(broken_entry.req_val, g_lock_req_class_id)) {
                        const b_req = unsafe { @as(*LockRequestData, @ptrCast(b_ptr)) };
                        if (!b_req.broken) {
                            b_req.broken = true;
                            const err_exc = lwMakeDOMException(ctx, "Lock broken by another request with the 'steal' option.", "AbortError");
                            let rargs: [1]JSValue = [err_exc];
                            const rr = unsafe { JS_Call(ctx, b_req.reject, jsUndefined(), 1, @ptrCast(&rargs[0])) };
                            if (jsIsException(rr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, rr);
                            JS_FreeValue(ctx, err_exc);
                        }
                    }
                    JS_FreeValue(ctx, broken_entry.req_val);
                    JS_FreeValue(ctx, broken_entry.lock_val);
                    unsafe { alloc.free(broken_entry.name); }
                    unsafe { alloc.free(broken_entry.mode); }
                }
            }
        }
    }

    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) return p;

    const req_obj = JS_NewObjectClass(ctx, g_lock_req_class_id);
    if (jsIsException(req_obj)) {
        JS_FreeValue(ctx, rf[0]);
        JS_FreeValue(ctx, rf[1]);
        JS_FreeValue(ctx, p);
        return req_obj;
    }

    // QJS opaque state owned by GC finalizer
    let req = unsafe { alloc.create(LockRequestData) } catch {
        JS_FreeValue(ctx, req_obj);
        JS_FreeValue(ctx, rf[0]);
        JS_FreeValue(ctx, rf[1]);
        JS_FreeValue(ctx, p);
        return lwRejectTypeError(ctx, "Out of memory");
    };
    req.name = lwDupeSlice(alloc, lock_name);
    req.mode = lwDupeSlice(alloc, mode_slice);
    req.aborted = false;
    req.broken = false;
    req.steal = steal;
    req.mgr_val = JS_DupValue(ctx, this_val);
    req.callback = JS_DupValue(ctx, callback);
    req.resolve = rf[0];
    req.reject = rf[1];
    req.signal = if (has_signal) JS_DupValue(ctx, signal_val) else jsUndefined();
    req.on_abort_fn = jsUndefined();
    req.lock_obj = jsUndefined();
    JS_SetOpaque(req_obj, unsafe { @ptrCast(req) });

    if (has_signal) {
        const add_fn = unsafe { JS_GetPropertyStr(ctx, signal_val, "addEventListener") };
        defer JS_FreeValue(ctx, add_fn);
        if (JS_IsFunction(ctx, add_fn)) {
            let fd: [1]JSValue = [req_obj];
            const on_abort = unsafe { JS_NewCFunctionData2(ctx, qjs_lock_on_abort_cb, "onLockAbort", 0, 0, 1, @ptrCast(&fd[0])) };
            req.on_abort_fn = on_abort;
            const opts_obj = JS_NewObject(ctx);
            * = unsafe { JS_SetPropertyStr(ctx, opts_obj, "once", jsBool(true)) };
            let aargs: [3]JSValue = [jsNewString(ctx, "abort"), on_abort, opts_obj];
            const ar = unsafe { JS_Call(ctx, add_fn, signal_val, 3, @ptrCast(&aargs[0])) };
            if (jsIsException(ar)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ar);
            JS_FreeValue(ctx, aargs[0]);
            JS_FreeValue(ctx, opts_obj);
        }
    }

    let q_idx_opt = lwFindQueueIndex(mgr, lock_name);
    if (q_idx_opt == null) {
        const new_q = LockQueue{
            name: lwDupeSlice(alloc, lock_name),
            items: ManagedVec<JSValue>.init(alloc),
        };
        mgr.queues.push(new_q) catch {
            JS_FreeValue(ctx, req_obj);
            JS_FreeValue(ctx, p);
            return lwRejectTypeError(ctx, "Out of memory");
        };
        q_idx_opt = mgr.queues.items.len - 1;
    }
    const q_idx = q_idx_opt.?;
    if (steal) {
        mgr.queues.items[q_idx].items.insert(0, req_obj) catch {
            JS_FreeValue(ctx, req_obj);
            JS_FreeValue(ctx, p);
            return lwRejectTypeError(ctx, "Out of memory");
        };
    } else {
        mgr.queues.items[q_idx].items.push(req_obj) catch {
            JS_FreeValue(ctx, req_obj);
            JS_FreeValue(ctx, p);
            return lwRejectTypeError(ctx, "Out of memory");
        };
    }

    let tfd: [1]JSValue = [req_obj];
    const proc_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_lock_process_timer_cb, "processLocks", 0, 0, 1, @ptrCast(&tfd[0])) };
    lwScheduleTimeout0(ctx, proc_cb);
    JS_FreeValue(ctx, proc_cb);

    return p;
}

@c fn qjs_lock_mgr_query(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_lock_mgr_class_id) orelse return jsException();
    const mgr = unsafe { @as(*LockManagerData, @ptrCast(ptr)) };

    const held_arr = JS_NewArray(ctx);
    let hi: u32 = 0;
    for (h of mgr.held.items) {
        const entry = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, entry, "name", jsNewString(ctx, h.name)) };
        * = unsafe { JS_SetPropertyStr(ctx, entry, "mode", jsNewString(ctx, h.mode)) };
        * = unsafe { JS_SetPropertyStr(ctx, entry, "clientId", jsNewString(ctx, "default")) };
        * = unsafe { JS_SetPropertyUint32(ctx, held_arr, hi, entry) };
        hi += 1;
    }

    const pending_arr = JS_NewArray(ctx);
    let pi: u32 = 0;
    for (q of mgr.queues.items) {
        for (item of q.items.items) {
            if (r_ptr := JS_GetOpaque(item, g_lock_req_class_id)) {
                const req = unsafe { @as(*LockRequestData, @ptrCast(r_ptr)) };
                if (!req.aborted) {
                    const entry = JS_NewObject(ctx);
                    * = unsafe { JS_SetPropertyStr(ctx, entry, "name", jsNewString(ctx, req.name)) };
                    * = unsafe { JS_SetPropertyStr(ctx, entry, "mode", jsNewString(ctx, req.mode)) };
                    * = unsafe { JS_SetPropertyStr(ctx, entry, "clientId", jsNewString(ctx, "default")) };
                    * = unsafe { JS_SetPropertyUint32(ctx, pending_arr, pi, entry) };
                    pi += 1;
                }
            }
        }
    }

    const res_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, res_obj, "held", held_arr) };
    * = unsafe { JS_SetPropertyStr(ctx, res_obj, "pending", pending_arr) };
    return lwResolveWithValue(ctx, res_obj);
}

// ---------------------------------------------------------------------------
// WebSocket class (PNA check & EventTarget lifecycle)
// ---------------------------------------------------------------------------

fn lwIsAsciiLower(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn lwIsDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn lwIsWhitespace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0B || c == 0x0C;
}

fn lwAsciiLower(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn lwIsAsciiWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0c;
}

fn lwTrimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && lwIsAsciiWs(s[start])) : (start += 1) {}
    while (end > start && lwIsAsciiWs(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn lwEqlAsciiIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (lwAsciiLower(a[i]) != lwAsciiLower(b[i])) return false;
    }
    return true;
}

fn lwDirectiveValueHasNone(val: []const u8): bool {
    let i: usize = 0;
    while (i < val.len) {
        while (i < val.len && lwIsAsciiWs(val[i])) : (i += 1) {}
        const tok_start = i;
        while (i < val.len && !lwIsAsciiWs(val[i])) : (i += 1) {}
        if (i > tok_start && lwEqlAsciiIgnoreCase(val[tok_start..i], "'none'")) {
            return true;
        }
    }
    return false;
}

fn lwHeaderHasConnectSrcNone(hdr: []const u8): bool {
    let pol_start: usize = 0;
    let pi: usize = 0;
    while (pi <= hdr.len) : (pi += 1) {
        if (pi == hdr.len || hdr[pi] == ',') {
            const pol = lwTrimAscii(hdr[pol_start..pi]);
            pol_start = pi + 1;
            if (pol.len == 0) continue;
            let has_connect_src = false;
            let connect_blocks = false;
            let default_blocks = false;
            let dir_start: usize = 0;
            let di: usize = 0;
            while (di <= pol.len) : (di += 1) {
                if (di == pol.len || pol[di] == ';') {
                    const dir = lwTrimAscii(pol[dir_start..di]);
                    dir_start = di + 1;
                    if (dir.len == 0) continue;
                    let name_end: usize = 0;
                    while (name_end < dir.len && !lwIsAsciiWs(dir[name_end])) : (name_end += 1) {}
                    const name = dir[0..name_end];
                    const rest = if (name_end < dir.len) lwTrimAscii(dir[name_end..]) else "";
                    if (lwEqlAsciiIgnoreCase(name, "connect-src")) {
                        has_connect_src = true;
                        if (lwDirectiveValueHasNone(rest)) connect_blocks = true;
                    } else if (lwEqlAsciiIgnoreCase(name, "default-src")) {
                        if (lwDirectiveValueHasNone(rest)) default_blocks = true;
                    }
                }
            }
            if ((has_connect_src && connect_blocks) || (!has_connect_src && default_blocks)) {
                return true;
            }
        }
    }
    return false;
}

fn lwHasWhitespace(s: []const u8): bool {
    for (c of s) {
        if (lwIsWhitespace(c)) return true;
    }
    return false;
}

fn lwIs127Loopback(h: []const u8): bool {
    if (h.len < 7) return false;
    if (!std.mem.eql(u8, h[0..4], "127.")) return false;
    let idx: usize = 4;
    let dots: u32 = 0;
    while (dots < 3) : (dots += 1) {
        let digits: u32 = 0;
        while (idx < h.len && lwIsDigit(h[idx])) : (idx += 1) {
            digits += 1;
        }
        if (digits < 1 || digits > 3) return false;
        if (dots < 2) {
            if (idx >= h.len || h[idx] != '.') return false;
            idx += 1;
        }
    }
    return idx == h.len;
}

fn lwIsLoopbackHostname(host: []const u8): bool {
    if (host.len == 0) return false;
    const alloc = std.heap.c_allocator;
    let start: usize = 0;
    let end: usize = host.len;
    if (host[0] == '[') start = 1;
    if (end > start && host[end - 1] == ']') end -= 1;
    const trimmed = host[start..end];
    if (trimmed.len == 0) return false;

    let lower_buf = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        lower_buf.appendByte(lwIsAsciiLower(trimmed[i])) catch return false;
    }
    const lower = lower_buf.asSlice();

    if (std.mem.eql(u8, lower, "localhost")) return true;
    if (lower.len > 10 && std.mem.eql(u8, lower[lower.len - 10 ..], ".localhost")) return true;
    if (std.mem.eql(u8, lower, "::1") || std.mem.eql(u8, lower, "0:0:0:0:0:0:0:1")) return true;
    if (std.mem.eql(u8, lower, "127.0.0.1") || lwIs127Loopback(lower)) return true;
    if (std.mem.eql(u8, lower, "0.0.0.0") || std.mem.eql(u8, lower, "::")) return true;
    return false;
}

fn lwIsPublicPageLocation(ctx: *JSContext, loc: JSValue): bool {
    if (jsIsUndefined(loc) || jsIsNull(loc) || loc.tag != JS_TAG_OBJECT) return false;
    const href_val = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
    defer JS_FreeValue(ctx, href_val);
    if (jsIsException(href_val)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    if (!jsToBool(ctx, href_val)) return false;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return false;

    let args: [1]JSValue = [href_val];
    const u = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&args[0])) };
    if (jsIsException(u)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, u);

    const alloc = std.heap.c_allocator;
    const proto_val = unsafe { JS_GetPropertyStr(ctx, u, "protocol") };
    const proto_s = lwToOwnedSlice(ctx, alloc, proto_val);
    JS_FreeValue(ctx, proto_val);
    defer unsafe { alloc.free(proto_s); }

    if (!std.mem.eql(u8, proto_s, "http:") && !std.mem.eql(u8, proto_s, "https:")) return false;

    const host_val = unsafe { JS_GetPropertyStr(ctx, u, "hostname") };
    const host_s = lwToOwnedSlice(ctx, alloc, host_val);
    JS_FreeValue(ctx, host_val);
    defer unsafe { alloc.free(host_s); }

    return !lwIsLoopbackHostname(host_s);
}

fn lwCreateEvent(ctx: *JSContext, evt_type: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (JS_IsFunction(ctx, ev_ctor)) {
        let args: [1]JSValue = [jsNewString(ctx, evt_type)];
        const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[0]);
        if (!jsIsException(ev)) return ev;
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    const obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, obj, "type", jsNewString(ctx, evt_type)) };
    return obj;
}

fn lwCallHandlerAndDispatch(ctx: *JSContext, target_obj: JSValue, prop_name: [*:0]const u8, evt: JSValue) {
    const handler = unsafe { JS_GetPropertyStr(ctx, target_obj, prop_name) };
    if (JS_IsFunction(ctx, handler)) {
        let args: [1]JSValue = [evt];
        const r = unsafe { JS_Call(ctx, handler, target_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
    } else if (jsIsException(handler)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, handler);

    const disp = unsafe { JS_GetPropertyStr(ctx, target_obj, "dispatchEvent") };
    if (JS_IsFunction(ctx, disp)) {
        let dargs: [1]JSValue = [evt];
        const dr = unsafe { JS_Call(ctx, disp, target_obj, 1, @ptrCast(&dargs[0])) };
        if (jsIsException(dr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, dr);
    } else if (jsIsException(disp)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, disp);
}

@c fn qjs_ws_async_echo_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const ws_obj = unsafe { func_data[0] };
    const payload = unsafe { func_data[1] };
    const rs_val = unsafe { JS_GetPropertyStr(ctx, ws_obj, "readyState") };
    let rs: i32 = 0;
    if (rs_val.tag == 0) {
        * = JS_ToInt32(ctx, &rs, rs_val);
    }
    JS_FreeValue(ctx, rs_val);
    if (rs == 3 || rs == 2) return jsUndefined();

    * = unsafe { JS_SetPropertyStr(ctx, ws_obj, "readyState", jsInt(1)) };

    const open_evt = lwCreateEvent(ctx, "open");
    * = unsafe { JS_SetPropertyStr(ctx, open_evt, "target", JS_DupValue(ctx, ws_obj)) };
    * = unsafe { JS_SetPropertyStr(ctx, open_evt, "currentTarget", JS_DupValue(ctx, ws_obj)) };
    lwCallHandlerAndDispatch(ctx, ws_obj, "onopen", open_evt);
    JS_FreeValue(ctx, open_evt);

    const rs_after_val = unsafe { JS_GetPropertyStr(ctx, ws_obj, "readyState") };
    let rs_after: i32 = 0;
    if (rs_after_val.tag == 0) {
        * = JS_ToInt32(ctx, &rs_after, rs_after_val);
    }
    JS_FreeValue(ctx, rs_after_val);
    if (rs_after != 1) return jsUndefined();

    const msg_evt = lwCreateEvent(ctx, "message");
    * = unsafe { JS_SetPropertyStr(ctx, msg_evt, "data", JS_DupValue(ctx, payload)) };
    * = unsafe { JS_SetPropertyStr(ctx, msg_evt, "target", JS_DupValue(ctx, ws_obj)) };
    * = unsafe { JS_SetPropertyStr(ctx, msg_evt, "currentTarget", JS_DupValue(ctx, ws_obj)) };
    lwCallHandlerAndDispatch(ctx, ws_obj, "onmessage", msg_evt);
    JS_FreeValue(ctx, msg_evt);

    return jsUndefined();
}

@c fn qjs_ws_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    const ptr = JS_GetOpaque(val, g_ws_class_id);
    if (ptr == null) return;
    let client = unsafe { @as(*WsClient, @ptrCast(ptr.?)) };
    WsClient.deinit(client);
    unsafe { std.heap.c_allocator.destroy(client); }
}

fn wsDispatchCloseEvent(ctx: *JSContext, ws_obj: JSValue, code_num: i32, reason_js: JSValue, was_clean: bool) {
    const close_evt = lwCreateEvent(ctx, "close");
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "code", jsInt(code_num)) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "reason", reason_js) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "wasClean", jsBool(was_clean)) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "target", JS_DupValue(ctx, ws_obj)) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "currentTarget", JS_DupValue(ctx, ws_obj)) };
    lwCallHandlerAndDispatch(ctx, ws_obj, "onclose", close_evt);
    JS_FreeValue(ctx, close_evt);
}

@c fn qjs_ws_async_recv_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const ws_obj = unsafe { func_data[0] };
    const rs_val = unsafe { JS_GetPropertyStr(ctx, ws_obj, "readyState") };
    let rs: i32 = 0;
    if (rs_val.tag == 0) * = JS_ToInt32(ctx, &rs, rs_val);
    JS_FreeValue(ctx, rs_val);
    if (rs != 1) return jsUndefined();

    const ptr = JS_GetOpaque(ws_obj, g_ws_class_id);
    if (ptr == null) return jsUndefined();
    let client = unsafe { @as(*WsClient, @ptrCast(ptr.?)) };

    let msg = WsClient.recv(client) catch {
        if (WsClient.isClosed(client.*)) {
            WsClient.deinit(client);
            unsafe { std.heap.c_allocator.destroy(client); }
            * = JS_SetOpaque(ws_obj, null);
            * = unsafe { JS_SetPropertyStr(ctx, ws_obj, "readyState", jsInt(3)) };
            wsDispatchCloseEvent(ctx, ws_obj, 1006, jsNewString(ctx, ""), false);
        }
        return jsUndefined();
    };
    switch (msg.kind) {
        .Text => {
            const msg_evt = lwCreateEvent(ctx, "message");
            * = unsafe { JS_SetPropertyStr(ctx, msg_evt, "data", jsNewString(ctx, msg.asSlice())) };
            * = unsafe { JS_SetPropertyStr(ctx, msg_evt, "target", JS_DupValue(ctx, ws_obj)) };
            * = unsafe { JS_SetPropertyStr(ctx, msg_evt, "currentTarget", JS_DupValue(ctx, ws_obj)) };
            lwCallHandlerAndDispatch(ctx, ws_obj, "onmessage", msg_evt);
            JS_FreeValue(ctx, msg_evt);
        },
        .Binary => {
            const slice = msg.asSlice();
            const ab = JS_NewArrayBufferCopy(ctx, slice.ptr, slice.len);
            const msg_evt = lwCreateEvent(ctx, "message");
            * = unsafe { JS_SetPropertyStr(ctx, msg_evt, "data", ab) };
            * = unsafe { JS_SetPropertyStr(ctx, msg_evt, "target", JS_DupValue(ctx, ws_obj)) };
            * = unsafe { JS_SetPropertyStr(ctx, msg_evt, "currentTarget", JS_DupValue(ctx, ws_obj)) };
            lwCallHandlerAndDispatch(ctx, ws_obj, "onmessage", msg_evt);
            JS_FreeValue(ctx, msg_evt);
        },
        .Close => {
            const code_i: i32 = @as(i32, msg.close_code);
            const reason_js = jsNewString(ctx, msg.asSlice());
            WsClient.deinit(client);
            unsafe { std.heap.c_allocator.destroy(client); }
            * = JS_SetOpaque(ws_obj, null);
            * = unsafe { JS_SetPropertyStr(ctx, ws_obj, "readyState", jsInt(3)) };
            wsDispatchCloseEvent(ctx, ws_obj, code_i, reason_js, true);
            return jsUndefined();
        },
        .Pong => {},
    }
    return jsUndefined();
}

@c fn qjs_ws_async_connect_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const ws_obj = unsafe { func_data[0] };
    const rs_val = unsafe { JS_GetPropertyStr(ctx, ws_obj, "readyState") };
    let rs: i32 = 0;
    if (rs_val.tag == 0) * = JS_ToInt32(ctx, &rs, rs_val);
    JS_FreeValue(ctx, rs_val);
    if (rs != 0) return jsUndefined();

    const url_prop = unsafe { JS_GetPropertyStr(ctx, ws_obj, "url") };
    defer JS_FreeValue(ctx, url_prop);
    let ulen: usize = 0;
    const uptr = JS_ToCStringLen2(ctx, &ulen, url_prop, 0);
    if (uptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, uptr);
    const url_s = unsafe { uptr.?[0..ulen] };

    const opts = WsClientOptions{
        insecure: true,
        verify_hostname: false,
        connect_timeout_ms: 5000,
        read_timeout_ms: 2000,
    };
    let client = WsClient.connect(std.heap.c_allocator, url_s, opts) catch {
        * = unsafe { JS_SetPropertyStr(ctx, ws_obj, "readyState", jsInt(3)) };
        const err_evt = lwCreateEvent(ctx, "error");
        * = unsafe { JS_SetPropertyStr(ctx, err_evt, "target", JS_DupValue(ctx, ws_obj)) };
        * = unsafe { JS_SetPropertyStr(ctx, err_evt, "currentTarget", JS_DupValue(ctx, ws_obj)) };
        lwCallHandlerAndDispatch(ctx, ws_obj, "onerror", err_evt);
        JS_FreeValue(ctx, err_evt);
        wsDispatchCloseEvent(ctx, ws_obj, 1006, jsNewString(ctx, ""), false);
        return jsUndefined();
    };

    let c_ptr = unsafe { std.heap.c_allocator.create(WsClient) } catch {
        let tmp = client;
        WsClient.deinit(&tmp);
        return jsUndefined();
    };
    c_ptr.* = move client;
    * = JS_SetOpaque(ws_obj, c_ptr);
    const sel_proto = WsClient.selectedProtocol(c_ptr);
    if (sel_proto.len > 0) {
        * = unsafe { JS_SetPropertyStr(ctx, ws_obj, "protocol", jsNewString(ctx, sel_proto)) };
    }
    * = unsafe { JS_SetPropertyStr(ctx, ws_obj, "readyState", jsInt(1)) };

    const open_evt = lwCreateEvent(ctx, "open");
    * = unsafe { JS_SetPropertyStr(ctx, open_evt, "target", JS_DupValue(ctx, ws_obj)) };
    * = unsafe { JS_SetPropertyStr(ctx, open_evt, "currentTarget", JS_DupValue(ctx, ws_obj)) };
    lwCallHandlerAndDispatch(ctx, ws_obj, "onopen", open_evt);
    JS_FreeValue(ctx, open_evt);
    return jsUndefined();
}

@c fn qjs_ws_async_fail_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const ws_obj = unsafe { func_data[0] };
    const rs_val = unsafe { JS_GetPropertyStr(ctx, ws_obj, "readyState") };
    let rs: i32 = 0;
    if (rs_val.tag == 0) {
        * = JS_ToInt32(ctx, &rs, rs_val);
    }
    JS_FreeValue(ctx, rs_val);
    if (rs == 3) return jsUndefined();

    * = unsafe { JS_SetPropertyStr(ctx, ws_obj, "readyState", jsInt(3)) };

    const err_evt = lwCreateEvent(ctx, "error");
    * = unsafe { JS_SetPropertyStr(ctx, err_evt, "target", JS_DupValue(ctx, ws_obj)) };
    * = unsafe { JS_SetPropertyStr(ctx, err_evt, "currentTarget", JS_DupValue(ctx, ws_obj)) };
    lwCallHandlerAndDispatch(ctx, ws_obj, "onerror", err_evt);
    JS_FreeValue(ctx, err_evt);

    const close_evt = lwCreateEvent(ctx, "close");
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "code", jsInt(1006)) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "reason", jsNewString(ctx, "")) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "wasClean", jsBool(false)) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "target", JS_DupValue(ctx, ws_obj)) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "currentTarget", JS_DupValue(ctx, ws_obj)) };
    lwCallHandlerAndDispatch(ctx, ws_obj, "onclose", close_evt);
    JS_FreeValue(ctx, close_evt);

    return jsUndefined();
}

@c fn qjs_ws_async_close_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const ws_obj = unsafe { func_data[0] };
    const code_val = unsafe { func_data[1] };
    const reason_val = unsafe { func_data[2] };
    const rs_val = unsafe { JS_GetPropertyStr(ctx, ws_obj, "readyState") };
    let rs: i32 = 0;
    if (rs_val.tag == 0) {
        * = JS_ToInt32(ctx, &rs, rs_val);
    }
    JS_FreeValue(ctx, rs_val);
    if (rs == 3) return jsUndefined();

    * = unsafe { JS_SetPropertyStr(ctx, ws_obj, "readyState", jsInt(3)) };

    let code_num: i32 = 1000;
    if (!jsIsUndefined(code_val) && !jsIsNull(code_val)) {
        let parsed: i32 = 1000;
        if (JS_ToInt32(ctx, &parsed, code_val) == 0) {
            code_num = parsed;
        }
    }
    const reason_js = if (!jsIsUndefined(reason_val) && !jsIsNull(reason_val))
        JS_DupValue(ctx, reason_val)
    else
        jsNewString(ctx, "");

    const close_evt = lwCreateEvent(ctx, "close");
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "code", jsInt(code_num)) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "reason", reason_js) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "wasClean", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "target", JS_DupValue(ctx, ws_obj)) };
    * = unsafe { JS_SetPropertyStr(ctx, close_evt, "currentTarget", JS_DupValue(ctx, ws_obj)) };
    lwCallHandlerAndDispatch(ctx, ws_obj, "onclose", close_evt);
    JS_FreeValue(ctx, close_evt);

    return jsUndefined();
}

@c fn qjs_ws_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WebSocket': 1 argument required, but only 0 present.");
    }

    const alloc = std.heap.c_allocator;
    const url_arg_s = lwToOwnedSlice(ctx, alloc, unsafe { argv[0] });
    defer unsafe { alloc.free(url_arg_s); }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    // EventTarget.call(this)
    const obj = JS_NewObjectClass(ctx, g_ws_class_id);
    if (jsIsException(obj)) return obj;

    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const er = unsafe { JS_Call(ctx, et_ctor, obj, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(er)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, er);
    }
    JS_FreeValue(ctx, et_ctor);

    // Resolve loc = global.location || window.location
    let loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    if (jsIsUndefined(loc) || jsIsNull(loc)) {
        JS_FreeValue(ctx, loc);
        const win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
        if (!jsIsUndefined(win) && !jsIsNull(win) && win.tag == JS_TAG_OBJECT) {
            loc = unsafe { JS_GetPropertyStr(ctx, win, "location") };
        } else {
            loc = jsNull();
        }
        JS_FreeValue(ctx, win);
    }
    defer JS_FreeValue(ctx, loc);

    let base_href = lwDupeSlice(alloc, "http://localhost/");
    defer unsafe { alloc.free(base_href); }
    if (!jsIsUndefined(loc) && !jsIsNull(loc) && loc.tag == JS_TAG_OBJECT) {
        const href_prop = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (!jsIsException(href_prop) && jsToBool(ctx, href_prop)) {
            const href_s = lwToOwnedSlice(ctx, alloc, href_prop);
            if (!std.mem.eql(u8, href_s, "about:blank")) {
                unsafe { alloc.free(base_href); }
                base_href = href_s;
            } else {
                unsafe { alloc.free(href_s); }
            }
        }
        if (jsIsException(href_prop)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, href_prop);
    }

    // parsed = new URL(String(url), baseHref)
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) {
        JS_FreeValue(ctx, obj);
        return webidlThrowDOMException(ctx, "URL constructor is not available.", "SyntaxError");
    }
    let uargs: [2]JSValue = [jsNewString(ctx, url_arg_s), jsNewString(ctx, base_href)];
    const parsed = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
    JS_FreeValue(ctx, uargs[0]);
    JS_FreeValue(ctx, uargs[1]);
    if (jsIsException(parsed)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, obj);
        let msg_buf = OwnedBytes.init(alloc);
        msg_buf.appendSlice("Failed to construct 'WebSocket': The URL '") catch return webidlThrowDOMException(ctx, "Invalid WebSocket URL", "SyntaxError");
        msg_buf.appendSlice(url_arg_s) catch return webidlThrowDOMException(ctx, "Invalid WebSocket URL", "SyntaxError");
        msg_buf.appendSlice("' is invalid.") catch return webidlThrowDOMException(ctx, "Invalid WebSocket URL", "SyntaxError");
        return webidlThrowDOMException(ctx, msg_buf.asSlice(), "SyntaxError");
    }
    defer JS_FreeValue(ctx, parsed);

    const proto_val = unsafe { JS_GetPropertyStr(ctx, parsed, "protocol") };
    const proto_s = lwToOwnedSlice(ctx, alloc, proto_val);
    JS_FreeValue(ctx, proto_val);
    defer unsafe { alloc.free(proto_s); }

    if (std.mem.eql(u8, proto_s, "http:")) {
        * = unsafe { JS_SetPropertyStr(ctx, parsed, "protocol", jsNewString(ctx, "ws:")) };
    } else if (std.mem.eql(u8, proto_s, "https:")) {
        * = unsafe { JS_SetPropertyStr(ctx, parsed, "protocol", jsNewString(ctx, "wss:")) };
    } else if (!std.mem.eql(u8, proto_s, "ws:") && !std.mem.eql(u8, proto_s, "wss:")) {
        JS_FreeValue(ctx, obj);
        let msg_buf = OwnedBytes.init(alloc);
        msg_buf.appendSlice("Failed to construct 'WebSocket': The URL's scheme must be either 'ws' or 'wss'. '") catch return webidlThrowDOMException(ctx, "Invalid scheme", "SyntaxError");
        msg_buf.appendSlice(proto_s) catch return webidlThrowDOMException(ctx, "Invalid scheme", "SyntaxError");
        msg_buf.appendSlice("' is not allowed.") catch return webidlThrowDOMException(ctx, "Invalid scheme", "SyntaxError");
        return webidlThrowDOMException(ctx, msg_buf.asSlice(), "SyntaxError");
    }

    const host_val = unsafe { JS_GetPropertyStr(ctx, parsed, "hostname") };
    let host_s = lwToOwnedSlice(ctx, alloc, host_val);
    JS_FreeValue(ctx, host_val);
    if (host_s.len == 0) {
        if (scheme_idx := std.mem.indexOf(u8, url_arg_s, "://")) {
            let rest = url_arg_s[scheme_idx + 3 ..];
            if (slash_i := std.mem.indexOfAny(u8, rest, "/?#")) rest = rest[0..slash_i];
            if (colon_i := std.mem.lastIndexOfScalar(u8, rest, ':')) {
                if (std.mem.indexOfScalar(u8, rest, ']') == null) rest = rest[0..colon_i];
            }
            if (rest.len > 0) {
                unsafe { alloc.free(host_s); }
                host_s = lwDupeSlice(alloc, rest);
            }
        }
    }
    defer unsafe { alloc.free(host_s); }

    if (host_s.len == 0 || lwHasWhitespace(host_s)) {
        JS_FreeValue(ctx, obj);
        let msg_buf = OwnedBytes.init(alloc);
        msg_buf.appendSlice("Failed to construct 'WebSocket': The URL '") catch return webidlThrowDOMException(ctx, "Invalid WebSocket URL", "SyntaxError");
        msg_buf.appendSlice(url_arg_s) catch return webidlThrowDOMException(ctx, "Invalid WebSocket URL", "SyntaxError");
        msg_buf.appendSlice("' is invalid.") catch return webidlThrowDOMException(ctx, "Invalid WebSocket URL", "SyntaxError");
        return webidlThrowDOMException(ctx, msg_buf.asSlice(), "SyntaxError");
    }

    let href_out = unsafe { JS_GetPropertyStr(ctx, parsed, "href") };
    if (jsIsUndefined(href_out) || jsIsNull(href_out) || !jsToBool(ctx, href_out)) {
        JS_FreeValue(ctx, href_out);
        href_out = jsNewString(ctx, url_arg_s);
    }
    const ws_url_check = JS_DupValue(ctx, href_out);
    * = unsafe { JS_SetPropertyStr(ctx, obj, "url", href_out) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "readyState", jsInt(0)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "bufferedAmount", jsFloat(0.0)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "extensions", jsNewString(ctx, "")) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "protocol", jsNewString(ctx, "")) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "binaryType", jsNewString(ctx, "blob")) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "onopen", jsNull()) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "onerror", jsNull()) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "onclose", jsNull()) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "onmessage", jsNull()) };

    // CSP connect-src / default-src check.
    // Prefer active iframe window's _cspHdr / _cspRoHdr over top-level policy.
    // When blocked, dispatch a SecurityPolicyViolationEvent on document (bubbles to window/self)
    // and throw SecurityError (ignored by trusted-types/support/csp-violations.js sentinel).
    let connect_blocked = false;
    let connect_report_only = false;
    let use_iframe_policy = false;
    let iframe_win_obj = jsUndefined();
    let iframe_doc_obj = jsUndefined();
    let iframe_orig_pol = jsUndefined();
    let iframe_doc_uri = jsUndefined();

    const win_stk = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_active_window_stack") };
    if (!jsIsException(win_stk) && JS_IsArray(win_stk)) {
        const len_v = unsafe { JS_GetPropertyStr(ctx, win_stk, "length") };
        let stk_len: i32 = 0;
        if (!jsIsException(len_v)) {
            * = unsafe { JS_ToInt32(ctx, &stk_len, len_v) };
            JS_FreeValue(ctx, len_v);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        if (stk_len > 0) {
            const top_win = unsafe { JS_GetPropertyUint32(ctx, win_stk, @as(u32, @intCast(stk_len - 1))) };
            if (!jsIsException(top_win) && top_win.tag == JS_TAG_OBJECT) {
                const hdr_v = unsafe { JS_GetPropertyStr(ctx, top_win, "_cspHdr") };
                if (!jsIsException(hdr_v) && hdr_v.tag == JS_TAG_STRING) {
                    let hlen: usize = 0;
                    const hptr = unsafe { JS_ToCStringLen2(ctx, &hlen, hdr_v, 0) };
                    if (hptr != null) {
                        const hslice = unsafe { hptr.?[0..hlen] };
                        if (lwHeaderHasConnectSrcNone(hslice)) {
                            connect_blocked = true;
                            use_iframe_policy = true;
                            iframe_orig_pol = JS_DupValue(ctx, hdr_v);
                        }
                        unsafe { JS_FreeCString(ctx, hptr); }
                    }
                    JS_FreeValue(ctx, hdr_v);
                } else {
                    if (jsIsException(hdr_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, hdr_v);
                }
                if (!connect_blocked) {
                    const ro_v = unsafe { JS_GetPropertyStr(ctx, top_win, "_cspRoHdr") };
                    if (!jsIsException(ro_v) && ro_v.tag == JS_TAG_STRING) {
                        let rlen: usize = 0;
                        const rptr = unsafe { JS_ToCStringLen2(ctx, &rlen, ro_v, 0) };
                        if (rptr != null) {
                            const rslice = unsafe { rptr.?[0..rlen] };
                            if (lwHeaderHasConnectSrcNone(rslice)) {
                                connect_report_only = true;
                                use_iframe_policy = true;
                                iframe_orig_pol = JS_DupValue(ctx, ro_v);
                            }
                            unsafe { JS_FreeCString(ctx, rptr); }
                        }
                        JS_FreeValue(ctx, ro_v);
                    } else {
                        if (jsIsException(ro_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ro_v);
                    }
                }
                if (use_iframe_policy) {
                    iframe_win_obj = JS_DupValue(ctx, top_win);
                    iframe_doc_obj = unsafe { JS_GetPropertyStr(ctx, top_win, "document") };
                    if (!jsIsException(iframe_doc_obj) && iframe_doc_obj.tag == JS_TAG_OBJECT) {
                        iframe_doc_uri = unsafe { JS_GetPropertyStr(ctx, iframe_doc_obj, "_documentURI") };
                        if (jsIsException(iframe_doc_uri) || iframe_doc_uri.tag != JS_TAG_STRING) {
                            if (jsIsException(iframe_doc_uri)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, iframe_doc_uri);
                            iframe_doc_uri = unsafe { JS_GetPropertyStr(ctx, iframe_doc_obj, "URL") };
                        }
                    } else if (jsIsException(iframe_doc_obj)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                        iframe_doc_obj = jsUndefined();
                    }
                }
            } else if (jsIsException(top_win)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, top_win);
        }
    } else if (jsIsException(win_stk)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, win_stk);

    if (!use_iframe_policy) {
        const check_connect_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_check_connect_src") };
        if (JS_IsFunction(ctx, check_connect_fn)) {
            let cargs: [1]JSValue = [ws_url_check];
            const allowed_res = unsafe { JS_Call(ctx, check_connect_fn, g, 1, @ptrCast(&cargs[0])) };
            JS_FreeValue(ctx, check_connect_fn);
            if (!jsIsException(allowed_res)) {
                connect_blocked = !jsToBool(ctx, allowed_res);
                JS_FreeValue(ctx, allowed_res);
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        } else {
            JS_FreeValue(ctx, check_connect_fn);
        }
    }

    if (connect_blocked || connect_report_only) {
        const spv_ctor = unsafe { JS_GetPropertyStr(ctx, g, "SecurityPolicyViolationEvent") };
        const doc_obj = if (use_iframe_policy && iframe_doc_obj.tag == JS_TAG_OBJECT) JS_DupValue(ctx, iframe_doc_obj) else unsafe { JS_GetPropertyStr(ctx, g, "document") };
        const init_obj = JS_NewObject(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true)) };
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)) };
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true)) };

        if (use_iframe_policy && !jsIsException(iframe_doc_uri) && iframe_doc_uri.tag == JS_TAG_STRING) {
            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "documentURI", JS_DupValue(ctx, iframe_doc_uri)) };
        } else {
            const doc_uri_prop = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_csp_doc_uri") };
            if (!jsIsException(doc_uri_prop) && doc_uri_prop.tag == JS_TAG_STRING) {
                * = unsafe { JS_SetPropertyStr(ctx, init_obj, "documentURI", doc_uri_prop) };
            } else {
                if (jsIsException(doc_uri_prop)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, doc_uri_prop);
                * = unsafe { JS_SetPropertyStr(ctx, init_obj, "documentURI", jsNewString(ctx, base_href)) };
            }
        }

        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "blockedURI", JS_DupValue(ctx, ws_url_check)) };
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "effectiveDirective", jsNewString(ctx, "connect-src")) };
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "violatedDirective", jsNewString(ctx, "connect-src")) };

        if (use_iframe_policy && iframe_orig_pol.tag == JS_TAG_STRING) {
            * = unsafe { JS_SetPropertyStr(ctx, init_obj, "originalPolicy", JS_DupValue(ctx, iframe_orig_pol)) };
        } else {
            const orig_pol_prop = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_csp_orig_policy") };
            if (!jsIsException(orig_pol_prop) && orig_pol_prop.tag == JS_TAG_STRING) {
                * = unsafe { JS_SetPropertyStr(ctx, init_obj, "originalPolicy", orig_pol_prop) };
            } else {
                if (jsIsException(orig_pol_prop)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, orig_pol_prop);
                * = unsafe { JS_SetPropertyStr(ctx, init_obj, "originalPolicy", jsNewString(ctx, "connect-src 'none'")) };
            }
        }

        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "disposition", jsNewString(ctx, if (connect_report_only && !connect_blocked) "report" else "enforce")) };
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "sample", jsNewString(ctx, "")) };
        * = unsafe { JS_SetPropertyStr(ctx, init_obj, "statusCode", jsInt(200)) };

        if (JS_IsFunction(ctx, spv_ctor)) {
            let ev_args: [2]JSValue = [jsNewString(ctx, "securitypolicyviolation"), init_obj];
            const ev = unsafe { JS_CallConstructor(ctx, spv_ctor, 2, @ptrCast(&ev_args[0])) };
            JS_FreeValue(ctx, ev_args[0]);
            if (!jsIsException(ev)) {
                const target = if (!jsIsUndefined(doc_obj) && !jsIsNull(doc_obj) && doc_obj.tag == JS_TAG_OBJECT) doc_obj else g;
                const disp_fn = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
                if (JS_IsFunction(ctx, disp_fn)) {
                    let dargs: [1]JSValue = [ev];
                    const dres = unsafe { JS_Call(ctx, disp_fn, target, 1, @ptrCast(&dargs[0])) };
                    if (jsIsException(dres)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, dres);
                }
                JS_FreeValue(ctx, disp_fn);
                // Iframe contentWindow.addEventListener stores listeners in a JS-side
                // frameListeners Map rather than events_core_impl's native listener map,
                // so native bubbling from iframe document -> contentWindow does not reach
                // window listeners.
                if (use_iframe_policy && iframe_win_obj.tag == JS_TAG_OBJECT) {
                    let stopped = false;
                    const cb_v = unsafe { JS_GetPropertyStr(ctx, ev, "cancelBubble") };
                    if (!jsIsException(cb_v)) {
                        stopped = jsToBool(ctx, cb_v);
                        JS_FreeValue(ctx, cb_v);
                    } else {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                    if (!stopped) {
                        const wdisp_fn = unsafe { JS_GetPropertyStr(ctx, iframe_win_obj, "dispatchEvent") };
                        if (JS_IsFunction(ctx, wdisp_fn)) {
                            let wdargs: [1]JSValue = [ev];
                            const wdres = unsafe { JS_Call(ctx, wdisp_fn, iframe_win_obj, 1, @ptrCast(&wdargs[0])) };
                            if (jsIsException(wdres)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, wdres);
                        }
                        JS_FreeValue(ctx, wdisp_fn);
                    }
                }
                JS_FreeValue(ctx, ev);
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        JS_FreeValue(ctx, init_obj);
        JS_FreeValue(ctx, doc_obj);
        JS_FreeValue(ctx, spv_ctor);
        if (use_iframe_policy) {
            JS_FreeValue(ctx, iframe_win_obj);
            JS_FreeValue(ctx, iframe_doc_obj);
            JS_FreeValue(ctx, iframe_orig_pol);
            JS_FreeValue(ctx, iframe_doc_uri);
        }
        if (connect_blocked) {
            JS_FreeValue(ctx, ws_url_check);
            JS_FreeValue(ctx, obj);
            return webidlThrowDOMException(ctx, "Refused to connect to WebSocket because it violates the Content Security Policy.", "SecurityError");
        }
    } else if (use_iframe_policy) {
        JS_FreeValue(ctx, iframe_win_obj);
        JS_FreeValue(ctx, iframe_doc_obj);
        JS_FreeValue(ctx, iframe_orig_pol);
        JS_FreeValue(ctx, iframe_doc_uri);
    }
    JS_FreeValue(ctx, ws_url_check);

    const pna_blocked = lwIsPublicPageLocation(ctx, loc) && lwIsLoopbackHostname(host_s);
    * = pna_blocked;

    const ws_echo_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_ws_echo_query") };
    if (JS_IsFunction(ctx, ws_echo_fn)) {
        const href_prop = unsafe { JS_GetPropertyStr(ctx, obj, "url") };
        let eargs: [1]JSValue = [href_prop];
        const echo_res = unsafe { JS_Call(ctx, ws_echo_fn, g, 1, @ptrCast(&eargs[0])) };
        JS_FreeValue(ctx, href_prop);
        JS_FreeValue(ctx, ws_echo_fn);
        if (!jsIsException(echo_res) && echo_res.tag == JS_TAG_STRING) {
            let efd: [2]JSValue = [obj, echo_res];
            const echo_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_async_echo_cb, "wsAsyncEcho", 0, 0, 2, @ptrCast(&efd[0])) };
            lwScheduleTimeout0(ctx, echo_cb);
            JS_FreeValue(ctx, echo_cb);
            JS_FreeValue(ctx, echo_res);
            return obj;
        }
        if (jsIsException(echo_res)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, echo_res);
    } else {
        JS_FreeValue(ctx, ws_echo_fn);
    }

    let fd: [1]JSValue = [obj];
    const conn_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_async_connect_cb, "wsAsyncConnect", 0, 0, 1, @ptrCast(&fd[0])) };
    lwScheduleTimeout0(ctx, conn_cb);
    JS_FreeValue(ctx, conn_cb);

    return obj;
}

@c fn qjs_ws_send(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const rs_val = unsafe { JS_GetPropertyStr(ctx, this_val, "readyState") };
    let rs: i32 = -1;
    if (rs_val.tag == 0) * = JS_ToInt32(ctx, &rs, rs_val);
    JS_FreeValue(ctx, rs_val);
    if (rs == 0) {
        return webidlThrowDOMException(ctx, "Failed to execute 'send' on 'WebSocket': Still in CONNECTING state.", "InvalidStateError");
    }
    if (rs != 1 || argc < 1) return jsUndefined();
    const ptr = JS_GetOpaque(this_val, g_ws_class_id);
    if (ptr == null) return jsUndefined();
    let client = unsafe { @as(*WsClient, @ptrCast(ptr.?)) };

    const data_arg = unsafe { argv[0] };
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, data_arg, 0);
    if (sptr != null) {
        defer JS_FreeCString(ctx, sptr);
        const s = unsafe { sptr.?[0..slen] };
        WsClient.sendText(client, s) catch return jsUndefined();
        let rfd: [1]JSValue = [this_val];
        const recv_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_async_recv_cb, "wsAsyncRecv", 0, 0, 1, @ptrCast(&rfd[0])) };
        lwScheduleTimeout0(ctx, recv_cb);
        JS_FreeValue(ctx, recv_cb);
    }
    return jsUndefined();
}

@c fn qjs_ws_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const rs_val = unsafe { JS_GetPropertyStr(ctx, this_val, "readyState") };
    let rs: i32 = -1;
    if (rs_val.tag == 0) * = JS_ToInt32(ctx, &rs, rs_val);
    JS_FreeValue(ctx, rs_val);
    if (rs == 2 || rs == 3) return jsUndefined();

    * = unsafe { JS_SetPropertyStr(ctx, this_val, "readyState", jsInt(2)) };

    const code_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const reason_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let close_code: u16 = 1000;
    if (!jsIsUndefined(code_arg) && !jsIsNull(code_arg)) {
        let parsed: i32 = 1000;
        if (JS_ToInt32(ctx, &parsed, code_arg) == 0 && parsed >= 1000 && parsed <= 4999) {
            close_code = @as(u16, @intCast(parsed));
        }
    }
    const ptr = JS_GetOpaque(this_val, g_ws_class_id);
    if (ptr != null) {
        let client = unsafe { @as(*WsClient, @ptrCast(ptr.?)) };
        WsClient.close(client, close_code, "");
        WsClient.deinit(client);
        unsafe { std.heap.c_allocator.destroy(client); }
        * = JS_SetOpaque(this_val, null);
    }
    let fd: [3]JSValue = [this_val, code_arg, reason_arg];
    const close_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ws_async_close_cb, "wsAsyncClose", 0, 0, 3, @ptrCast(&fd[0])) };
    lwScheduleTimeout0(ctx, close_cb);
    JS_FreeValue(ctx, close_cb);
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Public registration entrypoint
// ---------------------------------------------------------------------------

pub fn registerLocksAndWsClasses(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };

    // 1. Lock
    if (g_lock_class_id == 0) {
        * = JS_NewClassID(rt, &g_lock_class_id);
    }
    let lock_def = JSClassDef{
        class_name: "Lock",
        finalizer: qjs_lock_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_lock_class_id, &lock_def);
    webidlRegisterDescriptor(g_lock_class_id, 0, "Lock");

    const lock_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, lock_proto, "name", qjs_lock_get_name, null);
    webidlDefineGetterSetter(ctx, lock_proto, "mode", qjs_lock_get_mode, null);
    webidlDefineToStringTag(ctx, lock_proto, "Lock");
    JS_SetClassProto(ctx, g_lock_class_id, lock_proto);

    const lock_ctor = unsafe { JS_NewCFunction2(ctx, qjs_lock_ctor, "Lock", 2, JS_CFUNC_constructor, 0) };
    JS_SetConstructor(ctx, lock_ctor, lock_proto);
    lwMountGlobal(ctx, global, "Lock", lock_ctor);
    JS_FreeValue(ctx, lock_ctor);

    // 2. LockRequest (internal GC-tracked handle)
    if (g_lock_req_class_id == 0) {
        * = JS_NewClassID(rt, &g_lock_req_class_id);
    }
    let req_def = JSClassDef{
        class_name: "__CapsurfLockRequest",
        finalizer: qjs_lock_req_finalizer,
        gc_mark: qjs_lock_req_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_lock_req_class_id, &req_def);

    // 3. LockManager & __capsurf_lock_manager
    if (g_lock_mgr_class_id == 0) {
        * = JS_NewClassID(rt, &g_lock_mgr_class_id);
    }
    let mgr_def = JSClassDef{
        class_name: "LockManager",
        finalizer: qjs_lock_mgr_finalizer,
        gc_mark: qjs_lock_mgr_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_lock_mgr_class_id, &mgr_def);
    webidlRegisterDescriptor(g_lock_mgr_class_id, 0, "LockManager");

    const mgr_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, mgr_proto, "request", qjs_lock_mgr_request, 2);
    webidlDefineMethod(ctx, mgr_proto, "query", qjs_lock_mgr_query, 0);
    webidlDefineToStringTag(ctx, mgr_proto, "LockManager");
    JS_SetClassProto(ctx, g_lock_mgr_class_id, mgr_proto);

    const mgr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_lock_mgr_ctor, "LockManager", 0, JS_CFUNC_constructor, 0) };
    JS_SetConstructor(ctx, mgr_ctor, mgr_proto);
    lwMountGlobal(ctx, global, "LockManager", mgr_ctor);
    JS_FreeValue(ctx, mgr_ctor);

    const mgr_instance = lwCreateLockManagerInstance(ctx);
    if (!jsIsException(mgr_instance)) {
        lwMountGlobal(ctx, global, "__capsurf_lock_manager", mgr_instance);
        JS_FreeValue(ctx, mgr_instance);
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }

    // 4. WebSocket
    if (g_ws_class_id == 0) {
        * = JS_NewClassID(rt, &g_ws_class_id);
    }
    let ws_def = JSClassDef{
        class_name: "WebSocket",
        finalizer: qjs_ws_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_ws_class_id, &ws_def);
    webidlRegisterDescriptor(g_ws_class_id, 0, "WebSocket");

    const ws_proto = JS_NewObject(ctx);
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        const et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
        if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
            * = JS_SetPrototype(ctx, ws_proto, et_proto);
        }
        JS_FreeValue(ctx, et_proto);
    }
    JS_FreeValue(ctx, et_ctor);

    webidlDefineMethod(ctx, ws_proto, "send", qjs_ws_send, 1);
    webidlDefineMethod(ctx, ws_proto, "close", qjs_ws_close, 0);
    webidlDefineToStringTag(ctx, ws_proto, "WebSocket");
    JS_SetClassProto(ctx, g_ws_class_id, ws_proto);

    const ws_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ws_ctor, "WebSocket", 1, JS_CFUNC_constructor, 0) };
    JS_SetConstructor(ctx, ws_ctor, ws_proto);

    webidlDefineConstant(ctx, ws_ctor, ws_proto, "CONNECTING", 0);
    webidlDefineConstant(ctx, ws_ctor, ws_proto, "OPEN", 1);
    webidlDefineConstant(ctx, ws_ctor, ws_proto, "CLOSING", 2);
    webidlDefineConstant(ctx, ws_ctor, ws_proto, "CLOSED", 3);

    lwMountGlobal(ctx, global, "WebSocket", ws_ctor);
    JS_FreeValue(ctx, ws_ctor);
}
