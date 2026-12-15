// src/js/impl/editing_modelcontext_impl.cp
// Native CP implementation for ModelContext (WebMCP) and W3C Editing Commands
// (execCommand, queryCommandSupported, queryCommandState, queryCommandValue,
//  queryCommandEnabled, queryCommandIndeterm)

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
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
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_SetPropertyUint32,
    JS_GetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_NewAtom,
    JS_FreeAtom,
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
    JS_GetRuntime,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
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
    webidlRegisterDescriptor,
    webidlThrowTypeError,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

@c {
    fn JS_NewAtomLen(ctx: *JSContext, str: [*c]const u8, len: usize): u32;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
}

pub let g_modelcontext_class_id: u32 = 0;

struct ToolEntry {
    name: []u8;
    tool_val: JSValue;
}

struct ModelContextData {
    tools: std.ArrayListUnmanaged(ToolEntry);
}

// ============================================================================
// Common Helpers
// ============================================================================

fn jsIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn jsStrictEq(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn valueToSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return alloc.dupe(u8, s) catch null;
}

fn valueToLowerSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    let out = alloc.alloc(u8, s.len) catch return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = std.ascii.toLower(s[i]);
    }
    return out;
}

fn getPropCStr(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    if (!jsIsObj(obj)) return jsUndefined();
    return unsafe { JS_GetPropertyStr(ctx, obj, name) };
}

fn getPropSliceString(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, alloc: std.mem.Allocator): ([]u8)? {
    const v = getPropCStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v) || jsIsException(v)) return null;
    return valueToSlice(ctx, v, alloc);
}

fn getPropInt(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, default_val: i32): i32 {
    const v = getPropCStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v) || jsIsException(v)) return default_val;
    let out: i32 = default_val;
    if (JS_ToInt32(ctx, &out, v) < 0) return default_val;
    return out;
}

fn makePromiseResolved(ctx: *JSContext, val: JSValue): JSValue {
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&funcs[0])) };
    if (jsIsException(promise)) return promise;
    let arg_arr: [1]JSValue = [val];
    const r = unsafe { JS_Call(ctx, funcs[0], jsUndefined(), 1, @ptrCast(&arg_arr[0])) };
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

fn makePromiseRejected(ctx: *JSContext, reason: JSValue): JSValue {
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&funcs[0])) };
    if (jsIsException(promise)) return promise;
    let arg_arr: [1]JSValue = [reason];
    const r = unsafe { JS_Call(ctx, funcs[1], jsUndefined(), 1, @ptrCast(&arg_arr[0])) };
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

fn newTypeErrorObj(ctx: *JSContext, msg: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = getPropCStr(ctx, g, "TypeError");
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        const s = jsNewString(ctx, msg);
        defer JS_FreeValue(ctx, s);
        let args: [1]JSValue = [s];
        const obj = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
        if (!jsIsException(obj)) return obj;
        * = JS_GetException(ctx);
    }
    return jsUndefined();
}

fn newErrorObj(ctx: *JSContext, msg: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = getPropCStr(ctx, g, "Error");
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        const s = jsNewString(ctx, msg);
        defer JS_FreeValue(ctx, s);
        let args: [1]JSValue = [s];
        const obj = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
        if (!jsIsException(obj)) return obj;
        * = JS_GetException(ctx);
    }
    return jsUndefined();
}

fn newAbortErrorObj(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dom_exc = getPropCStr(ctx, g, "DOMException");
    defer JS_FreeValue(ctx, dom_exc);
    if (JS_IsFunction(ctx, dom_exc)) {
        const msg = jsNewString(ctx, "This operation was aborted");
        const name = jsNewString(ctx, "AbortError");
        defer JS_FreeValue(ctx, msg);
        defer JS_FreeValue(ctx, name);
        let args: [2]JSValue = [msg, name];
        const obj = unsafe { JS_CallConstructor(ctx, dom_exc, 2, @ptrCast(&args[0])) };
        if (!jsIsException(obj)) return obj;
        * = JS_GetException(ctx);
    }
    const err_obj = newErrorObj(ctx, "Aborted");
    if (jsIsObj(err_obj)) {
        unsafe { * = JS_SetPropertyStr(ctx, err_obj, "name", jsNewString(ctx, "AbortError")); }
    }
    return err_obj;
}

fn dispatchToolChangeEvent(ctx: *JSContext, target: JSValue) {
    if (!jsIsObj(target)) return;
    const disp_fn = getPropCStr(ctx, target, "dispatchEvent");
    defer JS_FreeValue(ctx, disp_fn);
    if (!JS_IsFunction(ctx, disp_fn)) return;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = getPropCStr(ctx, g, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;

    const ev_name = jsNewString(ctx, "toolchange");
    defer JS_FreeValue(ctx, ev_name);
    let ev_args: [1]JSValue = [ev_name];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&ev_args[0])) };
    if (jsIsException(ev)) {
        * = JS_GetException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, ev);

    let call_args: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, disp_fn, target, 1, @ptrCast(&call_args[0])) };
    if (jsIsException(r)) {
        * = JS_GetException(ctx);
        return;
    }
    JS_FreeValue(ctx, r);
}

fn deleteGlobalToolProp(ctx: *JSContext, name: []const u8) {
    if (name.len == 0) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const atom = unsafe { JS_NewAtomLen(ctx, name.ptr, name.len) };
    defer JS_FreeAtom(ctx, atom);

    const win = getPropCStr(ctx, g, "window");
    defer JS_FreeValue(ctx, win);
    if (jsIsObj(win)) {
        const cur = JS_GetProperty(ctx, win, atom);
        const truthy = jsToBool(ctx, cur);
        JS_FreeValue(ctx, cur);
        if (truthy) {
            * = JS_DeleteProperty(ctx, win, atom, 0);
        }
    }

    const gt = getPropCStr(ctx, g, "globalThis");
    defer JS_FreeValue(ctx, gt);
    if (jsIsObj(gt)) {
        const cur = JS_GetProperty(ctx, gt, atom);
        const truthy = jsToBool(ctx, cur);
        JS_FreeValue(ctx, cur);
        if (truthy) {
            * = JS_DeleteProperty(ctx, gt, atom, 0);
        }
    }
}

// ============================================================================
// Part 1: ModelContext (WebMCP Registration Stub)
// ============================================================================

fn mcFindIndex(data: *const ModelContextData, name: []const u8): usize? {
    let i: usize = 0;
    while (i < data.tools.items.len) : (i += 1) {
        if (std.mem.eql(u8, data.tools.items[i].name, name)) return i;
    }
    return null;
}

fn mcSetTool(ctx: *JSContext, data: *ModelContextData, name: []const u8, tool_val: JSValue) {
    const alloc = std.heap.c_allocator;
    if (idx := mcFindIndex(data, name)) {
        JS_FreeValue(ctx, data.tools.items[idx].tool_val);
        data.tools.items[idx].tool_val = JS_DupValue(ctx, tool_val);
        return;
    }
    const name_copy = alloc.dupe(u8, name) catch return;
    data.tools.append(alloc, ToolEntry{
        name: name_copy,
        tool_val: JS_DupValue(ctx, tool_val),
    }) catch {
        alloc.free(name_copy);
    };
}

fn mcDeleteTool(ctx: *JSContext, data: *ModelContextData, name: []const u8) {
    const alloc = std.heap.c_allocator;
    if (idx := mcFindIndex(data, name)) {
        const removed = data.tools.orderedRemove(idx);
        alloc.free(removed.name);
        JS_FreeValue(ctx, removed.tool_val);
    }
}

fn getOrInitModelContextData(ctx: *JSContext, obj: JSValue): (*ModelContextData)? {
    if (!jsIsObj(obj)) return null;
    if (ptr := JS_GetOpaque(obj, g_modelcontext_class_id)) {
        return unsafe { @as(*ModelContextData, @ptrCast(ptr)) };
    }
    const alloc = std.heap.c_allocator;
    let data = alloc.create(ModelContextData) catch return null;
    data.tools = std.ArrayListUnmanaged(ToolEntry).empty;
    * = JS_SetOpaque(obj, data);
    return data;
}

@c fn qjs_modelcontext_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_modelcontext_class_id)) {
        let data = unsafe { @as(*ModelContextData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < data.tools.items.len) : (i += 1) {
            alloc.free(data.tools.items[i].name);
            JS_FreeValueRT(rt, data.tools.items[i].tool_val);
        }
        data.tools.deinit(alloc);
        alloc.destroy(data);
    }
}

@c fn qjs_modelcontext_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_modelcontext_class_id)) {
        let data = unsafe { @as(*ModelContextData, @ptrCast(ptr)) };
        let i: usize = 0;
        while (i < data.tools.items.len) : (i += 1) {
            JS_MarkValue(rt, data.tools.items[i].tool_val, mark_func);
        }
    }
}

@c fn qjs_modelcontext_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let obj = jsUndefined();
    if (!jsIsUndefined(new_target)) {
        const proto = getPropCStr(ctx, new_target, "prototype");
        defer JS_FreeValue(ctx, proto);
        obj = JS_NewObjectClass(ctx, g_modelcontext_class_id);
        if (jsIsException(obj)) return obj;
        if (jsIsObj(proto)) {
            * = JS_SetPrototype(ctx, obj, proto);
        }
    } else {
        obj = JS_NewObjectClass(ctx, g_modelcontext_class_id);
        if (jsIsException(obj)) return obj;
    }

    const alloc = std.heap.c_allocator;
    let data = alloc.create(ModelContextData) catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.tools = std.ArrayListUnmanaged(ToolEntry).empty;
    * = JS_SetOpaque(obj, data);
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "_isEventTarget", jsBool(true), JS_PROP_CONFIGURABLE); }
    return obj;
}

// Closure data[0]=tool, data[1]=signal
@c fn qjs_mc_global_tool_wrapper(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const tool = unsafe { func_data[0] };
    const signal = unsafe { func_data[1] };
    const exec_fn = getPropCStr(ctx, tool, "execute");
    defer JS_FreeValue(ctx, exec_fn);
    if (!JS_IsFunction(ctx, exec_fn)) return jsUndefined();

    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const opts = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, opts);
    unsafe { * = JS_SetPropertyStr(ctx, opts, "signal", JS_DupValue(ctx, signal)); }

    let call_args: [2]JSValue = [arg0, opts];
    return unsafe { JS_Call(ctx, exec_fn, tool, 2, @ptrCast(&call_args[0])) };
}

// Closure data[0]=mc_self, data[1]=name_str, data[2]=signal, data[3]=reject_fn, data[4]=state_obj
@c fn qjs_mc_register_on_abort(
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

    const mc_self = unsafe { func_data[0] };
    const name_val = unsafe { func_data[1] };
    const signal = unsafe { func_data[2] };
    const reject_fn = unsafe { func_data[3] };
    const state_obj = unsafe { func_data[4] };

    const settled_val = getPropCStr(ctx, state_obj, "settled");
    const was_settled = jsToBool(ctx, settled_val);
    JS_FreeValue(ctx, settled_val);

    const alloc = std.heap.c_allocator;
    const name_slice = valueToSlice(ctx, name_val, alloc) orelse (alloc.dupe(u8, "") catch return jsUndefined());
    defer alloc.free(name_slice);

    if (data := getOrInitModelContextData(ctx, mc_self)) {
        mcDeleteTool(ctx, data, name_slice);
    }
    deleteGlobalToolProp(ctx, name_slice);
    dispatchToolChangeEvent(ctx, mc_self);

    if (was_settled) return jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }

    const reason = getPropCStr(ctx, signal, "reason");
    let rej_arg = jsUndefined();
    if (!jsIsUndefined(reason) && !jsIsNull(reason)) {
        rej_arg = reason;
    } else {
        JS_FreeValue(ctx, reason);
        rej_arg = newAbortErrorObj(ctx);
    }
    defer JS_FreeValue(ctx, rej_arg);

    let call_args: [1]JSValue = [rej_arg];
    const r = unsafe { JS_Call(ctx, reject_fn, jsUndefined(), 1, @ptrCast(&call_args[0])) };
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

// Closure data[0]=mc_self, data[1]=resolve_fn, data[2]=state_obj
@c fn qjs_mc_register_on_microtask(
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

    const mc_self = unsafe { func_data[0] };
    const resolve_fn = unsafe { func_data[1] };
    const state_obj = unsafe { func_data[2] };

    const settled_val = getPropCStr(ctx, state_obj, "settled");
    const was_settled = jsToBool(ctx, settled_val);
    JS_FreeValue(ctx, settled_val);
    if (was_settled) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }
    dispatchToolChangeEvent(ctx, mc_self);

    let call_args: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&call_args[0])) };
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_mc_register_tool(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const tool = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!jsIsObj(tool)) {
        const err_obj = newTypeErrorObj(ctx, "registerTool: tool must be an object");
        defer JS_FreeValue(ctx, err_obj);
        return makePromiseRejected(ctx, err_obj);
    }

    const alloc = std.heap.c_allocator;
    const raw_name_val = getPropCStr(ctx, tool, "name");
    defer JS_FreeValue(ctx, raw_name_val);

    let name_slice: []u8 = [];
    let has_name = false;
    if (!jsIsUndefined(raw_name_val) && !jsIsNull(raw_name_val) && jsToBool(ctx, raw_name_val)) {
        if (s := valueToSlice(ctx, raw_name_val, alloc)) {
            name_slice = s;
            has_name = name_slice.len > 0;
        }
    }
    defer if (name_slice.len > 0) alloc.free(name_slice);

    if (!has_name) {
        const err_obj = newTypeErrorObj(ctx, "registerTool: tool.name is required");
        defer JS_FreeValue(ctx, err_obj);
        return makePromiseRejected(ctx, err_obj);
    }

    const options = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let signal = jsUndefined();
    if (jsIsObj(options)) {
        signal = getPropCStr(ctx, options, "signal");
    }
    defer JS_FreeValue(ctx, signal);

    if (jsIsObj(signal)) {
        const aborted_v = getPropCStr(ctx, signal, "aborted");
        const is_aborted = jsToBool(ctx, aborted_v);
        JS_FreeValue(ctx, aborted_v);
        if (is_aborted) {
            const reason = getPropCStr(ctx, signal, "reason");
            if (!jsIsUndefined(reason)) {
                defer JS_FreeValue(ctx, reason);
                return makePromiseRejected(ctx, reason);
            }
            JS_FreeValue(ctx, reason);
            const abort_err = newAbortErrorObj(ctx);
            defer JS_FreeValue(ctx, abort_err);
            return makePromiseRejected(ctx, abort_err);
        }
    }

    let data = getOrInitModelContextData(ctx, this_val) orelse return jsException();
    mcSetTool(ctx, data, name_slice, tool);

    const exec_fn = getPropCStr(ctx, tool, "execute");
    defer JS_FreeValue(ctx, exec_fn);
    if (JS_IsFunction(ctx, exec_fn)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const atom = unsafe { JS_NewAtomLen(ctx, name_slice.ptr, name_slice.len) };
        defer JS_FreeAtom(ctx, atom);

        let wrap_data: [2]JSValue = [tool, signal];
        const win = getPropCStr(ctx, g, "window");
        defer JS_FreeValue(ctx, win);
        if (jsIsObj(win)) {
            const w_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_mc_global_tool_wrapper, "toolWrapper", 1, 0, 2, @ptrCast(&wrap_data[0])) };
            * = JS_DefinePropertyValue(ctx, win, atom, w_fn, JS_PROP_C_W_E);
        }

        const gt = getPropCStr(ctx, g, "globalThis");
        defer JS_FreeValue(ctx, gt);
        if (jsIsObj(gt)) {
            const g_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_mc_global_tool_wrapper, "toolWrapper", 1, 0, 2, @ptrCast(&wrap_data[0])) };
            * = JS_DefinePropertyValue(ctx, gt, atom, g_fn, JS_PROP_C_W_E);
        }
    }

    let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&resolving[0])) };
    if (jsIsException(promise)) return promise;
    defer JS_FreeValue(ctx, resolving[0]);
    defer JS_FreeValue(ctx, resolving[1]);

    const state_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, state_obj);
    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(false)); }

    if (jsIsObj(signal)) {
        const add_ev = getPropCStr(ctx, signal, "addEventListener");
        defer JS_FreeValue(ctx, add_ev);
        if (JS_IsFunction(ctx, add_ev)) {
            const name_js = jsNewString(ctx, name_slice);
            defer JS_FreeValue(ctx, name_js);
            let abort_data: [5]JSValue = [this_val, name_js, signal, resolving[1], state_obj];
            const on_abort = unsafe { JS_NewCFunctionData2(ctx, qjs_mc_register_on_abort, "onabort", 0, 0, 5, @ptrCast(&abort_data[0])) };
            defer JS_FreeValue(ctx, on_abort);

            const ev_str = jsNewString(ctx, "abort");
            defer JS_FreeValue(ctx, ev_str);
            const once_opts = JS_NewObject(ctx);
            defer JS_FreeValue(ctx, once_opts);
            unsafe { * = JS_SetPropertyStr(ctx, once_opts, "once", jsBool(true)); }

            let add_args: [3]JSValue = [ev_str, on_abort, once_opts];
            const add_r = unsafe { JS_Call(ctx, add_ev, signal, 3, @ptrCast(&add_args[0])) };
            if (jsIsException(add_r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, add_r);
        }
    }

    // Schedule microtask via Promise.resolve().then(...)
    const resolved_p = makePromiseResolved(ctx, jsUndefined());
    defer JS_FreeValue(ctx, resolved_p);
    const then_fn = getPropCStr(ctx, resolved_p, "then");
    defer JS_FreeValue(ctx, then_fn);
    if (JS_IsFunction(ctx, then_fn)) {
        let mt_data: [3]JSValue = [this_val, resolving[0], state_obj];
        const on_mt = unsafe { JS_NewCFunctionData2(ctx, qjs_mc_register_on_microtask, "onmicrotask", 0, 0, 3, @ptrCast(&mt_data[0])) };
        defer JS_FreeValue(ctx, on_mt);
        let then_args: [1]JSValue = [on_mt];
        const then_r = unsafe { JS_Call(ctx, then_fn, resolved_p, 1, @ptrCast(&then_args[0])) };
        if (jsIsException(then_r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, then_r);
    }

    return promise;
}

@c fn qjs_mc_unregister_tool(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    let key: []u8 = [];
    if (argc >= 1) {
        const arg0 = unsafe { argv[0] };
        if (!jsIsUndefined(arg0) && !jsIsNull(arg0) && jsToBool(ctx, arg0)) {
            if (s := valueToSlice(ctx, arg0, alloc)) {
                key = s;
            }
        }
    }
    defer if (key.len > 0) alloc.free(key);

    if (data := getOrInitModelContextData(ctx, this_val)) {
        mcDeleteTool(ctx, data, key);
    }
    deleteGlobalToolProp(ctx, key);
    dispatchToolChangeEvent(ctx, this_val);
    return makePromiseResolved(ctx, jsUndefined());
}

@c fn qjs_mc_get_tools(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const list = JS_NewArray(ctx);
    if (jsIsException(list)) return list;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const loc = getPropCStr(ctx, g, "location");
    defer JS_FreeValue(ctx, loc);
    let default_origin = jsUndefined();
    if (jsIsObj(loc)) {
        default_origin = getPropCStr(ctx, loc, "origin");
    } else {
        default_origin = jsNewString(ctx, "null");
    }
    defer JS_FreeValue(ctx, default_origin);

    if (data := getOrInitModelContextData(ctx, this_val)) {
        let i: usize = 0;
        while (i < data.tools.items.len) : (i += 1) {
            const t = data.tools.items[i].tool_val;
            const item = JS_NewObject(ctx);

            const t_name = getPropCStr(ctx, t, "name");
            unsafe { * = JS_SetPropertyStr(ctx, item, "name", t_name); }

            const t_desc = getPropCStr(ctx, t, "description");
            if (jsToBool(ctx, t_desc)) {
                unsafe { * = JS_SetPropertyStr(ctx, item, "description", t_desc); }
            } else {
                JS_FreeValue(ctx, t_desc);
                unsafe { * = JS_SetPropertyStr(ctx, item, "description", jsNewString(ctx, "")); }
            }

            const t_schema = getPropCStr(ctx, t, "inputSchema");
            if (jsToBool(ctx, t_schema)) {
                unsafe { * = JS_SetPropertyStr(ctx, item, "inputSchema", t_schema); }
            } else {
                JS_FreeValue(ctx, t_schema);
                unsafe { * = JS_SetPropertyStr(ctx, item, "inputSchema", jsNull()); }
            }

            const t_origin = getPropCStr(ctx, t, "origin");
            if (jsToBool(ctx, t_origin)) {
                unsafe { * = JS_SetPropertyStr(ctx, item, "origin", t_origin); }
            } else {
                JS_FreeValue(ctx, t_origin);
                unsafe { * = JS_SetPropertyStr(ctx, item, "origin", JS_DupValue(ctx, default_origin)); }
            }

            * = JS_SetPropertyUint32(ctx, list, @as(u32, @intCast(i)), item);
        }
    }

    const p = makePromiseResolved(ctx, list);
    JS_FreeValue(ctx, list);
    return p;
}

@c fn qjs_mc_execute_tool(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const tool_or_name = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let name_slice: []u8 = [];
    if (jsIsObj(tool_or_name)) {
        const tn = getPropCStr(ctx, tool_or_name, "name");
        defer JS_FreeValue(ctx, tn);
        if (s := valueToSlice(ctx, tn, alloc)) name_slice = s;
    } else {
        if (s := valueToSlice(ctx, tool_or_name, alloc)) name_slice = s;
    }
    defer if (name_slice.len > 0) alloc.free(name_slice);

    let found_tool = jsUndefined();
    if (data := getOrInitModelContextData(ctx, this_val)) {
        if (idx := mcFindIndex(data, name_slice)) {
            found_tool = data.tools.items[idx].tool_val;
        }
    }

    const exec_fn = getPropCStr(ctx, found_tool, "execute");
    defer JS_FreeValue(ctx, exec_fn);
    if (!jsIsObj(found_tool) || !JS_IsFunction(ctx, exec_fn)) {
        let msg_buf = std.ArrayListUnmanaged(u8).empty;
        defer msg_buf.deinit(alloc);
        msg_buf.appendSlice(alloc, "executeTool: no tool named '") catch return jsException();
        msg_buf.appendSlice(alloc, name_slice) catch return jsException();
        msg_buf.appendSlice(alloc, "'") catch return jsException();
        const err_obj = newErrorObj(ctx, msg_buf.items);
        defer JS_FreeValue(ctx, err_obj);
        return makePromiseRejected(ctx, err_obj);
    }

    const input_obj = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const options = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    let call_args: [2]JSValue = [input_obj, options];
    const res = unsafe { JS_Call(ctx, exec_fn, found_tool, 2, @ptrCast(&call_args[0])) };
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        defer JS_FreeValue(ctx, exc);
        return makePromiseRejected(ctx, exc);
    }
    const p = makePromiseResolved(ctx, res);
    JS_FreeValue(ctx, res);
    return p;
}

