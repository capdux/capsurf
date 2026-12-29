// src/js/impl/model_context_impl.cp
// WebMCP navigator.modelContext / document.modelContext & Declarative WebMCP implementation

import {
    JSClassDef, JSContext, JSGCObjectHeader, JSRuntime, JSValue, JS_CFUNC_constructor,
    JS_CFUNC_generic, JS_Call, JS_CallConstructor, JS_DefinePropertyValueStr, JS_DupValue, JS_Eval,
    JS_FreeAtom, JS_FreeCString, JS_FreeCStringUTF16, JS_FreeValue, JS_FreeValueRT,
    JS_GetException, JS_GetGlobalObject, JS_GetOpaque, JS_GetProperty, JS_GetPropertyStr,
    JS_GetPropertyUint32, JS_GetRuntime, JS_IsArray, JS_IsFunction, JS_MarkValue, JS_NewArray,
    JS_NewCFunction2, JS_NewCFunctionData2, JS_NewClass, JS_NewClassID, JS_NewObject,
    JS_NewObjectClass, JS_NewPromiseCapability, JS_NewStringUTF16, JS_PROP_CONFIGURABLE,
    JS_PROP_C_W_E, JS_PROP_WRITABLE, JS_SetClassProto, JS_SetConstructor, JS_SetOpaque,
    JS_SetPropertyStr, JS_SetPropertyUint32, JS_SetPrototype, JS_TAG_BOOL, JS_TAG_INT,
    JS_TAG_OBJECT, JS_TAG_STRING, JS_Throw, JS_ToCStringLen2, JS_ToCStringLenUTF16, JS_ToFloat64,
    JS_ToInt32, jsBool, jsException, jsFloat, jsInt, jsIsException, jsIsNull, jsIsUndefined,
    jsNewString, jsNull, jsToBool, jsUndefined,
} from "../qjs_engine.cp";
import {
    webidlDefineGetterSetter, webidlDefineMethod, webidlDefineToStringTag,
    webidlRegisterDescriptor, webidlThrowTypeError,
} from "../webidl_runtime.cp";
import { ManagedVec, OwnedBytes } from "cap:col";

@c {
    fn JS_NewAtomLen(ctx: *JSContext, str: [*c]const u8, len: usize): u32;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
}

pub let g_modelcontext_class_id: u32 = 0;
pub let g_toolactivatedevent_class_id: u32 = 0;
pub let g_toolcancelevent_class_id: u32 = 0;


let g_mc_next_tool_id: u64 = 1;


struct ToolEventData {
    tool_name: []u8;
}


struct ToolEntry {
    id: u64;
    name: []u8;
    title: []u8;
    description: []u8;
    has_schema: bool;
    input_schema_json: []u8;
    has_annotations: bool;
    read_only_hint: bool;
    untrusted_content_hint: bool;
    consequential_hint: bool;
    debugging_hint: bool;
    origin: []u8;
    exposed_to: ManagedVec<[]u8>;
    tool_val: JSValue;
}


struct ModelContextData {
    tools: ManagedVec<ToolEntry>;
    ontoolchange_fn: JSValue;
    ontoolchange_wrapper: JSValue;
    ontoolactivated_fn: JSValue;
    ontoolcancel_fn: JSValue;
}


struct McToolCandidate {
    mc: JSValue;
    entry_idx: usize;
    name: []const u8;
}


pub fn jsIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}


pub fn jsStrictEq(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}


pub fn valueToSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return unsafe { alloc.dupe(u8, s) } catch null;
}


pub fn valueToLowerSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    let out = unsafe { alloc.alloc(u8, s.len) } catch return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = std.ascii.toLower(s[i]);
    }
    return out;
}


pub fn getPropCStr(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    if (!jsIsObj(obj)) return jsUndefined();
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    if (jsIsException(v)) {
        * = JS_GetException(ctx);
        return jsUndefined();
    }
    return v;
}


fn getPropSliceString(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, alloc: std.mem.Allocator): ([]u8)? {
    const v = getPropCStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v) || jsIsException(v)) return null;
    return valueToSlice(ctx, v, alloc);
}


pub fn getPropInt(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, default_val: i32): i32 {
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


fn mcFreeEntryFields(alloc: std.mem.Allocator, entry: *ToolEntry) {
    if (entry.name.len > 0) unsafe { alloc.free(entry.name); }
    if (entry.title.len > 0) unsafe { alloc.free(entry.title); }
    if (entry.description.len > 0) unsafe { alloc.free(entry.description); }
    if (entry.input_schema_json.len > 0) unsafe { alloc.free(entry.input_schema_json); }
    if (entry.origin.len > 0) unsafe { alloc.free(entry.origin); }
    let j: usize = 0;
    while (j < entry.exposed_to.items.len) : (j += 1) {
        if (entry.exposed_to.items[j].len > 0) unsafe { alloc.free(entry.exposed_to.items[j]); }
    }
    entry.exposed_to.deinit();
}


fn mcFindIndex(data: *const ModelContextData, name: []const u8): usize? {
    let i: usize = 0;
    while (i < data.tools.items.len) : (i += 1) {
        if (std.mem.eql(u8, data.tools.items[i].name, name)) return i;
    }
    return null;
}


fn mcFindIndexById(data: *const ModelContextData, tool_id: u64): usize? {
    let i: usize = 0;
    while (i < data.tools.items.len) : (i += 1) {
        if (data.tools.items[i].id == tool_id) return i;
    }
    return null;
}


fn mcDeleteToolByIndex(ctx: *JSContext, data: *ModelContextData, idx: usize) {
    const alloc = std.heap.c_allocator;
    let removed = data.tools.orderedRemove(idx).?;
    mcFreeEntryFields(alloc, &removed);
    JS_FreeValue(ctx, removed.tool_val);
}


fn mcDeleteTool(ctx: *JSContext, data: *ModelContextData, name: []const u8): bool {
    if (idx := mcFindIndex(data, name)) {
        mcDeleteToolByIndex(ctx, data, idx);
        return true;
    }
    return false;
}


fn getOrInitModelContextData(ctx: *JSContext, obj: JSValue): (*ModelContextData)? {
    if (!jsIsObj(obj)) return null;
    if (ptr := JS_GetOpaque(obj, g_modelcontext_class_id)) {
        return unsafe { @as(*ModelContextData, @ptrCast(ptr)) };
    }
    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(ModelContextData) } catch return null;
    data.tools = ManagedVec<ToolEntry>.init(alloc);
    data.ontoolchange_fn = jsNull();
    data.ontoolchange_wrapper = jsNull();
    data.ontoolactivated_fn = jsNull();
    data.ontoolcancel_fn = jsNull();
    * = JS_SetOpaque(obj, data);
    return data;
}


@c fn qjs_modelcontext_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_modelcontext_class_id)) {
        let data = unsafe { @as(*ModelContextData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < data.tools.items.len) : (i += 1) {
            mcFreeEntryFields(alloc, &data.tools.items[i]);
            JS_FreeValueRT(rt, data.tools.items[i].tool_val);
        }
        data.tools.deinit();
        JS_FreeValueRT(rt, data.ontoolchange_fn);
        JS_FreeValueRT(rt, data.ontoolchange_wrapper);
        JS_FreeValueRT(rt, data.ontoolactivated_fn);
        JS_FreeValueRT(rt, data.ontoolcancel_fn);
        unsafe { alloc.destroy(data); }
    }
}


@c fn qjs_modelcontext_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_modelcontext_class_id)) {
        let data = unsafe { @as(*ModelContextData, @ptrCast(ptr)) };
        let i: usize = 0;
        while (i < data.tools.items.len) : (i += 1) {
            JS_MarkValue(rt, data.tools.items[i].tool_val, mark_func);
        }
        JS_MarkValue(rt, data.ontoolchange_fn, mark_func);
        JS_MarkValue(rt, data.ontoolchange_wrapper, mark_func);
        JS_MarkValue(rt, data.ontoolactivated_fn, mark_func);
        JS_MarkValue(rt, data.ontoolcancel_fn, mark_func);
    }
}


@c fn qjs_toolactivatedevent_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_toolactivatedevent_class_id)) {
        const data = unsafe { @as(*ToolEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        if (data.tool_name.len > 0) unsafe { alloc.free(data.tool_name); }
        unsafe { alloc.destroy(data); }
    }
}


@c fn qjs_toolcancelevent_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_toolcancelevent_class_id)) {
        const data = unsafe { @as(*ToolEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        if (data.tool_name.len > 0) unsafe { alloc.free(data.tool_name); }
        unsafe { alloc.destroy(data); }
    }
}


fn mcConstructToolEvent(
    ctx: *JSContext,
    class_id: u32,
    new_target: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "1 argument required, but only 0 present.");
    }

    const obj = JS_NewObjectClass(ctx, class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) return jsException();
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);

    // Initialize base Event fields via Event.call(obj, ...argv)
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (!jsIsUndefined(ev_ctor) && !jsIsException(ev_ctor) && JS_IsFunction(ctx, ev_ctor)) {
        const base_res = JS_Call(ctx, ev_ctor, obj, argc, argv);
        if (jsIsException(base_res)) {
            JS_FreeValue(ctx, obj);
            return jsException();
        }
        JS_FreeValue(ctx, base_res);
    }

    const alloc = std.heap.c_allocator;
    let tool_name: []u8 = [];
    if (argc >= 2) {
        const opts = unsafe { argv[1] };
        if (!jsIsUndefined(opts) && !jsIsNull(opts)) {
            if (!jsIsObj(opts)) {
                JS_FreeValue(ctx, obj);
                return webidlThrowTypeError(ctx, "The provided value is not of type 'ToolEventInit'.");
            }
            const raw_tn = unsafe { JS_GetPropertyStr(ctx, opts, "toolName") };
            if (jsIsException(raw_tn)) {
                JS_FreeValue(ctx, obj);
                return jsException();
            }
            defer JS_FreeValue(ctx, raw_tn);
            if (!jsIsUndefined(raw_tn)) {
                tool_name = valueToSlice(ctx, raw_tn, alloc) orelse {
                    JS_FreeValue(ctx, obj);
                    return jsException();
                };
            }
        }
    }

    let data = unsafe { alloc.create(ToolEventData) } catch {
        if (tool_name.len > 0) unsafe { alloc.free(tool_name); }
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = ToolEventData{ tool_name: tool_name };
    * = JS_SetOpaque(obj, data);
    return obj;
}


@c fn qjs_toolactivatedevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return mcConstructToolEvent(ctx, g_toolactivatedevent_class_id, new_target, argc, argv);
}


@c fn qjs_toolcancelevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return mcConstructToolEvent(ctx, g_toolcancelevent_class_id, new_target, argc, argv);
}


@c fn qjs_toolactivatedevent_get_tool_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!jsIsObj(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ptr = JS_GetOpaque(this_val, g_toolactivatedevent_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const data = unsafe { @as(*ToolEventData, @ptrCast(ptr.?)) };
    return jsNewString(ctx, data.tool_name);
}


@c fn qjs_toolcancelevent_get_tool_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!jsIsObj(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ptr = JS_GetOpaque(this_val, g_toolcancelevent_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const data = unsafe { @as(*ToolEventData, @ptrCast(ptr.?)) };
    return jsNewString(ctx, data.tool_name);
}


@c fn qjs_modelcontext_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}


fn mcGetDoc(ctx: *JSContext, mc: JSValue): JSValue {
    if (!jsIsObj(mc)) return jsUndefined();
    const d = getPropCStr(ctx, mc, "_document");
    if (jsIsObj(d)) return d;
    JS_FreeValue(ctx, d);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gdoc = getPropCStr(ctx, g, "document");
    if (jsIsObj(gdoc)) return gdoc;
    JS_FreeValue(ctx, gdoc);
    return jsUndefined();
}


fn mcGetDocWindow(ctx: *JSContext, doc: JSValue): JSValue {
    if (jsIsObj(doc)) {
        const dv = getPropCStr(ctx, doc, "defaultView");
        if (jsIsObj(dv)) return dv;
        JS_FreeValue(ctx, dv);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gdoc = getPropCStr(ctx, g, "document");
    defer JS_FreeValue(ctx, gdoc);
    if (!jsIsObj(doc) || jsStrictEq(doc, gdoc)) {
        const win = getPropCStr(ctx, g, "window");
        if (jsIsObj(win)) return win;
        JS_FreeValue(ctx, win);
        return JS_DupValue(ctx, g);
    }
    return jsUndefined();
}


fn mcGetFrameElement(ctx: *JSContext, doc: JSValue, win: JSValue): JSValue {
    if (jsIsObj(doc)) {
        const fe3 = getPropCStr(ctx, doc, "_iframeElement");
        if (jsIsObj(fe3)) return fe3;
        JS_FreeValue(ctx, fe3);
    }
    if (jsIsObj(win)) {
        const raw_w = getPropCStr(ctx, win, "__capsurf_raw_win");
        const w_eff = if (jsIsObj(raw_w)) raw_w else JS_DupValue(ctx, win);
        if (!jsIsObj(raw_w)) JS_FreeValue(ctx, raw_w);
        defer JS_FreeValue(ctx, w_eff);

        const fe1 = getPropCStr(ctx, w_eff, "_frameElement");
        if (jsIsObj(fe1)) return fe1;
        JS_FreeValue(ctx, fe1);

        const wdoc = getPropCStr(ctx, w_eff, "document");
        if (jsIsObj(wdoc)) {
            const fe_d = getPropCStr(ctx, wdoc, "_iframeElement");
            JS_FreeValue(ctx, wdoc);
            if (jsIsObj(fe_d)) return fe_d;
            JS_FreeValue(ctx, fe_d);
        } else {
            JS_FreeValue(ctx, wdoc);
        }

        const fe2 = getPropCStr(ctx, w_eff, "frameElement");
        if (jsIsObj(fe2)) return fe2;
        JS_FreeValue(ctx, fe2);
    }
    return jsUndefined();
}


fn mcIsWindowDetached(ctx: *JSContext, win: JSValue): bool {
    if (!jsIsObj(win)) return false;
    const raw_w = getPropCStr(ctx, win, "__capsurf_raw_win");
    const w_eff = if (jsIsObj(raw_w)) raw_w else JS_DupValue(ctx, win);
    if (!jsIsObj(raw_w)) JS_FreeValue(ctx, raw_w);
    defer JS_FreeValue(ctx, w_eff);

    const det = getPropCStr(ctx, w_eff, "_detached");
    const is_det = jsToBool(ctx, det);
    JS_FreeValue(ctx, det);
    if (is_det) return true;

    const cl1 = getPropCStr(ctx, w_eff, "_closed");
    const is_cl1 = jsToBool(ctx, cl1);
    JS_FreeValue(ctx, cl1);
    if (is_cl1) return true;

    const cl2 = getPropCStr(ctx, w_eff, "closed");
    const is_cl2 = jsToBool(ctx, cl2);
    JS_FreeValue(ctx, cl2);
    if (is_cl2) return true;

    const fe = mcGetFrameElement(ctx, jsUndefined(), w_eff);
    defer JS_FreeValue(ctx, fe);
    if (jsIsObj(fe)) {
        const disc = getPropCStr(ctx, fe, "_capsurf_disconnected");
        const is_disc = jsToBool(ctx, disc);
        JS_FreeValue(ctx, disc);
        if (is_disc) return true;

        const ic = getPropCStr(ctx, fe, "isConnected");
        const is_conn = if (ic.tag == JS_TAG_BOOL) jsToBool(ctx, ic) else true;
        JS_FreeValue(ctx, ic);
        if (!is_conn) return true;

        const cw = getPropCStr(ctx, fe, "_contentWindow");
        defer JS_FreeValue(ctx, cw);
        if (jsIsNull(cw)) return true;
        if (jsIsObj(cw)) {
            const cw_raw = getPropCStr(ctx, cw, "__capsurf_raw_win");
            const cw_eff = if (jsIsObj(cw_raw)) cw_raw else JS_DupValue(ctx, cw);
            if (!jsIsObj(cw_raw)) JS_FreeValue(ctx, cw_raw);
            defer JS_FreeValue(ctx, cw_eff);
            if (!jsStrictEq(cw, w_eff) && !jsStrictEq(cw, win) && !jsStrictEq(cw_eff, w_eff)) return true;
        }
    }
    return false;
}


fn mcIsDocDetached(ctx: *JSContext, doc: JSValue): bool {
    if (!jsIsObj(doc)) return false;
    const win = mcGetDocWindow(ctx, doc);
    defer JS_FreeValue(ctx, win);
    if (mcIsWindowDetached(ctx, win)) return true;

    const fe = mcGetFrameElement(ctx, doc, win);
    defer JS_FreeValue(ctx, fe);
    if (jsIsObj(fe)) {
        const disc = getPropCStr(ctx, fe, "_capsurf_disconnected");
        const is_disc = jsToBool(ctx, disc);
        JS_FreeValue(ctx, disc);
        if (is_disc) return true;

        const ic = getPropCStr(ctx, fe, "isConnected");
        const is_conn = if (ic.tag == JS_TAG_BOOL) jsToBool(ctx, ic) else true;
        JS_FreeValue(ctx, ic);
        if (!is_conn) return true;

        const cd = getPropCStr(ctx, fe, "_contentDocument");
        defer JS_FreeValue(ctx, cd);
        if (jsIsNull(cd)) return true;
        if (jsIsObj(cd) && !jsStrictEq(cd, doc)) return true;
    }
    return false;
}


fn mcIsDocFullyActive(ctx: *JSContext, doc: JSValue): bool {
    if (!jsIsObj(doc)) return false;
    const win = mcGetDocWindow(ctx, doc);
    defer JS_FreeValue(ctx, win);
    if (!jsIsObj(win)) return false;
    if (mcIsDocDetached(ctx, doc)) return false;
    return true;
}


fn mcGetTopWindow(ctx: *JSContext, win: JSValue): JSValue {
    let cur = jsUndefined();
    if (jsIsObj(win)) {
        const raw_w = getPropCStr(ctx, win, "__capsurf_raw_win");
        if (jsIsObj(raw_w)) {
            cur = raw_w;
        } else {
            JS_FreeValue(ctx, raw_w);
            cur = JS_DupValue(ctx, win);
        }
    }
    if (!jsIsObj(cur)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const w = getPropCStr(ctx, g, "window");
        if (jsIsObj(w)) {
            const raw_w = getPropCStr(ctx, w, "__capsurf_raw_win");
            if (jsIsObj(raw_w)) {
                JS_FreeValue(ctx, w);
                cur = raw_w;
            } else {
                JS_FreeValue(ctx, raw_w);
                cur = w;
            }
        } else {
            JS_FreeValue(ctx, w);
            cur = JS_DupValue(ctx, g);
        }
    }
    let depth: i32 = 0;
    while (depth < 32) : (depth += 1) {
        const p = getPropCStr(ctx, cur, "parent");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const p_raw = getPropCStr(ctx, p, "__capsurf_raw_win");
        const p_eff = if (jsIsObj(p_raw)) p_raw else JS_DupValue(ctx, p);
        if (!jsIsObj(p_raw)) JS_FreeValue(ctx, p_raw);
        JS_FreeValue(ctx, p);
        if (!jsIsObj(p_eff) || jsStrictEq(p_eff, cur)) {
            JS_FreeValue(ctx, p_eff);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = p_eff;
    }
    return cur;
}


fn mcRegisterInFrameTree(ctx: *JSContext, mc: JSValue) {
    if (!jsIsObj(mc)) return;
    const doc = mcGetDoc(ctx, mc);
    defer JS_FreeValue(ctx, doc);
    const win = mcGetDocWindow(ctx, doc);
    defer JS_FreeValue(ctx, win);
    const top_win = mcGetTopWindow(ctx, win);
    defer JS_FreeValue(ctx, top_win);
    if (!jsIsObj(top_win)) return;

    let nodes = getPropCStr(ctx, top_win, "__capsurf_mc_nodes");
    if (!JS_IsArray(nodes)) {
        JS_FreeValue(ctx, nodes);
        nodes = JS_NewArray(ctx);
        if (jsIsException(nodes)) return;
        unsafe { * = JS_DefinePropertyValueStr(ctx, top_win, "__capsurf_mc_nodes", JS_DupValue(ctx, nodes), JS_PROP_CONFIGURABLE); }
    }
    defer JS_FreeValue(ctx, nodes);

    const len_v = getPropCStr(ctx, nodes, "length");
    let len: i32 = 0;
    * = JS_ToInt32(ctx, &len, len_v);
    JS_FreeValue(ctx, len_v);

    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(i)));
        const eq = jsStrictEq(item, mc);
        JS_FreeValue(ctx, item);
        if (eq) return;
    }
    * = JS_SetPropertyUint32(ctx, nodes, @as(u32, @intCast(len)), JS_DupValue(ctx, mc));
}


