// src/js/impl/abort_impl.cp
// Native CP implementation for AbortSignal & AbortController (WHATWG DOM)

import { ManagedVec } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetProperty,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    JS_GetException,
    JS_Throw,
    JS_PROP_C_W_E,
    JS_ToFloat64,
    jsFloat,
    jsBool,
    jsToBool,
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
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

pub let g_abortsignal_class_id: u32 = 0;
pub let g_abortcontroller_class_id: u32 = 0;

struct AbortSignalData {
    aborted: bool,
    reason: JSValue,
    onabort: JSValue,
    dependents: ManagedVec<JSValue>,
    source_signals: ManagedVec<JSValue>,
}

struct AbortControllerData {
    signal: JSValue,
}

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

fn createDOMExceptionValue(ctx: *JSContext, msg: []const u8, name: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, ctor);
    if (jsIsUndefined(ctor) || jsIsException(ctor)) {
        return jsUndefined();
    }

    const msg_val = newJsStr(ctx, msg);
    const name_val = newJsStr(ctx, name);
    let args: [2]JSValue = [msg_val, name_val];
    const err_obj = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args)) };
    JS_FreeValue(ctx, msg_val);
    JS_FreeValue(ctx, name_val);
    if (jsIsException(err_obj)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return err_obj;
}

fn createEventValue(ctx: *JSContext, evt_type: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ctor);
    if (jsIsUndefined(ctor) || jsIsException(ctor)) {
        return jsUndefined();
    }

    const type_val = newJsStr(ctx, evt_type);
    let args: [1]JSValue = [type_val];
    const evt = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args)) };
    JS_FreeValue(ctx, type_val);
    if (jsIsException(evt)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return evt;
}

fn dispatchEventOnTarget(ctx: *JSContext, target: JSValue, evt: JSValue) {
    * = unsafe { JS_SetPropertyStr(ctx, evt, "target", JS_DupValue(ctx, target)) };
    * = unsafe { JS_SetPropertyStr(ctx, evt, "currentTarget", JS_DupValue(ctx, target)) };

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const dte = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_dispatchTrustedEvent") };
    defer JS_FreeValue(ctx, dte);
    if (JS_IsFunction(ctx, dte)) {
        let args: [2]JSValue = [target, evt];
        const res = unsafe { JS_Call(ctx, dte, global, 2, @ptrCast(&args)) };
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
        return;
    }
    const disp = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (JS_IsFunction(ctx, disp)) {
        let args: [1]JSValue = [evt];
        const res = unsafe { JS_Call(ctx, disp, target, 1, @ptrCast(&args)) };
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
    }
}