fn getOrCreateDocModelContextInternal(ctx: *JSContext, doc: JSValue): JSValue {
    if (!jsIsObj(doc)) return jsUndefined();
    const existing = getPropCStr(ctx, doc, "_modelContext");
    if (jsToBool(ctx, existing)) return existing;
    JS_FreeValue(ctx, existing);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const mc_ctor = getPropCStr(ctx, g, "ModelContext");
    defer JS_FreeValue(ctx, mc_ctor);
    if (!JS_IsFunction(ctx, mc_ctor)) return jsUndefined();

    let dummy_mc: [1]JSValue = [jsUndefined()];
    const mc = unsafe { JS_CallConstructor(ctx, mc_ctor, 0, @ptrCast(&dummy_mc[0])) };
    if (jsIsException(mc)) return mc;
    unsafe { * = JS_SetPropertyStr(ctx, doc, "_modelContext", JS_DupValue(ctx, mc)); }
    return mc;
}

@c fn qjs_get_or_create_doc_model_context(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    return getOrCreateDocModelContextInternal(ctx, unsafe { argv[0] });
}

@c fn qjs_doc_get_model_context(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return getOrCreateDocModelContextInternal(ctx, this_val);
}

// ============================================================================
// Part 2: W3C Editing API (execCommand / queryCommand*)
// ============================================================================

fn isSupportedEditingCommand(cmd: []const u8): bool {
    if (std.mem.eql(u8, cmd, "bold")) return true;
    if (std.mem.eql(u8, cmd, "italic")) return true;
    if (std.mem.eql(u8, cmd, "underline")) return true;
    if (std.mem.eql(u8, cmd, "strikethrough")) return true;
    if (std.mem.eql(u8, cmd, "subscript")) return true;
    if (std.mem.eql(u8, cmd, "superscript")) return true;
    if (std.mem.eql(u8, cmd, "justifycenter")) return true;
    if (std.mem.eql(u8, cmd, "justifyfull")) return true;
    if (std.mem.eql(u8, cmd, "justifyleft")) return true;
    if (std.mem.eql(u8, cmd, "justifyright")) return true;
    if (std.mem.eql(u8, cmd, "stylewithcss")) return true;
    if (std.mem.eql(u8, cmd, "usecss")) return true;
    if (std.mem.eql(u8, cmd, "defaultparagraphseparator")) return true;
    if (std.mem.eql(u8, cmd, "inserttext")) return true;
    if (std.mem.eql(u8, cmd, "inserthtml")) return true;
    if (std.mem.eql(u8, cmd, "insertlinebreak")) return true;
    if (std.mem.eql(u8, cmd, "inserthorizontalrule")) return true;
    if (std.mem.eql(u8, cmd, "insertimage")) return true;
    if (std.mem.eql(u8, cmd, "delete")) return true;
    if (std.mem.eql(u8, cmd, "forwarddelete")) return true;
    if (std.mem.eql(u8, cmd, "selectall")) return true;
    if (std.mem.eql(u8, cmd, "removeformat")) return true;
    if (std.mem.eql(u8, cmd, "unlink")) return true;
    if (std.mem.eql(u8, cmd, "createlink")) return true;
    if (std.mem.eql(u8, cmd, "formatblock")) return true;
    if (std.mem.eql(u8, cmd, "fontname")) return true;
    if (std.mem.eql(u8, cmd, "fontsize")) return true;
    if (std.mem.eql(u8, cmd, "forecolor")) return true;
    if (std.mem.eql(u8, cmd, "backcolor")) return true;
    if (std.mem.eql(u8, cmd, "hilitecolor")) return true;
    return false;
}

fn justifyTargetAlign(cmd: []const u8): []const u8 {
    if (std.mem.eql(u8, cmd, "justifycenter")) return "center";
    if (std.mem.eql(u8, cmd, "justifyfull")) return "justify";
    if (std.mem.eql(u8, cmd, "justifyleft")) return "left";
    if (std.mem.eql(u8, cmd, "justifyright")) return "right";
    return "";
}

fn isJustifyCommand(cmd: []const u8): bool {
    return justifyTargetAlign(cmd).len > 0;
}

fn commandTagName(cmd: []const u8): []const u8 {
    if (std.mem.eql(u8, cmd, "bold")) return "b";
    if (std.mem.eql(u8, cmd, "italic")) return "i";
    if (std.mem.eql(u8, cmd, "underline")) return "u";
    if (std.mem.eql(u8, cmd, "strikethrough")) return "strike";
    if (std.mem.eql(u8, cmd, "subscript")) return "sub";
    if (std.mem.eql(u8, cmd, "superscript")) return "sup";
    return "";
}

fn isStyleCommand(cmd: []const u8): bool {
    return std.mem.eql(u8, cmd, "bold") ||
        std.mem.eql(u8, cmd, "italic") ||
        std.mem.eql(u8, cmd, "underline") ||
        std.mem.eql(u8, cmd, "strikethrough") ||
        std.mem.eql(u8, cmd, "subscript") ||
        std.mem.eql(u8, cmd, "superscript");
}