fn mcNewDOMExceptionObj(ctx: *JSContext, mc: JSValue, err_name: []const u8, msg: []const u8): JSValue {
    const doc = mcGetDoc(ctx, mc);
    defer JS_FreeValue(ctx, doc);
    const win = mcGetDocWindow(ctx, doc);
    defer JS_FreeValue(ctx, win);

    let dom_exc = jsUndefined();
    if (jsIsObj(win)) {
        dom_exc = getPropCStr(ctx, win, "DOMException");
    }
    if (!JS_IsFunction(ctx, dom_exc)) {
        JS_FreeValue(ctx, dom_exc);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        dom_exc = getPropCStr(ctx, g, "DOMException");
    }
    defer JS_FreeValue(ctx, dom_exc);

    if (JS_IsFunction(ctx, dom_exc)) {
        const msg_js = jsNewString(ctx, msg);
        const name_js = jsNewString(ctx, err_name);
        defer JS_FreeValue(ctx, msg_js);
        defer JS_FreeValue(ctx, name_js);
        let args: [2]JSValue = [msg_js, name_js];
        const obj = unsafe { JS_CallConstructor(ctx, dom_exc, 2, @ptrCast(&args[0])) };
        if (!jsIsException(obj)) return obj;
        * = JS_GetException(ctx);
    }
    const err_obj = newErrorObj(ctx, msg);
    if (jsIsObj(err_obj)) {
        unsafe { * = JS_SetPropertyStr(ctx, err_obj, "name", jsNewString(ctx, err_name)); }
    }
    return err_obj;
}


fn mcRejectDOMException(ctx: *JSContext, mc: JSValue, err_name: []const u8, msg: []const u8): JSValue {
    const exc = mcNewDOMExceptionObj(ctx, mc, err_name, msg);
    defer JS_FreeValue(ctx, exc);
    return makePromiseRejected(ctx, exc);
}


fn mcRejectTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    const exc = newTypeErrorObj(ctx, msg);
    defer JS_FreeValue(ctx, exc);
    return makePromiseRejected(ctx, exc);
}


fn mcHasUnpairedSurrogate(ctx: *JSContext, val: JSValue): bool {
    let u16_len: usize = 0;
    const ptr = JS_ToCStringLenUTF16(ctx, &u16_len, val);
    if (ptr == null) return false;
    defer JS_FreeCStringUTF16(ctx, ptr);
    const units = unsafe { ptr.?[0..u16_len] };
    let i: usize = 0;
    while (i < units.len) : (i += 1) {
        const c: u16 = units[i];
        if (c >= 0xD800 && c <= 0xDBFF) {
            if (i + 1 < units.len) {
                const next: u16 = units[i + 1];
                if (next >= 0xDC00 && next <= 0xDFFF) {
                    i += 1;
                    continue;
                }
            }
            return true;
        }
        if (c >= 0xDC00 && c <= 0xDFFF) return true;
    }
    return false;
}


fn mcToUSVSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let u16_len: usize = 0;
    const ptr = JS_ToCStringLenUTF16(ctx, &u16_len, val);
    if (ptr == null) return valueToSlice(ctx, val, alloc);
    defer JS_FreeCStringUTF16(ctx, ptr);
    const units = unsafe { ptr.?[0..u16_len] };
    let fixed = unsafe { alloc.alloc(u16, u16_len) } catch return valueToSlice(ctx, val, alloc);
    defer unsafe { alloc.free(fixed); }
    let i: usize = 0;
    while (i < units.len) : (i += 1) {
        const c: u16 = units[i];
        if (c >= 0xD800 && c <= 0xDBFF) {
            if (i + 1 < units.len) {
                const next: u16 = units[i + 1];
                if (next >= 0xDC00 && next <= 0xDFFF) {
                    fixed[i] = c;
                    fixed[i + 1] = next;
                    i += 1;
                    continue;
                }
            }
            fixed[i] = 0xFFFD;
        } else if (c >= 0xDC00 && c <= 0xDFFF) {
            fixed[i] = 0xFFFD;
        } else {
            fixed[i] = c;
        }
    }
    const fixed_js = unsafe { JS_NewStringUTF16(ctx, fixed.ptr, fixed.len) };
    if (jsIsException(fixed_js)) {
        * = JS_GetException(ctx);
        return valueToSlice(ctx, val, alloc);
    }
    defer JS_FreeValue(ctx, fixed_js);
    return valueToSlice(ctx, fixed_js, alloc);
}


fn mcIsValidToolName(name: []const u8): bool {
    if (name.len == 0 || name.len > 128) return false;
    let i: usize = 0;
    while (i < name.len) : (i += 1) {
        const c = name[i];
        const ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        if (!ok) return false;
    }
    return true;
}


fn mcParseValidOrigin(ctx: *JSContext, raw_val: JSValue, require_trustworthy: bool, alloc: std.mem.Allocator): ([]u8)? {
    if (jsIsUndefined(raw_val) || jsIsNull(raw_val)) return null;
    if (mcHasUnpairedSurrogate(ctx, raw_val)) return null;

    const raw_slice = valueToSlice(ctx, raw_val, alloc) orelse return null;
    defer unsafe { alloc.free(raw_slice); }
    if (raw_slice.len == 0) return null;
    if (std.mem.eql(u8, raw_slice, "null") || std.mem.eql(u8, raw_slice, "*")) return null;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = getPropCStr(ctx, g, "URL");
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return null;

    const str_js = jsNewString(ctx, raw_slice);
    defer JS_FreeValue(ctx, str_js);
    let args: [1]JSValue = [str_js];
    const url_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&args[0])) };
    if (jsIsException(url_obj)) {
        * = JS_GetException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, url_obj);

    const origin_s = getPropSliceString(ctx, url_obj, "origin", alloc) orelse return null;
    if (origin_s.len == 0 || std.mem.eql(u8, origin_s, "null")) {
        unsafe { alloc.free(origin_s); }
        return null;
    }

    const host_s = getPropSliceString(ctx, url_obj, "hostname", alloc) orelse {
        unsafe { alloc.free(origin_s); }
        return null;
    };
    defer unsafe { alloc.free(host_s); }
    if (host_s.len == 0 || host_s[0] == '.') {
        unsafe { alloc.free(origin_s); }
        return null;
    }
    if (std.mem.indexOf(u8, host_s, "\xEF\xBF\xBD") != null) {
        unsafe { alloc.free(origin_s); }
        return null;
    }

    if (require_trustworthy) {
        const proto_s = getPropSliceString(ctx, url_obj, "protocol", alloc) orelse {
            unsafe { alloc.free(origin_s); }
            return null;
        };
        defer unsafe { alloc.free(proto_s); }
        let trustworthy = false;
        if (std.mem.eql(u8, proto_s, "https:") || std.mem.eql(u8, proto_s, "wss:")) {
            trustworthy = true;
        } else if (std.mem.eql(u8, proto_s, "http:")) {
            if (std.mem.eql(u8, host_s, "localhost") ||
                std.mem.eql(u8, host_s, "127.0.0.1") ||
                std.mem.eql(u8, host_s, "[::1]") ||
                std.mem.endsWith(u8, host_s, ".localhost") ||
                std.mem.startsWith(u8, host_s, "127."))
            {
                trustworthy = true;
            }
        }
        if (!trustworthy) {
            unsafe { alloc.free(origin_s); }
            return null;
        }
    }
    return origin_s;
}


fn mcIsAboutBlankOrSrcdoc(ctx: *JSContext, doc: JSValue): bool {
    if (!jsIsObj(doc)) return false;
    const alloc = std.heap.c_allocator;
    if (u := getPropSliceString(ctx, doc, "URL", alloc)) {
        defer unsafe { alloc.free(u); }
        if (u.len == 0 || std.mem.eql(u8, u, "about:blank") || std.mem.eql(u8, u, "about:srcdoc")) return true;
        return false;
    }
    if (u2 := getPropSliceString(ctx, doc, "documentURI", alloc)) {
        defer unsafe { alloc.free(u2); }
        if (u2.len == 0 || std.mem.eql(u8, u2, "about:blank") || std.mem.eql(u8, u2, "about:srcdoc")) return true;
        return false;
    }
    return false;
}


fn mcGetDocOrigin(ctx: *JSContext, doc: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    const win = mcGetDocWindow(ctx, doc);
    defer JS_FreeValue(ctx, win);
    const fe = mcGetFrameElement(ctx, doc, win);
    defer JS_FreeValue(ctx, fe);

    if (jsIsObj(win)) {
        const os1 = getPropCStr(ctx, win, "_opaqueSandbox");
        const is_os1 = jsToBool(ctx, os1);
        JS_FreeValue(ctx, os1);
        if (is_os1) return unsafe { alloc.dupe(u8, "null") } catch null;
    }
    if (jsIsObj(fe)) {
        const os2 = getPropCStr(ctx, fe, "_opaqueSandbox");
        const is_os2 = jsToBool(ctx, os2);
        JS_FreeValue(ctx, os2);
        if (is_os2) return unsafe { alloc.dupe(u8, "null") } catch null;
    }

    const inherit_blank = jsIsObj(fe) && mcIsAboutBlankOrSrcdoc(ctx, doc);

    if (jsIsObj(win)) {
        if (s := getPropSliceString(ctx, win, "origin", alloc)) {
            if (s.len > 0 && !(inherit_blank && std.mem.eql(u8, s, "null"))) return s;
            unsafe { alloc.free(s); }
        }
        const loc = getPropCStr(ctx, win, "location");
        defer JS_FreeValue(ctx, loc);
        if (jsIsObj(loc)) {
            if (s := getPropSliceString(ctx, loc, "origin", alloc)) {
                if (s.len > 0 && !(inherit_blank && std.mem.eql(u8, s, "null"))) return s;
                unsafe { alloc.free(s); }
            }
        }
    }
    if (jsIsObj(doc)) {
        const dloc = getPropCStr(ctx, doc, "location");
        defer JS_FreeValue(ctx, dloc);
        if (jsIsObj(dloc)) {
            if (s := getPropSliceString(ctx, dloc, "origin", alloc)) {
                if (s.len > 0 && !(inherit_blank && std.mem.eql(u8, s, "null"))) return s;
                unsafe { alloc.free(s); }
            }
        }
    }
    if (inherit_blank) {
        const owner_doc = getPropCStr(ctx, fe, "ownerDocument");
        defer JS_FreeValue(ctx, owner_doc);
        if (jsIsObj(owner_doc) && !jsStrictEq(owner_doc, doc)) {
            if (po := mcGetDocOrigin(ctx, owner_doc, alloc)) return po;
        }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (s := getPropSliceString(ctx, g, "origin", alloc)) {
        if (s.len > 0) return s;
        unsafe { alloc.free(s); }
    }
    const gloc = getPropCStr(ctx, g, "location");
    defer JS_FreeValue(ctx, gloc);
    if (jsIsObj(gloc)) {
        if (s := getPropSliceString(ctx, gloc, "origin", alloc)) {
            if (s.len > 0) return s;
            unsafe { alloc.free(s); }
        }
    }
    return unsafe { alloc.dupe(u8, "null") } catch null;
}


fn mcIsToolsPolicyAllowed(ctx: *JSContext, doc: JSValue): bool {
    const alloc = std.heap.c_allocator;
    const win = mcGetDocWindow(ctx, doc);
    defer JS_FreeValue(ctx, win);
    const fe = mcGetFrameElement(ctx, doc, win);
    defer JS_FreeValue(ctx, fe);
    if (!jsIsObj(fe)) return true;

    const cur_origin = mcGetDocOrigin(ctx, doc, alloc) orelse return false;
    defer unsafe { alloc.free(cur_origin); }

    let parent_origin: []u8 = [];
    {
        const owner_doc = getPropCStr(ctx, fe, "ownerDocument");
        defer JS_FreeValue(ctx, owner_doc);
        if (jsIsObj(owner_doc)) {
            if (po := mcGetDocOrigin(ctx, owner_doc, alloc)) parent_origin = po;
        }
    }
    if (parent_origin.len == 0 && jsIsObj(win)) {
        const pwin = getPropCStr(ctx, win, "parent");
        defer JS_FreeValue(ctx, pwin);
        if (jsIsObj(pwin)) {
            const pdoc = getPropCStr(ctx, pwin, "document");
            defer JS_FreeValue(ctx, pdoc);
            if (po := mcGetDocOrigin(ctx, pdoc, alloc)) parent_origin = po;
        }
    }
    defer if (parent_origin.len > 0) unsafe { alloc.free(parent_origin); }

    const same_origin = parent_origin.len > 0 && !std.mem.eql(u8, cur_origin, "null") && std.mem.eql(u8, cur_origin, parent_origin);

    let allow_str: []u8 = [];
    const get_attr = getPropCStr(ctx, fe, "getAttribute");
    defer JS_FreeValue(ctx, get_attr);
    if (JS_IsFunction(ctx, get_attr)) {
        const k = jsNewString(ctx, "allow");
        defer JS_FreeValue(ctx, k);
        let a_args: [1]JSValue = [k];
        const av = unsafe { JS_Call(ctx, get_attr, fe, 1, @ptrCast(&a_args[0])) };
        if (jsIsException(av)) {
            * = JS_GetException(ctx);
        } else {
            defer JS_FreeValue(ctx, av);
            if (!jsIsNull(av) && !jsIsUndefined(av)) {
                if (s := valueToSlice(ctx, av, alloc)) allow_str = s;
            }
        }
    }
    if (allow_str.len == 0) {
        if (s := getPropSliceString(ctx, fe, "allow", alloc)) allow_str = s;
    }
    defer if (allow_str.len > 0) unsafe { alloc.free(allow_str); }

    if (allow_str.len == 0) return same_origin;

    // Parse semicolon-separated allow directives
    let found_tools = false;
    let tools_allowed = false;
    let pos: usize = 0;
    while (pos < allow_str.len) {
        let end = pos;
        while (end < allow_str.len && allow_str[end] != ';') : (end += 1) {}
        const seg = std.mem.trim(u8, allow_str[pos..end], " \t\r\n");
        pos = if (end < allow_str.len) end + 1 else allow_str.len;
        if (seg.len == 0) continue;

        let tok_end: usize = 0;
        while (tok_end < seg.len && seg[tok_end] != ' ' && seg[tok_end] != '\t') : (tok_end += 1) {}
        const feature = seg[0..tok_end];
        if (!std.ascii.eqlIgnoreCase(feature, "tools")) continue;

        found_tools = true;
        tools_allowed = false;
        const rest = std.mem.trim(u8, seg[tok_end..], " \t\r\n");
        if (rest.len == 0) {
            tools_allowed = true;
            continue;
        }
        let rpos: usize = 0;
        while (rpos < rest.len) {
            while (rpos < rest.len && (rest[rpos] == ' ' || rest[rpos] == '\t')) : (rpos += 1) {}
            if (rpos >= rest.len) break;
            let rend = rpos;
            while (rend < rest.len && rest[rend] != ' ' && rest[rend] != '\t') : (rend += 1) {}
            const tok = rest[rpos..rend];
            rpos = rend;
            if (std.mem.eql(u8, tok, "*")) {
                tools_allowed = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "'none'")) {
                tools_allowed = false;
                break;
            } else if (std.ascii.eqlIgnoreCase(tok, "'self'")) {
                if (same_origin) tools_allowed = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "'src'")) {
                tools_allowed = true;
            } else {
                const tok_js = jsNewString(ctx, tok);
                defer JS_FreeValue(ctx, tok_js);
                if (tok_origin := mcParseValidOrigin(ctx, tok_js, false, alloc)) {
                    defer unsafe { alloc.free(tok_origin); }
                    if (std.mem.eql(u8, tok_origin, cur_origin)) {
                        tools_allowed = true;
                    }
                }
            }
        }
    }

    if (found_tools) return tools_allowed;
    return same_origin;
}