fn createAbortSignalObj(ctx: *JSContext): JSValue {
    const obj = JS_NewObjectClass(ctx, g_abortsignal_class_id);
    if (jsIsException(obj)) return obj;

    const alloc = std.heap.c_allocator;
    // QuickJS opaque state owned by JS object and freed by qjs_abortsignal_finalizer.
    let data = unsafe { alloc.create(AbortSignalData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = AbortSignalData{
        aborted: false,
        reason: jsUndefined(),
        onabort: jsNull(),
        dependents: ManagedVec<JSValue>.init(alloc),
        source_signals: ManagedVec<JSValue>.init(alloc),
    };
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

fn containsOpaquePtr(list: *const ManagedVec<JSValue>, target_ptr: *!?): bool {
    if (target_ptr == null) return false;
    for (item of list.items) {
        if (JS_GetOpaque(item, g_abortsignal_class_id) == target_ptr) {
            return true;
        }
    }
    return false;
}

fn collectAbortSignals(ctx: *JSContext, sig: JSValue, to_abort: *ManagedVec<JSValue>) {
    const ptr = JS_GetOpaque(sig, g_abortsignal_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*AbortSignalData, @ptrCast(ptr.?)) };
    if (data.aborted) return;
    if (containsOpaquePtr(to_abort, ptr)) return;

    to_abort.push(JS_DupValue(ctx, sig)) catch return;

    for (dep of data.dependents.items) {
        collectAbortSignals(ctx, dep, to_abort);
    }
}

fn abortSignalInternal(ctx: *JSContext, sig_val: JSValue, reason_arg: JSValue) {
    const ptr = JS_GetOpaque(sig_val, g_abortsignal_class_id);
    if (ptr == null) return;
    const root_data = unsafe { @as(*AbortSignalData, @ptrCast(ptr.?)) };
    if (root_data.aborted) return;

    const resolved_reason = if (!jsIsUndefined(reason_arg))
        JS_DupValue(ctx, reason_arg)
    else
        createDOMExceptionValue(ctx, "signal is aborted without reason", "AbortError");
    defer JS_FreeValue(ctx, resolved_reason);

    let to_abort = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer {
        for (item of to_abort.items) {
            JS_FreeValue(ctx, item);
        }
        to_abort.deinit();
    }

    collectAbortSignals(ctx, sig_val, &to_abort);

    for (item of to_abort.items) {
        if (p := JS_GetOpaque(item, g_abortsignal_class_id)) {
            const d = unsafe { @as(*AbortSignalData, @ptrCast(p)) };
            d.aborted = true;
            JS_FreeValue(ctx, d.reason);
            d.reason = JS_DupValue(ctx, resolved_reason);
            for (dep of d.dependents.items) {
                JS_FreeValue(ctx, dep);
            }
            d.dependents.clearRetainingCapacity();
        }
    }

    for (item of to_abort.items) {
        const evt = createEventValue(ctx, "abort");
        if (!jsIsUndefined(evt)) {
            dispatchEventOnTarget(ctx, item, evt);
            JS_FreeValue(ctx, evt);
        }
    }
}

// ---------------------------------------------------------------------------
// AbortSignal Finalizer & GC Mark
// ---------------------------------------------------------------------------

@c fn qjs_abortsignal_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_abortsignal_class_id)) {
        const data = unsafe { @as(*AbortSignalData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.reason);
        JS_FreeValueRT(rt, data.onabort);
        for (dep of data.dependents.items) {
            JS_FreeValueRT(rt, dep);
        }
        data.dependents.deinit();
        for (src of data.source_signals.items) {
            JS_FreeValueRT(rt, src);
        }
        data.source_signals.deinit();
        // QuickJS opaque state freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_abortsignal_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_abortsignal_class_id)) {
        const data = unsafe { @as(*AbortSignalData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.reason, mark_func);
        JS_MarkValue(rt, data.onabort, mark_func);
        for (dep of data.dependents.items) {
            JS_MarkValue(rt, dep, mark_func);
        }
        for (src of data.source_signals.items) {
            JS_MarkValue(rt, src, mark_func);
        }
    }
}

// ---------------------------------------------------------------------------
// AbortSignal Constructor, Properties & Methods
// ---------------------------------------------------------------------------

@c fn qjs_abortsignal_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_abortsignal_get_aborted(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_abortsignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*AbortSignalData, @ptrCast(ptr.?)) };
    return jsBool(data.aborted);
}

@c fn qjs_abortsignal_get_reason(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_abortsignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*AbortSignalData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.reason);
}

@c fn qjs_abortsignal_get_onabort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_abortsignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*AbortSignalData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.onabort);
}

@c fn qjs_abortsignal_set_onabort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_abortsignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*AbortSignalData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, data.onabort);
    if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) {
        data.onabort = JS_DupValue(ctx, unsafe { argv[0] });
    } else {
        data.onabort = jsNull();
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const set_slot = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_setEventHandlerSlot") };
    defer JS_FreeValue(ctx, set_slot);
    if (JS_IsFunction(ctx, set_slot)) {
        const evt_str = newJsStr(ctx, "abort");
        let args: [3]JSValue = [this_val, evt_str, data.onabort];
        const r = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&args)) };
        JS_FreeValue(ctx, evt_str);
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_abortsignal_throw_if_aborted(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_abortsignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*AbortSignalData, @ptrCast(ptr.?)) };
    if (data.aborted) {
        return JS_Throw(ctx, JS_DupValue(ctx, data.reason));
    }
    return jsUndefined();
}