fn getEditingStateObj(ctx: *JSContext, doc: JSValue): JSValue {
    if (!jsIsObj(doc)) {
        const st = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, st, "styleWithCSS", jsBool(false));
            * = JS_SetPropertyStr(ctx, st, "defaultParagraphSeparator", jsNewString(ctx, "div"));
        }
        return st;
    }
    const existing = getPropCStr(ctx, doc, "__capsurf_editing_state");
    if (jsIsObj(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const st = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "styleWithCSS", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "defaultParagraphSeparator", jsNewString(ctx, "div"));
        * = JS_DefinePropertyValueStr(ctx, doc, "__capsurf_editing_state", JS_DupValue(ctx, st), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return st;
}

fn isNodeEditable(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const alloc = std.heap.c_allocator;

    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");

    while (jsIsObj(cur)) {
        const cur_nt = getPropInt(ctx, cur, "nodeType", 0);
        if (cur_nt == 1) {
            const get_attr = getPropCStr(ctx, cur, "getAttribute");
            const has_get_attr = JS_IsFunction(ctx, get_attr);
            if (has_get_attr) {
                const ce_key = jsNewString(ctx, "contenteditable");
                let args: [1]JSValue = [ce_key];
                const ce_val = unsafe { JS_Call(ctx, get_attr, cur, 1, @ptrCast(&args[0])) };
                JS_FreeValue(ctx, ce_key);
                JS_FreeValue(ctx, get_attr);
                if (jsIsException(ce_val)) {
                    * = JS_GetException(ctx);
                } else {
                    defer JS_FreeValue(ctx, ce_val);
                    if (!jsIsNull(ce_val) && !jsIsUndefined(ce_val)) {
                        if (s := valueToLowerSlice(ctx, ce_val, alloc)) {
                            defer alloc.free(s);
                            JS_FreeValue(ctx, cur);
                            return !std.mem.eql(u8, s, "false");
                        }
                        JS_FreeValue(ctx, cur);
                        return true;
                    }
                }
            } else {
                JS_FreeValue(ctx, get_attr);
            }
        }
        if (cur_nt == 9) {
            const dm = getPropCStr(ctx, cur, "designMode");
            if (!jsIsUndefined(dm) && !jsIsNull(dm) && !jsIsException(dm)) {
                if (s := valueToLowerSlice(ctx, dm, alloc)) {
                    const is_on = std.mem.eql(u8, s, "on");
                    alloc.free(s);
                    if (is_on) {
                        JS_FreeValue(ctx, dm);
                        JS_FreeValue(ctx, cur);
                        return true;
                    }
                }
            }
            JS_FreeValue(ctx, dm);
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn getSelectionObj(ctx: *JSContext, doc: JSValue): JSValue {
    if (jsIsObj(doc)) {
        const get_sel = getPropCStr(ctx, doc, "getSelection");
        if (JS_IsFunction(ctx, get_sel)) {
            let dummy0: [1]JSValue = [jsUndefined()];
            const sel = unsafe { JS_Call(ctx, get_sel, doc, 0, @ptrCast(&dummy0[0])) };
            JS_FreeValue(ctx, get_sel);
            if (jsIsException(sel)) {
                * = JS_GetException(ctx);
                return jsNull();
            }
            return sel;
        }
        JS_FreeValue(ctx, get_sel);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const g_get_sel = getPropCStr(ctx, g, "getSelection");
    if (JS_IsFunction(ctx, g_get_sel)) {
        let dummy1: [1]JSValue = [jsUndefined()];
        const sel = unsafe { JS_Call(ctx, g_get_sel, g, 0, @ptrCast(&dummy1[0])) };
        JS_FreeValue(ctx, g_get_sel);
        if (jsIsException(sel)) {
            * = JS_GetException(ctx);
            return jsNull();
        }
        return sel;
    }
    JS_FreeValue(ctx, g_get_sel);
    return jsNull();
}

fn getActiveEditingRange(ctx: *JSContext, doc: JSValue): JSValue {
    const sel = getSelectionObj(ctx, doc);
    defer JS_FreeValue(ctx, sel);
    if (!jsIsObj(sel)) return jsNull();
    const rc = getPropInt(ctx, sel, "rangeCount", 0);
    if (rc <= 0) return jsNull();
    const get_range = getPropCStr(ctx, sel, "getRangeAt");
    defer JS_FreeValue(ctx, get_range);
    if (!JS_IsFunction(ctx, get_range)) return jsNull();
    let args: [1]JSValue = [jsInt(0)];
    const r = unsafe { JS_Call(ctx, get_range, sel, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        * = JS_GetException(ctx);
        return jsNull();
    }
    return r;
}

fn isNodeStyledForCommand(ctx: *JSContext, node: JSValue, cmd: []const u8): bool {
    if (!jsIsObj(node)) return false;
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");

    while (jsIsObj(cur)) {
        const cur_nt = getPropInt(ctx, cur, "nodeType", 0);
        if (cur_nt != 1) break;

        let tag_s: []u8 = [];
        const ln = getPropCStr(ctx, cur, "localName");
        if (jsToBool(ctx, ln)) {
            if (s := valueToLowerSlice(ctx, ln, alloc)) tag_s = s;
        } else {
            const tn = getPropCStr(ctx, cur, "tagName");
            if (jsToBool(ctx, tn)) {
                if (s := valueToLowerSlice(ctx, tn, alloc)) tag_s = s;
            }
            JS_FreeValue(ctx, tn);
        }
        JS_FreeValue(ctx, ln);

        const style_obj = getPropCStr(ctx, cur, "style");

        let matched = false;
        let explicit_false = false;
        if (std.mem.eql(u8, cmd, "bold")) {
            if (jsIsObj(style_obj)) {
                const fw = getPropCStr(ctx, style_obj, "fontWeight");
                if (jsToBool(ctx, fw)) {
                    if (s := valueToLowerSlice(ctx, fw, alloc)) {
                        if (std.mem.eql(u8, s, "bold") || std.mem.eql(u8, s, "bolder")) {
                            matched = true;
                        } else if (std.mem.eql(u8, s, "normal") || std.mem.eql(u8, s, "lighter")) {
                            explicit_false = true;
                        } else {
                            let fval: f64 = 0.0;
                            if (JS_ToFloat64(ctx, &fval, fw) == 0 && fval > 0.0) {
                                if (fval >= 600.0) {
                                    matched = true;
                                } else {
                                    explicit_false = true;
                                }
                            }
                        }
                        alloc.free(s);
                    }
                }
                JS_FreeValue(ctx, fw);
            }
            if (!matched && !explicit_false) {
                if (std.mem.eql(u8, tag_s, "b") || std.mem.eql(u8, tag_s, "strong") ||
                    std.mem.eql(u8, tag_s, "h1") || std.mem.eql(u8, tag_s, "h2") ||
                    std.mem.eql(u8, tag_s, "h3") || std.mem.eql(u8, tag_s, "h4") ||
                    std.mem.eql(u8, tag_s, "h5") || std.mem.eql(u8, tag_s, "h6") ||
                    std.mem.eql(u8, tag_s, "th"))
                {
                    matched = true;
                }
            }
        } else if (std.mem.eql(u8, cmd, "italic")) {
            if (jsIsObj(style_obj)) {
                const fs = getPropCStr(ctx, style_obj, "fontStyle");
                if (jsToBool(ctx, fs)) {
                    if (s := valueToLowerSlice(ctx, fs, alloc)) {
                        if (std.mem.eql(u8, s, "italic") || std.mem.eql(u8, s, "oblique")) {
                            matched = true;
                        } else if (std.mem.eql(u8, s, "normal")) {
                            explicit_false = true;
                        }
                        alloc.free(s);
                    }
                }
                JS_FreeValue(ctx, fs);
            }
            if (!matched && !explicit_false) {
                if (std.mem.eql(u8, tag_s, "i") || std.mem.eql(u8, tag_s, "em") ||
                    std.mem.eql(u8, tag_s, "cite") || std.mem.eql(u8, tag_s, "dfn") ||
                    std.mem.eql(u8, tag_s, "var") || std.mem.eql(u8, tag_s, "address"))
                {
                    matched = true;
                }
            }
        } else if (std.mem.eql(u8, cmd, "underline")) {
            if (jsIsObj(style_obj)) {
                const td = getPropCStr(ctx, style_obj, "textDecoration");
                if (jsToBool(ctx, td)) {
                    if (s := valueToLowerSlice(ctx, td, alloc)) {
                        if (std.mem.indexOf(u8, s, "underline") != null) {
                            matched = true;
                        } else if (std.mem.eql(u8, s, "none")) {
                            explicit_false = true;
                        }
                        alloc.free(s);
                    }
                }
                JS_FreeValue(ctx, td);
                if (!matched && !explicit_false) {
                    const tdl = getPropCStr(ctx, style_obj, "textDecorationLine");
                    if (jsToBool(ctx, tdl)) {
                        if (s := valueToLowerSlice(ctx, tdl, alloc)) {
                            if (std.mem.indexOf(u8, s, "underline") != null) {
                                matched = true;
                            } else if (std.mem.eql(u8, s, "none")) {
                                explicit_false = true;
                            }
                            alloc.free(s);
                        }
                    }
                    JS_FreeValue(ctx, tdl);
                }
            }
            if (!matched && !explicit_false) {
                if (std.mem.eql(u8, tag_s, "u") || std.mem.eql(u8, tag_s, "ins")) {
                    matched = true;
                }
            }
        } else if (std.mem.eql(u8, cmd, "strikethrough")) {
            if (jsIsObj(style_obj)) {
                const td = getPropCStr(ctx, style_obj, "textDecoration");
                if (jsToBool(ctx, td)) {
                    if (s := valueToLowerSlice(ctx, td, alloc)) {
                        if (std.mem.indexOf(u8, s, "line-through") != null) {
                            matched = true;
                        } else if (std.mem.eql(u8, s, "none")) {
                            explicit_false = true;
                        }
                        alloc.free(s);
                    }
                }
                JS_FreeValue(ctx, td);
                if (!matched && !explicit_false) {
                    const tdl = getPropCStr(ctx, style_obj, "textDecorationLine");
                    if (jsToBool(ctx, tdl)) {
                        if (s := valueToLowerSlice(ctx, tdl, alloc)) {
                            if (std.mem.indexOf(u8, s, "line-through") != null) {
                                matched = true;
                            } else if (std.mem.eql(u8, s, "none")) {
                                explicit_false = true;
                            }
                            alloc.free(s);
                        }
                    }
                    JS_FreeValue(ctx, tdl);
                }
            }
            if (!matched && !explicit_false) {
                if (std.mem.eql(u8, tag_s, "s") || std.mem.eql(u8, tag_s, "strike") || std.mem.eql(u8, tag_s, "del")) {
                    matched = true;
                }
            }
        } else if (std.mem.eql(u8, cmd, "subscript")) {
            if (jsIsObj(style_obj)) {
                const va = getPropCStr(ctx, style_obj, "verticalAlign");
                if (jsToBool(ctx, va)) {
                    if (s := valueToLowerSlice(ctx, va, alloc)) {
                        if (std.mem.eql(u8, s, "sub")) {
                            matched = true;
                        } else if (std.mem.eql(u8, s, "baseline") || std.mem.eql(u8, s, "super")) {
                            explicit_false = true;
                        }
                        alloc.free(s);
                    }
                }
                JS_FreeValue(ctx, va);
            }
            if (!matched && !explicit_false && std.mem.eql(u8, tag_s, "sub")) {
                matched = true;
            }
        } else if (std.mem.eql(u8, cmd, "superscript")) {
            if (jsIsObj(style_obj)) {
                const va = getPropCStr(ctx, style_obj, "verticalAlign");
                if (jsToBool(ctx, va)) {
                    if (s := valueToLowerSlice(ctx, va, alloc)) {
                        if (std.mem.eql(u8, s, "super")) {
                            matched = true;
                        } else if (std.mem.eql(u8, s, "baseline") || std.mem.eql(u8, s, "sub")) {
                            explicit_false = true;
                        }
                        alloc.free(s);
                    }
                }
                JS_FreeValue(ctx, va);
            }
            if (!matched && !explicit_false && std.mem.eql(u8, tag_s, "sup")) {
                matched = true;
            }
        }

        JS_FreeValue(ctx, style_obj);
        if (tag_s.len > 0) alloc.free(tag_s);

        if (matched) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        if (explicit_false) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn getJsStrLen(ctx: *JSContext, val: JSValue): i32 {
    if (val.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
        if (ptr != null) {
            JS_FreeCString(ctx, ptr);
            return @as(i32, @intCast(len));
        }
    }
    return getPropInt(ctx, val, "length", 0);
}

fn getNodeTextLen(ctx: *JSContext, node: JSValue): i32 {
    const data_v = getPropCStr(ctx, node, "data");
    if (!jsIsUndefined(data_v) && !jsIsNull(data_v) && jsToBool(ctx, data_v)) {
        const len_v = getJsStrLen(ctx, data_v);
        JS_FreeValue(ctx, data_v);
        return len_v;
    }
    JS_FreeValue(ctx, data_v);

    const tc_v = getPropCStr(ctx, node, "textContent");
    if (!jsIsUndefined(tc_v) && !jsIsNull(tc_v) && jsToBool(ctx, tc_v)) {
        const len_v = getJsStrLen(ctx, tc_v);
        JS_FreeValue(ctx, tc_v);
        return len_v;
    }
    JS_FreeValue(ctx, tc_v);
    return 0;
}

struct WalkCtx {
    sc: JSValue;
    ec: JSValue;
    so: i32;
    eo: i32;
    started: bool;
    done: bool;
    out: *std.ArrayListUnmanaged(JSValue);
}

fn collectNodeChildren(ctx: *JSContext, node: JSValue, kids: *std.ArrayListUnmanaged(JSValue)) {
    const alloc = std.heap.c_allocator;
    const cn = getPropCStr(ctx, node, "childNodes");
    const cn_len = getPropInt(ctx, cn, "length", 0);
    if (jsIsObj(cn) && cn_len > 0) {
        let i: i32 = 0;
        while (i < cn_len) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(i)));
            kids.append(alloc, ch) catch JS_FreeValue(ctx, ch);
        }
        JS_FreeValue(ctx, cn);
        return;
    }
    JS_FreeValue(ctx, cn);

    const uc = getPropCStr(ctx, node, "_children");
    const uc_len = getPropInt(ctx, uc, "length", 0);
    if (jsIsObj(uc) && uc_len > 0) {
        let i: i32 = 0;
        while (i < uc_len) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, uc, @as(u32, @intCast(i)));
            kids.append(alloc, ch) catch JS_FreeValue(ctx, ch);
        }
        JS_FreeValue(ctx, uc);
        return;
    }
    JS_FreeValue(ctx, uc);

    let ch = getPropCStr(ctx, node, "firstChild");
    while (jsIsObj(ch)) {
        const next = getPropCStr(ctx, ch, "nextSibling");
        kids.append(alloc, ch) catch JS_FreeValue(ctx, ch);
        ch = next;
    }
    JS_FreeValue(ctx, ch);
}

fn walkRangeTextNodes(ctx: *JSContext, node: JSValue, w: *WalkCtx) {
    if (!jsIsObj(node) || w.done) return;
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);

    if (jsStrictEq(node, w.sc) && nt == 3) {
        w.started = true;
        if (getNodeTextLen(ctx, node) > w.so) {
            w.out.append(alloc, JS_DupValue(ctx, node)) catch {};
        }
        if (jsStrictEq(node, w.ec)) {
            w.done = true;
            return;
        }
        return;
    }
    if (jsStrictEq(node, w.ec) && nt == 3) {
        if (w.eo > 0) {
            w.out.append(alloc, JS_DupValue(ctx, node)) catch {};
        }
        w.done = true;
        return;
    }
    if (nt == 3) {
        if (w.started && getNodeTextLen(ctx, node) > 0) {
            w.out.append(alloc, JS_DupValue(ctx, node)) catch {};
        }
        return;
    }

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer {
        let k: usize = 0;
        while (k < kids.items.len) : (k += 1) {
            JS_FreeValue(ctx, kids.items[k]);
        }
        kids.deinit(alloc);
    }
    collectNodeChildren(ctx, node, &kids);

    if (kids.items.len == 0 && nt == 1 && w.started) {
        const tc_v = getPropCStr(ctx, node, "textContent");
        const tc_len = getJsStrLen(ctx, tc_v);
        JS_FreeValue(ctx, tc_v);
        if (tc_len > 0) {
            w.out.append(alloc, JS_DupValue(ctx, node)) catch {};
        }
    }

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ii = @as(i32, @intCast(i));
        if (jsStrictEq(node, w.sc) && ii == w.so) w.started = true;
        if (jsStrictEq(node, w.ec) && ii == w.eo) {
            w.done = true;
            return;
        }
        walkRangeTextNodes(ctx, kids.items[i], w);
        if (w.done) return;
    }

    const klen = @as(i32, @intCast(kids.items.len));
    if (jsStrictEq(node, w.sc) && w.so >= klen) w.started = true;
    if (jsStrictEq(node, w.ec) && w.eo >= klen) w.done = true;
}

fn collectRangeTextNodes(ctx: *JSContext, range: JSValue, out: *std.ArrayListUnmanaged(JSValue)) {
    if (!jsIsObj(range)) return;
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    if (jsStrictEq(sc, ec) && jsIsObj(sc) && getPropInt(ctx, sc, "nodeType", 0) == 3) {
        if (eo > so) {
            out.append(alloc, JS_DupValue(ctx, sc)) catch {};
        }
        return;
    }

    let ancestor = getPropCStr(ctx, range, "commonAncestorContainer");
    if (!jsIsObj(ancestor)) {
        JS_FreeValue(ctx, ancestor);
        ancestor = if (jsIsObj(sc)) getPropCStr(ctx, sc, "parentNode") else jsNull();
    }
    defer JS_FreeValue(ctx, ancestor);
    if (!jsIsObj(ancestor)) return;

    let w = WalkCtx{
        sc: sc,
        ec: ec,
        so: so,
        eo: eo,
        started: false,
        done: false,
        out: out,
    };
    walkRangeTextNodes(ctx, ancestor, &w);
}

fn freeJSValueList(ctx: *JSContext, list: *std.ArrayListUnmanaged(JSValue)) {
    const alloc = std.heap.c_allocator;
    let i: usize = 0;
    while (i < list.items.len) : (i += 1) {
        JS_FreeValue(ctx, list.items[i]);
    }
    list.deinit(alloc);
}

fn collectAnchorAncestors(ctx: *JSContext, node: JSValue, anchors: *std.ArrayListUnmanaged(JSValue)) {
    const alloc = std.heap.c_allocator;
    let cur = JS_DupValue(ctx, node);
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            let is_a = false;
            const ln = getPropCStr(ctx, cur, "localName");
            if (jsToBool(ctx, ln)) {
                if (s := valueToLowerSlice(ctx, ln, alloc)) {
                    is_a = std.mem.eql(u8, s, "a");
                    alloc.free(s);
                }
            } else {
                const tn = getPropCStr(ctx, cur, "tagName");
                if (jsToBool(ctx, tn)) {
                    if (s := valueToLowerSlice(ctx, tn, alloc)) {
                        is_a = std.mem.eql(u8, s, "a");
                        alloc.free(s);
                    }
                }
                JS_FreeValue(ctx, tn);
            }
            JS_FreeValue(ctx, ln);

            if (is_a) {
                let dup = false;
                let k: usize = 0;
                while (k < anchors.items.len) : (k += 1) {
                    if (jsStrictEq(anchors.items[k], cur)) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) {
                    anchors.append(alloc, JS_DupValue(ctx, cur)) catch {};
                }
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
}

fn getNodeTagLower(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): []u8 {
    let tag_s: []u8 = [];
    const ln = getPropCStr(ctx, node, "localName");
    if (jsToBool(ctx, ln)) {
        if (s := valueToLowerSlice(ctx, ln, alloc)) tag_s = s;
    } else {
        const tn = getPropCStr(ctx, node, "tagName");
        if (jsToBool(ctx, tn)) {
            if (s := valueToLowerSlice(ctx, tn, alloc)) tag_s = s;
        }
        JS_FreeValue(ctx, tn);
    }
    JS_FreeValue(ctx, ln);
    return tag_s;
}

fn callGetAttributeLower(ctx: *JSContext, elem: JSValue, attr_name: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    const get_attr = getPropCStr(ctx, elem, "getAttribute");
    defer JS_FreeValue(ctx, get_attr);
    if (!JS_IsFunction(ctx, get_attr)) return null;
    const key = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, key);
    let args: [1]JSValue = [key];
    const v = unsafe { JS_Call(ctx, get_attr, elem, 1, @ptrCast(&args[0])) };
    if (jsIsException(v)) {
        * = JS_GetException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return null;
    return valueToLowerSlice(ctx, v, alloc);
}

fn callRemoveAttribute(ctx: *JSContext, elem: JSValue, attr_name: []const u8) {
    const rem_fn = getPropCStr(ctx, elem, "removeAttribute");
    defer JS_FreeValue(ctx, rem_fn);
    if (!JS_IsFunction(ctx, rem_fn)) return;
    const key = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, key);
    let args: [1]JSValue = [key];
    const r = unsafe { JS_Call(ctx, rem_fn, elem, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
}

fn callSetAttribute(ctx: *JSContext, elem: JSValue, attr_name: []const u8, attr_val: []const u8) {
    const set_fn = getPropCStr(ctx, elem, "setAttribute");
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    const key = jsNewString(ctx, attr_name);
    const val = jsNewString(ctx, attr_val);
    defer JS_FreeValue(ctx, key);
    defer JS_FreeValue(ctx, val);
    let args: [2]JSValue = [key, val];
    const r = unsafe { JS_Call(ctx, set_fn, elem, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
}

fn isBlockTagForAlign(tag: []const u8): bool {
    if (tag.len == 0) return false;
    return std.mem.eql(u8, tag, "address") ||
        std.mem.eql(u8, tag, "article") ||
        std.mem.eql(u8, tag, "aside") ||
        std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "body") ||
        std.mem.eql(u8, tag, "caption") ||
        std.mem.eql(u8, tag, "center") ||
        std.mem.eql(u8, tag, "dd") ||
        std.mem.eql(u8, tag, "details") ||
        std.mem.eql(u8, tag, "dialog") ||
        std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "dl") ||
        std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "fieldset") ||
        std.mem.eql(u8, tag, "figcaption") ||
        std.mem.eql(u8, tag, "figure") ||
        std.mem.eql(u8, tag, "footer") ||
        std.mem.eql(u8, tag, "form") ||
        std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "header") ||
        std.mem.eql(u8, tag, "hgroup") ||
        std.mem.eql(u8, tag, "hr") ||
        std.mem.eql(u8, tag, "li") ||
        std.mem.eql(u8, tag, "main") ||
        std.mem.eql(u8, tag, "nav") ||
        std.mem.eql(u8, tag, "ol") ||
        std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "section") ||
        std.mem.eql(u8, tag, "summary") ||
        std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "ul");
}

fn isAllowedChildOfDiv(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) return true;
    if (nt != 1) return false;
    const alloc = std.heap.c_allocator;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    if (std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "caption") ||
        std.mem.eql(u8, tag, "col") ||
        std.mem.eql(u8, tag, "colgroup") ||
        std.mem.eql(u8, tag, "li") ||
        std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "dd") ||
        std.mem.eql(u8, tag, "html") ||
        std.mem.eql(u8, tag, "head") ||
        std.mem.eql(u8, tag, "body"))
    {
        return false;
    }
    return true;
}

fn isBlockNodeForEditing(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const alloc = std.heap.c_allocator;
    const style_obj = getPropCStr(ctx, node, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (jsIsObj(style_obj)) {
        const disp = getPropCStr(ctx, style_obj, "display");
        if (s := valueToLowerSlice(ctx, disp, alloc)) {
            const trimmed = std.mem.trim(u8, s, " \t\r\n");
            if (trimmed.len > 0) {
                const is_inline = std.mem.eql(u8, trimmed, "inline") || std.mem.eql(u8, trimmed, "none");
                alloc.free(s);
                JS_FreeValue(ctx, disp);
                return !is_inline;
            }
            alloc.free(s);
        }
        JS_FreeValue(ctx, disp);
    }
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return isBlockTagForAlign(tag);
}

fn normalizeAlignValue(raw: []const u8, is_rtl: bool): []const u8 {
    let s = std.mem.trim(u8, raw, " \t\r\n");
    if (std.mem.startsWith(u8, s, "-webkit-")) s = s[8..s.len];
    if (std.mem.startsWith(u8, s, "-moz-")) s = s[5..s.len];
    if (std.mem.eql(u8, s, "start") || std.mem.eql(u8, s, "auto")) {
        return if (is_rtl) "right" else "left";
    }
    if (std.mem.eql(u8, s, "end")) {
        return if (is_rtl) "left" else "right";
    }
    if (std.mem.eql(u8, s, "center") || std.mem.eql(u8, s, "middle")) return "center";
    if (std.mem.eql(u8, s, "justify")) return "justify";
    if (std.mem.eql(u8, s, "left")) return "left";
    if (std.mem.eql(u8, s, "right")) return "right";
    return "";
}

fn getNodeDirectionIsRtl(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            const dir_v = getPropCStr(ctx, style_obj, "direction");
            if (s := valueToLowerSlice(ctx, dir_v, alloc)) {
                const t = std.mem.trim(u8, s, " \t\r\n");
                if (std.mem.eql(u8, t, "rtl")) {
                    alloc.free(s);
                    JS_FreeValue(ctx, dir_v);
                    JS_FreeValue(ctx, style_obj);
                    JS_FreeValue(ctx, cur);
                    return true;
                }
                if (std.mem.eql(u8, t, "ltr")) {
                    alloc.free(s);
                    JS_FreeValue(ctx, dir_v);
                    JS_FreeValue(ctx, style_obj);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
                alloc.free(s);
            }
            JS_FreeValue(ctx, dir_v);
        }
        JS_FreeValue(ctx, style_obj);
        if (dir_attr := callGetAttributeLower(ctx, cur, "dir", alloc)) {
            const t = std.mem.trim(u8, dir_attr, " \t\r\n");
            if (std.mem.eql(u8, t, "rtl")) {
                alloc.free(dir_attr);
                JS_FreeValue(ctx, cur);
                return true;
            }
            if (std.mem.eql(u8, t, "ltr")) {
                alloc.free(dir_attr);
                JS_FreeValue(ctx, cur);
                return false;
            }
            alloc.free(dir_attr);
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn canonicalAlignLiteral(norm: []const u8): []const u8 {
    if (std.mem.eql(u8, norm, "center")) return "center";
    if (std.mem.eql(u8, norm, "justify")) return "justify";
    if (std.mem.eql(u8, norm, "left")) return "left";
    if (std.mem.eql(u8, norm, "right")) return "right";
    return "";
}

fn getNodeAlignmentValue(ctx: *JSContext, node: JSValue): []const u8 {
    if (!jsIsObj(node)) return "left";
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    const is_rtl = getNodeDirectionIsRtl(ctx, cur);

    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        let skip_inline = false;
        if (jsIsObj(style_obj)) {
            const disp = getPropCStr(ctx, style_obj, "display");
            if (ds := valueToLowerSlice(ctx, disp, alloc)) {
                const dt = std.mem.trim(u8, ds, " \t\r\n");
                if (std.mem.eql(u8, dt, "inline") || std.mem.eql(u8, dt, "none")) {
                    skip_inline = true;
                }
                alloc.free(ds);
            }
            JS_FreeValue(ctx, disp);
        }

        if (!skip_inline) {
            if (jsIsObj(style_obj)) {
                const ta = getPropCStr(ctx, style_obj, "textAlign");
                if (ts := valueToLowerSlice(ctx, ta, alloc)) {
                    const norm = canonicalAlignLiteral(normalizeAlignValue(ts, is_rtl));
                    alloc.free(ts);
                    if (norm.len > 0) {
                        JS_FreeValue(ctx, ta);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        if (std.mem.eql(u8, norm, "center")) return "center";
                        if (std.mem.eql(u8, norm, "justify")) return "justify";
                        if (std.mem.eql(u8, norm, "right")) return "right";
                        return "left";
                    }
                }
                JS_FreeValue(ctx, ta);
            }
            if (aa := callGetAttributeLower(ctx, cur, "align", alloc)) {
                const norm = canonicalAlignLiteral(normalizeAlignValue(aa, is_rtl));
                alloc.free(aa);
                if (norm.len > 0) {
                    JS_FreeValue(ctx, style_obj);
                    JS_FreeValue(ctx, cur);
                    if (std.mem.eql(u8, norm, "center")) return "center";
                    if (std.mem.eql(u8, norm, "justify")) return "justify";
                    if (std.mem.eql(u8, norm, "right")) return "right";
                    return "left";
                }
            }
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_center = std.mem.eql(u8, tag, "center");
            const is_th = std.mem.eql(u8, tag, "th");
            if (tag.len > 0) alloc.free(tag);
            if (is_center || is_th) {
                JS_FreeValue(ctx, style_obj);
                JS_FreeValue(ctx, cur);
                return "center";
            }
        }
        JS_FreeValue(ctx, style_obj);

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return "left";
}

fn unwrapPreservingChildren(ctx: *JSContext, elem: JSValue) {
    const parent = getPropCStr(ctx, elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    const rem_fn = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, ins_fn);
    defer JS_FreeValue(ctx, rem_fn);
    if (JS_IsFunction(ctx, ins_fn)) {
        while (true) {
            const fc = getPropCStr(ctx, elem, "firstChild");
            if (!jsIsObj(fc)) {
                JS_FreeValue(ctx, fc);
                break;
            }
            let ins_args: [2]JSValue = [fc, elem];
            const r = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ins_args[0])) };
            if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, fc);
        }
    }
    if (JS_IsFunction(ctx, rem_fn)) {
        let rem_args: [1]JSValue = [elem];
        const r = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&rem_args[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    }
}