fn mcIsToolVisibleTo(
    tool_mc: JSValue,
    tool_origin: []const u8,
    exposed_to: *const ManagedVec<[]u8>,
    target_mc: JSValue,
    target_origin: []const u8,
): bool {
    if (jsStrictEq(tool_mc, target_mc)) return true;
    if (std.mem.eql(u8, tool_origin, "null") || std.mem.eql(u8, target_origin, "null")) return false;
    if (std.mem.eql(u8, tool_origin, target_origin)) return true;
    let i: usize = 0;
    while (i < exposed_to.items.len) : (i += 1) {
        if (std.mem.eql(u8, exposed_to.items[i], target_origin)) return true;
    }
    return false;
}


fn mcBroadcastToolChange(
    ctx: *JSContext,
    source_mc: JSValue,
    tool_origin: []const u8,
    exposed_to: *const ManagedVec<[]u8>,
) {
    const alloc = std.heap.c_allocator;
    const src_doc = mcGetDoc(ctx, source_mc);
    defer JS_FreeValue(ctx, src_doc);
    if (!mcIsDocDetached(ctx, src_doc)) {
        dispatchToolChangeEvent(ctx, source_mc);
    }

    const src_win = mcGetDocWindow(ctx, src_doc);
    defer JS_FreeValue(ctx, src_win);
    const top_win = mcGetTopWindow(ctx, src_win);
    defer JS_FreeValue(ctx, top_win);
    if (!jsIsObj(top_win)) return;

    const nodes = getPropCStr(ctx, top_win, "__capsurf_mc_nodes");
    defer JS_FreeValue(ctx, nodes);
    if (!JS_IsArray(nodes)) return;

    const len_v = getPropCStr(ctx, nodes, "length");
    let len: i32 = 0;
    * = JS_ToInt32(ctx, &len, len_v);
    JS_FreeValue(ctx, len_v);

    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const other_mc = JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(i)));
        defer JS_FreeValue(ctx, other_mc);
        if (!jsIsObj(other_mc) || jsStrictEq(other_mc, source_mc)) continue;

        const other_doc = mcGetDoc(ctx, other_mc);
        defer JS_FreeValue(ctx, other_doc);
        if (mcIsDocDetached(ctx, other_doc)) continue;
        if (!mcIsToolsPolicyAllowed(ctx, other_doc)) continue;

        const other_origin = mcGetDocOrigin(ctx, other_doc, alloc) orelse continue;
        defer unsafe { alloc.free(other_origin); }
        if (mcIsToolVisibleTo(source_mc, tool_origin, exposed_to, other_mc, other_origin)) {
            dispatchToolChangeEvent(ctx, other_mc);
        }
    }
}


fn mcDispatchToolEvent(ctx: *JSContext, target_mc: JSValue, ev_type: []const u8, tool_name: []const u8) {
    if (!jsIsObj(target_mc)) return;

    const doc = mcGetDoc(ctx, target_mc);
    defer JS_FreeValue(ctx, doc);
    const target_win = mcGetDocWindow(ctx, doc);
    defer JS_FreeValue(ctx, target_win);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    let ev_ctor = jsUndefined();
    if (std.mem.eql(u8, ev_type, "toolactivated")) {
        if (jsIsObj(target_win)) ev_ctor = getPropCStr(ctx, target_win, "ToolActivatedEvent");
        if (!JS_IsFunction(ctx, ev_ctor)) {
            JS_FreeValue(ctx, ev_ctor);
            ev_ctor = getPropCStr(ctx, g, "ToolActivatedEvent");
        }
    } else if (std.mem.eql(u8, ev_type, "toolcancel")) {
        if (jsIsObj(target_win)) ev_ctor = getPropCStr(ctx, target_win, "ToolCancelEvent");
        if (!JS_IsFunction(ctx, ev_ctor)) {
            JS_FreeValue(ctx, ev_ctor);
            ev_ctor = getPropCStr(ctx, g, "ToolCancelEvent");
        }
    }
    let used_fallback_event = false;
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        used_fallback_event = true;
        ev_ctor = if (jsIsObj(target_win)) getPropCStr(ctx, target_win, "Event") else jsUndefined();
        if (!JS_IsFunction(ctx, ev_ctor)) {
            JS_FreeValue(ctx, ev_ctor);
            ev_ctor = getPropCStr(ctx, g, "Event");
        }
    }
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;

    const type_js = jsNewString(ctx, ev_type);
    defer JS_FreeValue(ctx, type_js);
    const init_dict = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_dict);
    unsafe { * = JS_SetPropertyStr(ctx, init_dict, "toolName", jsNewString(ctx, tool_name)); }

    let ev_args: [2]JSValue = [type_js, init_dict];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&ev_args[0])) };
    if (jsIsException(ev)) {
        * = JS_GetException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, ev);
    if (used_fallback_event) {
        unsafe { * = JS_SetPropertyStr(ctx, ev, "toolName", jsNewString(ctx, tool_name)); }
    }

    const dte = getPropCStr(ctx, g, "__capsurf_dispatchTrustedEvent");
    defer JS_FreeValue(ctx, dte);
    if (JS_IsFunction(ctx, dte)) {
        let dte_args: [2]JSValue = [target_mc, ev];
        const r = unsafe { JS_Call(ctx, dte, jsUndefined(), 2, @ptrCast(&dte_args[0])) };
        if (jsIsException(r)) {
            * = JS_GetException(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
        return;
    }

    const disp_fn = getPropCStr(ctx, target_mc, "dispatchEvent");
    defer JS_FreeValue(ctx, disp_fn);
    if (!JS_IsFunction(ctx, disp_fn)) return;
    let call_args: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, disp_fn, target_mc, 1, @ptrCast(&call_args[0])) };
    if (jsIsException(r)) {
        * = JS_GetException(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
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

// Closure data[0]=mc_self, data[1]=tool_id_num, data[2]=signal, data[3]=reject_fn, data[4]=state_obj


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
    const tool_id_val = unsafe { func_data[1] };
    const signal = unsafe { func_data[2] };
    const reject_fn = unsafe { func_data[3] };
    const state_obj = unsafe { func_data[4] };

    const settled_val = getPropCStr(ctx, state_obj, "settled");
    const was_settled = jsToBool(ctx, settled_val);
    JS_FreeValue(ctx, settled_val);

    let tid_f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &tid_f, tool_id_val);
    const tool_id: u64 = if (tid_f > 0.0) @as(u64, @intFromFloat(tid_f)) else 0;

    const alloc = std.heap.c_allocator;
    let deleted_name: []u8 = [];
    let deleted_origin: []u8 = [];
    let deleted_exposed = ManagedVec<[]u8>.init(alloc);
    defer if (deleted_name.len > 0) unsafe { alloc.free(deleted_name); }
    defer if (deleted_origin.len > 0) unsafe { alloc.free(deleted_origin); }
    defer {
        let k: usize = 0;
        while (k < deleted_exposed.items.len) : (k += 1) {
            unsafe { alloc.free(deleted_exposed.items[k]); }
        }
        deleted_exposed.deinit();
    }

    let did_delete = false;
    if (data := getOrInitModelContextData(ctx, mc_self)) {
        if (idx := mcFindIndexById(data, tool_id)) {
            const ent = &data.tools.items[idx];
            if (dn := unsafe { alloc.dupe(u8, ent.name) } catch null) deleted_name = dn;
            if (do := unsafe { alloc.dupe(u8, ent.origin) } catch null) deleted_origin = do;
            let ei: usize = 0;
            while (ei < ent.exposed_to.items.len) : (ei += 1) {
                if (ec := unsafe { alloc.dupe(u8, ent.exposed_to.items[ei]) } catch null) {
                    deleted_exposed.push(ec) catch unsafe { alloc.free(ec); }
                }
            }
            mcDeleteToolByIndex(ctx, data, idx);
            did_delete = true;
        }
    }

    if (did_delete) {
        deleteGlobalToolProp(ctx, deleted_name);
        mcBroadcastToolChange(ctx, mc_self, deleted_origin, &deleted_exposed);
    }

    if (was_settled) return jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }

    const reason = getPropCStr(ctx, signal, "reason");
    let rej_arg = jsUndefined();
    if (!jsIsUndefined(reason) && !jsIsNull(reason)) {
        rej_arg = reason;
    } else {
        JS_FreeValue(ctx, reason);
        rej_arg = mcNewDOMExceptionObj(ctx, mc_self, "AbortError", "This operation was aborted");
    }
    defer JS_FreeValue(ctx, rej_arg);

    let call_args: [1]JSValue = [rej_arg];
    const r = unsafe { JS_Call(ctx, reject_fn, jsUndefined(), 1, @ptrCast(&call_args[0])) };
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

// Closure data[0]=mc_self, data[1]=resolve_fn, data[2]=state_obj, data[3]=tool_id_num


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
    const tool_id_val = unsafe { func_data[3] };

    const settled_val = getPropCStr(ctx, state_obj, "settled");
    const was_settled = jsToBool(ctx, settled_val);
    JS_FreeValue(ctx, settled_val);
    if (was_settled) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }

    let tid_f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &tid_f, tool_id_val);
    const tool_id: u64 = if (tid_f > 0.0) @as(u64, @intFromFloat(tid_f)) else 0;

    if (data := getOrInitModelContextData(ctx, mc_self)) {
        if (idx := mcFindIndexById(data, tool_id)) {
            const ent = &data.tools.items[idx];
            mcBroadcastToolChange(ctx, mc_self, ent.origin, &ent.exposed_to);
        } else {
            dispatchToolChangeEvent(ctx, mc_self);
        }
    } else {
        dispatchToolChangeEvent(ctx, mc_self);
    }

    let call_args: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&call_args[0])) };
    JS_FreeValue(ctx, r);
    return jsUndefined();
}