@c fn qjs_abortsignal_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const sig = createAbortSignalObj(ctx);
    if (jsIsException(sig)) return sig;
    const ptr = JS_GetOpaque(sig, g_abortsignal_class_id);
    if (ptr == null) {
        JS_FreeValue(ctx, sig);
        return jsException();
    }
    const data = unsafe { @as(*AbortSignalData, @ptrCast(ptr.?)) };
    data.aborted = true;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        data.reason = JS_DupValue(ctx, unsafe { argv[0] });
    } else {
        data.reason = createDOMExceptionValue(ctx, "signal is aborted without reason", "AbortError");
    }
    return sig;
}

@c fn qjs_abortsignal_timeout_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const sig = unsafe { func_data[0] };
    const reason = createDOMExceptionValue(ctx, "signal timed out", "TimeoutError");
    abortSignalInternal(ctx, sig, reason);
    JS_FreeValue(ctx, reason);
    return jsUndefined();
}

@c fn qjs_abortsignal_timeout(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'timeout' on 'AbortSignal': 1 argument required, but only 0 present.");
    }
    let raw: f64 = 0.0;
    if (JS_ToFloat64(ctx, &raw, unsafe { argv[0] }) < 0) {
        return jsException();
    }
    if (!std.math.isFinite(raw)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'timeout' on 'AbortSignal': Value is outside the 'unsigned long long' value range.");
    }
    const ms = @trunc(raw);
    if (ms < 0.0 || ms > 9007199254740991.0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'timeout' on 'AbortSignal': Value is outside the 'unsigned long long' value range.");
    }

    const sig = createAbortSignalObj(ctx);
    if (jsIsException(sig)) return sig;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const set_timeout = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
    defer JS_FreeValue(ctx, set_timeout);

    if (JS_IsFunction(ctx, set_timeout)) {
        let fdata: [1]JSValue = [sig];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_abortsignal_timeout_cb, "timeoutCb", 0, 0, 1, @ptrCast(&fdata)) };
        let args: [2]JSValue = [cb, jsFloat(ms)];
        const timer_res = unsafe { JS_Call(ctx, set_timeout, global, 2, @ptrCast(&args)) };
        JS_FreeValue(ctx, cb);
        if (jsIsException(timer_res)) {
            JS_FreeValue(ctx, sig);
            return jsException();
        }
        JS_FreeValue(ctx, timer_res);
    }
    return sig;
}