fn stripAlignmentFromSubtree(ctx: *JSContext, node: JSValue) {
    if (!jsIsObj(node)) return;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return;
    const alloc = std.heap.c_allocator;

    // Collect children first so unwrapping does not invalidate iteration
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, node, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        stripAlignmentFromSubtree(ctx, kids.items[i]);
    }

    if (!isNodeEditable(ctx, node)) return;

    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);

    if (aa := callGetAttributeLower(ctx, node, "align", alloc)) {
        alloc.free(aa);
        callRemoveAttribute(ctx, node, "align");
    }

    const style_obj = getPropCStr(ctx, node, "style");
    if (jsIsObj(style_obj)) {
        const ta = getPropCStr(ctx, style_obj, "textAlign");
        let has_ta = false;
        if (ts := valueToLowerSlice(ctx, ta, alloc)) {
            has_ta = std.mem.trim(u8, ts, " \t\r\n").len > 0;
            alloc.free(ts);
        }
        JS_FreeValue(ctx, ta);
        if (has_ta) {
            unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textAlign", jsNewString(ctx, "")); }
            if (sv := callGetAttributeLower(ctx, node, "style", alloc)) {
                const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
                alloc.free(sv);
                if (empty_s) callRemoveAttribute(ctx, node, "style");
            }
        }
    }
    JS_FreeValue(ctx, style_obj);

    if (std.mem.eql(u8, tag, "div") || std.mem.eql(u8, tag, "span") || std.mem.eql(u8, tag, "center")) {
        const attrs = getPropCStr(ctx, node, "attributes");
        const attrs_len = getPropInt(ctx, attrs, "length", 0);
        JS_FreeValue(ctx, attrs);
        if (attrs_len == 0) {
            unwrapPreservingChildren(ctx, node);
        }
    }
}

fn isDivWithOnlyAlign(ctx: *JSContext, node: JSValue, alignment: []const u8): bool {
    if (!jsIsObj(node)) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const alloc = std.heap.c_allocator;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_div = std.mem.eql(u8, tag, "div");
    if (tag.len > 0) alloc.free(tag);
    if (!is_div) return false;

    const attrs = getPropCStr(ctx, node, "attributes");
    defer JS_FreeValue(ctx, attrs);
    const attrs_len = getPropInt(ctx, attrs, "length", 0);
    if (attrs_len == 0) return false;
    let i: i32 = 0;
    while (i < attrs_len) : (i += 1) {
        const at = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i)));
        const aname_v = getPropCStr(ctx, at, "name");
        const aval_v = getPropCStr(ctx, at, "value");
        JS_FreeValue(ctx, at);
        let ok = false;
        if (an := valueToLowerSlice(ctx, aname_v, alloc)) {
            if (std.mem.eql(u8, an, "align")) {
                if (av := valueToLowerSlice(ctx, aval_v, alloc)) {
                    ok = std.mem.eql(u8, std.mem.trim(u8, av, " \t\r\n"), alignment);
                    alloc.free(av);
                }
            } else if (std.mem.eql(u8, an, "style")) {
                const style_obj = getPropCStr(ctx, node, "style");
                if (jsIsObj(style_obj)) {
                    const slen = getPropInt(ctx, style_obj, "length", 0);
                    const ta = getPropCStr(ctx, style_obj, "textAlign");
                    if (ts := valueToLowerSlice(ctx, ta, alloc)) {
                        ok = (slen == 1) && std.mem.eql(u8, std.mem.trim(u8, ts, " \t\r\n"), alignment);
                        alloc.free(ts);
                    }
                    JS_FreeValue(ctx, ta);
                }
                JS_FreeValue(ctx, style_obj);
            }
            alloc.free(an);
        }
        JS_FreeValue(ctx, aname_v);
        JS_FreeValue(ctx, aval_v);
        if (!ok) return false;
    }
    return true;
}

fn performJustify(ctx: *JSContext, doc: JSValue, range: JSValue, alignment: []const u8) {
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    // Resolve start/end boundary nodes as direct children of a common container
    let parent = jsNull();
    let start_idx: i32 = 0;
    let end_idx: i32 = 0;

    if (jsStrictEq(sc, ec) && jsIsObj(sc)) {
        const snt = getPropInt(ctx, sc, "nodeType", 0);
        if (snt == 3) {
            // Text node: operate on its parent container around this inline run
            parent = getPropCStr(ctx, sc, "parentNode");
        } else if (snt == 1) {
            parent = JS_DupValue(ctx, sc);
            start_idx = so;
            end_idx = if (eo > so) eo else so + 1;
        }
    } else {
        let anc = getPropCStr(ctx, range, "commonAncestorContainer");
        if (!jsIsObj(anc)) {
            JS_FreeValue(ctx, anc);
            anc = if (jsIsObj(sc)) getPropCStr(ctx, sc, "parentNode") else jsNull();
        }
        parent = anc;
    }
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;

    // If parent itself is not a block container (e.g. inside <span>/<b>), walk up
    while (jsIsObj(parent)) {
        if (getPropInt(ctx, parent, "nodeType", 0) != 1) break;
        if (isBlockNodeForEditing(ctx, parent)) break;
        const p2 = getPropCStr(ctx, parent, "parentNode");
        if (!jsIsObj(p2) || !isNodeEditable(ctx, p2)) {
            JS_FreeValue(ctx, p2);
            break;
        }
        JS_FreeValue(ctx, parent);
        parent = p2;
    }

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, parent, &kids);
    if (kids.items.len == 0) return;

    // Find range [start_idx, end_idx) of children overlapping the selection
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 3) {
        let found_i: i32 = -1;
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            if (jsStrictEq(kids.items[i], sc)) {
                found_i = @as(i32, @intCast(i));
                break;
            }
        }
        if (found_i < 0) return;
        start_idx = found_i;
        end_idx = found_i + 1;
    } else if (!jsStrictEq(sc, ec)) {
        start_idx = 0;
        end_idx = @as(i32, @intCast(kids.items.len));
    }

    const klen = @as(i32, @intCast(kids.items.len));
    if (start_idx < 0) start_idx = 0;
    if (start_idx >= klen) start_idx = klen - 1;
    if (end_idx <= start_idx) end_idx = start_idx + 1;
    if (end_idx > klen) end_idx = klen;

    // Block-extend: if start_idx points at an inline node, expand left/right to adjacent inline nodes
    const s_node = kids.items[@as(usize, @intCast(start_idx))];
    if (!isBlockNodeForEditing(ctx, s_node)) {
        while (start_idx > 0) {
            const prev_n = kids.items[@as(usize, @intCast(start_idx - 1))];
            if (isBlockNodeForEditing(ctx, prev_n)) break;
            start_idx -= 1;
        }
    }
    const e_node = kids.items[@as(usize, @intCast(end_idx - 1))];
    if (!isBlockNodeForEditing(ctx, e_node)) {
        while (end_idx < klen) {
            const next_n = kids.items[@as(usize, @intCast(end_idx))];
            if (isBlockNodeForEditing(ctx, next_n)) break;
            end_idx += 1;
        }
    }

    // Pass 1: strip existing align/style.text-align/center within selected nodes
    let si: i32 = start_idx;
    while (si < end_idx) : (si += 1) {
        stripAlignmentFromSubtree(ctx, kids.items[@as(usize, @intCast(si))]);
    }

    // Re-collect children after possible unwraps
    freeJSValueList(ctx, &kids);
    kids = std.ArrayListUnmanaged(JSValue).empty;
    collectNodeChildren(ctx, parent, &kids);
    if (kids.items.len == 0) return;

    // Clamp range to new child list
    const nklen = @as(i32, @intCast(kids.items.len));
    if (start_idx >= nklen) return;
    if (end_idx > nklen) end_idx = nklen;

    // Pass 2: wrap contiguous editable allowed children whose alignment != target
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ins_fn);
    if (!JS_IsFunction(ctx, ce_fn) || !JS_IsFunction(ctx, ins_fn)) return;

    let style_buf: [64]u8 = undefined;
    const style_str = std.fmt.bufPrint(&style_buf, "text-align: {s}", .{alignment}) catch "text-align: left";

    let idx: i32 = start_idx;
    while (idx < end_idx) {
        const ch = kids.items[@as(usize, @intCast(idx))];
        if (!isNodeEditable(ctx, ch) || !isAllowedChildOfDiv(ctx, ch) || std.mem.eql(u8, getNodeAlignmentValue(ctx, ch), alignment)) {
            idx += 1;
            continue;
        }
        let run_end = idx + 1;
        while (run_end < end_idx) {
            const nxt = kids.items[@as(usize, @intCast(run_end))];
            if (!isNodeEditable(ctx, nxt) || !isAllowedChildOfDiv(ctx, nxt) || std.mem.eql(u8, getNodeAlignmentValue(ctx, nxt), alignment)) {
                break;
            }
            run_end += 1;
        }

        // Reuse previous sibling if it's already a matching align-only div
        let reused_div = jsNull();
        const prev_sib = getPropCStr(ctx, ch, "previousSibling");
        if (jsIsObj(prev_sib) && isDivWithOnlyAlign(ctx, prev_sib, alignment)) {
            reused_div = prev_sib;
        } else {
            JS_FreeValue(ctx, prev_sib);
        }

        let wrapper = reused_div;
        const is_new = !jsIsObj(wrapper);
        if (is_new) {
            const div_tag = jsNewString(ctx, "div");
            let ce_args: [1]JSValue = [div_tag];
            wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ce_args[0])) };
            JS_FreeValue(ctx, div_tag);
            if (jsIsException(wrapper)) {
                * = JS_GetException(ctx);
                break;
            }
            callSetAttribute(ctx, wrapper, "style", style_str);
            let ins_args: [2]JSValue = [wrapper, ch];
            const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ins_args[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
        }

        const app_fn = getPropCStr(ctx, wrapper, "appendChild");
        if (JS_IsFunction(ctx, app_fn)) {
            let ri = idx;
            while (ri < run_end) : (ri += 1) {
                const move_n = kids.items[@as(usize, @intCast(ri))];
                let aa: [1]JSValue = [move_n];
                const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
            }
        }
        JS_FreeValue(ctx, app_fn);
        JS_FreeValue(ctx, wrapper);

        idx = run_end;
    }
}

fn performUnlink(ctx: *JSContext, range: JSValue) {
    const alloc = std.heap.c_allocator;
    let anchors = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &anchors);

    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);

    collectAnchorAncestors(ctx, sc, &anchors);
    collectAnchorAncestors(ctx, ec, &anchors);

    let texts = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    let i: usize = 0;
    while (i < texts.items.len) : (i += 1) {
        collectAnchorAncestors(ctx, texts.items[i], &anchors);
    }

    let j: usize = 0;
    while (j < anchors.items.len) : (j += 1) {
        const a = anchors.items[j];
        const parent = getPropCStr(ctx, a, "parentNode");
        if (!jsIsObj(parent)) {
            JS_FreeValue(ctx, parent);
            continue;
        }
        const attrs = getPropCStr(ctx, a, "attributes");
        const attrs_len = getPropInt(ctx, attrs, "length", 0);
        let only_href = true;
        if (jsIsObj(attrs)) {
            let k: i32 = 0;
            while (k < attrs_len) : (k += 1) {
                const at = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(k)));
                const aname = getPropCStr(ctx, at, "name");
                JS_FreeValue(ctx, at);
                let is_href = false;
                if (s := valueToLowerSlice(ctx, aname, alloc)) {
                    is_href = std.mem.eql(u8, s, "href");
                    alloc.free(s);
                }
                JS_FreeValue(ctx, aname);
                if (!is_href) {
                    only_href = false;
                    break;
                }
            }
        }
        JS_FreeValue(ctx, attrs);

        if (only_href) {
            const ins_fn = getPropCStr(ctx, parent, "insertBefore");
            const rem_fn = getPropCStr(ctx, parent, "removeChild");
            if (JS_IsFunction(ctx, ins_fn)) {
                while (true) {
                    const fc = getPropCStr(ctx, a, "firstChild");
                    if (!jsIsObj(fc)) {
                        JS_FreeValue(ctx, fc);
                        break;
                    }
                    let ins_args: [2]JSValue = [fc, a];
                    const r = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ins_args[0])) };
                    if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
                    JS_FreeValue(ctx, fc);
                }
            }
            if (JS_IsFunction(ctx, rem_fn)) {
                let rem_args: [1]JSValue = [a];
                const r = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&rem_args[0])) };
                if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, ins_fn);
            JS_FreeValue(ctx, rem_fn);
        } else {
            const rem_attr = getPropCStr(ctx, a, "removeAttribute");
            if (JS_IsFunction(ctx, rem_attr)) {
                const href_s = jsNewString(ctx, "href");
                let ra_args: [1]JSValue = [href_s];
                const r = unsafe { JS_Call(ctx, rem_attr, a, 1, @ptrCast(&ra_args[0])) };
                if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, href_s);
            }
            JS_FreeValue(ctx, rem_attr);
        }
        JS_FreeValue(ctx, parent);
    }
}

fn getDocForEditing(ctx: *JSContext, this_val: JSValue): JSValue {
    const this_ce = getPropCStr(ctx, this_val, "createElement");
    const has_this_ce = JS_IsFunction(ctx, this_ce);
    JS_FreeValue(ctx, this_ce);
    if (jsIsObj(this_val) && has_this_ce) {
        return JS_DupValue(ctx, this_val);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    return getPropCStr(ctx, g, "document");
}

fn isFormattableBlockTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "address") ||
        std.mem.eql(u8, tag, "article") ||
        std.mem.eql(u8, tag, "aside") ||
        std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "dd") ||
        std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "dl") ||
        std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "footer") ||
        std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "header") ||
        std.mem.eql(u8, tag, "hgroup") ||
        std.mem.eql(u8, tag, "main") ||
        std.mem.eql(u8, tag, "nav") ||
        std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "section");
}

fn getEditingHost(ctx: *JSContext, node: JSValue): JSValue {
    if (!jsIsObj(node)) return jsNull();
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    let host = jsNull();
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        if (!isNodeEditable(ctx, cur)) break;
        JS_FreeValue(ctx, host);
        host = JS_DupValue(ctx, cur);
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return host;
}

fn canHostContainBlock(host_tag: []const u8): bool {
    if (std.mem.eql(u8, host_tag, "span") ||
        std.mem.eql(u8, host_tag, "a") ||
        std.mem.eql(u8, host_tag, "b") ||
        std.mem.eql(u8, host_tag, "i") ||
        std.mem.eql(u8, host_tag, "u") ||
        std.mem.eql(u8, host_tag, "s") ||
        std.mem.eql(u8, host_tag, "em") ||
        std.mem.eql(u8, host_tag, "strong") ||
        std.mem.eql(u8, host_tag, "code") ||
        std.mem.eql(u8, host_tag, "small") ||
        std.mem.eql(u8, host_tag, "sub") ||
        std.mem.eql(u8, host_tag, "sup") ||
        std.mem.eql(u8, host_tag, "font") ||
        std.mem.eql(u8, host_tag, "label") ||
        std.mem.eql(u8, host_tag, "p") ||
        std.mem.eql(u8, host_tag, "h1") ||
        std.mem.eql(u8, host_tag, "h2") ||
        std.mem.eql(u8, host_tag, "h3") ||
        std.mem.eql(u8, host_tag, "h4") ||
        std.mem.eql(u8, host_tag, "h5") ||
        std.mem.eql(u8, host_tag, "h6") ||
        std.mem.eql(u8, host_tag, "pre") ||
        std.mem.eql(u8, host_tag, "address"))
    {
        return false;
    }
    return true;
}

fn getNodeFormatBlockValue(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(node)) return null;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const tag = getNodeTagLower(ctx, cur, alloc);
        if (tag.len > 0) {
            if (isFormattableBlockTag(tag)) {
                JS_FreeValue(ctx, cur);
                return tag;
            }
            alloc.free(tag);
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return null;
}