@c fn qjs_mc_register_tool(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const doc = mcGetDoc(ctx, this_val);
    defer JS_FreeValue(ctx, doc);

    // 1. Detached frame check
    if (mcIsDocDetached(ctx, doc)) {
        return mcRejectDOMException(ctx, this_val, "InvalidStateError", "Cannot registerTool on a detached document");
    }

    // 2. Permissions policy check
    if (!mcIsToolsPolicyAllowed(ctx, doc)) {
        return mcRejectDOMException(ctx, this_val, "NotAllowedError", "tools permissions policy is not allowed");
    }

    const tool = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!jsIsObj(tool)) {
        return mcRejectTypeError(ctx, "registerTool: tool must be an object");
    }

    const alloc = std.heap.c_allocator;

    // 3. Extract required fields: name, execute, description, title
    const raw_name_val = getPropCStr(ctx, tool, "name");
    defer JS_FreeValue(ctx, raw_name_val);
    if (jsIsUndefined(raw_name_val)) {
        return mcRejectTypeError(ctx, "registerTool: tool.name is required");
    }
    const name_slice = valueToSlice(ctx, raw_name_val, alloc) orelse return mcRejectTypeError(ctx, "registerTool: invalid tool.name");
    defer unsafe { alloc.free(name_slice); }

    const exec_fn = getPropCStr(ctx, tool, "execute");
    defer JS_FreeValue(ctx, exec_fn);
    if (!JS_IsFunction(ctx, exec_fn)) {
        return mcRejectTypeError(ctx, "registerTool: tool.execute must be a function");
    }

    // 4. Validate & serialize inputSchema BEFORE checking signal.aborted!
    const raw_schema = getPropCStr(ctx, tool, "inputSchema");
    defer JS_FreeValue(ctx, raw_schema);
    let has_schema = false;
    let schema_json: []u8 = [];
    defer if (schema_json.len > 0) unsafe { alloc.free(schema_json); }

    if (!jsIsUndefined(raw_schema)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const json_obj = getPropCStr(ctx, g, "JSON");
        defer JS_FreeValue(ctx, json_obj);
        const stringify_fn = getPropCStr(ctx, json_obj, "stringify");
        defer JS_FreeValue(ctx, stringify_fn);
        if (!JS_IsFunction(ctx, stringify_fn)) {
            return mcRejectTypeError(ctx, "registerTool: JSON.stringify unavailable");
        }
        let s_args: [1]JSValue = [raw_schema];
        const s_res = unsafe { JS_Call(ctx, stringify_fn, json_obj, 1, @ptrCast(&s_args[0])) };
        if (jsIsException(s_res)) {
            * = JS_GetException(ctx);
            return mcRejectTypeError(ctx, "registerTool: inputSchema is not JSON serializable");
        }
        defer JS_FreeValue(ctx, s_res);
        if (jsIsUndefined(s_res)) {
            return mcRejectTypeError(ctx, "registerTool: inputSchema serialized to undefined");
        }
        const ss = valueToSlice(ctx, s_res, alloc) orelse return mcRejectTypeError(ctx, "registerTool: inputSchema serialization failed");
        schema_json = ss;
        has_schema = true;
    }

    // 5. Validate tool name format (InvalidStateError)
    if (!mcIsValidToolName(name_slice)) {
        return mcRejectDOMException(ctx, this_val, "InvalidStateError", "registerTool: invalid tool name");
    }

    // 6. Check options.signal.aborted BEFORE validating exposedTo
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
            return mcRejectDOMException(ctx, this_val, "AbortError", "This operation was aborted");
        }
    }

    // 7. Validate options.exposedTo origins (SecurityError)
    let exposed_list = ManagedVec<[]u8>.init(alloc);
    let exposed_owned = true;
    defer if (exposed_owned) {
        let ei: usize = 0;
        while (ei < exposed_list.items.len) : (ei += 1) {
            unsafe { alloc.free(exposed_list.items[ei]); }
        }
        exposed_list.deinit();
    }

    if (jsIsObj(options)) {
        const raw_exposed = getPropCStr(ctx, options, "exposedTo");
        defer JS_FreeValue(ctx, raw_exposed);
        if (!jsIsUndefined(raw_exposed) && !jsIsNull(raw_exposed)) {
            const len_v = getPropCStr(ctx, raw_exposed, "length");
            let elen: i32 = 0;
            * = JS_ToInt32(ctx, &elen, len_v);
            JS_FreeValue(ctx, len_v);
            let ei: i32 = 0;
            while (ei < elen) : (ei += 1) {
                const item = JS_GetPropertyUint32(ctx, raw_exposed, @as(u32, @intCast(ei)));
                defer JS_FreeValue(ctx, item);
                const parsed_orig = mcParseValidOrigin(ctx, item, true, alloc) orelse {
                    return mcRejectDOMException(ctx, this_val, "SecurityError", "registerTool: invalid or insecure origin in exposedTo");
                };
                exposed_list.push(parsed_orig) catch {
                    unsafe { alloc.free(parsed_orig); }
                    return jsException();
                };
            }
        }
    }

    // 8. Duplicate tool registration check (InvalidStateError)
    let data = getOrInitModelContextData(ctx, this_val) orelse return jsException();
    if (mcFindIndex(data, name_slice) != null) {
        return mcRejectDOMException(ctx, this_val, "InvalidStateError", "registerTool: tool with this name is already registered");
    }

    // 9. Extract description, USVString title, annotations, origin
    const raw_desc = getPropCStr(ctx, tool, "description");
    defer JS_FreeValue(ctx, raw_desc);
    let desc_copy: []u8 = [];
    if (!jsIsUndefined(raw_desc) && !jsIsNull(raw_desc)) {
        desc_copy = mcToUSVSlice(ctx, raw_desc, alloc) orelse (unsafe { alloc.dupe(u8, "") } catch return jsException());
    } else {
        desc_copy = unsafe { alloc.dupe(u8, "") } catch return jsException();
    }

    const raw_title = getPropCStr(ctx, tool, "title");
    defer JS_FreeValue(ctx, raw_title);
    let title_copy: []u8 = [];
    if (!jsIsUndefined(raw_title)) {
        title_copy = mcToUSVSlice(ctx, raw_title, alloc) orelse (unsafe { alloc.dupe(u8, "") } catch return jsException());
    } else {
        title_copy = unsafe { alloc.dupe(u8, "") } catch return jsException();
    }

    const raw_ann = getPropCStr(ctx, tool, "annotations");
    defer JS_FreeValue(ctx, raw_ann);
    let has_annotations = false;
    let read_only_hint = false;
    let untrusted_content_hint = false;
    let consequential_hint = false;
    let debugging_hint = false;
    if (!jsIsUndefined(raw_ann) && !jsIsNull(raw_ann) && jsIsObj(raw_ann)) {
        has_annotations = true;
        const ro = getPropCStr(ctx, raw_ann, "readOnlyHint");
        read_only_hint = jsToBool(ctx, ro);
        JS_FreeValue(ctx, ro);
        const uc = getPropCStr(ctx, raw_ann, "untrustedContentHint");
        untrusted_content_hint = jsToBool(ctx, uc);
        JS_FreeValue(ctx, uc);
        const cq = getPropCStr(ctx, raw_ann, "consequentialHint");
        consequential_hint = jsToBool(ctx, cq);
        JS_FreeValue(ctx, cq);
        const dbg = getPropCStr(ctx, raw_ann, "debugging");
        debugging_hint = jsToBool(ctx, dbg);
        JS_FreeValue(ctx, dbg);
    }

    const doc_origin = mcGetDocOrigin(ctx, doc, alloc) orelse (unsafe { alloc.dupe(u8, "null") } catch return jsException());
    const name_copy = unsafe { alloc.dupe(u8, name_slice) } catch {
        unsafe { alloc.free(desc_copy); }
        unsafe { alloc.free(title_copy); }
        unsafe { alloc.free(doc_origin); }
        return jsException();
    };
    const schema_copy: []u8 = if (has_schema) (unsafe { alloc.dupe(u8, schema_json) } catch {
        unsafe { alloc.free(name_copy); }
        unsafe { alloc.free(desc_copy); }
        unsafe { alloc.free(title_copy); }
        unsafe { alloc.free(doc_origin); }
        return jsException();
    }) else [];

    const tool_id = g_mc_next_tool_id;
    g_mc_next_tool_id += 1;

    data.tools.push(ToolEntry{
        id: tool_id,
        name: name_copy,
        title: title_copy,
        description: desc_copy,
        has_schema: has_schema,
        input_schema_json: schema_copy,
        has_annotations: has_annotations,
        read_only_hint: read_only_hint,
        untrusted_content_hint: untrusted_content_hint,
        consequential_hint: consequential_hint,
        debugging_hint: debugging_hint,
        origin: doc_origin,
        exposed_to: exposed_list,
        tool_val: JS_DupValue(ctx, tool),
    }) catch {
        unsafe { alloc.free(name_copy); }
        unsafe { alloc.free(desc_copy); }
        unsafe { alloc.free(title_copy); }
        unsafe { alloc.free(doc_origin); }
        if (schema_copy.len > 0) unsafe { alloc.free(schema_copy); }
        return jsException();
    };
    exposed_owned = false;

    mcRegisterInFrameTree(ctx, this_val);

    let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&resolving[0])) };
    if (jsIsException(promise)) return promise;
    defer JS_FreeValue(ctx, resolving[0]);
    defer JS_FreeValue(ctx, resolving[1]);

    const state_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, state_obj);
    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(false)); }

    const tool_id_js = jsFloat(@as(f64, @floatFromInt(tool_id)));

    if (jsIsObj(signal)) {
        const add_ev = getPropCStr(ctx, signal, "addEventListener");
        defer JS_FreeValue(ctx, add_ev);
        if (JS_IsFunction(ctx, add_ev)) {
            let abort_data: [5]JSValue = [this_val, tool_id_js, signal, resolving[1], state_obj];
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
        let mt_data: [4]JSValue = [this_val, resolving[0], state_obj, tool_id_js];
        const on_mt = unsafe { JS_NewCFunctionData2(ctx, qjs_mc_register_on_microtask, "onmicrotask", 0, 0, 4, @ptrCast(&mt_data[0])) };
        defer JS_FreeValue(ctx, on_mt);
        let then_args: [1]JSValue = [on_mt];
        const then_r = unsafe { JS_Call(ctx, then_fn, resolved_p, 1, @ptrCast(&then_args[0])) };
        if (jsIsException(then_r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, then_r);
    }

    return promise;
}


@c fn qjs_mc_unregister_tool(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const doc = mcGetDoc(ctx, this_val);
    defer JS_FreeValue(ctx, doc);
    if (mcIsDocDetached(ctx, doc)) {
        return mcRejectDOMException(ctx, this_val, "InvalidStateError", "Cannot unregisterTool on a detached document");
    }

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
    defer if (key.len > 0) unsafe { alloc.free(key); }

    if (data := getOrInitModelContextData(ctx, this_val)) {
        if (idx := mcFindIndex(data, key)) {
            const ent = &data.tools.items[idx];
            const orig_copy = unsafe { alloc.dupe(u8, ent.origin) } catch return jsException();
            defer unsafe { alloc.free(orig_copy); }
            let exp_copy = ManagedVec<[]u8>.init(alloc);
            defer {
                let k: usize = 0;
                while (k < exp_copy.items.len) : (k += 1) unsafe { alloc.free(exp_copy.items[k]); }
                exp_copy.deinit();
            }
            let ei: usize = 0;
            while (ei < ent.exposed_to.items.len) : (ei += 1) {
                if (ec := unsafe { alloc.dupe(u8, ent.exposed_to.items[ei]) } catch null) {
                    exp_copy.push(ec) catch unsafe { alloc.free(ec); }
                }
            }
            mcDeleteToolByIndex(ctx, data, idx);
            deleteGlobalToolProp(ctx, key);
            mcBroadcastToolChange(ctx, this_val, orig_copy, &exp_copy);
        }
    }
    return makePromiseResolved(ctx, jsUndefined());
}


fn mcOriginInList(list: *const ManagedVec<[]u8>, target: []const u8): bool {
    let i: usize = 0;
    while (i < list.items.len) : (i += 1) {
        if (std.mem.eql(u8, list.items[i], target)) return true;
    }
    return false;
}


@c fn qjs_mc_get_tools(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const caller_doc = mcGetDoc(ctx, this_val);
    defer JS_FreeValue(ctx, caller_doc);

    // 1. Detached frame check
    if (mcIsDocDetached(ctx, caller_doc)) {
        return mcRejectDOMException(ctx, this_val, "InvalidStateError", "Cannot call getTools on a detached document");
    }

    // 2. Permissions policy check
    if (!mcIsToolsPolicyAllowed(ctx, caller_doc)) {
        return mcRejectDOMException(ctx, this_val, "NotAllowedError", "tools permissions policy is not allowed");
    }

    // 3. Validate options.fromOrigins
    let from_origins = ManagedVec<[]u8>.init(alloc);
    defer {
        let fi: usize = 0;
        while (fi < from_origins.items.len) : (fi += 1) unsafe { alloc.free(from_origins.items[fi]); }
        from_origins.deinit();
    }

    if (argc >= 1) {
        const opts = unsafe { argv[0] };
        if (jsIsObj(opts)) {
            const raw_from = getPropCStr(ctx, opts, "fromOrigins");
            defer JS_FreeValue(ctx, raw_from);
            if (!jsIsUndefined(raw_from) && !jsIsNull(raw_from)) {
                const len_v = getPropCStr(ctx, raw_from, "length");
                let flen: i32 = 0;
                * = JS_ToInt32(ctx, &flen, len_v);
                JS_FreeValue(ctx, len_v);
                let fi: i32 = 0;
                while (fi < flen) : (fi += 1) {
                    const item = JS_GetPropertyUint32(ctx, raw_from, @as(u32, @intCast(fi)));
                    defer JS_FreeValue(ctx, item);
                    const parsed_orig = mcParseValidOrigin(ctx, item, true, alloc) orelse {
                        return mcRejectDOMException(ctx, this_val, "SecurityError", "getTools: invalid or insecure origin in fromOrigins");
                    };
                    from_origins.push(parsed_orig) catch {
                        unsafe { alloc.free(parsed_orig); }
                        return jsException();
                    };
                }
            }
        }
    }

    const caller_origin = mcGetDocOrigin(ctx, caller_doc, alloc) orelse (unsafe { alloc.dupe(u8, "null") } catch return jsException());
    defer unsafe { alloc.free(caller_origin); }

    // Sync declarative <form toolname=...> elements before listing tools
    {
        const g_sync = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g_sync);
        const sync_fn = getPropCStr(ctx, g_sync, "__capsurf_syncDeclarativeForms");
        defer JS_FreeValue(ctx, sync_fn);
        if (JS_IsFunction(ctx, sync_fn)) {
            let sync_args: [1]JSValue = [caller_doc];
            const sr = unsafe { JS_Call(ctx, sync_fn, jsUndefined(), 1, @ptrCast(&sync_args[0])) };
            if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
        }
    }

    mcRegisterInFrameTree(ctx, this_val);

    const caller_win = mcGetDocWindow(ctx, caller_doc);
    defer JS_FreeValue(ctx, caller_win);
    const top_win = mcGetTopWindow(ctx, caller_win);
    defer JS_FreeValue(ctx, top_win);

    // 4. Collect all visible tools across the frame tree
    let candidates = ManagedVec<McToolCandidate>.init(alloc);
    defer {
        let ci: usize = 0;
        while (ci < candidates.items.len) : (ci += 1) {
            JS_FreeValue(ctx, candidates.items[ci].mc);
        }
        candidates.deinit();
    }

    const nodes = if (jsIsObj(top_win)) getPropCStr(ctx, top_win, "__capsurf_mc_nodes") else jsUndefined();
    defer JS_FreeValue(ctx, nodes);
    if (JS_IsArray(nodes)) {
        const nlen_v = getPropCStr(ctx, nodes, "length");
        let nlen: i32 = 0;
        * = JS_ToInt32(ctx, &nlen, nlen_v);
        JS_FreeValue(ctx, nlen_v);

        let ni: i32 = 0;
        while (ni < nlen) : (ni += 1) {
            const node_mc = JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(ni)));
            if (!jsIsObj(node_mc)) {
                JS_FreeValue(ctx, node_mc);
                continue;
            }
            const node_doc = mcGetDoc(ctx, node_mc);
            const node_detached = mcIsDocDetached(ctx, node_doc);
            JS_FreeValue(ctx, node_doc);
            if (node_detached) {
                JS_FreeValue(ctx, node_mc);
                continue;
            }

            if (data := getOrInitModelContextData(ctx, node_mc)) {
                let ti: usize = 0;
                while (ti < data.tools.items.len) : (ti += 1) {
                    const ent = &data.tools.items[ti];
                    const is_same_mc = jsStrictEq(node_mc, this_val);
                    const is_same_origin = is_same_mc || (!std.mem.eql(u8, caller_origin, "null") && std.mem.eql(u8, ent.origin, caller_origin));
                    let include = false;
                    if (is_same_origin) {
                        include = true;
                    } else if (mcIsToolVisibleTo(node_mc, ent.origin, &ent.exposed_to, this_val, caller_origin)) {
                        if (mcOriginInList(&from_origins, ent.origin)) {
                            include = true;
                        }
                    }
                    if (include) {
                        candidates.push(McToolCandidate{
                            mc: JS_DupValue(ctx, node_mc),
                            entry_idx: ti,
                            name: ent.name,
                        }) catch {};
                    }
                }
            }
            JS_FreeValue(ctx, node_mc);
        }
    }

    // 5. Sort lexicographically by name
    let si: usize = 1;
    while (si < candidates.items.len) : (si += 1) {
        const key_cand = candidates.items[si];
        let sj = si;
        while (sj > 0 && std.mem.order(u8, key_cand.name, candidates.items[sj - 1].name) == .lt) : (sj -= 1) {
            candidates.items[sj] = candidates.items[sj - 1];
        }
        candidates.items[sj] = key_cand;
    }

    // 6. Build RegisteredTool dictionaries
    const list = JS_NewArray(ctx);
    if (jsIsException(list)) return list;

    let out_i: u32 = 0;
    let ci: usize = 0;
    while (ci < candidates.items.len) : (ci += 1) {
        const cand = candidates.items[ci];
        const data = getOrInitModelContextData(ctx, cand.mc) orelse continue;
        if (cand.entry_idx >= data.tools.items.len) continue;
        const ent = &data.tools.items[cand.entry_idx];

        const item = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, item, "name", jsNewString(ctx, ent.name)); }
        unsafe { * = JS_SetPropertyStr(ctx, item, "title", jsNewString(ctx, ent.title)); }
        unsafe { * = JS_SetPropertyStr(ctx, item, "description", jsNewString(ctx, ent.description)); }
        if (ent.has_schema) {
            unsafe { * = JS_SetPropertyStr(ctx, item, "inputSchema", jsNewString(ctx, ent.input_schema_json)); }
        }
        unsafe { * = JS_SetPropertyStr(ctx, item, "origin", jsNewString(ctx, ent.origin)); }

        const ent_doc = mcGetDoc(ctx, cand.mc);
        const ent_win = mcGetDocWindow(ctx, ent_doc);
        JS_FreeValue(ctx, ent_doc);
        if (jsIsObj(ent_win)) {
            unsafe { * = JS_SetPropertyStr(ctx, item, "window", ent_win); }
        } else {
            JS_FreeValue(ctx, ent_win);
        }

        if (ent.has_annotations) {
            const ann_obj = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, ann_obj, "readOnlyHint", jsBool(ent.read_only_hint));
                * = JS_SetPropertyStr(ctx, ann_obj, "untrustedContentHint", jsBool(ent.untrusted_content_hint));
                * = JS_SetPropertyStr(ctx, ann_obj, "consequentialHint", jsBool(ent.consequential_hint));
                * = JS_SetPropertyStr(ctx, ann_obj, "debugging", jsBool(ent.debugging_hint));
                * = JS_SetPropertyStr(ctx, item, "annotations", ann_obj);
            }
        }

        * = JS_SetPropertyUint32(ctx, list, out_i, item);
        out_i += 1;
    }

    const p = makePromiseResolved(ctx, list);
    JS_FreeValue(ctx, list);
    return p;
}