@c fn qjs_abortsignal_any(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || jsIsNull(unsafe { argv[0] }) || jsIsUndefined(unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'any' on 'AbortSignal': The provided value cannot be converted to a sequence.");
    }
    const signals_arg = unsafe { argv[0] };

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, sym_iter);
    if (jsIsUndefined(sym_iter) || jsIsException(sym_iter)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'any' on 'AbortSignal': The provided value cannot be converted to a sequence.");
    }
    const iter_atom = JS_ValueToAtom(ctx, sym_iter);
    defer JS_FreeAtom(ctx, iter_atom);

    const iter_fn = JS_GetProperty(ctx, signals_arg, iter_atom);
    defer JS_FreeValue(ctx, iter_fn);
    if (jsIsException(iter_fn)) return jsException();
    if (!JS_IsFunction(ctx, iter_fn)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'any' on 'AbortSignal': The provided value cannot be converted to a sequence.");
    }

    let dummy_iter: [1]JSValue = [jsUndefined()];
    const iterator = unsafe { JS_Call(ctx, iter_fn, signals_arg, 0, @ptrCast(&dummy_iter[0])) };
    defer JS_FreeValue(ctx, iterator);
    if (jsIsException(iterator)) return jsException();

    const next_fn = unsafe { JS_GetPropertyStr(ctx, iterator, "next") };
    defer JS_FreeValue(ctx, next_fn);
    if (jsIsException(next_fn)) return jsException();
    if (!JS_IsFunction(ctx, next_fn)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'any' on 'AbortSignal': The provided value cannot be converted to a sequence.");
    }

    let list = ManagedVec<JSValue>.init(std.heap.c_allocator);
    defer {
        for (item of list.items) {
            JS_FreeValue(ctx, item);
        }
        list.deinit();
    }

    while (true) {
        let dummy_next: [1]JSValue = [jsUndefined()];
        const step = unsafe { JS_Call(ctx, next_fn, iterator, 0, @ptrCast(&dummy_next[0])) };
        if (jsIsException(step)) return jsException();
        const done_val = unsafe { JS_GetPropertyStr(ctx, step, "done") };
        if (jsIsException(done_val)) {
            JS_FreeValue(ctx, step);
            return jsException();
        }
        const is_done = jsToBool(ctx, done_val);
        JS_FreeValue(ctx, done_val);
        if (is_done) {
            JS_FreeValue(ctx, step);
            break;
        }
        const val = unsafe { JS_GetPropertyStr(ctx, step, "value") };
        JS_FreeValue(ctx, step);
        if (jsIsException(val)) return jsException();

        if (JS_GetOpaque(val, g_abortsignal_class_id) == null) {
            JS_FreeValue(ctx, val);
            return webidlThrowTypeError(ctx, "Failed to execute 'any' on 'AbortSignal': Failed to convert value to 'AbortSignal'.");
        }
        list.push(val) catch {
            JS_FreeValue(ctx, val);
            return jsException();
        };
    }

    const composite = createAbortSignalObj(ctx);
    if (jsIsException(composite)) return composite;
    const comp_ptr = JS_GetOpaque(composite, g_abortsignal_class_id);
    if (comp_ptr == null) {
        JS_FreeValue(ctx, composite);
        return jsException();
    }
    const comp_data = unsafe { @as(*AbortSignalData, @ptrCast(comp_ptr.?)) };

    for (item of list.items) {
        if (p := JS_GetOpaque(item, g_abortsignal_class_id)) {
            const d = unsafe { @as(*AbortSignalData, @ptrCast(p)) };
            if (d.aborted) {
                comp_data.aborted = true;
                comp_data.reason = JS_DupValue(ctx, d.reason);
                return composite;
            }
        }
    }

    for (item of list.items) {
        if (p := JS_GetOpaque(item, g_abortsignal_class_id)) {
            const d = unsafe { @as(*AbortSignalData, @ptrCast(p)) };
            if (d.source_signals.items.len > 0) {
                for (src of d.source_signals.items) {
                    if (sp := JS_GetOpaque(src, g_abortsignal_class_id)) {
                        const sd = unsafe { @as(*AbortSignalData, @ptrCast(sp)) };
                        if (!sd.aborted && !containsOpaquePtr(&comp_data.source_signals, sp)) {
                            comp_data.source_signals.push(JS_DupValue(ctx, src)) catch {};
                        }
                    }
                }
            } else {
                if (!containsOpaquePtr(&comp_data.source_signals, p)) {
                    comp_data.source_signals.push(JS_DupValue(ctx, item)) catch {};
                }
            }
        }
    }

    for (src of comp_data.source_signals.items) {
        if (sp := JS_GetOpaque(src, g_abortsignal_class_id)) {
            const sd = unsafe { @as(*AbortSignalData, @ptrCast(sp)) };
            if (!containsOpaquePtr(&sd.dependents, comp_ptr)) {
                sd.dependents.push(JS_DupValue(ctx, composite)) catch {};
            }
        }
    }

    return composite;
}

// ---------------------------------------------------------------------------
// AbortController Finalizer, GC Mark, Constructor, Properties & Methods
// ---------------------------------------------------------------------------