fn getNodeFontNameValue(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(node)) return null;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            const ff = getPropCStr(ctx, style_obj, "fontFamily");
            if (jsToBool(ctx, ff)) {
                if (s := valueToSlice(ctx, ff, alloc)) {
                    const trimmed = std.mem.trim(u8, s, " \t\r\n");
                    if (trimmed.len > 0) {
                        const out = alloc.dupe(u8, trimmed) catch null;
                        alloc.free(s);
                        JS_FreeValue(ctx, ff);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return out;
                    }
                    alloc.free(s);
                }
            }
            JS_FreeValue(ctx, ff);
        }
        JS_FreeValue(ctx, style_obj);

        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "font")) {
            if (face := callGetAttributeLower(ctx, cur, "face", alloc)) {
                if (face.len > 0) {
                    if (tag.len > 0) alloc.free(tag);
                    JS_FreeValue(ctx, cur);
                    return face;
                }
                alloc.free(face);
            }
        } else if (std.mem.eql(u8, tag, "tt") || std.mem.eql(u8, tag, "code") ||
            std.mem.eql(u8, tag, "kbd") || std.mem.eql(u8, tag, "samp") ||
            std.mem.eql(u8, tag, "pre"))
        {
            if (tag.len > 0) alloc.free(tag);
            JS_FreeValue(ctx, cur);
            return alloc.dupe(u8, "monospace") catch null;
        }
        if (tag.len > 0) alloc.free(tag);

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return alloc.dupe(u8, "serif") catch null;
}

fn mapCssFontSizeToLegacyCode(raw: []const u8): u8 {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (std.mem.eql(u8, trimmed, "xx-small") || std.mem.eql(u8, trimmed, "x-small")) return 1;
    if (std.mem.eql(u8, trimmed, "small")) return 2;
    if (std.mem.eql(u8, trimmed, "medium")) return 3;
    if (std.mem.eql(u8, trimmed, "large")) return 4;
    if (std.mem.eql(u8, trimmed, "x-large")) return 5;
    if (std.mem.eql(u8, trimmed, "xx-large")) return 6;
    if (std.mem.eql(u8, trimmed, "xxx-large")) return 7;
    if (std.mem.endsWith(u8, trimmed, "px")) {
        const num_s = trimmed[0 .. trimmed.len - 2];
        const px = std.fmt.parseFloat(f64, num_s) catch return 0;
        if (px <= 10.5) return 1;
        if (px <= 13.5) return 2;
        if (px <= 16.5) return 3;
        if (px <= 18.5) return 4;
        if (px <= 24.5) return 5;
        if (px <= 32.5) return 6;
        return 7;
    }
    return 0;
}

fn legacyFontSizeCodeToStr(code: u8): []const u8 {
    if (code == 1) return "1";
    if (code == 2) return "2";
    if (code == 3) return "3";
    if (code == 4) return "4";
    if (code == 5) return "5";
    if (code == 6) return "6";
    if (code == 7) return "7";
    return "3";
}

fn getNodeFontSizeValue(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): []const u8 {
    if (!jsIsObj(node)) return "3";
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            const fs = getPropCStr(ctx, style_obj, "fontSize");
            if (jsToBool(ctx, fs)) {
                if (s := valueToLowerSlice(ctx, fs, alloc)) {
                    const code = mapCssFontSizeToLegacyCode(s);
                    alloc.free(s);
                    if (code > 0) {
                        JS_FreeValue(ctx, fs);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return legacyFontSizeCodeToStr(code);
                    }
                }
            }
            JS_FreeValue(ctx, fs);
        }
        JS_FreeValue(ctx, style_obj);

        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "font")) {
            if (sz := callGetAttributeLower(ctx, cur, "size", alloc)) {
                const trimmed = std.mem.trim(u8, sz, " \t\r\n");
                let code: u8 = 0;
                if (std.mem.eql(u8, trimmed, "1")) code = 1;
                else if (std.mem.eql(u8, trimmed, "2")) code = 2;
                else if (std.mem.eql(u8, trimmed, "3")) code = 3;
                else if (std.mem.eql(u8, trimmed, "4")) code = 4;
                else if (std.mem.eql(u8, trimmed, "5")) code = 5;
                else if (std.mem.eql(u8, trimmed, "6")) code = 6;
                else if (std.mem.eql(u8, trimmed, "7")) code = 7;
                alloc.free(sz);
                if (code > 0) {
                    alloc.free(tag);
                    JS_FreeValue(ctx, cur);
                    return legacyFontSizeCodeToStr(code);
                }
            }
        } else if (std.mem.eql(u8, tag, "big")) {
            alloc.free(tag);
            JS_FreeValue(ctx, cur);
            return "4";
        } else if (std.mem.eql(u8, tag, "small")) {
            alloc.free(tag);
            JS_FreeValue(ctx, cur);
            return "2";
        }
        if (tag.len > 0) alloc.free(tag);

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return "3";
}

fn getNodeColorValue(ctx: *JSContext, node: JSValue, is_bg: bool, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(node)) {
        return alloc.dupe(u8, if (is_bg) "rgba(0, 0, 0, 0)" else "rgb(0, 0, 0)") catch null;
    }
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            const cv = if (is_bg) getPropCStr(ctx, style_obj, "backgroundColor") else getPropCStr(ctx, style_obj, "color");
            if (jsToBool(ctx, cv)) {
                if (s := valueToLowerSlice(ctx, cv, alloc)) {
                    const trimmed = std.mem.trim(u8, s, " \t\r\n");
                    if (trimmed.len > 0 && !std.mem.eql(u8, trimmed, "transparent") && !std.mem.eql(u8, trimmed, "rgba(0, 0, 0, 0)")) {
                        const out = alloc.dupe(u8, trimmed) catch null;
                        alloc.free(s);
                        JS_FreeValue(ctx, cv);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return out;
                    }
                    alloc.free(s);
                }
            }
            JS_FreeValue(ctx, cv);
        }
        JS_FreeValue(ctx, style_obj);

        if (!is_bg) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            if (std.mem.eql(u8, tag, "font")) {
                if (fc := callGetAttributeLower(ctx, cur, "color", alloc)) {
                    if (fc.len > 0) {
                        alloc.free(tag);
                        JS_FreeValue(ctx, cur);
                        return fc;
                    }
                    alloc.free(fc);
                }
            }
            if (tag.len > 0) alloc.free(tag);
        }

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return alloc.dupe(u8, if (is_bg) "rgba(0, 0, 0, 0)" else "rgb(0, 0, 0)") catch null;
}

fn isStyleTagForCmd(tag: []const u8, cmd: []const u8): bool {
    if (std.mem.eql(u8, cmd, "bold")) return std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong");
    if (std.mem.eql(u8, cmd, "italic")) return std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em");
    if (std.mem.eql(u8, cmd, "underline")) return std.mem.eql(u8, tag, "u");
    if (std.mem.eql(u8, cmd, "strikethrough")) return std.mem.eql(u8, tag, "s") || std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "del");
    if (std.mem.eql(u8, cmd, "subscript")) return std.mem.eql(u8, tag, "sub");
    if (std.mem.eql(u8, cmd, "superscript")) return std.mem.eql(u8, tag, "sup");
    return false;
}

fn unwrapStyleAncestorForNode(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8) {
    if (!jsIsObj(node)) return;
    const alloc = std.heap.c_allocator;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    let cur = getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const next = getPropCStr(ctx, cur, "parentNode");
        const tag = getNodeTagLower(ctx, cur, alloc);
        const matches_tag = isStyleTagForCmd(tag, cmd);
        if (tag.len > 0) alloc.free(tag);
        if (matches_tag) {
            const fc = getPropCStr(ctx, cur, "firstChild");
            const lc = getPropCStr(ctx, cur, "lastChild");
            const single_child = jsIsObj(fc) && jsIsObj(lc) && jsStrictEq(fc, lc);
            JS_FreeValue(ctx, fc);
            JS_FreeValue(ctx, lc);
            if (single_child) {
                unwrapPreservingChildren(ctx, cur);
            } else {
                // Split cur around node if node is a direct child of cur
                const n_parent = getPropCStr(ctx, node, "parentNode");
                const is_direct = jsIsObj(n_parent) && jsStrictEq(n_parent, cur);
                JS_FreeValue(ctx, n_parent);
                if (is_direct && jsIsObj(next)) {
                    const ce_fn = getPropCStr(ctx, doc, "createElement");
                    const ins_p = getPropCStr(ctx, next, "insertBefore");
                    const rem_p = getPropCStr(ctx, next, "removeChild");
                    const cur_tag = getNodeTagLower(ctx, cur, alloc);
                    if (JS_IsFunction(ctx, ce_fn) && JS_IsFunction(ctx, ins_p) && cur_tag.len > 0) {
                        // Collect preceding siblings of node inside cur
                        let before_kids = std.ArrayListUnmanaged(JSValue).empty;
                        defer freeJSValueList(ctx, &before_kids);
                        let k = getPropCStr(ctx, cur, "firstChild");
                        while (jsIsObj(k) && !jsStrictEq(k, node)) {
                            before_kids.append(alloc, JS_DupValue(ctx, k)) catch {};
                            const nk = getPropCStr(ctx, k, "nextSibling");
                            JS_FreeValue(ctx, k);
                            k = nk;
                        }
                        JS_FreeValue(ctx, k);
                        if (before_kids.items.len > 0) {
                            const tj = jsNewString(ctx, cur_tag);
                            let ca: [1]JSValue = [tj];
                            const left_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                            JS_FreeValue(ctx, tj);
                            if (!jsIsException(left_clone)) {
                                const app_l = getPropCStr(ctx, left_clone, "appendChild");
                                if (JS_IsFunction(ctx, app_l)) {
                                    let bi: usize = 0;
                                    while (bi < before_kids.items.len) : (bi += 1) {
                                        let aa: [1]JSValue = [before_kids.items[bi]];
                                        const ar = unsafe { JS_Call(ctx, app_l, left_clone, 1, @ptrCast(&aa[0])) };
                                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                    }
                                }
                                JS_FreeValue(ctx, app_l);
                                let ia: [2]JSValue = [left_clone, cur];
                                const ir = unsafe { JS_Call(ctx, ins_p, next, 2, @ptrCast(&ia[0])) };
                                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                JS_FreeValue(ctx, left_clone);
                            } else {
                                * = JS_GetException(ctx);
                            }
                        }
                        // Move node before cur
                        let ia2: [2]JSValue = [node, cur];
                        const ir2 = unsafe { JS_Call(ctx, ins_p, next, 2, @ptrCast(&ia2[0])) };
                        if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                        // If cur now has no children, remove cur
                        const rem_fc = getPropCStr(ctx, cur, "firstChild");
                        const is_empty = !jsIsObj(rem_fc);
                        JS_FreeValue(ctx, rem_fc);
                        if (is_empty && JS_IsFunction(ctx, rem_p)) {
                            let ra: [1]JSValue = [cur];
                            const rr = unsafe { JS_Call(ctx, rem_p, next, 1, @ptrCast(&ra[0])) };
                            if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                        }
                    }
                    if (cur_tag.len > 0) alloc.free(cur_tag);
                    JS_FreeValue(ctx, ce_fn);
                    JS_FreeValue(ctx, ins_p);
                    JS_FreeValue(ctx, rem_p);
                } else {
                    unwrapPreservingChildren(ctx, cur);
                }
            }
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
}

fn performCreateLink(ctx: *JSContext, doc: JSValue, range: JSValue, href_val: []const u8): bool {
    if (href_val.len == 0) return false;
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    if (jsStrictEq(sc, ec) && so == eo) return true;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ct_fn = getPropCStr(ctx, doc, "createTextNode");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ct_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    // Case A: Single text node selection
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 3 && eo > so) {
        // Check if already inside an <a>
        let anc = getPropCStr(ctx, sc, "parentNode");
        while (jsIsObj(anc)) {
            if (getPropInt(ctx, anc, "nodeType", 0) == 1) {
                const tag = getNodeTagLower(ctx, anc, alloc);
                const is_a = std.mem.eql(u8, tag, "a");
                if (tag.len > 0) alloc.free(tag);
                if (is_a) {
                    callSetAttribute(ctx, anc, "href", href_val);
                    JS_FreeValue(ctx, anc);
                    return true;
                }
            }
            const next = getPropCStr(ctx, anc, "parentNode");
            JS_FreeValue(ctx, anc);
            anc = next;
        }
        JS_FreeValue(ctx, anc);

        const parent = getPropCStr(ctx, sc, "parentNode");
        defer JS_FreeValue(ctx, parent);
        const data_v = getPropCStr(ctx, sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) alloc.free(full_s);

        const flen = @as(i32, @intCast(full_s.len));
        const c_so = if (so < 0) @as(i32, 0) else if (so > flen) flen else so;
        const c_eo = if (eo < c_so) c_so else if (eo > flen) flen else eo;
        if (c_eo > c_so && jsIsObj(parent)) {
            const u_so = @as(usize, @intCast(c_so));
            const u_eo = @as(usize, @intCast(c_eo));
            const before = full_s[0..u_so];
            const selected = full_s[u_so..u_eo];
            const after = full_s[u_eo..full_s.len];

            const a_tag = jsNewString(ctx, "a");
            let ca: [1]JSValue = [a_tag];
            const a_elem = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, a_tag);
            if (jsIsException(a_elem)) {
                * = JS_GetException(ctx);
                return false;
            }
            defer JS_FreeValue(ctx, a_elem);
            callSetAttribute(ctx, a_elem, "href", href_val);
            unsafe { * = JS_SetPropertyStr(ctx, a_elem, "textContent", jsNewString(ctx, selected)); }

            const ins_fn = getPropCStr(ctx, parent, "insertBefore");
            const rem_fn = getPropCStr(ctx, parent, "removeChild");
            defer JS_FreeValue(ctx, ins_fn);
            defer JS_FreeValue(ctx, rem_fn);

            if (before.len > 0 && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                const bj = jsNewString(ctx, before);
                let ba: [1]JSValue = [bj];
                const bn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ba[0])) };
                JS_FreeValue(ctx, bj);
                if (!jsIsException(bn)) {
                    let ia: [2]JSValue = [bn, sc];
                    const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                    JS_FreeValue(ctx, bn);
                } else * = JS_GetException(ctx);
            }
            if (JS_IsFunction(ctx, ins_fn)) {
                let ia2: [2]JSValue = [a_elem, sc];
                const ir2 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia2[0])) };
                if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
            }
            if (after.len > 0 && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                const aj = jsNewString(ctx, after);
                let aa: [1]JSValue = [aj];
                const an = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&aa[0])) };
                JS_FreeValue(ctx, aj);
                if (!jsIsException(an)) {
                    let ia3: [2]JSValue = [an, sc];
                    const ir3 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia3[0])) };
                    if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                    JS_FreeValue(ctx, an);
                } else * = JS_GetException(ctx);
            }
            if (JS_IsFunction(ctx, rem_fn)) {
                let ra: [1]JSValue = [sc];
                const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
            }
            const fc = getPropCStr(ctx, a_elem, "firstChild");
            defer JS_FreeValue(ctx, fc);
            if (jsIsObj(fc)) {
                const ss_fn = getPropCStr(ctx, range, "setStart");
                const se_fn = getPropCStr(ctx, range, "setEnd");
                defer JS_FreeValue(ctx, ss_fn);
                defer JS_FreeValue(ctx, se_fn);
                if (JS_IsFunction(ctx, ss_fn)) {
                    let sa: [2]JSValue = [fc, jsInt(0)];
                    const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&sa[0])) };
                    if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
                }
                if (JS_IsFunction(ctx, se_fn)) {
                    let ea: [2]JSValue = [fc, jsInt(@as(i32, @intCast(selected.len)))];
                    const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&ea[0])) };
                    if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
                }
            }
            return true;
        }
    }

    // Case B: Element container selecting direct children (e.g. {<img ...>})
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        let kids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, sc, &kids);
        const u_so = @as(usize, @intCast(if (so < 0) @as(i32, 0) else so));
        const u_eo = @min(@as(usize, @intCast(eo)), kids.items.len);
        if (u_eo > u_so) {
            let has_block = false;
            let k: usize = u_so;
            while (k < u_eo) : (k += 1) {
                const kn = kids.items[k];
                if (getPropInt(ctx, kn, "nodeType", 0) == 1) {
                    const ktag = getNodeTagLower(ctx, kn, alloc);
                    const is_img = std.mem.eql(u8, ktag, "img");
                    const is_blk = !is_img && isBlockTagForAlign(ktag);
                    if (ktag.len > 0) alloc.free(ktag);
                    if (is_blk) {
                        has_block = true;
                        break;
                    }
                }
            }
            if (!has_block) {
                const a_tag = jsNewString(ctx, "a");
                let ca: [1]JSValue = [a_tag];
                const a_elem = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                JS_FreeValue(ctx, a_tag);
                if (!jsIsException(a_elem)) {
                    defer JS_FreeValue(ctx, a_elem);
                    callSetAttribute(ctx, a_elem, "href", href_val);
                    const ins_fn = getPropCStr(ctx, sc, "insertBefore");
                    const app_fn = getPropCStr(ctx, a_elem, "appendChild");
                    defer JS_FreeValue(ctx, ins_fn);
                    defer JS_FreeValue(ctx, app_fn);
                    if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                        let ia: [2]JSValue = [a_elem, kids.items[u_so]];
                        const ir = unsafe { JS_Call(ctx, ins_fn, sc, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        let m: usize = u_so;
                        while (m < u_eo) : (m += 1) {
                            let aa: [1]JSValue = [kids.items[m]];
                            const ar = unsafe { JS_Call(ctx, app_fn, a_elem, 1, @ptrCast(&aa[0])) };
                            if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                        }
                        return true;
                    }
                } else {
                    * = JS_GetException(ctx);
                }
            }
        }
    }

    // Case C: Multi-node range -> wrap editable text nodes
    let texts = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    let i: usize = 0;
    while (i < texts.items.len) : (i += 1) {
        const t = texts.items[i];
        if (!isNodeEditable(ctx, t)) continue;
        const t_parent = getPropCStr(ctx, t, "parentNode");
        if (jsIsObj(t_parent)) {
            const ptag = getNodeTagLower(ctx, t_parent, alloc);
            const already_a = std.mem.eql(u8, ptag, "a");
            if (ptag.len > 0) alloc.free(ptag);
            if (already_a) {
                callSetAttribute(ctx, t_parent, "href", href_val);
            } else {
                const a_tag = jsNewString(ctx, "a");
                let ca: [1]JSValue = [a_tag];
                const a_elem = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                JS_FreeValue(ctx, a_tag);
                if (!jsIsException(a_elem)) {
                    callSetAttribute(ctx, a_elem, "href", href_val);
                    const ins_fn = getPropCStr(ctx, t_parent, "insertBefore");
                    const app_fn = getPropCStr(ctx, a_elem, "appendChild");
                    if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                        let ia: [2]JSValue = [a_elem, t];
                        const ir = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        let aa: [1]JSValue = [t];
                        const ar = unsafe { JS_Call(ctx, app_fn, a_elem, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                    }
                    JS_FreeValue(ctx, ins_fn);
                    JS_FreeValue(ctx, app_fn);
                    JS_FreeValue(ctx, a_elem);
                } else {
                    * = JS_GetException(ctx);
                }
            }
        }
        JS_FreeValue(ctx, t_parent);
    }
    return true;
}