fn mcClearWatchTimer(ctx: *JSContext, state_obj: JSValue) {
    const tid = getPropCStr(ctx, state_obj, "timerId");
    defer JS_FreeValue(ctx, tid);
    if (!jsIsUndefined(tid) && !jsIsNull(tid) && jsToBool(ctx, tid)) {
        unsafe { * = JS_SetPropertyStr(ctx, state_obj, "timerId", jsInt(0)); }
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const ci_fn = getPropCStr(ctx, g, "clearInterval");
        defer JS_FreeValue(ctx, ci_fn);
        if (JS_IsFunction(ctx, ci_fn)) {
            let args: [1]JSValue = [tid];
            const r = unsafe { JS_Call(ctx, ci_fn, g, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
        }
    }
}

// Closure data[0]=target_controller, data[1]=target_win, data[2]=tool_name_js, data[3]=target_mc


@c fn qjs_mc_exec_deferred_cancel(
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

    const target_ctrl = unsafe { func_data[0] };
    * = unsafe { func_data[1] };
    const tool_name_js = unsafe { func_data[2] };
    const target_mc = unsafe { func_data[3] };

    const abort_fn = getPropCStr(ctx, target_ctrl, "abort");
    defer JS_FreeValue(ctx, abort_fn);
    if (JS_IsFunction(ctx, abort_fn)) {
        const abort_err = mcNewDOMExceptionObj(ctx, target_mc, "AbortError", "The operation was aborted.");
        defer JS_FreeValue(ctx, abort_err);
        let a_args: [1]JSValue = [abort_err];
        const r = unsafe { JS_Call(ctx, abort_fn, target_ctrl, 1, @ptrCast(&a_args[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    }

    const alloc = std.heap.c_allocator;
    if (name_s := valueToSlice(ctx, tool_name_js, alloc)) {
        defer unsafe { alloc.free(name_s); }
        mcDispatchToolEvent(ctx, target_mc, "toolcancel", name_s);
    }
    return jsUndefined();
}

// Closure data[0]=state_obj, data[1]=reject_fn, data[2]=caller_signal, data[3]=caller_mc,
//         data[4]=target_ctrl, data[5]=target_win, data[6]=tool_name_js, data[7]=target_mc


@c fn qjs_mc_exec_on_caller_abort(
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

    const state_obj = unsafe { func_data[0] };
    const reject_fn = unsafe { func_data[1] };
    const caller_signal = unsafe { func_data[2] };
    const caller_mc = unsafe { func_data[3] };
    const target_ctrl = unsafe { func_data[4] };
    const target_win = unsafe { func_data[5] };
    const tool_name_js = unsafe { func_data[6] };
    const target_mc = unsafe { func_data[7] };

    const sv = getPropCStr(ctx, state_obj, "settled");
    const was_settled = jsToBool(ctx, sv);
    JS_FreeValue(ctx, sv);
    if (was_settled) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }
    mcClearWatchTimer(ctx, state_obj);

    // 1. Synchronously reject executeTool promise with caller signal reason
    const reason = getPropCStr(ctx, caller_signal, "reason");
    let rej_arg = jsUndefined();
    if (!jsIsUndefined(reason)) {
        rej_arg = reason;
    } else {
        JS_FreeValue(ctx, reason);
        rej_arg = mcNewDOMExceptionObj(ctx, caller_mc, "AbortError", "The operation was aborted.");
    }
    defer JS_FreeValue(ctx, rej_arg);

    let r_args: [1]JSValue = [rej_arg];
    const rr = unsafe { JS_Call(ctx, reject_fn, jsUndefined(), 1, @ptrCast(&r_args[0])) };
    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);

    // 2. Queue task to abort target signal with AbortError and fire toolcancel
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const st_fn = getPropCStr(ctx, g, "setTimeout");
    defer JS_FreeValue(ctx, st_fn);
    let cancel_data: [4]JSValue = [target_ctrl, target_win, tool_name_js, target_mc];
    const cancel_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_mc_exec_deferred_cancel, "mcCancel", 0, 0, 4, @ptrCast(&cancel_data[0])) };
    defer JS_FreeValue(ctx, cancel_cb);
    if (JS_IsFunction(ctx, st_fn)) {
        let st_args: [2]JSValue = [cancel_cb, jsInt(0)];
        const sr = unsafe { JS_Call(ctx, st_fn, g, 2, @ptrCast(&st_args[0])) };
        if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
    } else {
        let dummy: [1]JSValue = [jsUndefined()];
        const dr = unsafe { JS_Call(ctx, cancel_cb, jsUndefined(), 0, @ptrCast(&dummy[0])) };
        if (jsIsException(dr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, dr);
    }
    return jsUndefined();
}

// Closure data[0]=state_obj, data[1]=resolve_fn, data[2]=reject_fn, data[3]=caller_mc


@c fn qjs_mc_exec_on_fulfilled(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;

    const state_obj = unsafe { func_data[0] };
    const resolve_fn = unsafe { func_data[1] };
    const reject_fn = unsafe { func_data[2] };
    const caller_mc = unsafe { func_data[3] };

    const sv = getPropCStr(ctx, state_obj, "settled");
    const was_settled = jsToBool(ctx, sv);
    JS_FreeValue(ctx, sv);
    if (was_settled) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }
    mcClearWatchTimer(ctx, state_obj);

    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (val.tag == JS_TAG_STRING || jsIsUndefined(val)) {
        let r_args: [1]JSValue = [val];
        const r = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&r_args[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
        return jsUndefined();
    }

    // Serialize non-string return values via JSON.stringify
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const json_obj = getPropCStr(ctx, g, "JSON");
    defer JS_FreeValue(ctx, json_obj);
    const stringify_fn = getPropCStr(ctx, json_obj, "stringify");
    defer JS_FreeValue(ctx, stringify_fn);
    if (!JS_IsFunction(ctx, stringify_fn)) {
        let r_args: [1]JSValue = [val];
        const r = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&r_args[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
        return jsUndefined();
    }

    let s_args: [1]JSValue = [val];
    const s_res = unsafe { JS_Call(ctx, stringify_fn, json_obj, 1, @ptrCast(&s_args[0])) };
    if (jsIsException(s_res)) {
        * = JS_GetException(ctx);
        const exc = mcNewDOMExceptionObj(ctx, caller_mc, "UnknownError", "Tool result could not be serialized to JSON");
        defer JS_FreeValue(ctx, exc);
        let rej_args: [1]JSValue = [exc];
        const r = unsafe { JS_Call(ctx, reject_fn, jsUndefined(), 1, @ptrCast(&rej_args[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, s_res);

    let r_args: [1]JSValue = [s_res];
    const r = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&r_args[0])) };
    if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    return jsUndefined();
}

// Closure data[0]=state_obj, data[1]=reject_fn, data[2]=caller_mc


@c fn qjs_mc_exec_on_rejected(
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

    const state_obj = unsafe { func_data[0] };
    const reject_fn = unsafe { func_data[1] };
    const caller_mc = unsafe { func_data[2] };

    const sv = getPropCStr(ctx, state_obj, "settled");
    const was_settled = jsToBool(ctx, sv);
    JS_FreeValue(ctx, sv);
    if (was_settled) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }
    mcClearWatchTimer(ctx, state_obj);

    const exc = mcNewDOMExceptionObj(ctx, caller_mc, "UnknownError", "Tool execution failed");
    defer JS_FreeValue(ctx, exc);
    let rej_args: [1]JSValue = [exc];
    const r = unsafe { JS_Call(ctx, reject_fn, jsUndefined(), 1, @ptrCast(&rej_args[0])) };
    if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    return jsUndefined();
}

// Closure data[0]=state_obj, data[1]=reject_fn, data[2]=caller_mc, data[3]=target_mc,
//         data[4]=target_ctrl, data[5]=target_win, data[6]=tool_name_js


@c fn qjs_mc_exec_watch_lifecycle(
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

    const state_obj = unsafe { func_data[0] };
    const reject_fn = unsafe { func_data[1] };
    const caller_mc = unsafe { func_data[2] };
    const target_mc = unsafe { func_data[3] };
    const target_ctrl = unsafe { func_data[4] };
    * = unsafe { func_data[5] };
    const tool_name_js = unsafe { func_data[6] };

    const sv = getPropCStr(ctx, state_obj, "settled");
    const was_settled = jsToBool(ctx, sv);
    JS_FreeValue(ctx, sv);
    if (was_settled) {
        mcClearWatchTimer(ctx, state_obj);
        return jsUndefined();
    }

    const target_doc = mcGetDoc(ctx, target_mc);
    const target_dead = mcIsDocDetached(ctx, target_doc);
    JS_FreeValue(ctx, target_doc);
    if (target_dead) {
        unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }
        mcClearWatchTimer(ctx, state_obj);
        const exc = mcNewDOMExceptionObj(ctx, caller_mc, "UnknownError", "Target document detached or navigated");
        defer JS_FreeValue(ctx, exc);
        let rej_args: [1]JSValue = [exc];
        const r = unsafe { JS_Call(ctx, reject_fn, jsUndefined(), 1, @ptrCast(&rej_args[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
        return jsUndefined();
    }

    const caller_doc = mcGetDoc(ctx, caller_mc);
    const caller_dead = mcIsDocDetached(ctx, caller_doc);
    JS_FreeValue(ctx, caller_doc);
    if (caller_dead) {
        unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }
        mcClearWatchTimer(ctx, state_obj);
        const abort_fn = getPropCStr(ctx, target_ctrl, "abort");
        defer JS_FreeValue(ctx, abort_fn);
        if (JS_IsFunction(ctx, abort_fn)) {
            const abort_err = mcNewDOMExceptionObj(ctx, target_mc, "AbortError", "Caller document navigated away");
            defer JS_FreeValue(ctx, abort_err);
            let a_args: [1]JSValue = [abort_err];
            const r = unsafe { JS_Call(ctx, abort_fn, target_ctrl, 1, @ptrCast(&a_args[0])) };
            if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
        }
        const alloc = std.heap.c_allocator;
        if (name_s := valueToSlice(ctx, tool_name_js, alloc)) {
            defer unsafe { alloc.free(name_s); }
            mcDispatchToolEvent(ctx, target_mc, "toolcancel", name_s);
        }
        const exc = mcNewDOMExceptionObj(ctx, caller_mc, "AbortError", "Caller document navigated away");
        defer JS_FreeValue(ctx, exc);
        let rej_args: [1]JSValue = [exc];
        const r = unsafe { JS_Call(ctx, reject_fn, jsUndefined(), 1, @ptrCast(&rej_args[0])) };
        if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}


@c fn qjs_mc_execute_tool(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const caller_doc = mcGetDoc(ctx, this_val);
    defer JS_FreeValue(ctx, caller_doc);

    // 1. Detached frame check
    if (mcIsDocDetached(ctx, caller_doc)) {
        return mcRejectDOMException(ctx, this_val, "InvalidStateError", "Cannot call executeTool on a detached document");
    }

    // 2. Permissions policy check
    if (!mcIsToolsPolicyAllowed(ctx, caller_doc)) {
        return mcRejectDOMException(ctx, this_val, "NotAllowedError", "tools permissions policy is not allowed");
    }

    // 3. Validate RegisteredTool dictionary argument
    const tool_dict = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!jsIsObj(tool_dict)) {
        return mcRejectTypeError(ctx, "executeTool: tool must be an object");
    }
    const raw_name = getPropCStr(ctx, tool_dict, "name");
    defer JS_FreeValue(ctx, raw_name);
    if (jsIsUndefined(raw_name)) {
        return mcRejectTypeError(ctx, "executeTool: required member 'name' is missing");
    }
    const raw_origin = getPropCStr(ctx, tool_dict, "origin");
    defer JS_FreeValue(ctx, raw_origin);
    if (jsIsUndefined(raw_origin)) {
        return mcRejectTypeError(ctx, "executeTool: required member 'origin' is missing");
    }
    const name_slice = valueToSlice(ctx, raw_name, alloc) orelse return mcRejectTypeError(ctx, "executeTool: invalid tool name");
    defer unsafe { alloc.free(name_slice); }

    // 4. Validate tool.origin (opaque or unparseable URL -> synchronous NotSupportedError)
    const target_origin = mcParseValidOrigin(ctx, raw_origin, false, alloc) orelse {
        return mcRejectDOMException(ctx, this_val, "NotSupportedError", "executeTool: tool origin is opaque or invalid");
    };
    defer unsafe { alloc.free(target_origin); }

    // 5. Check caller options.signal already aborted (synchronous rejection)
    const options = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    let caller_signal = jsUndefined();
    if (jsIsObj(options)) {
        caller_signal = getPropCStr(ctx, options, "signal");
    }
    defer JS_FreeValue(ctx, caller_signal);

    if (jsIsObj(caller_signal)) {
        const aborted_v = getPropCStr(ctx, caller_signal, "aborted");
        const is_aborted = jsToBool(ctx, aborted_v);
        JS_FreeValue(ctx, aborted_v);
        if (is_aborted) {
            const reason = getPropCStr(ctx, caller_signal, "reason");
            if (!jsIsUndefined(reason)) {
                defer JS_FreeValue(ctx, reason);
                return makePromiseRejected(ctx, reason);
            }
            JS_FreeValue(ctx, reason);
            return mcRejectDOMException(ctx, this_val, "AbortError", "The operation was aborted.");
        }
    }

    // 6. Parse and validate JSON inputArguments (must be a JSON Object or Array)
    const raw_input = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let parsed_args = jsUndefined();
    if (jsIsUndefined(raw_input)) {
        parsed_args = JS_NewObject(ctx);
    } else {
        const json_obj = getPropCStr(ctx, g, "JSON");
        defer JS_FreeValue(ctx, json_obj);
        const parse_fn = getPropCStr(ctx, json_obj, "parse");
        defer JS_FreeValue(ctx, parse_fn);
        if (!JS_IsFunction(ctx, parse_fn)) {
            return mcRejectDOMException(ctx, this_val, "UnknownError", "JSON.parse unavailable");
        }
        const input_str_slice = valueToSlice(ctx, raw_input, alloc) orelse {
            return mcRejectDOMException(ctx, this_val, "UnknownError", "Invalid input arguments");
        };
        defer unsafe { alloc.free(input_str_slice); }
        const input_js = jsNewString(ctx, input_str_slice);
        defer JS_FreeValue(ctx, input_js);
        let p_args: [1]JSValue = [input_js];
        parsed_args = unsafe { JS_Call(ctx, parse_fn, json_obj, 1, @ptrCast(&p_args[0])) };
        if (jsIsException(parsed_args)) {
            * = JS_GetException(ctx);
            return mcRejectDOMException(ctx, this_val, "UnknownError", "executeTool: invalid JSON arguments");
        }
        if (!jsIsObj(parsed_args)) {
            JS_FreeValue(ctx, parsed_args);
            return mcRejectDOMException(ctx, this_val, "UnknownError", "executeTool: input arguments must be a JSON object");
        }
    }
    defer JS_FreeValue(ctx, parsed_args);

    // 7. Check if tool.window is already detached (InvalidStateError)
    const tool_win_req = getPropCStr(ctx, tool_dict, "window");
    defer JS_FreeValue(ctx, tool_win_req);
    if (jsIsObj(tool_win_req) && mcIsWindowDetached(ctx, tool_win_req)) {
        return mcRejectDOMException(ctx, this_val, "InvalidStateError", "executeTool: target frame is detached");
    }

    // 8. Locate matching tool in the current Frame Tree & verify authorization
    const caller_origin = mcGetDocOrigin(ctx, caller_doc, alloc) orelse (unsafe { alloc.dupe(u8, "null") } catch return jsException());
    defer unsafe { alloc.free(caller_origin); }

    // Sync declarative <form toolname=...> elements before listing tools
    {
        const g_sync = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g_sync);
        const sync_fn = getPropCStr(ctx, g_sync, "__capsurf_syncDeclarativeForms");
        defer JS_FreeValue(ctx, sync_fn);
        if (JS_IsFunction(ctx, sync_fn)) {
            let sync_args: [1]JSValue = [caller_doc];
            const sr = unsafe { JS_Call(ctx, sync_fn, jsUndefined(), 1, @ptrCast(&sync_args[0])) };
            if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
        }
    }

    mcRegisterInFrameTree(ctx, this_val);
    const caller_win = mcGetDocWindow(ctx, caller_doc);
    defer JS_FreeValue(ctx, caller_win);
    const top_win = mcGetTopWindow(ctx, caller_win);
    defer JS_FreeValue(ctx, top_win);

    let found_mc = jsUndefined();
    let found_tool = jsUndefined();
    let found_win = jsUndefined();
    let authorized = false;
    let saw_detached_target_win = false;

    const nodes = if (jsIsObj(top_win)) getPropCStr(ctx, top_win, "__capsurf_mc_nodes") else jsUndefined();
    defer JS_FreeValue(ctx, nodes);
    if (JS_IsArray(nodes)) {
        const nlen_v = getPropCStr(ctx, nodes, "length");
        let nlen: i32 = 0;
        * = JS_ToInt32(ctx, &nlen, nlen_v);
        JS_FreeValue(ctx, nlen_v);

        let ni: i32 = 0;
        while (ni < nlen) : (ni += 1) {
            const node_mc = JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(ni)));
            if (!jsIsObj(node_mc)) {
                JS_FreeValue(ctx, node_mc);
                continue;
            }
            const node_doc = mcGetDoc(ctx, node_mc);
            const node_detached = mcIsDocDetached(ctx, node_doc);
            const node_win = mcGetDocWindow(ctx, node_doc);
            JS_FreeValue(ctx, node_doc);
            if (node_detached) {
                if (jsIsObj(tool_win_req) && jsStrictEq(node_win, tool_win_req)) {
                    saw_detached_target_win = true;
                }
                JS_FreeValue(ctx, node_win);
                JS_FreeValue(ctx, node_mc);
                continue;
            }
            if (jsIsObj(tool_win_req) && !jsStrictEq(node_win, tool_win_req)) {
                JS_FreeValue(ctx, node_win);
                JS_FreeValue(ctx, node_mc);
                continue;
            }
            if (data := getOrInitModelContextData(ctx, node_mc)) {
                if (idx := mcFindIndex(data, name_slice)) {
                    const ent = &data.tools.items[idx];
                    if (std.mem.eql(u8, ent.origin, target_origin)) {
                        authorized = mcIsToolVisibleTo(node_mc, ent.origin, &ent.exposed_to, this_val, caller_origin);
                        found_mc = JS_DupValue(ctx, node_mc);
                        found_tool = JS_DupValue(ctx, ent.tool_val);
                        found_win = JS_DupValue(ctx, node_win);
                        JS_FreeValue(ctx, node_win);
                        JS_FreeValue(ctx, node_mc);
                        break;
                    }
                }
            }
            JS_FreeValue(ctx, node_win);
            JS_FreeValue(ctx, node_mc);
        }
    }
    defer JS_FreeValue(ctx, found_mc);
    defer JS_FreeValue(ctx, found_tool);
    defer JS_FreeValue(ctx, found_win);

    if (!jsIsObj(found_tool) && saw_detached_target_win) {
        return mcRejectDOMException(ctx, this_val, "InvalidStateError", "executeTool: target frame is detached");
    }
    if (!jsIsObj(found_tool) || !authorized) {
        return mcRejectDOMException(ctx, this_val, "UnknownError", "executeTool: tool not found or not authorized");
    }

    const exec_fn = getPropCStr(ctx, found_tool, "execute");
    defer JS_FreeValue(ctx, exec_fn);
    if (!JS_IsFunction(ctx, exec_fn)) {
        return mcRejectDOMException(ctx, this_val, "UnknownError", "executeTool: tool execute handler is not callable");
    }

    // 9. Create independent AbortController for this execution
    let ac_ctor = if (jsIsObj(found_win)) getPropCStr(ctx, found_win, "AbortController") else jsUndefined();
    if (!JS_IsFunction(ctx, ac_ctor)) {
        JS_FreeValue(ctx, ac_ctor);
        ac_ctor = getPropCStr(ctx, g, "AbortController");
    }
    defer JS_FreeValue(ctx, ac_ctor);

    let target_ctrl = jsUndefined();
    let target_signal = jsUndefined();
    if (JS_IsFunction(ctx, ac_ctor)) {
        let ac_dummy: [1]JSValue = [jsUndefined()];
        target_ctrl = unsafe { JS_CallConstructor(ctx, ac_ctor, 0, @ptrCast(&ac_dummy[0])) };
        if (jsIsException(target_ctrl)) {
            * = JS_GetException(ctx);
            target_ctrl = jsUndefined();
        } else {
            target_signal = getPropCStr(ctx, target_ctrl, "signal");
        }
    }
    defer JS_FreeValue(ctx, target_ctrl);
    defer JS_FreeValue(ctx, target_signal);

    // 10. Create return Promise capability and execution state
    let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&resolving[0])) };
    if (jsIsException(promise)) return promise;
    defer JS_FreeValue(ctx, resolving[0]);
    defer JS_FreeValue(ctx, resolving[1]);

    const state_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, state_obj);
    unsafe {
        * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(false));
        * = JS_SetPropertyStr(ctx, state_obj, "timerId", jsInt(0));
    }

    const tool_name_js = jsNewString(ctx, name_slice);
    defer JS_FreeValue(ctx, tool_name_js);

    // Wire caller AbortSignal -> reject + deferred target abort + toolcancel
    if (jsIsObj(caller_signal)) {
        const add_ev = getPropCStr(ctx, caller_signal, "addEventListener");
        defer JS_FreeValue(ctx, add_ev);
        if (JS_IsFunction(ctx, add_ev)) {
            let abort_data: [8]JSValue = [state_obj, resolving[1], caller_signal, this_val, target_ctrl, found_win, tool_name_js, found_mc];
            const on_abort = unsafe { JS_NewCFunctionData2(ctx, qjs_mc_exec_on_caller_abort, "onExecAbort", 0, 0, 8, @ptrCast(&abort_data[0])) };
            defer JS_FreeValue(ctx, on_abort);
            const ev_str = jsNewString(ctx, "abort");
            defer JS_FreeValue(ctx, ev_str);
            const once_opts = JS_NewObject(ctx);
            defer JS_FreeValue(ctx, once_opts);
            unsafe { * = JS_SetPropertyStr(ctx, once_opts, "once", jsBool(true)); }
            let add_args: [3]JSValue = [ev_str, on_abort, once_opts];
            const add_r = unsafe { JS_Call(ctx, add_ev, caller_signal, 3, @ptrCast(&add_args[0])) };
            if (jsIsException(add_r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, add_r);
        }
    }

    // 11. Invoke tool.execute(parsed_args, { signal: target_signal })
    const exec_opts = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, exec_opts);
    unsafe { * = JS_SetPropertyStr(ctx, exec_opts, "signal", JS_DupValue(ctx, target_signal)); }

    let call_args: [2]JSValue = [parsed_args, exec_opts];
    const res = unsafe { JS_Call(ctx, exec_fn, found_tool, 2, @ptrCast(&call_args[0])) };
    if (jsIsException(res)) {
        * = JS_GetException(ctx);
        // Spec: toolactivated fires even when execute() throws synchronously
        mcDispatchToolEvent(ctx, found_mc, "toolactivated", name_slice);
        unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }
        const exc = mcNewDOMExceptionObj(ctx, this_val, "UnknownError", "Tool execution threw an error");
        defer JS_FreeValue(ctx, exc);
        let rej_args: [1]JSValue = [exc];
        const rr = unsafe { JS_Call(ctx, resolving[1], jsUndefined(), 1, @ptrCast(&rej_args[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
        return promise;
    }
    defer JS_FreeValue(ctx, res);

    // Fire trusted ToolActivatedEvent on target ModelContext
    mcDispatchToolEvent(ctx, found_mc, "toolactivated", name_slice);

    // 12. Start iframe lifecycle watcher if either target or caller is an iframe
    const target_doc_w = mcGetDoc(ctx, found_mc);
    const target_fe = mcGetFrameElement(ctx, target_doc_w, found_win);
    const caller_fe = mcGetFrameElement(ctx, caller_doc, caller_win);
    const need_watch = jsIsObj(target_fe) || jsIsObj(caller_fe);
    JS_FreeValue(ctx, target_doc_w);
    JS_FreeValue(ctx, target_fe);
    JS_FreeValue(ctx, caller_fe);

    if (need_watch) {
        const si_fn = getPropCStr(ctx, g, "setInterval");
        defer JS_FreeValue(ctx, si_fn);
        if (JS_IsFunction(ctx, si_fn)) {
            let watch_data: [7]JSValue = [state_obj, resolving[1], this_val, found_mc, target_ctrl, found_win, tool_name_js];
            const watch_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_mc_exec_watch_lifecycle, "mcWatch", 0, 0, 7, @ptrCast(&watch_data[0])) };
            defer JS_FreeValue(ctx, watch_cb);
            let si_args: [2]JSValue = [watch_cb, jsInt(20)];
            const tid = unsafe { JS_Call(ctx, si_fn, g, 2, @ptrCast(&si_args[0])) };
            if (jsIsException(tid)) {
                * = JS_GetException(ctx);
            } else {
                unsafe { * = JS_SetPropertyStr(ctx, state_obj, "timerId", tid); }
            }
        }
    }

    // 13. Bridge result via Promise.resolve(res).then(onFulfilled, onRejected)
    const wrapped_p = makePromiseResolved(ctx, res);
    defer JS_FreeValue(ctx, wrapped_p);
    const then_fn = getPropCStr(ctx, wrapped_p, "then");
    defer JS_FreeValue(ctx, then_fn);
    if (JS_IsFunction(ctx, then_fn)) {
        let ful_data: [4]JSValue = [state_obj, resolving[0], resolving[1], this_val];
        const on_ful = unsafe { JS_NewCFunctionData2(ctx, qjs_mc_exec_on_fulfilled, "onExecFulfilled", 1, 0, 4, @ptrCast(&ful_data[0])) };
        defer JS_FreeValue(ctx, on_ful);
        let rej_data: [3]JSValue = [state_obj, resolving[1], this_val];
        const on_rej = unsafe { JS_NewCFunctionData2(ctx, qjs_mc_exec_on_rejected, "onExecRejected", 1, 0, 3, @ptrCast(&rej_data[0])) };
        defer JS_FreeValue(ctx, on_rej);

        let then_args: [2]JSValue = [on_ful, on_rej];
        const tr = unsafe { JS_Call(ctx, then_fn, wrapped_p, 2, @ptrCast(&then_args[0])) };
        if (jsIsException(tr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, tr);
    }

    return promise;
}


fn mcIsDocumentInstance(ctx: *JSContext, val: JSValue): bool {
    if (!jsIsObj(val)) return false;
    const nt = getPropCStr(ctx, val, "nodeType");
    if (jsIsException(nt)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, nt);
    let nt_val: i32 = 0;
    if (nt.tag == JS_TAG_INT && JS_ToInt32(ctx, &nt_val, nt) == 0) {
        return nt_val == 9;
    }
    return false;
}


fn getOrCreateDocModelContextInternal(ctx: *JSContext, doc: JSValue): JSValue {
    if (!jsIsObj(doc)) return jsUndefined();
    const existing = getPropCStr(ctx, doc, "_modelContext");
    if (jsToBool(ctx, existing)) return existing;
    JS_FreeValue(ctx, existing);

    const mc = JS_NewObjectClass(ctx, g_modelcontext_class_id);
    if (jsIsException(mc)) return mc;

    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(ModelContextData) } catch {
        JS_FreeValue(ctx, mc);
        return jsException();
    };
    data.tools = ManagedVec<ToolEntry>.init(alloc);
    data.ontoolchange_fn = jsNull();
    data.ontoolchange_wrapper = jsNull();
    data.ontoolactivated_fn = jsNull();
    data.ontoolcancel_fn = jsNull();
    * = JS_SetOpaque(mc, data);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, mc, "_isEventTarget", jsBool(true), JS_PROP_CONFIGURABLE);
        * = JS_DefinePropertyValueStr(ctx, mc, "_document", JS_DupValue(ctx, doc), JS_PROP_CONFIGURABLE);
        * = JS_SetPropertyStr(ctx, doc, "_modelContext", JS_DupValue(ctx, mc));
    }
    mcRegisterInFrameTree(ctx, mc);
    return mc;
}