@c fn qjs_abortcontroller_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_abortcontroller_class_id)) {
        const data = unsafe { @as(*AbortControllerData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.signal);
        // QuickJS opaque state freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_abortcontroller_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_abortcontroller_class_id)) {
        const data = unsafe { @as(*AbortControllerData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.signal, mark_func);
    }
}

@c fn qjs_abortcontroller_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'AbortController': Please use the 'new' operator.");
    }
    const obj = JS_NewObjectClass(ctx, g_abortcontroller_class_id);
    if (jsIsException(obj)) return obj;

    const sig = createAbortSignalObj(ctx);
    if (jsIsException(sig)) {
        JS_FreeValue(ctx, obj);
        return sig;
    }

    // QuickJS opaque state owned by JS object and freed by qjs_abortcontroller_finalizer.
    let data = unsafe { std.heap.c_allocator.create(AbortControllerData) } catch {
        JS_FreeValue(ctx, sig);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = AbortControllerData{
        signal: sig,
    };
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_abortcontroller_get_signal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_abortcontroller_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*AbortControllerData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.signal);
}

@c fn qjs_abortcontroller_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_abortcontroller_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*AbortControllerData, @ptrCast(ptr.?)) };
    const reason_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    abortSignalInternal(ctx, data.signal, reason_arg);
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerAbortClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // Resolve EventTarget.prototype
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    let et_proto = jsUndefined();
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    }
    defer JS_FreeValue(ctx, et_proto);

    // 1. AbortSignal (inherits EventTarget.prototype)
    if (g_abortsignal_class_id == 0) * = JS_NewClassID(rt, &g_abortsignal_class_id);
    let as_def = JSClassDef{
        class_name: "AbortSignal",
        finalizer: qjs_abortsignal_finalizer,
        gc_mark: qjs_abortsignal_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_abortsignal_class_id, &as_def);
    webidlRegisterDescriptor(g_abortsignal_class_id, 0, "AbortSignal");
    const as_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, as_proto, et_proto);
    }
    webidlDefineGetterSetter(ctx, as_proto, "aborted", qjs_abortsignal_get_aborted, null);
    webidlDefineGetterSetter(ctx, as_proto, "reason", qjs_abortsignal_get_reason, null);
    webidlDefineGetterSetter(ctx, as_proto, "onabort", qjs_abortsignal_get_onabort, qjs_abortsignal_set_onabort);
    webidlDefineMethod(ctx, as_proto, "throwIfAborted", qjs_abortsignal_throw_if_aborted, 0);
    webidlDefineToStringTag(ctx, as_proto, "AbortSignal");
    JS_SetClassProto(ctx, g_abortsignal_class_id, JS_DupValue(ctx, as_proto));

    const as_ctor = unsafe { JS_NewCFunction2(ctx, qjs_abortsignal_ctor, "AbortSignal", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, as_ctor, as_proto);
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor) && (et_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, et_ctor))) {
        * = JS_SetPrototype(ctx, as_ctor, et_ctor);
    }
    webidlDefineMethod(ctx, as_ctor, "abort", qjs_abortsignal_abort, 0);
    webidlDefineMethod(ctx, as_ctor, "timeout", qjs_abortsignal_timeout, 1);
    webidlDefineMethod(ctx, as_ctor, "any", qjs_abortsignal_any, 1);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "AbortSignal", as_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, as_proto);

    // 2. AbortController
    if (g_abortcontroller_class_id == 0) * = JS_NewClassID(rt, &g_abortcontroller_class_id);
    let ac_def = JSClassDef{
        class_name: "AbortController",
        finalizer: qjs_abortcontroller_finalizer,
        gc_mark: qjs_abortcontroller_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_abortcontroller_class_id, &ac_def);
    webidlRegisterDescriptor(g_abortcontroller_class_id, 0, "AbortController");
    const ac_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ac_proto, "signal", qjs_abortcontroller_get_signal, null);
    webidlDefineMethod(ctx, ac_proto, "abort", qjs_abortcontroller_abort, 0);
    webidlDefineToStringTag(ctx, ac_proto, "AbortController");
    JS_SetClassProto(ctx, g_abortcontroller_class_id, JS_DupValue(ctx, ac_proto));

    const ac_ctor = unsafe { JS_NewCFunction2(ctx, qjs_abortcontroller_ctor, "AbortController", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ac_ctor, ac_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "AbortController", ac_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ac_proto);
}