fn performFormatBlock(ctx: *JSContext, doc: JSValue, range: JSValue, raw_val: []const u8): bool {
    const alloc = std.heap.c_allocator;
    let target = raw_val;
    if (target.len >= 2 && target[0] == '<' && target[target.len - 1] == '>') {
        target = target[1 .. target.len - 1];
    }
    if (!isFormattableBlockTag(target)) return false;

    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) return false;

    const host_tag = getNodeTagLower(ctx, host, alloc);
    const can_contain = canHostContainBlock(host_tag);
    if (host_tag.len > 0) alloc.free(host_tag);
    if (!can_contain) return false;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    // Look for an existing formattable block ancestor strictly inside editing host
    const nt = getPropInt(ctx, sc, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, sc) else getPropCStr(ctx, sc, "parentNode");
    let existing_block = jsNull();
    let direct_block_span = jsNull();
    while (jsIsObj(cur)) {
        if (jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const tag = getNodeTagLower(ctx, cur, alloc);
        const is_fb = isFormattableBlockTag(tag);
        if (tag.len > 0) alloc.free(tag);
        if (is_fb) {
            existing_block = JS_DupValue(ctx, cur);
            break;
        }
        // Check if cur is a direct child of host with display:block
        const p = getPropCStr(ctx, cur, "parentNode");
        const is_host_child = jsIsObj(p) && jsStrictEq(p, host);
        JS_FreeValue(ctx, p);
        if (is_host_child && !jsIsObj(direct_block_span)) {
            const st = getPropCStr(ctx, cur, "style");
            if (jsIsObj(st)) {
                const disp = getPropCStr(ctx, st, "display");
                if (jsToBool(ctx, disp)) {
                    if (ds := valueToLowerSlice(ctx, disp, alloc)) {
                        if (std.mem.eql(u8, ds, "block")) {
                            direct_block_span = JS_DupValue(ctx, cur);
                        }
                        alloc.free(ds);
                    }
                }
                JS_FreeValue(ctx, disp);
            }
            JS_FreeValue(ctx, st);
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    defer JS_FreeValue(ctx, existing_block);
    defer JS_FreeValue(ctx, direct_block_span);

    const tj = jsNewString(ctx, target);
    let ca: [1]JSValue = [tj];
    const new_blk = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, tj);
    if (jsIsException(new_blk)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, new_blk);

    if (jsIsObj(existing_block)) {
        const parent = getPropCStr(ctx, existing_block, "parentNode");
        defer JS_FreeValue(ctx, parent);
        if (!jsIsObj(parent)) return false;
        // Preserve style attribute if present
        if (st_attr := callGetAttributeLower(ctx, existing_block, "style", alloc)) {
            if (st_attr.len > 0) callSetAttribute(ctx, new_blk, "style", st_attr);
            alloc.free(st_attr);
        }
        const ins_fn = getPropCStr(ctx, parent, "insertBefore");
        const rem_fn = getPropCStr(ctx, parent, "removeChild");
        const app_fn = getPropCStr(ctx, new_blk, "appendChild");
        defer JS_FreeValue(ctx, ins_fn);
        defer JS_FreeValue(ctx, rem_fn);
        defer JS_FreeValue(ctx, app_fn);
        if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
            let ia: [2]JSValue = [new_blk, existing_block];
            const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            while (true) {
                const fc = getPropCStr(ctx, existing_block, "firstChild");
                if (!jsIsObj(fc)) {
                    JS_FreeValue(ctx, fc);
                    break;
                }
                let aa: [1]JSValue = [fc];
                const ar = unsafe { JS_Call(ctx, app_fn, new_blk, 1, @ptrCast(&aa[0])) };
                if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                JS_FreeValue(ctx, fc);
            }
            if (JS_IsFunction(ctx, rem_fn)) {
                let ra: [1]JSValue = [existing_block];
                const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
            }
            return true;
        }
        return false;
    }

    if (jsIsObj(direct_block_span)) {
        const ins_fn = getPropCStr(ctx, host, "insertBefore");
        const app_fn = getPropCStr(ctx, new_blk, "appendChild");
        defer JS_FreeValue(ctx, ins_fn);
        defer JS_FreeValue(ctx, app_fn);
        if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
            let ia: [2]JSValue = [new_blk, direct_block_span];
            const ir = unsafe { JS_Call(ctx, ins_fn, host, 2, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            let aa: [1]JSValue = [direct_block_span];
            const ar = unsafe { JS_Call(ctx, app_fn, new_blk, 1, @ptrCast(&aa[0])) };
            if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
            return true;
        }
        return false;
    }

    // Wrap direct children of host
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, host, &kids);
    if (kids.items.len == 0) return false;

    const ins_fn = getPropCStr(ctx, host, "insertBefore");
    const app_fn = getPropCStr(ctx, new_blk, "appendChild");
    defer JS_FreeValue(ctx, ins_fn);
    defer JS_FreeValue(ctx, app_fn);
    if (!JS_IsFunction(ctx, ins_fn) || !JS_IsFunction(ctx, app_fn)) return false;

    let start_idx: usize = 0;
    let end_idx: usize = kids.items.len;
    if (jsStrictEq(sc, host) && jsStrictEq(ec, host) && eo > so) {
        start_idx = @as(usize, @intCast(if (so < 0) @as(i32, 0) else so));
        end_idx = @min(@as(usize, @intCast(eo)), kids.items.len);
    }
    if (start_idx >= end_idx) return false;

    let ia: [2]JSValue = [new_blk, kids.items[start_idx]];
    const ir = unsafe { JS_Call(ctx, ins_fn, host, 2, @ptrCast(&ia[0])) };
    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
    let m: usize = start_idx;
    while (m < end_idx) : (m += 1) {
        let aa: [1]JSValue = [kids.items[m]];
        const ar = unsafe { JS_Call(ctx, app_fn, new_blk, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
    }
    return true;
}

fn applyInlineValueStyle(ctx: *JSContext, doc: JSValue, range: JSValue, cmd: []const u8, val: []const u8, style_with_css: bool): bool {
    if (val.len == 0) return false;
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    if (jsStrictEq(sc, ec) && so == eo) return true;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ct_fn = getPropCStr(ctx, doc, "createTextNode");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ct_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    const is_bg = std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor");
    const use_span = style_with_css || is_bg;
    const wrap_tag: []const u8 = if (use_span) "span" else "font";

    // Helper closure-like logic: configure wrapper element
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 3 && eo > so) {
        const parent = getPropCStr(ctx, sc, "parentNode");
        defer JS_FreeValue(ctx, parent);
        const data_v = getPropCStr(ctx, sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) alloc.free(full_s);

        const flen = @as(i32, @intCast(full_s.len));
        const c_so = if (so < 0) @as(i32, 0) else if (so > flen) flen else so;
        const c_eo = if (eo < c_so) c_so else if (eo > flen) flen else eo;
        if (c_eo > c_so && jsIsObj(parent)) {
            const u_so = @as(usize, @intCast(c_so));
            const u_eo = @as(usize, @intCast(c_eo));
            const before = full_s[0..u_so];
            const selected = full_s[u_so..u_eo];
            const after = full_s[u_eo..full_s.len];

            const tj = jsNewString(ctx, wrap_tag);
            let ca: [1]JSValue = [tj];
            const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, tj);
            if (jsIsException(wrapper)) {
                * = JS_GetException(ctx);
                return false;
            }
            defer JS_FreeValue(ctx, wrapper);

            if (use_span) {
                const st_obj = getPropCStr(ctx, wrapper, "style");
                if (jsIsObj(st_obj)) {
                    if (std.mem.eql(u8, cmd, "fontname")) {
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontFamily", jsNewString(ctx, val)); }
                    } else if (std.mem.eql(u8, cmd, "fontsize")) {
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, val)); }
                    } else if (std.mem.eql(u8, cmd, "forecolor")) {
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, val)); }
                    } else {
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, val)); }
                    }
                }
                JS_FreeValue(ctx, st_obj);
            } else {
                if (std.mem.eql(u8, cmd, "fontname")) {
                    callSetAttribute(ctx, wrapper, "face", val);
                } else if (std.mem.eql(u8, cmd, "fontsize")) {
                    callSetAttribute(ctx, wrapper, "size", val);
                } else if (std.mem.eql(u8, cmd, "forecolor")) {
                    callSetAttribute(ctx, wrapper, "color", val);
                }
            }
            unsafe { * = JS_SetPropertyStr(ctx, wrapper, "textContent", jsNewString(ctx, selected)); }

            const ins_fn = getPropCStr(ctx, parent, "insertBefore");
            const rem_fn = getPropCStr(ctx, parent, "removeChild");
            defer JS_FreeValue(ctx, ins_fn);
            defer JS_FreeValue(ctx, rem_fn);
            if (before.len > 0 && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                const bj = jsNewString(ctx, before);
                let ba: [1]JSValue = [bj];
                const bn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ba[0])) };
                JS_FreeValue(ctx, bj);
                if (!jsIsException(bn)) {
                    let ia: [2]JSValue = [bn, sc];
                    const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                    JS_FreeValue(ctx, bn);
                } else * = JS_GetException(ctx);
            }
            if (JS_IsFunction(ctx, ins_fn)) {
                let ia2: [2]JSValue = [wrapper, sc];
                const ir2 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia2[0])) };
                if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
            }
            if (after.len > 0 && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                const aj = jsNewString(ctx, after);
                let aa: [1]JSValue = [aj];
                const an = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&aa[0])) };
                JS_FreeValue(ctx, aj);
                if (!jsIsException(an)) {
                    let ia3: [2]JSValue = [an, sc];
                    const ir3 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia3[0])) };
                    if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                    JS_FreeValue(ctx, an);
                } else * = JS_GetException(ctx);
            }
            if (JS_IsFunction(ctx, rem_fn)) {
                let ra: [1]JSValue = [sc];
                const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
            }
            const fc = getPropCStr(ctx, wrapper, "firstChild");
            defer JS_FreeValue(ctx, fc);
            if (jsIsObj(fc)) {
                const ss_fn = getPropCStr(ctx, range, "setStart");
                const se_fn = getPropCStr(ctx, range, "setEnd");
                defer JS_FreeValue(ctx, ss_fn);
                defer JS_FreeValue(ctx, se_fn);
                if (JS_IsFunction(ctx, ss_fn)) {
                    let sa: [2]JSValue = [fc, jsInt(0)];
                    const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&sa[0])) };
                    if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
                }
                if (JS_IsFunction(ctx, se_fn)) {
                    let ea: [2]JSValue = [fc, jsInt(@as(i32, @intCast(selected.len)))];
                    const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&ea[0])) };
                    if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
                }
            }
            return true;
        }
    }

    let texts = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    let i: usize = 0;
    while (i < texts.items.len) : (i += 1) {
        const t = texts.items[i];
        if (!isNodeEditable(ctx, t)) continue;
        const t_parent = getPropCStr(ctx, t, "parentNode");
        if (jsIsObj(t_parent)) {
            const tj = jsNewString(ctx, wrap_tag);
            let ca: [1]JSValue = [tj];
            const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, tj);
            if (!jsIsException(wrapper)) {
                if (use_span) {
                    const st_obj = getPropCStr(ctx, wrapper, "style");
                    if (jsIsObj(st_obj)) {
                        if (std.mem.eql(u8, cmd, "fontname")) {
                            unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontFamily", jsNewString(ctx, val)); }
                        } else if (std.mem.eql(u8, cmd, "fontsize")) {
                            unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, val)); }
                        } else if (std.mem.eql(u8, cmd, "forecolor")) {
                            unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, val)); }
                        } else {
                            unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, val)); }
                        }
                    }
                    JS_FreeValue(ctx, st_obj);
                } else {
                    if (std.mem.eql(u8, cmd, "fontname")) {
                        callSetAttribute(ctx, wrapper, "face", val);
                    } else if (std.mem.eql(u8, cmd, "fontsize")) {
                        callSetAttribute(ctx, wrapper, "size", val);
                    } else if (std.mem.eql(u8, cmd, "forecolor")) {
                        callSetAttribute(ctx, wrapper, "color", val);
                    }
                }
                const ins_fn = getPropCStr(ctx, t_parent, "insertBefore");
                const app_fn = getPropCStr(ctx, wrapper, "appendChild");
                if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                    let ia: [2]JSValue = [wrapper, t];
                    const ir = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia[0])) };
                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                    let aa: [1]JSValue = [t];
                    const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                }
                JS_FreeValue(ctx, ins_fn);
                JS_FreeValue(ctx, app_fn);
                JS_FreeValue(ctx, wrapper);
            } else {
                * = JS_GetException(ctx);
            }
        }
        JS_FreeValue(ctx, t_parent);
    }
    return true;
}

fn callRangeDeleteContents(ctx: *JSContext, range: JSValue) {
    const dc = getPropCStr(ctx, range, "deleteContents");
    defer JS_FreeValue(ctx, dc);
    if (JS_IsFunction(ctx, dc)) {
        let d: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, dc, range, 0, @ptrCast(&d[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    }
}

fn performDeleteOrForwardDelete(ctx: *JSContext, range: JSValue, is_forward: bool): bool {
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    if (!jsStrictEq(sc, ec) || so != eo) {
        callRangeDeleteContents(ctx, range);
        return true;
    }

    if (getPropInt(ctx, sc, "nodeType", 0) == 3) {
        const data_v = getPropCStr(ctx, sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) alloc.free(full_s);
        const flen = @as(i32, @intCast(full_s.len));
        if (!is_forward && so > 0 && so <= flen) {
            const u_so = @as(usize, @intCast(so));
            let buf = std.ArrayListUnmanaged(u8).empty;
            defer buf.deinit(alloc);
            buf.appendSlice(alloc, full_s[0 .. u_so - 1]) catch return true;
            buf.appendSlice(alloc, full_s[u_so..full_s.len]) catch return true;
            unsafe { * = JS_SetPropertyStr(ctx, sc, "data", jsNewString(ctx, buf.items)); }
            const ss_fn = getPropCStr(ctx, range, "setStart");
            const se_fn = getPropCStr(ctx, range, "setEnd");
            defer JS_FreeValue(ctx, ss_fn);
            defer JS_FreeValue(ctx, se_fn);
            if (JS_IsFunction(ctx, ss_fn)) {
                let sa: [2]JSValue = [sc, jsInt(so - 1)];
                const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&sa[0])) };
                if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
            }
            if (JS_IsFunction(ctx, se_fn)) {
                let ea: [2]JSValue = [sc, jsInt(so - 1)];
                const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&ea[0])) };
                if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
            }
        } else if (is_forward && so >= 0 && so < flen) {
            const u_so = @as(usize, @intCast(so));
            let buf = std.ArrayListUnmanaged(u8).empty;
            defer buf.deinit(alloc);
            buf.appendSlice(alloc, full_s[0..u_so]) catch return true;
            buf.appendSlice(alloc, full_s[u_so + 1 .. full_s.len]) catch return true;
            unsafe { * = JS_SetPropertyStr(ctx, sc, "data", jsNewString(ctx, buf.items)); }
        }
    }
    return true;
}