@c fn qjs_get_or_create_doc_model_context(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return webidlThrowTypeError(ctx, "Illegal invocation");
    const doc = unsafe { argv[0] };
    if (!mcIsDocumentInstance(ctx, doc)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    return getOrCreateDocModelContextInternal(ctx, doc);
}


@c fn qjs_doc_get_model_context(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!mcIsDocumentInstance(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obs_fn = getPropCStr(ctx, g, "__capsurf_ensureDeclObserved");
    defer JS_FreeValue(ctx, obs_fn);
    if (JS_IsFunction(ctx, obs_fn)) {
        let obs_args: [1]JSValue = [this_val];
        const or_res = unsafe { JS_Call(ctx, obs_fn, jsUndefined(), 1, @ptrCast(&obs_args[0])) };
        if (jsIsException(or_res)) * = JS_GetException(ctx) else JS_FreeValue(ctx, or_res);
    }
    return getOrCreateDocModelContextInternal(ctx, this_val);
}


@c fn qjs_mc_sync_decl_tool(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 6) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const data = getOrInitModelContextData(ctx, this_val) orelse return jsBool(false);
    const doc = mcGetDoc(ctx, this_val);
    defer JS_FreeValue(ctx, doc);
    if (mcIsDocDetached(ctx, doc)) return jsBool(false);

    const name_s = valueToSlice(ctx, unsafe { argv[0] }, alloc) orelse return jsBool(false);
    defer unsafe { alloc.free(name_s); }
    if (!mcIsValidToolName(name_s)) return jsBool(false);

    const title_s = valueToSlice(ctx, unsafe { argv[1] }, alloc) orelse (unsafe { alloc.dupe(u8, "") } catch return jsBool(false));
    defer unsafe { alloc.free(title_s); }
    const desc_s = valueToSlice(ctx, unsafe { argv[2] }, alloc) orelse (unsafe { alloc.dupe(u8, "") } catch return jsBool(false));
    defer unsafe { alloc.free(desc_s); }
    if (desc_s.len == 0) return jsBool(false);
    const schema_s = valueToSlice(ctx, unsafe { argv[3] }, alloc) orelse (unsafe { alloc.dupe(u8, "") } catch return jsBool(false));
    defer unsafe { alloc.free(schema_s); }
    const tool_obj = unsafe { argv[4] };
    const old_name_s = valueToSlice(ctx, unsafe { argv[5] }, alloc) orelse (unsafe { alloc.dupe(u8, "") } catch return jsBool(false));
    defer unsafe { alloc.free(old_name_s); }

    // If renaming, check whether new name collides with another tool first
    if (old_name_s.len > 0 && !std.mem.eql(u8, old_name_s, name_s)) {
        if (existing_idx := mcFindIndex(data, name_s)) {
            if (!jsStrictEq(data.tools.items[existing_idx].tool_val, tool_obj)) {
                return jsBool(false);
            }
        }
        * = mcDeleteTool(ctx, data, old_name_s);
    }

    if (idx := mcFindIndex(data, name_s)) {
        let ent = &data.tools.items[idx];
        if (!jsStrictEq(ent.tool_val, tool_obj)) {
            return jsBool(false);
        }
        if (ent.title.len > 0) unsafe { alloc.free(ent.title); }
        ent.title = unsafe { alloc.dupe(u8, title_s) } catch "";
        if (ent.description.len > 0) unsafe { alloc.free(ent.description); }
        ent.description = unsafe { alloc.dupe(u8, desc_s) } catch "";
        if (ent.input_schema_json.len > 0) unsafe { alloc.free(ent.input_schema_json); }
        if (schema_s.len > 0) {
            ent.has_schema = true;
            ent.input_schema_json = unsafe { alloc.dupe(u8, schema_s) } catch "";
        } else {
            ent.has_schema = false;
            ent.input_schema_json = [];
        }
        let empty_exp = ManagedVec<[]u8>.init(alloc);
        mcBroadcastToolChange(ctx, this_val, ent.origin, &empty_exp);
        return jsBool(true);
    }

    const doc_origin = mcGetDocOrigin(ctx, doc, alloc) orelse (unsafe { alloc.dupe(u8, "null") } catch return jsBool(false));
    const name_copy = unsafe { alloc.dupe(u8, name_s) } catch {
        unsafe { alloc.free(doc_origin); }
        return jsBool(false);
    };
    const title_copy = unsafe { alloc.dupe(u8, title_s) } catch {
        unsafe { alloc.free(name_copy); }
        unsafe { alloc.free(doc_origin); }
        return jsBool(false);
    };
    const desc_copy = unsafe { alloc.dupe(u8, desc_s) } catch {
        unsafe { alloc.free(name_copy); }
        unsafe { alloc.free(title_copy); }
        unsafe { alloc.free(doc_origin); }
        return jsBool(false);
    };
    const has_schema = schema_s.len > 0;
    const schema_copy: []u8 = if (has_schema) (unsafe { alloc.dupe(u8, schema_s) } catch {
        unsafe { alloc.free(name_copy); }
        unsafe { alloc.free(title_copy); }
        unsafe { alloc.free(desc_copy); }
        unsafe { alloc.free(doc_origin); }
        return jsBool(false);
    }) else [];

    const tool_id = g_mc_next_tool_id;
    g_mc_next_tool_id += 1;

    data.tools.push(ToolEntry{
        id: tool_id,
        name: name_copy,
        title: title_copy,
        description: desc_copy,
        has_schema: has_schema,
        input_schema_json: schema_copy,
        has_annotations: false,
        read_only_hint: false,
        untrusted_content_hint: false,
        consequential_hint: false,
        debugging_hint: false,
        origin: doc_origin,
        exposed_to: ManagedVec<[]u8>.init(alloc),
        tool_val: JS_DupValue(ctx, tool_obj),
    }) catch {
        unsafe { alloc.free(name_copy); }
        unsafe { alloc.free(title_copy); }
        unsafe { alloc.free(desc_copy); }
        unsafe { alloc.free(doc_origin); }
        if (schema_copy.len > 0) unsafe { alloc.free(schema_copy); }
        return jsBool(false);
    };

    mcRegisterInFrameTree(ctx, this_val);
    let empty_exp = ManagedVec<[]u8>.init(alloc);
    mcBroadcastToolChange(ctx, this_val, doc_origin, &empty_exp);
    return jsBool(true);
}


@c fn qjs_mc_get_ontoolchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!jsIsObj(this_val) || JS_GetOpaque(this_val, g_modelcontext_class_id) == null) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const data = getOrInitModelContextData(ctx, this_val) orelse return jsNull();
    if (JS_IsFunction(ctx, data.ontoolchange_fn)) {
        return JS_DupValue(ctx, data.ontoolchange_fn);
    }
    return jsNull();
}


@c fn qjs_mc_ontoolchange_dispatch(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const fn_val = unsafe { func_data[0] };
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let call_args: [1]JSValue = [arg0];
    return unsafe { JS_Call(ctx, fn_val, this_val, 1, @ptrCast(&call_args[0])) };
}


@c fn qjs_mc_set_ontoolchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!jsIsObj(this_val) || JS_GetOpaque(this_val, g_modelcontext_class_id) == null) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const data = getOrInitModelContextData(ctx, this_val) orelse return jsUndefined();

    if (JS_IsFunction(ctx, data.ontoolchange_wrapper)) {
        const rem_fn = getPropCStr(ctx, this_val, "removeEventListener");
        defer JS_FreeValue(ctx, rem_fn);
        if (JS_IsFunction(ctx, rem_fn)) {
            const ev_str = jsNewString(ctx, "toolchange");
            defer JS_FreeValue(ctx, ev_str);
            let rem_args: [2]JSValue = [ev_str, data.ontoolchange_wrapper];
            const rr = unsafe { JS_Call(ctx, rem_fn, this_val, 2, @ptrCast(&rem_args[0])) };
            if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
        }
    }
    JS_FreeValue(ctx, data.ontoolchange_fn);
    JS_FreeValue(ctx, data.ontoolchange_wrapper);
    data.ontoolchange_fn = jsNull();
    data.ontoolchange_wrapper = jsNull();

    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (JS_IsFunction(ctx, val)) {
        data.ontoolchange_fn = JS_DupValue(ctx, val);
    }

    const doc = mcGetDoc(ctx, this_val);
    defer JS_FreeValue(ctx, doc);
    if (jsIsObj(doc)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const obs_fn = getPropCStr(ctx, g, "__capsurf_ensureDeclObserved");
        defer JS_FreeValue(ctx, obs_fn);
        if (JS_IsFunction(ctx, obs_fn)) {
            let obs_args: [1]JSValue = [doc];
            const or_res = unsafe { JS_Call(ctx, obs_fn, jsUndefined(), 1, @ptrCast(&obs_args[0])) };
            if (jsIsException(or_res)) * = JS_GetException(ctx) else JS_FreeValue(ctx, or_res);
        }
    }
    return jsUndefined();
}


@c fn qjs_mc_get_ontoolactivated(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!jsIsObj(this_val) || JS_GetOpaque(this_val, g_modelcontext_class_id) == null) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const data = getOrInitModelContextData(ctx, this_val) orelse return jsNull();
    if (JS_IsFunction(ctx, data.ontoolactivated_fn) || jsIsObj(data.ontoolactivated_fn)) {
        return JS_DupValue(ctx, data.ontoolactivated_fn);
    }
    return jsNull();
}


@c fn qjs_mc_set_ontoolactivated(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!jsIsObj(this_val) || JS_GetOpaque(this_val, g_modelcontext_class_id) == null) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const data = getOrInitModelContextData(ctx, this_val) orelse return jsUndefined();
    JS_FreeValue(ctx, data.ontoolactivated_fn);
    data.ontoolactivated_fn = jsNull();
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (JS_IsFunction(ctx, val) || jsIsObj(val)) {
        data.ontoolactivated_fn = JS_DupValue(ctx, val);
    }
    return jsUndefined();
}


@c fn qjs_mc_get_ontoolcancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!jsIsObj(this_val) || JS_GetOpaque(this_val, g_modelcontext_class_id) == null) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const data = getOrInitModelContextData(ctx, this_val) orelse return jsNull();
    if (JS_IsFunction(ctx, data.ontoolcancel_fn) || jsIsObj(data.ontoolcancel_fn)) {
        return JS_DupValue(ctx, data.ontoolcancel_fn);
    }
    return jsNull();
}


@c fn qjs_mc_set_ontoolcancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!jsIsObj(this_val) || JS_GetOpaque(this_val, g_modelcontext_class_id) == null) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const data = getOrInitModelContextData(ctx, this_val) orelse return jsUndefined();
    JS_FreeValue(ctx, data.ontoolcancel_fn);
    data.ontoolcancel_fn = jsNull();
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (JS_IsFunction(ctx, val) || jsIsObj(val)) {
        data.ontoolcancel_fn = JS_DupValue(ctx, val);
    }
    return jsUndefined();
}


@c fn qjs_mc_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}


@c fn qjs_mc_wait_for_tools_until(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!jsIsObj(this_val) || JS_GetOpaque(this_val, g_modelcontext_class_id) == null) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'waitForToolsUntil' on 'ModelContext': 1 argument required, but only 0 present.");
    }

    const doc = mcGetDoc(ctx, this_val);
    defer JS_FreeValue(ctx, doc);
    if (!mcIsDocFullyActive(ctx, doc)) {
        const exc = mcNewDOMExceptionObj(ctx, this_val, "InvalidStateError", "Failed to execute 'waitForToolsUntil' on 'ModelContext': The document is not fully active.");
        return JS_Throw(ctx, exc);
    }

    // React to the promise/thenable via Promise.resolve(arg).then(undefined, noop)
    // so any rejection counts as handled and does not fire unhandledrejection.
    const arg0 = unsafe { argv[0] };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const promise_ctor = getPropCStr(ctx, g, "Promise");
    defer JS_FreeValue(ctx, promise_ctor);

    let resolved_p = jsUndefined();
    if (jsIsObj(promise_ctor)) {
        const resolve_fn = getPropCStr(ctx, promise_ctor, "resolve");
        defer JS_FreeValue(ctx, resolve_fn);
        if (JS_IsFunction(ctx, resolve_fn)) {
            let r_args: [1]JSValue = [arg0];
            resolved_p = unsafe { JS_Call(ctx, resolve_fn, promise_ctor, 1, @ptrCast(&r_args[0])) };
            if (jsIsException(resolved_p)) {
                * = JS_GetException(ctx);
                resolved_p = jsUndefined();
            }
        }
    }
    if (!jsIsObj(resolved_p)) {
        JS_FreeValue(ctx, resolved_p);
        resolved_p = makePromiseResolved(ctx, arg0);
    }
    defer JS_FreeValue(ctx, resolved_p);

    if (jsIsObj(resolved_p)) {
        const then_fn = getPropCStr(ctx, resolved_p, "then");
        defer JS_FreeValue(ctx, then_fn);
        if (JS_IsFunction(ctx, then_fn)) {
            const noop = unsafe { JS_NewCFunction2(ctx, qjs_mc_noop, "", 0, JS_CFUNC_generic, 0) };
            defer JS_FreeValue(ctx, noop);
            let t_args: [2]JSValue = [jsUndefined(), noop];
            const tr = unsafe { JS_Call(ctx, then_fn, resolved_p, 2, @ptrCast(&t_args[0])) };
            if (jsIsException(tr)) {
                * = JS_GetException(ctx);
            } else {
                JS_FreeValue(ctx, tr);
            }
        }
    }
    return jsUndefined();
}