fn performInsertText(ctx: *JSContext, doc: JSValue, range: JSValue, text_val: []const u8): bool {
    const alloc = std.heap.c_allocator;
    const sc0 = getPropCStr(ctx, range, "startContainer");
    const ec0 = getPropCStr(ctx, range, "endContainer");
    const so0 = getPropInt(ctx, range, "startOffset", 0);
    const eo0 = getPropInt(ctx, range, "endOffset", 0);
    const non_collapsed = !jsStrictEq(sc0, ec0) || so0 != eo0;
    JS_FreeValue(ctx, sc0);
    JS_FreeValue(ctx, ec0);
    if (non_collapsed) callRangeDeleteContents(ctx, range);

    const sc = getPropCStr(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, sc);
    const so = getPropInt(ctx, range, "startOffset", 0);

    if (getPropInt(ctx, sc, "nodeType", 0) == 3) {
        const data_v = getPropCStr(ctx, sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) alloc.free(full_s);
        const flen = @as(i32, @intCast(full_s.len));
        const c_so = if (so < 0) @as(i32, 0) else if (so > flen) flen else so;
        const u_so = @as(usize, @intCast(c_so));
        let buf = std.ArrayListUnmanaged(u8).empty;
        defer buf.deinit(alloc);
        buf.appendSlice(alloc, full_s[0..u_so]) catch return true;
        buf.appendSlice(alloc, text_val) catch return true;
        buf.appendSlice(alloc, full_s[u_so..full_s.len]) catch return true;
        unsafe { * = JS_SetPropertyStr(ctx, sc, "data", jsNewString(ctx, buf.items)); }
        const new_off = c_so + @as(i32, @intCast(text_val.len));
        const ss_fn = getPropCStr(ctx, range, "setStart");
        const se_fn = getPropCStr(ctx, range, "setEnd");
        defer JS_FreeValue(ctx, ss_fn);
        defer JS_FreeValue(ctx, se_fn);
        if (JS_IsFunction(ctx, ss_fn)) {
            let sa: [2]JSValue = [sc, jsInt(new_off)];
            const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&sa[0])) };
            if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
        }
        if (JS_IsFunction(ctx, se_fn)) {
            let ea: [2]JSValue = [sc, jsInt(new_off)];
            const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&ea[0])) };
            if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
        }
        return true;
    }

    const ct_fn = getPropCStr(ctx, doc, "createTextNode");
    const in_fn = getPropCStr(ctx, range, "insertNode");
    defer JS_FreeValue(ctx, ct_fn);
    defer JS_FreeValue(ctx, in_fn);
    if (JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, in_fn)) {
        const tj = jsNewString(ctx, text_val);
        let ca: [1]JSValue = [tj];
        const tn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ca[0])) };
        JS_FreeValue(ctx, tj);
        if (!jsIsException(tn)) {
            let ia: [1]JSValue = [tn];
            const ir = unsafe { JS_Call(ctx, in_fn, range, 1, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            const col = getPropCStr(ctx, range, "collapse");
            if (JS_IsFunction(ctx, col)) {
                let fa: [1]JSValue = [jsBool(false)];
                const cr = unsafe { JS_Call(ctx, col, range, 1, @ptrCast(&fa[0])) };
                if (jsIsException(cr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, cr);
            }
            JS_FreeValue(ctx, col);
            JS_FreeValue(ctx, tn);
        } else {
            * = JS_GetException(ctx);
        }
    }
    return true;
}

fn performInsertNodeAtRange(ctx: *JSContext, range: JSValue, new_node: JSValue) {
    callRangeDeleteContents(ctx, range);
    const in_fn = getPropCStr(ctx, range, "insertNode");
    defer JS_FreeValue(ctx, in_fn);
    if (JS_IsFunction(ctx, in_fn)) {
        let ia: [1]JSValue = [new_node];
        const ir = unsafe { JS_Call(ctx, in_fn, range, 1, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
    }
    const sa_fn = getPropCStr(ctx, range, "setStartAfter");
    const col = getPropCStr(ctx, range, "collapse");
    defer JS_FreeValue(ctx, sa_fn);
    defer JS_FreeValue(ctx, col);
    if (JS_IsFunction(ctx, sa_fn)) {
        let a: [1]JSValue = [new_node];
        const r = unsafe { JS_Call(ctx, sa_fn, range, 1, @ptrCast(&a[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    }
    if (JS_IsFunction(ctx, col)) {
        let a: [1]JSValue = [jsBool(true)];
        const r = unsafe { JS_Call(ctx, col, range, 1, @ptrCast(&a[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    }
}

fn performInsertHtml(ctx: *JSContext, doc: JSValue, range: JSValue, html_val: []const u8): bool {
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;
    callRangeDeleteContents(ctx, range);

    const dj = jsNewString(ctx, "div");
    let ca: [1]JSValue = [dj];
    const tmp = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, dj);
    if (jsIsException(tmp)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tmp);
    unsafe { * = JS_SetPropertyStr(ctx, tmp, "innerHTML", jsNewString(ctx, html_val)); }

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, tmp, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        performInsertNodeAtRange(ctx, range, kids.items[i]);
    }
    return true;
}

@c fn qjs_edit_query_command_supported(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    if (jsIsUndefined(arg0) || jsIsNull(arg0) || !jsToBool(ctx, arg0)) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const cmd = valueToLowerSlice(ctx, arg0, alloc) orelse return jsBool(false);
    defer alloc.free(cmd);
    return jsBool(isSupportedEditingCommand(cmd));
}

@c fn qjs_edit_query_command_enabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    if (jsIsUndefined(arg0) || jsIsNull(arg0) || !jsToBool(ctx, arg0)) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const cmd = valueToLowerSlice(ctx, arg0, alloc) orelse return jsBool(false);
    defer alloc.free(cmd);

    if (!isSupportedEditingCommand(cmd)) return jsBool(false);
    if (std.mem.eql(u8, cmd, "stylewithcss") || std.mem.eql(u8, cmd, "defaultparagraphseparator")) {
        return jsBool(true);
    }
    const range = getActiveEditingRange(ctx, this_val);
    defer JS_FreeValue(ctx, range);
    if (!jsIsObj(range)) return jsBool(false);
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    return jsBool(isNodeEditable(ctx, sc) && isNodeEditable(ctx, ec));
}

@c fn qjs_edit_query_command_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    let cmd: []u8 = [];
    if (!jsIsUndefined(arg0) && !jsIsNull(arg0) && jsToBool(ctx, arg0)) {
        if (s := valueToLowerSlice(ctx, arg0, alloc)) cmd = s;
    }
    defer if (cmd.len > 0) alloc.free(cmd);

    const st = getEditingStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);

    if (std.mem.eql(u8, cmd, "stylewithcss")) {
        const v = getPropCStr(ctx, st, "styleWithCSS");
        const b = jsToBool(ctx, v);
        JS_FreeValue(ctx, v);
        return jsBool(b);
    }
    if (isStyleCommand(cmd)) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);

        if (texts.items.len == 0) {
            const sc = getPropCStr(ctx, range, "startContainer");
            defer JS_FreeValue(ctx, sc);
            return jsBool(isNodeStyledForCommand(ctx, sc, cmd));
        }
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (!isNodeStyledForCommand(ctx, texts.items[i], cmd)) return jsBool(false);
        }
        return jsBool(true);
    }
    if (isJustifyCommand(cmd)) {
        const target_align = justifyTargetAlign(cmd);
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);

        if (texts.items.len == 0) {
            const sc = getPropCStr(ctx, range, "startContainer");
            defer JS_FreeValue(ctx, sc);
            if (!isNodeEditable(ctx, sc)) return jsBool(false);
            return jsBool(std.mem.eql(u8, getNodeAlignmentValue(ctx, sc), target_align));
        }
        let any_editable = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (!isNodeEditable(ctx, texts.items[i])) continue;
            any_editable = true;
            if (!std.mem.eql(u8, getNodeAlignmentValue(ctx, texts.items[i]), target_align)) {
                return jsBool(false);
            }
        }
        return jsBool(any_editable);
    }
    if (std.mem.eql(u8, cmd, "usecss")) {
        return jsBool(false);
    }
    if (std.mem.eql(u8, cmd, "unlink")) {
        return jsBool(false);
    }
    return jsBool(false);
}

@c fn qjs_edit_query_command_indeterm(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    let cmd: []u8 = [];
    if (!jsIsUndefined(arg0) && !jsIsNull(arg0) && jsToBool(ctx, arg0)) {
        if (s := valueToLowerSlice(ctx, arg0, alloc)) cmd = s;
    }
    defer if (cmd.len > 0) alloc.free(cmd);

    if (isStyleCommand(cmd)) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        if (texts.items.len < 2) return jsBool(false);

        let has_true = false;
        let has_false = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeStyledForCommand(ctx, texts.items[i], cmd)) has_true = true else has_false = true;
            if (has_true && has_false) return jsBool(true);
        }
    }
    if (isJustifyCommand(cmd)) {
        const target_align = justifyTargetAlign(cmd);
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        if (texts.items.len < 2) return jsBool(false);

        let has_true = false;
        let has_false = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (!isNodeEditable(ctx, texts.items[i])) continue;
            if (std.mem.eql(u8, getNodeAlignmentValue(ctx, texts.items[i]), target_align)) {
                has_true = true;
            } else {
                has_false = true;
            }
            if (has_true && has_false) return jsBool(true);
        }
    }
    return jsBool(false);
}

@c fn qjs_edit_query_command_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsNewString(ctx, "");
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    let cmd: []u8 = [];
    if (!jsIsUndefined(arg0) && !jsIsNull(arg0) && jsToBool(ctx, arg0)) {
        if (s := valueToLowerSlice(ctx, arg0, alloc)) cmd = s;
    }
    defer if (cmd.len > 0) alloc.free(cmd);

    const st = getEditingStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);

    if (std.mem.eql(u8, cmd, "defaultparagraphseparator")) {
        return getPropCStr(ctx, st, "defaultParagraphSeparator");
    }
    if (isJustifyCommand(cmd)) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);

        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                return jsNewString(ctx, getNodeAlignmentValue(ctx, texts.items[i]));
            }
        }
        const sc = getPropCStr(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, sc);
        if (jsIsObj(sc) && isNodeEditable(ctx, sc)) {
            return jsNewString(ctx, getNodeAlignmentValue(ctx, sc));
        }
        return jsNewString(ctx, "left");
    }
    if (std.mem.eql(u8, cmd, "formatblock")) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");
        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                if (fb := getNodeFormatBlockValue(ctx, texts.items[i], alloc)) {
                    defer alloc.free(fb);
                    return jsNewString(ctx, fb);
                }
                return jsNewString(ctx, "");
            }
        }
        const sc = getPropCStr(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, sc);
        if (jsIsObj(sc) && isNodeEditable(ctx, sc)) {
            if (fb := getNodeFormatBlockValue(ctx, sc, alloc)) {
                defer alloc.free(fb);
                return jsNewString(ctx, fb);
            }
        }
        return jsNewString(ctx, "");
    }
    if (std.mem.eql(u8, cmd, "fontname")) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");
        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let target_node = jsNull();
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                target_node = JS_DupValue(ctx, texts.items[i]);
                break;
            }
        }
        if (!jsIsObj(target_node)) {
            target_node = getPropCStr(ctx, range, "startContainer");
        }
        defer JS_FreeValue(ctx, target_node);
        if (fn_val := getNodeFontNameValue(ctx, target_node, alloc)) {
            defer alloc.free(fn_val);
            return jsNewString(ctx, fn_val);
        }
        return jsNewString(ctx, "");
    }
    if (std.mem.eql(u8, cmd, "fontsize")) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");
        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let target_node = jsNull();
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                target_node = JS_DupValue(ctx, texts.items[i]);
                break;
            }
        }
        if (!jsIsObj(target_node)) {
            target_node = getPropCStr(ctx, range, "startContainer");
        }
        defer JS_FreeValue(ctx, target_node);
        return jsNewString(ctx, getNodeFontSizeValue(ctx, target_node, alloc));
    }
    if (std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");
        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let target_node = jsNull();
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                target_node = JS_DupValue(ctx, texts.items[i]);
                break;
            }
        }
        if (!jsIsObj(target_node)) {
            target_node = getPropCStr(ctx, range, "startContainer");
        }
        defer JS_FreeValue(ctx, target_node);
        const is_bg = !std.mem.eql(u8, cmd, "forecolor");
        if (cv := getNodeColorValue(ctx, target_node, is_bg, alloc)) {
            defer alloc.free(cv);
            return jsNewString(ctx, cv);
        }
        return jsNewString(ctx, if (is_bg) "rgba(0, 0, 0, 0)" else "rgb(0, 0, 0)");
    }
    return jsNewString(ctx, "");
}