@c fn qjs_mc_remove_decl_tool(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const data = getOrInitModelContextData(ctx, this_val) orelse return jsBool(false);
    const name_s = valueToSlice(ctx, unsafe { argv[0] }, alloc) orelse return jsBool(false);
    defer unsafe { alloc.free(name_s); }
    if (mcDeleteTool(ctx, data, name_s)) {
        const doc = mcGetDoc(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const doc_origin = mcGetDocOrigin(ctx, doc, alloc) orelse (unsafe { alloc.dupe(u8, "null") } catch {
            dispatchToolChangeEvent(ctx, this_val);
            return jsBool(true);
        });
        defer unsafe { alloc.free(doc_origin); }
        let empty_exp = ManagedVec<[]u8>.init(alloc);
        mcBroadcastToolChange(ctx, this_val, doc_origin, &empty_exp);
        return jsBool(true);
    }
    return jsBool(false);
}


const DECLARATIVE_WEBMCP_BOOTSTRAP_JS: []const u8 =
    \\(function() { if (globalThis.__capsurf_decl_webmcp_installed) return; globalThis.__capsurf_decl_webmcp_installed = true; const activeToolForms = new WeakSet();
    \\const activeToolSubmits = new WeakSet(); const observedDocs = new WeakSet(); const docTrackedForms = new WeakMap();
    \\if (typeof globalThis.validateSelector === 'function' && !globalThis.validateSelector.__capsurfToolPseudoWrapped) {
    \\const origValidateSelector = globalThis.validateSelector; const wrappedValidateSelector = function validateSelector(selector) {
    \\if (typeof selector === 'string') { const s = selector.trim(); if (s === ':tool-form-active' || s === ':tool-submit-active') return s; }
    \\return origValidateSelector.call(this, selector); }; wrappedValidateSelector.__capsurfToolPseudoWrapped = true;
    \\globalThis.validateSelector = wrappedValidateSelector; }
    \\if (globalThis.Element && globalThis.Element.prototype && typeof globalThis.Element.prototype.matches === 'function') {
    \\const origMatches = globalThis.Element.prototype.matches; globalThis.Element.prototype.matches = function matches(selector) {
    \\if (typeof selector === 'string') { const s = selector.trim(); if (s === ':tool-form-active') return activeToolForms.has(this);
    \\if (s === ':tool-submit-active') return activeToolSubmits.has(this); }
    \\return origMatches.call(this, selector); }; }
    \\function isActiveDoc(doc) { if (!doc) return false; let dv = null; try { dv = doc.defaultView; } catch (_) { return false; }
    \\if (!dv) return false; if (dv._detached || dv._closed || dv.closed) return false; const fe = dv._frameElement || dv.frameElement || doc._iframeElement;
    \\if (fe && (fe._capsurf_disconnected || fe.isConnected === false)) return false; return true; }
    \\function buildFormToolSchema(form) { const properties = {}; const required = []; const requiredSet = new Set(); const radioGroups = new Map();
    \\const controls = form.querySelectorAll ? form.querySelectorAll('input, select, textarea') : []; for (let i = 0; i < controls.length; i++) {
    \\const el = controls[i]; if (!el) continue; if (el.disabled || (el.hasAttribute && el.hasAttribute('disabled'))) continue;
    \\const name = el.getAttribute ? el.getAttribute('name') : el.name; if (!name) continue; const tag = (el.tagName || '').toUpperCase();
    \\const isReq = !!(el.required || (el.hasAttribute && el.hasAttribute('required')));
    \\const paramTitle = el.getAttribute ? el.getAttribute('toolparamtitle') : null;
    \\const paramDesc = el.getAttribute ? el.getAttribute('toolparamdescription') : null; let prop = null; if (tag === 'INPUT') {
    \\const rawType = (el.getAttribute && el.getAttribute('type')) || el.type || 'text'; const t = String(rawType).toLowerCase();
    \\if (t === 'submit' || t === 'button' || t === 'reset' || t === 'image' || t === 'hidden') continue; if (t === 'checkbox') { prop = { type: 'boolean' };
    \\} else if (t === 'number' || t === 'range') { prop = { type: 'number' }; const stepAttr = el.getAttribute ? el.getAttribute('step') : null;
    \\if (stepAttr !== 'any') { const stepNum = stepAttr !== null ? Number(stepAttr) : 1; prop.multipleOf = (Number.isFinite(stepNum) && stepNum > 0) ? stepNum : 1; }
    \\} else if (t === 'radio') { let grp = radioGroups.get(name); if (!grp) { grp = { type: 'string', enum: [] }; radioGroups.set(name, grp); properties[name] = grp;
    \\}
    \\const val = el.getAttribute ? el.getAttribute('value') : el.value; if (val !== null && val !== undefined && grp.enum.indexOf(String(val)) < 0) {
    \\grp.enum.push(String(val)); }
    \\if (paramTitle && !grp.title) grp.title = paramTitle; if (paramDesc && !grp.description) grp.description = paramDesc; if (isReq && !requiredSet.has(name)) {
    \\requiredSet.add(name); required.push(name); }
    \\continue; } else { prop = { type: 'string' }; }
    \\} else if (tag === 'TEXTAREA') { prop = { type: 'string' }; } else if (tag === 'SELECT') { const opts = [];
    \\const optEls = el.options || (el.querySelectorAll ? el.querySelectorAll('option') : []); for (let oi = 0; oi < optEls.length; oi++) { const o = optEls[oi];
    \\if (o && !o.disabled) opts.push(String(o.value !== undefined ? o.value : (o.textContent || ''))); }
    \\const isMult = !!(el.multiple || (el.hasAttribute && el.hasAttribute('multiple'))); if (isMult) {
    \\prop = { type: 'array', items: opts.length > 0 ? { type: 'string', enum: opts } : { type: 'string' } }; } else {
    \\prop = opts.length > 0 ? { type: 'string', enum: opts } : { type: 'string' }; }
    \\} else { continue; }
    \\if (paramTitle) prop.title = paramTitle; if (paramDesc) prop.description = paramDesc; properties[name] = prop; if (isReq && !requiredSet.has(name)) {
    \\requiredSet.add(name); required.push(name); }
    \\}
    \\return JSON.stringify({ type: 'object', properties, required }); }
    \\function dispatchInputAndChange(el) { try {
    \\const Ev = (el.ownerDocument && el.ownerDocument.defaultView && el.ownerDocument.defaultView.Event) || globalThis.Event; if (typeof Ev === 'function') {
    \\el.dispatchEvent(new Ev('input', { bubbles: true })); el.dispatchEvent(new Ev('change', { bubbles: true })); }
    \\} catch (_) {}
    \\}
    \\function fillFormControls(form, args) { if (!args || typeof args !== 'object') return;
    \\const controls = form.querySelectorAll ? form.querySelectorAll('input, select, textarea') : []; const handledRadios = new Set();
    \\for (let i = 0; i < controls.length; i++) { const el = controls[i]; if (!el || el.disabled) continue;
    \\const name = el.getAttribute ? el.getAttribute('name') : el.name; if (!name || !Object.prototype.hasOwnProperty.call(args, name)) continue;
    \\const val = args[name]; const tag = (el.tagName || '').toUpperCase(); if (tag === 'INPUT') {
    \\const rawType = (el.getAttribute && el.getAttribute('type')) || el.type || 'text'; const t = String(rawType).toLowerCase(); if (t === 'checkbox') {
    \\const nextChecked = Boolean(val); if (Boolean(el.checked) !== nextChecked) { el.checked = nextChecked; dispatchInputAndChange(el); }
    \\} else if (t === 'radio') { if (handledRadios.has(name)) continue; handledRadios.add(name); const targetVal = String(val); let newlyChecked = null;
    \\for (let ri = 0; ri < controls.length; ri++) { const r = controls[ri]; if (!r || (r.tagName || '').toUpperCase() !== 'INPUT') continue;
    \\const rt = String((r.getAttribute && r.getAttribute('type')) || r.type || '').toLowerCase(); if (rt !== 'radio') continue;
    \\const rname = r.getAttribute ? r.getAttribute('name') : r.name; if (rname !== name) continue; const match = (String(r.value) === targetVal);
    \\if (match && !r.checked) newlyChecked = r; r.checked = match; }
    \\if (newlyChecked) dispatchInputAndChange(newlyChecked); } else if (t !== 'submit' && t !== 'button' && t !== 'reset' && t !== 'image' && t !== 'hidden') {
    \\const strVal = (val === null || val === undefined) ? '' : String(val); if (String(el.value) !== strVal) { el.value = strVal; dispatchInputAndChange(el); }
    \\}
    \\} else if (tag === 'TEXTAREA') { const strVal = (val === null || val === undefined) ? '' : String(val); if (String(el.value) !== strVal) { el.value = strVal;
    \\dispatchInputAndChange(el); }
    \\} else if (tag === 'SELECT') { const isMult = !!(el.multiple || (el.hasAttribute && el.hasAttribute('multiple')));
    \\const optEls = el.options || (el.querySelectorAll ? el.querySelectorAll('option') : []); if (isMult && Array.isArray(val)) {
    \\const wanted = new Set(val.map(v => String(v))); let changed = false; for (let oi = 0; oi < optEls.length; oi++) { const o = optEls[oi]; if (!o) continue;
    \\const nextSel = wanted.has(String(o.value)); if (Boolean(o.selected) !== nextSel) { o.selected = nextSel; changed = true; }
    \\}
    \\if (changed) dispatchInputAndChange(el); } else { const strVal = (val === null || val === undefined) ? '' : String(val); if (String(el.value) !== strVal) {
    \\el.value = strVal; for (let oi = 0; oi < optEls.length; oi++) { const o = optEls[oi]; if (o) o.selected = (String(o.value) === strVal); }
    \\dispatchInputAndChange(el); }
    \\}
    \\}
    \\}
    \\}
    \\function findDefaultSubmitButton(form) { if (!form || !form.querySelectorAll) return null; const btns = form.querySelectorAll('button, input');
    \\for (let i = 0; i < btns.length; i++) { const el = btns[i]; if (!el || el.disabled) continue; const tag = (el.tagName || '').toUpperCase();
    \\if (tag === 'BUTTON') { const t = String((el.getAttribute && el.getAttribute('type')) || 'submit').toLowerCase(); if (t === 'submit' || t === '') return el;
    \\} else if (tag === 'INPUT') { const t = String((el.getAttribute && el.getAttribute('type')) || '').toLowerCase();
    \\if (t === 'submit' || t === 'image') return el; }
    \\}
    \\return null; }
    \\function createDeclTool(form, doc) { return { _isDeclarativeFormTool: true, execute(args, opts) { fillFormControls(form, args);
    \\const submitBtn = findDefaultSubmitButton(form); activeToolForms.add(form); if (submitBtn) activeToolSubmits.add(submitBtn); let cleaned = false;
    \\function cleanup() { if (cleaned) return; cleaned = true; activeToolForms.delete(form); if (submitBtn) activeToolSubmits.delete(submitBtn); }
    \\const sig = opts && opts.signal; if (sig) { if (sig.aborted) { cleanup(); return Promise.reject(sig.reason || new DOMException('Aborted', 'AbortError')); }
    \\sig.addEventListener('abort', () => cleanup(), { once: true }); }
    \\const autoSubmit = !!(form.hasAttribute && form.hasAttribute('toolautosubmit')); if (autoSubmit) { return new Promise((resolve, reject) => {
    \\Promise.resolve().then(() => { if (sig && sig.aborted) { cleanup(); reject(sig.reason || new DOMException('Aborted', 'AbortError')); return; }
    \\const win = (doc && doc.defaultView) || globalThis; const SE = (win && win.SubmitEvent) || globalThis.SubmitEvent || globalThis.Event;
    \\const ev = new SE('submit', { bubbles: true, cancelable: true, submitter: submitBtn || null, agentInvoked: true, }); let dispatched = true; try {
    \\dispatched = form.dispatchEvent(ev); } catch (_) {}
    \\if (ev._capsurf_hasRespondWith) { Promise.resolve(ev._capsurf_respondWithPromise).then(
    \\v => { cleanup(); resolve(v); }, e => { cleanup(); reject(e); }
    \\); } else { if (dispatched && !ev.defaultPrevented && typeof form.submit === 'function') { try { form.submit(); } catch (_) {}
    \\}
    \\cleanup(); resolve(undefined); }
    \\}); }); }
    \\return new Promise((resolve, reject) => { if (sig) { sig.addEventListener('abort', () => { cleanup();
    \\reject(sig.reason || new DOMException('Aborted', 'AbortError')); }, { once: true }); }
    \\const onSubmit = (ev) => { form.removeEventListener('submit', onSubmit); if (ev && ev._capsurf_hasRespondWith) {
    \\Promise.resolve(ev._capsurf_respondWithPromise).then(
    \\v => { cleanup(); resolve(v); }, e => { cleanup(); reject(e); }
    \\); } else { cleanup(); resolve(undefined); }
    \\}; try { form.addEventListener('submit', onSubmit); } catch (_) {}
    \\}); }
    \\}; }
    \\function syncDocDeclarativeForms(doc) { if (!isActiveDoc(doc)) return; const mc = doc.modelContext;
    \\if (!mc || typeof mc.__capsurf_syncDeclTool !== 'function') return; observeDoc(doc); let tracked = docTrackedForms.get(doc); if (!tracked) {
    \\tracked = new Map(); docTrackedForms.set(doc, tracked); }
    \\const forms = doc.querySelectorAll ? doc.querySelectorAll('form') : []; const currentSet = new Set();
    \\for (let i = 0; i < forms.length; i++) currentSet.add(forms[i]); for (const [form, rec] of Array.from(tracked.entries())) {
    \\const connected = currentSet.has(form) && form.isConnected !== false; const tn = (connected && form.getAttribute) ? (form.getAttribute('toolname') || '') : '';
    \\const td = (connected && form.getAttribute) ? (form.getAttribute('tooldescription') || '') : ''; if (!connected || !tn || !td) { tracked.delete(form);
    \\mc.__capsurf_removeDeclTool(rec.name); }
    \\}
    \\for (let i = 0; i < forms.length; i++) { const form = forms[i]; if (!form || !form.getAttribute) continue; const tn = form.getAttribute('toolname') || '';
    \\const td = form.getAttribute('tooldescription') || ''; if (!tn || !td) continue; const tt = form.getAttribute('tooltitle') || '';
    \\const autoSub = !!(form.hasAttribute && form.hasAttribute('toolautosubmit')); const schema = buildFormToolSchema(form); const rec = tracked.get(form);
    \\if (rec) { if (rec.name !== tn || rec.title !== tt || rec.desc !== td || rec.schema !== schema || rec.autoSub !== autoSub) {
    \\const ok = mc.__capsurf_syncDeclTool(tn, tt, td, schema, rec.toolObj, rec.name); if (ok) { rec.name = tn; rec.title = tt; rec.desc = td; rec.schema = schema;
    \\rec.autoSub = autoSub; }
    \\}
    \\} else { const toolObj = createDeclTool(form, doc); const ok = mc.__capsurf_syncDeclTool(tn, tt, td, schema, toolObj, ''); if (ok) {
    \\tracked.set(form, { name: tn, title: tt, desc: td, schema, autoSub, toolObj }); }
    \\}
    \\}
    \\const iframes = doc.querySelectorAll ? doc.querySelectorAll('iframe') : []; for (let i = 0; i < iframes.length; i++) { try {
    \\const idoc = iframes[i].contentDocument; if (idoc && idoc !== doc && isActiveDoc(idoc)) { syncDocDeclarativeForms(idoc); }
    \\} catch (_) {}
    \\}
    \\}
    \\function observeDoc(doc) { if (!doc || observedDocs.has(doc)) return; if (typeof globalThis.MutationObserver !== 'function') return; observedDocs.add(doc);
    \\try { const mo = new globalThis.MutationObserver(() => { syncDocDeclarativeForms(doc); }); const root = doc.documentElement || doc; mo.observe(root, {
    \\childList: true, subtree: true, attributes: true, attributeFilter: [
    \\'toolname', 'tooldescription', 'tooltitle', 'toolautosubmit', 'name', 'type', 'required', 'multiple', 'disabled', 'step', 'value',
    \\'toolparamdescription', 'toolparamtitle'
    \\]
    \\}); } catch (_) {}
    \\}
    \\globalThis.__capsurf_syncDeclarativeForms = syncDocDeclarativeForms; globalThis.__capsurf_ensureDeclObserved = observeDoc;
    \\function ensureDocModelContextEnumerable() { try { const dp = globalThis.Document && globalThis.Document.prototype; if (dp) {
    \\const desc = Object.getOwnPropertyDescriptor(dp, 'modelContext'); if (desc && desc.get && !desc.enumerable) { Object.defineProperty(dp, 'modelContext', {
    \\get: desc.get, set: desc.set, enumerable: true, configurable: true, }); }
    \\}
    \\} catch (_) {}
    \\}
    \\ensureDocModelContextEnumerable(); if (typeof Promise === 'function') { Promise.resolve().then(ensureDocModelContextEnumerable); }
    \\if (globalThis.document) { try { syncDocDeclarativeForms(globalThis.document); } catch (_) {}
    \\if (typeof Promise === 'function') { Promise.resolve().then(() => { try { syncDocDeclarativeForms(globalThis.document); } catch (_) {}
    \\}); }
    \\if (typeof globalThis.document.addEventListener === 'function') { globalThis.document.addEventListener('DOMContentLoaded', () => {
    \\ensureDocModelContextEnumerable(); try { syncDocDeclarativeForms(globalThis.document); } catch (_) {}
    \\}, { once: true }); }
    \\}
    \\})();
;

pub fn registerModelContext(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };

    const et_ctor = getPropCStr(ctx, global, "EventTarget");
    defer JS_FreeValue(ctx, et_ctor);
    let et_proto = jsUndefined();
    if (jsIsObj(et_ctor)) {
        et_proto = getPropCStr(ctx, et_ctor, "prototype");
    }
    defer JS_FreeValue(ctx, et_proto);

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
    webidlDefineMethod(ctx, mc_proto, "registerTool", qjs_mc_register_tool, 1);
    webidlDefineMethod(ctx, mc_proto, "unregisterTool", qjs_mc_unregister_tool, 1);
    webidlDefineMethod(ctx, mc_proto, "getTools", qjs_mc_get_tools, 0);
    webidlDefineMethod(ctx, mc_proto, "executeTool", qjs_mc_execute_tool, 3);
    webidlDefineMethod(ctx, mc_proto, "waitForToolsUntil", qjs_mc_wait_for_tools_until, 1);
    webidlDefineGetterSetter(ctx, mc_proto, "ontoolchange", qjs_mc_get_ontoolchange, qjs_mc_set_ontoolchange);
    webidlDefineGetterSetter(ctx, mc_proto, "ontoolactivated", qjs_mc_get_ontoolactivated, qjs_mc_set_ontoolactivated);
    webidlDefineGetterSetter(ctx, mc_proto, "ontoolcancel", qjs_mc_get_ontoolcancel, qjs_mc_set_ontoolcancel);
    {
        const f_sync = unsafe { JS_NewCFunction2(ctx, qjs_mc_sync_decl_tool, "__capsurf_syncDeclTool", 6, JS_CFUNC_generic, 0) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, mc_proto, "__capsurf_syncDeclTool", f_sync, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        const f_rem = unsafe { JS_NewCFunction2(ctx, qjs_mc_remove_decl_tool, "__capsurf_removeDeclTool", 1, JS_CFUNC_generic, 0) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, mc_proto, "__capsurf_removeDeclTool", f_rem, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    webidlDefineToStringTag(ctx, mc_proto, "ModelContext");
    JS_SetClassProto(ctx, g_modelcontext_class_id, JS_DupValue(ctx, mc_proto));

    const mc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_modelcontext_ctor, "ModelContext", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mc_ctor, mc_proto);
    if (jsIsObj(et_ctor)) {
        * = JS_SetPrototype(ctx, mc_ctor, et_ctor);
    }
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

    // Register ToolActivatedEvent and ToolCancelEvent (subclasses of Event)
    const ev_ctor = getPropCStr(ctx, global, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    let ev_proto = jsUndefined();
    if (jsIsObj(ev_ctor)) {
        ev_proto = getPropCStr(ctx, ev_ctor, "prototype");
    }
    defer JS_FreeValue(ctx, ev_proto);

    if (g_toolactivatedevent_class_id == 0) {
        * = JS_NewClassID(rt, &g_toolactivatedevent_class_id);
    }
    let tae_def = JSClassDef{
        class_name: "ToolActivatedEvent",
        finalizer: qjs_toolactivatedevent_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_toolactivatedevent_class_id, &tae_def);
    webidlRegisterDescriptor(g_toolactivatedevent_class_id, 0, "ToolActivatedEvent");

    const tae_proto = JS_NewObject(ctx);
    if (jsIsObj(ev_proto)) {
        * = JS_SetPrototype(ctx, tae_proto, ev_proto);
    }
    webidlDefineGetterSetter(ctx, tae_proto, "toolName", qjs_toolactivatedevent_get_tool_name, null);
    webidlDefineToStringTag(ctx, tae_proto, "ToolActivatedEvent");
    JS_SetClassProto(ctx, g_toolactivatedevent_class_id, JS_DupValue(ctx, tae_proto));

    const tae_ctor = unsafe { JS_NewCFunction2(ctx, qjs_toolactivatedevent_ctor, "ToolActivatedEvent", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tae_ctor, tae_proto);
    if (JS_IsFunction(ctx, ev_ctor)) {
        * = JS_SetPrototype(ctx, tae_ctor, ev_ctor);
    }
    JS_FreeValue(ctx, tae_proto);

    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "ToolActivatedEvent", JS_DupValue(ctx, tae_ctor), JS_PROP_C_W_E); }
    if (jsIsObj(gt)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, gt, "ToolActivatedEvent", JS_DupValue(ctx, tae_ctor), JS_PROP_C_W_E); }
    }
    if (jsIsObj(win)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, "ToolActivatedEvent", JS_DupValue(ctx, tae_ctor), JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, tae_ctor);

    if (g_toolcancelevent_class_id == 0) {
        * = JS_NewClassID(rt, &g_toolcancelevent_class_id);
    }
    let tce_def = JSClassDef{
        class_name: "ToolCancelEvent",
        finalizer: qjs_toolcancelevent_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_toolcancelevent_class_id, &tce_def);
    webidlRegisterDescriptor(g_toolcancelevent_class_id, 0, "ToolCancelEvent");

    const tce_proto = JS_NewObject(ctx);
    if (jsIsObj(ev_proto)) {
        * = JS_SetPrototype(ctx, tce_proto, ev_proto);
    }
    webidlDefineGetterSetter(ctx, tce_proto, "toolName", qjs_toolcancelevent_get_tool_name, null);
    webidlDefineToStringTag(ctx, tce_proto, "ToolCancelEvent");
    JS_SetClassProto(ctx, g_toolcancelevent_class_id, JS_DupValue(ctx, tce_proto));

    const tce_ctor = unsafe { JS_NewCFunction2(ctx, qjs_toolcancelevent_ctor, "ToolCancelEvent", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tce_ctor, tce_proto);
    if (JS_IsFunction(ctx, ev_ctor)) {
        * = JS_SetPrototype(ctx, tce_ctor, ev_ctor);
    }
    JS_FreeValue(ctx, tce_proto);

    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "ToolCancelEvent", JS_DupValue(ctx, tce_ctor), JS_PROP_C_W_E); }
    if (jsIsObj(gt)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, gt, "ToolCancelEvent", JS_DupValue(ctx, tce_ctor), JS_PROP_C_W_E); }
    }
    if (jsIsObj(win)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, "ToolCancelEvent", JS_DupValue(ctx, tce_ctor), JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, tce_ctor);

    webidlDefineMethod(ctx, global, "__capsurf_getOrCreateDocModelContext", qjs_get_or_create_doc_model_context, 1);

    const doc_ctor = getPropCStr(ctx, global, "Document");
    defer JS_FreeValue(ctx, doc_ctor);
    if (jsIsObj(doc_ctor)) {
        const doc_proto = getPropCStr(ctx, doc_ctor, "prototype");
        defer JS_FreeValue(ctx, doc_proto);
        if (jsIsObj(doc_proto)) {
            webidlDefineGetterSetter(ctx, doc_proto, "modelContext", qjs_doc_get_model_context, null);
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
    }

    {
        const code = DECLARATIVE_WEBMCP_BOOTSTRAP_JS;
        let zbuf = OwnedBytes.init(std.heap.page_allocator);
        zbuf.appendSlice(code) catch return;
        zbuf.appendByte(0) catch return;
        const eval_res = unsafe { JS_Eval(ctx, @ptrCast(zbuf.items.ptr), code.len, "<declarative_webmcp>", 0) };
        if (jsIsException(eval_res)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, eval_res);
    }
}