@c fn qjs_edit_exec_command(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    const alloc = std.heap.c_allocator;
    let cmd: []u8 = [];
    if (!jsIsUndefined(arg0) && !jsIsNull(arg0) && jsToBool(ctx, arg0)) {
        if (s := valueToLowerSlice(ctx, arg0, alloc)) cmd = s;
    }
    defer if (cmd.len > 0) alloc.free(cmd);

    if (!isSupportedEditingCommand(cmd)) return jsBool(false);

    const st = getEditingStateObj(ctx, this_val);
    defer JS_FreeValue(ctx, st);
    const value = if (argc >= 3) unsafe { argv[2] } else jsUndefined();

    if (std.mem.eql(u8, cmd, "stylewithcss")) {
        let is_false = false;
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToLowerSlice(ctx, value, alloc)) {
                is_false = std.mem.eql(u8, vs, "false");
                alloc.free(vs);
            }
        }
        unsafe { * = JS_SetPropertyStr(ctx, st, "styleWithCSS", jsBool(!is_false)); }
        return jsBool(true);
    }

    if (std.mem.eql(u8, cmd, "usecss")) {
        let is_false = false;
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToLowerSlice(ctx, value, alloc)) {
                is_false = std.mem.eql(u8, vs, "false");
                alloc.free(vs);
            }
        }
        unsafe { * = JS_SetPropertyStr(ctx, st, "styleWithCSS", jsBool(is_false)); }
        return jsBool(true);
    }

    if (std.mem.eql(u8, cmd, "defaultparagraphseparator")) {
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToLowerSlice(ctx, value, alloc)) {
                defer alloc.free(vs);
                if (std.mem.eql(u8, vs, "p") || std.mem.eql(u8, vs, "div")) {
                    unsafe { * = JS_SetPropertyStr(ctx, st, "defaultParagraphSeparator", jsNewString(ctx, vs)); }
                    return jsBool(true);
                }
            }
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, cmd, "selectall")) {
        const sel = getSelectionObj(ctx, this_val);
        defer JS_FreeValue(ctx, sel);

        let root = jsNull();
        const ae = getPropCStr(ctx, this_val, "activeElement");
        if (jsIsObj(ae) && isNodeEditable(ctx, ae)) {
            root = ae;
        } else {
            JS_FreeValue(ctx, ae);
            const body = getPropCStr(ctx, this_val, "body");
            if (jsIsObj(body)) {
                root = body;
            } else {
                JS_FreeValue(ctx, body);
                root = getPropCStr(ctx, this_val, "documentElement");
            }
        }
        defer JS_FreeValue(ctx, root);

        const cr_fn = getPropCStr(ctx, this_val, "createRange");
        defer JS_FreeValue(ctx, cr_fn);
        if (jsIsObj(sel) && jsIsObj(root) && JS_IsFunction(ctx, cr_fn)) {
            let dummy2: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, cr_fn, this_val, 0, @ptrCast(&dummy2[0])) };
            if (jsIsException(r)) {
                * = JS_GetException(ctx);
                return jsBool(false);
            }
            defer JS_FreeValue(ctx, r);

            const snc = getPropCStr(ctx, r, "selectNodeContents");
            const rar = getPropCStr(ctx, sel, "removeAllRanges");
            const ar = getPropCStr(ctx, sel, "addRange");
            defer JS_FreeValue(ctx, snc);
            defer JS_FreeValue(ctx, rar);
            defer JS_FreeValue(ctx, ar);

            if (JS_IsFunction(ctx, snc)) {
                let a1: [1]JSValue = [root];
                const rr = unsafe { JS_Call(ctx, snc, r, 1, @ptrCast(&a1[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
            }
            if (JS_IsFunction(ctx, rar)) {
                let dummy3: [1]JSValue = [jsUndefined()];
                const rr = unsafe { JS_Call(ctx, rar, sel, 0, @ptrCast(&dummy3[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
            }
            if (JS_IsFunction(ctx, ar)) {
                let a2: [1]JSValue = [r];
                const rr = unsafe { JS_Call(ctx, ar, sel, 1, @ptrCast(&a2[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
            }
            return jsBool(true);
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, cmd, "copy")) {
        const sel = getSelectionObj(ctx, this_val);
        defer JS_FreeValue(ctx, sel);
        let clip_val = jsNewString(ctx, "");
        if (jsIsObj(sel)) {
            const to_str = getPropCStr(ctx, sel, "toString");
            if (JS_IsFunction(ctx, to_str)) {
                let dummy4: [1]JSValue = [jsUndefined()];
                const s_val = unsafe { JS_Call(ctx, to_str, sel, 0, @ptrCast(&dummy4[0])) };
                if (jsIsException(s_val)) {
                    * = JS_GetException(ctx);
                } else if (jsToBool(ctx, s_val)) {
                    JS_FreeValue(ctx, clip_val);
                    clip_val = s_val;
                } else {
                    JS_FreeValue(ctx, s_val);
                }
            }
            JS_FreeValue(ctx, to_str);
        }
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const gt = getPropCStr(ctx, g, "globalThis");
        defer JS_FreeValue(ctx, gt);
        if (jsIsObj(gt)) {
            unsafe { * = JS_SetPropertyStr(ctx, gt, "__capsurf_clipboard_text", clip_val); }
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_clipboard_text", clip_val); }
        }
        return jsBool(true);
    }

    const range = getActiveEditingRange(ctx, this_val);
    defer JS_FreeValue(ctx, range);
    if (!jsIsObj(range)) return jsBool(false);
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    if (!isNodeEditable(ctx, sc) || !isNodeEditable(ctx, ec)) return jsBool(false);

    const tag_name = commandTagName(cmd);
    if (tag_name.len > 0) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const this_ce = getPropCStr(ctx, this_val, "createElement");
        const has_this_ce = JS_IsFunction(ctx, this_ce);
        JS_FreeValue(ctx, this_ce);

        let doc = jsUndefined();
        if (jsIsObj(this_val) && has_this_ce) {
            doc = JS_DupValue(ctx, this_val);
        } else {
            doc = getPropCStr(ctx, g, "document");
        }
        defer JS_FreeValue(ctx, doc);

        const ce_fn = getPropCStr(ctx, doc, "createElement");
        const ct_fn = getPropCStr(ctx, doc, "createTextNode");
        defer JS_FreeValue(ctx, ce_fn);
        defer JS_FreeValue(ctx, ct_fn);

        // Check if all editable text nodes in range are ALREADY styled -> toggle OFF
        let pre_texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &pre_texts);
        collectRangeTextNodes(ctx, range, &pre_texts);
        let any_editable_t = false;
        let all_styled_t = true;
        let pi: usize = 0;
        while (pi < pre_texts.items.len) : (pi += 1) {
            if (!isNodeEditable(ctx, pre_texts.items[pi])) continue;
            any_editable_t = true;
            if (!isNodeStyledForCommand(ctx, pre_texts.items[pi], cmd)) {
                all_styled_t = false;
                break;
            }
        }
        if (any_editable_t && all_styled_t) {
            let ui: usize = 0;
            while (ui < pre_texts.items.len) : (ui += 1) {
                const t = pre_texts.items[ui];
                if (!isNodeEditable(ctx, t)) continue;
                // If single text node with partial selection, split before unwrapping
                if (jsStrictEq(t, sc) && jsStrictEq(t, ec)) {
                    const data_v = getPropCStr(ctx, t, "data");
                    let full_s: []u8 = [];
                    if (!jsIsUndefined(data_v)) {
                        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
                    }
                    JS_FreeValue(ctx, data_v);
                    defer if (full_s.len > 0) alloc.free(full_s);
                    const r_so = getPropInt(ctx, range, "startOffset", 0);
                    const r_eo = getPropInt(ctx, range, "endOffset", 0);
                    const flen = @as(i32, @intCast(full_s.len));
                    const c_so = if (r_so < 0) @as(i32, 0) else if (r_so > flen) flen else r_so;
                    const c_eo = if (r_eo < c_so) c_so else if (r_eo > flen) flen else r_eo;
                    if (c_eo > c_so && (c_so > 0 || c_eo < flen)) {
                        const t_parent = getPropCStr(ctx, t, "parentNode");
                        defer JS_FreeValue(ctx, t_parent);
                        const ins_fn = getPropCStr(ctx, t_parent, "insertBefore");
                        const rem_fn = getPropCStr(ctx, t_parent, "removeChild");
                        defer JS_FreeValue(ctx, ins_fn);
                        defer JS_FreeValue(ctx, rem_fn);
                        if (jsIsObj(t_parent) && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                            const u_so = @as(usize, @intCast(c_so));
                            const u_eo = @as(usize, @intCast(c_eo));
                            const before = full_s[0..u_so];
                            const selected = full_s[u_so..u_eo];
                            const after = full_s[u_eo..full_s.len];
                            if (before.len > 0) {
                                const bj = jsNewString(ctx, before);
                                let ba: [1]JSValue = [bj];
                                const bn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ba[0])) };
                                JS_FreeValue(ctx, bj);
                                if (!jsIsException(bn)) {
                                    let ia: [2]JSValue = [bn, t];
                                    const ir = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia[0])) };
                                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                    JS_FreeValue(ctx, bn);
                                } else * = JS_GetException(ctx);
                            }
                            const sj = jsNewString(ctx, selected);
                            let sa: [1]JSValue = [sj];
                            const sn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&sa[0])) };
                            JS_FreeValue(ctx, sj);
                            if (!jsIsException(sn)) {
                                let ia2: [2]JSValue = [sn, t];
                                const ir2 = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia2[0])) };
                                if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                                if (after.len > 0) {
                                    const aj = jsNewString(ctx, after);
                                    let aa: [1]JSValue = [aj];
                                    const an = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&aa[0])) };
                                    JS_FreeValue(ctx, aj);
                                    if (!jsIsException(an)) {
                                        let ia3: [2]JSValue = [an, t];
                                        const ir3 = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia3[0])) };
                                        if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                                        JS_FreeValue(ctx, an);
                                    } else * = JS_GetException(ctx);
                                }
                                if (JS_IsFunction(ctx, rem_fn)) {
                                    let ra: [1]JSValue = [t];
                                    const rr = unsafe { JS_Call(ctx, rem_fn, t_parent, 1, @ptrCast(&ra[0])) };
                                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                                }
                                unwrapStyleAncestorForNode(ctx, doc, sn, cmd);
                                const ss_fn = getPropCStr(ctx, range, "setStart");
                                const se_fn = getPropCStr(ctx, range, "setEnd");
                                if (JS_IsFunction(ctx, ss_fn)) {
                                    let ssa: [2]JSValue = [sn, jsInt(0)];
                                    const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&ssa[0])) };
                                    if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
                                }
                                if (JS_IsFunction(ctx, se_fn)) {
                                    let sea: [2]JSValue = [sn, jsInt(@as(i32, @intCast(selected.len)))];
                                    const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&sea[0])) };
                                    if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
                                }
                                JS_FreeValue(ctx, ss_fn);
                                JS_FreeValue(ctx, se_fn);
                                JS_FreeValue(ctx, sn);
                                continue;
                            } else {
                                * = JS_GetException(ctx);
                            }
                        }
                    }
                }
                unwrapStyleAncestorForNode(ctx, doc, t, cmd);
            }
            return jsBool(true);
        }

        if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 3) {
            const text_node = sc;
            const parent = getPropCStr(ctx, text_node, "parentNode");
            defer JS_FreeValue(ctx, parent);

            const data_v = getPropCStr(ctx, text_node, "data");
            let full_s: []u8 = [];
            if (!jsIsUndefined(data_v)) {
                if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
            } else {
                const tc_v = getPropCStr(ctx, text_node, "textContent");
                if (jsToBool(ctx, tc_v)) {
                    if (s := valueToSlice(ctx, tc_v, alloc)) full_s = s;
                }
                JS_FreeValue(ctx, tc_v);
            }
            JS_FreeValue(ctx, data_v);
            defer if (full_s.len > 0) alloc.free(full_s);

            const r_so = getPropInt(ctx, range, "startOffset", 0);
            const r_eo = getPropInt(ctx, range, "endOffset", 0);
            const flen = @as(i32, @intCast(full_s.len));
            const so = if (r_so < 0) @as(i32, 0) else if (r_so > flen) flen else r_so;
            const eo = if (r_eo < so) so else if (r_eo > flen) flen else r_eo;

            if (eo > so && jsIsObj(parent) && JS_IsFunction(ctx, ce_fn)) {
                const u_so = @as(usize, @intCast(so));
                const u_eo = @as(usize, @intCast(eo));
                const before = full_s[0..u_so];
                const selected = full_s[u_so..u_eo];
                const after = full_s[u_eo..full_s.len];

                const tag_js = jsNewString(ctx, tag_name);
                defer JS_FreeValue(ctx, tag_js);
                let ce_args: [1]JSValue = [tag_js];
                const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ce_args[0])) };
                if (jsIsException(wrapper)) {
                    * = JS_GetException(ctx);
                    return jsBool(false);
                }
                defer JS_FreeValue(ctx, wrapper);

                unsafe { * = JS_SetPropertyStr(ctx, wrapper, "textContent", jsNewString(ctx, selected)); }

                const ins_fn = getPropCStr(ctx, parent, "insertBefore");
                const rem_fn = getPropCStr(ctx, parent, "removeChild");
                defer JS_FreeValue(ctx, ins_fn);
                defer JS_FreeValue(ctx, rem_fn);

                if (before.len > 0 && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                    const b_js = jsNewString(ctx, before);
                    defer JS_FreeValue(ctx, b_js);
                    let ct_a: [1]JSValue = [b_js];
                    const b_node = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ct_a[0])) };
                    if (!jsIsException(b_node)) {
                        let ia: [2]JSValue = [b_node, text_node];
                        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        JS_FreeValue(ctx, b_node);
                    } else {
                        * = JS_GetException(ctx);
                    }
                }
                if (JS_IsFunction(ctx, ins_fn)) {
                    let ia2: [2]JSValue = [wrapper, text_node];
                    const ir2 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia2[0])) };
                    if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                }
                if (after.len > 0 && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                    const a_js = jsNewString(ctx, after);
                    defer JS_FreeValue(ctx, a_js);
                    let ct_a2: [1]JSValue = [a_js];
                    const a_node = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ct_a2[0])) };
                    if (!jsIsException(a_node)) {
                        let ia3: [2]JSValue = [a_node, text_node];
                        const ir3 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia3[0])) };
                        if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                        JS_FreeValue(ctx, a_node);
                    } else {
                        * = JS_GetException(ctx);
                    }
                }
                if (JS_IsFunction(ctx, rem_fn)) {
                    let ra: [1]JSValue = [text_node];
                    const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                }

                const w_fc = getPropCStr(ctx, wrapper, "firstChild");
                const inner_node = if (jsToBool(ctx, w_fc)) w_fc else JS_DupValue(ctx, wrapper);
                if (!jsToBool(ctx, w_fc)) JS_FreeValue(ctx, w_fc);
                defer JS_FreeValue(ctx, inner_node);

                const ss_fn = getPropCStr(ctx, range, "setStart");
                const se_fn = getPropCStr(ctx, range, "setEnd");
                defer JS_FreeValue(ctx, ss_fn);
                defer JS_FreeValue(ctx, se_fn);

                if (JS_IsFunction(ctx, ss_fn)) {
                    let ssa: [2]JSValue = [inner_node, jsInt(0)];
                    const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&ssa[0])) };
                    if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
                }
                if (JS_IsFunction(ctx, se_fn)) {
                    let end_off: i32 = 1;
                    if (getPropInt(ctx, inner_node, "nodeType", 0) == 3) {
                        end_off = @as(i32, @intCast(selected.len));
                    } else {
                        const cn = getPropCStr(ctx, wrapper, "childNodes");
                        if (jsIsObj(cn)) {
                            end_off = getPropInt(ctx, cn, "length", 1);
                        }
                        JS_FreeValue(ctx, cn);
                    }
                    let sea: [2]JSValue = [inner_node, jsInt(end_off)];
                    const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&sea[0])) };
                    if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
                }
                return jsBool(true);
            }
        }

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (!isNodeStyledForCommand(ctx, t, cmd)) {
                const t_parent = getPropCStr(ctx, t, "parentNode");
                if (jsIsObj(t_parent) && JS_IsFunction(ctx, ce_fn)) {
                    const tag_js = jsNewString(ctx, tag_name);
                    let ce_args: [1]JSValue = [tag_js];
                    const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ce_args[0])) };
                    JS_FreeValue(ctx, tag_js);
                    if (!jsIsException(wrapper)) {
                        const ins_fn = getPropCStr(ctx, t_parent, "insertBefore");
                        const app_fn = getPropCStr(ctx, wrapper, "appendChild");
                        if (JS_IsFunction(ctx, ins_fn)) {
                            let ia: [2]JSValue = [wrapper, t];
                            const ir = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia[0])) };
                            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        }
                        if (JS_IsFunction(ctx, app_fn)) {
                            let aa: [1]JSValue = [t];
                            const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                            if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                        }
                        JS_FreeValue(ctx, ins_fn);
                        JS_FreeValue(ctx, app_fn);
                        JS_FreeValue(ctx, wrapper);
                    } else {
                        * = JS_GetException(ctx);
                    }
                }
                JS_FreeValue(ctx, t_parent);
            }
        }
        return jsBool(true);
    }

    if (isJustifyCommand(cmd)) {
        const target_align = justifyTargetAlign(cmd);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const this_ce = getPropCStr(ctx, this_val, "createElement");
        const has_this_ce = JS_IsFunction(ctx, this_ce);
        JS_FreeValue(ctx, this_ce);

        let doc = jsUndefined();
        if (jsIsObj(this_val) && has_this_ce) {
            doc = JS_DupValue(ctx, this_val);
        } else {
            doc = getPropCStr(ctx, g, "document");
        }
        defer JS_FreeValue(ctx, doc);

        performJustify(ctx, doc, range, target_align);
        return jsBool(true);
    }

    if (std.mem.eql(u8, cmd, "unlink")) {
        performUnlink(ctx, range);
        return jsBool(true);
    }

    if (std.mem.eql(u8, cmd, "createlink")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let href_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) href_s = vs;
        }
        defer if (href_s.len > 0) alloc.free(href_s);
        return jsBool(performCreateLink(ctx, doc, range, href_s));
    }

    if (std.mem.eql(u8, cmd, "formatblock")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let raw_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToLowerSlice(ctx, value, alloc)) raw_s = vs;
        }
        defer if (raw_s.len > 0) alloc.free(raw_s);
        return jsBool(performFormatBlock(ctx, doc, range, raw_s));
    }

    if (std.mem.eql(u8, cmd, "fontname") || std.mem.eql(u8, cmd, "fontsize") ||
        std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") ||
        std.mem.eql(u8, cmd, "hilitecolor"))
    {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let val_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) val_s = vs;
        }
        defer if (val_s.len > 0) alloc.free(val_s);
        const swc_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc = jsToBool(ctx, swc_v);
        JS_FreeValue(ctx, swc_v);
        return jsBool(applyInlineValueStyle(ctx, doc, range, cmd, val_s, swc));
    }

    if (std.mem.eql(u8, cmd, "delete") || std.mem.eql(u8, cmd, "forwarddelete")) {
        return jsBool(performDeleteOrForwardDelete(ctx, range, std.mem.eql(u8, cmd, "forwarddelete")));
    }

    if (std.mem.eql(u8, cmd, "inserttext")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let text_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) text_s = vs;
        }
        defer if (text_s.len > 0) alloc.free(text_s);
        return jsBool(performInsertText(ctx, doc, range, text_s));
    }

    if (std.mem.eql(u8, cmd, "insertlinebreak")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const ce_fn = getPropCStr(ctx, doc, "createElement");
        defer JS_FreeValue(ctx, ce_fn);
        if (JS_IsFunction(ctx, ce_fn)) {
            const bj = jsNewString(ctx, "br");
            let ca: [1]JSValue = [bj];
            const br = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, bj);
            if (!jsIsException(br)) {
                performInsertNodeAtRange(ctx, range, br);
                JS_FreeValue(ctx, br);
                return jsBool(true);
            }
            * = JS_GetException(ctx);
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, cmd, "inserthorizontalrule")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const ce_fn = getPropCStr(ctx, doc, "createElement");
        defer JS_FreeValue(ctx, ce_fn);
        if (JS_IsFunction(ctx, ce_fn)) {
            const hj = jsNewString(ctx, "hr");
            let ca: [1]JSValue = [hj];
            const hr = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, hj);
            if (!jsIsException(hr)) {
                performInsertNodeAtRange(ctx, range, hr);
                JS_FreeValue(ctx, hr);
                return jsBool(true);
            }
            * = JS_GetException(ctx);
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, cmd, "insertimage")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let src_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) src_s = vs;
        }
        defer if (src_s.len > 0) alloc.free(src_s);
        if (src_s.len == 0) return jsBool(false);
        const ce_fn = getPropCStr(ctx, doc, "createElement");
        defer JS_FreeValue(ctx, ce_fn);
        if (JS_IsFunction(ctx, ce_fn)) {
            const ij = jsNewString(ctx, "img");
            let ca: [1]JSValue = [ij];
            const img = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, ij);
            if (!jsIsException(img)) {
                callSetAttribute(ctx, img, "src", src_s);
                performInsertNodeAtRange(ctx, range, img);
                JS_FreeValue(ctx, img);
                return jsBool(true);
            }
            * = JS_GetException(ctx);
        }
        return jsBool(false);
    }

    if (std.mem.eql(u8, cmd, "inserthtml")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let html_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) html_s = vs;
        }
        defer if (html_s.len > 0) alloc.free(html_s);
        return jsBool(performInsertHtml(ctx, doc, range, html_s));
    }

    return jsBool(false);
}

fn installEditingCommandsOnTarget(ctx: *JSContext, target: JSValue) {
    if (!jsIsObj(target)) return;
    webidlDefineMethod(ctx, target, "queryCommandSupported", qjs_edit_query_command_supported, 1);
    webidlDefineMethod(ctx, target, "queryCommandEnabled", qjs_edit_query_command_enabled, 1);
    webidlDefineMethod(ctx, target, "queryCommandState", qjs_edit_query_command_state, 1);
    webidlDefineMethod(ctx, target, "queryCommandIndeterm", qjs_edit_query_command_indeterm, 1);
    webidlDefineMethod(ctx, target, "queryCommandValue", qjs_edit_query_command_value, 1);
    webidlDefineMethod(ctx, target, "execCommand", qjs_edit_exec_command, 3);
}

@c fn qjs_install_editing_commands(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    installEditingCommandsOnTarget(ctx, unsafe { argv[0] });
    return jsUndefined();
}

// ============================================================================
// Registration Entry Point
// ============================================================================

pub fn registerEditingModelContext(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };

    // Resolve EventTarget.prototype
    const et_ctor = getPropCStr(ctx, global, "EventTarget");
    defer JS_FreeValue(ctx, et_ctor);
    let et_proto = jsUndefined();
    if (jsIsObj(et_ctor)) {
        et_proto = getPropCStr(ctx, et_ctor, "prototype");
    }
    defer JS_FreeValue(ctx, et_proto);

    // 1. Register ModelContext class
    if (g_modelcontext_class_id == 0) {
        * = JS_NewClassID(rt, &g_modelcontext_class_id);
    }
    let mc_def = JSClassDef{
        class_name: "ModelContext",
        finalizer: qjs_modelcontext_finalizer,
        gc_mark: qjs_modelcontext_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_modelcontext_class_id, &mc_def);
    webidlRegisterDescriptor(g_modelcontext_class_id, 0, "ModelContext");

    const mc_proto = JS_NewObject(ctx);
    if (jsIsObj(et_proto)) {
        * = JS_SetPrototype(ctx, mc_proto, et_proto);
    }
    webidlDefineMethod(ctx, mc_proto, "registerTool", qjs_mc_register_tool, 2);
    webidlDefineMethod(ctx, mc_proto, "unregisterTool", qjs_mc_unregister_tool, 1);
    webidlDefineMethod(ctx, mc_proto, "getTools", qjs_mc_get_tools, 0);
    webidlDefineMethod(ctx, mc_proto, "executeTool", qjs_mc_execute_tool, 3);
    webidlDefineToStringTag(ctx, mc_proto, "ModelContext");
    JS_SetClassProto(ctx, g_modelcontext_class_id, JS_DupValue(ctx, mc_proto));

    const mc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_modelcontext_ctor, "ModelContext", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mc_ctor, mc_proto);
    JS_FreeValue(ctx, mc_proto);

    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "ModelContext", JS_DupValue(ctx, mc_ctor), JS_PROP_C_W_E); }

    const gt = getPropCStr(ctx, global, "globalThis");
    defer JS_FreeValue(ctx, gt);
    if (jsIsObj(gt)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, gt, "ModelContext", JS_DupValue(ctx, mc_ctor), JS_PROP_C_W_E); }
    }
    const win = getPropCStr(ctx, global, "window");
    defer JS_FreeValue(ctx, win);
    if (jsIsObj(win)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, "ModelContext", JS_DupValue(ctx, mc_ctor), JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, mc_ctor);

    // 2. Expose __capsurf_getOrCreateDocModelContext and __capsurf_installEditingCommands on global
    webidlDefineMethod(ctx, global, "__capsurf_getOrCreateDocModelContext", qjs_get_or_create_doc_model_context, 1);
    webidlDefineMethod(ctx, global, "__capsurf_installEditingCommands", qjs_install_editing_commands, 1);

    // 3. Also attach onto Document.prototype and global.document if already present
    const doc_ctor = getPropCStr(ctx, global, "Document");
    defer JS_FreeValue(ctx, doc_ctor);
    if (jsIsObj(doc_ctor)) {
        const doc_proto = getPropCStr(ctx, doc_ctor, "prototype");
        defer JS_FreeValue(ctx, doc_proto);
        if (jsIsObj(doc_proto)) {
            webidlDefineGetterSetter(ctx, doc_proto, "modelContext", qjs_doc_get_model_context, null);
            installEditingCommandsOnTarget(ctx, doc_proto);
        }
    }

    const doc_obj = getPropCStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc_obj);
    if (jsIsObj(doc_obj)) {
        const existing_mc = getPropCStr(ctx, doc_obj, "modelContext");
        const has_mc = jsToBool(ctx, existing_mc);
        JS_FreeValue(ctx, existing_mc);
        if (!has_mc) {
            webidlDefineGetterSetter(ctx, doc_obj, "modelContext", qjs_doc_get_model_context, null);
        }
        const existing_exec = getPropCStr(ctx, doc_obj, "execCommand");
        const has_exec = JS_IsFunction(ctx, existing_exec);
        JS_FreeValue(ctx, existing_exec);
        if (!has_exec) {
            installEditingCommandsOnTarget(ctx, doc_obj);
        }
    }
}
