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
    JS_TAG_BOOL,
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
    JS_Eval,
    JS_GetException,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeCString,
    JS_NewStringUTF16,
    JS_ToCStringLenUTF16,
    JS_FreeCStringUTF16,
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
let g_mc_next_tool_id: u64 = 1;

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
    origin: []u8;
    exposed_to: std.ArrayListUnmanaged([]u8);
    tool_val: JSValue;
}

struct ModelContextData {
    tools: std.ArrayListUnmanaged(ToolEntry);
    ontoolchange_fn: JSValue;
    ontoolchange_wrapper: JSValue;
}

struct McToolCandidate {
    mc: JSValue;
    entry_idx: usize;
    name: []const u8;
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
// Part 1: ModelContext (WebMCP Imperative API)
// ============================================================================

fn mcFreeEntryFields(alloc: std.mem.Allocator, entry: *ToolEntry) {
    if (entry.name.len > 0) alloc.free(entry.name);
    if (entry.title.len > 0) alloc.free(entry.title);
    if (entry.description.len > 0) alloc.free(entry.description);
    if (entry.input_schema_json.len > 0) alloc.free(entry.input_schema_json);
    if (entry.origin.len > 0) alloc.free(entry.origin);
    let j: usize = 0;
    while (j < entry.exposed_to.items.len) : (j += 1) {
        if (entry.exposed_to.items[j].len > 0) alloc.free(entry.exposed_to.items[j]);
    }
    entry.exposed_to.deinit(alloc);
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
    let removed = data.tools.orderedRemove(idx);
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
    let data = alloc.create(ModelContextData) catch return null;
    data.tools = std.ArrayListUnmanaged(ToolEntry).empty;
    data.ontoolchange_fn = jsNull();
    data.ontoolchange_wrapper = jsNull();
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
        data.tools.deinit(alloc);
        JS_FreeValueRT(rt, data.ontoolchange_fn);
        JS_FreeValueRT(rt, data.ontoolchange_wrapper);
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
        JS_MarkValue(rt, data.ontoolchange_fn, mark_func);
        JS_MarkValue(rt, data.ontoolchange_wrapper, mark_func);
    }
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
    let fixed = alloc.alloc(u16, u16_len) catch return valueToSlice(ctx, val, alloc);
    defer alloc.free(fixed);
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
    defer alloc.free(raw_slice);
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
        alloc.free(origin_s);
        return null;
    }

    const host_s = getPropSliceString(ctx, url_obj, "hostname", alloc) orelse {
        alloc.free(origin_s);
        return null;
    };
    defer alloc.free(host_s);
    if (host_s.len == 0 || host_s[0] == '.') {
        alloc.free(origin_s);
        return null;
    }
    if (std.mem.indexOf(u8, host_s, "\xEF\xBF\xBD") != null) {
        alloc.free(origin_s);
        return null;
    }

    if (require_trustworthy) {
        const proto_s = getPropSliceString(ctx, url_obj, "protocol", alloc) orelse {
            alloc.free(origin_s);
            return null;
        };
        defer alloc.free(proto_s);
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
            alloc.free(origin_s);
            return null;
        }
    }
    return origin_s;
}

fn mcIsAboutBlankOrSrcdoc(ctx: *JSContext, doc: JSValue): bool {
    if (!jsIsObj(doc)) return false;
    const alloc = std.heap.c_allocator;
    if (u := getPropSliceString(ctx, doc, "URL", alloc)) {
        defer alloc.free(u);
        if (u.len == 0 || std.mem.eql(u8, u, "about:blank") || std.mem.eql(u8, u, "about:srcdoc")) return true;
        return false;
    }
    if (u2 := getPropSliceString(ctx, doc, "documentURI", alloc)) {
        defer alloc.free(u2);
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
        if (is_os1) return alloc.dupe(u8, "null") catch null;
    }
    if (jsIsObj(fe)) {
        const os2 = getPropCStr(ctx, fe, "_opaqueSandbox");
        const is_os2 = jsToBool(ctx, os2);
        JS_FreeValue(ctx, os2);
        if (is_os2) return alloc.dupe(u8, "null") catch null;
    }

    const inherit_blank = jsIsObj(fe) && mcIsAboutBlankOrSrcdoc(ctx, doc);

    if (jsIsObj(win)) {
        if (s := getPropSliceString(ctx, win, "origin", alloc)) {
            if (s.len > 0 && !(inherit_blank && std.mem.eql(u8, s, "null"))) return s;
            alloc.free(s);
        }
        const loc = getPropCStr(ctx, win, "location");
        defer JS_FreeValue(ctx, loc);
        if (jsIsObj(loc)) {
            if (s := getPropSliceString(ctx, loc, "origin", alloc)) {
                if (s.len > 0 && !(inherit_blank && std.mem.eql(u8, s, "null"))) return s;
                alloc.free(s);
            }
        }
    }
    if (jsIsObj(doc)) {
        const dloc = getPropCStr(ctx, doc, "location");
        defer JS_FreeValue(ctx, dloc);
        if (jsIsObj(dloc)) {
            if (s := getPropSliceString(ctx, dloc, "origin", alloc)) {
                if (s.len > 0 && !(inherit_blank && std.mem.eql(u8, s, "null"))) return s;
                alloc.free(s);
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
        alloc.free(s);
    }
    const gloc = getPropCStr(ctx, g, "location");
    defer JS_FreeValue(ctx, gloc);
    if (jsIsObj(gloc)) {
        if (s := getPropSliceString(ctx, gloc, "origin", alloc)) {
            if (s.len > 0) return s;
            alloc.free(s);
        }
    }
    return alloc.dupe(u8, "null") catch null;
}

fn mcIsToolsPolicyAllowed(ctx: *JSContext, doc: JSValue): bool {
    const alloc = std.heap.c_allocator;
    const win = mcGetDocWindow(ctx, doc);
    defer JS_FreeValue(ctx, win);
    const fe = mcGetFrameElement(ctx, doc, win);
    defer JS_FreeValue(ctx, fe);
    if (!jsIsObj(fe)) return true;

    const cur_origin = mcGetDocOrigin(ctx, doc, alloc) orelse return false;
    defer alloc.free(cur_origin);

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
    defer if (parent_origin.len > 0) alloc.free(parent_origin);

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
    defer if (allow_str.len > 0) alloc.free(allow_str);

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
                    defer alloc.free(tok_origin);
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
    exposed_to: *const std.ArrayListUnmanaged([]u8),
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
    exposed_to: *const std.ArrayListUnmanaged([]u8),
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
        defer alloc.free(other_origin);
        if (mcIsToolVisibleTo(source_mc, tool_origin, exposed_to, other_mc, other_origin)) {
            dispatchToolChangeEvent(ctx, other_mc);
        }
    }
}

fn mcDispatchWindowToolEvent(ctx: *JSContext, target_win: JSValue, ev_type: []const u8, tool_name: []const u8) {
    if (!jsIsObj(target_win)) return;
    const disp_fn = getPropCStr(ctx, target_win, "dispatchEvent");
    defer JS_FreeValue(ctx, disp_fn);
    if (!JS_IsFunction(ctx, disp_fn)) return;

    let ev_ctor = getPropCStr(ctx, target_win, "Event");
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        ev_ctor = getPropCStr(ctx, g, "Event");
    }
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;

    const type_js = jsNewString(ctx, ev_type);
    defer JS_FreeValue(ctx, type_js);
    let ev_args: [1]JSValue = [type_js];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&ev_args[0])) };
    if (jsIsException(ev)) {
        * = JS_GetException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, ev);
    unsafe { * = JS_SetPropertyStr(ctx, ev, "toolName", jsNewString(ctx, tool_name)); }

    let call_args: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, disp_fn, target_win, 1, @ptrCast(&call_args[0])) };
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
    let deleted_exposed = std.ArrayListUnmanaged([]u8).empty;
    defer if (deleted_name.len > 0) alloc.free(deleted_name);
    defer if (deleted_origin.len > 0) alloc.free(deleted_origin);
    defer {
        let k: usize = 0;
        while (k < deleted_exposed.items.len) : (k += 1) {
            alloc.free(deleted_exposed.items[k]);
        }
        deleted_exposed.deinit(alloc);
    }

    let did_delete = false;
    if (data := getOrInitModelContextData(ctx, mc_self)) {
        if (idx := mcFindIndexById(data, tool_id)) {
            const ent = &data.tools.items[idx];
            if (dn := alloc.dupe(u8, ent.name) catch null) deleted_name = dn;
            if (do := alloc.dupe(u8, ent.origin) catch null) deleted_origin = do;
            let ei: usize = 0;
            while (ei < ent.exposed_to.items.len) : (ei += 1) {
                if (ec := alloc.dupe(u8, ent.exposed_to.items[ei]) catch null) {
                    deleted_exposed.append(alloc, ec) catch alloc.free(ec);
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
    defer alloc.free(name_slice);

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
    defer if (schema_json.len > 0) alloc.free(schema_json);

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
    let exposed_list = std.ArrayListUnmanaged([]u8).empty;
    let exposed_owned = true;
    defer if (exposed_owned) {
        let ei: usize = 0;
        while (ei < exposed_list.items.len) : (ei += 1) {
            alloc.free(exposed_list.items[ei]);
        }
        exposed_list.deinit(alloc);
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
                exposed_list.append(alloc, parsed_orig) catch {
                    alloc.free(parsed_orig);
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
        desc_copy = mcToUSVSlice(ctx, raw_desc, alloc) orelse (alloc.dupe(u8, "") catch return jsException());
    } else {
        desc_copy = alloc.dupe(u8, "") catch return jsException();
    }

    const raw_title = getPropCStr(ctx, tool, "title");
    defer JS_FreeValue(ctx, raw_title);
    let title_copy: []u8 = [];
    if (!jsIsUndefined(raw_title)) {
        title_copy = mcToUSVSlice(ctx, raw_title, alloc) orelse (alloc.dupe(u8, "") catch return jsException());
    } else {
        title_copy = alloc.dupe(u8, "") catch return jsException();
    }

    const raw_ann = getPropCStr(ctx, tool, "annotations");
    defer JS_FreeValue(ctx, raw_ann);
    let has_annotations = false;
    let read_only_hint = false;
    let untrusted_content_hint = false;
    let consequential_hint = false;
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
    }

    const doc_origin = mcGetDocOrigin(ctx, doc, alloc) orelse (alloc.dupe(u8, "null") catch return jsException());
    const name_copy = alloc.dupe(u8, name_slice) catch {
        alloc.free(desc_copy);
        alloc.free(title_copy);
        alloc.free(doc_origin);
        return jsException();
    };
    const schema_copy: []u8 = if (has_schema) (alloc.dupe(u8, schema_json) catch {
        alloc.free(name_copy);
        alloc.free(desc_copy);
        alloc.free(title_copy);
        alloc.free(doc_origin);
        return jsException();
    }) else [];

    const tool_id = g_mc_next_tool_id;
    g_mc_next_tool_id += 1;

    data.tools.append(alloc, ToolEntry{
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
        origin: doc_origin,
        exposed_to: exposed_list,
        tool_val: JS_DupValue(ctx, tool),
    }) catch {
        alloc.free(name_copy);
        alloc.free(desc_copy);
        alloc.free(title_copy);
        alloc.free(doc_origin);
        if (schema_copy.len > 0) alloc.free(schema_copy);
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
    defer if (key.len > 0) alloc.free(key);

    if (data := getOrInitModelContextData(ctx, this_val)) {
        if (idx := mcFindIndex(data, key)) {
            const ent = &data.tools.items[idx];
            const orig_copy = alloc.dupe(u8, ent.origin) catch return jsException();
            defer alloc.free(orig_copy);
            let exp_copy = std.ArrayListUnmanaged([]u8).empty;
            defer {
                let k: usize = 0;
                while (k < exp_copy.items.len) : (k += 1) alloc.free(exp_copy.items[k]);
                exp_copy.deinit(alloc);
            }
            let ei: usize = 0;
            while (ei < ent.exposed_to.items.len) : (ei += 1) {
                if (ec := alloc.dupe(u8, ent.exposed_to.items[ei]) catch null) {
                    exp_copy.append(alloc, ec) catch alloc.free(ec);
                }
            }
            mcDeleteToolByIndex(ctx, data, idx);
            deleteGlobalToolProp(ctx, key);
            mcBroadcastToolChange(ctx, this_val, orig_copy, &exp_copy);
        }
    }
    return makePromiseResolved(ctx, jsUndefined());
}

fn mcOriginInList(list: *const std.ArrayListUnmanaged([]u8), target: []const u8): bool {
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
    let from_origins = std.ArrayListUnmanaged([]u8).empty;
    defer {
        let fi: usize = 0;
        while (fi < from_origins.items.len) : (fi += 1) alloc.free(from_origins.items[fi]);
        from_origins.deinit(alloc);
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
                    from_origins.append(alloc, parsed_orig) catch {
                        alloc.free(parsed_orig);
                        return jsException();
                    };
                }
            }
        }
    }

    const caller_origin = mcGetDocOrigin(ctx, caller_doc, alloc) orelse (alloc.dupe(u8, "null") catch return jsException());
    defer alloc.free(caller_origin);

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
    let candidates = std.ArrayListUnmanaged(McToolCandidate).empty;
    defer {
        let ci: usize = 0;
        while (ci < candidates.items.len) : (ci += 1) {
            JS_FreeValue(ctx, candidates.items[ci].mc);
        }
        candidates.deinit(alloc);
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
                        candidates.append(alloc, McToolCandidate{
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
    const target_win = unsafe { func_data[1] };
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
        defer alloc.free(name_s);
        mcDispatchWindowToolEvent(ctx, target_win, "toolcancel", name_s);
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
    const target_win = unsafe { func_data[5] };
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
            defer alloc.free(name_s);
            mcDispatchWindowToolEvent(ctx, target_win, "toolcancel", name_s);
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
    defer alloc.free(name_slice);

    // 4. Validate tool.origin (opaque or unparseable URL -> synchronous NotSupportedError)
    const target_origin = mcParseValidOrigin(ctx, raw_origin, false, alloc) orelse {
        return mcRejectDOMException(ctx, this_val, "NotSupportedError", "executeTool: tool origin is opaque or invalid");
    };
    defer alloc.free(target_origin);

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
        defer alloc.free(input_str_slice);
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
    const caller_origin = mcGetDocOrigin(ctx, caller_doc, alloc) orelse (alloc.dupe(u8, "null") catch return jsException());
    defer alloc.free(caller_origin);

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
        unsafe { * = JS_SetPropertyStr(ctx, state_obj, "settled", jsBool(true)); }
        const exc = mcNewDOMExceptionObj(ctx, this_val, "UnknownError", "Tool execution threw an error");
        defer JS_FreeValue(ctx, exc);
        let rej_args: [1]JSValue = [exc];
        const rr = unsafe { JS_Call(ctx, resolving[1], jsUndefined(), 1, @ptrCast(&rej_args[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
        return promise;
    }
    defer JS_FreeValue(ctx, res);

    // Fire toolactivated event on target window
    mcDispatchWindowToolEvent(ctx, found_win, "toolactivated", name_slice);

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
    let data = alloc.create(ModelContextData) catch {
        JS_FreeValue(ctx, mc);
        return jsException();
    };
    data.tools = std.ArrayListUnmanaged(ToolEntry).empty;
    data.ontoolchange_fn = jsNull();
    data.ontoolchange_wrapper = jsNull();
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
    if (std.mem.eql(u8, cmd, "insertparagraph")) return true;
    if (std.mem.eql(u8, cmd, "inserthorizontalrule")) return true;
    if (std.mem.eql(u8, cmd, "insertimage")) return true;
    if (std.mem.eql(u8, cmd, "delete")) return true;
    if (std.mem.eql(u8, cmd, "forwarddelete")) return true;
    if (std.mem.eql(u8, cmd, "selectall")) return true;
    if (std.mem.eql(u8, cmd, "removeformat")) return true;
    if (std.mem.eql(u8, cmd, "outdent")) return true;
    if (std.mem.eql(u8, cmd, "indent")) return true;
    if (std.mem.eql(u8, cmd, "insertorderedlist")) return true;
    if (std.mem.eql(u8, cmd, "insertunorderedlist")) return true;
    if (std.mem.eql(u8, cmd, "unlink")) return true;
    if (std.mem.eql(u8, cmd, "createlink")) return true;
    if (std.mem.eql(u8, cmd, "formatblock")) return true;
    if (std.mem.eql(u8, cmd, "fontname")) return true;
    if (std.mem.eql(u8, cmd, "fontsize")) return true;
    if (std.mem.eql(u8, cmd, "forecolor")) return true;
    if (std.mem.eql(u8, cmd, "backcolor")) return true;
    if (std.mem.eql(u8, cmd, "hilitecolor")) return true;
    if (std.mem.eql(u8, cmd, "undo")) return true;
    if (std.mem.eql(u8, cmd, "redo")) return true;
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

fn getEditingStateObj(ctx: *JSContext, doc_in: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = getDocForEditing(ctx, doc_in);
    defer JS_FreeValue(ctx, doc);

    if (jsIsObj(doc)) {
        const existing = getPropCStr(ctx, doc, "__capsurf_editing_state");
        if (jsIsObj(existing)) return existing;
        JS_FreeValue(ctx, existing);
    } else {
        const existing_g = getPropCStr(ctx, g, "__capsurf_editing_state");
        if (jsIsObj(existing_g)) return existing_g;
        JS_FreeValue(ctx, existing_g);
    }

    const st = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "styleWithCSS", jsBool(false));
        * = JS_SetPropertyStr(ctx, st, "defaultParagraphSeparator", jsNewString(ctx, "div"));
    }
    if (jsIsObj(doc)) {
        const def_res = unsafe { JS_DefinePropertyValueStr(ctx, doc, "__capsurf_editing_state", JS_DupValue(ctx, st), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
        if (def_res > 0) {
            const verify = getPropCStr(ctx, doc, "__capsurf_editing_state");
            const ok = jsIsObj(verify);
            JS_FreeValue(ctx, verify);
            if (ok) return st;
        } else if (def_res < 0) {
            JS_FreeValue(ctx, unsafe { JS_GetException(ctx) });
        }
    }
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, g, "__capsurf_editing_state", JS_DupValue(ctx, st), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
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

fn isNodeInShadowRoot(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 11) {
            const sr_host = getPropCStr(ctx, cur, "host");
            const has_host = jsIsObj(sr_host);
            JS_FreeValue(ctx, sr_host);
            if (has_host) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn findShadowEditableTarget(ctx: *JSContext, sr: JSValue): JSValue {
    if (!jsIsObj(sr)) return jsNull();
    const qs = getPropCStr(ctx, sr, "querySelector");
    if (JS_IsFunction(ctx, qs)) {
        const sel_s = jsNewString(ctx, "[contenteditable]");
        let a: [1]JSValue = [sel_s];
        const found = unsafe { JS_Call(ctx, qs, sr, 1, @ptrCast(&a[0])) };
        JS_FreeValue(ctx, sel_s);
        JS_FreeValue(ctx, qs);
        if (jsIsException(found)) {
            * = JS_GetException(ctx);
        } else if (jsIsObj(found)) {
            if (isNodeEditable(ctx, found)) return found;
            JS_FreeValue(ctx, found);
        } else {
            JS_FreeValue(ctx, found);
        }
    } else {
        JS_FreeValue(ctx, qs);
    }
    const fc = getPropCStr(ctx, sr, "firstElementChild");
    if (jsIsObj(fc)) {
        if (isNodeEditable(ctx, fc)) return fc;
        JS_FreeValue(ctx, fc);
    } else {
        JS_FreeValue(ctx, fc);
    }
    return jsNull();
}

fn createRangeSelectingNodeContents(ctx: *JSContext, doc: JSValue, target: JSValue): JSValue {
    if (!jsIsObj(doc) || !jsIsObj(target)) return jsNull();
    const cr_fn = getPropCStr(ctx, doc, "createRange");
    defer JS_FreeValue(ctx, cr_fn);
    if (!JS_IsFunction(ctx, cr_fn)) return jsNull();
    let dummy: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_Call(ctx, cr_fn, doc, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(r)) {
        * = JS_GetException(ctx);
        return jsNull();
    }
    if (!jsIsObj(r)) {
        JS_FreeValue(ctx, r);
        return jsNull();
    }
    const snc = getPropCStr(ctx, r, "selectNodeContents");
    defer JS_FreeValue(ctx, snc);
    if (JS_IsFunction(ctx, snc)) {
        let a: [1]JSValue = [target];
        const res = unsafe { JS_Call(ctx, snc, r, 1, @ptrCast(&a[0])) };
        if (jsIsException(res)) * = JS_GetException(ctx) else JS_FreeValue(ctx, res);
    }
    return r;
}

fn resolveShadowFallbackRange(ctx: *JSContext, doc_in: JSValue, base_range: JSValue): JSValue {
    const doc = getDocForEditing(ctx, doc_in);
    defer JS_FreeValue(ctx, doc);
    if (!jsIsObj(doc)) return base_range;

    let sr = jsNull();
    if (jsIsObj(base_range)) {
        const sc = getPropCStr(ctx, base_range, "startContainer");
        defer JS_FreeValue(ctx, sc);
        if (jsIsObj(sc)) {
            const sc_sr = getPropCStr(ctx, sc, "shadowRoot");
            if (jsIsObj(sc_sr)) {
                sr = sc_sr;
            } else {
                JS_FreeValue(ctx, sc_sr);
                // If base_range is already on an editable light-DOM node, keep it
                if (isNodeEditable(ctx, sc)) return base_range;
            }
        }
    }
    if (!jsIsObj(sr)) {
        const ae = getPropCStr(ctx, doc, "activeElement");
        if (jsIsObj(ae)) {
            const ae_sr = getPropCStr(ctx, ae, "shadowRoot");
            if (jsIsObj(ae_sr)) {
                sr = ae_sr;
            } else {
                JS_FreeValue(ctx, ae_sr);
            }
        }
        JS_FreeValue(ctx, ae);
    }
    if (!jsIsObj(sr)) {
        const body = getPropCStr(ctx, doc, "body");
        if (jsIsObj(body)) {
            let child = getPropCStr(ctx, body, "firstElementChild");
            let g: usize = 0;
            while (jsIsObj(child) && g < 32) : (g += 1) {
                const c_sr = getPropCStr(ctx, child, "shadowRoot");
                if (jsIsObj(c_sr)) {
                    sr = c_sr;
                    JS_FreeValue(ctx, child);
                    break;
                }
                JS_FreeValue(ctx, c_sr);
                const next = getPropCStr(ctx, child, "nextElementSibling");
                JS_FreeValue(ctx, child);
                child = next;
            }
            if (!jsIsObj(sr)) JS_FreeValue(ctx, child);
        }
        JS_FreeValue(ctx, body);
    }
    if (!jsIsObj(sr)) return base_range;
    defer JS_FreeValue(ctx, sr);

    const target = findShadowEditableTarget(ctx, sr);
    if (!jsIsObj(target)) {
        JS_FreeValue(ctx, target);
        return base_range;
    }
    defer JS_FreeValue(ctx, target);

    const new_r = createRangeSelectingNodeContents(ctx, doc, target);
    if (jsIsObj(new_r)) {
        JS_FreeValue(ctx, base_range);
        return new_r;
    }
    JS_FreeValue(ctx, new_r);
    return base_range;
}

fn getActiveEditingRange(ctx: *JSContext, doc: JSValue): JSValue {
    const sel = getSelectionObj(ctx, doc);
    defer JS_FreeValue(ctx, sel);
    if (!jsIsObj(sel)) return resolveShadowFallbackRange(ctx, doc, jsNull());
    const rc = getPropInt(ctx, sel, "rangeCount", 0);
    if (rc <= 0) return resolveShadowFallbackRange(ctx, doc, jsNull());
    const get_range = getPropCStr(ctx, sel, "getRangeAt");
    defer JS_FreeValue(ctx, get_range);
    if (!JS_IsFunction(ctx, get_range)) return resolveShadowFallbackRange(ctx, doc, jsNull());
    let args: [1]JSValue = [jsInt(0)];
    const r = unsafe { JS_Call(ctx, get_range, sel, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        * = JS_GetException(ctx);
        return resolveShadowFallbackRange(ctx, doc, jsNull());
    }
    return resolveShadowFallbackRange(ctx, doc, r);
}

fn getVerticalAlignState(ctx: *JSContext, node: JSValue): u8 {
    if (!jsIsObj(node)) return 0;
    const alloc = std.heap.c_allocator;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    let has_sub = false;
    let has_sup = false;
    while (jsIsObj(cur)) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "sub")) {
            has_sub = true;
        } else if (std.mem.eql(u8, tag, "sup")) {
            has_sup = true;
        }
        if (tag.len > 0) alloc.free(tag);
        if (has_sub && has_sup) {
            JS_FreeValue(ctx, cur);
            return 3;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    if (has_sub) return 1;
    if (has_sup) return 2;
    return 0;
}

fn isNodeObliqueFontStyle(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const alloc = std.heap.c_allocator;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const style_obj = getPropCStr(ctx, cur, "style");
            if (jsIsObj(style_obj)) {
                const fs = getPropCStr(ctx, style_obj, "fontStyle");
                if (jsToBool(ctx, fs)) {
                    if (s := valueToLowerSlice(ctx, fs, alloc)) {
                        const is_obl = std.mem.eql(u8, s, "oblique");
                        const is_it = std.mem.eql(u8, s, "italic");
                        const is_norm = std.mem.eql(u8, s, "normal");
                        alloc.free(s);
                        if (is_obl) {
                            JS_FreeValue(ctx, fs);
                            JS_FreeValue(ctx, style_obj);
                            JS_FreeValue(ctx, cur);
                            return true;
                        }
                        if (is_it || is_norm) {
                            JS_FreeValue(ctx, fs);
                            JS_FreeValue(ctx, style_obj);
                            JS_FreeValue(ctx, cur);
                            return false;
                        }
                    }
                }
                JS_FreeValue(ctx, fs);
            }
            JS_FreeValue(ctx, style_obj);
            const tag_s = getNodeTagLower(ctx, cur, alloc);
            const is_it_tag = std.mem.eql(u8, tag_s, "i") || std.mem.eql(u8, tag_s, "em") ||
                std.mem.eql(u8, tag_s, "cite") || std.mem.eql(u8, tag_s, "dfn") ||
                std.mem.eql(u8, tag_s, "var") || std.mem.eql(u8, tag_s, "address");
            if (tag_s.len > 0) alloc.free(tag_s);
            if (is_it_tag) {
                JS_FreeValue(ctx, cur);
                return false;
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn isNodeStyledForCommand(ctx: *JSContext, node: JSValue, cmd: []const u8): bool {
    if (!jsIsObj(node)) return false;
    if (std.mem.eql(u8, cmd, "subscript")) {
        return getVerticalAlignState(ctx, node) == 1;
    }
    if (std.mem.eql(u8, cmd, "superscript")) {
        return getVerticalAlignState(ctx, node) == 2;
    }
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
                } else if (elemHasIdOrClass(ctx, cur, alloc)) {
                    if (cw := getComputedStyleProp(ctx, cur, "fontWeight", alloc)) {
                        defer alloc.free(cw);
                        const cur_b = isCssFontWeightBoldStr(cw);
                        const par_n = getPropCStr(ctx, cur, "parentNode");
                        defer JS_FreeValue(ctx, par_n);
                        let par_b = false;
                        if (jsIsObj(par_n) && getPropInt(ctx, par_n, "nodeType", 0) == 1) {
                            if (pw := getComputedStyleProp(ctx, par_n, "fontWeight", alloc)) {
                                par_b = isCssFontWeightBoldStr(pw);
                                alloc.free(pw);
                            }
                        }
                        if (cur_b != par_b) {
                            if (cur_b) matched = true else explicit_false = true;
                        }
                    }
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
            let td_explicit_other = false;
            if (jsIsObj(style_obj)) {
                const td = getPropCStr(ctx, style_obj, "textDecoration");
                if (jsToBool(ctx, td)) {
                    if (s := valueToLowerSlice(ctx, td, alloc)) {
                        const tr = std.mem.trim(u8, s, " \t\r\n");
                        if (std.mem.indexOf(u8, tr, "underline") != null) {
                            matched = true;
                        } else if (std.mem.eql(u8, tr, "none")) {
                            explicit_false = true;
                        } else if (tr.len > 0 && !std.mem.eql(u8, tr, "inherit") && !std.mem.eql(u8, tr, "initial") && !std.mem.eql(u8, tr, "unset")) {
                            td_explicit_other = true;
                        }
                        alloc.free(s);
                    }
                }
                JS_FreeValue(ctx, td);
                if (!matched && !explicit_false && !td_explicit_other) {
                    const tdl = getPropCStr(ctx, style_obj, "textDecorationLine");
                    if (jsToBool(ctx, tdl)) {
                        if (s := valueToLowerSlice(ctx, tdl, alloc)) {
                            const tr = std.mem.trim(u8, s, " \t\r\n");
                            if (std.mem.indexOf(u8, tr, "underline") != null) {
                                matched = true;
                            } else if (std.mem.eql(u8, tr, "none")) {
                                explicit_false = true;
                            } else if (tr.len > 0 && !std.mem.eql(u8, tr, "inherit") && !std.mem.eql(u8, tr, "initial") && !std.mem.eql(u8, tr, "unset")) {
                                td_explicit_other = true;
                            }
                            alloc.free(s);
                        }
                    }
                    JS_FreeValue(ctx, tdl);
                }
            }
            if (!matched && !explicit_false && !td_explicit_other) {
                if (std.mem.eql(u8, tag_s, "u") || std.mem.eql(u8, tag_s, "ins")) {
                    matched = true;
                } else if (elemHasIdOrClass(ctx, cur, alloc)) {
                    if (ctd := getComputedStyleProp(ctx, cur, "textDecoration", alloc)) {
                        defer alloc.free(ctd);
                        if (std.mem.indexOf(u8, ctd, "underline") != null) {
                            matched = true;
                        }
                    }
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
            if (std.mem.eql(u8, tag_s, "sub")) {
                matched = true;
            }
        } else if (std.mem.eql(u8, cmd, "superscript")) {
            if (std.mem.eql(u8, tag_s, "sup")) {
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

fn utf16LenOfUtf8(s: []const u8): i32 {
    let i: usize = 0;
    let u16_len: i32 = 0;
    while (i < s.len) {
        const b = s[i];
        if (b < 0x80) {
            i += 1;
            u16_len += 1;
        } else if ((b & 0xE0) == 0xC0 && i + 1 < s.len) {
            i += 2;
            u16_len += 1;
        } else if ((b & 0xF0) == 0xE0 && i + 2 < s.len) {
            i += 3;
            u16_len += 1;
        } else if ((b & 0xF8) == 0xF0 && i + 3 < s.len) {
            i += 4;
            u16_len += 2;
        } else {
            i += 1;
            u16_len += 1;
        }
    }
    return u16_len;
}

fn utf16OffsetToUtf8Byte(s: []const u8, utf16_off: i32): usize {
    if (utf16_off <= 0) return 0;
    let i: usize = 0;
    let u16_cur: i32 = 0;
    while (i < s.len && u16_cur < utf16_off) {
        const b = s[i];
        if (b < 0x80) {
            i += 1;
            u16_cur += 1;
        } else if ((b & 0xE0) == 0xC0 && i + 1 < s.len) {
            i += 2;
            u16_cur += 1;
        } else if ((b & 0xF0) == 0xE0 && i + 2 < s.len) {
            i += 3;
            u16_cur += 1;
        } else if ((b & 0xF8) == 0xF0 && i + 3 < s.len) {
            i += 4;
            u16_cur += 2;
        } else {
            i += 1;
            u16_cur += 1;
        }
    }
    return i;
}

fn utf8PrevCodepointStart(s: []const u8, byte_pos: usize): usize {
    if (byte_pos == 0) return 0;
    let p = byte_pos - 1;
    while (p > 0 && (s[p] & 0xC0) == 0x80) : (p -= 1) {}
    return p;
}

fn utf8NextCodepointEnd(s: []const u8, byte_pos: usize): usize {
    if (byte_pos >= s.len) return s.len;
    const b = s[byte_pos];
    if (b < 0x80) return byte_pos + 1;
    if ((b & 0xE0) == 0xC0 && byte_pos + 1 < s.len) return byte_pos + 2;
    if ((b & 0xF0) == 0xE0 && byte_pos + 2 < s.len) return byte_pos + 3;
    if ((b & 0xF8) == 0xF0 && byte_pos + 3 < s.len) return byte_pos + 4;
    return byte_pos + 1;
}

fn getJsStrLen(ctx: *JSContext, val: JSValue): i32 {
    if (val.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
        if (ptr != null) {
            const slice = unsafe { ptr.?[0..len] };
            const u16_len = utf16LenOfUtf8(slice);
            JS_FreeCString(ctx, ptr);
            return u16_len;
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
        } else {
            const btag = getNodeTagLower(ctx, node, alloc);
            const is_br = std.mem.eql(u8, btag, "br");
            if (btag.len > 0) alloc.free(btag);
            if (is_br) {
                w.out.append(alloc, JS_DupValue(ctx, node)) catch {};
            }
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

fn walkRangeAlignNodes(ctx: *JSContext, node: JSValue, w: *WalkCtx) {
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
        } else {
            const btag = getNodeTagLower(ctx, node, alloc);
            const is_align_leaf = std.mem.eql(u8, btag, "br") ||
                std.mem.eql(u8, btag, "img") ||
                std.mem.eql(u8, btag, "input") ||
                std.mem.eql(u8, btag, "iframe") ||
                std.mem.eql(u8, btag, "object") ||
                std.mem.eql(u8, btag, "hr");
            if (btag.len > 0) alloc.free(btag);
            if (is_align_leaf) {
                w.out.append(alloc, JS_DupValue(ctx, node)) catch {};
            }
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
        walkRangeAlignNodes(ctx, kids.items[i], w);
        if (w.done) return;
    }

    const klen = @as(i32, @intCast(kids.items.len));
    if (jsStrictEq(node, w.sc) && w.so >= klen) w.started = true;
    if (jsStrictEq(node, w.ec) && w.eo >= klen) w.done = true;
}

fn collectRangeAlignNodes(ctx: *JSContext, range: JSValue, out: *std.ArrayListUnmanaged(JSValue)) {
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
    walkRangeAlignNodes(ctx, ancestor, &w);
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
    list.* = std.ArrayListUnmanaged(JSValue).empty;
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

fn extractStyleAttrPropLower(ctx: *JSContext, elem: JSValue, prop_name: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    const raw = callGetAttributeLower(ctx, elem, "style", alloc) orelse return null;
    defer alloc.free(raw);
    let pos: usize = 0;
    while (pos < raw.len) {
        const semi = std.mem.indexOfScalarPos(u8, raw, pos, ';') orelse raw.len;
        const decl = std.mem.trim(u8, raw[pos..semi], " \t\r\n");
        if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
            const k = std.mem.trim(u8, decl[0..colon], " \t\r\n");
            if (std.mem.eql(u8, k, prop_name)) {
                const v = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
                if (v.len > 0) {
                    return alloc.dupe(u8, v) catch null;
                }
            }
        }
        pos = if (semi < raw.len) semi + 1 else raw.len;
    }
    return null;
}

fn isPureTextDecoStyleAttr(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): bool {
    const raw = callGetAttributeLower(ctx, elem, "style", alloc) orelse return false;
    defer alloc.free(raw);
    const trimmed_end = std.mem.trimEnd(u8, raw, " \t\r\n;");
    if (std.mem.indexOfScalar(u8, trimmed_end, ';') != null) return false;
    const colon = std.mem.indexOfScalar(u8, trimmed_end, ':') orelse return false;
    const k = std.mem.trim(u8, trimmed_end[0..colon], " \t\r\n");
    return std.mem.eql(u8, k, "text-decoration") || std.mem.eql(u8, k, "text-decoration-line");
}

fn getElemTextDecoLower(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (jsIsObj(style_obj)) {
        const td = getPropCStr(ctx, style_obj, "textDecoration");
        if (jsToBool(ctx, td)) {
            if (s := valueToLowerSlice(ctx, td, alloc)) {
                const trimmed = std.mem.trim(u8, s, " \t\r\n");
                if (trimmed.len > 0) {
                    JS_FreeValue(ctx, td);
                    return s;
                }
                alloc.free(s);
            }
        }
        JS_FreeValue(ctx, td);
        const tdl = getPropCStr(ctx, style_obj, "textDecorationLine");
        if (jsToBool(ctx, tdl)) {
            if (s := valueToLowerSlice(ctx, tdl, alloc)) {
                const trimmed = std.mem.trim(u8, s, " \t\r\n");
                if (trimmed.len > 0) {
                    JS_FreeValue(ctx, tdl);
                    return s;
                }
                alloc.free(s);
            }
        }
        JS_FreeValue(ctx, tdl);
    }
    if (s := extractStyleAttrPropLower(ctx, elem, "text-decoration", alloc)) {
        return s;
    }
    return extractStyleAttrPropLower(ctx, elem, "text-decoration-line", alloc);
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
        std.mem.eql(u8, tag, "ul") ||
        std.mem.eql(u8, tag, "xmp") ||
        std.mem.eql(u8, tag, "listing") ||
        std.mem.eql(u8, tag, "plaintext");
}

fn isAllowedChildOfDiv(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3 || nt == 8) return true;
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

fn isHtmlAlignAttrTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "caption") ||
        std.mem.eql(u8, tag, "col") ||
        std.mem.eql(u8, tag, "colgroup") ||
        std.mem.eql(u8, tag, "hr") ||
        std.mem.eql(u8, tag, "legend") ||
        std.mem.eql(u8, tag, "iframe") ||
        std.mem.eql(u8, tag, "img") ||
        std.mem.eql(u8, tag, "input") ||
        std.mem.eql(u8, tag, "object");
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
        const skip_inline = !isBlockNodeForEditing(ctx, cur);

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
            const tag = getNodeTagLower(ctx, cur, alloc);
            const supports_align = isHtmlAlignAttrTag(tag);
            const is_center = std.mem.eql(u8, tag, "center");
            const is_th = std.mem.eql(u8, tag, "th");
            if (tag.len > 0) alloc.free(tag);
            if (supports_align) {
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
            }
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
    return if (is_rtl) "right" else "left";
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

fn isBrElementForJustify(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const alloc = std.heap.c_allocator;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return std.mem.eql(u8, tag, "br");
}

fn unwrapBlockElemPreservingBreaks(ctx: *JSContext, node: JSValue) {
    if (!jsIsObj(node)) return;
    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const lc = getPropCStr(ctx, node, "lastChild");
    const next = getPropCStr(ctx, node, "nextSibling");
    const need_after_br = jsIsObj(lc) &&
        !isBlockNodeForEditing(ctx, lc) &&
        !isBrElementForJustify(ctx, lc) &&
        getPropInt(ctx, lc, "nodeType", 0) != 8 &&
        jsIsObj(next) &&
        !isBlockNodeForEditing(ctx, next) &&
        !isBrElementForJustify(ctx, next) &&
        getPropInt(ctx, next, "nodeType", 0) != 8 &&
        !isInvisibleWhitespaceTextNode(ctx, next);
    JS_FreeValue(ctx, lc);
    if (need_after_br) {
        const doc = getPropCStr(ctx, node, "ownerDocument");
        const ce_fn = if (jsIsObj(doc)) getPropCStr(ctx, doc, "createElement") else jsUndefined();
        const ins_fn = getPropCStr(ctx, parent, "insertBefore");
        if (jsIsObj(doc) && JS_IsFunction(ctx, ce_fn) && JS_IsFunction(ctx, ins_fn)) {
            const br_tag = jsNewString(ctx, "br");
            let ca: [1]JSValue = [br_tag];
            const br = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, br_tag);
            if (!jsIsException(br) && jsIsObj(br)) {
                let ia: [2]JSValue = [br, next];
                const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                JS_FreeValue(ctx, br);
            } else if (jsIsException(br)) {
                * = JS_GetException(ctx);
            }
        }
        JS_FreeValue(ctx, ins_fn);
        JS_FreeValue(ctx, ce_fn);
        JS_FreeValue(ctx, doc);
    }
    JS_FreeValue(ctx, next);
    unwrapPreservingChildren(ctx, node);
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

    let had_align = false;
    if (aa := callGetAttributeLower(ctx, node, "align", alloc)) {
        alloc.free(aa);
        callRemoveAttribute(ctx, node, "align");
        had_align = true;
    }

    let had_ta = false;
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
            had_ta = true;
            unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textAlign", jsNewString(ctx, "")); }
            if (sv := callGetAttributeLower(ctx, node, "style", alloc)) {
                const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
                alloc.free(sv);
                if (empty_s) callRemoveAttribute(ctx, node, "style");
            }
        }
    }
    JS_FreeValue(ctx, style_obj);

    const is_center = std.mem.eql(u8, tag, "center");
    const is_div_or_span = std.mem.eql(u8, tag, "div") || std.mem.eql(u8, tag, "span");
    if (is_center || (is_div_or_span && (had_align || had_ta))) {
        const attrs = getPropCStr(ctx, node, "attributes");
        const attrs_len = getPropInt(ctx, attrs, "length", 0);
        JS_FreeValue(ctx, attrs);
        if (attrs_len == 0) {
            if (is_center || std.mem.eql(u8, tag, "div")) {
                unwrapBlockElemPreservingBreaks(ctx, node);
            } else {
                unwrapPreservingChildren(ctx, node);
            }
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

fn isInlineOnlyBlockTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "xmp") ||
        std.mem.eql(u8, tag, "listing") ||
        std.mem.eql(u8, tag, "plaintext") ||
        std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "address") ||
        std.mem.eql(u8, tag, "legend");
}

fn stripAlignFromSingleElem(ctx: *JSContext, node: JSValue, allow_unwrap: bool): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (!isNodeEditable(ctx, node)) return false;
    const alloc = std.heap.c_allocator;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);

    let had_align = false;
    if (aa := callGetAttributeLower(ctx, node, "align", alloc)) {
        alloc.free(aa);
        callRemoveAttribute(ctx, node, "align");
        had_align = true;
    }

    let had_ta = false;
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
            had_ta = true;
            unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textAlign", jsNewString(ctx, "")); }
            if (sv := callGetAttributeLower(ctx, node, "style", alloc)) {
                const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
                alloc.free(sv);
                if (empty_s) callRemoveAttribute(ctx, node, "style");
            }
        }
    }
    JS_FreeValue(ctx, style_obj);

    if (allow_unwrap) {
        const is_center = std.mem.eql(u8, tag, "center");
        const is_div = std.mem.eql(u8, tag, "div");
        if (is_center || (is_div && (had_align || had_ta))) {
            const attrs = getPropCStr(ctx, node, "attributes");
            const attrs_len = getPropInt(ctx, attrs, "length", 0);
            JS_FreeValue(ctx, attrs);
            if (attrs_len == 0) {
                unwrapBlockElemPreservingBreaks(ctx, node);
                return true;
            }
        }
    }
    return false;
}

fn findDirectChildIndexForJustify(ctx: *JSContext, parent: JSValue, kids: []const JSValue, node: JSValue): i32 {
    if (!jsIsObj(node)) return -1;
    let cur = JS_DupValue(ctx, node);
    while (jsIsObj(cur)) {
        const p = getPropCStr(ctx, cur, "parentNode");
        if (jsStrictEq(p, parent)) {
            JS_FreeValue(ctx, p);
            let i: usize = 0;
            while (i < kids.len) : (i += 1) {
                if (jsStrictEq(kids[i], cur)) {
                    JS_FreeValue(ctx, cur);
                    return @as(i32, @intCast(i));
                }
            }
            JS_FreeValue(ctx, cur);
            return -1;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return -1;
}

fn isNodeStillConnectedForJustify(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const ic = getPropCStr(ctx, node, "isConnected");
    defer JS_FreeValue(ctx, ic);
    if (!jsIsUndefined(ic)) {
        return jsToBool(ctx, ic);
    }
    const pn = getPropCStr(ctx, node, "parentNode");
    const ok = jsIsObj(pn);
    JS_FreeValue(ctx, pn);
    return ok;
}

fn getNodeMaxOffsetForJustify(ctx: *JSContext, node: JSValue): i32 {
    if (!jsIsObj(node)) return 0;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3 || nt == 4 || nt == 7 || nt == 8) {
        return getPropInt(ctx, node, "length", 0);
    }
    const cn = getPropCStr(ctx, node, "childNodes");
    const len = getPropInt(ctx, cn, "length", 0);
    JS_FreeValue(ctx, cn);
    return len;
}

fn isTableWrapperOrSectionTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot");
}

fn isTableCellTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th");
}

fn wrapCellChildrenForJustify(ctx: *JSContext, doc: JSValue, cell: JSValue, alignment: []const u8, style_str: []const u8): bool {
    let ckids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &ckids);
    collectNodeChildren(ctx, cell, &ckids);
    if (ckids.items.len == 0) return false;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ins_fn = getPropCStr(ctx, cell, "insertBefore");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ins_fn);
    if (!JS_IsFunction(ctx, ce_fn) || !JS_IsFunction(ctx, ins_fn)) return false;

    let mutated = false;
    let ci: usize = 0;
    while (ci < ckids.items.len) {
        const cch = ckids.items[ci];
        if (!isNodeEditable(ctx, cch) || !isAllowedChildOfDiv(ctx, cch) || std.mem.eql(u8, getNodeAlignmentValue(ctx, cch), alignment)) {
            ci += 1;
            continue;
        }
        let run_end = ci + 1;
        while (run_end < ckids.items.len) {
            const nxt = ckids.items[run_end];
            if (!isNodeEditable(ctx, nxt) || !isAllowedChildOfDiv(ctx, nxt) || std.mem.eql(u8, getNodeAlignmentValue(ctx, nxt), alignment)) {
                break;
            }
            run_end += 1;
        }
        const div_tag = jsNewString(ctx, "div");
        let ce_args: [1]JSValue = [div_tag];
        const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ce_args[0])) };
        JS_FreeValue(ctx, div_tag);
        if (jsIsException(wrapper)) {
            * = JS_GetException(ctx);
            break;
        }
        callSetAttribute(ctx, wrapper, "style", style_str);
        let ins_args: [2]JSValue = [wrapper, cch];
        const ir = unsafe { JS_Call(ctx, ins_fn, cell, 2, @ptrCast(&ins_args[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);

        const app_fn = getPropCStr(ctx, wrapper, "appendChild");
        if (JS_IsFunction(ctx, app_fn)) {
            let ri = ci;
            while (ri < run_end) : (ri += 1) {
                let aa: [1]JSValue = [ckids.items[ri]];
                const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                mutated = true;
            }
        }
        JS_FreeValue(ctx, app_fn);
        JS_FreeValue(ctx, wrapper);
        ci = run_end;
    }
    return mutated;
}

fn performJustify(ctx: *JSContext, doc: JSValue, range: JSValue, alignment: []const u8) {
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    let saved_sc = JS_DupValue(ctx, sc);
    let saved_so = so;
    let saved_ec = JS_DupValue(ctx, ec);
    let saved_eo = eo;
    defer JS_FreeValue(ctx, saved_sc);
    defer JS_FreeValue(ctx, saved_ec);
    let dom_mutated = false;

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

    // If parent is an inline-only block tag (like <p>, <h1>..<h6>) that cannot contain <div>,
    // lift operation to parent's parent targeting parent itself.
    const host = getEditingHost(ctx, parent);
    defer JS_FreeValue(ctx, host);
    let lifted_child = jsNull();
    defer JS_FreeValue(ctx, lifted_child);
    if (jsIsObj(parent) && getPropInt(ctx, parent, "nodeType", 0) == 1 && isNodeEditable(ctx, parent) && (!jsIsObj(host) || !jsStrictEq(parent, host))) {
        const ptag = getNodeTagLower(ctx, parent, alloc);
        const is_iob = isInlineOnlyBlockTag(ptag);
        if (ptag.len > 0) alloc.free(ptag);
        if (is_iob) {
            const gp = getPropCStr(ctx, parent, "parentNode");
            if (jsIsObj(gp) && getPropInt(ctx, gp, "nodeType", 0) == 1 && isNodeEditable(ctx, gp)) {
                lifted_child = JS_DupValue(ctx, parent);
                JS_FreeValue(ctx, parent);
                parent = gp;
            } else {
                JS_FreeValue(ctx, gp);
            }
        }
    }

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, parent, &kids);
    if (kids.items.len == 0) return;

    // Find range [start_idx, end_idx) of children overlapping the selection
    if (jsIsObj(lifted_child)) {
        let found_i: i32 = -1;
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            if (jsStrictEq(kids.items[i], lifted_child)) {
                found_i = @as(i32, @intCast(i));
                break;
            }
        }
        if (found_i < 0) return;
        start_idx = found_i;
        end_idx = found_i + 1;
    } else if (jsStrictEq(sc, ec)) {
        if (jsStrictEq(sc, parent)) {
            start_idx = so;
            end_idx = if (eo > so) eo else so + 1;
        } else {
            const found_i = findDirectChildIndexForJustify(ctx, parent, kids.items, sc);
            if (found_i < 0) return;
            start_idx = found_i;
            end_idx = found_i + 1;
        }
    } else {
        let si_found: i32 = -1;
        if (jsStrictEq(sc, parent)) {
            si_found = so;
        } else {
            si_found = findDirectChildIndexForJustify(ctx, parent, kids.items, sc);
        }
        let ei_found: i32 = -1;
        if (jsStrictEq(ec, parent)) {
            ei_found = eo;
        } else {
            const ei_raw = findDirectChildIndexForJustify(ctx, parent, kids.items, ec);
            if (ei_raw >= 0) ei_found = ei_raw + 1;
        }
        if (si_found >= 0 && ei_found >= 0) {
            start_idx = si_found;
            end_idx = ei_found;
        } else {
            start_idx = 0;
            end_idx = @as(i32, @intCast(kids.items.len));
        }
    }

    let klen = @as(i32, @intCast(kids.items.len));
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

    // If all children of a <table>/<tbody>/<thead>/<tfoot> are selected, lift operation
    // to target the enclosing <table> in its editable parent (so <table> gets wrapped).
    if (start_idx == 0 && end_idx == klen && isNodeEditable(ctx, parent) && (!jsIsObj(host) || !jsStrictEq(parent, host))) {
        const p_tag = getNodeTagLower(ctx, parent, alloc);
        const p_is_tbl = isTableWrapperOrSectionTag(p_tag);
        const p_is_table_el = std.mem.eql(u8, p_tag, "table");
        if (p_tag.len > 0) alloc.free(p_tag);
        if (p_is_tbl) {
            let target_tbl = JS_DupValue(ctx, parent);
            let reached_table = p_is_table_el;
            while (!reached_table && jsIsObj(target_tbl)) {
                const tp = getPropCStr(ctx, target_tbl, "parentNode");
                if (!jsIsObj(tp) || getPropInt(ctx, tp, "nodeType", 0) != 1 || !isNodeEditable(ctx, tp) || (jsIsObj(host) && jsStrictEq(tp, host))) {
                    JS_FreeValue(ctx, tp);
                    break;
                }
                const tp_tag = getNodeTagLower(ctx, tp, alloc);
                const tp_is_table = std.mem.eql(u8, tp_tag, "table");
                const tp_is_sec = isTableWrapperOrSectionTag(tp_tag);
                if (tp_tag.len > 0) alloc.free(tp_tag);
                if (!tp_is_sec) {
                    JS_FreeValue(ctx, tp);
                    break;
                }
                JS_FreeValue(ctx, target_tbl);
                target_tbl = tp;
                if (tp_is_table) reached_table = true;
            }
            if (reached_table && (!jsIsObj(host) || !jsStrictEq(target_tbl, host))) {
                const tbl_gp = getPropCStr(ctx, target_tbl, "parentNode");
                if (jsIsObj(tbl_gp) && getPropInt(ctx, tbl_gp, "nodeType", 0) == 1 && isNodeEditable(ctx, tbl_gp)) {
                    const tbl_idx = delGetIndexInParent(ctx, target_tbl, tbl_gp);
                    if (tbl_idx >= 0) {
                        JS_FreeValue(ctx, parent);
                        parent = tbl_gp;
                        freeJSValueList(ctx, &kids);
                        kids = std.ArrayListUnmanaged(JSValue).empty;
                        collectNodeChildren(ctx, parent, &kids);
                        if (kids.items.len == 0) {
                            JS_FreeValue(ctx, target_tbl);
                            return;
                        }
                        start_idx = tbl_idx;
                        end_idx = tbl_idx + 1;
                        klen = @as(i32, @intCast(kids.items.len));
                    } else {
                        JS_FreeValue(ctx, tbl_gp);
                    }
                } else {
                    JS_FreeValue(ctx, tbl_gp);
                }
            }
            JS_FreeValue(ctx, target_tbl);
        }
    }

    // If all children of parent are selected and parent is an editable non-host ancestor,
    // strip alignment from parent (and unwrap bare <center>/<div>) as well as enclosing table ancestors.
    if (start_idx == 0 && end_idx == klen && isNodeEditable(ctx, parent) && (!jsIsObj(host) || !jsStrictEq(parent, host))) {
        const gp = getPropCStr(ctx, parent, "parentNode");
        if (jsIsObj(gp) && getPropInt(ctx, gp, "nodeType", 0) == 1) {
            const p_idx = delGetIndexInParent(ctx, parent, gp);
            const moved_cnt = klen;
            const unwrapped = stripAlignFromSingleElem(ctx, parent, true);
            if (unwrapped) {
                dom_mutated = true;
                if (jsStrictEq(saved_sc, parent)) {
                    JS_FreeValue(ctx, saved_sc);
                    saved_sc = JS_DupValue(ctx, gp);
                    saved_so = p_idx + saved_so;
                }
                if (jsStrictEq(saved_ec, parent)) {
                    JS_FreeValue(ctx, saved_ec);
                    saved_ec = JS_DupValue(ctx, gp);
                    saved_eo = p_idx + saved_eo;
                }
                JS_FreeValue(ctx, parent);
                parent = gp;
                freeJSValueList(ctx, &kids);
                kids = std.ArrayListUnmanaged(JSValue).empty;
                collectNodeChildren(ctx, parent, &kids);
                if (kids.items.len == 0) return;
                start_idx = p_idx;
                end_idx = p_idx + moved_cnt;
                const nk = @as(i32, @intCast(kids.items.len));
                if (end_idx > nk) end_idx = nk;
            } else {
                // Promote editable <div dir="rtl"> so alignment wrapper encloses the dir container
                // rather than wrapping its children inside it.
                let promoted_rtl = false;
                const ptag_rtl = getNodeTagLower(ctx, parent, alloc);
                let is_rtl_div = false;
                if (std.mem.eql(u8, ptag_rtl, "div")) {
                    if (dv := callGetAttributeLower(ctx, parent, "dir", alloc)) {
                        is_rtl_div = std.mem.eql(u8, std.mem.trim(u8, dv, " \t\r\n"), "rtl");
                        alloc.free(dv);
                    }
                }
                if (ptag_rtl.len > 0) alloc.free(ptag_rtl);
                const should_promote = is_rtl_div || !isBlockNodeForEditing(ctx, parent);
                if (should_promote && isNodeEditable(ctx, gp) && isAllowedChildOfDiv(ctx, parent) && p_idx >= 0) {
                    dom_mutated = true;
                    JS_FreeValue(ctx, parent);
                    parent = gp;
                    freeJSValueList(ctx, &kids);
                    kids = std.ArrayListUnmanaged(JSValue).empty;
                    collectNodeChildren(ctx, parent, &kids);
                    if (kids.items.len == 0) return;
                    start_idx = p_idx;
                    end_idx = p_idx + 1;
                    const nk_rtl = @as(i32, @intCast(kids.items.len));
                    if (end_idx > nk_rtl) end_idx = nk_rtl;
                    promoted_rtl = true;
                }
                if (!promoted_rtl) {
                    // Also strip align from enclosing sole-child editable ancestors (e.g. <table align=left> around <tbody>)
                    let cur_anc = gp;
                    while (jsIsObj(cur_anc) && getPropInt(ctx, cur_anc, "nodeType", 0) == 1 && isNodeEditable(ctx, cur_anc) && (!jsIsObj(host) || !jsStrictEq(cur_anc, host))) {
                        const atag = getNodeTagLower(ctx, cur_anc, alloc);
                        const is_tbl = std.mem.eql(u8, atag, "table") || std.mem.eql(u8, atag, "tbody") || std.mem.eql(u8, atag, "thead") || std.mem.eql(u8, atag, "tfoot");
                        if (atag.len > 0) alloc.free(atag);
                        if (!is_tbl) break;
                        * = stripAlignFromSingleElem(ctx, cur_anc, false);
                        const next_anc = getPropCStr(ctx, cur_anc, "parentNode");
                        JS_FreeValue(ctx, cur_anc);
                        cur_anc = next_anc;
                    }
                    JS_FreeValue(ctx, cur_anc);
                }
            }
        } else {
            JS_FreeValue(ctx, gp);
        }
    }

    const orig_klen = @as(i32, @intCast(kids.items.len));
    const tail_after_end = orig_klen - end_idx;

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

    // Adjust end_idx to preserve the exact number of trailing unselected siblings
    const nklen = @as(i32, @intCast(kids.items.len));
    if (nklen >= tail_after_end) {
        end_idx = nklen - tail_after_end;
    }
    if (start_idx >= nklen) return;
    if (end_idx > nklen) end_idx = nklen;
    if (end_idx < start_idx) end_idx = start_idx;

    // Extend across adjacent editable whitespace-only text nodes so surrounding
    // align-only <div>/<center> wrappers can merge cleanly per W3C editing block-extend.
    while (start_idx > 0) {
        const prev_ws = kids.items[@as(usize, @intCast(start_idx - 1))];
        if (!isNodeEditable(ctx, prev_ws) || !isInvisibleWhitespaceTextNode(ctx, prev_ws)) break;
        start_idx -= 1;
    }
    while (end_idx < nklen) {
        const next_ws = kids.items[@as(usize, @intCast(end_idx))];
        if (!isNodeEditable(ctx, next_ws) || !isInvisibleWhitespaceTextNode(ctx, next_ws)) break;
        end_idx += 1;
    }

    // Pass 2: wrap contiguous editable allowed children whose alignment != target
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ins_fn);
    if (!JS_IsFunction(ctx, ce_fn) || !JS_IsFunction(ctx, ins_fn)) return;

    let style_buf: [64]u8 = undefined;
    const style_str = std.fmt.bufPrint(&style_buf, "text-align: {s}", .{alignment}) catch "text-align: left";

    const parent_editable = isNodeEditable(ctx, parent);
    let idx: i32 = start_idx;
    while (idx < end_idx) {
        const ch = kids.items[@as(usize, @intCast(idx))];
        if (isNodeEditable(ctx, ch) && getPropInt(ctx, ch, "nodeType", 0) == 1) {
            const ctag = getNodeTagLower(ctx, ch, alloc);
            const is_cell = isTableCellTag(ctag);
            if (ctag.len > 0) alloc.free(ctag);
            if (is_cell) {
                if (wrapCellChildrenForJustify(ctx, doc, ch, alignment, style_str)) {
                    dom_mutated = true;
                }
                idx += 1;
                continue;
            }
        }
        if (!isNodeEditable(ctx, ch) || !isAllowedChildOfDiv(ctx, ch) || std.mem.eql(u8, getNodeAlignmentValue(ctx, ch), alignment)) {
            idx += 1;
            continue;
        }
        let run_end = idx + 1;
        while (run_end < end_idx) {
            const nxt = kids.items[@as(usize, @intCast(run_end))];
            const nxt_ok = isNodeEditable(ctx, nxt) || (parent_editable && !isBlockNodeForEditing(ctx, nxt));
            if (!nxt_ok || !isAllowedChildOfDiv(ctx, nxt) || std.mem.eql(u8, getNodeAlignmentValue(ctx, nxt), alignment)) {
                break;
            }
            run_end += 1;
        }

        // Reuse previous sibling if it's already a matching align-only div
        let reused_div = jsNull();
        let reused_next = false;
        const prev_sib = getPropCStr(ctx, ch, "previousSibling");
        if (jsIsObj(prev_sib) && isDivWithOnlyAlign(ctx, prev_sib, alignment)) {
            reused_div = prev_sib;
        } else {
            JS_FreeValue(ctx, prev_sib);
            const last_run_n = kids.items[@as(usize, @intCast(run_end - 1))];
            const after_sib = getPropCStr(ctx, last_run_n, "nextSibling");
            if (jsIsObj(after_sib) && isNodeEditable(ctx, after_sib) && isDivWithOnlyAlign(ctx, after_sib, alignment)) {
                reused_div = after_sib;
                reused_next = true;
            } else {
                JS_FreeValue(ctx, after_sib);
            }
        }

        let wrapper = reused_div;
        const is_new = !jsIsObj(wrapper);
        let base_len: i32 = 0;
        if (!is_new && !reused_next) {
            const wcn = getPropCStr(ctx, wrapper, "childNodes");
            base_len = getPropInt(ctx, wcn, "length", 0);
            JS_FreeValue(ctx, wcn);
        }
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
            if (reused_next) {
                const wins_fn = getPropCStr(ctx, wrapper, "insertBefore");
                const orig_fc = getPropCStr(ctx, wrapper, "firstChild");
                if (JS_IsFunction(ctx, wins_fn)) {
                    let ri = idx;
                    while (ri < run_end) : (ri += 1) {
                        const move_n = kids.items[@as(usize, @intCast(ri))];
                        let ia: [2]JSValue = [move_n, orig_fc];
                        const ir = unsafe { JS_Call(ctx, wins_fn, wrapper, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        dom_mutated = true;
                    }
                    const last_moved = kids.items[@as(usize, @intCast(run_end - 1))];
                    if (jsIsObj(orig_fc) &&
                        !isBlockNodeForEditing(ctx, last_moved) &&
                        !isBrElementForJustify(ctx, last_moved) &&
                        !isBlockNodeForEditing(ctx, orig_fc) &&
                        !isBrElementForJustify(ctx, orig_fc))
                    {
                        const br_tag = jsNewString(ctx, "br");
                        let bce: [1]JSValue = [br_tag];
                        const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bce[0])) };
                        JS_FreeValue(ctx, br_tag);
                        if (jsIsException(br_el)) {
                            * = JS_GetException(ctx);
                        } else {
                            let bia: [2]JSValue = [br_el, orig_fc];
                            const bir = unsafe { JS_Call(ctx, wins_fn, wrapper, 2, @ptrCast(&bia[0])) };
                            if (jsIsException(bir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, bir);
                            JS_FreeValue(ctx, br_el);
                        }
                    }
                }
                JS_FreeValue(ctx, orig_fc);
                JS_FreeValue(ctx, wins_fn);
            } else {
                if (!is_new) {
                    const wlc = getPropCStr(ctx, wrapper, "lastChild");
                    if (jsIsObj(wlc) &&
                        !isBlockNodeForEditing(ctx, wlc) &&
                        !isBrElementForJustify(ctx, wlc) &&
                        !isBlockNodeForEditing(ctx, ch) &&
                        !isBrElementForJustify(ctx, ch))
                    {
                        const br_tag = jsNewString(ctx, "br");
                        let bce: [1]JSValue = [br_tag];
                        const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bce[0])) };
                        JS_FreeValue(ctx, br_tag);
                        if (jsIsException(br_el)) {
                            * = JS_GetException(ctx);
                        } else {
                            let baa: [1]JSValue = [br_el];
                            const bar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&baa[0])) };
                            if (jsIsException(bar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, bar);
                            JS_FreeValue(ctx, br_el);
                            base_len += 1;
                        }
                    }
                    JS_FreeValue(ctx, wlc);
                }
                let ri = idx;
                while (ri < run_end) : (ri += 1) {
                    const move_n = kids.items[@as(usize, @intCast(ri))];
                    let aa: [1]JSValue = [move_n];
                    const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                    dom_mutated = true;
                }
                // Merge adjacent following align-only div with identical alignment into wrapper
                const next_sib = getPropCStr(ctx, wrapper, "nextSibling");
                if (jsIsObj(next_sib) && isNodeEditable(ctx, next_sib) && isDivWithOnlyAlign(ctx, next_sib, alignment)) {
                    const wlc2 = getPropCStr(ctx, wrapper, "lastChild");
                    const nfc0 = getPropCStr(ctx, next_sib, "firstChild");
                    if (jsIsObj(wlc2) && jsIsObj(nfc0) &&
                        !isBlockNodeForEditing(ctx, wlc2) &&
                        !isBrElementForJustify(ctx, wlc2) &&
                        !isBlockNodeForEditing(ctx, nfc0) &&
                        !isBrElementForJustify(ctx, nfc0))
                    {
                        const br_tag = jsNewString(ctx, "br");
                        let bce: [1]JSValue = [br_tag];
                        const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bce[0])) };
                        JS_FreeValue(ctx, br_tag);
                        if (jsIsException(br_el)) {
                            * = JS_GetException(ctx);
                        } else {
                            let baa: [1]JSValue = [br_el];
                            const bar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&baa[0])) };
                            if (jsIsException(bar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, bar);
                            JS_FreeValue(ctx, br_el);
                        }
                    }
                    JS_FreeValue(ctx, wlc2);
                    JS_FreeValue(ctx, nfc0);
                    const rem_p = getPropCStr(ctx, parent, "removeChild");
                    while (true) {
                        const nfc = getPropCStr(ctx, next_sib, "firstChild");
                        if (!jsIsObj(nfc)) {
                            JS_FreeValue(ctx, nfc);
                            break;
                        }
                        let maa: [1]JSValue = [nfc];
                        const mar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&maa[0])) };
                        if (jsIsException(mar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, mar);
                        JS_FreeValue(ctx, nfc);
                    }
                    if (JS_IsFunction(ctx, rem_p)) {
                        let rna: [1]JSValue = [next_sib];
                        const rnr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&rna[0])) };
                        if (jsIsException(rnr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rnr);
                    }
                    JS_FreeValue(ctx, rem_p);
                    dom_mutated = true;
                }
                JS_FreeValue(ctx, next_sib);
            }
        }
        if (jsStrictEq(saved_sc, parent)) {
            if (saved_so >= idx && saved_so <= run_end) {
                JS_FreeValue(ctx, saved_sc);
                saved_sc = JS_DupValue(ctx, wrapper);
                saved_so = base_len + (saved_so - idx);
            } else if (saved_so > run_end) {
                const delta = (run_end - idx) - (if (is_new) @as(i32, 1) else @as(i32, 0));
                saved_so -= delta;
            }
        }
        if (jsStrictEq(saved_ec, parent)) {
            if (saved_eo >= idx && saved_eo <= run_end) {
                JS_FreeValue(ctx, saved_ec);
                saved_ec = JS_DupValue(ctx, wrapper);
                saved_eo = base_len + (saved_eo - idx);
            } else if (saved_eo > run_end) {
                const delta = (run_end - idx) - (if (is_new) @as(i32, 1) else @as(i32, 0));
                saved_eo -= delta;
            }
        }
        JS_FreeValue(ctx, app_fn);
        JS_FreeValue(ctx, wrapper);

        idx = run_end;
    }

    if (dom_mutated && isNodeStillConnectedForJustify(ctx, saved_sc) && isNodeStillConnectedForJustify(ctx, saved_ec)) {
        let s_off = saved_so;
        if (s_off < 0) s_off = 0;
        const sc_max = getNodeMaxOffsetForJustify(ctx, saved_sc);
        if (s_off > sc_max) s_off = sc_max;
        let e_off = saved_eo;
        if (e_off < 0) e_off = 0;
        const ec_max = getNodeMaxOffsetForJustify(ctx, saved_ec);
        if (e_off > ec_max) e_off = ec_max;
        setRangeEndpoints(ctx, range, saved_sc, s_off, saved_ec, e_off);
    }
}

fn performUnlink(ctx: *JSContext, doc: JSValue, range: JSValue, style_with_css: bool) {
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

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);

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
        let has_semantic_attr = false;
        let has_style_attr = false;
        if (jsIsObj(attrs)) {
            let k: i32 = 0;
            while (k < attrs_len) : (k += 1) {
                const at = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(k)));
                const aname = getPropCStr(ctx, at, "name");
                JS_FreeValue(ctx, at);
                if (s := valueToLowerSlice(ctx, aname, alloc)) {
                    if (std.mem.eql(u8, s, "href") || std.mem.eql(u8, s, "class")) {
                        // non-semantic for unlink
                    } else if (std.mem.eql(u8, s, "style")) {
                        has_style_attr = true;
                    } else {
                        has_semantic_attr = true;
                    }
                    alloc.free(s);
                }
                JS_FreeValue(ctx, aname);
            }
        }
        JS_FreeValue(ctx, attrs);

        if (has_semantic_attr) {
            const rem_attr = getPropCStr(ctx, a, "removeAttribute");
            if (JS_IsFunction(ctx, rem_attr)) {
                const href_s = jsNewString(ctx, "href");
                let ra_args: [1]JSValue = [href_s];
                const r = unsafe { JS_Call(ctx, rem_attr, a, 1, @ptrCast(&ra_args[0])) };
                if (jsIsException(r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, href_s);
            }
            JS_FreeValue(ctx, rem_attr);
        } else if (has_style_attr && JS_IsFunction(ctx, ce_fn)) {
            let repl_tag: []const u8 = "span";
            let copy_style = true;
            if (!style_with_css) {
                const st_obj = getPropCStr(ctx, a, "style");
                if (jsIsObj(st_obj)) {
                    const slen = getPropInt(ctx, st_obj, "length", 0);
                    if (slen == 1) {
                        const fw = getPropCStr(ctx, st_obj, "fontWeight");
                        if (fws := valueToLowerSlice(ctx, fw, alloc)) {
                            const fwt = std.mem.trim(u8, fws, " \t\r\n");
                            if (std.mem.eql(u8, fwt, "bold") || std.mem.eql(u8, fwt, "700") || std.mem.eql(u8, fwt, "800") || std.mem.eql(u8, fwt, "900")) {
                                repl_tag = "b";
                                copy_style = false;
                            }
                            alloc.free(fws);
                        }
                        JS_FreeValue(ctx, fw);
                        if (copy_style) {
                            const fi = getPropCStr(ctx, st_obj, "fontStyle");
                            if (fis := valueToLowerSlice(ctx, fi, alloc)) {
                                const fit = std.mem.trim(u8, fis, " \t\r\n");
                                if (std.mem.eql(u8, fit, "italic") || std.mem.eql(u8, fit, "oblique")) {
                                    repl_tag = "i";
                                    copy_style = false;
                                }
                                alloc.free(fis);
                            }
                            JS_FreeValue(ctx, fi);
                        }
                    }
                }
                JS_FreeValue(ctx, st_obj);
            }
            const tj = jsNewString(ctx, repl_tag);
            let ca: [1]JSValue = [tj];
            const repl = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, tj);
            if (!jsIsException(repl)) {
                if (copy_style) {
                    if (sv := callGetAttributeExact(ctx, a, "style", alloc)) {
                        callSetAttribute(ctx, repl, "style", sv);
                        alloc.free(sv);
                    }
                }
                const ins_fn = getPropCStr(ctx, parent, "insertBefore");
                const app_fn = getPropCStr(ctx, repl, "appendChild");
                const rem_fn = getPropCStr(ctx, parent, "removeChild");
                if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn) && JS_IsFunction(ctx, rem_fn)) {
                    let ia: [2]JSValue = [repl, a];
                    const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                    while (true) {
                        const fc = getPropCStr(ctx, a, "firstChild");
                        if (!jsIsObj(fc)) {
                            JS_FreeValue(ctx, fc);
                            break;
                        }
                        let aa: [1]JSValue = [fc];
                        const ar = unsafe { JS_Call(ctx, app_fn, repl, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, fc);
                    }
                    let ra: [1]JSValue = [a];
                    const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                }
                JS_FreeValue(ctx, ins_fn);
                JS_FreeValue(ctx, app_fn);
                JS_FreeValue(ctx, rem_fn);
                JS_FreeValue(ctx, repl);
            } else {
                * = JS_GetException(ctx);
            }
        } else {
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
            std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "listing") ||
            std.mem.eql(u8, tag, "plaintext") || std.mem.eql(u8, tag, "xmp"))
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

fn mapCssFontSizeToPx(raw: []const u8): f64 {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (std.mem.eql(u8, trimmed, "xx-small")) return 9.0;
    if (std.mem.eql(u8, trimmed, "x-small")) return 10.0;
    if (std.mem.eql(u8, trimmed, "small")) return 13.0;
    if (std.mem.eql(u8, trimmed, "medium")) return 16.0;
    if (std.mem.eql(u8, trimmed, "large")) return 18.0;
    if (std.mem.eql(u8, trimmed, "x-large")) return 24.0;
    if (std.mem.eql(u8, trimmed, "xx-large")) return 32.0;
    if (std.mem.eql(u8, trimmed, "xxx-large")) return 48.0;
    if (std.mem.endsWith(u8, trimmed, "px")) {
        const num_s = trimmed[0 .. trimmed.len - 2];
        return std.fmt.parseFloat(f64, num_s) catch 0.0;
    }
    return 0.0;
}

fn legacyFontSizeCodeToPx(code: u8): f64 {
    if (code == 1) return 10.0;
    if (code == 2) return 13.0;
    if (code == 3) return 16.0;
    if (code == 4) return 18.0;
    if (code == 5) return 24.0;
    if (code == 6) return 32.0;
    if (code == 7) return 48.0;
    return 16.0;
}

fn pxToLegacyFontSizeCode(px: f64): u8 {
    if (px <= 10.5) return 1;
    if (px <= 13.5) return 2;
    if (px <= 16.5) return 3;
    if (px <= 18.5) return 4;
    if (px <= 24.5) return 5;
    if (px <= 32.5) return 6;
    return 7;
}

fn mapCssFontSizeToLegacyCode(raw: []const u8, parent_px: f64): u8 {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    const abs_px = mapCssFontSizeToPx(trimmed);
    if (abs_px > 0.0) return pxToLegacyFontSizeCode(abs_px);
    if (std.mem.endsWith(u8, trimmed, "em")) {
        const num_s = trimmed[0 .. trimmed.len - 2];
        const em_v = std.fmt.parseFloat(f64, num_s) catch return 0;
        if (em_v <= 0.0) return 0;
        const base = if (parent_px > 0.0) parent_px else 16.0;
        return pxToLegacyFontSizeCode(em_v * base);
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

fn legacyFontSizeCodeToCssKeyword(code: u8): []const u8 {
    if (code == 1) return "x-small";
    if (code == 2) return "small";
    if (code == 3) return "medium";
    if (code == 4) return "large";
    if (code == 5) return "x-large";
    if (code == 6) return "xx-large";
    return "";
}

fn isValidFloatingPointNumber(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') {
        i += 1;
        if (i >= s.len) return false;
    }
    const d1_start = i;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {}
    if (i == d1_start) return false;
    if (i < s.len && s[i] == '.') {
        i += 1;
        const d2_start = i;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {}
        if (i == d2_start) return false;
    }
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        i += 1;
        if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
        const d3_start = i;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {}
        if (i == d3_start) return false;
    }
    return i == s.len;
}

fn parseFontSizeExecValue(raw: []const u8): u8 {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n\x0c");
    if (!isValidFloatingPointNumber(trimmed)) return 0;
    let i: usize = 0;
    let mode: u8 = 0; // 0=abs, 1=plus, 2=minus
    if (trimmed[i] == '+') {
        mode = 1;
        i += 1;
    } else if (trimmed[i] == '-') {
        mode = 2;
        i += 1;
    }
    let num: i32 = 0;
    while (i < trimmed.len && trimmed[i] >= '0' && trimmed[i] <= '9') : (i += 1) {
        if (num < 100) {
            num = num * 10 + @as(i32, trimmed[i] - '0');
        }
    }
    let val: i32 = if (mode == 1) (3 + num) else if (mode == 2) (3 - num) else num;
    if (val < 1) val = 1;
    if (val > 7) val = 7;
    return @as(u8, @intCast(val));
}

fn getNodeEffectiveFontSizePx(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): f64 {
    if (!jsIsObj(node)) return 16.0;
    let mult: f64 = 1.0;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, node) else getPropCStr(ctx, node, "parentNode");
    let steps: usize = 0;
    while (jsIsObj(cur) && steps < 64) : (steps += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const style_obj = getPropCStr(ctx, cur, "style");
        if (jsIsObj(style_obj)) {
            const fs = getPropCStr(ctx, style_obj, "fontSize");
            if (jsToBool(ctx, fs)) {
                if (s := valueToLowerSlice(ctx, fs, alloc)) {
                    const trimmed = std.mem.trim(u8, s, " \t\r\n");
                    const abs_px = mapCssFontSizeToPx(trimmed);
                    if (abs_px > 0.0) {
                        alloc.free(s);
                        JS_FreeValue(ctx, fs);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return abs_px * mult;
                    }
                    if (std.mem.endsWith(u8, trimmed, "em")) {
                        const num_s = trimmed[0 .. trimmed.len - 2];
                        const em_v = std.fmt.parseFloat(f64, num_s) catch 0.0;
                        if (em_v > 0.0) {
                            mult *= em_v;
                            alloc.free(s);
                            JS_FreeValue(ctx, fs);
                            JS_FreeValue(ctx, style_obj);
                            const next_em = getPropCStr(ctx, cur, "parentNode");
                            JS_FreeValue(ctx, cur);
                            cur = next_em;
                            continue;
                        }
                    }
                    alloc.free(s);
                }
            }
            JS_FreeValue(ctx, fs);
        }
        JS_FreeValue(ctx, style_obj);

        const tag = getNodeTagLower(ctx, cur, alloc);
        if (std.mem.eql(u8, tag, "font")) {
            if (sz := callGetAttributeLower(ctx, cur, "size", alloc)) {
                const code = parseFontSizeExecValue(sz);
                alloc.free(sz);
                if (code > 0) {
                    alloc.free(tag);
                    JS_FreeValue(ctx, cur);
                    return legacyFontSizeCodeToPx(code) * mult;
                }
            }
        } else if (std.mem.eql(u8, tag, "big")) {
            alloc.free(tag);
            JS_FreeValue(ctx, cur);
            return 18.0 * mult;
        } else if (std.mem.eql(u8, tag, "small")) {
            alloc.free(tag);
            JS_FreeValue(ctx, cur);
            return 13.0 * mult;
        }
        if (tag.len > 0) alloc.free(tag);

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return 16.0 * mult;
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
                    let parent_px: f64 = 16.0;
                    if (std.mem.endsWith(u8, std.mem.trim(u8, s, " \t\r\n"), "em")) {
                        const pnode = getPropCStr(ctx, cur, "parentNode");
                        parent_px = getNodeEffectiveFontSizePx(ctx, pnode, alloc);
                        JS_FreeValue(ctx, pnode);
                    }
                    const code = mapCssFontSizeToLegacyCode(s, parent_px);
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
                const code = parseFontSizeExecValue(trimmed);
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

fn getNodeFontSizeIndetermKey(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): []const u8 {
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
                    const trimmed = std.mem.trim(u8, s, " \t\r\n");
                    const is_xx_small = std.mem.eql(u8, trimmed, "xx-small");
                    let parent_px: f64 = 16.0;
                    if (std.mem.endsWith(u8, trimmed, "em")) {
                        const pnode = getPropCStr(ctx, cur, "parentNode");
                        parent_px = getNodeEffectiveFontSizePx(ctx, pnode, alloc);
                        JS_FreeValue(ctx, pnode);
                    }
                    const code = mapCssFontSizeToLegacyCode(trimmed, parent_px);
                    alloc.free(s);
                    if (is_xx_small) {
                        JS_FreeValue(ctx, fs);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return "xx-small";
                    }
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
                const code = parseFontSizeExecValue(trimmed);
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

struct CssRgba {
    r: u8,
    g: u8,
    b: u8,
    a: f64,
}

fn hexDigitVal(ch: u8): i32 {
    if (ch >= '0' && ch <= '9') return @as(i32, ch - '0');
    if (ch >= 'a' && ch <= 'f') return @as(i32, ch - 'a' + 10);
    if (ch >= 'A' && ch <= 'F') return @as(i32, ch - 'A' + 10);
    return -1;
}

fn parseHexByte2(s: []const u8): u8? {
    if (s.len < 2) return null;
    const h = hexDigitVal(s[0]);
    const l = hexDigitVal(s[1]);
    if (h < 0 || l < 0) return null;
    return @as(u8, @intCast(h * 16 + l));
}

fn clampColorU8(v: f64): u8 {
    if (v <= 0.0) return 0;
    if (v >= 255.0) return 255;
    return @as(u8, @intFromFloat(v + 0.5));
}

fn parseCssColorNamed(lower: []const u8): CssRgba? {
    if (std.mem.eql(u8, lower, "transparent")) return CssRgba{ r: 0, g: 0, b: 0, a: 0.0 };
    if (std.mem.eql(u8, lower, "black")) return CssRgba{ r: 0, g: 0, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "white")) return CssRgba{ r: 255, g: 255, b: 255, a: 1.0 };
    if (std.mem.eql(u8, lower, "red")) return CssRgba{ r: 255, g: 0, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "lime")) return CssRgba{ r: 0, g: 255, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "green")) return CssRgba{ r: 0, g: 128, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "blue")) return CssRgba{ r: 0, g: 0, b: 255, a: 1.0 };
    if (std.mem.eql(u8, lower, "aqua") || std.mem.eql(u8, lower, "cyan")) return CssRgba{ r: 0, g: 255, b: 255, a: 1.0 };
    if (std.mem.eql(u8, lower, "fuchsia") || std.mem.eql(u8, lower, "magenta")) return CssRgba{ r: 255, g: 0, b: 255, a: 1.0 };
    if (std.mem.eql(u8, lower, "yellow")) return CssRgba{ r: 255, g: 255, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "brown")) return CssRgba{ r: 165, g: 42, b: 42, a: 1.0 };
    if (std.mem.eql(u8, lower, "purple")) return CssRgba{ r: 128, g: 0, b: 128, a: 1.0 };
    if (std.mem.eql(u8, lower, "maroon")) return CssRgba{ r: 128, g: 0, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "navy")) return CssRgba{ r: 0, g: 0, b: 128, a: 1.0 };
    if (std.mem.eql(u8, lower, "olive")) return CssRgba{ r: 128, g: 128, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "teal")) return CssRgba{ r: 0, g: 128, b: 128, a: 1.0 };
    if (std.mem.eql(u8, lower, "silver")) return CssRgba{ r: 192, g: 192, b: 192, a: 1.0 };
    if (std.mem.eql(u8, lower, "gray") || std.mem.eql(u8, lower, "grey")) return CssRgba{ r: 128, g: 128, b: 128, a: 1.0 };
    if (std.mem.eql(u8, lower, "orange")) return CssRgba{ r: 255, g: 165, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "tan")) return CssRgba{ r: 210, g: 180, b: 140, a: 1.0 };
    if (std.mem.eql(u8, lower, "pink")) return CssRgba{ r: 255, g: 192, b: 203, a: 1.0 };
    if (std.mem.eql(u8, lower, "gold")) return CssRgba{ r: 255, g: 215, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "indigo")) return CssRgba{ r: 75, g: 0, b: 130, a: 1.0 };
    if (std.mem.eql(u8, lower, "violet")) return CssRgba{ r: 238, g: 130, b: 238, a: 1.0 };
    if (std.mem.eql(u8, lower, "crimson")) return CssRgba{ r: 220, g: 20, b: 60, a: 1.0 };
    if (std.mem.eql(u8, lower, "coral")) return CssRgba{ r: 255, g: 127, b: 80, a: 1.0 };
    if (std.mem.eql(u8, lower, "salmon")) return CssRgba{ r: 250, g: 128, b: 114, a: 1.0 };
    if (std.mem.eql(u8, lower, "lightgray") || std.mem.eql(u8, lower, "lightgrey")) return CssRgba{ r: 211, g: 211, b: 211, a: 1.0 };
    if (std.mem.eql(u8, lower, "darkgray") || std.mem.eql(u8, lower, "darkgrey")) return CssRgba{ r: 169, g: 169, b: 169, a: 1.0 };
    if (std.mem.eql(u8, lower, "cornsilk")) return CssRgba{ r: 255, g: 248, b: 220, a: 1.0 };
    if (std.mem.eql(u8, lower, "beige")) return CssRgba{ r: 245, g: 245, b: 220, a: 1.0 };
    if (std.mem.eql(u8, lower, "ivory")) return CssRgba{ r: 255, g: 255, b: 240, a: 1.0 };
    if (std.mem.eql(u8, lower, "khaki")) return CssRgba{ r: 240, g: 230, b: 140, a: 1.0 };
    if (std.mem.eql(u8, lower, "lavender")) return CssRgba{ r: 230, g: 230, b: 250, a: 1.0 };
    if (std.mem.eql(u8, lower, "plum")) return CssRgba{ r: 221, g: 160, b: 221, a: 1.0 };
    if (std.mem.eql(u8, lower, "tomato")) return CssRgba{ r: 255, g: 99, b: 71, a: 1.0 };
    if (std.mem.eql(u8, lower, "turquoise")) return CssRgba{ r: 64, g: 224, b: 208, a: 1.0 };
    if (std.mem.eql(u8, lower, "wheat")) return CssRgba{ r: 245, g: 222, b: 179, a: 1.0 };
    if (std.mem.eql(u8, lower, "chocolate")) return CssRgba{ r: 210, g: 105, b: 30, a: 1.0 };
    if (std.mem.eql(u8, lower, "firebrick")) return CssRgba{ r: 178, g: 34, b: 34, a: 1.0 };
    if (std.mem.eql(u8, lower, "darkblue")) return CssRgba{ r: 0, g: 0, b: 139, a: 1.0 };
    if (std.mem.eql(u8, lower, "darkgreen")) return CssRgba{ r: 0, g: 100, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "darkred")) return CssRgba{ r: 139, g: 0, b: 0, a: 1.0 };
    if (std.mem.eql(u8, lower, "lightblue")) return CssRgba{ r: 173, g: 216, b: 230, a: 1.0 };
    if (std.mem.eql(u8, lower, "lightgreen")) return CssRgba{ r: 144, g: 238, b: 144, a: 1.0 };
    if (std.mem.eql(u8, lower, "skyblue")) return CssRgba{ r: 135, g: 206, b: 235, a: 1.0 };
    if (std.mem.eql(u8, lower, "steelblue")) return CssRgba{ r: 70, g: 130, b: 180, a: 1.0 };
    return null;
}

fn parseCssColorRgba(raw: []const u8): CssRgba? {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (trimmed.len == 0) return null;
    const alloc = std.heap.c_allocator;
    let lower = alloc.alloc(u8, trimmed.len) catch return null;
    defer alloc.free(lower);
    let li: usize = 0;
    while (li < trimmed.len) : (li += 1) {
        lower[li] = std.ascii.toLower(trimmed[li]);
    }
    if (named := parseCssColorNamed(lower)) return named;
    if (lower[0] == '#') {
        const hex = lower[1..lower.len];
        if (hex.len == 3) {
            const d0 = hexDigitVal(hex[0]);
            const d1 = hexDigitVal(hex[1]);
            const d2 = hexDigitVal(hex[2]);
            if (d0 >= 0 && d1 >= 0 && d2 >= 0) {
                return CssRgba{
                    r: @as(u8, @intCast(d0 * 17)),
                    g: @as(u8, @intCast(d1 * 17)),
                    b: @as(u8, @intCast(d2 * 17)),
                    a: 1.0,
                };
            }
        } else if (hex.len == 6) {
            if (r := parseHexByte2(hex[0..2])) {
                if (g := parseHexByte2(hex[2..4])) {
                    if (b := parseHexByte2(hex[4..6])) {
                        return CssRgba{ r: r, g: g, b: b, a: 1.0 };
                    }
                }
            }
        }
        return null;
    }
    if (lower.len == 3) {
        const d0 = hexDigitVal(lower[0]);
        const d1 = hexDigitVal(lower[1]);
        const d2 = hexDigitVal(lower[2]);
        if (d0 >= 0 && d1 >= 0 && d2 >= 0) {
            return CssRgba{
                r: @as(u8, @intCast(d0 * 17)),
                g: @as(u8, @intCast(d1 * 17)),
                b: @as(u8, @intCast(d2 * 17)),
                a: 1.0,
            };
        }
    }
    if (lower.len == 6) {
        let all_hex = true;
        let hi: usize = 0;
        while (hi < 6) : (hi += 1) {
            if (hexDigitVal(lower[hi]) < 0) {
                all_hex = false;
                break;
            }
        }
        if (all_hex) {
            if (r := parseHexByte2(lower[0..2])) {
                if (g := parseHexByte2(lower[2..4])) {
                    if (b := parseHexByte2(lower[4..6])) {
                        return CssRgba{ r: r, g: g, b: b, a: 1.0 };
                    }
                }
            }
        }
    }
    const is_rgba = std.mem.startsWith(u8, lower, "rgba(");
    const is_rgb = std.mem.startsWith(u8, lower, "rgb(");
    if ((is_rgb || is_rgba) && lower[lower.len - 1] == ')') {
        const start_i: usize = if (is_rgba) 5 else 4;
        const inner = lower[start_i .. lower.len - 1];
        let vals: [4]f64 = [0.0, 0.0, 0.0, 1.0];
        let count: usize = 0;
        let pos: usize = 0;
        while (pos < inner.len && count < 4) {
            while (pos < inner.len && (inner[pos] == ' ' || inner[pos] == '\t' || inner[pos] == ',' || inner[pos] == '/')) : (pos += 1) {}
            if (pos >= inner.len) break;
            const tok_start = pos;
            while (pos < inner.len && inner[pos] != ' ' && inner[pos] != '\t' && inner[pos] != ',' && inner[pos] != '/') : (pos += 1) {}
            const tok = inner[tok_start..pos];
            if (tok.len > 0) {
                const is_pct = tok[tok.len - 1] == '%';
                const num_s = if (is_pct) tok[0 .. tok.len - 1] else tok;
                const v = std.fmt.parseFloat(f64, num_s) catch return null;
                vals[count] = if (is_pct && count < 3) (v * 255.0 / 100.0) else if (is_pct) (v / 100.0) else v;
                count += 1;
            }
        }
        if (count >= 3) {
            const alpha = if (count >= 4) vals[3] else 1.0;
            const clamped_a = if (alpha < 0.0) 0.0 else if (alpha > 1.0) 1.0 else alpha;
            return CssRgba{
                r: clampColorU8(vals[0]),
                g: clampColorU8(vals[1]),
                b: clampColorU8(vals[2]),
                a: clamped_a,
            };
        }
    }
    const is_hsla = std.mem.startsWith(u8, lower, "hsla(");
    const is_hsl = std.mem.startsWith(u8, lower, "hsl(");
    if ((is_hsl || is_hsla) && lower[lower.len - 1] == ')') {
        const start_i: usize = if (is_hsla) 5 else 4;
        const inner = lower[start_i .. lower.len - 1];
        let vals: [4]f64 = [0.0, 0.0, 0.0, 1.0];
        let count: usize = 0;
        let pos: usize = 0;
        while (pos < inner.len && count < 4) {
            while (pos < inner.len && (inner[pos] == ' ' || inner[pos] == '\t' || inner[pos] == ',' || inner[pos] == '/')) : (pos += 1) {}
            if (pos >= inner.len) break;
            const tok_start = pos;
            while (pos < inner.len && inner[pos] != ' ' && inner[pos] != '\t' && inner[pos] != ',' && inner[pos] != '/') : (pos += 1) {}
            const tok = inner[tok_start..pos];
            if (tok.len > 0) {
                const is_pct = tok[tok.len - 1] == '%';
                const num_s = if (is_pct) tok[0 .. tok.len - 1] else tok;
                const v = std.fmt.parseFloat(f64, num_s) catch return null;
                vals[count] = if (is_pct) (v / 100.0) else v;
                count += 1;
            }
        }
        if (count >= 3) {
            let h = @mod(vals[0], 360.0);
            if (h < 0.0) h += 360.0;
            const s = if (vals[1] < 0.0) 0.0 else if (vals[1] > 1.0) 1.0 else vals[1];
            const l = if (vals[2] < 0.0) 0.0 else if (vals[2] > 1.0) 1.0 else vals[2];
            const alpha = if (count >= 4) vals[3] else 1.0;
            const clamped_a = if (alpha < 0.0) 0.0 else if (alpha > 1.0) 1.0 else alpha;
            const c = (1.0 - @abs(2.0 * l - 1.0)) * s;
            const hp = h / 60.0;
            const x = c * (1.0 - @abs(@mod(hp, 2.0) - 1.0));
            const m = l - c / 2.0;
            let r1: f64 = 0.0;
            let g1: f64 = 0.0;
            let b1: f64 = 0.0;
            if (hp < 1.0) {
                r1 = c; g1 = x; b1 = 0.0;
            } else if (hp < 2.0) {
                r1 = x; g1 = c; b1 = 0.0;
            } else if (hp < 3.0) {
                r1 = 0.0; g1 = c; b1 = x;
            } else if (hp < 4.0) {
                r1 = 0.0; g1 = x; b1 = c;
            } else if (hp < 5.0) {
                r1 = x; g1 = 0.0; b1 = c;
            } else {
                r1 = c; g1 = 0.0; b1 = x;
            }
            return CssRgba{
                r: clampColorU8((r1 + m) * 255.0),
                g: clampColorU8((g1 + m) * 255.0),
                b: clampColorU8((b1 + m) * 255.0),
                a: clamped_a,
            };
        }
    }
    return null;
}

fn colorsMatchCss(a: []const u8, b: []const u8): bool {
    const ca = parseCssColorRgba(a) orelse return std.ascii.eqlIgnoreCase(std.mem.trim(u8, a, " \t\r\n"), std.mem.trim(u8, b, " \t\r\n"));
    const cb = parseCssColorRgba(b) orelse return false;
    if (ca.r != cb.r || ca.g != cb.g || ca.b != cb.b) return false;
    const da = if (ca.a > cb.a) (ca.a - cb.a) else (cb.a - ca.a);
    return da < 0.005;
}

fn isNonOpaqueCssColor(raw: []const u8): bool {
    if (c := parseCssColorRgba(raw)) {
        return c.a < 0.999;
    }
    return false;
}

fn formatCssColorRgba(c: *const CssRgba, alloc: std.mem.Allocator): []u8 {
    if (c.a >= 0.999) {
        return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ c.r, c.g, c.b }) catch [];
    }
    if (c.a <= 0.001) {
        return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, 0)", .{ c.r, c.g, c.b }) catch [];
    }
    return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {d})", .{ c.r, c.g, c.b, c.a }) catch [];
}

fn formatCssColorHexLower(c: *const CssRgba, alloc: std.mem.Allocator): []u8 {
    return std.fmt.allocPrint(alloc, "#{x:0>2}{x:0>2}{x:0>2}", .{ c.r, c.g, c.b }) catch [];
}

fn normalizeColorForCommand(raw: []const u8, alloc: std.mem.Allocator): []u8 {
    if (c := parseCssColorRgba(raw)) {
        const formatted = formatCssColorRgba(&c, alloc);
        if (formatted.len > 0) return formatted;
    }
    return alloc.dupe(u8, std.mem.trim(u8, raw, " \t\r\n")) catch [];
}

fn styleOverridePropName(cmd: []const u8): ([*:0]const u8)? {
    if (std.mem.eql(u8, cmd, "bold")) return "override_bold";
    if (std.mem.eql(u8, cmd, "italic")) return "override_italic";
    if (std.mem.eql(u8, cmd, "underline")) return "override_underline";
    if (std.mem.eql(u8, cmd, "strikethrough")) return "override_strikethrough";
    if (std.mem.eql(u8, cmd, "subscript")) return "override_subscript";
    if (std.mem.eql(u8, cmd, "superscript")) return "override_superscript";
    return null;
}

fn setStyleOverride(ctx: *JSContext, st: JSValue, cmd: []const u8, val: bool) {
    if (!jsIsObj(st)) return;
    if (prop := styleOverridePropName(cmd)) {
        unsafe { * = JS_SetPropertyStr(ctx, st, prop, jsBool(val)); }
    }
}

fn clearStyleOverride(ctx: *JSContext, st: JSValue, cmd: []const u8) {
    if (!jsIsObj(st)) return;
    if (prop := styleOverridePropName(cmd)) {
        unsafe { * = JS_SetPropertyStr(ctx, st, prop, jsNull()); }
    }
}

fn getStyleOverride(ctx: *JSContext, st: JSValue, cmd: []const u8): bool? {
    if (!jsIsObj(st)) return null;
    const prop = styleOverridePropName(cmd) orelse return null;
    const v = getPropCStr(ctx, st, prop);
    defer JS_FreeValue(ctx, v);
    if (v.tag == JS_TAG_BOOL) {
        return jsToBool(ctx, v);
    }
    return null;
}

fn valueOverridePropName(cmd: []const u8): ([*:0]const u8)? {
    if (std.mem.eql(u8, cmd, "fontname")) return "override_fontname";
    if (std.mem.eql(u8, cmd, "fontsize")) return "override_fontsize";
    if (std.mem.eql(u8, cmd, "forecolor")) return "override_forecolor";
    if (std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) return "override_backcolor";
    return null;
}

fn setValueOverride(ctx: *JSContext, st: JSValue, cmd: []const u8, val: []const u8) {
    if (!jsIsObj(st)) return;
    if (prop := valueOverridePropName(cmd)) {
        unsafe { * = JS_SetPropertyStr(ctx, st, prop, jsNewString(ctx, val)); }
    }
}

fn clearValueOverride(ctx: *JSContext, st: JSValue, cmd: []const u8) {
    if (!jsIsObj(st)) return;
    if (prop := valueOverridePropName(cmd)) {
        unsafe { * = JS_SetPropertyStr(ctx, st, prop, jsNull()); }
    }
}

fn clearAllValueOverrides(ctx: *JSContext, st: JSValue) {
    if (!jsIsObj(st)) return;
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "override_fontname", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_fontsize", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_forecolor", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_backcolor", jsNull());
    }
}

fn clearAllStyleOverrides(ctx: *JSContext, st: JSValue) {
    if (!jsIsObj(st)) return;
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "override_bold", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_italic", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_underline", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_strikethrough", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_subscript", jsNull());
        * = JS_SetPropertyStr(ctx, st, "override_superscript", jsNull());
    }
}

fn hasAnyBoolStyleOverride(ctx: *JSContext, st: JSValue): bool {
    if (!jsIsObj(st)) return false;
    return getStyleOverride(ctx, st, "bold") != null ||
        getStyleOverride(ctx, st, "italic") != null ||
        getStyleOverride(ctx, st, "underline") != null ||
        getStyleOverride(ctx, st, "strikethrough") != null ||
        getStyleOverride(ctx, st, "subscript") != null ||
        getStyleOverride(ctx, st, "superscript") != null;
}

fn isOverridePropActive(ctx: *JSContext, st: JSValue, prop: [*:0]const u8): bool {
    const v = getPropCStr(ctx, st, prop);
    const active = !jsIsNull(v) && !jsIsUndefined(v) && !jsIsException(v);
    JS_FreeValue(ctx, v);
    return active;
}

fn hasAnyValueOverride(ctx: *JSContext, st: JSValue): bool {
    if (!jsIsObj(st)) return false;
    return isOverridePropActive(ctx, st, "override_fontname") ||
        isOverridePropActive(ctx, st, "override_fontsize") ||
        isOverridePropActive(ctx, st, "override_forecolor") ||
        isOverridePropActive(ctx, st, "override_backcolor");
}

fn hasAnyActiveOverride(ctx: *JSContext, st: JSValue): bool {
    return hasAnyBoolStyleOverride(ctx, st) || hasAnyValueOverride(ctx, st);
}

fn refreshOverrideRangeIfActive(ctx: *JSContext, this_val: JSValue, st: JSValue, fallback_range: JSValue) {
    if (!jsIsObj(st)) return;
    const cur_range = getActiveEditingRange(ctx, this_val);
    if (jsIsObj(cur_range)) {
        recordOverrideRange(ctx, st, cur_range);
        JS_FreeValue(ctx, cur_range);
    } else {
        JS_FreeValue(ctx, cur_range);
        recordOverrideRange(ctx, st, fallback_range);
    }
}

fn wrapNodeWithBoolStyleOverride(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, style_with_css: bool) {
    if (!jsIsObj(node)) return;
    const tag_name = commandTagName(cmd);
    if (tag_name.len == 0) return;
    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const wrapper = createStyleWrapperForCmd(ctx, doc, cmd, tag_name, style_with_css);
    if (!jsIsObj(wrapper)) {
        JS_FreeValue(ctx, wrapper);
        return;
    }
    defer JS_FreeValue(ctx, wrapper);
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    const app_fn = getPropCStr(ctx, wrapper, "appendChild");
    defer JS_FreeValue(ctx, ins_fn);
    defer JS_FreeValue(ctx, app_fn);
    if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
        let ia: [2]JSValue = [wrapper, node];
        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
        let aa: [1]JSValue = [node];
        const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
    }
}

fn applyBoolStyleOverridesToNode(ctx: *JSContext, doc: JSValue, node: JSValue, st: JSValue, style_with_css: bool) {
    if (!jsIsObj(node) || !jsIsObj(st)) return;
    if (ov := getStyleOverride(ctx, st, "bold")) {
        if (ov && !isNodeStyledForCommand(ctx, node, "bold")) {
            wrapNodeWithBoolStyleOverride(ctx, doc, node, "bold", style_with_css);
        }
    }
    if (ov := getStyleOverride(ctx, st, "italic")) {
        if (ov && !isNodeStyledForCommand(ctx, node, "italic")) {
            wrapNodeWithBoolStyleOverride(ctx, doc, node, "italic", style_with_css);
        }
    }
    if (ov := getStyleOverride(ctx, st, "underline")) {
        if (ov && !isNodeStyledForCommand(ctx, node, "underline")) {
            wrapNodeWithBoolStyleOverride(ctx, doc, node, "underline", style_with_css);
        }
    }
    if (ov := getStyleOverride(ctx, st, "strikethrough")) {
        if (ov && !isNodeStyledForCommand(ctx, node, "strikethrough")) {
            wrapNodeWithBoolStyleOverride(ctx, doc, node, "strikethrough", style_with_css);
        }
    }
    if (ov := getStyleOverride(ctx, st, "subscript")) {
        if (ov && !isNodeStyledForCommand(ctx, node, "subscript")) {
            wrapNodeWithBoolStyleOverride(ctx, doc, node, "subscript", style_with_css);
        }
    }
    if (ov := getStyleOverride(ctx, st, "superscript")) {
        if (ov && !isNodeStyledForCommand(ctx, node, "superscript")) {
            wrapNodeWithBoolStyleOverride(ctx, doc, node, "superscript", style_with_css);
        }
    }
}

fn recordOverrideRange(ctx: *JSContext, st: JSValue, range: JSValue) {
    if (!jsIsObj(st) || !jsIsObj(range)) return;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "override_sc", sc);
        * = JS_SetPropertyStr(ctx, st, "override_ec", ec);
        * = JS_SetPropertyStr(ctx, st, "override_so", jsInt(so));
        * = JS_SetPropertyStr(ctx, st, "override_eo", jsInt(eo));
    }
}

fn syncOverridesWithRange(ctx: *JSContext, st: JSValue, range: JSValue) {
    if (!jsIsObj(st) || !jsIsObj(range)) return;
    const prev_sc = getPropCStr(ctx, st, "override_sc");
    const prev_ec = getPropCStr(ctx, st, "override_ec");
    defer JS_FreeValue(ctx, prev_sc);
    defer JS_FreeValue(ctx, prev_ec);
    if (!jsIsObj(prev_sc) || !jsIsObj(prev_ec)) return;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    const prev_so = getPropInt(ctx, st, "override_so", -1);
    const prev_eo = getPropInt(ctx, st, "override_eo", -1);
    if (!jsStrictEq(sc, prev_sc) || !jsStrictEq(ec, prev_ec) || so != prev_so || eo != prev_eo) {
        clearAllStyleOverrides(ctx, st);
        clearAllValueOverrides(ctx, st);
        unsafe {
            * = JS_SetPropertyStr(ctx, st, "override_sc", jsNull());
            * = JS_SetPropertyStr(ctx, st, "override_ec", jsNull());
        }
    }
}

fn rangeHasEditableTextNodes(ctx: *JSContext, range: JSValue): bool {
    if (!jsIsObj(range)) return false;
    let texts = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    let i: usize = 0;
    while (i < texts.items.len) : (i += 1) {
        const t = texts.items[i];
        if (!isNodeEditable(ctx, t)) continue;
        if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
        return true;
    }
    return false;
}

fn getValueOverrideSlice(ctx: *JSContext, st: JSValue, cmd: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(st)) return null;
    const prop = valueOverridePropName(cmd) orelse return null;
    const v = getPropCStr(ctx, st, prop);
    defer JS_FreeValue(ctx, v);
    if (!jsIsObj(v) && !jsIsNull(v) && !jsIsUndefined(v)) {
        if (s := valueToSlice(ctx, v, alloc)) {
            if (s.len > 0) return s;
            alloc.free(s);
        }
    }
    return null;
}

fn getComputedStyleProp(ctx: *JSContext, elem: JSValue, prop_name: [*:0]const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return null;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gcs = getPropCStr(ctx, g, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return null;
    let args: [1]JSValue = [elem];
    const cs = unsafe { JS_Call(ctx, gcs, g, 1, @ptrCast(&args[0])) };
    if (jsIsException(cs)) {
        * = JS_GetException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, cs);
    if (!jsIsObj(cs)) return null;
    const pv = getPropCStr(ctx, cs, prop_name);
    defer JS_FreeValue(ctx, pv);
    if (!jsToBool(ctx, pv)) return null;
    return valueToLowerSlice(ctx, pv, alloc);
}

fn elemHasIdOrClass(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): bool {
    if (v := callGetAttributeExact(ctx, elem, "id", alloc)) {
        const ok = v.len > 0;
        alloc.free(v);
        if (ok) return true;
    }
    if (v := callGetAttributeExact(ctx, elem, "class", alloc)) {
        const ok = v.len > 0;
        alloc.free(v);
        if (ok) return true;
    }
    return false;
}

fn isCssFontWeightBoldStr(lower: []const u8): bool {
    const t = std.mem.trim(u8, lower, " \t\r\n");
    if (std.mem.eql(u8, t, "bold") || std.mem.eql(u8, t, "bolder")) return true;
    if (std.mem.eql(u8, t, "normal") || std.mem.eql(u8, t, "lighter")) return false;
    const v = std.fmt.parseFloat(f64, t) catch return false;
    return v >= 600.0;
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
                    if (!is_bg && std.mem.eql(u8, trimmed, "currentcolor")) {
                        // currentColor inherits from parent color
                        alloc.free(s);
                    } else if (!is_bg && (std.mem.eql(u8, trimmed, "transparent") || std.mem.eql(u8, trimmed, "rgba(0, 0, 0, 0)"))) {
                        alloc.free(s);
                        JS_FreeValue(ctx, cv);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return alloc.dupe(u8, "rgba(0, 0, 0, 0)") catch null;
                    } else if (trimmed.len > 0 && !std.mem.eql(u8, trimmed, "transparent") && !std.mem.eql(u8, trimmed, "rgba(0, 0, 0, 0)")) {
                        const out = alloc.dupe(u8, trimmed) catch null;
                        alloc.free(s);
                        JS_FreeValue(ctx, cv);
                        JS_FreeValue(ctx, style_obj);
                        JS_FreeValue(ctx, cur);
                        return out;
                    } else {
                        alloc.free(s);
                    }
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
                        if (parsed := parseCssColorRgba(fc)) {
                            const norm = formatCssColorRgba(&parsed, alloc);
                            if (norm.len > 0) {
                                alloc.free(fc);
                                return norm;
                            }
                        }
                        return fc;
                    }
                    alloc.free(fc);
                }
            } else if (std.mem.eql(u8, tag, "a")) {
                if (href := callGetAttributeExact(ctx, cur, "href", alloc)) {
                    alloc.free(href);
                    alloc.free(tag);
                    JS_FreeValue(ctx, cur);
                    return alloc.dupe(u8, "rgb(0, 0, 255)") catch null;
                }
            }
            if (tag.len > 0) alloc.free(tag);
            if (elemHasIdOrClass(ctx, cur, alloc)) {
                if (cur_c := getComputedStyleProp(ctx, cur, "color", alloc)) {
                    const par_n = getPropCStr(ctx, cur, "parentNode");
                    defer JS_FreeValue(ctx, par_n);
                    let differs = true;
                    if (jsIsObj(par_n) && getPropInt(ctx, par_n, "nodeType", 0) == 1) {
                        if (par_c := getComputedStyleProp(ctx, par_n, "color", alloc)) {
                            differs = !colorsMatchCss(cur_c, par_c);
                            alloc.free(par_c);
                        }
                    }
                    if (differs) {
                        JS_FreeValue(ctx, cur);
                        return cur_c;
                    }
                    alloc.free(cur_c);
                }
            }
        }

        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return alloc.dupe(u8, if (is_bg) "rgba(0, 0, 0, 0)" else "rgb(0, 0, 0)") catch null;
}

fn callGetAttributeExact(ctx: *JSContext, elem: JSValue, attr_name: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(elem)) return null;
    const ga = getPropCStr(ctx, elem, "getAttribute");
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return null;
    const ak = jsNewString(ctx, attr_name);
    let args: [1]JSValue = [ak];
    const v = unsafe { JS_Call(ctx, ga, elem, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, ak);
    if (jsIsException(v)) {
        * = JS_GetException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return null;
    return valueToSlice(ctx, v, alloc);
}

fn isAllAsciiWhitespace(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0c) return false;
    }
    return true;
}

fn isInvisibleWhitespaceTextNode(ctx: *JSContext, text_node: JSValue): bool {
    if (!jsIsObj(text_node)) return false;
    if (getPropInt(ctx, text_node, "nodeType", 0) != 3) return false;
    const alloc = std.heap.c_allocator;
    const data_v = getPropCStr(ctx, text_node, "data");
    defer JS_FreeValue(ctx, data_v);
    let data_s: []u8 = [];
    if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
        if (s := valueToSlice(ctx, data_v, alloc)) data_s = s;
    }
    defer if (data_s.len > 0) alloc.free(data_s);
    if (!isAllAsciiWhitespace(data_s)) return false;
    const prev = getPropCStr(ctx, text_node, "previousSibling");
    defer JS_FreeValue(ctx, prev);
    if (!jsIsObj(prev) || isBlockNodeForEditing(ctx, prev)) return true;
    const next = getPropCStr(ctx, text_node, "nextSibling");
    defer JS_FreeValue(ctx, next);
    if (!jsIsObj(next) || isBlockNodeForEditing(ctx, next)) return true;
    return false;
}

fn setRangeEndpoints(ctx: *JSContext, range: JSValue, start_n: JSValue, start_o: i32, end_n: JSValue, end_o: i32) {
    if (!jsIsObj(range) || !jsIsObj(start_n) || !jsIsObj(end_n)) return;
    const ss_fn = getPropCStr(ctx, range, "setStart");
    const se_fn = getPropCStr(ctx, range, "setEnd");
    defer JS_FreeValue(ctx, ss_fn);
    defer JS_FreeValue(ctx, se_fn);
    if (JS_IsFunction(ctx, ss_fn)) {
        let sa: [2]JSValue = [start_n, jsInt(start_o)];
        const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&sa[0])) };
        if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
    }
    if (JS_IsFunction(ctx, se_fn)) {
        let ea: [2]JSValue = [end_n, jsInt(end_o)];
        const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&ea[0])) };
        if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
    }
}

fn setRangeAroundSelectedNodes(ctx: *JSContext, range: JSValue, first_n: JSValue, last_n: JSValue) {
    if (!jsIsObj(range) || !jsIsObj(first_n) || !jsIsObj(last_n)) return;
    const f_nt = getPropInt(ctx, first_n, "nodeType", 0);
    const l_nt = getPropInt(ctx, last_n, "nodeType", 0);
    if (f_nt == 3) {
        const ss_fn = getPropCStr(ctx, range, "setStart");
        if (JS_IsFunction(ctx, ss_fn)) {
            let sa: [2]JSValue = [first_n, jsInt(0)];
            const sr = unsafe { JS_Call(ctx, ss_fn, range, 2, @ptrCast(&sa[0])) };
            if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
        }
        JS_FreeValue(ctx, ss_fn);
    } else {
        const ssb_fn = getPropCStr(ctx, range, "setStartBefore");
        if (JS_IsFunction(ctx, ssb_fn)) {
            let sa: [1]JSValue = [first_n];
            const sr = unsafe { JS_Call(ctx, ssb_fn, range, 1, @ptrCast(&sa[0])) };
            if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
        }
        JS_FreeValue(ctx, ssb_fn);
    }
    if (l_nt == 3) {
        const se_fn = getPropCStr(ctx, range, "setEnd");
        if (JS_IsFunction(ctx, se_fn)) {
            let ea: [2]JSValue = [last_n, jsInt(getNodeTextLen(ctx, last_n))];
            const er = unsafe { JS_Call(ctx, se_fn, range, 2, @ptrCast(&ea[0])) };
            if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
        }
        JS_FreeValue(ctx, se_fn);
    } else {
        const sea_fn = getPropCStr(ctx, range, "setEndAfter");
        if (JS_IsFunction(ctx, sea_fn)) {
            let ea: [1]JSValue = [last_n];
            const er = unsafe { JS_Call(ctx, sea_fn, range, 1, @ptrCast(&ea[0])) };
            if (jsIsException(er)) * = JS_GetException(ctx) else JS_FreeValue(ctx, er);
        }
        JS_FreeValue(ctx, sea_fn);
    }
}

fn splitTextNodeBoundary(ctx: *JSContext, doc: JSValue, t: JSValue, sc: JSValue, so: i32, ec: JSValue, eo: i32): JSValue {
    if (!jsIsObj(t) || getPropInt(ctx, t, "nodeType", 0) != 3) return JS_DupValue(ctx, t);
    if (jsStrictEq(sc, ec)) {
        if (!jsStrictEq(t, sc)) return JS_DupValue(ctx, t);
        const alloc_s = std.heap.c_allocator;
        const data_s = getPropCStr(ctx, t, "data");
        let full_ss: []u8 = [];
        if (!jsIsUndefined(data_s) && !jsIsNull(data_s)) {
            if (s := valueToSlice(ctx, data_s, alloc_s)) full_ss = s;
        }
        JS_FreeValue(ctx, data_s);
        defer if (full_ss.len > 0) alloc_s.free(full_ss);
        const flen_s = utf16LenOfUtf8(full_ss);
        const c_so = if (so < 0) @as(i32, 0) else if (so > flen_s) flen_s else so;
        const c_eo = if (eo < c_so) c_so else if (eo > flen_s) flen_s else eo;
        if (c_eo <= c_so || (c_so == 0 && c_eo == flen_s)) return JS_DupValue(ctx, t);
        const par = getPropCStr(ctx, t, "parentNode");
        defer JS_FreeValue(ctx, par);
        const ct_s = getPropCStr(ctx, doc, "createTextNode");
        const ins_s = getPropCStr(ctx, par, "insertBefore");
        const rem_s = getPropCStr(ctx, par, "removeChild");
        defer JS_FreeValue(ctx, ct_s);
        defer JS_FreeValue(ctx, ins_s);
        defer JS_FreeValue(ctx, rem_s);
        if (!jsIsObj(par) || !JS_IsFunction(ctx, ct_s) || !JS_IsFunction(ctx, ins_s)) return JS_DupValue(ctx, t);
        const u_so = utf16OffsetToUtf8Byte(full_ss, c_so);
        const u_eo = utf16OffsetToUtf8Byte(full_ss, c_eo);
        const before = full_ss[0..u_so];
        const selected = full_ss[u_so..u_eo];
        const after = full_ss[u_eo..full_ss.len];
        if (before.len > 0) {
            const bj = jsNewString(ctx, before);
            let ba: [1]JSValue = [bj];
            const bn = unsafe { JS_Call(ctx, ct_s, doc, 1, @ptrCast(&ba[0])) };
            JS_FreeValue(ctx, bj);
            if (!jsIsException(bn)) {
                let ia: [2]JSValue = [bn, t];
                const ir = unsafe { JS_Call(ctx, ins_s, par, 2, @ptrCast(&ia[0])) };
                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                JS_FreeValue(ctx, bn);
            } else * = JS_GetException(ctx);
        }
        const sj = jsNewString(ctx, selected);
        let sa: [1]JSValue = [sj];
        const sn = unsafe { JS_Call(ctx, ct_s, doc, 1, @ptrCast(&sa[0])) };
        JS_FreeValue(ctx, sj);
        if (jsIsException(sn)) {
            * = JS_GetException(ctx);
            return JS_DupValue(ctx, t);
        }
        let ia2: [2]JSValue = [sn, t];
        const ir2 = unsafe { JS_Call(ctx, ins_s, par, 2, @ptrCast(&ia2[0])) };
        if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
        if (after.len > 0) {
            const aj = jsNewString(ctx, after);
            let aa: [1]JSValue = [aj];
            const an = unsafe { JS_Call(ctx, ct_s, doc, 1, @ptrCast(&aa[0])) };
            JS_FreeValue(ctx, aj);
            if (!jsIsException(an)) {
                let ia3: [2]JSValue = [an, t];
                const ir3 = unsafe { JS_Call(ctx, ins_s, par, 2, @ptrCast(&ia3[0])) };
                if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                JS_FreeValue(ctx, an);
            } else * = JS_GetException(ctx);
        }
        if (JS_IsFunction(ctx, rem_s)) {
            let ra: [1]JSValue = [t];
            const rr = unsafe { JS_Call(ctx, rem_s, par, 1, @ptrCast(&ra[0])) };
            if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
        }
        return sn;
    }
    const alloc = std.heap.c_allocator;
    const is_start = jsStrictEq(t, sc) && so > 0;
    const is_end = jsStrictEq(t, ec) && eo > 0;
    if (!is_start && !is_end) return JS_DupValue(ctx, t);

    const data_v = getPropCStr(ctx, t, "data");
    let full_s: []u8 = [];
    if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
    }
    JS_FreeValue(ctx, data_v);
    defer if (full_s.len > 0) alloc.free(full_s);
    const flen = utf16LenOfUtf8(full_s);
    if (flen == 0) return JS_DupValue(ctx, t);

    const parent = getPropCStr(ctx, t, "parentNode");
    defer JS_FreeValue(ctx, parent);
    const ct_fn = getPropCStr(ctx, doc, "createTextNode");
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    defer JS_FreeValue(ctx, ct_fn);
    defer JS_FreeValue(ctx, ins_fn);
    if (!jsIsObj(parent) || !JS_IsFunction(ctx, ct_fn) || !JS_IsFunction(ctx, ins_fn)) return JS_DupValue(ctx, t);

    if (is_start && so < flen) {
        const u_so = utf16OffsetToUtf8Byte(full_s, so);
        const prefix = full_s[0..u_so];
        const suffix = full_s[u_so..full_s.len];
        unsafe { * = JS_SetPropertyStr(ctx, t, "data", jsNewString(ctx, prefix)); }
        const sj = jsNewString(ctx, suffix);
        let sa: [1]JSValue = [sj];
        const sel_node = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&sa[0])) };
        JS_FreeValue(ctx, sj);
        if (jsIsException(sel_node)) {
            * = JS_GetException(ctx);
            return JS_DupValue(ctx, t);
        }
        const next_sib = getPropCStr(ctx, t, "nextSibling");
        defer JS_FreeValue(ctx, next_sib);
        let ia: [2]JSValue = [sel_node, next_sib];
        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
        return sel_node;
    }
    if (is_end && eo < flen) {
        const u_eo = utf16OffsetToUtf8Byte(full_s, eo);
        const prefix = full_s[0..u_eo];
        const suffix = full_s[u_eo..full_s.len];
        unsafe { * = JS_SetPropertyStr(ctx, t, "data", jsNewString(ctx, suffix)); }
        const pj = jsNewString(ctx, prefix);
        let pa: [1]JSValue = [pj];
        const sel_node = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&pa[0])) };
        JS_FreeValue(ctx, pj);
        if (jsIsException(sel_node)) {
            * = JS_GetException(ctx);
            return JS_DupValue(ctx, t);
        }
        let ia: [2]JSValue = [sel_node, t];
        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
        return sel_node;
    }
    return JS_DupValue(ctx, t);
}

fn mergeAdjacentAnchors(ctx: *JSContext, a_elem: JSValue, href_val: []const u8) {
    if (!jsIsObj(a_elem)) return;
    const alloc = std.heap.c_allocator;
    const parent = getPropCStr(ctx, a_elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const rem_p = getPropCStr(ctx, parent, "removeChild");
    const ins_a = getPropCStr(ctx, a_elem, "insertBefore");
    const app_a = getPropCStr(ctx, a_elem, "appendChild");
    defer JS_FreeValue(ctx, rem_p);
    defer JS_FreeValue(ctx, ins_a);
    defer JS_FreeValue(ctx, app_a);
    if (!JS_IsFunction(ctx, rem_p) || !JS_IsFunction(ctx, ins_a) || !JS_IsFunction(ctx, app_a)) return;

    // Merge with previousSibling if it is an <a> with matching href
    const prev = getPropCStr(ctx, a_elem, "previousSibling");
    if (jsIsObj(prev) && getPropInt(ctx, prev, "nodeType", 0) == 1) {
        const ptag = getNodeTagLower(ctx, prev, alloc);
        const is_prev_a = std.mem.eql(u8, ptag, "a");
        if (ptag.len > 0) alloc.free(ptag);
        if (is_prev_a) {
            if (phref := callGetAttributeExact(ctx, prev, "href", alloc)) {
                const same_href = std.mem.eql(u8, phref, href_val);
                alloc.free(phref);
                if (same_href) {
                    const first_a = getPropCStr(ctx, a_elem, "firstChild");
                    defer JS_FreeValue(ctx, first_a);
                    while (true) {
                        const pfc = getPropCStr(ctx, prev, "firstChild");
                        if (!jsIsObj(pfc)) {
                            JS_FreeValue(ctx, pfc);
                            break;
                        }
                        let ia: [2]JSValue = [pfc, first_a];
                        const ir = unsafe { JS_Call(ctx, ins_a, a_elem, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        JS_FreeValue(ctx, pfc);
                    }
                    let ra: [1]JSValue = [prev];
                    const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                }
            }
        }
    }
    JS_FreeValue(ctx, prev);

    // Merge with nextSibling if it is an <a> with matching href
    const next = getPropCStr(ctx, a_elem, "nextSibling");
    if (jsIsObj(next) && getPropInt(ctx, next, "nodeType", 0) == 1) {
        const ntag = getNodeTagLower(ctx, next, alloc);
        const is_next_a = std.mem.eql(u8, ntag, "a");
        if (ntag.len > 0) alloc.free(ntag);
        if (is_next_a) {
            if (nhref := callGetAttributeExact(ctx, next, "href", alloc)) {
                const same_href = std.mem.eql(u8, nhref, href_val);
                alloc.free(nhref);
                if (same_href) {
                    while (true) {
                        const nfc = getPropCStr(ctx, next, "firstChild");
                        if (!jsIsObj(nfc)) {
                            JS_FreeValue(ctx, nfc);
                            break;
                        }
                        let aa: [1]JSValue = [nfc];
                        const ar = unsafe { JS_Call(ctx, app_a, a_elem, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, nfc);
                    }
                    let ra2: [1]JSValue = [next];
                    const rr2 = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra2[0])) };
                    if (jsIsException(rr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr2);
                }
            }
        }
    }
    JS_FreeValue(ctx, next);
}

fn isStyleTagForCmd(tag: []const u8, cmd: []const u8): bool {
    if (std.mem.eql(u8, cmd, "bold")) return std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong");
    if (std.mem.eql(u8, cmd, "italic")) return std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em");
    if (std.mem.eql(u8, cmd, "underline")) return std.mem.eql(u8, tag, "u");
    if (std.mem.eql(u8, cmd, "strikethrough")) return std.mem.eql(u8, tag, "s") || std.mem.eql(u8, tag, "strike");
    if (std.mem.eql(u8, cmd, "subscript") || std.mem.eql(u8, cmd, "superscript")) {
        return std.mem.eql(u8, tag, "sub") || std.mem.eql(u8, tag, "sup");
    }
    return false;
}

fn isStyleSpanForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    if (!std.mem.eql(u8, tag, "span")) return false;
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return false;
    const alloc = std.heap.c_allocator;
    if (std.mem.eql(u8, cmd, "bold")) {
        const fw = getPropCStr(ctx, style_obj, "fontWeight");
        defer JS_FreeValue(ctx, fw);
        if (jsToBool(ctx, fw)) {
            if (s := valueToLowerSlice(ctx, fw, alloc)) {
                defer alloc.free(s);
                const ts = std.mem.trim(u8, s, " \t\r\n");
                if (std.mem.eql(u8, ts, "bold") || std.mem.eql(u8, ts, "bolder")) return true;
                let fval: f64 = 0.0;
                if (JS_ToFloat64(ctx, &fval, fw) == 0 && fval >= 600.0) return true;
                const pval = std.fmt.parseFloat(f64, ts) catch 0.0;
                if (pval >= 600.0) return true;
            }
        }
        if (s := extractStyleAttrPropLower(ctx, elem, "font-weight", alloc)) {
            defer alloc.free(s);
            if (std.mem.eql(u8, s, "bold") || std.mem.eql(u8, s, "bolder")) return true;
            const pval = std.fmt.parseFloat(f64, s) catch 0.0;
            if (pval >= 600.0) return true;
        }
    } else if (std.mem.eql(u8, cmd, "italic")) {
        const fs = getPropCStr(ctx, style_obj, "fontStyle");
        defer JS_FreeValue(ctx, fs);
        if (jsToBool(ctx, fs)) {
            if (s := valueToLowerSlice(ctx, fs, alloc)) {
                defer alloc.free(s);
                if (std.mem.eql(u8, s, "italic") || std.mem.eql(u8, s, "oblique")) return true;
            }
        }
    } else if (std.mem.eql(u8, cmd, "underline")) {
        if (s := getElemTextDecoLower(ctx, elem, alloc)) {
            defer alloc.free(s);
            if (std.mem.indexOf(u8, s, "underline") != null) return true;
        }
    } else if (std.mem.eql(u8, cmd, "strikethrough")) {
        if (s := getElemTextDecoLower(ctx, elem, alloc)) {
            defer alloc.free(s);
            if (std.mem.indexOf(u8, s, "line-through") != null) return true;
        }
    } else if (std.mem.eql(u8, cmd, "subscript") || std.mem.eql(u8, cmd, "superscript")) {
        const va = getPropCStr(ctx, style_obj, "verticalAlign");
        defer JS_FreeValue(ctx, va);
        if (jsToBool(ctx, va)) {
            if (s := valueToLowerSlice(ctx, va, alloc)) {
                defer alloc.free(s);
                if (std.mem.trim(u8, s, " \t\r\n").len > 0) return true;
            }
        }
    }
    return false;
}

fn hasAnyVerticalAlignAncestor(ctx: *JSContext, node: JSValue): bool {
    if (!jsIsObj(node)) return false;
    const alloc = std.heap.c_allocator;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    let cur = getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const tag = getNodeTagLower(ctx, cur, alloc);
        const hit = std.mem.eql(u8, tag, "sub") || std.mem.eql(u8, tag, "sup") ||
            isStyleSpanForCmd(ctx, cur, tag, "subscript");
        if (tag.len > 0) alloc.free(tag);
        if (hit) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn isNonUnwrappableStyledElem(tag: []const u8, cmd: []const u8): bool {
    if (std.mem.eql(u8, cmd, "italic")) {
        return std.mem.eql(u8, tag, "address") || std.mem.eql(u8, tag, "cite") ||
            std.mem.eql(u8, tag, "dfn") || std.mem.eql(u8, tag, "var");
    }
    if (std.mem.eql(u8, cmd, "bold")) {
        return std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") ||
            std.mem.eql(u8, tag, "h3") || std.mem.eql(u8, tag, "h4") ||
            std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6") ||
            std.mem.eql(u8, tag, "th");
    }
    return false;
}

fn isSimpleInlineWrapperTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") || std.mem.eql(u8, tag, "span");
}

fn subtreeHasUnselectedEditableText(ctx: *JSContext, root: JSValue, selected: *const std.ArrayListUnmanaged(JSValue)): bool {
    if (!jsIsObj(root)) return false;
    const nt = getPropInt(ctx, root, "nodeType", 0);
    if (nt == 3) {
        if (!isNodeEditable(ctx, root)) return false;
        if (isInvisibleWhitespaceTextNode(ctx, root)) return false;
        let i: usize = 0;
        while (i < selected.items.len) : (i += 1) {
            if (jsStrictEq(root, selected.items[i])) return false;
        }
        return true;
    }
    if (nt == 1) {
        let child = getPropCStr(ctx, root, "firstChild");
        while (jsIsObj(child)) {
            if (subtreeHasUnselectedEditableText(ctx, child, selected)) {
                JS_FreeValue(ctx, child);
                return true;
            }
            const next = getPropCStr(ctx, child, "nextSibling");
            JS_FreeValue(ctx, child);
            child = next;
        }
        JS_FreeValue(ctx, child);
    }
    return false;
}

fn createStyleWrapperForCmd(ctx: *JSContext, doc: JSValue, cmd: []const u8, fallback_tag: []const u8, style_with_css: bool): JSValue {
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return jsUndefined();
    const use_css_span = style_with_css && (std.mem.eql(u8, cmd, "bold") ||
        std.mem.eql(u8, cmd, "italic") ||
        std.mem.eql(u8, cmd, "underline") ||
        std.mem.eql(u8, cmd, "strikethrough"));
    const tag_to_use: []const u8 = if (use_css_span) "span" else fallback_tag;
    const tj = jsNewString(ctx, tag_to_use);
    let ca: [1]JSValue = [tj];
    const el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, tj);
    if (jsIsException(el)) {
        * = JS_GetException(ctx);
        return jsUndefined();
    }
    if (use_css_span) {
        if (std.mem.eql(u8, cmd, "bold")) {
            callSetAttribute(ctx, el, "style", "font-weight: bold");
        } else if (std.mem.eql(u8, cmd, "italic")) {
            callSetAttribute(ctx, el, "style", "font-style: italic");
        } else if (std.mem.eql(u8, cmd, "underline")) {
            callSetAttribute(ctx, el, "style", "text-decoration: underline");
        } else if (std.mem.eql(u8, cmd, "strikethrough")) {
            callSetAttribute(ctx, el, "style", "text-decoration: line-through");
        }
    }
    return el;
}

fn elemAttrCount(ctx: *JSContext, elem: JSValue): i32 {
    const attrs = getPropCStr(ctx, elem, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (!jsIsObj(attrs)) return 0;
    return getPropInt(ctx, attrs, "length", 0);
}

fn isPureConvertibleStyleElem(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8, style_with_css: bool): bool {
    const alloc = std.heap.c_allocator;
    if (style_with_css) {
        if (elemAttrCount(ctx, elem) != 0) return false;
        if (std.mem.eql(u8, cmd, "bold")) return std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong");
        if (std.mem.eql(u8, cmd, "italic")) return std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em");
        if (std.mem.eql(u8, cmd, "underline")) return std.mem.eql(u8, tag, "u");
        if (std.mem.eql(u8, cmd, "strikethrough")) return false;
        return false;
    }
    if (!std.mem.eql(u8, tag, "span")) return false;
    if (elemAttrCount(ctx, elem) != 1) return false;
    const raw_style_opt = callGetAttributeLower(ctx, elem, "style", alloc);
    if (raw_style_opt == null) return false;
    const raw_style = raw_style_opt.?;
    defer alloc.free(raw_style);
    if (std.mem.indexOf(u8, raw_style, ";") != null) {
        const trimmed_end = std.mem.trimEnd(u8, raw_style, " \t\r\n;");
        if (std.mem.indexOf(u8, trimmed_end, ";") != null) return false;
    }
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return false;
    if (std.mem.eql(u8, cmd, "italic")) {
        const fs = getPropCStr(ctx, style_obj, "fontStyle");
        defer JS_FreeValue(ctx, fs);
        if (jsToBool(ctx, fs)) {
            if (s := valueToLowerSlice(ctx, fs, alloc)) {
                defer alloc.free(s);
                return std.mem.eql(u8, s, "italic");
            }
        }
    } else if (std.mem.eql(u8, cmd, "bold")) {
        const fw = getPropCStr(ctx, style_obj, "fontWeight");
        defer JS_FreeValue(ctx, fw);
        if (jsToBool(ctx, fw)) {
            if (s := valueToLowerSlice(ctx, fw, alloc)) {
                defer alloc.free(s);
                return std.mem.eql(u8, s, "bold") || std.mem.eql(u8, s, "700");
            }
        }
    } else if (std.mem.eql(u8, cmd, "underline")) {
        const td = getPropCStr(ctx, style_obj, "textDecoration");
        defer JS_FreeValue(ctx, td);
        if (jsToBool(ctx, td)) {
            if (s := valueToLowerSlice(ctx, td, alloc)) {
                defer alloc.free(s);
                return std.mem.eql(u8, std.mem.trim(u8, s, " \t\r\n"), "underline");
            }
        }
    } else if (std.mem.eql(u8, cmd, "strikethrough")) {
        const td = getPropCStr(ctx, style_obj, "textDecoration");
        defer JS_FreeValue(ctx, td);
        if (jsToBool(ctx, td)) {
            if (s := valueToLowerSlice(ctx, td, alloc)) {
                defer alloc.free(s);
                return std.mem.eql(u8, std.mem.trim(u8, s, " \t\r\n"), "line-through");
            }
        }
    }
    return false;
}

fn isNegatingStyleSpanForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    if (!std.mem.eql(u8, tag, "span")) return false;
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return false;
    const alloc = std.heap.c_allocator;
    if (std.mem.eql(u8, cmd, "bold")) {
        const fw = getPropCStr(ctx, style_obj, "fontWeight");
        defer JS_FreeValue(ctx, fw);
        if (jsToBool(ctx, fw)) {
            if (s := valueToLowerSlice(ctx, fw, alloc)) {
                defer alloc.free(s);
                const ts = std.mem.trim(u8, s, " \t\r\n");
                if (std.mem.eql(u8, ts, "normal") || std.mem.eql(u8, ts, "lighter")) return true;
                let fval: f64 = 0.0;
                if (JS_ToFloat64(ctx, &fval, fw) == 0 && fval > 0.0 && fval < 600.0) return true;
                const pval = std.fmt.parseFloat(f64, ts) catch 0.0;
                if (pval > 0.0 && pval < 600.0) return true;
            }
        }
        if (s := extractStyleAttrPropLower(ctx, elem, "font-weight", alloc)) {
            defer alloc.free(s);
            if (std.mem.eql(u8, s, "normal") || std.mem.eql(u8, s, "lighter")) return true;
            const pval = std.fmt.parseFloat(f64, s) catch 0.0;
            if (pval > 0.0 && pval < 600.0) return true;
        }
    } else if (std.mem.eql(u8, cmd, "italic")) {
        const fs = getPropCStr(ctx, style_obj, "fontStyle");
        defer JS_FreeValue(ctx, fs);
        if (jsToBool(ctx, fs)) {
            if (s := valueToLowerSlice(ctx, fs, alloc)) {
                defer alloc.free(s);
                if (std.mem.eql(u8, s, "normal")) return true;
            }
        }
    } else if (std.mem.eql(u8, cmd, "underline") || std.mem.eql(u8, cmd, "strikethrough")) {
        const td = getPropCStr(ctx, style_obj, "textDecoration");
        defer JS_FreeValue(ctx, td);
        if (jsToBool(ctx, td)) {
            if (s := valueToLowerSlice(ctx, td, alloc)) {
                defer alloc.free(s);
                if (std.mem.eql(u8, s, "none")) return true;
            }
        }
    }
    return false;
}

fn isPureNegatingStyleSpanForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8, alloc: std.mem.Allocator): bool {
    if (!std.mem.eql(u8, tag, "span")) return false;
    if (elemAttrCount(ctx, elem) != 1) return false;
    if (!isNegatingStyleSpanForCmd(ctx, elem, tag, cmd)) return false;
    const raw_opt = callGetAttributeLower(ctx, elem, "style", alloc);
    if (raw_opt == null) return false;
    const raw = raw_opt.?;
    defer alloc.free(raw);
    const trimmed_end = std.mem.trimEnd(u8, raw, " \t\r\n;");
    return std.mem.indexOf(u8, trimmed_end, ";") == null;
}

fn subtreeContainsAnySelected(ctx: *JSContext, root: JSValue, selected_opt: (*const std.ArrayListUnmanaged(JSValue))?): bool {
    if (!jsIsObj(root)) return false;
    if (sel_list := selected_opt) {
        let i: usize = 0;
        while (i < sel_list.items.len) : (i += 1) {
            if (jsStrictEq(root, sel_list.items[i])) return true;
        }
        if (getPropInt(ctx, root, "nodeType", 0) == 1) {
            let ch = getPropCStr(ctx, root, "firstChild");
            while (jsIsObj(ch)) {
                if (subtreeContainsAnySelected(ctx, ch, selected_opt)) {
                    JS_FreeValue(ctx, ch);
                    return true;
                }
                const nch = getPropCStr(ctx, ch, "nextSibling");
                JS_FreeValue(ctx, ch);
                ch = nch;
            }
            JS_FreeValue(ctx, ch);
        }
    }
    return false;
}

fn flattenSameSubSupChildren(ctx: *JSContext, parent_elem: JSValue, tag: []const u8, alloc: std.mem.Allocator) {
    if (!std.mem.eql(u8, tag, "sub") && !std.mem.eql(u8, tag, "sup")) return;
    const opp_tag: []const u8 = if (std.mem.eql(u8, tag, "sub")) "sup" else "sub";
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, parent_elem, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        if (elemAttrCount(ctx, ch) != 0) continue;
        const ctag = getNodeTagLower(ctx, ch, alloc);
        const same = std.mem.eql(u8, ctag, tag);
        if (ctag.len > 0) alloc.free(ctag);
        if (same) {
            unwrapPreservingChildren(ctx, ch);
        }
    }
    if (elemAttrCount(ctx, parent_elem) == 0) {
        let rem_kids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &rem_kids);
        collectNodeChildren(ctx, parent_elem, &rem_kids);
        if (rem_kids.items.len > 0) {
            let all_opp = true;
            let ri: usize = 0;
            while (ri < rem_kids.items.len) : (ri += 1) {
                const rch = rem_kids.items[ri];
                if (getPropInt(ctx, rch, "nodeType", 0) != 1) {
                    all_opp = false;
                    break;
                }
                const rtag = getNodeTagLower(ctx, rch, alloc);
                const is_opp = std.mem.eql(u8, rtag, opp_tag);
                if (rtag.len > 0) alloc.free(rtag);
                if (!is_opp) {
                    all_opp = false;
                    break;
                }
            }
            if (all_opp) {
                unwrapPreservingChildren(ctx, parent_elem);
            }
        }
    }
}

fn wrapNonBlockOrPushInsideBlock(
    ctx: *JSContext,
    doc: JSValue,
    parent: JSValue,
    ch: JSValue,
    cmd: []const u8,
    canonical_tag: []const u8,
    selected_opt: (*const std.ArrayListUnmanaged(JSValue))?,
    style_with_css: bool,
    use_td_line: bool,
) {
    const cnt = getPropInt(ctx, ch, "nodeType", 0);
    if (cnt == 3 && isInvisibleWhitespaceTextNode(ctx, ch)) return;
    if (cnt != 1 && cnt != 3) return;
    if (cnt == 1 && isBlockNodeForEditing(ctx, ch)) {
        let sub_kids = std.ArrayListUnmanaged(JSValue).empty;
        collectNodeChildren(ctx, ch, &sub_kids);
        let si: usize = 0;
        while (si < sub_kids.items.len) : (si += 1) {
            const sk = sub_kids.items[si];
            if (subtreeContainsAnySelected(ctx, sk, selected_opt)) continue;
            wrapNonBlockOrPushInsideBlock(ctx, doc, ch, sk, cmd, canonical_tag, selected_opt, style_with_css, use_td_line);
        }
        freeJSValueList(ctx, &sub_kids);
        return;
    }
    if (isNodeStyledForCommand(ctx, ch, cmd)) return;
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    const w = createStyleWrapperForCmd(ctx, doc, cmd, canonical_tag, style_with_css);
    if (jsIsObj(w)) {
        if (use_td_line) {
            callSetAttribute(ctx, w, "style", "text-decoration-line: line-through");
        }
        const app_fn = getPropCStr(ctx, w, "appendChild");
        if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
            let ia: [2]JSValue = [w, ch];
            const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            let aa: [1]JSValue = [ch];
            const ar = unsafe { JS_Call(ctx, app_fn, w, 1, @ptrCast(&aa[0])) };
            if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        }
        JS_FreeValue(ctx, app_fn);
        JS_FreeValue(ctx, w);
    }
    JS_FreeValue(ctx, ins_fn);
}

fn pushStyleWrapperInsideBlockChildren(
    ctx: *JSContext,
    doc: JSValue,
    wrapper_elem: JSValue,
    cmd: []const u8,
    canonical_tag: []const u8,
    selected_opt: (*const std.ArrayListUnmanaged(JSValue))?,
    style_with_css: bool,
) {
    if (!jsIsObj(wrapper_elem)) return;
    const parent = getPropCStr(ctx, wrapper_elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, wrapper_elem, &kids);
    let has_block = false;
    let bi: usize = 0;
    while (bi < kids.items.len) : (bi += 1) {
        if (isBlockNodeForEditing(ctx, kids.items[bi])) {
            has_block = true;
            break;
        }
    }
    if (!has_block) return;
    const ins_p = getPropCStr(ctx, parent, "insertBefore");
    const rem_p = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, ins_p);
    defer JS_FreeValue(ctx, rem_p);
    if (!JS_IsFunction(ctx, ins_p) || !JS_IsFunction(ctx, rem_p)) return;
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (isBlockNodeForEditing(ctx, ch)) {
            let ia: [2]JSValue = [ch, wrapper_elem];
            const ir = unsafe { JS_Call(ctx, ins_p, parent, 2, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            let sub_kids = std.ArrayListUnmanaged(JSValue).empty;
            collectNodeChildren(ctx, ch, &sub_kids);
            let si: usize = 0;
            while (si < sub_kids.items.len) : (si += 1) {
                const sk = sub_kids.items[si];
                if (subtreeContainsAnySelected(ctx, sk, selected_opt)) continue;
                wrapNonBlockOrPushInsideBlock(ctx, doc, ch, sk, cmd, canonical_tag, selected_opt, style_with_css, false);
            }
            freeJSValueList(ctx, &sub_kids);
        }
    }
    const rem_fc = getPropCStr(ctx, wrapper_elem, "firstChild");
    const is_empty = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (is_empty) {
        let ra: [1]JSValue = [wrapper_elem];
        const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
    }
}

fn pushDownStyleAlongPath(
    ctx: *JSContext,
    doc: JSValue,
    top_elem: JSValue,
    target_node: JSValue,
    cmd: []const u8,
    selected_opt: (*const std.ArrayListUnmanaged(JSValue))?,
    style_with_css: bool,
    use_td_line: bool,
) {
    const canonical_tag = commandTagName(cmd);
    if (canonical_tag.len == 0) return;
    let p = JS_DupValue(ctx, target_node);
    while (jsIsObj(p)) {
        const anc = getPropCStr(ctx, p, "parentNode");
        if (!jsIsObj(anc)) {
            JS_FreeValue(ctx, anc);
            break;
        }
        let kids = std.ArrayListUnmanaged(JSValue).empty;
        collectNodeChildren(ctx, anc, &kids);
        let ki: usize = 0;
        while (ki < kids.items.len) : (ki += 1) {
            const ch = kids.items[ki];
            if (jsStrictEq(ch, p)) continue;
            if (subtreeContainsAnySelected(ctx, ch, selected_opt)) continue;
            wrapNonBlockOrPushInsideBlock(ctx, doc, anc, ch, cmd, canonical_tag, selected_opt, style_with_css, use_td_line);
        }
        freeJSValueList(ctx, &kids);
        const done = jsStrictEq(anc, top_elem);
        JS_FreeValue(ctx, p);
        p = anc;
        if (done) break;
    }
    JS_FreeValue(ctx, p);
}

fn nonSpanHasTextDecoForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    if (std.mem.eql(u8, tag, "span")) return false;
    if (!std.mem.eql(u8, cmd, "underline") && !std.mem.eql(u8, cmd, "strikethrough")) return false;
    const needle: []const u8 = if (std.mem.eql(u8, cmd, "underline")) "underline" else "line-through";
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return false;
    const alloc = std.heap.c_allocator;
    const td = getPropCStr(ctx, style_obj, "textDecoration");
    defer JS_FreeValue(ctx, td);
    if (jsToBool(ctx, td)) {
        if (s := valueToLowerSlice(ctx, td, alloc)) {
            defer alloc.free(s);
            if (std.mem.indexOf(u8, s, needle) != null) return true;
        }
    }
    const tdl = getPropCStr(ctx, style_obj, "textDecorationLine");
    defer JS_FreeValue(ctx, tdl);
    if (jsToBool(ctx, tdl)) {
        if (s := valueToLowerSlice(ctx, tdl, alloc)) {
            defer alloc.free(s);
            if (std.mem.indexOf(u8, s, needle) != null) return true;
        }
    }
    return false;
}

fn spanHasOtherTextDecoForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8, alloc: std.mem.Allocator): bool {
    if (!std.mem.eql(u8, tag, "span")) return false;
    if (!std.mem.eql(u8, cmd, "underline") && !std.mem.eql(u8, cmd, "strikethrough")) return false;
    if (s := getElemTextDecoLower(ctx, elem, alloc)) {
        defer alloc.free(s);
        if (std.mem.eql(u8, cmd, "underline")) {
            if (std.mem.indexOf(u8, s, "underline") != null &&
                (std.mem.indexOf(u8, s, "overline") != null || std.mem.indexOf(u8, s, "line-through") != null))
            {
                return true;
            }
        } else {
            if (std.mem.indexOf(u8, s, "line-through") != null &&
                (std.mem.indexOf(u8, s, "overline") != null || std.mem.indexOf(u8, s, "underline") != null))
            {
                return true;
            }
        }
    }
    return false;
}

fn clearTextDecoPropOnElem(ctx: *JSContext, elem: JSValue, cmd: []const u8, alloc: std.mem.Allocator) {
    let has_overline = false;
    let has_underline = false;
    let has_line_through = false;
    if (s := getElemTextDecoLower(ctx, elem, alloc)) {
        has_overline = std.mem.indexOf(u8, s, "overline") != null;
        has_underline = !std.mem.eql(u8, cmd, "underline") && std.mem.indexOf(u8, s, "underline") != null;
        has_line_through = !std.mem.eql(u8, cmd, "strikethrough") && std.mem.indexOf(u8, s, "line-through") != null;
        alloc.free(s);
    }
    let kept: []const u8 = "";
    if (std.mem.eql(u8, cmd, "underline")) {
        if (has_overline && has_line_through) {
            kept = "overline line-through";
        } else if (has_overline) {
            kept = "overline";
        } else if (has_line_through) {
            kept = "line-through";
        }
    } else {
        if (has_underline && has_overline) {
            kept = "underline overline";
        } else if (has_underline) {
            kept = "underline";
        } else if (has_overline) {
            kept = "overline";
        }
    }
    if (kept.len > 0 && isPureTextDecoStyleAttr(ctx, elem, alloc)) {
        const attr_s = std.fmt.allocPrint(alloc, "text-decoration: {s}", .{ kept }) catch "";
        if (attr_s.len > 0) {
            callSetAttribute(ctx, elem, "style", attr_s);
            alloc.free(attr_s);
            return;
        }
    }
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return;
    if (kept.len > 0) {
        unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textDecoration", jsNewString(ctx, kept)); }
    } else {
        unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textDecoration", jsNewString(ctx, "")); }
        unsafe { * = JS_SetPropertyStr(ctx, style_obj, "textDecorationLine", jsNewString(ctx, "")); }
    }
    if (sv := callGetAttributeLower(ctx, elem, "style", alloc)) {
        const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
        alloc.free(sv);
        if (empty_s) callRemoveAttribute(ctx, elem, "style");
    }
}

fn nonSpanHasFontWeightBoldForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    if (std.mem.eql(u8, tag, "span")) return false;
    if (!std.mem.eql(u8, cmd, "bold")) return false;
    const style_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (!jsIsObj(style_obj)) return false;
    const alloc = std.heap.c_allocator;
    const fw = getPropCStr(ctx, style_obj, "fontWeight");
    defer JS_FreeValue(ctx, fw);
    if (jsToBool(ctx, fw)) {
        if (s := valueToLowerSlice(ctx, fw, alloc)) {
            defer alloc.free(s);
            const ts = std.mem.trim(u8, s, " \t\r\n");
            if (std.mem.eql(u8, ts, "bold") || std.mem.eql(u8, ts, "bolder")) return true;
            let fval: f64 = 0.0;
            if (JS_ToFloat64(ctx, &fval, fw) == 0 && fval >= 600.0) return true;
            const pval = std.fmt.parseFloat(f64, ts) catch 0.0;
            if (pval >= 600.0) return true;
        }
    }
    return false;
}

fn clearFontWeightPropOnElem(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator) {
    const style_obj = getPropCStr(ctx, elem, "style");
    if (jsIsObj(style_obj)) {
        unsafe { * = JS_SetPropertyStr(ctx, style_obj, "fontWeight", jsNewString(ctx, "")); }
    }
    JS_FreeValue(ctx, style_obj);
    if (sv := callGetAttributeLower(ctx, elem, "style", alloc)) {
        const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
        alloc.free(sv);
        if (empty_s) callRemoveAttribute(ctx, elem, "style");
    }
}

fn unwrapStyleAncestorForNode(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, selected_opt: (*const std.ArrayListUnmanaged(JSValue))?, style_with_css: bool) {
    if (!jsIsObj(node)) return;
    const alloc = std.heap.c_allocator;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    let unwrapped_any = false;
    let cur = getPropCStr(ctx, node, "parentNode");
    while (jsIsObj(cur)) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const next = getPropCStr(ctx, cur, "parentNode");
        const tag = getNodeTagLower(ctx, cur, alloc);
        const span_other_td = spanHasOtherTextDecoForCmd(ctx, cur, tag, cmd, alloc);
        let matches_tag = !span_other_td && (isStyleTagForCmd(tag, cmd) || isStyleSpanForCmd(ctx, cur, tag, cmd));
        const is_negating = !span_other_td && !matches_tag && isNegatingStyleSpanForCmd(ctx, cur, tag, cmd);
        const is_non_unwrap = !span_other_td && !matches_tag && !is_negating && isNonUnwrappableStyledElem(tag, cmd);
        let is_non_span_td = span_other_td || (!matches_tag && !is_negating && !is_non_unwrap && nonSpanHasTextDecoForCmd(ctx, cur, tag, cmd));
        const is_non_span_fw = !matches_tag && !is_negating && !is_non_unwrap && !is_non_span_td && nonSpanHasFontWeightBoldForCmd(ctx, cur, tag, cmd);
        let force_convert_td = false;
        let is_pure_neg_span = false;
        if (is_negating) {
            is_pure_neg_span = isPureNegatingStyleSpanForCmd(ctx, cur, tag, cmd, alloc);
        }
        if (is_non_span_td && !span_other_td) {
            const is_s_override = std.mem.eql(u8, cmd, "underline") &&
                (std.mem.eql(u8, tag, "s") || std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "del"));
            const is_u_override = std.mem.eql(u8, cmd, "strikethrough") &&
                (std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "ins"));
            if (is_s_override || is_u_override) {
                if (tds_ov := getElemTextDecoLower(ctx, cur, alloc)) {
                    const has_ov_d = std.mem.indexOf(u8, tds_ov, "overline") != null;
                    const has_lt_d = std.mem.indexOf(u8, tds_ov, "line-through") != null;
                    const has_ul_d = std.mem.indexOf(u8, tds_ov, "underline") != null;
                    alloc.free(tds_ov);
                    const no_remaining_deco = if (is_s_override)
                        (!has_lt_d && !has_ov_d)
                    else
                        (!has_ul_d && !has_ov_d);
                    if (no_remaining_deco) {
                        is_non_span_td = false;
                        matches_tag = true;
                        if (elemAttrCount(ctx, cur) == 1 && isPureTextDecoStyleAttr(ctx, cur, alloc)) {
                            force_convert_td = true;
                        }
                    }
                }
            }
        }
        if (tag.len > 0) alloc.free(tag);
        if (is_negating) {
            if (unwrapped_any && is_pure_neg_span && (!jsIsObj(next) || !isNodeStyledForCommand(ctx, next, cmd))) {
                const nfc = getPropCStr(ctx, cur, "firstChild");
                const nlc = getPropCStr(ctx, cur, "lastChild");
                const n_single = jsIsObj(nfc) && jsIsObj(nlc) && jsStrictEq(nfc, nlc);
                JS_FreeValue(ctx, nfc);
                JS_FreeValue(ctx, nlc);
                if (n_single) {
                    unwrapPreservingChildren(ctx, cur);
                    JS_FreeValue(ctx, cur);
                    cur = next;
                    continue;
                }
            }
            JS_FreeValue(ctx, cur);
            JS_FreeValue(ctx, next);
            return;
        }
        if (is_non_span_td) {
            clearTextDecoPropOnElem(ctx, cur, cmd, alloc);
            pushDownStyleAlongPath(ctx, doc, cur, node, cmd, selected_opt, style_with_css, false);
            JS_FreeValue(ctx, cur);
            cur = next;
            continue;
        }
        if (is_non_span_fw) {
            clearFontWeightPropOnElem(ctx, cur, alloc);
            pushDownStyleAlongPath(ctx, doc, cur, node, cmd, selected_opt, style_with_css, false);
            JS_FreeValue(ctx, cur);
            cur = next;
            continue;
        }
        if (is_non_unwrap) {
            // Wrap node in <span style="font-style:normal"> or <span style="font-weight:normal">
            const n_parent = getPropCStr(ctx, node, "parentNode");
            const ce_fn = getPropCStr(ctx, doc, "createElement");
            if (jsIsObj(n_parent) && JS_IsFunction(ctx, ce_fn)) {
                const sp_tag = jsNewString(ctx, "span");
                let ca: [1]JSValue = [sp_tag];
                const sp = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                JS_FreeValue(ctx, sp_tag);
                if (!jsIsException(sp)) {
                    if (std.mem.eql(u8, cmd, "italic")) {
                        callSetAttribute(ctx, sp, "style", "font-style: normal");
                    } else if (std.mem.eql(u8, cmd, "bold")) {
                        callSetAttribute(ctx, sp, "style", "font-weight: normal");
                    }
                    const ins_fn = getPropCStr(ctx, n_parent, "insertBefore");
                    const app_fn = getPropCStr(ctx, sp, "appendChild");
                    if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                        let ia: [2]JSValue = [sp, node];
                        const ir = unsafe { JS_Call(ctx, ins_fn, n_parent, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        let aa: [1]JSValue = [node];
                        const ar = unsafe { JS_Call(ctx, app_fn, sp, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                    }
                    JS_FreeValue(ctx, ins_fn);
                    JS_FreeValue(ctx, app_fn);
                    JS_FreeValue(ctx, sp);
                } else {
                    * = JS_GetException(ctx);
                }
            }
            JS_FreeValue(ctx, n_parent);
            JS_FreeValue(ctx, ce_fn);
            JS_FreeValue(ctx, cur);
            JS_FreeValue(ctx, next);
            return;
        }
        if (matches_tag) {
            const fc = getPropCStr(ctx, cur, "firstChild");
            const lc = getPropCStr(ctx, cur, "lastChild");
            const single_child = jsIsObj(fc) && jsIsObj(lc) && jsStrictEq(fc, lc);
            JS_FreeValue(ctx, fc);
            JS_FreeValue(ctx, lc);
            let can_full_unwrap = single_child;
            if (!can_full_unwrap) {
                if (sel_list := selected_opt) {
                    if (!subtreeHasUnselectedEditableText(ctx, cur, sel_list)) {
                        can_full_unwrap = true;
                    }
                }
            }
            if (can_full_unwrap) {
                unwrapPreservingChildren(ctx, cur);
                unwrapped_any = true;
            } else {
                // Find direct child `branch` of `cur` containing `node`
                let branch = JS_DupValue(ctx, node);
                let is_direct = false;
                while (jsIsObj(branch)) {
                    const bp = getPropCStr(ctx, branch, "parentNode");
                    if (!jsIsObj(bp)) {
                        JS_FreeValue(ctx, bp);
                        break;
                    }
                    if (jsStrictEq(bp, cur)) {
                        is_direct = jsStrictEq(branch, node);
                        JS_FreeValue(ctx, bp);
                        break;
                    }
                    JS_FreeValue(ctx, branch);
                    branch = bp;
                }
                defer JS_FreeValue(ctx, branch);
                const bp_check = getPropCStr(ctx, branch, "parentNode");
                const found_branch = jsIsObj(bp_check) && jsStrictEq(bp_check, cur);
                JS_FreeValue(ctx, bp_check);
                if (found_branch && jsIsObj(next)) {
                    const ce_fn = getPropCStr(ctx, doc, "createElement");
                    const ins_p = getPropCStr(ctx, next, "insertBefore");
                    const rem_p = getPropCStr(ctx, next, "removeChild");
                    const cur_tag = getNodeTagLower(ctx, cur, alloc);
                    const cur_style = callGetAttributeExact(ctx, cur, "style", alloc);
                    const convert_mode = force_convert_td || isPureConvertibleStyleElem(ctx, cur, cur_tag, cmd, style_with_css);
                    const canonical_tag = commandTagName(cmd);
                    const has_preserved_attrs = !force_convert_td && isStyleTagForCmd(cur_tag, cmd) &&
                        !std.mem.eql(u8, cur_tag, "sub") &&
                        !std.mem.eql(u8, cur_tag, "sup") &&
                        elemAttrCount(ctx, cur) > 0 &&
                        canonical_tag.len > 0;
                    if (has_preserved_attrs && JS_IsFunction(ctx, ce_fn) && JS_IsFunction(ctx, ins_p) && JS_IsFunction(ctx, rem_p)) {
                        const sp_tag = jsNewString(ctx, "span");
                        let sca: [1]JSValue = [sp_tag];
                        const sp_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sca[0])) };
                        JS_FreeValue(ctx, sp_tag);
                        if (!jsIsException(sp_el)) {
                            const attrs = getPropCStr(ctx, cur, "attributes");
                            if (jsIsObj(attrs)) {
                                const alen = getPropInt(ctx, attrs, "length", 0);
                                let ai: i32 = 0;
                                while (ai < alen) : (ai += 1) {
                                    const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(ai))) };
                                    if (jsIsObj(attr)) {
                                        const nm = getPropCStr(ctx, attr, "name");
                                        const vl = getPropCStr(ctx, attr, "value");
                                        if (ns := valueToSlice(ctx, nm, alloc)) {
                                            if (vs := valueToSlice(ctx, vl, alloc)) {
                                                callSetAttribute(ctx, sp_el, ns, vs);
                                                alloc.free(vs);
                                            }
                                            alloc.free(ns);
                                        }
                                        JS_FreeValue(ctx, nm);
                                        JS_FreeValue(ctx, vl);
                                    }
                                    JS_FreeValue(ctx, attr);
                                }
                            }
                            JS_FreeValue(ctx, attrs);
                            let ia_sp: [2]JSValue = [sp_el, cur];
                            const ir_sp = unsafe { JS_Call(ctx, ins_p, next, 2, @ptrCast(&ia_sp[0])) };
                            if (jsIsException(ir_sp)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_sp);
                            let all_kids = std.ArrayListUnmanaged(JSValue).empty;
                            collectNodeChildren(ctx, cur, &all_kids);
                            const app_sp = getPropCStr(ctx, sp_el, "appendChild");
                            if (JS_IsFunction(ctx, app_sp)) {
                                let ki: usize = 0;
                                while (ki < all_kids.items.len) : (ki += 1) {
                                    let aa: [1]JSValue = [all_kids.items[ki]];
                                    const ar = unsafe { JS_Call(ctx, app_sp, sp_el, 1, @ptrCast(&aa[0])) };
                                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                }
                            }
                            JS_FreeValue(ctx, app_sp);
                            let ra_cur: [1]JSValue = [cur];
                            const rr_cur = unsafe { JS_Call(ctx, rem_p, next, 1, @ptrCast(&ra_cur[0])) };
                            if (jsIsException(rr_cur)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_cur);
                            let ki2: usize = 0;
                            while (ki2 < all_kids.items.len) : (ki2 += 1) {
                                const ch = all_kids.items[ki2];
                                if (jsStrictEq(ch, branch)) continue;
                                if (subtreeContainsAnySelected(ctx, ch, selected_opt)) continue;
                                wrapNonBlockOrPushInsideBlock(ctx, doc, sp_el, ch, cmd, canonical_tag, selected_opt, style_with_css, false);
                            }
                            freeJSValueList(ctx, &all_kids);
                            JS_FreeValue(ctx, sp_el);
                            if (!is_direct) {
                                pushDownStyleAlongPath(ctx, doc, branch, node, cmd, selected_opt, style_with_css, false);
                            }
                        } else {
                            * = JS_GetException(ctx);
                        }
                    } else if (JS_IsFunction(ctx, ce_fn) && JS_IsFunction(ctx, ins_p) && cur_tag.len > 0) {
                        // Collect preceding siblings of branch inside cur
                        let before_kids = std.ArrayListUnmanaged(JSValue).empty;
                        defer freeJSValueList(ctx, &before_kids);
                        let k = getPropCStr(ctx, cur, "firstChild");
                        while (jsIsObj(k) && !jsStrictEq(k, branch)) {
                            before_kids.append(alloc, JS_DupValue(ctx, k)) catch {};
                            const nk = getPropCStr(ctx, k, "nextSibling");
                            JS_FreeValue(ctx, k);
                            k = nk;
                        }
                        JS_FreeValue(ctx, k);
                        if (before_kids.items.len > 0) {
                            let keep_u_left = false;
                            if (style_with_css && std.mem.eql(u8, cmd, "underline") && std.mem.eql(u8, cur_tag, "u") && elemAttrCount(ctx, cur) == 0) {
                                const cur_lc_u = getPropCStr(ctx, cur, "lastChild");
                                const cur_prev_u = getPropCStr(ctx, cur, "previousSibling");
                                const cur_next_u = getPropCStr(ctx, cur, "nextSibling");
                                if (jsIsObj(cur_lc_u) && jsStrictEq(cur_lc_u, branch) && jsIsObj(cur_prev_u) && jsIsObj(cur_next_u) && getPropInt(ctx, cur_next_u, "nodeType", 0) == 3) {
                                    keep_u_left = true;
                                }
                                JS_FreeValue(ctx, cur_lc_u);
                                JS_FreeValue(ctx, cur_prev_u);
                                JS_FreeValue(ctx, cur_next_u);
                            }
                            let left_clone = jsUndefined();
                            if (convert_mode && canonical_tag.len > 0 && !keep_u_left) {
                                left_clone = createStyleWrapperForCmd(ctx, doc, cmd, canonical_tag, style_with_css);
                            } else {
                                const tj = jsNewString(ctx, cur_tag);
                                let ca: [1]JSValue = [tj];
                                left_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                                JS_FreeValue(ctx, tj);
                                if (!jsIsException(left_clone)) {
                                    if (cs := cur_style) {
                                        if (cs.len > 0) callSetAttribute(ctx, left_clone, "style", cs);
                                    }
                                }
                            }
                            if (jsIsObj(left_clone) && !jsIsException(left_clone)) {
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
                                flattenSameSubSupChildren(ctx, left_clone, cur_tag, alloc);
                                JS_FreeValue(ctx, left_clone);
                            } else if (jsIsException(left_clone)) {
                                * = JS_GetException(ctx);
                            }
                        }
                        // Move branch before cur
                        let ia2: [2]JSValue = [branch, cur];
                        const ir2 = unsafe { JS_Call(ctx, ins_p, next, 2, @ptrCast(&ia2[0])) };
                        if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                        // If cur now has no children, remove cur; otherwise convert cur if needed
                        const rem_fc = getPropCStr(ctx, cur, "firstChild");
                        const is_empty = !jsIsObj(rem_fc);
                        JS_FreeValue(ctx, rem_fc);
                        if (is_empty && JS_IsFunction(ctx, rem_p)) {
                            let ra: [1]JSValue = [cur];
                            const rr = unsafe { JS_Call(ctx, rem_p, next, 1, @ptrCast(&ra[0])) };
                            if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                        } else if (!is_empty && convert_mode && canonical_tag.len > 0 && JS_IsFunction(ctx, rem_p)) {
                            const right_repl = createStyleWrapperForCmd(ctx, doc, cmd, canonical_tag, style_with_css);
                            if (jsIsObj(right_repl)) {
                                const app_r = getPropCStr(ctx, right_repl, "appendChild");
                                if (JS_IsFunction(ctx, app_r)) {
                                    let rk = getPropCStr(ctx, cur, "firstChild");
                                    while (jsIsObj(rk)) {
                                        const nrk = getPropCStr(ctx, rk, "nextSibling");
                                        let aa: [1]JSValue = [rk];
                                        const ar = unsafe { JS_Call(ctx, app_r, right_repl, 1, @ptrCast(&aa[0])) };
                                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                        JS_FreeValue(ctx, rk);
                                        rk = nrk;
                                    }
                                    JS_FreeValue(ctx, rk);
                                }
                                JS_FreeValue(ctx, app_r);
                                let ia3: [2]JSValue = [right_repl, cur];
                                const ir3 = unsafe { JS_Call(ctx, ins_p, next, 2, @ptrCast(&ia3[0])) };
                                if (jsIsException(ir3)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir3);
                                let ra2: [1]JSValue = [cur];
                                const rr2 = unsafe { JS_Call(ctx, rem_p, next, 1, @ptrCast(&ra2[0])) };
                                if (jsIsException(rr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr2);
                                if (isBlockNodeForEditing(ctx, branch)) {
                                    pushStyleWrapperInsideBlockChildren(ctx, doc, right_repl, cmd, canonical_tag, selected_opt, style_with_css);
                                }
                                JS_FreeValue(ctx, right_repl);
                            }
                        } else if (!is_empty) {
                            flattenSameSubSupChildren(ctx, cur, cur_tag, alloc);
                            if (canonical_tag.len > 0 && isBlockNodeForEditing(ctx, branch)) {
                                pushStyleWrapperInsideBlockChildren(ctx, doc, cur, cmd, canonical_tag, selected_opt, style_with_css);
                            }
                        }
                        if (!is_direct) {
                            const push_cmd: []const u8 = if (std.mem.eql(u8, cur_tag, "sub"))
                                "subscript"
                            else if (std.mem.eql(u8, cur_tag, "sup"))
                                "superscript"
                            else
                                cmd;
                            const use_td_line = style_with_css && std.mem.eql(u8, cmd, "strikethrough") && std.mem.eql(u8, cur_tag, "s");
                            pushDownStyleAlongPath(ctx, doc, branch, node, push_cmd, selected_opt, style_with_css, use_td_line);
                        }
                    }
                    if (cs := cur_style) alloc.free(cs);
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
        const host = getEditingHost(ctx, sc);
        defer JS_FreeValue(ctx, host);
        let anc = getPropCStr(ctx, sc, "parentNode");
        while (jsIsObj(anc)) {
            if (jsIsObj(host) && jsStrictEq(anc, host)) break;
            if (getPropInt(ctx, anc, "nodeType", 0) == 1) {
                const tag = getNodeTagLower(ctx, anc, alloc);
                const is_a = std.mem.eql(u8, tag, "a");
                if (tag.len > 0) alloc.free(tag);
                if (is_a) {
                    if (existing_href := callGetAttributeExact(ctx, anc, "href", alloc)) {
                        alloc.free(existing_href);
                        callSetAttribute(ctx, anc, "href", href_val);
                        mergeAdjacentAnchors(ctx, anc, href_val);
                        JS_FreeValue(ctx, anc);
                        return true;
                    }
                    // <a name="..."> without href: replace with <span name="..."> preserving children
                    const anc_parent = getPropCStr(ctx, anc, "parentNode");
                    if (jsIsObj(anc_parent)) {
                        const sp_tag = jsNewString(ctx, "span");
                        let sca: [1]JSValue = [sp_tag];
                        const sp = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sca[0])) };
                        JS_FreeValue(ctx, sp_tag);
                        if (!jsIsException(sp)) {
                            if (nm := callGetAttributeExact(ctx, anc, "name", alloc)) {
                                callSetAttribute(ctx, sp, "name", nm);
                                alloc.free(nm);
                            }
                            if (id_v := callGetAttributeExact(ctx, anc, "id", alloc)) {
                                callSetAttribute(ctx, sp, "id", id_v);
                                alloc.free(id_v);
                            }
                            if (st_v := callGetAttributeExact(ctx, anc, "style", alloc)) {
                                callSetAttribute(ctx, sp, "style", st_v);
                                alloc.free(st_v);
                            }
                            const ins_ap = getPropCStr(ctx, anc_parent, "insertBefore");
                            const rem_ap = getPropCStr(ctx, anc_parent, "removeChild");
                            const app_sp = getPropCStr(ctx, sp, "appendChild");
                            if (JS_IsFunction(ctx, ins_ap) && JS_IsFunction(ctx, app_sp)) {
                                let ia: [2]JSValue = [sp, anc];
                                const ir = unsafe { JS_Call(ctx, ins_ap, anc_parent, 2, @ptrCast(&ia[0])) };
                                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                while (true) {
                                    const afc = getPropCStr(ctx, anc, "firstChild");
                                    if (!jsIsObj(afc)) {
                                        JS_FreeValue(ctx, afc);
                                        break;
                                    }
                                    let aa: [1]JSValue = [afc];
                                    const ar = unsafe { JS_Call(ctx, app_sp, sp, 1, @ptrCast(&aa[0])) };
                                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                    JS_FreeValue(ctx, afc);
                                }
                                if (JS_IsFunction(ctx, rem_ap)) {
                                    let ra: [1]JSValue = [anc];
                                    const rr = unsafe { JS_Call(ctx, rem_ap, anc_parent, 1, @ptrCast(&ra[0])) };
                                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                                }
                            }
                            JS_FreeValue(ctx, ins_ap);
                            JS_FreeValue(ctx, rem_ap);
                            JS_FreeValue(ctx, app_sp);
                            JS_FreeValue(ctx, sp);
                        } else {
                            * = JS_GetException(ctx);
                        }
                    }
                    JS_FreeValue(ctx, anc_parent);
                    JS_FreeValue(ctx, anc);
                    anc = jsNull();
                    break;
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
            mergeAdjacentAnchors(ctx, a_elem, href_val);
            if (jsIsObj(fc)) {
                setRangeEndpoints(ctx, range, fc, 0, fc, @as(i32, @intCast(selected.len)));
            }
            return true;
        }
    }

    // Case B: Element container selecting direct children (e.g. {<img ...>} or {<a ...>...</a>})
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        let kids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, sc, &kids);
        const u_so = @as(usize, @intCast(if (so < 0) @as(i32, 0) else so));
        const u_eo = @min(@as(usize, @intCast(eo)), kids.items.len);
        if (u_eo == u_so + 1 && getPropInt(ctx, kids.items[u_so], "nodeType", 0) == 1) {
            const stag = getNodeTagLower(ctx, kids.items[u_so], alloc);
            const is_single_a = std.mem.eql(u8, stag, "a");
            if (stag.len > 0) alloc.free(stag);
            if (is_single_a) {
                callSetAttribute(ctx, kids.items[u_so], "href", href_val);
                mergeAdjacentAnchors(ctx, kids.items[u_so], href_val);
                return true;
            }
        }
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
                        mergeAdjacentAnchors(ctx, a_elem, href_val);
                        return true;
                    }
                } else {
                    * = JS_GetException(ctx);
                }
            }
        }
    }

    // Case C: Multi-node range -> wrap editable text nodes (and standalone <br> in empty blocks)
    const host_c = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host_c);

    // Check if sc/ec spans an empty block containing only <br> (e.g. <p>[foo<p><br><p>bar])
    if (jsIsObj(host_c)) {
        const sc_blk = getPropCStr(ctx, sc, "parentNode");
        const ec_blk = getPropCStr(ctx, ec, "parentNode");
        if (jsIsObj(sc_blk) && jsIsObj(ec_blk) && !jsStrictEq(sc_blk, ec_blk)) {
            let sib = getPropCStr(ctx, sc_blk, "nextSibling");
            while (jsIsObj(sib) && !jsStrictEq(sib, ec_blk)) {
                if (getPropInt(ctx, sib, "nodeType", 0) == 1 && isNodeEditable(ctx, sib)) {
                    const fc = getPropCStr(ctx, sib, "firstChild");
                    const lc = getPropCStr(ctx, sib, "lastChild");
                    if (jsIsObj(fc) && jsIsObj(lc) && jsStrictEq(fc, lc) && getPropInt(ctx, fc, "nodeType", 0) == 1) {
                        const ftag = getNodeTagLower(ctx, fc, alloc);
                        const is_br = std.mem.eql(u8, ftag, "br");
                        if (ftag.len > 0) alloc.free(ftag);
                        if (is_br) {
                            const a_tag = jsNewString(ctx, "a");
                            let ca: [1]JSValue = [a_tag];
                            const a_elem = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                            JS_FreeValue(ctx, a_tag);
                            if (!jsIsException(a_elem)) {
                                callSetAttribute(ctx, a_elem, "href", href_val);
                                const ins_fn = getPropCStr(ctx, sib, "insertBefore");
                                const app_fn = getPropCStr(ctx, a_elem, "appendChild");
                                if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                                    let ia: [2]JSValue = [a_elem, fc];
                                    const ir = unsafe { JS_Call(ctx, ins_fn, sib, 2, @ptrCast(&ia[0])) };
                                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                    let aa: [1]JSValue = [fc];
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
                    JS_FreeValue(ctx, fc);
                    JS_FreeValue(ctx, lc);
                }
                const nsib = getPropCStr(ctx, sib, "nextSibling");
                JS_FreeValue(ctx, sib);
                sib = nsib;
            }
            JS_FreeValue(ctx, sib);
        }
        JS_FreeValue(ctx, sc_blk);
        JS_FreeValue(ctx, ec_blk);
    }

    let texts = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    let i: usize = 0;
    while (i < texts.items.len) : (i += 1) {
        const t = texts.items[i];
        if (!isNodeEditable(ctx, t)) continue;
        if (isInvisibleWhitespaceTextNode(ctx, t)) continue;

        // Check if any ancestor up to host is already an <a>
        let found_a = jsNull();
        let anc = getPropCStr(ctx, t, "parentNode");
        while (jsIsObj(anc)) {
            if (jsIsObj(host_c) && jsStrictEq(anc, host_c)) break;
            if (getPropInt(ctx, anc, "nodeType", 0) == 1) {
                const atag = getNodeTagLower(ctx, anc, alloc);
                const is_a = std.mem.eql(u8, atag, "a");
                if (atag.len > 0) alloc.free(atag);
                if (is_a) {
                    found_a = JS_DupValue(ctx, anc);
                    break;
                }
            }
            const next_a = getPropCStr(ctx, anc, "parentNode");
            JS_FreeValue(ctx, anc);
            anc = next_a;
        }
        JS_FreeValue(ctx, anc);
        if (jsIsObj(found_a)) {
            callSetAttribute(ctx, found_a, "href", href_val);
            mergeAdjacentAnchors(ctx, found_a, href_val);
            JS_FreeValue(ctx, found_a);
            continue;
        }

        const sel_t = splitTextNodeBoundary(ctx, doc, t, sc, so, ec, eo);
        defer JS_FreeValue(ctx, sel_t);
        const was_split = !jsStrictEq(sel_t, t);

        // If sel_t is sole child of a plain <span> and not split, wrap the <span>
        let wrap_target = JS_DupValue(ctx, sel_t);
        const t_parent = getPropCStr(ctx, sel_t, "parentNode");
        if (!was_split && jsIsObj(t_parent) && (!jsIsObj(host_c) || !jsStrictEq(t_parent, host_c))) {
            const ptag = getNodeTagLower(ctx, t_parent, alloc);
            const is_span = std.mem.eql(u8, ptag, "span");
            if (ptag.len > 0) alloc.free(ptag);
            if (is_span) {
                const pfc = getPropCStr(ctx, t_parent, "firstChild");
                const plc = getPropCStr(ctx, t_parent, "lastChild");
                const sole = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, plc);
                JS_FreeValue(ctx, pfc);
                JS_FreeValue(ctx, plc);
                if (sole) {
                    JS_FreeValue(ctx, wrap_target);
                    wrap_target = JS_DupValue(ctx, t_parent);
                }
            }
        }
        JS_FreeValue(ctx, t_parent);
        defer JS_FreeValue(ctx, wrap_target);

        const wt_parent = getPropCStr(ctx, wrap_target, "parentNode");
        if (jsIsObj(wt_parent)) {
            const a_tag = jsNewString(ctx, "a");
            let ca: [1]JSValue = [a_tag];
            const a_elem = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
            JS_FreeValue(ctx, a_tag);
            if (!jsIsException(a_elem)) {
                callSetAttribute(ctx, a_elem, "href", href_val);
                const ins_fn = getPropCStr(ctx, wt_parent, "insertBefore");
                const app_fn = getPropCStr(ctx, a_elem, "appendChild");
                if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                    let ia: [2]JSValue = [a_elem, wrap_target];
                    const ir = unsafe { JS_Call(ctx, ins_fn, wt_parent, 2, @ptrCast(&ia[0])) };
                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                    let aa: [1]JSValue = [wrap_target];
                    const ar = unsafe { JS_Call(ctx, app_fn, a_elem, 1, @ptrCast(&aa[0])) };
                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                }
                JS_FreeValue(ctx, ins_fn);
                JS_FreeValue(ctx, app_fn);
                mergeAdjacentAnchors(ctx, a_elem, href_val);
                JS_FreeValue(ctx, a_elem);
            } else {
                * = JS_GetException(ctx);
            }
        }
        JS_FreeValue(ctx, wt_parent);
    }
    return true;
}

fn fbIsTableStructTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr");
}

fn fbIsCellOrLiTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "li");
}

fn fbCollectCellsRecursive(ctx: *JSContext, node: JSValue, out: *std.ArrayListUnmanaged(JSValue), alloc: std.mem.Allocator) {
    if (!jsIsObj(node)) return;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_cell = std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th");
    const is_tbl = fbIsTableStructTag(tag);
    if (tag.len > 0) alloc.free(tag);
    if (is_cell) {
        out.append(alloc, JS_DupValue(ctx, node)) catch {};
        return;
    }
    if (!is_tbl) return;
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, node, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        fbCollectCellsRecursive(ctx, kids.items[i], out, alloc);
    }
}

fn fbNodeHasVisibleContent(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) {
        const nv = getPropCStr(ctx, node, "nodeValue");
        defer JS_FreeValue(ctx, nv);
        if (s := valueToSlice(ctx, nv, alloc)) {
            defer alloc.free(s);
            return !isAllAsciiWhitespace(s);
        }
        return false;
    }
    if (nt != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_void = std.mem.eql(u8, tag, "br") || std.mem.eql(u8, tag, "img") || std.mem.eql(u8, tag, "hr") || std.mem.eql(u8, tag, "input");
    if (tag.len > 0) alloc.free(tag);
    if (is_void) return true;
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, node, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        if (fbNodeHasVisibleContent(ctx, kids.items[i], alloc)) return true;
    }
    return false;
}

fn fbCreateElem(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, tag_name: []const u8): JSValue {
    const tj = jsNewString(ctx, tag_name);
    let ca: [1]JSValue = [tj];
    const el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, tj);
    if (jsIsException(el)) {
        * = JS_GetException(ctx);
        return jsNull();
    }
    return el;
}

fn fbInsertBefore(ctx: *JSContext, parent: JSValue, child: JSValue, ref_node: JSValue) {
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    defer JS_FreeValue(ctx, ins_fn);
    if (!JS_IsFunction(ctx, ins_fn)) return;
    let ia: [2]JSValue = [child, ref_node];
    const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
}

fn fbMoveAllChildren(ctx: *JSContext, src: JSValue, dst: JSValue) {
    const app_fn = getPropCStr(ctx, dst, "appendChild");
    defer JS_FreeValue(ctx, app_fn);
    if (!JS_IsFunction(ctx, app_fn)) return;
    while (true) {
        const fc = getPropCStr(ctx, src, "firstChild");
        if (!jsIsObj(fc)) {
            JS_FreeValue(ctx, fc);
            break;
        }
        let aa: [1]JSValue = [fc];
        const ar = unsafe { JS_Call(ctx, app_fn, dst, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, fc);
    }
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

    // Special case: selection directly selects table / tbody / tr / td children
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        let sc_kids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &sc_kids);
        collectNodeChildren(ctx, sc, &sc_kids);
        const s_idx: usize = @intCast(if (so < 0) @as(i32, 0) else so);
        const e_idx: usize = @min(@as(usize, @intCast(eo)), sc_kids.items.len);
        if (s_idx < e_idx) {
            let cells = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &cells);
            let k: usize = s_idx;
            while (k < e_idx) : (k += 1) {
                fbCollectCellsRecursive(ctx, sc_kids.items[k], &cells, alloc);
            }
            if (cells.items.len > 0) {
                let ci: usize = 0;
                while (ci < cells.items.len) : (ci += 1) {
                    const cell = cells.items[ci];
                    const nb = fbCreateElem(ctx, doc, ce_fn, target);
                    if (jsIsObj(nb)) {
                        fbMoveAllChildren(ctx, cell, nb);
                        delAppendChild(ctx, cell, nb);
                        JS_FreeValue(ctx, nb);
                    }
                }
                setRangeEndpoints(ctx, range, sc, so, ec, eo);
                return true;
            }
        }
    }

    // Look for an existing formattable block ancestor or td/th/li container strictly inside editing host
    const nt = getPropInt(ctx, sc, "nodeType", 0);
    let cur = if (nt == 1) JS_DupValue(ctx, sc) else getPropCStr(ctx, sc, "parentNode");
    let existing_block = jsNull();
    let local_container = jsNull();
    let direct_block_span = jsNull();
    while (jsIsObj(cur)) {
        if (jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) != 1) break;
        const tag = getNodeTagLower(ctx, cur, alloc);
        const is_fb = isFormattableBlockTag(tag);
        const is_cell_li = fbIsCellOrLiTag(tag);
        if (tag.len > 0) alloc.free(tag);
        if (is_fb) {
            existing_block = JS_DupValue(ctx, cur);
            break;
        }
        if (is_cell_li) {
            local_container = JS_DupValue(ctx, cur);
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
    defer JS_FreeValue(ctx, local_container);
    defer JS_FreeValue(ctx, direct_block_span);

    if (jsIsObj(existing_block)) {
        const parent = getPropCStr(ctx, existing_block, "parentNode");
        defer JS_FreeValue(ctx, parent);
        if (!jsIsObj(parent)) return false;

        // Special case: converting <dt>/<dd> inside <dl> to a non-dt/dd block splits <dl>
        const eb_tag = getNodeTagLower(ctx, existing_block, alloc);
        const is_dt_dd = std.mem.eql(u8, eb_tag, "dt") || std.mem.eql(u8, eb_tag, "dd");
        if (eb_tag.len > 0) alloc.free(eb_tag);
        const target_is_dt_dd = std.mem.eql(u8, target, "dt") || std.mem.eql(u8, target, "dd");
        if (is_dt_dd && !target_is_dt_dd) {
            const p_tag = getNodeTagLower(ctx, parent, alloc);
            const parent_is_dl = std.mem.eql(u8, p_tag, "dl");
            if (p_tag.len > 0) alloc.free(p_tag);
            if (parent_is_dl) {
                const dl_parent = getPropCStr(ctx, parent, "parentNode");
                defer JS_FreeValue(ctx, dl_parent);
                if (jsIsObj(dl_parent)) {
                    let dl_kids = std.ArrayListUnmanaged(JSValue).empty;
                    defer freeJSValueList(ctx, &dl_kids);
                    collectNodeChildren(ctx, parent, &dl_kids);
                    const si_dl = findDirectChildIndexForJustify(ctx, parent, dl_kids.items, existing_block);
                    let ei_dl = findDirectChildIndexForJustify(ctx, parent, dl_kids.items, ec);
                    if (ei_dl < 0) ei_dl = si_dl;
                    if (si_dl >= 0) {
                        const lo_dl: usize = @intCast(if (ei_dl < si_dl) ei_dl else si_dl);
                        const hi_dl: usize = @intCast(if (ei_dl > si_dl) ei_dl else si_dl);
                        let new_sc = sc;
                        let new_ec = ec;
                        let converted = std.ArrayListUnmanaged(JSValue).empty;
                        defer freeJSValueList(ctx, &converted);
                        let k_dl: usize = lo_dl;
                        while (k_dl <= hi_dl) : (k_dl += 1) {
                            const item = dl_kids.items[k_dl];
                            const nb = fbCreateElem(ctx, doc, ce_fn, target);
                            if (jsIsObj(nb)) {
                                if (st_attr := callGetAttributeLower(ctx, item, "style", alloc)) {
                                    if (st_attr.len > 0) callSetAttribute(ctx, nb, "style", st_attr);
                                    alloc.free(st_attr);
                                }
                                fbMoveAllChildren(ctx, item, nb);
                                delRemoveChild(ctx, parent, item);
                                if (jsStrictEq(sc, item)) new_sc = nb;
                                if (jsStrictEq(ec, item)) new_ec = nb;
                                converted.append(alloc, nb) catch JS_FreeValue(ctx, nb);
                            }
                        }
                        if (lo_dl == 0) {
                            let j_dl: usize = 0;
                            while (j_dl < converted.items.len) : (j_dl += 1) {
                                fbInsertBefore(ctx, dl_parent, converted.items[j_dl], parent);
                            }
                        } else {
                            const dl_next = getPropCStr(ctx, parent, "nextSibling");
                            defer JS_FreeValue(ctx, dl_next);
                            let j_dl: usize = 0;
                            while (j_dl < converted.items.len) : (j_dl += 1) {
                                fbInsertBefore(ctx, dl_parent, converted.items[j_dl], dl_next);
                            }
                            if (hi_dl + 1 < dl_kids.items.len) {
                                const tail_dl = fbCreateElem(ctx, doc, ce_fn, "dl");
                                if (jsIsObj(tail_dl)) {
                                    let t_dl: usize = hi_dl + 1;
                                    while (t_dl < dl_kids.items.len) : (t_dl += 1) {
                                        delAppendChild(ctx, tail_dl, dl_kids.items[t_dl]);
                                    }
                                    fbInsertBefore(ctx, dl_parent, tail_dl, dl_next);
                                    JS_FreeValue(ctx, tail_dl);
                                }
                            }
                        }
                        const rem_fc = getPropCStr(ctx, parent, "firstChild");
                        const dl_empty = !jsIsObj(rem_fc);
                        JS_FreeValue(ctx, rem_fc);
                        if (dl_empty) delRemoveChild(ctx, dl_parent, parent);
                        setRangeEndpoints(ctx, range, new_sc, so, new_ec, eo);
                        return true;
                    }
                }
            }
        }

        // Check if selection spans multiple sibling formattable blocks under parent
        if (!jsStrictEq(sc, ec)) {
            let p_kids = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &p_kids);
            collectNodeChildren(ctx, parent, &p_kids);
            const si_mb = findDirectChildIndexForJustify(ctx, parent, p_kids.items, existing_block);
            const ei_mb = findDirectChildIndexForJustify(ctx, parent, p_kids.items, ec);
            if (si_mb >= 0 && ei_mb >= 0 && si_mb != ei_mb) {
                const lo_mb: usize = @intCast(if (ei_mb < si_mb) ei_mb else si_mb);
                const hi_mb: usize = @intCast(if (ei_mb > si_mb) ei_mb else si_mb);
                let all_fb_mb = true;
                let ci_mb: usize = lo_mb;
                while (ci_mb <= hi_mb) : (ci_mb += 1) {
                    const item_c = p_kids.items[ci_mb];
                    if (getPropInt(ctx, item_c, "nodeType", 0) != 1) {
                        all_fb_mb = false;
                        break;
                    }
                    const ct_mb = getNodeTagLower(ctx, item_c, alloc);
                    const is_fb_c = isFormattableBlockTag(ct_mb);
                    if (ct_mb.len > 0) alloc.free(ct_mb);
                    if (!is_fb_c) {
                        all_fb_mb = false;
                        break;
                    }
                }
                if (all_fb_mb) {
                    let new_sc_mb = sc;
                    let new_ec_mb = ec;
                    let created_dl = false;
                    if (target_is_dt_dd) {
                        const pt_mb = getNodeTagLower(ctx, parent, alloc);
                        const p_is_dl_mb = std.mem.eql(u8, pt_mb, "dl");
                        if (pt_mb.len > 0) alloc.free(pt_mb);
                        created_dl = !p_is_dl_mb;
                    }
                    let dl_wrap = if (created_dl) fbCreateElem(ctx, doc, ce_fn, "dl") else jsNull();
                    defer JS_FreeValue(ctx, dl_wrap);
                    if (created_dl && jsIsObj(dl_wrap)) {
                        fbInsertBefore(ctx, parent, dl_wrap, p_kids.items[lo_mb]);
                    }
                    let k_mb: usize = lo_mb;
                    while (k_mb <= hi_mb) : (k_mb += 1) {
                        const item_m = p_kids.items[k_mb];
                        const nb_m = fbCreateElem(ctx, doc, ce_fn, target);
                        if (!jsIsObj(nb_m)) continue;
                        if (st_attr := callGetAttributeLower(ctx, item_m, "style", alloc)) {
                            if (st_attr.len > 0) callSetAttribute(ctx, nb_m, "style", st_attr);
                            alloc.free(st_attr);
                        }
                        if (created_dl && jsIsObj(dl_wrap)) {
                            delAppendChild(ctx, dl_wrap, nb_m);
                        } else {
                            fbInsertBefore(ctx, parent, nb_m, item_m);
                        }
                        fbMoveAllChildren(ctx, item_m, nb_m);
                        delRemoveChild(ctx, parent, item_m);
                        if (jsStrictEq(sc, item_m)) new_sc_mb = nb_m;
                        if (jsStrictEq(ec, item_m)) new_ec_mb = nb_m;
                        JS_FreeValue(ctx, nb_m);
                    }
                    setRangeEndpoints(ctx, range, new_sc_mb, so, new_ec_mb, eo);
                    return true;
                }
            }
        }

        // Special case: selection covers a strict subset of <br>-separated lines inside existing_block
        if (!target_is_dt_dd && !jsStrictEq(sc, existing_block) && !jsStrictEq(ec, existing_block)) {
            let eb_kids = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &eb_kids);
            collectNodeChildren(ctx, existing_block, &eb_kids);
            let br_count: usize = 0;
            let bki: usize = 0;
            while (bki < eb_kids.items.len) : (bki += 1) {
                const kt = getNodeTagLower(ctx, eb_kids.items[bki], alloc);
                const is_br_k = std.mem.eql(u8, kt, "br");
                if (kt.len > 0) alloc.free(kt);
                if (is_br_k) br_count += 1;
            }
            if (br_count > 0) {
                const si_br = findDirectChildIndexForJustify(ctx, existing_block, eb_kids.items, sc);
                const ei_br = findDirectChildIndexForJustify(ctx, existing_block, eb_kids.items, ec);
                if (si_br >= 0 && ei_br >= 0) {
                    let lo_br: usize = @intCast(if (ei_br < si_br) ei_br else si_br);
                    let hi_br: usize = @intCast(if (ei_br > si_br) ei_br else si_br);
                    while (lo_br > 0) {
                        const kt_l = getNodeTagLower(ctx, eb_kids.items[lo_br - 1], alloc);
                        const is_br_l = std.mem.eql(u8, kt_l, "br");
                        if (kt_l.len > 0) alloc.free(kt_l);
                        if (is_br_l) break;
                        lo_br -= 1;
                    }
                    while (hi_br + 1 < eb_kids.items.len) {
                        const kt_r = getNodeTagLower(ctx, eb_kids.items[hi_br + 1], alloc);
                        const is_br_r = std.mem.eql(u8, kt_r, "br");
                        if (kt_r.len > 0) alloc.free(kt_r);
                        if (is_br_r) break;
                        hi_br += 1;
                    }
                    if (lo_br > 0 || hi_br + 1 < eb_kids.items.len) {
                        const orig_tag = getNodeTagLower(ctx, existing_block, alloc);
                        defer if (orig_tag.len > 0) alloc.free(orig_tag);
                        const orig_style = callGetAttributeLower(ctx, existing_block, "style", alloc);
                        defer if (orig_style != null) alloc.free(orig_style.?);
                        const mid_blk = fbCreateElem(ctx, doc, ce_fn, target);
                        if (jsIsObj(mid_blk) && orig_tag.len > 0) {
                            defer JS_FreeValue(ctx, mid_blk);
                            if (st_a := orig_style) {
                                if (st_a.len > 0) callSetAttribute(ctx, mid_blk, "style", st_a);
                            }
                            if (lo_br > 0) {
                                const head_blk = fbCreateElem(ctx, doc, ce_fn, orig_tag);
                                if (jsIsObj(head_blk)) {
                                    if (st_a := orig_style) {
                                        if (st_a.len > 0) callSetAttribute(ctx, head_blk, "style", st_a);
                                    }
                                    let hk: usize = 0;
                                    while (hk + 1 < lo_br) : (hk += 1) {
                                        delAppendChild(ctx, head_blk, eb_kids.items[hk]);
                                    }
                                    fbInsertBefore(ctx, parent, head_blk, existing_block);
                                    JS_FreeValue(ctx, head_blk);
                                }
                            }
                            let mk: usize = lo_br;
                            while (mk <= hi_br) : (mk += 1) {
                                delAppendChild(ctx, mid_blk, eb_kids.items[mk]);
                            }
                            fbInsertBefore(ctx, parent, mid_blk, existing_block);
                            if (hi_br + 1 < eb_kids.items.len) {
                                const tail_blk = fbCreateElem(ctx, doc, ce_fn, orig_tag);
                                if (jsIsObj(tail_blk)) {
                                    if (st_a := orig_style) {
                                        if (st_a.len > 0) callSetAttribute(ctx, tail_blk, "style", st_a);
                                    }
                                    let tk: usize = hi_br + 2;
                                    while (tk < eb_kids.items.len) : (tk += 1) {
                                        delAppendChild(ctx, tail_blk, eb_kids.items[tk]);
                                    }
                                    fbInsertBefore(ctx, parent, tail_blk, existing_block);
                                    JS_FreeValue(ctx, tail_blk);
                                }
                            }
                            delRemoveChild(ctx, parent, existing_block);
                            setRangeEndpoints(ctx, range, sc, so, ec, eo);
                            return true;
                        }
                    }
                }
            }
        }

        const new_blk = fbCreateElem(ctx, doc, ce_fn, target);
        if (!jsIsObj(new_blk)) return false;
        defer JS_FreeValue(ctx, new_blk);
        // Preserve style attribute if present
        if (st_attr := callGetAttributeLower(ctx, existing_block, "style", alloc)) {
            if (st_attr.len > 0) callSetAttribute(ctx, new_blk, "style", st_attr);
            alloc.free(st_attr);
        }
        let wrap_node = JS_DupValue(ctx, new_blk);
        if (target_is_dt_dd) {
            const pt_dl = getNodeTagLower(ctx, parent, alloc);
            const p_is_dl = std.mem.eql(u8, pt_dl, "dl");
            if (pt_dl.len > 0) alloc.free(pt_dl);
            if (!p_is_dl) {
                const dl_el = fbCreateElem(ctx, doc, ce_fn, "dl");
                if (jsIsObj(dl_el)) {
                    delAppendChild(ctx, dl_el, new_blk);
                    JS_FreeValue(ctx, wrap_node);
                    wrap_node = dl_el;
                }
            }
        }
        fbInsertBefore(ctx, parent, wrap_node, existing_block);
        JS_FreeValue(ctx, wrap_node);
        fbMoveAllChildren(ctx, existing_block, new_blk);
        delRemoveChild(ctx, parent, existing_block);
        const new_sc = if (jsStrictEq(sc, existing_block)) new_blk else sc;
        const new_ec = if (jsStrictEq(ec, existing_block)) new_blk else ec;
        setRangeEndpoints(ctx, range, new_sc, so, new_ec, eo);
        return true;
    }

    if (jsIsObj(direct_block_span)) {
        const new_blk = fbCreateElem(ctx, doc, ce_fn, target);
        if (!jsIsObj(new_blk)) return false;
        defer JS_FreeValue(ctx, new_blk);
        fbInsertBefore(ctx, host, new_blk, direct_block_span);
        delAppendChild(ctx, new_blk, direct_block_span);
        if (jsStrictEq(sc, host) && jsStrictEq(ec, host)) {
            setRangeEndpoints(ctx, range, new_blk, 0, new_blk, 1);
        } else {
            setRangeEndpoints(ctx, range, sc, so, ec, eo);
        }
        return true;
    }

    // Wrap direct children of container (local td/th/li or editing host)
    const container = if (jsIsObj(local_container)) local_container else host;
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);
    if (kids.items.len == 0) return false;

    let start_idx: usize = 0;
    let end_idx: usize = kids.items.len;
    if (jsStrictEq(sc, container) && jsStrictEq(ec, container)) {
        if (eo > so) {
            start_idx = @as(usize, @intCast(if (so < 0) @as(i32, 0) else so));
            end_idx = @min(@as(usize, @intCast(eo)), kids.items.len);
        } else {
            // Collapsed cursor directly in container: wrap surrounding inline run only
            let anchor: usize = @as(usize, @intCast(if (so < 0) @as(i32, 0) else so));
            if (anchor >= kids.items.len) anchor = kids.items.len - 1;
            start_idx = anchor;
            end_idx = anchor + 1;
            while (start_idx > 0 && !isBlockNodeForEditing(ctx, kids.items[start_idx - 1])) {
                start_idx -= 1;
            }
            while (end_idx < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[end_idx])) {
                end_idx += 1;
            }
        }
    } else {
        const si = findDirectChildIndexForJustify(ctx, container, kids.items, sc);
        const ei = findDirectChildIndexForJustify(ctx, container, kids.items, ec);
        if (si >= 0) {
            let lo_i = si;
            let hi_i = si;
            if (ei >= 0) {
                if (ei < lo_i) lo_i = ei;
                if (ei > hi_i) hi_i = ei;
            }
            start_idx = @as(usize, @intCast(lo_i));
            end_idx = @as(usize, @intCast(hi_i + 1));
            while (start_idx > 0 && !isBlockNodeForEditing(ctx, kids.items[start_idx - 1])) {
                start_idx -= 1;
            }
            while (end_idx < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[end_idx])) {
                end_idx += 1;
            }
        }
    }
    if (start_idx >= end_idx) return false;

    // Special case: all selected direct children are formattable blocks (e.g. {<p><p> <p>foo</p>})
    if (jsStrictEq(sc, container) && jsStrictEq(ec, container) && eo > so) {
        let all_fb = true;
        let chk: usize = start_idx;
        while (chk < end_idx) : (chk += 1) {
            if (getPropInt(ctx, kids.items[chk], "nodeType", 0) != 1) {
                all_fb = false;
                break;
            }
            const kt = getNodeTagLower(ctx, kids.items[chk], alloc);
            const is_fb_k = isFormattableBlockTag(kt);
            if (kt.len > 0) alloc.free(kt);
            if (!is_fb_k) {
                all_fb = false;
                break;
            }
        }
        if (all_fb) {
            let pending_ws = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &pending_ws);
            let created_cnt: i32 = 0;
            let bi: usize = start_idx;
            while (bi < end_idx) : (bi += 1) {
                const blk = kids.items[bi];
                if (!fbNodeHasVisibleContent(ctx, blk, alloc)) {
                    let bkids = std.ArrayListUnmanaged(JSValue).empty;
                    defer freeJSValueList(ctx, &bkids);
                    collectNodeChildren(ctx, blk, &bkids);
                    let wk: usize = 0;
                    while (wk < bkids.items.len) : (wk += 1) {
                        pending_ws.append(alloc, JS_DupValue(ctx, bkids.items[wk])) catch {};
                    }
                    delRemoveChild(ctx, container, blk);
                } else {
                    const nb = fbCreateElem(ctx, doc, ce_fn, target);
                    if (jsIsObj(nb)) {
                        if (st_attr := callGetAttributeLower(ctx, blk, "style", alloc)) {
                            if (st_attr.len > 0) callSetAttribute(ctx, nb, "style", st_attr);
                            alloc.free(st_attr);
                        }
                        fbInsertBefore(ctx, container, nb, blk);
                        let pw: usize = 0;
                        while (pw < pending_ws.items.len) : (pw += 1) {
                            delAppendChild(ctx, nb, pending_ws.items[pw]);
                        }
                        freeJSValueList(ctx, &pending_ws);
                        fbMoveAllChildren(ctx, blk, nb);
                        delRemoveChild(ctx, container, blk);
                        JS_FreeValue(ctx, nb);
                        created_cnt += 1;
                    }
                }
            }
            if (created_cnt > 0) {
                const s_off: i32 = @intCast(start_idx);
                setRangeEndpoints(ctx, range, container, s_off, container, s_off + created_cnt);
                return true;
            }
        }
    }

    const new_blk = fbCreateElem(ctx, doc, ce_fn, target);
    if (!jsIsObj(new_blk)) return false;
    defer JS_FreeValue(ctx, new_blk);

    fbInsertBefore(ctx, container, new_blk, kids.items[start_idx]);
    let m: usize = start_idx;
    while (m < end_idx) : (m += 1) {
        delAppendChild(ctx, new_blk, kids.items[m]);
    }
    if (jsStrictEq(sc, container) && jsStrictEq(ec, container)) {
        if (eo > so) {
            setRangeEndpoints(ctx, range, new_blk, 0, new_blk, @as(i32, @intCast(end_idx - start_idx)));
        } else {
            const rel_off: i32 = so - @as(i32, @intCast(start_idx));
            setRangeEndpoints(ctx, range, new_blk, rel_off, new_blk, rel_off);
        }
    } else {
        setRangeEndpoints(ctx, range, sc, so, ec, eo);
    }
    return true;
}

// ============================================================================
// removeFormat (W3C ExecCommand spec)
// ============================================================================

fn isRemoveFormatCandidateTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "abbr") ||
        std.mem.eql(u8, tag, "acronym") ||
        std.mem.eql(u8, tag, "b") ||
        std.mem.eql(u8, tag, "bdi") ||
        std.mem.eql(u8, tag, "bdo") ||
        std.mem.eql(u8, tag, "big") ||
        std.mem.eql(u8, tag, "blink") ||
        std.mem.eql(u8, tag, "cite") ||
        std.mem.eql(u8, tag, "code") ||
        std.mem.eql(u8, tag, "dfn") ||
        std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "font") ||
        std.mem.eql(u8, tag, "i") ||
        std.mem.eql(u8, tag, "ins") ||
        std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "mark") ||
        std.mem.eql(u8, tag, "nobr") ||
        std.mem.eql(u8, tag, "q") ||
        std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "samp") ||
        std.mem.eql(u8, tag, "small") ||
        std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "strike") ||
        std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") ||
        std.mem.eql(u8, tag, "tt") ||
        std.mem.eql(u8, tag, "u") ||
        std.mem.eql(u8, tag, "var");
}

fn isRemoveFormatCandidateNode(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || jsStrictEq(node, host)) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (!isNodeEditable(ctx, node)) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const ok = isRemoveFormatCandidateTag(tag);
    if (tag.len > 0) alloc.free(tag);
    return ok;
}

fn rfCloneShallowWithoutId(ctx: *JSContext, elem: JSValue): JSValue {
    const clone_fn = getPropCStr(ctx, elem, "cloneNode");
    defer JS_FreeValue(ctx, clone_fn);
    if (!JS_IsFunction(ctx, clone_fn)) return jsNull();
    let ca: [1]JSValue = [jsBool(false)];
    const cloned = unsafe { JS_Call(ctx, clone_fn, elem, 1, @ptrCast(&ca[0])) };
    if (jsIsException(cloned)) {
        * = JS_GetException(ctx);
        return jsNull();
    }
    if (jsIsObj(cloned)) {
        callRemoveAttribute(ctx, cloned, "id");
    }
    return cloned;
}

fn rfSplitParentAroundNode(ctx: *JSContext, node: JSValue) {
    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const gp = getPropCStr(ctx, parent, "parentNode");
    defer JS_FreeValue(ctx, gp);
    if (!jsIsObj(gp)) return;

    let sibs = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &sibs);
    collectNodeChildren(ctx, parent, &sibs);

    let idx_opt: usize? = null;
    let i: usize = 0;
    while (i < sibs.items.len) : (i += 1) {
        if (jsStrictEq(sibs.items[i], node)) {
            idx_opt = i;
            break;
        }
    }
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else return;

    if (idx == 0 && sibs.items.len == 1) {
        fbInsertBefore(ctx, gp, node, parent);
        delRemoveChild(ctx, gp, parent);
        return;
    }
    if (idx == 0) {
        fbInsertBefore(ctx, gp, node, parent);
        return;
    }
    if (idx + 1 == sibs.items.len) {
        const p_next = getPropCStr(ctx, parent, "nextSibling");
        defer JS_FreeValue(ctx, p_next);
        fbInsertBefore(ctx, gp, node, p_next);
        return;
    }

    // Both left and right siblings exist: keep left in parent, move node out, clone parent (without id) for right
    const p_next = getPropCStr(ctx, parent, "nextSibling");
    defer JS_FreeValue(ctx, p_next);
    fbInsertBefore(ctx, gp, node, p_next);
    const right_clone = rfCloneShallowWithoutId(ctx, parent);
    if (jsIsObj(right_clone)) {
        let r: usize = idx + 1;
        while (r < sibs.items.len) : (r += 1) {
            delAppendChild(ctx, right_clone, sibs.items[r]);
        }
        fbInsertBefore(ctx, gp, right_clone, p_next);
        JS_FreeValue(ctx, right_clone);
    }
}

fn rfNodeContainsAny(ctx: *JSContext, root: JSValue, nodes: []const JSValue): bool {
    let i: usize = 0;
    while (i < nodes.len) : (i += 1) {
        let cur = JS_DupValue(ctx, nodes[i]);
        let guard: usize = 0;
        while (jsIsObj(cur) && guard < 128) : (guard += 1) {
            if (jsStrictEq(cur, root)) {
                JS_FreeValue(ctx, cur);
                return true;
            }
            const next = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = next;
        }
        JS_FreeValue(ctx, cur);
    }
    return false;
}

fn rfIsPushableInlineProp(prop_lower: []const u8): bool {
    return std.mem.eql(u8, prop_lower, "font-weight") ||
        std.mem.eql(u8, prop_lower, "font-style") ||
        std.mem.eql(u8, prop_lower, "text-decoration") ||
        std.mem.eql(u8, prop_lower, "text-decoration-line") ||
        std.mem.eql(u8, prop_lower, "color") ||
        std.mem.eql(u8, prop_lower, "font-family") ||
        std.mem.eql(u8, prop_lower, "font-size");
}

fn rfPushDownBlockInlineStyles(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    block: JSValue,
    selected: []const JSValue,
    style_with_css: bool,
    alloc: std.mem.Allocator,
) {
    let st_raw: []u8 = [];
    if (s := callGetAttributeExact(ctx, block, "style", alloc)) {
        st_raw = s;
    } else return;
    defer alloc.free(st_raw);

    let kept = std.ArrayListUnmanaged(u8).empty;
    defer kept.deinit(alloc);
    let pushed = std.ArrayListUnmanaged(u8).empty;
    defer pushed.deinit(alloc);

    let pushed_count: usize = 0;
    let only_bold = false;
    let only_italic = false;
    let only_underline = false;
    let only_strike = false;

    let it = std.mem.splitScalar(u8, st_raw, ';');
    while (decl := it.next()) {
        const trimmed = std.mem.trim(u8, decl, " \t\r\n");
        if (trimmed.len == 0) continue;
        if (colon := std.mem.indexOfScalar(u8, trimmed, ':')) {
            const prop_raw = std.mem.trim(u8, trimmed[0..colon], " \t\r\n");
            const val_raw = std.mem.trim(u8, trimmed[colon + 1 ..], " \t\r\n");
            let prop_buf: [64]u8 = undefined;
            const plen = if (prop_raw.len < prop_buf.len) prop_raw.len else prop_buf.len;
            let pi: usize = 0;
            while (pi < plen) : (pi += 1) {
                prop_buf[pi] = std.ascii.toLower(prop_raw[pi]);
            }
            const prop_lower = prop_buf[0..plen];
            if (rfIsPushableInlineProp(prop_lower)) {
                if (pushed.items.len > 0) pushed.appendSlice(alloc, "; ") catch {};
                pushed.appendSlice(alloc, prop_lower) catch {};
                pushed.appendSlice(alloc, ":") catch {};
                pushed.appendSlice(alloc, val_raw) catch {};
                pushed_count += 1;
                if (pushed_count == 1) {
                    if (std.mem.eql(u8, prop_lower, "font-weight")) {
                        if (std.ascii.eqlIgnoreCase(val_raw, "bold") || std.ascii.eqlIgnoreCase(val_raw, "bolder") ||
                            std.mem.eql(u8, val_raw, "700") || std.mem.eql(u8, val_raw, "800") || std.mem.eql(u8, val_raw, "900"))
                        {
                            only_bold = true;
                        }
                    } else if (std.mem.eql(u8, prop_lower, "font-style")) {
                        if (std.ascii.eqlIgnoreCase(val_raw, "italic")) {
                            only_italic = true;
                        }
                    } else if (std.mem.eql(u8, prop_lower, "text-decoration") || std.mem.eql(u8, prop_lower, "text-decoration-line")) {
                        if (std.ascii.eqlIgnoreCase(val_raw, "underline")) {
                            only_underline = true;
                        } else if (std.ascii.eqlIgnoreCase(val_raw, "line-through")) {
                            only_strike = true;
                        }
                    }
                } else {
                    only_bold = false;
                    only_italic = false;
                    only_underline = false;
                    only_strike = false;
                }
                continue;
            }
        }
        if (kept.items.len > 0) kept.appendSlice(alloc, "; ") catch {};
        kept.appendSlice(alloc, trimmed) catch {};
    }

    if (pushed_count == 0) return;

    if (kept.items.len == 0) {
        callRemoveAttribute(ctx, block, "style");
    } else {
        callSetAttribute(ctx, block, "style", kept.items);
    }

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, block, &kids);

    let ki: usize = 0;
    while (ki < kids.items.len) : (ki += 1) {
        const ch = kids.items[ki];
        if (rfNodeContainsAny(ctx, ch, selected)) continue;
        let wrapper = jsNull();
        if (!style_with_css && only_bold) {
            wrapper = fbCreateElem(ctx, doc, ce_fn, "b");
        } else if (!style_with_css && only_italic) {
            wrapper = fbCreateElem(ctx, doc, ce_fn, "i");
        } else if (!style_with_css && only_underline) {
            wrapper = fbCreateElem(ctx, doc, ce_fn, "u");
        } else if (!style_with_css && only_strike) {
            wrapper = fbCreateElem(ctx, doc, ce_fn, "s");
        } else {
            wrapper = fbCreateElem(ctx, doc, ce_fn, "span");
            if (jsIsObj(wrapper)) {
                callSetAttribute(ctx, wrapper, "style", pushed.items);
            }
        }
        if (jsIsObj(wrapper)) {
            fbInsertBefore(ctx, block, wrapper, ch);
            delAppendChild(ctx, wrapper, ch);
            JS_FreeValue(ctx, wrapper);
        }
    }
}

fn performRemoveFormat(ctx: *JSContext, doc: JSValue, range: JSValue, st: JSValue): bool {
    const alloc = std.heap.c_allocator;
    const swc_v = getPropCStr(ctx, st, "styleWithCSS");
    const style_with_css = jsToBool(ctx, swc_v);
    JS_FreeValue(ctx, swc_v);

    clearAllStyleOverrides(ctx, st);
    clearAllValueOverrides(ctx, st);

    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    if (jsStrictEq(sc, ec) && so == eo) return true;

    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) return true;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);

    let texts = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    if (texts.items.len == 0) return true;

    let selected = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &selected);
    let ti: usize = 0;
    while (ti < texts.items.len) : (ti += 1) {
        const t = texts.items[ti];
        if (!isNodeEditable(ctx, t)) continue;
        const part = splitTextNodeBoundary(ctx, doc, t, sc, so, ec, eo);
        if (jsIsObj(part)) {
            selected.append(alloc, part) catch JS_FreeValue(ctx, part);
        }
    }
    if (selected.items.len == 0) return true;

    let si: usize = 0;
    while (si < selected.items.len) : (si += 1) {
        const node = selected.items[si];
        let guard: usize = 0;
        while (guard < 64) : (guard += 1) {
            const p = getPropCStr(ctx, node, "parentNode");
            const is_cand = isRemoveFormatCandidateNode(ctx, p, host, alloc);
            JS_FreeValue(ctx, p);
            if (!is_cand) break;
            rfSplitParentAroundNode(ctx, node);
        }
        // Also unwrap any removeFormat candidate ancestor above non-candidate blocks (e.g. <b><p ...>...</p></b>)
        // and push down pushable inline styles on non-candidate block ancestors (e.g. <p style="font-weight: bold">).
        let outer_guard: usize = 0;
        while (outer_guard < 32) : (outer_guard += 1) {
            let split_any = false;
            let child_on_path = JS_DupValue(ctx, node);
            let anc = getPropCStr(ctx, node, "parentNode");
            let walk_guard: usize = 0;
            while (jsIsObj(anc) && !jsStrictEq(anc, host) && walk_guard < 64) : (walk_guard += 1) {
                if (isRemoveFormatCandidateNode(ctx, anc, host, alloc)) {
                    rfSplitParentAroundNode(ctx, child_on_path);
                    split_any = true;
                    break;
                }
                if (JS_IsFunction(ctx, ce_fn) && getPropInt(ctx, anc, "nodeType", 0) == 1 && isNodeEditable(ctx, anc)) {
                    rfPushDownBlockInlineStyles(ctx, doc, ce_fn, anc, selected.items, style_with_css, alloc);
                }
                const next_anc = getPropCStr(ctx, anc, "parentNode");
                JS_FreeValue(ctx, child_on_path);
                child_on_path = anc;
                anc = next_anc;
            }
            JS_FreeValue(ctx, child_on_path);
            JS_FreeValue(ctx, anc);
            if (!split_any) break;
        }
    }

    setRangeAroundSelectedNodes(ctx, range, selected.items[0], selected.items[selected.items.len - 1]);
    return true;
}

// ============================================================================
// outdent (W3C ExecCommand spec)
// ============================================================================

fn outdentIsIndentCssProp(prop_raw: []const u8): bool {
    const p = std.mem.trim(u8, prop_raw, " \t\r\n");
    if (p.len == 0) return true;
    let s = p;
    if (s.len > 8 && std.ascii.eqlIgnoreCase(s[0..8], "-webkit-")) s = s[8..];
    else if (s.len > 5 && std.ascii.eqlIgnoreCase(s[0..5], "-moz-")) s = s[5..];
    if (s.len >= 6 && std.ascii.eqlIgnoreCase(s[0..6], "margin")) return true;
    if (s.len >= 6 && std.ascii.eqlIgnoreCase(s[0..6], "border")) return true;
    if (s.len >= 7 && std.ascii.eqlIgnoreCase(s[0..7], "padding")) return true;
    return false;
}

fn outdentStyleHasMargin(style_str: []const u8): bool {
    let it = std.mem.splitScalar(u8, style_str, ';');
    while (decl := it.next()) {
        if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
            const prop = std.mem.trim(u8, decl[0..colon], " \t\r\n");
            let s = prop;
            if (s.len > 8 && std.ascii.eqlIgnoreCase(s[0..8], "-webkit-")) s = s[8..];
            if (s.len >= 6 && std.ascii.eqlIgnoreCase(s[0..6], "margin")) return true;
        }
    }
    return false;
}

fn outdentIsIndentationElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    if (std.mem.eql(u8, tag, "blockquote")) return true;
    if (!std.mem.eql(u8, tag, "div")) return false;
    if (st := callGetAttributeLower(ctx, node, "style", alloc)) {
        defer alloc.free(st);
        return outdentStyleHasMargin(st);
    }
    return false;
}

fn outdentIsSimpleIndentationElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!outdentIsIndentationElem(ctx, node, alloc)) return false;
    const attrs = getPropCStr(ctx, node, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (jsIsObj(attrs)) {
        const alen = getPropInt(ctx, attrs, "length", 0);
        let i: i32 = 0;
        while (i < alen) : (i += 1) {
            const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
            if (jsIsObj(attr)) {
                const nm = getPropCStr(ctx, attr, "name");
                let ok = false;
                if (ns := valueToLowerSlice(ctx, nm, alloc)) {
                    ok = std.mem.eql(u8, ns, "style") || std.mem.eql(u8, ns, "dir");
                    alloc.free(ns);
                }
                JS_FreeValue(ctx, nm);
                JS_FreeValue(ctx, attr);
                if (!ok) return false;
            } else {
                JS_FreeValue(ctx, attr);
            }
        }
    }
    if (st := callGetAttributeLower(ctx, node, "style", alloc)) {
        defer alloc.free(st);
        let it = std.mem.splitScalar(u8, st, ';');
        while (decl := it.next()) {
            const trimmed = std.mem.trim(u8, decl, " \t\r\n");
            if (trimmed.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, trimmed, ':')) {
                if (!outdentIsIndentCssProp(trimmed[0..colon])) return false;
            }
        }
    }
    return true;
}

fn outdentStripIndentPropsAndMakeDiv(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, elem: JSValue, alloc: std.mem.Allocator) {
    callRemoveAttribute(ctx, elem, "dir");
    if (st_raw := callGetAttributeExact(ctx, elem, "style", alloc)) {
        defer alloc.free(st_raw);
        let kept = std.ArrayListUnmanaged(u8).empty;
        defer kept.deinit(alloc);
        let it = std.mem.splitScalar(u8, st_raw, ';');
        while (decl := it.next()) {
            const trimmed = std.mem.trim(u8, decl, " \t\r\n");
            if (trimmed.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, trimmed, ':')) {
                if (!outdentIsIndentCssProp(trimmed[0..colon])) {
                    if (kept.items.len > 0) kept.appendSlice(alloc, "; ") catch {};
                    kept.appendSlice(alloc, trimmed) catch {};
                }
            }
        }
        if (kept.items.len == 0) {
            callRemoveAttribute(ctx, elem, "style");
        } else {
            callSetAttribute(ctx, elem, "style", kept.items);
        }
    }
    const parent = getPropCStr(ctx, elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const div_el = fbCreateElem(ctx, doc, ce_fn, "div");
    if (!jsIsObj(div_el)) return;
    defer JS_FreeValue(ctx, div_el);
    // Copy all remaining attributes from elem to div_el
    const attrs = getPropCStr(ctx, elem, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (jsIsObj(attrs)) {
        const alen = getPropInt(ctx, attrs, "length", 0);
        let i: i32 = 0;
        while (i < alen) : (i += 1) {
            const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
            if (jsIsObj(attr)) {
                const nm = getPropCStr(ctx, attr, "name");
                const vl = getPropCStr(ctx, attr, "value");
                if (ns := valueToSlice(ctx, nm, alloc)) {
                    if (vs := valueToSlice(ctx, vl, alloc)) {
                        callSetAttribute(ctx, div_el, ns, vs);
                        alloc.free(vs);
                    }
                    alloc.free(ns);
                }
                JS_FreeValue(ctx, nm);
                JS_FreeValue(ctx, vl);
            }
            JS_FreeValue(ctx, attr);
        }
    }
    fbInsertBefore(ctx, parent, div_el, elem);
    fbMoveAllChildren(ctx, elem, div_el);
    delRemoveChild(ctx, parent, elem);
}

fn outdentWrapSiblingsInBlockquote(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, parent: JSValue, sibs: []const JSValue) {
    if (sibs.len == 0) return;
    const bq = fbCreateElem(ctx, doc, ce_fn, "blockquote");
    if (!jsIsObj(bq)) return;
    defer JS_FreeValue(ctx, bq);
    fbInsertBefore(ctx, parent, bq, sibs[0]);
    let i: usize = 0;
    while (i < sibs.len) : (i += 1) {
        delAppendChild(ctx, bq, sibs[i]);
    }
}

fn outdentSingleBlockNode(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, node: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(node) || !isNodeEditable(ctx, node)) return;
    if (outdentIsSimpleIndentationElem(ctx, node, alloc)) {
        unwrapPreservingChildren(ctx, node);
        return;
    }
    if (outdentIsIndentationElem(ctx, node, alloc)) {
        outdentStripIndentPropsAndMakeDiv(ctx, doc, ce_fn, node, alloc);
        return;
    }

    let anc_list = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &anc_list);

    // First pass: look for simple indentation element
    let cur = getPropCStr(ctx, node, "parentNode");
    let found_simple = false;
    while (jsIsObj(cur) && !jsStrictEq(cur, host) && getPropInt(ctx, cur, "nodeType", 0) == 1 && isNodeEditable(ctx, cur)) {
        const tag = getNodeTagLower(ctx, cur, alloc);
        const is_list = std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul");
        if (tag.len > 0) alloc.free(tag);
        if (is_list) break;
        if (outdentIsSimpleIndentationElem(ctx, cur, alloc)) {
            found_simple = true;
            break;
        }
        anc_list.append(alloc, JS_DupValue(ctx, cur)) catch {};
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }

    // Second pass: if no simple indentation element, look for any indentation element
    if (!found_simple) {
        JS_FreeValue(ctx, cur);
        freeJSValueList(ctx, &anc_list);
        cur = getPropCStr(ctx, node, "parentNode");
        while (jsIsObj(cur) && !jsStrictEq(cur, host) && getPropInt(ctx, cur, "nodeType", 0) == 1 && isNodeEditable(ctx, cur)) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_list = std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul");
            if (tag.len > 0) alloc.free(tag);
            if (is_list) break;
            if (outdentIsIndentationElem(ctx, cur, alloc)) break;
            anc_list.append(alloc, JS_DupValue(ctx, cur)) catch {};
            const next = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = next;
        }
    }
    defer JS_FreeValue(ctx, cur);

    if (!jsIsObj(cur) || jsStrictEq(cur, host) || !isNodeEditable(ctx, cur) || !outdentIsIndentationElem(ctx, cur, alloc)) {
        return;
    }

    const orig_anc = JS_DupValue(ctx, cur);
    defer JS_FreeValue(ctx, orig_anc);
    anc_list.append(alloc, JS_DupValue(ctx, cur)) catch {};

    while (anc_list.items.len > 0) {
        const cur_anc = anc_list.pop().?;
        defer JS_FreeValue(ctx, cur_anc);
        const target_node = if (anc_list.items.len == 0) node else anc_list.items[anc_list.items.len - 1];

        let kids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, cur_anc, &kids);
        let t_idx_opt: usize? = null;
        let ki: usize = 0;
        while (ki < kids.items.len) : (ki += 1) {
            if (jsStrictEq(kids.items[ki], target_node)) {
                t_idx_opt = ki;
                break;
            }
        }
        if (t_idx := t_idx_opt) {
            if (t_idx > 0) {
                let all_ws = true;
                let wi: usize = 0;
                while (wi < t_idx) : (wi += 1) {
                    if (!indentIsWhitespaceText(ctx, kids.items[wi], alloc)) {
                        all_ws = false;
                        break;
                    }
                }
                if (!all_ws) {
                    outdentWrapSiblingsInBlockquote(ctx, doc, ce_fn, cur_anc, kids.items[0..t_idx]);
                }
            }
            if (t_idx + 1 < kids.items.len) {
                let all_ws = true;
                let wi: usize = t_idx + 1;
                while (wi < kids.items.len) : (wi += 1) {
                    if (!indentIsWhitespaceText(ctx, kids.items[wi], alloc)) {
                        all_ws = false;
                        break;
                    }
                }
                if (!all_ws) {
                    outdentWrapSiblingsInBlockquote(ctx, doc, ce_fn, cur_anc, kids.items[t_idx + 1 ..]);
                }
            }
        }
    }

    if (outdentIsSimpleIndentationElem(ctx, orig_anc, alloc)) {
        unwrapPreservingChildren(ctx, orig_anc);
    } else {
        outdentStripIndentPropsAndMakeDiv(ctx, doc, ce_fn, orig_anc, alloc);
    }
}

fn outdentFixDisallowedLi(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, li: JSValue, default_sep: []const u8) {
    const sep = if (std.mem.eql(u8, default_sep, "p")) "p" else "div";
    const parent = getPropCStr(ctx, li, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, li, &kids);

    let has_block = false;
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        if (isBlockNodeForEditing(ctx, kids.items[i])) {
            has_block = true;
            break;
        }
    }

    if (!has_block) {
        const nb = fbCreateElem(ctx, doc, ce_fn, sep);
        if (!jsIsObj(nb)) return;
        defer JS_FreeValue(ctx, nb);
        fbInsertBefore(ctx, parent, nb, li);
        fbMoveAllChildren(ctx, li, nb);
        delRemoveChild(ctx, parent, li);
        return;
    }

    // Has block children (e.g. <li><div>foo</div>bar</li>): unwrap li and wrap inline runs in sep
    let k: usize = 0;
    while (k < kids.items.len) {
        if (isBlockNodeForEditing(ctx, kids.items[k])) {
            fbInsertBefore(ctx, parent, kids.items[k], li);
            k += 1;
        } else {
            const nb = fbCreateElem(ctx, doc, ce_fn, sep);
            if (jsIsObj(nb)) {
                fbInsertBefore(ctx, parent, nb, li);
                while (k < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[k])) : (k += 1) {
                    delAppendChild(ctx, nb, kids.items[k]);
                }
                JS_FreeValue(ctx, nb);
            } else {
                k += 1;
            }
        }
    }
    delRemoveChild(ctx, parent, li);
}

fn outdentListItemsRange(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, list_el: JSValue, lo_in: usize, hi_in: usize, default_sep: []const u8, alloc: std.mem.Allocator) {
    const lp = getPropCStr(ctx, list_el, "parentNode");
    defer JS_FreeValue(ctx, lp);
    if (!jsIsObj(lp)) return;

    let lp_is_list = false;
    if (getPropInt(ctx, lp, "nodeType", 0) == 1) {
        const lpt = getNodeTagLower(ctx, lp, alloc);
        lp_is_list = indentIsListTag(lpt);
        if (lpt.len > 0) alloc.free(lpt);
    }

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, list_el, &kids);
    if (lo_in > hi_in || hi_in >= kids.items.len) return;

    let lo = lo_in;
    let hi = hi_in;
    while (lo > 0 && indentIsWhitespaceText(ctx, kids.items[lo - 1], alloc)) {
        lo -= 1;
    }
    while (hi + 1 < kids.items.len && indentIsWhitespaceText(ctx, kids.items[hi + 1], alloc)) {
        hi += 1;
    }

    let lead_all_ws = true;
    let lw: usize = 0;
    while (lw < lo) : (lw += 1) {
        if (!indentIsWhitespaceText(ctx, kids.items[lw], alloc)) {
            lead_all_ws = false;
            break;
        }
    }
    let trail_all_ws = true;
    let tw: usize = hi + 1;
    while (tw < kids.items.len) : (tw += 1) {
        if (!indentIsWhitespaceText(ctx, kids.items[tw], alloc)) {
            trail_all_ws = false;
            break;
        }
    }

    // If outdenting a nested list inside a bare <div> inside an outer <li> of an <ol>/<ul>,
    // promote the selected <li> items directly into the outer list after that <li>.
    if (!lp_is_list && getPropInt(ctx, lp, "nodeType", 0) == 1) {
        const lpt2 = getNodeTagLower(ctx, lp, alloc);
        const lp_is_div = std.mem.eql(u8, lpt2, "div");
        if (lpt2.len > 0) alloc.free(lpt2);
        if (lp_is_div) {
            const lp_attrs = getPropCStr(ctx, lp, "attributes");
            const lp_attrs_len = getPropInt(ctx, lp_attrs, "length", 0);
            JS_FreeValue(ctx, lp_attrs);
            if (lp_attrs_len == 0) {
                const outer_li = getPropCStr(ctx, lp, "parentNode");
                if (jsIsObj(outer_li) && getPropInt(ctx, outer_li, "nodeType", 0) == 1) {
                    const olt = getNodeTagLower(ctx, outer_li, alloc);
                    const is_outer_li = std.mem.eql(u8, olt, "li");
                    if (olt.len > 0) alloc.free(olt);
                    if (is_outer_li) {
                        const outer_list = getPropCStr(ctx, outer_li, "parentNode");
                        if (jsIsObj(outer_list) && getPropInt(ctx, outer_list, "nodeType", 0) == 1) {
                            const olist_t = getNodeTagLower(ctx, outer_list, alloc);
                            const is_outer_list = indentIsListTag(olist_t);
                            if (olist_t.len > 0) alloc.free(olist_t);
                            if (is_outer_list) {
                                const lp_fc = getPropCStr(ctx, lp, "firstChild");
                                const lp_lc = getPropCStr(ctx, lp, "lastChild");
                                const only_list = jsStrictEq(lp_fc, list_el) && jsStrictEq(lp_lc, list_el);
                                JS_FreeValue(ctx, lp_fc);
                                JS_FreeValue(ctx, lp_lc);
                                if (only_list) {
                                    const outer_next = getPropCStr(ctx, outer_li, "nextSibling");
                                    let k: usize = lo;
                                    while (k <= hi) : (k += 1) {
                                        fbInsertBefore(ctx, outer_list, kids.items[k], outer_next);
                                    }
                                    JS_FreeValue(ctx, outer_next);
                                    if (hi + 1 < kids.items.len && !trail_all_ws) {
                                        const l_next_in = getPropCStr(ctx, list_el, "nextSibling");
                                        const tail_list = rfCloneShallowWithoutId(ctx, list_el);
                                        if (jsIsObj(tail_list)) {
                                            let t: usize = hi + 1;
                                            while (t < kids.items.len) : (t += 1) {
                                                delAppendChild(ctx, tail_list, kids.items[t]);
                                            }
                                            fbInsertBefore(ctx, lp, tail_list, l_next_in);
                                            JS_FreeValue(ctx, tail_list);
                                        }
                                        JS_FreeValue(ctx, l_next_in);
                                    }
                                    const rem_fc = getPropCStr(ctx, list_el, "firstChild");
                                    const empty_list = !jsIsObj(rem_fc);
                                    JS_FreeValue(ctx, rem_fc);
                                    if (empty_list) delRemoveChild(ctx, lp, list_el);
                                    const lp_rem_fc = getPropCStr(ctx, lp, "firstChild");
                                    const empty_lp = !jsIsObj(lp_rem_fc);
                                    JS_FreeValue(ctx, lp_rem_fc);
                                    if (empty_lp) delRemoveChild(ctx, outer_li, lp);
                                    JS_FreeValue(ctx, outer_list);
                                    JS_FreeValue(ctx, outer_li);
                                    return;
                                }
                            }
                        }
                        JS_FreeValue(ctx, outer_list);
                    }
                }
                JS_FreeValue(ctx, outer_li);
            }
        }
    }

    const l_next = getPropCStr(ctx, list_el, "nextSibling");
    defer JS_FreeValue(ctx, l_next);

    if (lo == 0) {
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            fbInsertBefore(ctx, lp, kids.items[k], list_el);
            if (!lp_is_list && getPropInt(ctx, kids.items[k], "nodeType", 0) == 1) {
                outdentFixDisallowedLi(ctx, doc, ce_fn, kids.items[k], default_sep);
            }
        }
        if (hi + 1 < kids.items.len && trail_all_ws) {
            let t: usize = hi + 1;
            while (t < kids.items.len) : (t += 1) {
                fbInsertBefore(ctx, lp, kids.items[t], l_next);
            }
        }
    } else {
        if (lead_all_ws) {
            let b: usize = 0;
            while (b < lo) : (b += 1) {
                fbInsertBefore(ctx, lp, kids.items[b], list_el);
            }
        }
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            fbInsertBefore(ctx, lp, kids.items[k], l_next);
            if (!lp_is_list && getPropInt(ctx, kids.items[k], "nodeType", 0) == 1) {
                outdentFixDisallowedLi(ctx, doc, ce_fn, kids.items[k], default_sep);
            }
        }
        if (hi + 1 < kids.items.len) {
            if (trail_all_ws) {
                let t: usize = hi + 1;
                while (t < kids.items.len) : (t += 1) {
                    fbInsertBefore(ctx, lp, kids.items[t], l_next);
                }
            } else {
                const tail_list = rfCloneShallowWithoutId(ctx, list_el);
                if (jsIsObj(tail_list)) {
                    let t: usize = hi + 1;
                    while (t < kids.items.len) : (t += 1) {
                        delAppendChild(ctx, tail_list, kids.items[t]);
                    }
                    fbInsertBefore(ctx, lp, tail_list, l_next);
                    JS_FreeValue(ctx, tail_list);
                }
            }
        }
    }
    const rem_fc = getPropCStr(ctx, list_el, "firstChild");
    const empty_list = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (empty_list) delRemoveChild(ctx, lp, list_el);
}

fn outdentFindBlockTarget(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(node)) return jsNull();
    let cur = JS_DupValue(ctx, node);
    while (jsIsObj(cur)) {
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p) || jsStrictEq(p, host)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const is_blk = isBlockNodeForEditing(ctx, cur);
        const p_is_indent = outdentIsIndentationElem(ctx, p, alloc);
        if (is_blk || p_is_indent) {
            JS_FreeValue(ctx, p);
            return cur;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    return cur;
}

fn performOutdent(ctx: *JSContext, doc: JSValue, range: JSValue, default_sep: []const u8): bool {
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) return true;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return true;

    // Case 1: selection directly on <ol>/<ul> element (e.g. <ol data-start=1 data-end=2>)
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        const stag = getNodeTagLower(ctx, sc, alloc);
        const is_list = std.mem.eql(u8, stag, "ol") || std.mem.eql(u8, stag, "ul");
        if (stag.len > 0) alloc.free(stag);
        if (is_list) {
            const lo: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            const hi: usize = @intCast(eo - 1);
            outdentListItemsRange(ctx, doc, ce_fn, sc, lo, hi, default_sep, alloc);
            return true;
        }
    }

    // Case 2: selection inside <li> of <ol>/<ul>
    let li_cur = if (getPropInt(ctx, sc, "nodeType", 0) == 1) JS_DupValue(ctx, sc) else getPropCStr(ctx, sc, "parentNode");
    let found_li = jsNull();
    while (jsIsObj(li_cur) && !jsStrictEq(li_cur, host)) {
        const lt = getNodeTagLower(ctx, li_cur, alloc);
        const is_li = std.mem.eql(u8, lt, "li");
        if (lt.len > 0) alloc.free(lt);
        if (is_li) {
            found_li = JS_DupValue(ctx, li_cur);
            break;
        }
        const next = getPropCStr(ctx, li_cur, "parentNode");
        JS_FreeValue(ctx, li_cur);
        li_cur = next;
    }
    JS_FreeValue(ctx, li_cur);
    defer JS_FreeValue(ctx, found_li);
    if (jsIsObj(found_li)) {
        const lp = getPropCStr(ctx, found_li, "parentNode");
        defer JS_FreeValue(ctx, lp);
        if (jsIsObj(lp) && !jsStrictEq(lp, host)) {
            const lpt = getNodeTagLower(ctx, lp, alloc);
            const p_is_list = std.mem.eql(u8, lpt, "ol") || std.mem.eql(u8, lpt, "ul");
            if (lpt.len > 0) alloc.free(lpt);
            if (p_is_list) {
                let lkids = std.ArrayListUnmanaged(JSValue).empty;
                defer freeJSValueList(ctx, &lkids);
                collectNodeChildren(ctx, lp, &lkids);
                const si_l = findDirectChildIndexForJustify(ctx, lp, lkids.items, found_li);
                let ei_l = findDirectChildIndexForJustify(ctx, lp, lkids.items, ec);
                if (ei_l < 0) ei_l = si_l;
                if (si_l >= 0) {
                    const lo_l: usize = @intCast(if (ei_l < si_l) ei_l else si_l);
                    const hi_l: usize = @intCast(if (ei_l > si_l) ei_l else si_l);
                    outdentListItemsRange(ctx, doc, ce_fn, lp, lo_l, hi_l, default_sep, alloc);
                    return true;
                }
            }
        }
    }

    // Case 3: outdent block targets inside blockquote / indentation elements
    let targets = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &targets);

    let texts = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);
    if (texts.items.len > 0) {
        let ti: usize = 0;
        while (ti < texts.items.len) : (ti += 1) {
            if (!isNodeEditable(ctx, texts.items[ti])) continue;
            const bt = outdentFindBlockTarget(ctx, texts.items[ti], host, alloc);
            if (jsIsObj(bt)) {
                let dup = false;
                let di: usize = 0;
                while (di < targets.items.len) : (di += 1) {
                    if (jsStrictEq(targets.items[di], bt)) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) {
                    targets.append(alloc, bt) catch JS_FreeValue(ctx, bt);
                } else {
                    JS_FreeValue(ctx, bt);
                }
            }
        }
    } else {
        const bt = outdentFindBlockTarget(ctx, sc, host, alloc);
        if (jsIsObj(bt)) targets.append(alloc, bt) catch JS_FreeValue(ctx, bt);
    }

    let ui: usize = 0;
    while (ui < targets.items.len) : (ui += 1) {
        const tgt = targets.items[ui];
        // If tgt is an inline wrapper (e.g. <span>foo<br>[bar]</span>) directly inside an
        // indentation element, lift unselected leading siblings before <br> out into the parent.
        if (texts.items.len > 0 && getPropInt(ctx, tgt, "nodeType", 0) == 1 && !isBlockNodeForEditing(ctx, tgt)) {
            const tp = getPropCStr(ctx, tgt, "parentNode");
            if (jsIsObj(tp) && !jsStrictEq(tp, host) && outdentIsIndentationElem(ctx, tp, alloc)) {
                const first_t = texts.items[0];
                const fp = getPropCStr(ctx, first_t, "parentNode");
                if (jsStrictEq(fp, tgt)) {
                    let tkids = std.ArrayListUnmanaged(JSValue).empty;
                    defer freeJSValueList(ctx, &tkids);
                    collectNodeChildren(ctx, tgt, &tkids);
                    let fi_opt: usize? = null;
                    let fi: usize = 0;
                    while (fi < tkids.items.len) : (fi += 1) {
                        if (jsStrictEq(tkids.items[fi], first_t)) {
                            fi_opt = fi;
                            break;
                        }
                    }
                    if (f_idx := fi_opt) {
                        if (f_idx > 0 && delIsBrNode(ctx, tkids.items[f_idx - 1], alloc)) {
                            let li: usize = 0;
                            while (li < f_idx - 1) : (li += 1) {
                                fbInsertBefore(ctx, tp, tkids.items[li], tgt);
                            }
                            delRemoveChild(ctx, tgt, tkids.items[f_idx - 1]);
                        }
                    }
                }
                JS_FreeValue(ctx, fp);
            }
            JS_FreeValue(ctx, tp);
        }
        outdentSingleBlockNode(ctx, doc, ce_fn, tgt, host, alloc);
    }
    return true;
}

// ============================================================================
// indent (W3C ExecCommand spec)
// ============================================================================

fn indentIsListTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul");
}

fn indentIsCellTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th");
}

fn indentIsBoundaryContainer(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || jsStrictEq(node, host)) return true;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_cell = indentIsCellTag(tag);
    if (tag.len > 0) alloc.free(tag);
    return is_cell;
}

fn indentIsWhitespaceText(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 3) return false;
    const dv = getPropCStr(ctx, node, "data");
    defer JS_FreeValue(ctx, dv);
    if (ds := valueToSlice(ctx, dv, alloc)) {
        defer alloc.free(ds);
        let i: usize = 0;
        while (i < ds.len) : (i += 1) {
            const c = ds[i];
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') return false;
        }
        return true;
    }
    return false;
}

fn indentIsSimpleBlockquote(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_bq = std.mem.eql(u8, tag, "blockquote");
    if (tag.len > 0) alloc.free(tag);
    if (!is_bq) return false;
    return outdentIsSimpleIndentationElem(ctx, node, alloc);
}

fn indentCreateBlockquote(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, style_with_css: bool): JSValue {
    const bq = fbCreateElem(ctx, doc, ce_fn, "blockquote");
    if (jsIsObj(bq) && style_with_css) {
        callSetAttribute(ctx, bq, "style", "margin: 0 0 0 40px; border: none; padding: 0px;");
    }
    return bq;
}

fn indentNeedBrBetween(ctx: *JSContext, a: JSValue, b: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(a) || !jsIsObj(b)) return false;
    if (isBlockNodeForEditing(ctx, a) || isBlockNodeForEditing(ctx, b)) return false;
    if (delIsBrNode(ctx, a, alloc) || delIsBrNode(ctx, b, alloc)) return false;
    if (indentIsWhitespaceText(ctx, a, alloc) || indentIsWhitespaceText(ctx, b, alloc)) return false;
    return true;
}

fn indentFindCommonAncestor(ctx: *JSContext, a: JSValue, b: JSValue, host: JSValue): JSValue {
    if (!jsIsObj(a) || !jsIsObj(b)) return JS_DupValue(ctx, host);
    if (jsStrictEq(a, b)) {
        if (getPropInt(ctx, a, "nodeType", 0) == 1) return JS_DupValue(ctx, a);
        const p = getPropCStr(ctx, a, "parentNode");
        if (jsIsObj(p)) return p;
        JS_FreeValue(ctx, p);
        return JS_DupValue(ctx, host);
    }
    let anc_a = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &anc_a);
    let cur = JS_DupValue(ctx, a);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 128) : (g += 1) {
        anc_a.append(std.heap.c_allocator, cur) catch {
            JS_FreeValue(ctx, cur);
            break;
        };
        if (jsStrictEq(cur, host)) break;
        cur = getPropCStr(ctx, cur, "parentNode");
    }
    let cur_b = JS_DupValue(ctx, b);
    let gb: usize = 0;
    while (jsIsObj(cur_b) && gb < 128) : (gb += 1) {
        let i: usize = 0;
        while (i < anc_a.items.len) : (i += 1) {
            if (jsStrictEq(anc_a.items[i], cur_b)) {
                return cur_b;
            }
        }
        if (jsStrictEq(cur_b, host)) break;
        const next_b = getPropCStr(ctx, cur_b, "parentNode");
        JS_FreeValue(ctx, cur_b);
        cur_b = next_b;
    }
    JS_FreeValue(ctx, cur_b);
    return JS_DupValue(ctx, host);
}

fn indentNodeIsAfterSublistInLi(ctx: *JSContext, li: JSValue, node: JSValue, alloc: std.mem.Allocator): bool {
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, li, &kids);
    const idx = findDirectChildIndexForJustify(ctx, li, kids.items, node);
    if (idx <= 0) return false;
    let i: usize = 0;
    const uidx: usize = @intCast(idx);
    while (i < uidx) : (i += 1) {
        if (getPropInt(ctx, kids.items[i], "nodeType", 0) == 1) {
            const t = getNodeTagLower(ctx, kids.items[i], alloc);
            const is_l = indentIsListTag(t);
            if (t.len > 0) alloc.free(t);
            if (is_l) return true;
        }
    }
    return false;
}

fn indentNormalizeSublistsOfList(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    list_el: JSValue,
    sc: JSValue,
    ec: JSValue,
    alloc: std.mem.Allocator,
) {
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, list_el, &kids);

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        const tag = getNodeTagLower(ctx, ch, alloc);
        const is_li = std.mem.eql(u8, tag, "li");
        if (tag.len > 0) alloc.free(tag);
        if (!is_li) continue;

        if (indentNodeIsAfterSublistInLi(ctx, ch, sc, alloc) && indentNodeIsAfterSublistInLi(ctx, ch, ec, alloc)) {
            continue;
        }

        let lkids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &lkids);
        collectNodeChildren(ctx, ch, &lkids);

        let first_sub_opt: usize? = null;
        let k: usize = 0;
        while (k < lkids.items.len) : (k += 1) {
            if (getPropInt(ctx, lkids.items[k], "nodeType", 0) == 1) {
                const kt = getNodeTagLower(ctx, lkids.items[k], alloc);
                const is_l = indentIsListTag(kt);
                if (kt.len > 0) alloc.free(kt);
                if (is_l) {
                    first_sub_opt = k;
                    break;
                }
            }
        }
        let first_sub: usize = 0;
        if (v := first_sub_opt) {
            first_sub = v;
        } else continue;

        const next_sib = getPropCStr(ctx, ch, "nextSibling");
        defer JS_FreeValue(ctx, next_sib);

        let m: usize = first_sub;
        while (m < lkids.items.len) {
            let m_is_list = false;
            if (getPropInt(ctx, lkids.items[m], "nodeType", 0) == 1) {
                const mt = getNodeTagLower(ctx, lkids.items[m], alloc);
                m_is_list = indentIsListTag(mt);
                if (mt.len > 0) alloc.free(mt);
            }
            if (m_is_list) {
                fbInsertBefore(ctx, list_el, lkids.items[m], next_sib);
                m += 1;
            } else {
                const new_li = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(new_li)) {
                    fbInsertBefore(ctx, list_el, new_li, next_sib);
                    while (m < lkids.items.len) {
                        let cur_is_list = false;
                        if (getPropInt(ctx, lkids.items[m], "nodeType", 0) == 1) {
                            const ct = getNodeTagLower(ctx, lkids.items[m], alloc);
                            cur_is_list = indentIsListTag(ct);
                            if (ct.len > 0) alloc.free(ct);
                        }
                        if (cur_is_list) break;
                        delAppendChild(ctx, new_li, lkids.items[m]);
                        m += 1;
                    }
                    JS_FreeValue(ctx, new_li);
                } else {
                    m += 1;
                }
            }
        }
        if (first_sub == 0) {
            delRemoveChild(ctx, list_el, ch);
        }
    }
}

fn indentWrapListItemsRange(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    list_el: JSValue,
    lo: usize,
    hi: usize,
    range: JSValue,
    sc: JSValue,
    ec: JSValue,
    so: i32,
    eo: i32,
    alloc: std.mem.Allocator,
) {
    const ltag = getNodeTagLower(ctx, list_el, alloc);
    defer if (ltag.len > 0) alloc.free(ltag);
    if (!indentIsListTag(ltag)) return;

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, list_el, &kids);
    if (lo > hi || hi >= kids.items.len) return;

    // Look for adjacent sibling list of the same tag (skipping whitespace text nodes)
    let prev_list_idx_opt: usize? = null;
    if (lo > 0) {
        let p: usize = lo;
        while (p > 0) {
            p -= 1;
            if (indentIsWhitespaceText(ctx, kids.items[p], alloc)) continue;
            if (getPropInt(ctx, kids.items[p], "nodeType", 0) == 1) {
                const pt = getNodeTagLower(ctx, kids.items[p], alloc);
                const same = std.mem.eql(u8, pt, ltag);
                if (pt.len > 0) alloc.free(pt);
                if (same) prev_list_idx_opt = p;
            }
            break;
        }
    }

    let next_list_idx_opt: usize? = null;
    if (hi + 1 < kids.items.len) {
        let n: usize = hi + 1;
        while (n < kids.items.len) : (n += 1) {
            if (indentIsWhitespaceText(ctx, kids.items[n], alloc)) continue;
            if (getPropInt(ctx, kids.items[n], "nodeType", 0) == 1) {
                const nt = getNodeTagLower(ctx, kids.items[n], alloc);
                const same = std.mem.eql(u8, nt, ltag);
                if (nt.len > 0) alloc.free(nt);
                if (same) next_list_idx_opt = n;
            }
            break;
        }
    }

    let target_list = jsNull();
    let inserted_start_off: i32 = 0;

    if (p_idx := prev_list_idx_opt) {
        const prev_list = kids.items[p_idx];
        target_list = JS_DupValue(ctx, prev_list);
        inserted_start_off = delGetChildCount(ctx, prev_list);
        let k: usize = p_idx + 1;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, prev_list, kids.items[k]);
        }
        if (n_idx := next_list_idx_opt) {
            let w: usize = hi + 1;
            while (w < n_idx) : (w += 1) {
                delAppendChild(ctx, prev_list, kids.items[w]);
            }
            fbMoveAllChildren(ctx, kids.items[n_idx], prev_list);
            delRemoveChild(ctx, list_el, kids.items[n_idx]);
        }
    } else if (n_idx := next_list_idx_opt) {
        const next_list = kids.items[n_idx];
        target_list = JS_DupValue(ctx, next_list);
        const first_ch = getPropCStr(ctx, next_list, "firstChild");
        defer JS_FreeValue(ctx, first_ch);
        let k: usize = lo;
        while (k < n_idx) : (k += 1) {
            fbInsertBefore(ctx, next_list, kids.items[k], first_ch);
        }
    } else {
        const new_list = fbCreateElem(ctx, doc, ce_fn, ltag);
        if (!jsIsObj(new_list)) return;
        target_list = new_list;
        fbInsertBefore(ctx, list_el, new_list, kids.items[lo]);
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, new_list, kids.items[k]);
        }
    }
    defer JS_FreeValue(ctx, target_list);

    if (jsStrictEq(sc, ec) && jsStrictEq(sc, list_el) && eo > so && jsIsObj(target_list)) {
        const cnt: i32 = @intCast(hi - lo + 1);
        setRangeEndpoints(ctx, range, target_list, inserted_start_off, target_list, inserted_start_off + cnt);
    }
}

fn indentWrapChildrenInBlockquote(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    container: JSValue,
    lo_in: usize,
    hi_in: usize,
    style_with_css: bool,
    range: JSValue,
    sc: JSValue,
    ec: JSValue,
    so: i32,
    eo: i32,
    alloc: std.mem.Allocator,
) {
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);
    if (kids.items.len == 0 || lo_in > hi_in || hi_in >= kids.items.len) return;

    let lo = lo_in;
    let hi = hi_in;

    // Remove collapsed boundary <br> around an inline run
    const run_is_inline = !isBlockNodeForEditing(ctx, kids.items[lo]);
    let removed_trailing_br = false;
    let removed_leading_br = false;
    if (run_is_inline) {
        if (hi + 1 < kids.items.len && delIsBrNode(ctx, kids.items[hi + 1], alloc)) {
            delRemoveChild(ctx, container, kids.items[hi + 1]);
            removed_trailing_br = true;
        }
        if (lo > 0 && delIsBrNode(ctx, kids.items[lo - 1], alloc)) {
            if (lo >= 2 && !delIsBrNode(ctx, kids.items[lo - 2], alloc) && !isBlockNodeForEditing(ctx, kids.items[lo - 2])) {
                delRemoveChild(ctx, container, kids.items[lo - 1]);
                removed_leading_br = true;
            }
        }
    }

    // Re-collect if we removed a boundary <br>
    if (removed_trailing_br || removed_leading_br) {
        const first_n = JS_DupValue(ctx, kids.items[lo]);
        const last_n = JS_DupValue(ctx, kids.items[hi]);
        defer JS_FreeValue(ctx, first_n);
        defer JS_FreeValue(ctx, last_n);
        freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, container, &kids);
        const new_lo = findDirectChildIndexForJustify(ctx, container, kids.items, first_n);
        const new_hi = findDirectChildIndexForJustify(ctx, container, kids.items, last_n);
        if (new_lo < 0 || new_hi < new_lo) return;
        lo = @intCast(new_lo);
        hi = @intCast(new_hi);
    }

    // Don't merge into neighbor if we are indenting a blockquote itself
    let target_has_bq = false;
    let chk: usize = lo;
    while (chk <= hi) : (chk += 1) {
        if (getPropInt(ctx, kids.items[chk], "nodeType", 0) == 1) {
            const ct = getNodeTagLower(ctx, kids.items[chk], alloc);
            const is_bq = std.mem.eql(u8, ct, "blockquote");
            if (ct.len > 0) alloc.free(ct);
            if (is_bq) {
                target_has_bq = true;
                break;
            }
        }
    }

    let prev_bq_idx_opt: usize? = null;
    let next_bq_idx_opt: usize? = null;
    if (!target_has_bq) {
        if (lo > 0) {
            let p: usize = lo;
            while (p > 0) {
                p -= 1;
                if (indentIsWhitespaceText(ctx, kids.items[p], alloc)) continue;
                if (indentIsSimpleBlockquote(ctx, kids.items[p], alloc)) prev_bq_idx_opt = p;
                break;
            }
        }
        if (hi + 1 < kids.items.len) {
            let n: usize = hi + 1;
            while (n < kids.items.len) : (n += 1) {
                if (indentIsWhitespaceText(ctx, kids.items[n], alloc)) continue;
                if (indentIsSimpleBlockquote(ctx, kids.items[n], alloc)) next_bq_idx_opt = n;
                break;
            }
        }
    }

    let bq = jsNull();
    let base_off: i32 = 0;

    if (p_idx := prev_bq_idx_opt) {
        const prev_bq = kids.items[p_idx];
        bq = JS_DupValue(ctx, prev_bq);
        const prev_last = getPropCStr(ctx, prev_bq, "lastChild");
        if (indentNeedBrBetween(ctx, prev_last, kids.items[lo], alloc)) {
            const br = fbCreateElem(ctx, doc, ce_fn, "br");
            if (jsIsObj(br)) {
                delAppendChild(ctx, prev_bq, br);
                JS_FreeValue(ctx, br);
            }
        }
        JS_FreeValue(ctx, prev_last);
        base_off = delGetChildCount(ctx, prev_bq);
        let k: usize = p_idx + 1;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, prev_bq, kids.items[k]);
        }
        if (n_idx := next_bq_idx_opt) {
            const next_bq = kids.items[n_idx];
            const next_first = getPropCStr(ctx, next_bq, "firstChild");
            if (indentNeedBrBetween(ctx, kids.items[hi], next_first, alloc)) {
                const br2 = fbCreateElem(ctx, doc, ce_fn, "br");
                if (jsIsObj(br2)) {
                    delAppendChild(ctx, prev_bq, br2);
                    JS_FreeValue(ctx, br2);
                }
            }
            JS_FreeValue(ctx, next_first);
            let w: usize = hi + 1;
            while (w < n_idx) : (w += 1) {
                delAppendChild(ctx, prev_bq, kids.items[w]);
            }
            fbMoveAllChildren(ctx, next_bq, prev_bq);
            delRemoveChild(ctx, container, next_bq);
        }
    } else if (n_idx := next_bq_idx_opt) {
        const next_bq = kids.items[n_idx];
        bq = JS_DupValue(ctx, next_bq);
        const first_ch = getPropCStr(ctx, next_bq, "firstChild");
        defer JS_FreeValue(ctx, first_ch);
        let k: usize = lo;
        while (k < n_idx) : (k += 1) {
            fbInsertBefore(ctx, next_bq, kids.items[k], first_ch);
        }
        if (indentNeedBrBetween(ctx, kids.items[hi], first_ch, alloc)) {
            const br = fbCreateElem(ctx, doc, ce_fn, "br");
            if (jsIsObj(br)) {
                fbInsertBefore(ctx, next_bq, br, first_ch);
                JS_FreeValue(ctx, br);
            }
        }
    } else {
        const new_bq = indentCreateBlockquote(ctx, doc, ce_fn, style_with_css);
        if (!jsIsObj(new_bq)) return;
        bq = new_bq;
        fbInsertBefore(ctx, container, new_bq, kids.items[lo]);
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, new_bq, kids.items[k]);
        }
    }
    defer JS_FreeValue(ctx, bq);

    if (jsStrictEq(sc, ec) && jsStrictEq(sc, container) && jsIsObj(bq)) {
        if (eo > so) {
            const cnt: i32 = @intCast(hi - lo + 1);
            setRangeEndpoints(ctx, range, bq, base_off, bq, base_off + cnt);
        } else {
            const rel: i32 = so - @as(i32, @intCast(lo));
            const clamped: i32 = if (rel < 0) 0 else rel;
            setRangeEndpoints(ctx, range, bq, base_off + clamped, bq, base_off + clamped);
        }
    }
}

fn performIndent(ctx: *JSContext, doc: JSValue, range: JSValue, style_with_css: bool): bool {
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) return true;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return true;

    // Special Case 1: collapsed caret adjacent to <br> inside <p> or inline element (e.g. <p>{}<br>foo</p>, <p>foo<br>{}</p>, <span>{}<br>foo</span>bar, <span>foo<br>{}</span>bar)
    if (jsStrictEq(sc, ec) && so == eo && getPropInt(ctx, sc, "nodeType", 0) == 1 && !jsStrictEq(sc, host)) {
        let skids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &skids);
        collectNodeChildren(ctx, sc, &skids);
        const s_parent = getPropCStr(ctx, sc, "parentNode");
        defer JS_FreeValue(ctx, s_parent);
        const sc_is_block = isBlockNodeForEditing(ctx, sc);
        if (jsIsObj(s_parent) && isNodeEditable(ctx, sc)) {
            const uso: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            if (uso < skids.items.len && delIsBrNode(ctx, skids.items[uso], alloc) && uso + 1 < skids.items.len && uso == 0) {
                const bq = indentCreateBlockquote(ctx, doc, ce_fn, style_with_css);
                if (jsIsObj(bq)) {
                    fbInsertBefore(ctx, s_parent, bq, sc);
                    delAppendChild(ctx, bq, skids.items[uso]);
                    setRangeEndpoints(ctx, range, bq, 0, bq, 0);
                    JS_FreeValue(ctx, bq);
                    return true;
                }
            }
            if (uso > 0 && uso == skids.items.len && delIsBrNode(ctx, skids.items[uso - 1], alloc)) {
                delRemoveChild(ctx, sc, skids.items[uso - 1]);
                if (!sc_is_block) {
                    // e.g. <span>foo<br>{}</span>bar -> <span>foo{}</span><blockquote>bar</blockquote>
                    let pkids = std.ArrayListUnmanaged(JSValue).empty;
                    defer freeJSValueList(ctx, &pkids);
                    collectNodeChildren(ctx, s_parent, &pkids);
                    const sc_idx = findDirectChildIndexForJustify(ctx, s_parent, pkids.items, sc);
                    if (sc_idx >= 0) {
                        const next_i: usize = @intCast(sc_idx + 1);
                        if (next_i < pkids.items.len && !isBlockNodeForEditing(ctx, pkids.items[next_i])) {
                            let end_i = next_i;
                            while (end_i + 1 < pkids.items.len && !isBlockNodeForEditing(ctx, pkids.items[end_i + 1]) && !delIsBrNode(ctx, pkids.items[end_i + 1], alloc)) : (end_i += 1) {}
                            indentWrapChildrenInBlockquote(ctx, doc, ce_fn, s_parent, next_i, end_i, style_with_css, range, sc, ec, so - 1, eo - 1, alloc);
                            setRangeEndpoints(ctx, range, sc, so - 1, sc, so - 1);
                            return true;
                        }
                    }
                    setRangeEndpoints(ctx, range, sc, so - 1, sc, so - 1);
                    return true;
                }
                setRangeEndpoints(ctx, range, sc, so - 1, sc, so - 1);
            }
        }
    }

    // Special Case 2: Table structural selections (<tr>, <tbody>, <table>)
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        const stag = getNodeTagLower(ctx, sc, alloc);
        defer if (stag.len > 0) alloc.free(stag);
        if (std.mem.eql(u8, stag, "tr")) {
            let tr_kids = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &tr_kids);
            collectNodeChildren(ctx, sc, &tr_kids);
            const lo_t: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            const hi_t: usize = @intCast(eo - 1);
            let k: usize = lo_t;
            while (k <= hi_t && k < tr_kids.items.len) : (k += 1) {
                let ckids = std.ArrayListUnmanaged(JSValue).empty;
                defer freeJSValueList(ctx, &ckids);
                collectNodeChildren(ctx, tr_kids.items[k], &ckids);
                if (ckids.items.len > 0) {
                    indentWrapChildrenInBlockquote(ctx, doc, ce_fn, tr_kids.items[k], 0, ckids.items.len - 1, style_with_css, range, sc, ec, so, eo, alloc);
                }
            }
            return true;
        }
        if (std.mem.eql(u8, stag, "tbody") || std.mem.eql(u8, stag, "thead") || std.mem.eql(u8, stag, "tfoot") || std.mem.eql(u8, stag, "table")) {
            let tbl = JS_DupValue(ctx, sc);
            if (!std.mem.eql(u8, stag, "table")) {
                const tp = getPropCStr(ctx, sc, "parentNode");
                JS_FreeValue(ctx, tbl);
                tbl = tp;
            }
            defer JS_FreeValue(ctx, tbl);
            const tbl_p = getPropCStr(ctx, tbl, "parentNode");
            defer JS_FreeValue(ctx, tbl_p);
            if (jsIsObj(tbl_p) && isNodeEditable(ctx, tbl)) {
                let pkids = std.ArrayListUnmanaged(JSValue).empty;
                defer freeJSValueList(ctx, &pkids);
                collectNodeChildren(ctx, tbl_p, &pkids);
                const ti = findDirectChildIndexForJustify(ctx, tbl_p, pkids.items, tbl);
                if (ti >= 0) {
                    const uti: usize = @intCast(ti);
                    indentWrapChildrenInBlockquote(ctx, doc, ce_fn, tbl_p, uti, uti, style_with_css, range, sc, ec, so, eo, alloc);
                    return true;
                }
            }
        }
    }

    // Special Case 3: List indentation (<ol> / <ul> / <li>)
    // First find common ancestor of sc and ec
    let ca = indentFindCommonAncestor(ctx, sc, ec, host);
    // Walk up if ca is an inline element
    while (jsIsObj(ca) && !indentIsBoundaryContainer(ctx, ca, host, alloc) && !isBlockNodeForEditing(ctx, ca)) {
        const p = getPropCStr(ctx, ca, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, ca);
        ca = p;
    }

    // Check if ca is <ol>/<ul> or <li>
    if (jsIsObj(ca) && !jsStrictEq(ca, host) && getPropInt(ctx, ca, "nodeType", 0) == 1) {
        const ca_tag = getNodeTagLower(ctx, ca, alloc);
        const ca_is_li = std.mem.eql(u8, ca_tag, "li");
        const ca_is_list = indentIsListTag(ca_tag);
        if (ca_tag.len > 0) alloc.free(ca_tag);

        let list_target = jsNull();
        let norm_parent = jsNull();
        if (ca_is_list) {
            list_target = JS_DupValue(ctx, ca);
            norm_parent = getPropCStr(ctx, ca, "parentNode");
        } else if (ca_is_li) {
            const lp = getPropCStr(ctx, ca, "parentNode");
            if (jsIsObj(lp) && getPropInt(ctx, lp, "nodeType", 0) == 1) {
                const lpt = getNodeTagLower(ctx, lp, alloc);
                if (indentIsListTag(lpt)) {
                    list_target = JS_DupValue(ctx, lp);
                    norm_parent = getPropCStr(ctx, lp, "parentNode");
                }
                if (lpt.len > 0) alloc.free(lpt);
            }
            JS_FreeValue(ctx, lp);
        } else {
            // Check if ca is a block inside an <li> (e.g. <li><div>[foo]</div>bar</li>)
            let up = getPropCStr(ctx, ca, "parentNode");
            let up_g: usize = 0;
            while (jsIsObj(up) && !indentIsBoundaryContainer(ctx, up, host, alloc) && up_g < 16) : (up_g += 1) {
                const ut = getNodeTagLower(ctx, up, alloc);
                const is_li_u = std.mem.eql(u8, ut, "li");
                if (ut.len > 0) alloc.free(ut);
                if (is_li_u) {
                    const lp2 = getPropCStr(ctx, up, "parentNode");
                    if (jsIsObj(lp2) && getPropInt(ctx, lp2, "nodeType", 0) == 1) {
                        const lpt2 = getNodeTagLower(ctx, lp2, alloc);
                        if (indentIsListTag(lpt2)) {
                            list_target = JS_DupValue(ctx, lp2);
                            norm_parent = getPropCStr(ctx, lp2, "parentNode");
                        }
                        if (lpt2.len > 0) alloc.free(lpt2);
                    }
                    JS_FreeValue(ctx, lp2);
                    break;
                }
                const next_u = getPropCStr(ctx, up, "parentNode");
                JS_FreeValue(ctx, up);
                up = next_u;
            }
            JS_FreeValue(ctx, up);
        }
        defer JS_FreeValue(ctx, list_target);
        defer JS_FreeValue(ctx, norm_parent);

        if (jsIsObj(list_target) && !jsStrictEq(list_target, host)) {
            // If selection is directly on a <li> selecting nested <ol>/<ul> children
            // (e.g. <ol><li>foo{<ol><li>bar</ol>}<li>baz</ol>), remember the first/last
            // selected child before normalizing sublists lifts them into list_target.
            let li_sel_first = jsNull();
            let li_sel_last = jsNull();
            defer JS_FreeValue(ctx, li_sel_first);
            defer JS_FreeValue(ctx, li_sel_last);
            if (ca_is_li && jsStrictEq(sc, ec) && jsStrictEq(sc, ca) && eo > so) {
                let sk = std.ArrayListUnmanaged(JSValue).empty;
                defer freeJSValueList(ctx, &sk);
                collectNodeChildren(ctx, sc, &sk);
                const s_lo: usize = @intCast(if (so < 0) @as(i32, 0) else so);
                const s_hi: usize = @intCast(eo - 1);
                if (s_lo <= s_hi && s_hi < sk.items.len) {
                    let has_sublist_sel = false;
                    let sk_i: usize = s_lo;
                    while (sk_i <= s_hi) : (sk_i += 1) {
                        if (getPropInt(ctx, sk.items[sk_i], "nodeType", 0) == 1) {
                            const skt = getNodeTagLower(ctx, sk.items[sk_i], alloc);
                            const is_sl = indentIsListTag(skt);
                            if (skt.len > 0) alloc.free(skt);
                            if (is_sl) {
                                has_sublist_sel = true;
                                break;
                            }
                        }
                    }
                    if (has_sublist_sel) {
                        li_sel_first = JS_DupValue(ctx, sk.items[s_lo]);
                        li_sel_last = JS_DupValue(ctx, sk.items[s_hi]);
                    }
                }
            }

            // Normalize any parent list first if list_target is nested inside an <li> (e.g. <ol><li>foo<ol><li>[bar]</ol><li>baz</ol>)
            if (jsIsObj(norm_parent) && getPropInt(ctx, norm_parent, "nodeType", 0) == 1) {
                const npt = getNodeTagLower(ctx, norm_parent, alloc);
                const np_is_li = std.mem.eql(u8, npt, "li");
                if (npt.len > 0) alloc.free(npt);
                if (np_is_li) {
                    const gp_list = getPropCStr(ctx, norm_parent, "parentNode");
                    if (jsIsObj(gp_list) && getPropInt(ctx, gp_list, "nodeType", 0) == 1) {
                        const gpt = getNodeTagLower(ctx, gp_list, alloc);
                        if (indentIsListTag(gpt)) {
                            indentNormalizeSublistsOfList(ctx, doc, ce_fn, gp_list, sc, ec, alloc);
                        }
                        if (gpt.len > 0) alloc.free(gpt);
                    }
                    JS_FreeValue(ctx, gp_list);
                }
            }
            // Normalize sublists inside list_target itself
            indentNormalizeSublistsOfList(ctx, doc, ce_fn, list_target, sc, ec, alloc);

            // Recompute list_target if sc & ec now live in a promoted sublist or same list_target
            let lkids = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &lkids);
            collectNodeChildren(ctx, list_target, &lkids);
            if (lkids.items.len > 0) {
                let lo_l: usize = 0;
                let hi_l: usize = 0;
                let valid_l = false;
                if (jsIsObj(li_sel_first) && jsIsObj(li_sel_last)) {
                    const si_s = findDirectChildIndexForJustify(ctx, list_target, lkids.items, li_sel_first);
                    let ei_s = findDirectChildIndexForJustify(ctx, list_target, lkids.items, li_sel_last);
                    if (ei_s < 0) ei_s = si_s;
                    if (si_s >= 0) {
                        lo_l = @intCast(if (ei_s < si_s) ei_s else si_s);
                        hi_l = @intCast(if (ei_s > si_s) ei_s else si_s);
                        valid_l = true;
                    }
                } else if (jsStrictEq(sc, ec) && jsStrictEq(sc, list_target) && eo > so) {
                    lo_l = @intCast(if (so < 0) @as(i32, 0) else so);
                    hi_l = @intCast(eo - 1);
                    if (hi_l < lkids.items.len && lo_l <= hi_l) valid_l = true;
                } else {
                    const si_l = findDirectChildIndexForJustify(ctx, list_target, lkids.items, sc);
                    let ei_l = findDirectChildIndexForJustify(ctx, list_target, lkids.items, ec);
                    if (ei_l < 0) ei_l = si_l;
                    if (si_l >= 0) {
                        lo_l = @intCast(if (ei_l < si_l) ei_l else si_l);
                        hi_l = @intCast(if (ei_l > si_l) ei_l else si_l);
                        valid_l = true;
                    }
                }
                if (valid_l) {
                    // Check if ALL items (multiple) of a top-level list are selected -> wrap list_target in <blockquote>
                    let list_p_is_list = false;
                    const lp_cur = getPropCStr(ctx, list_target, "parentNode");
                    if (jsIsObj(lp_cur) && getPropInt(ctx, lp_cur, "nodeType", 0) == 1) {
                        const lpct = getNodeTagLower(ctx, lp_cur, alloc);
                        list_p_is_list = indentIsListTag(lpct);
                        if (lpct.len > 0) alloc.free(lpct);
                    }
                    if (lo_l == 0 && hi_l + 1 == lkids.items.len && hi_l > lo_l && !list_p_is_list && jsIsObj(lp_cur)) {
                        let pkids = std.ArrayListUnmanaged(JSValue).empty;
                        defer freeJSValueList(ctx, &pkids);
                        collectNodeChildren(ctx, lp_cur, &pkids);
                        const li_idx = findDirectChildIndexForJustify(ctx, lp_cur, pkids.items, list_target);
                        if (li_idx >= 0) {
                            const uli: usize = @intCast(li_idx);
                            indentWrapChildrenInBlockquote(ctx, doc, ce_fn, lp_cur, uli, uli, style_with_css, range, sc, ec, so, eo, alloc);
                            JS_FreeValue(ctx, lp_cur);
                            JS_FreeValue(ctx, ca);
                            return true;
                        }
                    }
                    JS_FreeValue(ctx, lp_cur);
                    indentWrapListItemsRange(ctx, doc, ce_fn, list_target, lo_l, hi_l, range, sc, ec, so, eo, alloc);
                    JS_FreeValue(ctx, ca);
                    return true;
                }
            }
        }
    }

    // General Block / Inline indentation with <blockquote>
    defer JS_FreeValue(ctx, ca);
    if (!jsIsObj(ca)) return true;

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, ca, &kids);
    if (kids.items.len == 0) return true;

    let lo: usize = 0;
    let hi: usize = 0;

    if (jsStrictEq(sc, ec) && jsStrictEq(sc, ca)) {
        if (eo > so) {
            lo = @intCast(if (so < 0) @as(i32, 0) else so);
            hi = @intCast(eo - 1);
            if (hi >= kids.items.len) hi = kids.items.len - 1;
            if (lo > hi) return true;
        } else {
            const uso_raw: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            const uso: usize = if (uso_raw > kids.items.len) kids.items.len else uso_raw;
            let anchor_opt: usize? = null;
            if (uso < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[uso]) && !delIsBrNode(ctx, kids.items[uso], alloc)) {
                anchor_opt = uso;
            } else if (uso > 0 && !isBlockNodeForEditing(ctx, kids.items[uso - 1]) && !delIsBrNode(ctx, kids.items[uso - 1], alloc)) {
                anchor_opt = uso - 1;
            }
            if (a_idx := anchor_opt) {
                lo = a_idx;
                hi = a_idx;
                while (lo > 0 && !isBlockNodeForEditing(ctx, kids.items[lo - 1]) && !delIsBrNode(ctx, kids.items[lo - 1], alloc)) : (lo -= 1) {}
                while (hi + 1 < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[hi + 1]) && !delIsBrNode(ctx, kids.items[hi + 1], alloc)) : (hi += 1) {}
            } else {
                // Collapsed between block nodes (e.g. <p>foo</p>{}<p>bar</p>): no-op
                return true;
            }
        }
    } else {
        const si = findDirectChildIndexForJustify(ctx, ca, kids.items, sc);
        let ei = findDirectChildIndexForJustify(ctx, ca, kids.items, ec);
        if (si < 0 && ei < 0) return true;
        const s_eff = if (si >= 0) si else ei;
        const e_eff = if (ei >= 0) ei else si;
        lo = @intCast(if (e_eff < s_eff) e_eff else s_eff);
        hi = @intCast(if (e_eff > s_eff) e_eff else s_eff);

        if (!isBlockNodeForEditing(ctx, kids.items[lo]) && !delIsBrNode(ctx, kids.items[lo], alloc)) {
            while (lo > 0 && !isBlockNodeForEditing(ctx, kids.items[lo - 1]) && !delIsBrNode(ctx, kids.items[lo - 1], alloc)) : (lo -= 1) {}
        }
        if (!isBlockNodeForEditing(ctx, kids.items[hi]) && !delIsBrNode(ctx, kids.items[hi], alloc)) {
            while (hi + 1 < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[hi + 1]) && !delIsBrNode(ctx, kids.items[hi + 1], alloc)) : (hi += 1) {}
        }
    }

    // Promote container if ALL children of a non-boundary container are selected
    let promo_guard: usize = 0;
    while (!indentIsBoundaryContainer(ctx, ca, host, alloc) && lo == 0 && hi + 1 == kids.items.len && promo_guard < 32) : (promo_guard += 1) {
        const p = getPropCStr(ctx, ca, "parentNode");
        if (!jsIsObj(p) || !isNodeEditable(ctx, ca)) {
            JS_FreeValue(ctx, p);
            break;
        }
        let pkids = std.ArrayListUnmanaged(JSValue).empty;
        collectNodeChildren(ctx, p, &pkids);
        const idx = findDirectChildIndexForJustify(ctx, p, pkids.items, ca);
        if (idx < 0) {
            freeJSValueList(ctx, &pkids);
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, ca);
        ca = p;
        freeJSValueList(ctx, &kids);
        kids = pkids;
        lo = @intCast(idx);
        hi = @intCast(idx);
    }

    indentWrapChildrenInBlockquote(ctx, doc, ce_fn, ca, lo, hi, style_with_css, range, sc, ec, so, eo, alloc);
    return true;
}

// ============================================================================
// insertOrderedList / insertUnorderedList (W3C ExecCommand spec)
// ============================================================================

fn listCmdTargetTag(cmd: []const u8): []const u8 {
    if (std.mem.eql(u8, cmd, "insertorderedlist")) return "ol";
    if (std.mem.eql(u8, cmd, "insertunorderedlist")) return "ul";
    return "";
}

fn isToggleListCommand(cmd: []const u8): bool {
    return std.mem.eql(u8, cmd, "insertorderedlist") || std.mem.eql(u8, cmd, "insertunorderedlist");
}

fn isNodeInListTag(ctx: *JSContext, node: JSValue, target_tag: []const u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, host) && g < 128) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_l = indentIsListTag(tag);
            const matches = std.mem.eql(u8, tag, target_tag);
            if (tag.len > 0) alloc.free(tag);
            if (is_l) {
                JS_FreeValue(ctx, cur);
                return matches;
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn listIsSectionBoundary(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || jsStrictEq(node, host)) return true;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const ok = std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "dt") || std.mem.eql(u8, tag, "dd") ||
        std.mem.eql(u8, tag, "blockquote");
    if (tag.len > 0) alloc.free(tag);
    return ok;
}

fn listMergeWithAdjacentSameTag(ctx: *JSContext, list_el: JSValue, target_tag: []const u8, alloc: std.mem.Allocator) {
    const parent = getPropCStr(ctx, list_el, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;

    // Merge into previous sibling of same tag (moving intervening whitespace into list)
    let ws_prev = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &ws_prev);
    let prev = getPropCStr(ctx, list_el, "previousSibling");
    while (jsIsObj(prev) && indentIsWhitespaceText(ctx, prev, alloc)) {
        const pp = getPropCStr(ctx, prev, "previousSibling");
        ws_prev.append(alloc, prev) catch JS_FreeValue(ctx, prev);
        prev = pp;
    }
    defer JS_FreeValue(ctx, prev);
    let active_list = JS_DupValue(ctx, list_el);
    defer JS_FreeValue(ctx, active_list);

    if (jsIsObj(prev) && getPropInt(ctx, prev, "nodeType", 0) == 1) {
        const pt = getNodeTagLower(ctx, prev, alloc);
        const same_p = std.mem.eql(u8, pt, target_tag);
        if (pt.len > 0) alloc.free(pt);
        if (same_p) {
            let wpi = ws_prev.items.len;
            while (wpi > 0) {
                wpi -= 1;
                delAppendChild(ctx, prev, ws_prev.items[wpi]);
            }
            fbMoveAllChildren(ctx, list_el, prev);
            delRemoveChild(ctx, parent, list_el);
            JS_FreeValue(ctx, active_list);
            active_list = JS_DupValue(ctx, prev);
        }
    }

    // Merge next sibling of same tag into active_list (moving intervening whitespace into list)
    let ws_next = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &ws_next);
    let next = getPropCStr(ctx, active_list, "nextSibling");
    while (jsIsObj(next) && indentIsWhitespaceText(ctx, next, alloc)) {
        const nn = getPropCStr(ctx, next, "nextSibling");
        ws_next.append(alloc, next) catch JS_FreeValue(ctx, next);
        next = nn;
    }
    defer JS_FreeValue(ctx, next);

    if (jsIsObj(next) && getPropInt(ctx, next, "nodeType", 0) == 1) {
        const nt = getNodeTagLower(ctx, next, alloc);
        const same_n = std.mem.eql(u8, nt, target_tag);
        if (nt.len > 0) alloc.free(nt);
        if (same_n) {
            let wni: usize = 0;
            while (wni < ws_next.items.len) : (wni += 1) {
                delAppendChild(ctx, active_list, ws_next.items[wni]);
            }
            fbMoveAllChildren(ctx, next, active_list);
            delRemoveChild(ctx, parent, next);
        }
    }
}

fn listIsInSubtree(ctx: *JSContext, root: JSValue, node: JSValue): bool {
    if (!jsIsObj(root) || !jsIsObj(node)) return false;
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 128) : (g += 1) {
        if (jsStrictEq(cur, root)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn listRestoreRangeIfConnected(ctx: *JSContext, range: JSValue, host: JSValue, sc: JSValue, so: i32, ec: JSValue, eo: i32) {
    if (listIsInSubtree(ctx, host, sc) && listIsInSubtree(ctx, host, ec)) {
        setRangeEndpoints(ctx, range, sc, so, ec, eo);
    }
}

fn listNormalizeAllSublists(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    list_el: JSValue,
    alloc: std.mem.Allocator,
    depth: usize,
) {
    if (depth >= 16 || !jsIsObj(list_el)) return;
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, list_el, &kids);

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        const tag = getNodeTagLower(ctx, ch, alloc);
        const is_li = std.mem.eql(u8, tag, "li");
        const is_sub_l = indentIsListTag(tag);
        if (tag.len > 0) alloc.free(tag);
        if (is_sub_l) {
            listNormalizeAllSublists(ctx, doc, ce_fn, ch, alloc, depth + 1);
            continue;
        }
        if (!is_li) continue;

        let lkids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &lkids);
        collectNodeChildren(ctx, ch, &lkids);

        let first_sub_opt: usize? = null;
        let k: usize = 0;
        while (k < lkids.items.len) : (k += 1) {
            if (getPropInt(ctx, lkids.items[k], "nodeType", 0) == 1) {
                const kt = getNodeTagLower(ctx, lkids.items[k], alloc);
                const is_l = indentIsListTag(kt);
                if (kt.len > 0) alloc.free(kt);
                if (is_l) {
                    first_sub_opt = k;
                    break;
                }
            }
        }
        let first_sub: usize = 0;
        if (v := first_sub_opt) {
            first_sub = v;
        } else continue;

        const next_sib = getPropCStr(ctx, ch, "nextSibling");
        defer JS_FreeValue(ctx, next_sib);

        let m: usize = first_sub;
        while (m < lkids.items.len) {
            let m_is_list = false;
            if (getPropInt(ctx, lkids.items[m], "nodeType", 0) == 1) {
                const mt = getNodeTagLower(ctx, lkids.items[m], alloc);
                m_is_list = indentIsListTag(mt);
                if (mt.len > 0) alloc.free(mt);
            }
            if (m_is_list) {
                fbInsertBefore(ctx, list_el, lkids.items[m], next_sib);
                listNormalizeAllSublists(ctx, doc, ce_fn, lkids.items[m], alloc, depth + 1);
                m += 1;
            } else {
                const new_li = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(new_li)) {
                    fbInsertBefore(ctx, list_el, new_li, next_sib);
                    while (m < lkids.items.len) {
                        let cur_is_list = false;
                        if (getPropInt(ctx, lkids.items[m], "nodeType", 0) == 1) {
                            const ct = getNodeTagLower(ctx, lkids.items[m], alloc);
                            cur_is_list = indentIsListTag(ct);
                            if (ct.len > 0) alloc.free(ct);
                        }
                        if (cur_is_list) break;
                        delAppendChild(ctx, new_li, lkids.items[m]);
                        m += 1;
                    }
                    JS_FreeValue(ctx, new_li);
                } else {
                    m += 1;
                }
            }
        }
        if (first_sub == 0) {
            delRemoveChild(ctx, list_el, ch);
        }
    }
}

fn listNormalizeSublistsForRange(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    list_el: JSValue,
    endpoints: []const JSValue,
    alloc: std.mem.Allocator,
    depth: usize,
) {
    if (depth >= 16 || !jsIsObj(list_el)) return;
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, list_el, &kids);
    if (kids.items.len == 0) return;

    let lo: usize = 0;
    let hi: usize = kids.items.len - 1;
    if (endpoints.len >= 2) {
        const si = findDirectChildIndexForJustify(ctx, list_el, kids.items, endpoints[0]);
        const ei = findDirectChildIndexForJustify(ctx, list_el, kids.items, endpoints[1]);
        if (si >= 0 && ei >= 0) {
            lo = @intCast(if (ei < si) ei else si);
            hi = @intCast(if (ei > si) ei else si);
        } else if (si >= 0) {
            lo = @intCast(si);
            hi = @intCast(si);
        } else if (ei >= 0) {
            lo = @intCast(ei);
            hi = @intCast(ei);
        }
    }

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        const in_span = (i >= lo && i <= hi) || rfNodeContainsAny(ctx, ch, endpoints);
        if (!in_span) continue;

        const tag = getNodeTagLower(ctx, ch, alloc);
        const is_li = std.mem.eql(u8, tag, "li");
        const is_sub_l = indentIsListTag(tag);
        if (tag.len > 0) alloc.free(tag);
        if (is_sub_l) {
            listNormalizeSublistsForRange(ctx, doc, ce_fn, ch, endpoints, alloc, depth + 1);
            continue;
        }
        if (!is_li) continue;

        let lkids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &lkids);
        collectNodeChildren(ctx, ch, &lkids);

        let first_sub_opt: usize? = null;
        let k: usize = 0;
        while (k < lkids.items.len) : (k += 1) {
            if (getPropInt(ctx, lkids.items[k], "nodeType", 0) == 1) {
                const kt = getNodeTagLower(ctx, lkids.items[k], alloc);
                const is_l = indentIsListTag(kt);
                if (kt.len > 0) alloc.free(kt);
                if (is_l) {
                    first_sub_opt = k;
                    break;
                }
            }
        }
        let first_sub: usize = 0;
        if (v := first_sub_opt) {
            first_sub = v;
        } else continue;

        const next_sib = getPropCStr(ctx, ch, "nextSibling");
        defer JS_FreeValue(ctx, next_sib);

        let m: usize = first_sub;
        while (m < lkids.items.len) {
            let m_is_list = false;
            if (getPropInt(ctx, lkids.items[m], "nodeType", 0) == 1) {
                const mt = getNodeTagLower(ctx, lkids.items[m], alloc);
                m_is_list = indentIsListTag(mt);
                if (mt.len > 0) alloc.free(mt);
            }
            if (m_is_list) {
                fbInsertBefore(ctx, list_el, lkids.items[m], next_sib);
                listNormalizeSublistsForRange(ctx, doc, ce_fn, lkids.items[m], endpoints, alloc, depth + 1);
                m += 1;
            } else {
                const new_li = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(new_li)) {
                    fbInsertBefore(ctx, list_el, new_li, next_sib);
                    while (m < lkids.items.len) {
                        let cur_is_list = false;
                        if (getPropInt(ctx, lkids.items[m], "nodeType", 0) == 1) {
                            const ct = getNodeTagLower(ctx, lkids.items[m], alloc);
                            cur_is_list = indentIsListTag(ct);
                            if (ct.len > 0) alloc.free(ct);
                        }
                        if (cur_is_list) break;
                        delAppendChild(ctx, new_li, lkids.items[m]);
                        m += 1;
                    }
                    JS_FreeValue(ctx, new_li);
                } else {
                    m += 1;
                }
            }
        }
        if (first_sub == 0) {
            delRemoveChild(ctx, list_el, ch);
        }
    }
}

fn listReplaceTagInPlace(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, elem: JSValue, target_tag: []const u8): JSValue {
    const parent = getPropCStr(ctx, elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return jsNull();
    const rep = fbCreateElem(ctx, doc, ce_fn, target_tag);
    if (!jsIsObj(rep)) return jsNull();
    fbInsertBefore(ctx, parent, rep, elem);
    fbMoveAllChildren(ctx, elem, rep);
    delRemoveChild(ctx, parent, elem);
    return rep;
}

fn listConvertSublistsTouchingRange(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    root: JSValue,
    target_tag: []const u8,
    endpoints: []const JSValue,
    all_selected: bool,
    alloc: std.mem.Allocator,
    depth: usize,
) {
    if (depth >= 16 || !jsIsObj(root)) return;
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, root, &kids);

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        const touches = all_selected || rfNodeContainsAny(ctx, ch, endpoints);
        if (!touches) continue;

        const ctag = getNodeTagLower(ctx, ch, alloc);
        const is_l = indentIsListTag(ctag);
        const is_opp = is_l && !std.mem.eql(u8, ctag, target_tag);
        if (ctag.len > 0) alloc.free(ctag);

        if (is_opp) {
            const rep = listReplaceTagInPlace(ctx, doc, ce_fn, ch, target_tag);
            if (jsIsObj(rep)) {
                listConvertSublistsTouchingRange(ctx, doc, ce_fn, rep, target_tag, endpoints, all_selected, alloc, depth + 1);
                JS_FreeValue(ctx, rep);
            }
        } else {
            listConvertSublistsTouchingRange(ctx, doc, ce_fn, ch, target_tag, endpoints, all_selected, alloc, depth + 1);
        }
    }
}

fn listHasSingleNonWsChild(ctx: *JSContext, parent: JSValue, child: JSValue, alloc: std.mem.Allocator): bool {
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, parent, &kids);
    let non_ws_cnt: usize = 0;
    let found_child = false;
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        if (indentIsWhitespaceText(ctx, kids.items[i], alloc)) continue;
        non_ws_cnt += 1;
        if (jsStrictEq(kids.items[i], child)) found_child = true;
    }
    return non_ws_cnt == 1 && found_child;
}

fn listOutdentSingleLiOneLevel(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    li: JSValue,
    default_sep: []const u8,
    alloc: std.mem.Allocator,
) {
    const lp = getPropCStr(ctx, li, "parentNode");
    defer JS_FreeValue(ctx, lp);
    if (!jsIsObj(lp) || getPropInt(ctx, lp, "nodeType", 0) != 1) return;
    const lpt = getNodeTagLower(ctx, lp, alloc);
    const lp_is_list = indentIsListTag(lpt);
    if (lpt.len > 0) alloc.free(lpt);
    if (!lp_is_list) return;

    const gp = getPropCStr(ctx, lp, "parentNode");
    defer JS_FreeValue(ctx, gp);
    if (!jsIsObj(gp)) return;

    let gp_is_list = false;
    if (getPropInt(ctx, gp, "nodeType", 0) == 1) {
        const gpt = getNodeTagLower(ctx, gp, alloc);
        gp_is_list = indentIsListTag(gpt);
        if (gpt.len > 0) alloc.free(gpt);
    }

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, lp, &kids);
    const idx = findDirectChildIndexForJustify(ctx, lp, kids.items, li);
    if (idx < 0) return;
    const uidx: usize = @intCast(idx);

    if (uidx == 0) {
        fbInsertBefore(ctx, gp, li, lp);
        if (!gp_is_list) {
            outdentFixDisallowedLi(ctx, doc, ce_fn, li, default_sep);
        }
    } else {
        const l_next = getPropCStr(ctx, lp, "nextSibling");
        defer JS_FreeValue(ctx, l_next);
        fbInsertBefore(ctx, gp, li, l_next);
        if (!gp_is_list) {
            outdentFixDisallowedLi(ctx, doc, ce_fn, li, default_sep);
        }
        if (uidx + 1 < kids.items.len) {
            const tail_list = rfCloneShallowWithoutId(ctx, lp);
            if (jsIsObj(tail_list)) {
                let t: usize = uidx + 1;
                while (t < kids.items.len) : (t += 1) {
                    delAppendChild(ctx, tail_list, kids.items[t]);
                }
                fbInsertBefore(ctx, gp, tail_list, l_next);
                JS_FreeValue(ctx, tail_list);
            }
        }
    }

    const rem_fc = getPropCStr(ctx, lp, "firstChild");
    const empty_lp = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (empty_lp) delRemoveChild(ctx, gp, lp);
}

fn listCollectDescendantLis(ctx: *JSContext, node: JSValue, out: *std.ArrayListUnmanaged(JSValue), alloc: std.mem.Allocator, depth: usize) {
    if (depth >= 16 || !jsIsObj(node)) return;
    if (getPropInt(ctx, node, "nodeType", 0) == 1) {
        const tag = getNodeTagLower(ctx, node, alloc);
        const is_li = std.mem.eql(u8, tag, "li");
        if (tag.len > 0) alloc.free(tag);
        if (is_li) {
            let dup = false;
            let di: usize = 0;
            while (di < out.items.len) : (di += 1) {
                if (jsStrictEq(out.items[di], node)) {
                    dup = true;
                    break;
                }
            }
            if (!dup) out.append(alloc, JS_DupValue(ctx, node)) catch {};
            return;
        }
    }
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, node, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        listCollectDescendantLis(ctx, kids.items[i], out, alloc, depth + 1);
    }
}

fn listFindNearestAncestorLi(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): JSValue {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, host) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_li = std.mem.eql(u8, tag, "li");
            if (tag.len > 0) alloc.free(tag);
            if (is_li) return cur;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn listPerformToggleOff(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    range: JSValue,
    host: JSValue,
    sc: JSValue,
    so: i32,
    ec: JSValue,
    eo: i32,
    default_sep: []const u8,
    alloc: std.mem.Allocator,
): bool {
    // 1. Find outermost ancestor list of sc inside host and normalize all sublists
    let outer_list = jsNull();
    {
        let cur = JS_DupValue(ctx, sc);
        let g: usize = 0;
        while (jsIsObj(cur) && !jsStrictEq(cur, host) && g < 64) : (g += 1) {
            if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
                const t = getNodeTagLower(ctx, cur, alloc);
                const is_l = indentIsListTag(t);
                if (t.len > 0) alloc.free(t);
                if (is_l) {
                    JS_FreeValue(ctx, outer_list);
                    outer_list = JS_DupValue(ctx, cur);
                }
            }
            const next = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = next;
        }
        JS_FreeValue(ctx, cur);
    }
    defer JS_FreeValue(ctx, outer_list);

    if (jsIsObj(outer_list)) {
        let epair_off: [2]JSValue = [sc, ec];
        listNormalizeSublistsForRange(ctx, doc, ce_fn, outer_list, epair_off[0..2], alloc, 0);
        listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
    }

    // 2. Collect all leaf <li> elements touched by the selection in document order
    let lis = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &lis);

    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        const stag = getNodeTagLower(ctx, sc, alloc);
        const sc_is_list = indentIsListTag(stag);
        if (stag.len > 0) alloc.free(stag);
        if (sc_is_list) {
            let sk = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &sk);
            collectNodeChildren(ctx, sc, &sk);
            const lo_s: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            const hi_s: usize = @intCast(eo - 1);
            let k: usize = lo_s;
            while (k <= hi_s && k < sk.items.len) : (k += 1) {
                listCollectDescendantLis(ctx, sk.items[k], &lis, alloc, 0);
            }
        }
    }

    if (lis.items.len == 0) {
        let sel_texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &sel_texts);
        collectRangeTextNodes(ctx, range, &sel_texts);
        if (sel_texts.items.len > 0) {
            let ti: usize = 0;
            while (ti < sel_texts.items.len) : (ti += 1) {
                if (!isNodeEditable(ctx, sel_texts.items[ti])) continue;
                if (isInvisibleWhitespaceTextNode(ctx, sel_texts.items[ti])) continue;
                const li = listFindNearestAncestorLi(ctx, sel_texts.items[ti], host, alloc);
                if (jsIsObj(li)) {
                    let dup = false;
                    let di: usize = 0;
                    while (di < lis.items.len) : (di += 1) {
                        if (jsStrictEq(lis.items[di], li)) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) {
                        lis.append(alloc, li) catch JS_FreeValue(ctx, li);
                    } else {
                        JS_FreeValue(ctx, li);
                    }
                }
            }
        }
        if (lis.items.len == 0) {
            const li = listFindNearestAncestorLi(ctx, sc, host, alloc);
            if (jsIsObj(li)) {
                lis.append(alloc, li) catch JS_FreeValue(ctx, li);
            }
        }
    }

    if (lis.items.len == 0) {
        const res = performOutdent(ctx, doc, range, default_sep);
        listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
        return res;
    }

    // 3. Outdent each selected <li> by one level
    if (isNodeInShadowRoot(ctx, host)) {
        let li_s: usize = 0;
        while (li_s < lis.items.len) : (li_s += 1) {
            const cur_li = lis.items[li_s];
            const lp = getPropCStr(ctx, cur_li, "parentNode");
            if (!jsIsObj(lp) || getPropInt(ctx, lp, "nodeType", 0) != 1) {
                JS_FreeValue(ctx, lp);
                continue;
            }
            const gp = getPropCStr(ctx, lp, "parentNode");
            if (!jsIsObj(gp)) {
                JS_FreeValue(ctx, gp);
                JS_FreeValue(ctx, lp);
                continue;
            }
            let lkids = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &lkids);
            collectNodeChildren(ctx, cur_li, &lkids);
            let ci: usize = 0;
            while (ci < lkids.items.len) : (ci += 1) {
                fbInsertBefore(ctx, gp, lkids.items[ci], lp);
            }
            const next_li = getPropCStr(ctx, cur_li, "nextSibling");
            const has_more = jsIsObj(next_li) || (li_s + 1 < lis.items.len);
            JS_FreeValue(ctx, next_li);
            if (has_more) {
                const br = lbCreateBr(ctx, doc, ce_fn);
                if (jsIsObj(br)) {
                    fbInsertBefore(ctx, gp, br, lp);
                    JS_FreeValue(ctx, br);
                }
            }
            delRemoveChild(ctx, lp, cur_li);
            const rem_fc = getPropCStr(ctx, lp, "firstChild");
            const lp_empty = !jsIsObj(rem_fc);
            JS_FreeValue(ctx, rem_fc);
            if (lp_empty) delRemoveChild(ctx, gp, lp);
            JS_FreeValue(ctx, gp);
            JS_FreeValue(ctx, lp);
        }
        listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
        return true;
    }

    let li_i: usize = 0;
    while (li_i < lis.items.len) : (li_i += 1) {
        listOutdentSingleLiOneLevel(ctx, doc, ce_fn, lis.items[li_i], default_sep, alloc);
    }

    // 4. Restore range endpoints so queryCommandState / queryCommandIndeterm stay accurate
    listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
    return true;
}

fn listConvertItemsRangeToTag(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    src_list: JSValue,
    lo: usize,
    hi: usize,
    target_tag: []const u8,
    sc: JSValue,
    ec: JSValue,
    alloc: std.mem.Allocator,
): bool {
    const lp = getPropCStr(ctx, src_list, "parentNode");
    defer JS_FreeValue(ctx, lp);
    if (!jsIsObj(lp)) return false;

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, src_list, &kids);
    if (lo > hi || hi >= kids.items.len) return false;

    const new_list = fbCreateElem(ctx, doc, ce_fn, target_tag);
    if (!jsIsObj(new_list)) return false;
    defer JS_FreeValue(ctx, new_list);

    let epair: [2]JSValue = [sc, ec];

    if (lo == 0) {
        fbInsertBefore(ctx, lp, new_list, src_list);
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, new_list, kids.items[k]);
        }
    } else {
        const l_next = getPropCStr(ctx, src_list, "nextSibling");
        defer JS_FreeValue(ctx, l_next);
        fbInsertBefore(ctx, lp, new_list, l_next);
        let k: usize = lo;
        while (k <= hi) : (k += 1) {
            delAppendChild(ctx, new_list, kids.items[k]);
        }
        if (hi + 1 < kids.items.len) {
            const tail_list = rfCloneShallowWithoutId(ctx, src_list);
            if (jsIsObj(tail_list)) {
                let t: usize = hi + 1;
                while (t < kids.items.len) : (t += 1) {
                    delAppendChild(ctx, tail_list, kids.items[t]);
                }
                fbInsertBefore(ctx, lp, tail_list, l_next);
                JS_FreeValue(ctx, tail_list);
            }
        }
    }

    // Also convert any nested opposite-tag sublists inside moved items touched by selection
    let moved_kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &moved_kids);
    collectNodeChildren(ctx, new_list, &moved_kids);
    let mk: usize = 0;
    while (mk < moved_kids.items.len) : (mk += 1) {
        const mc = moved_kids.items[mk];
        const mid_full = mk > 0 && mk + 1 < moved_kids.items.len;
        if (getPropInt(ctx, mc, "nodeType", 0) == 1) {
            const mct = getNodeTagLower(ctx, mc, alloc);
            const mc_is_l = indentIsListTag(mct);
            const mc_is_opp = mc_is_l && !std.mem.eql(u8, mct, target_tag);
            if (mct.len > 0) alloc.free(mct);
            if (mc_is_opp && (mid_full || rfNodeContainsAny(ctx, mc, epair[0..2]))) {
                const rep = listReplaceTagInPlace(ctx, doc, ce_fn, mc, target_tag);
                if (jsIsObj(rep)) {
                    listConvertSublistsTouchingRange(ctx, doc, ce_fn, rep, target_tag, epair[0..2], mid_full, alloc, 0);
                    JS_FreeValue(ctx, rep);
                }
                continue;
            }
        }
        listConvertSublistsTouchingRange(ctx, doc, ce_fn, mc, target_tag, epair[0..2], mid_full, alloc, 0);
    }

    const rem_fc = getPropCStr(ctx, src_list, "firstChild");
    const empty_src = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (empty_src) delRemoveChild(ctx, lp, src_list);

    // If the entire src_list was converted and its parent is an opposite list with only new_list
    // as its sole non-whitespace child (e.g. <ul><ul><li>[foo]</ul></ul>), convert ancestor lists too.
    let cur_el = JS_DupValue(ctx, new_list);
    defer JS_FreeValue(ctx, cur_el);
    if (empty_src) {
        let up_g: usize = 0;
        while (up_g < 16) : (up_g += 1) {
            const cur_p = getPropCStr(ctx, cur_el, "parentNode");
            if (!jsIsObj(cur_p) || getPropInt(ctx, cur_p, "nodeType", 0) != 1) {
                JS_FreeValue(ctx, cur_p);
                break;
            }
            const cpt = getNodeTagLower(ctx, cur_p, alloc);
            const cp_is_opp = indentIsListTag(cpt) && !std.mem.eql(u8, cpt, target_tag);
            if (cpt.len > 0) alloc.free(cpt);
            if (!cp_is_opp || !listHasSingleNonWsChild(ctx, cur_p, cur_el, alloc)) {
                JS_FreeValue(ctx, cur_p);
                break;
            }
            const rep_p = listReplaceTagInPlace(ctx, doc, ce_fn, cur_p, target_tag);
            JS_FreeValue(ctx, cur_p);
            if (!jsIsObj(rep_p)) break;
            JS_FreeValue(ctx, cur_el);
            cur_el = rep_p;
        }
    }

    // Check if any moved <li> retains a direct nested <ol>/<ul> child
    let moved_li_has_sublist = false;
    {
        let chk_i: usize = 0;
        while (chk_i < moved_kids.items.len && !moved_li_has_sublist) : (chk_i += 1) {
            const mc = moved_kids.items[chk_i];
            if (getPropInt(ctx, mc, "nodeType", 0) != 1) continue;
            const mct = getNodeTagLower(ctx, mc, alloc);
            const mc_is_li = std.mem.eql(u8, mct, "li");
            if (mct.len > 0) alloc.free(mct);
            if (!mc_is_li) continue;
            let li_kids = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &li_kids);
            collectNodeChildren(ctx, mc, &li_kids);
            let lk_i: usize = 0;
            while (lk_i < li_kids.items.len) : (lk_i += 1) {
                if (getPropInt(ctx, li_kids.items[lk_i], "nodeType", 0) == 1) {
                    const lkt = getNodeTagLower(ctx, li_kids.items[lk_i], alloc);
                    const lk_is_l = indentIsListTag(lkt);
                    if (lkt.len > 0) alloc.free(lkt);
                    if (lk_is_l) {
                        moved_li_has_sublist = true;
                        break;
                    }
                }
            }
        }
    }

    listMergeWithAdjacentSameTag(ctx, cur_el, target_tag, alloc);
    return moved_li_has_sublist;
}

fn listCopyAttrsFromBlockToLi(ctx: *JSContext, src: JSValue, li: JSValue, list_el: JSValue, alloc: std.mem.Allocator) {
    const attrs = getPropCStr(ctx, src, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (!jsIsObj(attrs)) return;
    const alen = getPropInt(ctx, attrs, "length", 0);
    let i: i32 = 0;
    while (i < alen) : (i += 1) {
        const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
        if (jsIsObj(attr)) {
            const name_v = getPropCStr(ctx, attr, "name");
            const val_v = getPropCStr(ctx, attr, "value");
            if (ns := valueToSlice(ctx, name_v, alloc)) {
                defer alloc.free(ns);
                if (vs := valueToSlice(ctx, val_v, alloc)) {
                    defer alloc.free(vs);
                    if (std.ascii.eqlIgnoreCase(ns, "dir")) {
                        const existing = callGetAttributeLower(ctx, list_el, "dir", alloc);
                        if (existing == null) {
                            callSetAttribute(ctx, list_el, "dir", vs);
                        } else {
                            alloc.free(existing.?);
                        }
                    } else {
                        callSetAttribute(ctx, li, ns, vs);
                    }
                }
            }
            JS_FreeValue(ctx, name_v);
            JS_FreeValue(ctx, val_v);
        }
        JS_FreeValue(ctx, attr);
    }
}

fn listNodeIsAtStartOfBlock(ctx: *JSContext, target: JSValue, off: i32, block: JSValue): bool {
    if (off != 0) return false;
    if (jsStrictEq(target, block)) return true;
    let cur = JS_DupValue(ctx, target);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, block) && g < 32) : (g += 1) {
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            JS_FreeValue(ctx, cur);
            return false;
        }
        const fc = getPropCStr(ctx, p, "firstChild");
        const is_first = jsIsObj(fc) && jsStrictEq(fc, cur);
        JS_FreeValue(ctx, fc);
        if (!is_first) {
            JS_FreeValue(ctx, p);
            JS_FreeValue(ctx, cur);
            return false;
        }
        if (jsStrictEq(p, block)) {
            JS_FreeValue(ctx, p);
            JS_FreeValue(ctx, cur);
            return true;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn listWrapSingleContainerRange(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    container: JSValue,
    lo_in: usize,
    hi_in: usize,
    target_tag: []const u8,
    range: JSValue,
    sc: JSValue,
    ec: JSValue,
    so: i32,
    eo: i32,
    alloc: std.mem.Allocator,
) {
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);
    if (kids.items.len == 0 || lo_in > hi_in || hi_in >= kids.items.len) return;

    let lo = lo_in;
    let hi = hi_in;

    // Remove boundary <br> around inline run
    if (!isBlockNodeForEditing(ctx, kids.items[lo])) {
        let removed_br = false;
        if (hi + 1 < kids.items.len && delIsBrNode(ctx, kids.items[hi + 1], alloc)) {
            delRemoveChild(ctx, container, kids.items[hi + 1]);
            removed_br = true;
        }
        if (lo > 0 && delIsBrNode(ctx, kids.items[lo - 1], alloc)) {
            if (lo >= 2 && !delIsBrNode(ctx, kids.items[lo - 2], alloc) && !isBlockNodeForEditing(ctx, kids.items[lo - 2])) {
                delRemoveChild(ctx, container, kids.items[lo - 1]);
                removed_br = true;
            }
        }
        if (removed_br) {
            const fn0 = JS_DupValue(ctx, kids.items[lo]);
            const ln0 = JS_DupValue(ctx, kids.items[hi]);
            defer JS_FreeValue(ctx, fn0);
            defer JS_FreeValue(ctx, ln0);
            freeJSValueList(ctx, &kids);
            collectNodeChildren(ctx, container, &kids);
            const nlo = findDirectChildIndexForJustify(ctx, container, kids.items, fn0);
            const nhi = findDirectChildIndexForJustify(ctx, container, kids.items, ln0);
            if (nlo < 0 || nhi < nlo) return;
            lo = @intCast(nlo);
            hi = @intCast(nhi);
        }
    }

    const list_el = fbCreateElem(ctx, doc, ce_fn, target_tag);
    if (!jsIsObj(list_el)) return;
    defer JS_FreeValue(ctx, list_el);
    fbInsertBefore(ctx, container, list_el, kids.items[lo]);

    let first_li = jsNull();
    defer JS_FreeValue(ctx, first_li);

    let k: usize = lo;
    while (k <= hi) {
        const ch = kids.items[k];
        if (getPropInt(ctx, ch, "nodeType", 0) == 1) {
            const ctag = getNodeTagLower(ctx, ch, alloc);
            const is_l = indentIsListTag(ctag);
            const is_div = std.mem.eql(u8, ctag, "div");
            const is_p_div = std.mem.eql(u8, ctag, "p") || is_div;
            const is_bq = std.mem.eql(u8, ctag, "blockquote");
            if (ctag.len > 0) alloc.free(ctag);

            if (is_l) {
                fbMoveAllChildren(ctx, ch, list_el);
                delRemoveChild(ctx, container, ch);
                k += 1;
                continue;
            }
            if (is_p_div) {
                let keep_div_wrap = false;
                if (is_div && lo == hi) {
                    const fc_pd = getPropCStr(ctx, ch, "firstChild");
                    const lc_pd = getPropCStr(ctx, ch, "lastChild");
                    if (!jsIsObj(fc_pd) || (jsStrictEq(fc_pd, lc_pd) && delIsBrNode(ctx, fc_pd, alloc))) {
                        keep_div_wrap = true;
                    }
                    JS_FreeValue(ctx, fc_pd);
                    JS_FreeValue(ctx, lc_pd);
                }
                const li = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(li)) {
                    if (!jsIsObj(first_li)) first_li = JS_DupValue(ctx, li);
                    if (!keep_div_wrap) {
                        listCopyAttrsFromBlockToLi(ctx, ch, li, list_el, alloc);
                    }
                    fbMoveAllChildren(ctx, ch, li);
                    delAppendChild(ctx, list_el, li);
                    JS_FreeValue(ctx, li);
                }
                if (keep_div_wrap) {
                    delAppendChild(ctx, ch, list_el);
                } else {
                    delRemoveChild(ctx, container, ch);
                }
                k += 1;
                continue;
            }
            if (is_bq) {
                const sub_list = fbCreateElem(ctx, doc, ce_fn, target_tag);
                if (jsIsObj(sub_list)) {
                    let bkids = std.ArrayListUnmanaged(JSValue).empty;
                    defer freeJSValueList(ctx, &bkids);
                    collectNodeChildren(ctx, ch, &bkids);
                    let bi: usize = 0;
                    let moved_any = false;
                    let epair: [2]JSValue = [sc, ec];
                    while (bi < bkids.items.len) : (bi += 1) {
                        const bc = bkids.items[bi];
                        if (rfNodeContainsAny(ctx, bc, epair[0..2]) || (k > lo && k < hi)) {
                            const sli = fbCreateElem(ctx, doc, ce_fn, "li");
                            if (jsIsObj(sli)) {
                                if (getPropInt(ctx, bc, "nodeType", 0) == 1) {
                                    const bt = getNodeTagLower(ctx, bc, alloc);
                                    const b_is_p = std.mem.eql(u8, bt, "p") || std.mem.eql(u8, bt, "div");
                                    if (bt.len > 0) alloc.free(bt);
                                    if (b_is_p) {
                                        fbMoveAllChildren(ctx, bc, sli);
                                        delRemoveChild(ctx, ch, bc);
                                    } else {
                                        delAppendChild(ctx, sli, bc);
                                    }
                                } else {
                                    delAppendChild(ctx, sli, bc);
                                }
                                delAppendChild(ctx, sub_list, sli);
                                JS_FreeValue(ctx, sli);
                                moved_any = true;
                            }
                        }
                    }
                    if (!moved_any) {
                        const sli = fbCreateElem(ctx, doc, ce_fn, "li");
                        if (jsIsObj(sli)) {
                            fbMoveAllChildren(ctx, ch, sli);
                            delAppendChild(ctx, sub_list, sli);
                            JS_FreeValue(ctx, sli);
                        }
                    }
                    delAppendChild(ctx, list_el, sub_list);
                    JS_FreeValue(ctx, sub_list);
                }
                const rem_fc_br = getPropCStr(ctx, ch, "firstChild");
                if (jsIsObj(rem_fc_br) && delIsBrNode(ctx, rem_fc_br, alloc)) {
                    delRemoveChild(ctx, ch, rem_fc_br);
                }
                JS_FreeValue(ctx, rem_fc_br);
                const rem_fc = getPropCStr(ctx, ch, "firstChild");
                const bq_empty = !jsIsObj(rem_fc);
                JS_FreeValue(ctx, rem_fc);
                if (bq_empty) delRemoveChild(ctx, container, ch);
                k += 1;
                continue;
            }
            if (isBlockNodeForEditing(ctx, ch)) {
                const li = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(li)) {
                    if (!jsIsObj(first_li)) first_li = JS_DupValue(ctx, li);
                    delAppendChild(ctx, li, ch);
                    delAppendChild(ctx, list_el, li);
                    JS_FreeValue(ctx, li);
                }
                k += 1;
                continue;
            }
        }

        // Inline run (possibly separated by <br> into multiple <li>s)
        if (delIsBrNode(ctx, ch, alloc)) {
            if (lo == hi) {
                const li = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(li)) {
                    if (!jsIsObj(first_li)) first_li = JS_DupValue(ctx, li);
                    delAppendChild(ctx, li, ch);
                    delAppendChild(ctx, list_el, li);
                    JS_FreeValue(ctx, li);
                    k += 1;
                    continue;
                }
            }
            delRemoveChild(ctx, container, ch);
            k += 1;
            continue;
        }
        const li = fbCreateElem(ctx, doc, ce_fn, "li");
        if (jsIsObj(li)) {
            if (!jsIsObj(first_li)) first_li = JS_DupValue(ctx, li);
            while (k <= hi && !isBlockNodeForEditing(ctx, kids.items[k]) && !delIsBrNode(ctx, kids.items[k], alloc)) : (k += 1) {
                delAppendChild(ctx, li, kids.items[k]);
            }
            delAppendChild(ctx, list_el, li);
            JS_FreeValue(ctx, li);
        } else {
            k += 1;
        }
    }

    if (jsStrictEq(sc, ec) && jsStrictEq(sc, container) && eo > so && jsIsObj(first_li)) {
        const cnt: i32 = delGetChildCount(ctx, first_li);
        setRangeEndpoints(ctx, range, first_li, 0, first_li, cnt);
    } else if (jsStrictEq(sc, ec) && jsStrictEq(sc, container) && eo == so && jsIsObj(first_li)) {
        setRangeEndpoints(ctx, range, first_li, 0, first_li, 0);
    } else if (jsIsObj(first_li) && (!listIsInSubtree(ctx, container, sc) || !listIsInSubtree(ctx, container, ec))) {
        const cnt: i32 = delGetChildCount(ctx, first_li);
        if (jsStrictEq(sc, ec) && so == eo) {
            setRangeEndpoints(ctx, range, first_li, 0, first_li, 0);
        } else {
            setRangeEndpoints(ctx, range, first_li, 0, first_li, cnt);
        }
    }

    listMergeWithAdjacentSameTag(ctx, list_el, target_tag, alloc);
}

fn performToggleList(ctx: *JSContext, doc: JSValue, range: JSValue, target_tag: []const u8, default_sep: []const u8): bool {
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);

    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) return true;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return true;

    // Step 1: Check if all editable content in range is already in target_tag -> toggle OFF via performOutdent
    let texts = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);

    let all_in_target = false;
    if (texts.items.len == 0) {
        if (isNodeEditable(ctx, sc) && isNodeInListTag(ctx, sc, target_tag, alloc)) {
            all_in_target = true;
        }
    } else {
        let any_ed = false;
        all_in_target = true;
        let ti: usize = 0;
        while (ti < texts.items.len) : (ti += 1) {
            if (!isNodeEditable(ctx, texts.items[ti])) continue;
            if (isInvisibleWhitespaceTextNode(ctx, texts.items[ti])) continue;
            any_ed = true;
            if (!isNodeInListTag(ctx, texts.items[ti], target_tag, alloc)) {
                all_in_target = false;
                break;
            }
        }
        if (!any_ed) all_in_target = false;
    }

    if (all_in_target) {
        return listPerformToggleOff(ctx, doc, ce_fn, range, host, sc, so, ec, eo, default_sep, alloc);
    }

    // Step 2: Check if selection spans multiple <td>/<th> or <dt>/<dd>
    let ca = indentFindCommonAncestor(ctx, sc, ec, host);
    while (jsIsObj(ca) && !listIsSectionBoundary(ctx, ca, host, alloc) && !isBlockNodeForEditing(ctx, ca)) {
        const p = getPropCStr(ctx, ca, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, ca);
        ca = p;
    }
    defer JS_FreeValue(ctx, ca);
    if (!jsIsObj(ca)) return true;

    if (getPropInt(ctx, ca, "nodeType", 0) == 1) {
        const cat = getNodeTagLower(ctx, ca, alloc);
        const is_table_or_dl = std.mem.eql(u8, cat, "tr") || std.mem.eql(u8, cat, "tbody") ||
            std.mem.eql(u8, cat, "table") || std.mem.eql(u8, cat, "dl");
        if (cat.len > 0) alloc.free(cat);
        if (is_table_or_dl && texts.items.len > 0) {
            let cells = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &cells);
            let ti: usize = 0;
            while (ti < texts.items.len) : (ti += 1) {
                let c = getPropCStr(ctx, texts.items[ti], "parentNode");
                let cg: usize = 0;
                while (jsIsObj(c) && !jsStrictEq(c, ca) && cg < 32) : (cg += 1) {
                    if (getPropInt(ctx, c, "nodeType", 0) == 1) {
                        const ct = getNodeTagLower(ctx, c, alloc);
                        const is_c = std.mem.eql(u8, ct, "td") || std.mem.eql(u8, ct, "th") ||
                            std.mem.eql(u8, ct, "dt") || std.mem.eql(u8, ct, "dd");
                        if (ct.len > 0) alloc.free(ct);
                        if (is_c) {
                            let dup = false;
                            let di: usize = 0;
                            while (di < cells.items.len) : (di += 1) {
                                if (jsStrictEq(cells.items[di], c)) {
                                    dup = true;
                                    break;
                                }
                            }
                            if (!dup) cells.append(alloc, JS_DupValue(ctx, c)) catch {};
                            break;
                        }
                    }
                    const nc = getPropCStr(ctx, c, "parentNode");
                    JS_FreeValue(ctx, c);
                    c = nc;
                }
                JS_FreeValue(ctx, c);
            }
            if (cells.items.len > 0) {
                let ci: usize = 0;
                while (ci < cells.items.len) : (ci += 1) {
                    let ckids = std.ArrayListUnmanaged(JSValue).empty;
                    defer freeJSValueList(ctx, &ckids);
                    collectNodeChildren(ctx, cells.items[ci], &ckids);
                    if (ckids.items.len > 0) {
                        listWrapSingleContainerRange(ctx, doc, ce_fn, cells.items[ci], 0, ckids.items.len - 1, target_tag, range, sc, ec, so, eo, alloc);
                    }
                }
                listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
                return true;
            }
        }
    }

    // Step 3: Check if inside opposite list (<ol> vs <ul>) -> convert selected <li> range
    if (!jsStrictEq(ca, host) && getPropInt(ctx, ca, "nodeType", 0) == 1) {
        const ct = getNodeTagLower(ctx, ca, alloc);
        const ca_is_list = indentIsListTag(ct);
        let ca_is_li = std.mem.eql(u8, ct, "li");
        if (ct.len > 0) alloc.free(ct);
        let src_list = jsNull();
        if (ca_is_list) {
            src_list = JS_DupValue(ctx, ca);
        } else if (ca_is_li) {
            const lp = getPropCStr(ctx, ca, "parentNode");
            if (jsIsObj(lp) && getPropInt(ctx, lp, "nodeType", 0) == 1) {
                const lpt = getNodeTagLower(ctx, lp, alloc);
                if (indentIsListTag(lpt)) src_list = JS_DupValue(ctx, lp);
                if (lpt.len > 0) alloc.free(lpt);
            }
            JS_FreeValue(ctx, lp);
        } else {
            // Check if ca is a block inside an <li> (e.g. <ul><li><div>[foo]</div>bar<li>baz</ul>)
            let up = getPropCStr(ctx, ca, "parentNode");
            let up_g: usize = 0;
            while (jsIsObj(up) && !listIsSectionBoundary(ctx, up, host, alloc) && up_g < 16) : (up_g += 1) {
                if (getPropInt(ctx, up, "nodeType", 0) == 1) {
                    const ut = getNodeTagLower(ctx, up, alloc);
                    const is_li_u = std.mem.eql(u8, ut, "li");
                    if (ut.len > 0) alloc.free(ut);
                    if (is_li_u) {
                        const lp2 = getPropCStr(ctx, up, "parentNode");
                        if (jsIsObj(lp2) && getPropInt(ctx, lp2, "nodeType", 0) == 1) {
                            const lpt2 = getNodeTagLower(ctx, lp2, alloc);
                            if (indentIsListTag(lpt2)) {
                                src_list = JS_DupValue(ctx, lp2);
                                ca_is_li = true;
                            }
                            if (lpt2.len > 0) alloc.free(lpt2);
                        }
                        JS_FreeValue(ctx, lp2);
                        break;
                    }
                }
                const next_u = getPropCStr(ctx, up, "parentNode");
                JS_FreeValue(ctx, up);
                up = next_u;
            }
            JS_FreeValue(ctx, up);
        }
        defer JS_FreeValue(ctx, src_list);
        if (jsIsObj(src_list)) {
            // If src_list is nested inside an outer <li>, normalize the outer list first
            // (e.g. <ul><li>foo<ul><li>[bar]<li>baz</ul><li>quz</ul>)
            const sp_cur = getPropCStr(ctx, src_list, "parentNode");
            if (jsIsObj(sp_cur) && getPropInt(ctx, sp_cur, "nodeType", 0) == 1) {
                const spt = getNodeTagLower(ctx, sp_cur, alloc);
                const sp_is_li = std.mem.eql(u8, spt, "li");
                if (spt.len > 0) alloc.free(spt);
                if (sp_is_li) {
                    const gp_l = getPropCStr(ctx, sp_cur, "parentNode");
                    if (jsIsObj(gp_l) && getPropInt(ctx, gp_l, "nodeType", 0) == 1) {
                        const gpt = getNodeTagLower(ctx, gp_l, alloc);
                        const gp_is_list = indentIsListTag(gpt);
                        if (gpt.len > 0) alloc.free(gpt);
                        if (gp_is_list) {
                            listNormalizeAllSublists(ctx, doc, ce_fn, gp_l, alloc, 0);
                            listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
                        }
                    }
                    JS_FreeValue(ctx, gp_l);
                }
            }
            JS_FreeValue(ctx, sp_cur);

            // If selection spans multiple direct children of src_list (ca_is_list),
            // normalize sublists of src_list so cross-level ranges map cleanly to direct children.
            if (ca_is_list) {
                listNormalizeAllSublists(ctx, doc, ce_fn, src_list, alloc, 0);
                listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
            }

            let lkids = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &lkids);
            collectNodeChildren(ctx, src_list, &lkids);
            if (lkids.items.len > 0) {
                let lo_l: usize = 0;
                let hi_l: usize = 0;
                let valid_l = false;
                if (jsStrictEq(sc, ec) && jsStrictEq(sc, src_list) && eo > so) {
                    lo_l = @intCast(if (so < 0) @as(i32, 0) else so);
                    hi_l = @intCast(eo - 1);
                    if (hi_l < lkids.items.len && lo_l <= hi_l) valid_l = true;
                } else {
                    const si_l = findDirectChildIndexForJustify(ctx, src_list, lkids.items, sc);
                    let ei_l = findDirectChildIndexForJustify(ctx, src_list, lkids.items, ec);
                    if (ei_l < 0) ei_l = si_l;
                    if (si_l >= 0) {
                        lo_l = @intCast(if (ei_l < si_l) ei_l else si_l);
                        hi_l = @intCast(if (ei_l > si_l) ei_l else si_l);
                        valid_l = true;
                    }
                }
                if (valid_l) {
                    const has_sublist = listConvertItemsRangeToTag(ctx, doc, ce_fn, src_list, lo_l, hi_l, target_tag, sc, ec, alloc);
                    if (has_sublist) {
                        setRangeEndpoints(ctx, range, host, 0, host, 0);
                    } else {
                        listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
                    }
                    return true;
                }
            }
        }
    }

    // Step 4: Special case <p>[foo]<br>bar</p> -> split <p> around <br> so only first line becomes <ol><li>[foo]</li></ol><p>bar</p>
    if (!jsStrictEq(ca, host) && getPropInt(ctx, ca, "nodeType", 0) == 1) {
        const ct = getNodeTagLower(ctx, ca, alloc);
        const ca_is_p_div = std.mem.eql(u8, ct, "p") || std.mem.eql(u8, ct, "div");
        if (ct.len > 0) alloc.free(ct);
        if (ca_is_p_div) {
            let pkids = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &pkids);
            collectNodeChildren(ctx, ca, &pkids);
            const si_p = findDirectChildIndexForJustify(ctx, ca, pkids.items, sc);
            let ei_p = findDirectChildIndexForJustify(ctx, ca, pkids.items, ec);
            if (ei_p < 0) ei_p = si_p;
            if (si_p >= 0 && ei_p >= 0) {
                let lo_p: usize = @intCast(if (ei_p < si_p) ei_p else si_p);
                let hi_p: usize = @intCast(if (ei_p > si_p) ei_p else si_p);
                while (lo_p > 0 && !delIsBrNode(ctx, pkids.items[lo_p - 1], alloc)) : (lo_p -= 1) {}
                while (hi_p + 1 < pkids.items.len && !delIsBrNode(ctx, pkids.items[hi_p + 1], alloc)) : (hi_p += 1) {}
                if (lo_p > 0 || hi_p + 1 < pkids.items.len) {
                    const ca_parent = getPropCStr(ctx, ca, "parentNode");
                    defer JS_FreeValue(ctx, ca_parent);
                    if (jsIsObj(ca_parent)) {
                        const list_el = fbCreateElem(ctx, doc, ce_fn, target_tag);
                        const li = fbCreateElem(ctx, doc, ce_fn, "li");
                        if (jsIsObj(list_el) && jsIsObj(li)) {
                            let m: usize = lo_p;
                            while (m <= hi_p) : (m += 1) {
                                delAppendChild(ctx, li, pkids.items[m]);
                            }
                            if (hi_p + 1 < pkids.items.len && delIsBrNode(ctx, pkids.items[hi_p + 1], alloc)) {
                                delRemoveChild(ctx, ca, pkids.items[hi_p + 1]);
                            }
                            delAppendChild(ctx, list_el, li);
                            if (lo_p == 0) {
                                fbInsertBefore(ctx, ca_parent, list_el, ca);
                            } else {
                                const ca_next = getPropCStr(ctx, ca, "nextSibling");
                                defer JS_FreeValue(ctx, ca_next);
                                fbInsertBefore(ctx, ca_parent, list_el, ca_next);
                            }
                            listMergeWithAdjacentSameTag(ctx, list_el, target_tag, alloc);
                            JS_FreeValue(ctx, li);
                            JS_FreeValue(ctx, list_el);
                            listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
                            return true;
                        }
                        JS_FreeValue(ctx, li);
                        JS_FreeValue(ctx, list_el);
                    }
                }
            }
        }
    }

    // Step 5: General block/inline wrapping in <target_tag><li>...</li></target_tag>
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, ca, &kids);
    if (kids.items.len == 0) {
        if (isNodeEditable(ctx, ca) && getPropInt(ctx, ca, "nodeType", 0) == 1) {
            const cat_e = getNodeTagLower(ctx, ca, alloc);
            const ca_e_p = std.mem.eql(u8, cat_e, "p");
            const ca_e_div = std.mem.eql(u8, cat_e, "div");
            if (cat_e.len > 0) alloc.free(cat_e);
            if (jsStrictEq(ca, host) || ca_e_div) {
                const list_e = fbCreateElem(ctx, doc, ce_fn, target_tag);
                const li_e = fbCreateElem(ctx, doc, ce_fn, "li");
                if (jsIsObj(list_e) && jsIsObj(li_e)) {
                    delAppendChild(ctx, list_e, li_e);
                    delAppendChild(ctx, ca, list_e);
                    listMergeWithAdjacentSameTag(ctx, list_e, target_tag, alloc);
                    setRangeEndpoints(ctx, range, li_e, 0, li_e, 0);
                    JS_FreeValue(ctx, li_e);
                    JS_FreeValue(ctx, list_e);
                    return true;
                }
                JS_FreeValue(ctx, li_e);
                JS_FreeValue(ctx, list_e);
            } else if (ca_e_p) {
                const ca_p = getPropCStr(ctx, ca, "parentNode");
                defer JS_FreeValue(ctx, ca_p);
                if (jsIsObj(ca_p)) {
                    const list_e = fbCreateElem(ctx, doc, ce_fn, target_tag);
                    const li_e = fbCreateElem(ctx, doc, ce_fn, "li");
                    if (jsIsObj(list_e) && jsIsObj(li_e)) {
                        listCopyAttrsFromBlockToLi(ctx, ca, li_e, list_e, alloc);
                        const br_e = lbCreateBr(ctx, doc, ce_fn);
                        if (jsIsObj(br_e)) {
                            delAppendChild(ctx, li_e, br_e);
                            JS_FreeValue(ctx, br_e);
                        }
                        delAppendChild(ctx, list_e, li_e);
                        fbInsertBefore(ctx, ca_p, list_e, ca);
                        delRemoveChild(ctx, ca_p, ca);
                        listMergeWithAdjacentSameTag(ctx, list_e, target_tag, alloc);
                        setRangeEndpoints(ctx, range, li_e, 0, li_e, 0);
                        JS_FreeValue(ctx, li_e);
                        JS_FreeValue(ctx, list_e);
                        return true;
                    }
                    JS_FreeValue(ctx, li_e);
                    JS_FreeValue(ctx, list_e);
                }
            }
        }
        return true;
    }

    let lo: usize = 0;
    let hi: usize = 0;
    if (jsStrictEq(sc, ec) && jsStrictEq(sc, ca)) {
        if (eo > so) {
            lo = @intCast(if (so < 0) @as(i32, 0) else so);
            hi = @intCast(eo - 1);
            if (hi >= kids.items.len) hi = kids.items.len - 1;
            if (lo > hi) return true;
        } else {
            const uso: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            if (uso < kids.items.len) {
                lo = uso;
                hi = uso;
            } else if (uso > 0) {
                lo = uso - 1;
                hi = uso - 1;
            }
            if (!isBlockNodeForEditing(ctx, kids.items[lo]) && !delIsBrNode(ctx, kids.items[lo], alloc)) {
                while (lo > 0 && !isBlockNodeForEditing(ctx, kids.items[lo - 1]) && !delIsBrNode(ctx, kids.items[lo - 1], alloc)) : (lo -= 1) {}
                while (hi + 1 < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[hi + 1]) && !delIsBrNode(ctx, kids.items[hi + 1], alloc)) : (hi += 1) {}
            }
        }
    } else {
        const si = findDirectChildIndexForJustify(ctx, ca, kids.items, sc);
        let ei = findDirectChildIndexForJustify(ctx, ca, kids.items, ec);
        if (si < 0 && ei < 0) return true;
        const s_eff = if (si >= 0) si else ei;
        const e_eff = if (ei >= 0) ei else si;
        lo = @intCast(if (e_eff < s_eff) e_eff else s_eff);
        hi = @intCast(if (e_eff > s_eff) e_eff else s_eff);
        if (hi > lo && eo == 0 && e_eff >= s_eff && listNodeIsAtStartOfBlock(ctx, ec, eo, kids.items[hi])) {
            hi -= 1;
        } else if (hi > lo && so == 0 && s_eff > e_eff && listNodeIsAtStartOfBlock(ctx, sc, so, kids.items[hi])) {
            hi -= 1;
        }
        if (!isBlockNodeForEditing(ctx, kids.items[lo]) && !delIsBrNode(ctx, kids.items[lo], alloc)) {
            while (lo > 0 && !isBlockNodeForEditing(ctx, kids.items[lo - 1]) && !delIsBrNode(ctx, kids.items[lo - 1], alloc)) : (lo -= 1) {}
        }
        if (!isBlockNodeForEditing(ctx, kids.items[hi]) && !delIsBrNode(ctx, kids.items[hi], alloc)) {
            while (hi + 1 < kids.items.len && !isBlockNodeForEditing(ctx, kids.items[hi + 1]) && !delIsBrNode(ctx, kids.items[hi + 1], alloc)) : (hi += 1) {}
        }
    }

    // Promote <p>/<div> if all children are selected
    let work_ca = JS_DupValue(ctx, ca);
    defer JS_FreeValue(ctx, work_ca);
    let pg: usize = 0;
    while (!listIsSectionBoundary(ctx, work_ca, host, alloc) && lo == 0 && hi + 1 == kids.items.len && pg < 16) : (pg += 1) {
        const p = getPropCStr(ctx, work_ca, "parentNode");
        if (!jsIsObj(p) || !isNodeEditable(ctx, work_ca)) {
            JS_FreeValue(ctx, p);
            break;
        }
        let pkids = std.ArrayListUnmanaged(JSValue).empty;
        collectNodeChildren(ctx, p, &pkids);
        const idx = findDirectChildIndexForJustify(ctx, p, pkids.items, work_ca);
        if (idx < 0) {
            freeJSValueList(ctx, &pkids);
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, work_ca);
        work_ca = p;
        freeJSValueList(ctx, &kids);
        kids = pkids;
        lo = @intCast(idx);
        hi = @intCast(idx);
    }

    listWrapSingleContainerRange(ctx, doc, ce_fn, work_ca, lo, hi, target_tag, range, sc, ec, so, eo, alloc);
    let restored_keep_div = false;
    if (jsStrictEq(sc, ec) && so == eo && getPropInt(ctx, sc, "nodeType", 0) == 1) {
        const sct = getNodeTagLower(ctx, sc, alloc);
        const sc_is_div = std.mem.eql(u8, sct, "div");
        if (sct.len > 0) alloc.free(sct);
        if (sc_is_div) {
            const fc_kd = getPropCStr(ctx, sc, "firstChild");
            const lc_kd = getPropCStr(ctx, sc, "lastChild");
            if (jsIsObj(fc_kd) && jsIsObj(lc_kd) && jsStrictEq(fc_kd, lc_kd) && getPropInt(ctx, fc_kd, "nodeType", 0) == 1) {
                const lt_kd = getNodeTagLower(ctx, fc_kd, alloc);
                const is_tl_kd = std.mem.eql(u8, lt_kd, target_tag);
                if (lt_kd.len > 0) alloc.free(lt_kd);
                if (is_tl_kd) {
                    const li_kd = getPropCStr(ctx, fc_kd, "firstChild");
                    if (jsIsObj(li_kd)) {
                        setRangeEndpoints(ctx, range, li_kd, 0, li_kd, 0);
                        restored_keep_div = true;
                    }
                    JS_FreeValue(ctx, li_kd);
                }
            }
            JS_FreeValue(ctx, fc_kd);
            JS_FreeValue(ctx, lc_kd);
        }
    }
    if (!restored_keep_div && !(jsStrictEq(sc, ec) && jsStrictEq(sc, work_ca))) {
        listRestoreRangeIfConnected(ctx, range, host, sc, so, ec, eo);
    }
    return true;
}

fn normalizeHexColorLower(val: []const u8, alloc: std.mem.Allocator): []u8 {
    if (val.len == 7 && val[0] == '#') {
        let out = alloc.alloc(u8, 7) catch return [];
        out[0] = '#';
        let k: usize = 1;
        while (k < 7) : (k += 1) {
            out[k] = std.ascii.toLower(val[k]);
        }
        return out;
    }
    return [];
}

fn setFontAttrForCmd(ctx: *JSContext, elem: JSValue, cmd: []const u8, val: []const u8, alloc: std.mem.Allocator) {
    if (std.mem.eql(u8, cmd, "fontname")) {
        callSetAttribute(ctx, elem, "face", val);
    } else if (std.mem.eql(u8, cmd, "fontsize")) {
        const fs_code = parseFontSizeExecValue(val);
        const norm_fs = if (fs_code > 0) legacyFontSizeCodeToStr(fs_code) else val;
        callSetAttribute(ctx, elem, "size", norm_fs);
    } else if (std.mem.eql(u8, cmd, "forecolor")) {
        if (parsed := parseCssColorRgba(val)) {
            const hex = formatCssColorHexLower(&parsed, alloc);
            if (hex.len > 0) {
                callSetAttribute(ctx, elem, "color", hex);
                alloc.free(hex);
                return;
            }
        }
        const norm = normalizeHexColorLower(val, alloc);
        if (norm.len > 0) {
            callSetAttribute(ctx, elem, "color", norm);
            alloc.free(norm);
        } else {
            callSetAttribute(ctx, elem, "color", val);
        }
    }
}

fn isPureCssSpanForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    return std.mem.eql(u8, tag, "span") && elemAttrCount(ctx, elem) == 1 && isStyleSpanForCmd(ctx, elem, tag, cmd);
}

fn isPureBareTagForCmd(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8): bool {
    const expected_tag = commandTagName(cmd);
    return expected_tag.len > 0 && std.mem.eql(u8, tag, expected_tag) && elemAttrCount(ctx, elem) == 0;
}

fn isSamePureStyleElem(ctx: *JSContext, a: JSValue, b: JSValue, cmd: []const u8, style_with_css: bool, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(a) || !jsIsObj(b)) return false;
    if (getPropInt(ctx, a, "nodeType", 0) != 1 || getPropInt(ctx, b, "nodeType", 0) != 1) return false;
    const atag = getNodeTagLower(ctx, a, alloc);
    defer if (atag.len > 0) alloc.free(atag);
    const btag = getNodeTagLower(ctx, b, alloc);
    defer if (btag.len > 0) alloc.free(btag);
    if (atag.len == 0 || btag.len == 0) return false;
    const use_css_span = style_with_css && (std.mem.eql(u8, cmd, "bold") ||
        std.mem.eql(u8, cmd, "italic") ||
        std.mem.eql(u8, cmd, "underline") ||
        std.mem.eql(u8, cmd, "strikethrough"));
    if (!use_css_span) {
        if (!std.mem.eql(u8, atag, btag)) return false;
        const expected_tag = commandTagName(cmd);
        if (expected_tag.len == 0 || !std.mem.eql(u8, atag, expected_tag)) return false;
        return elemAttrCount(ctx, a) == 0 && elemAttrCount(ctx, b) == 0;
    }
    if (std.mem.eql(u8, cmd, "bold") || std.mem.eql(u8, cmd, "underline")) {
        const a_span = isPureCssSpanForCmd(ctx, a, atag, cmd);
        const b_span = isPureCssSpanForCmd(ctx, b, btag, cmd);
        const a_bare = isPureBareTagForCmd(ctx, a, atag, cmd);
        const b_bare = isPureBareTagForCmd(ctx, b, btag, cmd);
        if ((a_span && b_bare) || (a_bare && b_span)) return true;
        if (!(a_span && b_span)) return false;
    } else {
        if (!std.mem.eql(u8, atag, btag)) return false;
        if (!std.mem.eql(u8, atag, "span")) return false;
        if (elemAttrCount(ctx, a) != 1 || elemAttrCount(ctx, b) != 1) return false;
        if (!isStyleSpanForCmd(ctx, a, atag, cmd) || !isStyleSpanForCmd(ctx, b, btag, cmd)) return false;
    }
    const as_opt = callGetAttributeLower(ctx, a, "style", alloc);
    const bs_opt = callGetAttributeLower(ctx, b, "style", alloc);
    let same = false;
    if (as_opt != null && bs_opt != null) {
        same = std.mem.eql(u8, std.mem.trim(u8, as_opt.?, " \t\r\n;"), std.mem.trim(u8, bs_opt.?, " \t\r\n;"));
    }
    if (as_opt != null) alloc.free(as_opt.?);
    if (bs_opt != null) alloc.free(bs_opt.?);
    return same;
}

fn isSpanElementForMerge(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, elem, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return std.mem.eql(u8, tag, "span");
}

fn isPureTagOrStyleSpanForMerge(ctx: *JSContext, elem: JSValue, cmd: []const u8, style_with_css: bool, alloc: std.mem.Allocator): bool {
    if (style_with_css || !jsIsObj(elem) || getPropInt(ctx, elem, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, elem, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return isPureConvertibleStyleElem(ctx, elem, tag, cmd, false);
}

fn isInlineWrapperForBoldLift(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "del") ||
        std.mem.eql(u8, tag, "ins") || std.mem.eql(u8, tag, "font") ||
        std.mem.eql(u8, tag, "sub") || std.mem.eql(u8, tag, "sup") ||
        std.mem.eql(u8, tag, "small") || std.mem.eql(u8, tag, "big") ||
        std.mem.eql(u8, tag, "code") || std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "samp") || std.mem.eql(u8, tag, "var") ||
        std.mem.eql(u8, tag, "cite") || std.mem.eql(u8, tag, "dfn") ||
        std.mem.eql(u8, tag, "abbr") || std.mem.eql(u8, tag, "q") ||
        std.mem.eql(u8, tag, "mark") || std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "tt");
}

fn tryLiftSingleChildBareBold(ctx: *JSContext, node: JSValue, cmd: []const u8, alloc: std.mem.Allocator): JSValue {
    if (!std.mem.eql(u8, cmd, "bold")) return jsNull();
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return jsNull();
    const tag = getNodeTagLower(ctx, node, alloc);
    const ok_wrap = isInlineWrapperForBoldLift(tag);
    if (tag.len > 0) alloc.free(tag);
    if (!ok_wrap) return jsNull();

    const fc = getPropCStr(ctx, node, "firstChild");
    defer JS_FreeValue(ctx, fc);
    if (!jsIsObj(fc) || getPropInt(ctx, fc, "nodeType", 0) != 1) return jsNull();
    const fc_next = getPropCStr(ctx, fc, "nextSibling");
    const has_more = jsIsObj(fc_next);
    JS_FreeValue(ctx, fc_next);
    if (has_more) return jsNull();

    const ftag = getNodeTagLower(ctx, fc, alloc);
    const is_bare_b = isPureBareTagForCmd(ctx, fc, ftag, cmd);
    if (ftag.len > 0) alloc.free(ftag);
    if (!is_bare_b) return jsNull();

    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return jsNull();
    const ins_p = getPropCStr(ctx, parent, "insertBefore");
    const rem_n = getPropCStr(ctx, node, "removeChild");
    const app_n = getPropCStr(ctx, node, "appendChild");
    const app_fc = getPropCStr(ctx, fc, "appendChild");
    defer JS_FreeValue(ctx, ins_p);
    defer JS_FreeValue(ctx, rem_n);
    defer JS_FreeValue(ctx, app_n);
    defer JS_FreeValue(ctx, app_fc);
    if (!JS_IsFunction(ctx, ins_p) || !JS_IsFunction(ctx, rem_n) ||
        !JS_IsFunction(ctx, app_n) || !JS_IsFunction(ctx, app_fc)) return jsNull();

    let ra: [1]JSValue = [fc];
    const rr = unsafe { JS_Call(ctx, rem_n, node, 1, @ptrCast(&ra[0])) };
    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);

    while (true) {
        const ch = getPropCStr(ctx, fc, "firstChild");
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            break;
        }
        let aa: [1]JSValue = [ch];
        const ar = unsafe { JS_Call(ctx, app_n, node, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, ch);
    }

    let ia: [2]JSValue = [fc, node];
    const ir = unsafe { JS_Call(ctx, ins_p, parent, 2, @ptrCast(&ia[0])) };
    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);

    let af: [1]JSValue = [node];
    const afr = unsafe { JS_Call(ctx, app_fc, fc, 1, @ptrCast(&af[0])) };
    if (jsIsException(afr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, afr);

    return JS_DupValue(ctx, fc);
}

fn mergeAdjacentStyleWrapper(ctx: *JSContext, wrapper: JSValue, cmd: []const u8, style_with_css: bool, alloc: std.mem.Allocator) {
    if (!jsIsObj(wrapper)) return;
    const parent = getPropCStr(ctx, wrapper, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const rem_p = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, rem_p);
    if (!JS_IsFunction(ctx, rem_p)) return;

    let target = JS_DupValue(ctx, wrapper);
    defer JS_FreeValue(ctx, target);

    let prev = getPropCStr(ctx, target, "previousSibling");
    let did_lift_prev = false;
    if (std.mem.eql(u8, cmd, "bold") &&
        (isSamePureStyleElem(ctx, target, target, cmd, style_with_css, alloc) ||
            isSamePureStyleElem(ctx, target, target, cmd, false, alloc)))
    {
        const lifted_p = tryLiftSingleChildBareBold(ctx, prev, cmd, alloc);
        if (jsIsObj(lifted_p)) {
            JS_FreeValue(ctx, prev);
            prev = lifted_p;
            did_lift_prev = true;
        } else {
            JS_FreeValue(ctx, lifted_p);
        }
    }
    let merged_prev = false;
    if (isSamePureStyleElem(ctx, prev, target, cmd, style_with_css, alloc) ||
        (isSamePureStyleElem(ctx, target, target, cmd, false, alloc) && isPureTagOrStyleSpanForMerge(ctx, prev, cmd, style_with_css, alloc)))
    {
        if (!did_lift_prev && style_with_css && (std.mem.eql(u8, cmd, "bold") || std.mem.eql(u8, cmd, "underline")) &&
            !isSpanElementForMerge(ctx, prev, alloc) && isSpanElementForMerge(ctx, target, alloc))
        {
            const ins_t = getPropCStr(ctx, target, "insertBefore");
            if (JS_IsFunction(ctx, ins_t)) {
                const first_tch = getPropCStr(ctx, target, "firstChild");
                while (true) {
                    const ch_p = getPropCStr(ctx, prev, "firstChild");
                    if (!jsIsObj(ch_p)) {
                        JS_FreeValue(ctx, ch_p);
                        break;
                    }
                    let ia_p: [2]JSValue = [ch_p, first_tch];
                    const ir_p = unsafe { JS_Call(ctx, ins_t, target, 2, @ptrCast(&ia_p[0])) };
                    if (jsIsException(ir_p)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_p);
                    JS_FreeValue(ctx, ch_p);
                }
                JS_FreeValue(ctx, first_tch);
                let ra_p: [1]JSValue = [prev];
                const rr_p = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra_p[0])) };
                if (jsIsException(rr_p)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_p);
                merged_prev = true;
            }
            JS_FreeValue(ctx, ins_t);
        } else {
            const app_prev = getPropCStr(ctx, prev, "appendChild");
            if (JS_IsFunction(ctx, app_prev)) {
                let ch = getPropCStr(ctx, target, "firstChild");
                while (jsIsObj(ch)) {
                    const nch = getPropCStr(ctx, ch, "nextSibling");
                    let aa: [1]JSValue = [ch];
                    const ar = unsafe { JS_Call(ctx, app_prev, prev, 1, @ptrCast(&aa[0])) };
                    if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                    JS_FreeValue(ctx, ch);
                    ch = nch;
                }
                JS_FreeValue(ctx, ch);
                let ra: [1]JSValue = [target];
                const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
                if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                JS_FreeValue(ctx, target);
                target = JS_DupValue(ctx, prev);
                merged_prev = true;
            }
            JS_FreeValue(ctx, app_prev);
        }
    }
    if (!merged_prev && jsIsObj(prev) && getPropInt(ctx, prev, "nodeType", 0) == 1 && std.mem.eql(u8, cmd, "italic")) {
        const ptag = getNodeTagLower(ctx, prev, alloc);
        const is_inline_non_unwrap = std.mem.eql(u8, ptag, "cite") || std.mem.eql(u8, ptag, "dfn") || std.mem.eql(u8, ptag, "var");
        if (ptag.len > 0) alloc.free(ptag);
        if (is_inline_non_unwrap) {
            const prev2 = getPropCStr(ctx, prev, "previousSibling");
            if (isSamePureStyleElem(ctx, prev2, target, cmd, style_with_css, alloc)) {
                const app_prev2 = getPropCStr(ctx, prev2, "appendChild");
                if (JS_IsFunction(ctx, app_prev2)) {
                    let pa: [1]JSValue = [prev];
                    const pr = unsafe { JS_Call(ctx, app_prev2, prev2, 1, @ptrCast(&pa[0])) };
                    if (jsIsException(pr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, pr);
                    let ch = getPropCStr(ctx, target, "firstChild");
                    while (jsIsObj(ch)) {
                        const nch = getPropCStr(ctx, ch, "nextSibling");
                        let aa: [1]JSValue = [ch];
                        const ar = unsafe { JS_Call(ctx, app_prev2, prev2, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                        JS_FreeValue(ctx, ch);
                        ch = nch;
                    }
                    JS_FreeValue(ctx, ch);
                    let ra: [1]JSValue = [target];
                    const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
                    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                    JS_FreeValue(ctx, target);
                    target = JS_DupValue(ctx, prev2);
                }
                JS_FreeValue(ctx, app_prev2);
            }
            JS_FreeValue(ctx, prev2);
        }
    }
    JS_FreeValue(ctx, prev);

    let next = getPropCStr(ctx, target, "nextSibling");
    let did_lift_next = false;
    if (std.mem.eql(u8, cmd, "bold") &&
        (isSamePureStyleElem(ctx, target, target, cmd, style_with_css, alloc) ||
            isSamePureStyleElem(ctx, target, target, cmd, false, alloc)))
    {
        const lifted_n = tryLiftSingleChildBareBold(ctx, next, cmd, alloc);
        if (jsIsObj(lifted_n)) {
            JS_FreeValue(ctx, next);
            next = lifted_n;
            did_lift_next = true;
        } else {
            JS_FreeValue(ctx, lifted_n);
        }
    }
    if (isSamePureStyleElem(ctx, target, next, cmd, style_with_css, alloc)) {
        if (did_lift_next || (style_with_css && (std.mem.eql(u8, cmd, "bold") || std.mem.eql(u8, cmd, "underline")) &&
            !isSpanElementForMerge(ctx, target, alloc) && isSpanElementForMerge(ctx, next, alloc)))
        {
            const ins_n = getPropCStr(ctx, next, "insertBefore");
            if (JS_IsFunction(ctx, ins_n)) {
                const first_nch = getPropCStr(ctx, next, "firstChild");
                while (true) {
                    const ch2 = getPropCStr(ctx, target, "firstChild");
                    if (!jsIsObj(ch2)) {
                        JS_FreeValue(ctx, ch2);
                        break;
                    }
                    let ia2: [2]JSValue = [ch2, first_nch];
                    const ir2 = unsafe { JS_Call(ctx, ins_n, next, 2, @ptrCast(&ia2[0])) };
                    if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                    JS_FreeValue(ctx, ch2);
                }
                JS_FreeValue(ctx, first_nch);
                let ra2: [1]JSValue = [target];
                const rr2 = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra2[0])) };
                if (jsIsException(rr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr2);
            }
            JS_FreeValue(ctx, ins_n);
        } else {
            const app_t = getPropCStr(ctx, target, "appendChild");
            if (JS_IsFunction(ctx, app_t)) {
                let ch2 = getPropCStr(ctx, next, "firstChild");
                while (jsIsObj(ch2)) {
                    const nch2 = getPropCStr(ctx, ch2, "nextSibling");
                    let aa2: [1]JSValue = [ch2];
                    const ar2 = unsafe { JS_Call(ctx, app_t, target, 1, @ptrCast(&aa2[0])) };
                    if (jsIsException(ar2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar2);
                    JS_FreeValue(ctx, ch2);
                    ch2 = nch2;
                }
                JS_FreeValue(ctx, ch2);
                let ra2: [1]JSValue = [next];
                const rr2 = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra2[0])) };
                if (jsIsException(rr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr2);
            }
            JS_FreeValue(ctx, app_t);
        }
    } else if (isSamePureStyleElem(ctx, target, target, cmd, false, alloc) &&
        isPureTagOrStyleSpanForMerge(ctx, next, cmd, style_with_css, alloc))
    {
        if (std.mem.eql(u8, cmd, "strikethrough") && !style_with_css) {
            const doc_m = getPropCStr(ctx, next, "ownerDocument");
            const ce_m = if (jsIsObj(doc_m)) getPropCStr(ctx, doc_m, "createElement") else jsUndefined();
            const ins_p_m = getPropCStr(ctx, parent, "insertBefore");
            if (jsIsObj(doc_m) && JS_IsFunction(ctx, ce_m) && JS_IsFunction(ctx, ins_p_m)) {
                const s_tag = jsNewString(ctx, "s");
                let sca_m: [1]JSValue = [s_tag];
                const s_el = unsafe { JS_Call(ctx, ce_m, doc_m, 1, @ptrCast(&sca_m[0])) };
                JS_FreeValue(ctx, s_tag);
                if (!jsIsException(s_el) && jsIsObj(s_el)) {
                    const app_s = getPropCStr(ctx, s_el, "appendChild");
                    if (JS_IsFunction(ctx, app_s)) {
                        while (true) {
                            const ch2 = getPropCStr(ctx, next, "firstChild");
                            if (!jsIsObj(ch2)) {
                                JS_FreeValue(ctx, ch2);
                                break;
                            }
                            let aa_s: [1]JSValue = [ch2];
                            const ar_s = unsafe { JS_Call(ctx, app_s, s_el, 1, @ptrCast(&aa_s[0])) };
                            if (jsIsException(ar_s)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_s);
                            JS_FreeValue(ctx, ch2);
                        }
                        let ia_s: [2]JSValue = [s_el, next];
                        const ir_s = unsafe { JS_Call(ctx, ins_p_m, parent, 2, @ptrCast(&ia_s[0])) };
                        if (jsIsException(ir_s)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_s);
                        let ra_s: [1]JSValue = [next];
                        const rr_s = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra_s[0])) };
                        if (jsIsException(rr_s)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_s);
                    }
                    JS_FreeValue(ctx, app_s);
                    JS_FreeValue(ctx, s_el);
                } else if (jsIsException(s_el)) {
                    * = JS_GetException(ctx);
                }
            }
            JS_FreeValue(ctx, ins_p_m);
            JS_FreeValue(ctx, ce_m);
            JS_FreeValue(ctx, doc_m);
        } else {
            const ins_n = getPropCStr(ctx, next, "insertBefore");
            if (JS_IsFunction(ctx, ins_n)) {
                const first_nch = getPropCStr(ctx, next, "firstChild");
                while (true) {
                    const ch2 = getPropCStr(ctx, target, "firstChild");
                    if (!jsIsObj(ch2)) {
                        JS_FreeValue(ctx, ch2);
                        break;
                    }
                    let ia2: [2]JSValue = [ch2, first_nch];
                    const ir2 = unsafe { JS_Call(ctx, ins_n, next, 2, @ptrCast(&ia2[0])) };
                    if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                    JS_FreeValue(ctx, ch2);
                }
                JS_FreeValue(ctx, first_nch);
                let ra2: [1]JSValue = [target];
                const rr2 = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra2[0])) };
                if (jsIsException(rr2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr2);
            }
            JS_FreeValue(ctx, ins_n);
        }
    }
    JS_FreeValue(ctx, next);
}

fn isPureInlineValueElem(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem) || elemAttrCount(ctx, elem) != 1) return false;
    if (std.mem.eql(u8, tag, "font")) {
        if (std.mem.eql(u8, cmd, "fontname")) {
            if (v := callGetAttributeExact(ctx, elem, "face", alloc)) {
                alloc.free(v);
                return true;
            }
        } else if (std.mem.eql(u8, cmd, "forecolor")) {
            if (v := callGetAttributeExact(ctx, elem, "color", alloc)) {
                alloc.free(v);
                return true;
            }
        } else if (std.mem.eql(u8, cmd, "fontsize")) {
            if (v := callGetAttributeExact(ctx, elem, "size", alloc)) {
                alloc.free(v);
                return true;
            }
        }
        return false;
    }
    if (!std.mem.eql(u8, tag, "span")) return false;
    const raw_opt = callGetAttributeLower(ctx, elem, "style", alloc);
    if (raw_opt == null) return false;
    const raw = raw_opt.?;
    defer alloc.free(raw);
    const trimmed_end = std.mem.trimEnd(u8, raw, " \t\r\n;");
    if (std.mem.indexOf(u8, trimmed_end, ";") != null) return false;
    const colon = std.mem.indexOf(u8, trimmed_end, ":") orelse return false;
    const prop = std.mem.trim(u8, trimmed_end[0..colon], " \t\r\n");
    if (std.mem.eql(u8, cmd, "fontname")) return std.mem.eql(u8, prop, "font-family");
    if (std.mem.eql(u8, cmd, "forecolor")) return std.mem.eql(u8, prop, "color");
    if (std.mem.eql(u8, cmd, "fontsize")) return std.mem.eql(u8, prop, "font-size");
    if (std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) {
        return std.mem.eql(u8, prop, "background-color") || std.mem.eql(u8, prop, "background");
    }
    return false;
}

fn copyPureInlineValueAttr(ctx: *JSContext, dst: JSValue, src: JSValue, tag: []const u8, cmd: []const u8, alloc: std.mem.Allocator) {
    if (std.mem.eql(u8, tag, "span")) {
        if (v := callGetAttributeExact(ctx, src, "style", alloc)) {
            if (v.len > 0) callSetAttribute(ctx, dst, "style", v);
            alloc.free(v);
        }
    } else if (std.mem.eql(u8, tag, "font")) {
        const attr_name: []const u8 = if (std.mem.eql(u8, cmd, "fontname")) "face" else if (std.mem.eql(u8, cmd, "forecolor")) "color" else "size";
        if (v := callGetAttributeExact(ctx, src, attr_name, alloc)) {
            if (v.len > 0) callSetAttribute(ctx, dst, attr_name, v);
            alloc.free(v);
        }
    }
}

fn splitOutOfPureInlineValueParentImpl(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, val: []const u8, convert_left_span_to_font: bool, alloc: std.mem.Allocator) {
    if (!jsIsObj(node)) return;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent) || getPropInt(ctx, parent, "nodeType", 0) != 1) return;
    if (jsIsObj(host) && jsStrictEq(parent, host)) return;
    const ptag = getNodeTagLower(ctx, parent, alloc);
    defer if (ptag.len > 0) alloc.free(ptag);
    if (!isPureInlineValueElem(ctx, parent, ptag, cmd, alloc)) return;
    const grand = getPropCStr(ctx, parent, "parentNode");
    defer JS_FreeValue(ctx, grand);
    if (!jsIsObj(grand)) return;

    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ins_g = getPropCStr(ctx, grand, "insertBefore");
    const rem_g = getPropCStr(ctx, grand, "removeChild");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ins_g);
    defer JS_FreeValue(ctx, rem_g);
    if (!JS_IsFunction(ctx, ce_fn) || !JS_IsFunction(ctx, ins_g) || !JS_IsFunction(ctx, rem_g)) return;

    let before_kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &before_kids);
    let k = getPropCStr(ctx, parent, "firstChild");
    while (jsIsObj(k) && !jsStrictEq(k, node)) {
        before_kids.append(alloc, JS_DupValue(ctx, k)) catch {};
        const nk = getPropCStr(ctx, k, "nextSibling");
        JS_FreeValue(ctx, k);
        k = nk;
    }
    JS_FreeValue(ctx, k);

    if (std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) {
        const ns_chk = getPropCStr(ctx, node, "nextSibling");
        const has_after = jsIsObj(ns_chk);
        JS_FreeValue(ctx, ns_chk);
        if ((before_kids.items.len > 0 || has_after) && !(val.len > 0 && ancestorMatchesInlineValue(ctx, parent, cmd, val, alloc))) return;
    }

    let font_size_to_span = false;
    let fs_span_kw: []const u8 = "";
    if (false && std.mem.eql(u8, cmd, "fontsize") && std.mem.eql(u8, ptag, "font") && getPropInt(ctx, node, "nodeType", 0) == 1) {
        const ntag_fs = getNodeTagLower(ctx, node, alloc);
        const node_is_span = std.mem.eql(u8, ntag_fs, "span");
        if (ntag_fs.len > 0) alloc.free(ntag_fs);
        if (node_is_span) {
            if (sz_s := callGetAttributeExact(ctx, parent, "size", alloc)) {
                const fc_code = parseFontSizeExecValue(sz_s);
                alloc.free(sz_s);
                const kw = legacyFontSizeCodeToCssKeyword(fc_code);
                if (kw.len > 0) {
                    font_size_to_span = true;
                    fs_span_kw = kw;
                }
            }
        }
    }

    if (before_kids.items.len > 0) {
        let use_font_clone = false;
        let left_color_val: []u8 = [];
        defer if (left_color_val.len > 0) alloc.free(left_color_val);
        if (convert_left_span_to_font && std.mem.eql(u8, cmd, "forecolor") && std.mem.eql(u8, ptag, "span") && getPropInt(ctx, node, "nodeType", 0) == 1) {
            const ntag = getNodeTagLower(ctx, node, alloc);
            const node_is_font = std.mem.eql(u8, ntag, "font");
            if (ntag.len > 0) alloc.free(ntag);
            if (node_is_font) {
                if (pc := getNodeColorValue(ctx, parent, false, alloc)) {
                    if (!isNonOpaqueCssColor(pc)) {
                        use_font_clone = true;
                        left_color_val = pc;
                    } else {
                        alloc.free(pc);
                    }
                }
            }
        }
        const clone_tag: []const u8 = if (font_size_to_span) "span" else if (use_font_clone) "font" else ptag;
        const tj = jsNewString(ctx, clone_tag);
        let ca: [1]JSValue = [tj];
        const left_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
        JS_FreeValue(ctx, tj);
        if (!jsIsException(left_clone)) {
            if (font_size_to_span) {
                const st_l = getPropCStr(ctx, left_clone, "style");
                if (jsIsObj(st_l)) {
                    unsafe { * = JS_SetPropertyStr(ctx, st_l, "fontSize", jsNewString(ctx, fs_span_kw)); }
                }
                JS_FreeValue(ctx, st_l);
            } else if (use_font_clone) {
                setFontAttrForCmd(ctx, left_clone, "forecolor", left_color_val, alloc);
            } else {
                copyPureInlineValueAttr(ctx, left_clone, parent, ptag, cmd, alloc);
            }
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
            let ia: [2]JSValue = [left_clone, parent];
            const ir = unsafe { JS_Call(ctx, ins_g, grand, 2, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            JS_FreeValue(ctx, left_clone);
        } else {
            * = JS_GetException(ctx);
        }
    }

    let ia2: [2]JSValue = [node, parent];
    const ir2 = unsafe { JS_Call(ctx, ins_g, grand, 2, @ptrCast(&ia2[0])) };
    if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);

    const rem_fc = getPropCStr(ctx, parent, "firstChild");
    const is_empty = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (is_empty) {
        let ra: [1]JSValue = [parent];
        const rr = unsafe { JS_Call(ctx, rem_g, grand, 1, @ptrCast(&ra[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
    } else if (font_size_to_span) {
        const sj_r = jsNewString(ctx, "span");
        let ra_r: [1]JSValue = [sj_r];
        const right_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ra_r[0])) };
        JS_FreeValue(ctx, sj_r);
        if (!jsIsException(right_clone)) {
            const st_r = getPropCStr(ctx, right_clone, "style");
            if (jsIsObj(st_r)) {
                unsafe { * = JS_SetPropertyStr(ctx, st_r, "fontSize", jsNewString(ctx, fs_span_kw)); }
            }
            JS_FreeValue(ctx, st_r);
            const app_r = getPropCStr(ctx, right_clone, "appendChild");
            if (JS_IsFunction(ctx, app_r)) {
                while (true) {
                    const ch_r = getPropCStr(ctx, parent, "firstChild");
                    if (!jsIsObj(ch_r)) {
                        JS_FreeValue(ctx, ch_r);
                        break;
                    }
                    let aa_r: [1]JSValue = [ch_r];
                    const ar_r = unsafe { JS_Call(ctx, app_r, right_clone, 1, @ptrCast(&aa_r[0])) };
                    if (jsIsException(ar_r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_r);
                    JS_FreeValue(ctx, ch_r);
                }
            }
            JS_FreeValue(ctx, app_r);
            let ia_r: [2]JSValue = [right_clone, parent];
            const ir_r = unsafe { JS_Call(ctx, ins_g, grand, 2, @ptrCast(&ia_r[0])) };
            if (jsIsException(ir_r)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_r);
            let rem_a: [1]JSValue = [parent];
            const rr_a = unsafe { JS_Call(ctx, rem_g, grand, 1, @ptrCast(&rem_a[0])) };
            if (jsIsException(rr_a)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_a);
            JS_FreeValue(ctx, right_clone);
        } else {
            * = JS_GetException(ctx);
        }
    }
}

fn splitOutOfPureInlineValueParent(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, val: []const u8, alloc: std.mem.Allocator) {
    splitOutOfPureInlineValueParentImpl(ctx, doc, node, cmd, val, true, alloc);
}

fn clearFontSizeFromStyleElem(ctx: *JSContext, elem: JSValue, alloc: std.mem.Allocator) {
    const st_obj = getPropCStr(ctx, elem, "style");
    if (jsIsObj(st_obj)) {
        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, "")); }
    }
    JS_FreeValue(ctx, st_obj);
    if (sv := callGetAttributeLower(ctx, elem, "style", alloc)) {
        const empty_s = std.mem.trim(u8, sv, " \t\r\n").len == 0;
        alloc.free(sv);
        if (empty_s) callRemoveAttribute(ctx, elem, "style");
    }
}

fn stripOrSplitSpanFontSize(ctx: *JSContext, doc: JSValue, node: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return;
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    const parent = getPropCStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent) || getPropInt(ctx, parent, "nodeType", 0) != 1) return;
    if (jsIsObj(host) && jsStrictEq(parent, host)) return;
    const ptag = getNodeTagLower(ctx, parent, alloc);
    defer if (ptag.len > 0) alloc.free(ptag);
    if (!std.mem.eql(u8, ptag, "span")) return;
    if (!elemHasOwnInlineValueProp(ctx, parent, ptag, "fontsize", alloc)) return;
    if (isPureInlineValueElem(ctx, parent, ptag, "fontsize", alloc)) return;

    let before_kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &before_kids);
    let k = getPropCStr(ctx, parent, "firstChild");
    while (jsIsObj(k) && !jsStrictEq(k, node)) {
        before_kids.append(alloc, JS_DupValue(ctx, k)) catch {};
        const nk = getPropCStr(ctx, k, "nextSibling");
        JS_FreeValue(ctx, k);
        k = nk;
    }
    JS_FreeValue(ctx, k);
    const ns_chk = getPropCStr(ctx, node, "nextSibling");
    const has_after = jsIsObj(ns_chk);
    JS_FreeValue(ctx, ns_chk);

    if (before_kids.items.len == 0 && !has_after) {
        clearFontSizeFromStyleElem(ctx, parent, alloc);
        return;
    }

    const grand = getPropCStr(ctx, parent, "parentNode");
    defer JS_FreeValue(ctx, grand);
    if (!jsIsObj(grand)) return;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ins_g = getPropCStr(ctx, grand, "insertBefore");
    const rem_g = getPropCStr(ctx, grand, "removeChild");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ins_g);
    defer JS_FreeValue(ctx, rem_g);
    if (!JS_IsFunction(ctx, ce_fn) || !JS_IsFunction(ctx, ins_g) || !JS_IsFunction(ctx, rem_g)) return;

    const style_raw = callGetAttributeExact(ctx, parent, "style", alloc);
    defer if (style_raw != null) alloc.free(style_raw.?);

    if (before_kids.items.len > 0) {
        const sj = jsNewString(ctx, "span");
        let sa: [1]JSValue = [sj];
        const left_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sa[0])) };
        JS_FreeValue(ctx, sj);
        if (!jsIsException(left_clone)) {
            if (sv := style_raw) {
                if (sv.len > 0) callSetAttribute(ctx, left_clone, "style", sv);
            }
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
            let ia: [2]JSValue = [left_clone, parent];
            const ir = unsafe { JS_Call(ctx, ins_g, grand, 2, @ptrCast(&ia[0])) };
            if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
            JS_FreeValue(ctx, left_clone);
        } else {
            * = JS_GetException(ctx);
        }
    }

    const mj = jsNewString(ctx, "span");
    let ma: [1]JSValue = [mj];
    const mid_clone = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ma[0])) };
    JS_FreeValue(ctx, mj);
    if (!jsIsException(mid_clone)) {
        if (sv := style_raw) {
            if (sv.len > 0) callSetAttribute(ctx, mid_clone, "style", sv);
        }
        clearFontSizeFromStyleElem(ctx, mid_clone, alloc);
        const app_m = getPropCStr(ctx, mid_clone, "appendChild");
        if (JS_IsFunction(ctx, app_m)) {
            let aa: [1]JSValue = [node];
            const ar = unsafe { JS_Call(ctx, app_m, mid_clone, 1, @ptrCast(&aa[0])) };
            if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        }
        JS_FreeValue(ctx, app_m);
        let ia2: [2]JSValue = [mid_clone, parent];
        const ir2 = unsafe { JS_Call(ctx, ins_g, grand, 2, @ptrCast(&ia2[0])) };
        if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
        JS_FreeValue(ctx, mid_clone);
    } else {
        * = JS_GetException(ctx);
    }

    const rem_fc = getPropCStr(ctx, parent, "firstChild");
    const is_empty = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (is_empty) {
        let ra: [1]JSValue = [parent];
        const rr = unsafe { JS_Call(ctx, rem_g, grand, 1, @ptrCast(&ra[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
    }
}

fn mergeWithPrevInlineValueWrapper(ctx: *JSContext, wrapper: JSValue, cmd: []const u8, alloc: std.mem.Allocator) {
    if (!jsIsObj(wrapper)) return;
    const prev = getPropCStr(ctx, wrapper, "previousSibling");
    defer JS_FreeValue(ctx, prev);
    if (!jsIsObj(prev) || getPropInt(ctx, prev, "nodeType", 0) != 1) return;
    const wtag = getNodeTagLower(ctx, wrapper, alloc);
    defer if (wtag.len > 0) alloc.free(wtag);
    const ptag = getNodeTagLower(ctx, prev, alloc);
    defer if (ptag.len > 0) alloc.free(ptag);
    if (wtag.len == 0 || !std.mem.eql(u8, wtag, ptag)) return;
    if (!isPureInlineValueElem(ctx, prev, ptag, cmd, alloc)) return;
    if (!isPureInlineValueElem(ctx, wrapper, wtag, cmd, alloc)) return;

    let same_attr = false;
    if (std.mem.eql(u8, wtag, "span")) {
        const ws = callGetAttributeLower(ctx, wrapper, "style", alloc);
        const ps = callGetAttributeLower(ctx, prev, "style", alloc);
        if (ws != null && ps != null) {
            same_attr = std.mem.eql(u8, std.mem.trim(u8, ws.?, " \t\r\n;"), std.mem.trim(u8, ps.?, " \t\r\n;"));
        }
        if (ws != null) alloc.free(ws.?);
        if (ps != null) alloc.free(ps.?);
    } else if (std.mem.eql(u8, wtag, "font")) {
        const attr_name: []const u8 = if (std.mem.eql(u8, cmd, "fontname")) "face" else if (std.mem.eql(u8, cmd, "forecolor")) "color" else "size";
        const wa = callGetAttributeLower(ctx, wrapper, attr_name, alloc);
        const pa = callGetAttributeLower(ctx, prev, attr_name, alloc);
        if (wa != null && pa != null) {
            same_attr = std.mem.eql(u8, wa.?, pa.?);
        }
        if (wa != null) alloc.free(wa.?);
        if (pa != null) alloc.free(pa.?);
    }
    if (!same_attr && (std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor"))) {
        const is_bg = !std.mem.eql(u8, cmd, "forecolor");
        if (pc := getNodeColorValue(ctx, prev, is_bg, alloc)) {
            defer alloc.free(pc);
            if (wc := getNodeColorValue(ctx, wrapper, is_bg, alloc)) {
                defer alloc.free(wc);
                same_attr = colorsMatchCss(pc, wc);
            }
        }
    }
    if (!same_attr) return;

    const parent = getPropCStr(ctx, wrapper, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const app_prev = getPropCStr(ctx, prev, "appendChild");
    const rem_p = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, app_prev);
    defer JS_FreeValue(ctx, rem_p);
    if (!JS_IsFunction(ctx, app_prev) || !JS_IsFunction(ctx, rem_p)) return;

    let ch = getPropCStr(ctx, wrapper, "firstChild");
    while (jsIsObj(ch)) {
        const nch = getPropCStr(ctx, ch, "nextSibling");
        let aa: [1]JSValue = [ch];
        const ar = unsafe { JS_Call(ctx, app_prev, prev, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, ch);
        ch = nch;
    }
    JS_FreeValue(ctx, ch);
    let ra: [1]JSValue = [wrapper];
    const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
}

fn mergeInlineValueAcrossMonospace(ctx: *JSContext, wrapper: JSValue, cmd: []const u8, selected_opt: (*const std.ArrayListUnmanaged(JSValue))?, alloc: std.mem.Allocator) {
    if (!jsIsObj(wrapper) || !std.mem.eql(u8, cmd, "fontname")) return;
    const parent = getPropCStr(ctx, wrapper, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return;
    const prev = getPropCStr(ctx, wrapper, "previousSibling");
    defer JS_FreeValue(ctx, prev);
    if (!jsIsObj(prev) || getPropInt(ctx, prev, "nodeType", 0) != 1) return;
    const ptag = getNodeTagLower(ctx, prev, alloc);
    defer if (ptag.len > 0) alloc.free(ptag);
    const is_mono_inline = std.mem.eql(u8, ptag, "code") || std.mem.eql(u8, ptag, "kbd") ||
        std.mem.eql(u8, ptag, "samp") || std.mem.eql(u8, ptag, "tt");
    if (!is_mono_inline) return;
    if (sel_list := selected_opt) {
        if (subtreeHasUnselectedEditableText(ctx, prev, sel_list)) return;
    }
    const prev2 = getPropCStr(ctx, prev, "previousSibling");
    defer JS_FreeValue(ctx, prev2);
    if (!jsIsObj(prev2) || getPropInt(ctx, prev2, "nodeType", 0) != 1) return;

    const wtag = getNodeTagLower(ctx, wrapper, alloc);
    defer if (wtag.len > 0) alloc.free(wtag);
    const p2tag = getNodeTagLower(ctx, prev2, alloc);
    defer if (p2tag.len > 0) alloc.free(p2tag);
    if (wtag.len == 0 || !std.mem.eql(u8, wtag, p2tag)) return;
    if (!isPureInlineValueElem(ctx, prev2, p2tag, cmd, alloc)) return;
    if (!isPureInlineValueElem(ctx, wrapper, wtag, cmd, alloc)) return;

    let same_attr = false;
    if (std.mem.eql(u8, wtag, "span")) {
        const ws = callGetAttributeLower(ctx, wrapper, "style", alloc);
        const ps = callGetAttributeLower(ctx, prev2, "style", alloc);
        if (ws != null && ps != null) {
            same_attr = std.mem.eql(u8, std.mem.trim(u8, ws.?, " \t\r\n;"), std.mem.trim(u8, ps.?, " \t\r\n;"));
        }
        if (ws != null) alloc.free(ws.?);
        if (ps != null) alloc.free(ps.?);
    } else if (std.mem.eql(u8, wtag, "font")) {
        const wa = callGetAttributeLower(ctx, wrapper, "face", alloc);
        const pa = callGetAttributeLower(ctx, prev2, "face", alloc);
        if (wa != null && pa != null) {
            same_attr = std.mem.eql(u8, wa.?, pa.?);
        }
        if (wa != null) alloc.free(wa.?);
        if (pa != null) alloc.free(pa.?);
    }
    if (!same_attr) return;

    const app_prev2 = getPropCStr(ctx, prev2, "appendChild");
    const rem_p = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, app_prev2);
    defer JS_FreeValue(ctx, rem_p);
    if (!JS_IsFunction(ctx, app_prev2) || !JS_IsFunction(ctx, rem_p)) return;

    let ma: [1]JSValue = [prev];
    const mr = unsafe { JS_Call(ctx, app_prev2, prev2, 1, @ptrCast(&ma[0])) };
    if (jsIsException(mr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, mr);

    let ch = getPropCStr(ctx, wrapper, "firstChild");
    while (jsIsObj(ch)) {
        const nch = getPropCStr(ctx, ch, "nextSibling");
        let aa: [1]JSValue = [ch];
        const ar = unsafe { JS_Call(ctx, app_prev2, prev2, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, ch);
        ch = nch;
    }
    JS_FreeValue(ctx, ch);
    let ra: [1]JSValue = [wrapper];
    const rr = unsafe { JS_Call(ctx, rem_p, parent, 1, @ptrCast(&ra[0])) };
    if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
}

fn nodeAlreadyHasInlineValue(ctx: *JSContext, node: JSValue, cmd: []const u8, val: []const u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    if (std.mem.eql(u8, cmd, "fontname")) {
        if (cur := getNodeFontNameValue(ctx, node, alloc)) {
            defer alloc.free(cur);
            return std.ascii.eqlIgnoreCase(std.mem.trim(u8, cur, " \t\r\n"), std.mem.trim(u8, val, " \t\r\n"));
        }
        return false;
    }
    if (std.mem.eql(u8, cmd, "fontsize")) {
        const cur_fs = getNodeFontSizeValue(ctx, node, alloc);
        return std.mem.eql(u8, cur_fs, val);
    }
    if (std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) {
        const is_bg = !std.mem.eql(u8, cmd, "forecolor");
        if (cur := getNodeColorValue(ctx, node, is_bg, alloc)) {
            defer alloc.free(cur);
            return colorsMatchCss(cur, val);
        }
        return false;
    }
    return false;
}

fn ancestorMatchesInlineValue(ctx: *JSContext, elem: JSValue, cmd: []const u8, val: []const u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem)) return false;
    const p = getPropCStr(ctx, elem, "parentNode");
    defer JS_FreeValue(ctx, p);
    if (!jsIsObj(p) || getPropInt(ctx, p, "nodeType", 0) != 1) return false;
    return nodeAlreadyHasInlineValue(ctx, p, cmd, val, alloc);
}

fn elemHasOwnInlineValueProp(ctx: *JSContext, elem: JSValue, tag: []const u8, cmd: []const u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(elem)) return false;
    if (std.mem.eql(u8, cmd, "fontname")) {
        if (std.mem.eql(u8, tag, "tt") || std.mem.eql(u8, tag, "code") ||
            std.mem.eql(u8, tag, "kbd") || std.mem.eql(u8, tag, "samp") ||
            std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "listing") ||
            std.mem.eql(u8, tag, "plaintext") || std.mem.eql(u8, tag, "xmp"))
        {
            return true;
        }
    }
    if (std.mem.eql(u8, cmd, "fontsize")) {
        if (std.mem.eql(u8, tag, "big") || std.mem.eql(u8, tag, "small")) {
            return true;
        }
    }
    if (std.mem.eql(u8, tag, "font")) {
        if (std.mem.eql(u8, cmd, "fontname")) {
            if (v := callGetAttributeExact(ctx, elem, "face", alloc)) {
                const non_empty = v.len > 0;
                alloc.free(v);
                if (non_empty) return true;
            }
        } else if (std.mem.eql(u8, cmd, "forecolor")) {
            if (v := callGetAttributeExact(ctx, elem, "color", alloc)) {
                const non_empty = v.len > 0;
                alloc.free(v);
                if (non_empty) return true;
            }
        } else if (std.mem.eql(u8, cmd, "fontsize")) {
            if (v := callGetAttributeExact(ctx, elem, "size", alloc)) {
                const non_empty = v.len > 0;
                alloc.free(v);
                if (non_empty) return true;
            }
        }
    }
    const st_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, st_obj);
    if (!jsIsObj(st_obj)) return false;
    const pv = if (std.mem.eql(u8, cmd, "fontname"))
        getPropCStr(ctx, st_obj, "fontFamily")
    else if (std.mem.eql(u8, cmd, "fontsize"))
        getPropCStr(ctx, st_obj, "fontSize")
    else if (std.mem.eql(u8, cmd, "forecolor"))
        getPropCStr(ctx, st_obj, "color")
    else
        getPropCStr(ctx, st_obj, "backgroundColor");
    defer JS_FreeValue(ctx, pv);
    if (jsToBool(ctx, pv)) {
        if (s := valueToSlice(ctx, pv, alloc)) {
            const trimmed = std.mem.trim(u8, s, " \t\r\n");
            const has_val = trimmed.len > 0;
            alloc.free(s);
            if (has_val) return true;
        }
    }
    return false;
}

fn promoteInlineValueWrapTarget(ctx: *JSContext, start_node: JSValue, host: JSValue, cmd: []const u8, selected_opt: (*const std.ArrayListUnmanaged(JSValue))?, alloc: std.mem.Allocator): JSValue {
    let cur = JS_DupValue(ctx, start_node);
    let steps: usize = 0;
    while (steps < 64) : (steps += 1) {
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p) || getPropInt(ctx, p, "nodeType", 0) != 1) {
            JS_FreeValue(ctx, p);
            break;
        }
        if (jsIsObj(host) && jsStrictEq(p, host)) {
            JS_FreeValue(ctx, p);
            break;
        }
        if (!isNodeEditable(ctx, p) || isBlockNodeForEditing(ctx, p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const ptag = getNodeTagLower(ctx, p, alloc);
        const is_void_or_atomic = std.mem.eql(u8, ptag, "br") || std.mem.eql(u8, ptag, "img") ||
            std.mem.eql(u8, ptag, "hr") || std.mem.eql(u8, ptag, "input") ||
            std.mem.eql(u8, ptag, "textarea") || std.mem.eql(u8, ptag, "select") ||
            std.mem.eql(u8, ptag, "button") || (std.mem.eql(u8, ptag, "a") && std.mem.eql(u8, cmd, "forecolor"));
        const is_pure = isPureInlineValueElem(ctx, p, ptag, cmd, alloc);
        const has_own = elemHasOwnInlineValueProp(ctx, p, ptag, cmd, alloc);
        if (ptag.len > 0) alloc.free(ptag);
        if (is_void_or_atomic || is_pure || has_own) {
            JS_FreeValue(ctx, p);
            break;
        }
        if (sel_list := selected_opt) {
            if (subtreeHasUnselectedEditableText(ctx, p, sel_list)) {
                JS_FreeValue(ctx, p);
                break;
            }
        } else {
            const pfc = getPropCStr(ctx, p, "firstChild");
            const plc = getPropCStr(ctx, p, "lastChild");
            const is_sole = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, cur) && jsStrictEq(plc, cur);
            JS_FreeValue(ctx, pfc);
            JS_FreeValue(ctx, plc);
            if (!is_sole) {
                JS_FreeValue(ctx, p);
                break;
            }
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    return cur;
}

fn cssFontSizeKeywordToLegacyCode(raw: []const u8): u8 {
    const t = std.mem.trim(u8, raw, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(t, "x-small")) return 1;
    if (std.ascii.eqlIgnoreCase(t, "small")) return 2;
    if (std.ascii.eqlIgnoreCase(t, "medium")) return 3;
    if (std.ascii.eqlIgnoreCase(t, "large")) return 4;
    if (std.ascii.eqlIgnoreCase(t, "x-large")) return 5;
    if (std.ascii.eqlIgnoreCase(t, "xx-large")) return 6;
    return 0;
}

fn createFontSizeCloneElem(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, is_font_tag: bool, font_size_attr: []const u8, style_fs: []const u8, style_with_css: bool): JSValue {
    let use_font = false;
    let font_code_str: []const u8 = "";
    let span_fs_val: []const u8 = "";
    if (is_font_tag) {
        const fc_code = parseFontSizeExecValue(font_size_attr);
        const kw = legacyFontSizeCodeToCssKeyword(fc_code);
        if (style_with_css && kw.len > 0) {
            span_fs_val = kw;
        } else {
            use_font = true;
            font_code_str = legacyFontSizeCodeToStr(fc_code);
        }
    } else {
        const t = std.mem.trim(u8, style_fs, " \t\r\n");
        const kw_code = cssFontSizeKeywordToLegacyCode(t);
        if (!style_with_css && kw_code >= 1 && kw_code <= 6) {
            use_font = true;
            font_code_str = legacyFontSizeCodeToStr(kw_code);
        } else {
            span_fs_val = t;
        }
    }
    const tag_s: []const u8 = if (use_font) "font" else "span";
    const tj = jsNewString(ctx, tag_s);
    let ca: [1]JSValue = [tj];
    const el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, tj);
    if (jsIsException(el)) {
        * = JS_GetException(ctx);
        return jsUndefined();
    }
    if (use_font) {
        callSetAttribute(ctx, el, "size", font_code_str);
    } else {
        const st_o = getPropCStr(ctx, el, "style");
        if (jsIsObj(st_o)) {
            unsafe { * = JS_SetPropertyStr(ctx, st_o, "fontSize", jsNewString(ctx, span_fs_val)); }
        }
        JS_FreeValue(ctx, st_o);
    }
    return el;
}

fn tryPushDownFontSizeToDefault(
    ctx: *JSContext,
    doc: JSValue,
    range: JSValue,
    ce_fn: JSValue,
    ct_fn: JSValue,
    sc: JSValue,
    so: i32,
    eo: i32,
    style_with_css: bool,
    alloc: std.mem.Allocator,
): bool {
    const parent = getPropCStr(ctx, sc, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return false;
    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);

    let has_fs_anc = false;
    let chk = JS_DupValue(ctx, parent);
    while (jsIsObj(chk) && (!jsIsObj(host) || !jsStrictEq(chk, host)) && getPropInt(ctx, chk, "nodeType", 0) == 1) {
        const ctag = getNodeTagLower(ctx, chk, alloc);
        const own_fs = elemHasOwnInlineValueProp(ctx, chk, ctag, "fontsize", alloc);
        if (ctag.len > 0) alloc.free(ctag);
        if (own_fs) {
            has_fs_anc = true;
            break;
        }
        const nchk = getPropCStr(ctx, chk, "parentNode");
        JS_FreeValue(ctx, chk);
        chk = nchk;
    }
    JS_FreeValue(ctx, chk);
    if (!has_fs_anc) return false;

    const data_v = getPropCStr(ctx, sc, "data");
    let full_s: []u8 = [];
    if (!jsIsUndefined(data_v)) {
        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
    }
    JS_FreeValue(ctx, data_v);
    defer if (full_s.len > 0) alloc.free(full_s);

    const flen = utf16LenOfUtf8(full_s);
    const c_so = if (so < 0) @as(i32, 0) else if (so > flen) flen else so;
    const c_eo = if (eo < c_so) c_so else if (eo > flen) flen else eo;
    if (c_eo <= c_so) return false;

    const u_so = utf16OffsetToUtf8Byte(full_s, c_so);
    const u_eo = utf16OffsetToUtf8Byte(full_s, c_eo);
    const before = full_s[0..u_so];
    const selected = full_s[u_so..u_eo];
    const after = full_s[u_eo..full_s.len];

    let mid = JS_DupValue(ctx, sc);
    if (before.len > 0 || after.len > 0) {
        const ins_fn = getPropCStr(ctx, parent, "insertBefore");
        const rem_fn = getPropCStr(ctx, parent, "removeChild");
        if (!JS_IsFunction(ctx, ct_fn) || !JS_IsFunction(ctx, ins_fn) || !JS_IsFunction(ctx, rem_fn)) {
            JS_FreeValue(ctx, ins_fn);
            JS_FreeValue(ctx, rem_fn);
            JS_FreeValue(ctx, mid);
            return false;
        }
        if (before.len > 0) {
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
        const mj = jsNewString(ctx, selected);
        let ma: [1]JSValue = [mj];
        const mn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ma[0])) };
        JS_FreeValue(ctx, mj);
        if (!jsIsException(mn)) {
            let ia2: [2]JSValue = [mn, sc];
            const ir2 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia2[0])) };
            if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
            JS_FreeValue(ctx, mid);
            mid = mn;
        } else {
            * = JS_GetException(ctx);
            JS_FreeValue(ctx, ins_fn);
            JS_FreeValue(ctx, rem_fn);
            JS_FreeValue(ctx, mid);
            return false;
        }
        if (after.len > 0) {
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
        let ra: [1]JSValue = [sc];
        const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
        JS_FreeValue(ctx, ins_fn);
        JS_FreeValue(ctx, rem_fn);
    }
    defer JS_FreeValue(ctx, mid);

    let to_unwrap = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &to_unwrap);
    let branch = JS_DupValue(ctx, mid);
    let anc = getPropCStr(ctx, branch, "parentNode");
    let steps: usize = 0;
    while (jsIsObj(anc) && (!jsIsObj(host) || !jsStrictEq(anc, host)) && getPropInt(ctx, anc, "nodeType", 0) == 1 && steps < 64) : (steps += 1) {
        const next_anc = getPropCStr(ctx, anc, "parentNode");
        const atag = getNodeTagLower(ctx, anc, alloc);
        const own_fs = elemHasOwnInlineValueProp(ctx, anc, atag, "fontsize", alloc);
        if (own_fs) {
            const is_font_tag = std.mem.eql(u8, atag, "font");
            let font_sz_attr: []u8 = [];
            let style_fs_val: []u8 = [];
            defer if (font_sz_attr.len > 0) alloc.free(font_sz_attr);
            defer if (style_fs_val.len > 0) alloc.free(style_fs_val);
            if (is_font_tag) {
                if (sv := callGetAttributeExact(ctx, anc, "size", alloc)) font_sz_attr = sv;
            } else {
                const st_o = getPropCStr(ctx, anc, "style");
                if (jsIsObj(st_o)) {
                    const fsv = getPropCStr(ctx, st_o, "fontSize");
                    if (jsToBool(ctx, fsv)) {
                        if (sv := valueToSlice(ctx, fsv, alloc)) style_fs_val = sv;
                    }
                    JS_FreeValue(ctx, fsv);
                }
                JS_FreeValue(ctx, st_o);
            }
            const should_wrap = if (is_font_tag) (font_sz_attr.len > 0) else (style_fs_val.len > 0);
            if (should_wrap) {
                let kids = std.ArrayListUnmanaged(JSValue).empty;
                collectNodeChildren(ctx, anc, &kids);
                const ins_a = getPropCStr(ctx, anc, "insertBefore");
                if (JS_IsFunction(ctx, ins_a)) {
                    let ki: usize = 0;
                    while (ki < kids.items.len) : (ki += 1) {
                        const ch = kids.items[ki];
                        if (jsStrictEq(ch, branch)) continue;
                        const wrap_el = createFontSizeCloneElem(ctx, doc, ce_fn, is_font_tag, font_sz_attr, style_fs_val, style_with_css);
                        if (jsIsObj(wrap_el)) {
                            let ia_w: [2]JSValue = [wrap_el, ch];
                            const ir_w = unsafe { JS_Call(ctx, ins_a, anc, 2, @ptrCast(&ia_w[0])) };
                            if (jsIsException(ir_w)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_w);
                            const app_w = getPropCStr(ctx, wrap_el, "appendChild");
                            if (JS_IsFunction(ctx, app_w)) {
                                let aa_w: [1]JSValue = [ch];
                                const ar_w = unsafe { JS_Call(ctx, app_w, wrap_el, 1, @ptrCast(&aa_w[0])) };
                                if (jsIsException(ar_w)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_w);
                            }
                            JS_FreeValue(ctx, app_w);
                            JS_FreeValue(ctx, wrap_el);
                        }
                    }
                }
                JS_FreeValue(ctx, ins_a);
                freeJSValueList(ctx, &kids);
                if (is_font_tag) {
                    callRemoveAttribute(ctx, anc, "size");
                    if (elemAttrCount(ctx, anc) == 0) {
                        to_unwrap.append(alloc, JS_DupValue(ctx, anc)) catch {};
                    }
                } else {
                    clearFontSizeFromStyleElem(ctx, anc, alloc);
                    if (std.mem.eql(u8, atag, "span") && elemAttrCount(ctx, anc) == 0) {
                        to_unwrap.append(alloc, JS_DupValue(ctx, anc)) catch {};
                    }
                }
            }
        }
        if (atag.len > 0) alloc.free(atag);
        JS_FreeValue(ctx, branch);
        branch = anc;
        anc = next_anc;
    }
    JS_FreeValue(ctx, branch);
    JS_FreeValue(ctx, anc);
    let ui: usize = 0;
    while (ui < to_unwrap.items.len) : (ui += 1) {
        unwrapPreservingChildren(ctx, to_unwrap.items[ui]);
    }
    setRangeEndpoints(ctx, range, mid, 0, mid, utf16LenOfUtf8(selected));
    return true;
}

fn applyInlineValueStyle(ctx: *JSContext, doc: JSValue, range: JSValue, cmd: []const u8, raw_val: []const u8, style_with_css: bool): bool {
    if (raw_val.len == 0) return false;
    const alloc = std.heap.c_allocator;
    const is_fontsize = std.mem.eql(u8, cmd, "fontsize");
    const fs_code: u8 = if (is_fontsize) parseFontSizeExecValue(raw_val) else 0;
    if (is_fontsize && fs_code == 0) return false;
    const val: []const u8 = if (is_fontsize) legacyFontSizeCodeToStr(fs_code) else raw_val;
    const fs_css_val: []const u8 = if (is_fontsize) legacyFontSizeCodeToCssKeyword(fs_code) else "";
    const is_color_cmd = std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor");
    let css_color_norm: []u8 = [];
    defer if (css_color_norm.len > 0) alloc.free(css_color_norm);
    if (is_color_cmd) {
        const parsed = parseCssColorRgba(val) orelse return true;
        css_color_norm = formatCssColorRgba(&parsed, alloc);
    }
    const css_val: []const u8 = if (css_color_norm.len > 0) css_color_norm else val;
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
    const is_fg_non_opaque = std.mem.eql(u8, cmd, "forecolor") && isNonOpaqueCssColor(val);
    const use_span = if (is_fontsize) (style_with_css && fs_code != 7) else (style_with_css || is_bg || is_fg_non_opaque);
    const wrap_tag: []const u8 = if (use_span) "span" else "font";

    // Helper closure-like logic: configure wrapper element
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 3 && eo > so) {
        const parent = getPropCStr(ctx, sc, "parentNode");
        defer JS_FreeValue(ctx, parent);
        // Skip wrapping if effective inline value already matches target
        // Exception: when sole child of pure <span style="..."> or <font ...>, convert/normalize to match styleWithCSS
        if (nodeAlreadyHasInlineValue(ctx, sc, cmd, val, alloc)) {
            if ((std.mem.eql(u8, cmd, "fontname") || std.mem.eql(u8, cmd, "forecolor") || is_fontsize) && jsIsObj(parent) && so == 0 && eo == getNodeTextLen(ctx, sc)) {
                const ptag_c = getNodeTagLower(ctx, parent, alloc);
                const is_pure_span = std.mem.eql(u8, ptag_c, "span") && isPureInlineValueElem(ctx, parent, ptag_c, cmd, alloc);
                const is_pure_font = std.mem.eql(u8, ptag_c, "font") && isPureInlineValueElem(ctx, parent, ptag_c, cmd, alloc);
                if (ptag_c.len > 0) alloc.free(ptag_c);
                if ((is_pure_span || is_pure_font) && !ancestorMatchesInlineValue(ctx, parent, cmd, val, alloc)) {
                    const pfc_c = getPropCStr(ctx, parent, "firstChild");
                    const plc_c = getPropCStr(ctx, parent, "lastChild");
                    const sole_c = jsIsObj(pfc_c) && jsIsObj(plc_c) && jsStrictEq(pfc_c, plc_c);
                    JS_FreeValue(ctx, pfc_c);
                    JS_FreeValue(ctx, plc_c);
                    if (sole_c) {
                        if (!use_span && is_pure_font && (std.mem.eql(u8, cmd, "forecolor") || is_fontsize)) {
                            setFontAttrForCmd(ctx, parent, cmd, val, alloc);
                        } else if ((!use_span && is_pure_span) || (use_span && is_pure_font && (std.mem.eql(u8, cmd, "forecolor") || is_fontsize))) {
                            const grand_c = getPropCStr(ctx, parent, "parentNode");
                            defer JS_FreeValue(ctx, grand_c);
                            if (jsIsObj(grand_c)) {
                                const fj = jsNewString(ctx, wrap_tag);
                                let fa: [1]JSValue = [fj];
                                const new_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&fa[0])) };
                                JS_FreeValue(ctx, fj);
                                if (!jsIsException(new_el)) {
                                    if (use_span) {
                                        const st_c = getPropCStr(ctx, new_el, "style");
                                        if (jsIsObj(st_c)) {
                                            if (is_fontsize) {
                                                unsafe { * = JS_SetPropertyStr(ctx, st_c, "fontSize", jsNewString(ctx, fs_css_val)); }
                                            } else {
                                                unsafe { * = JS_SetPropertyStr(ctx, st_c, "color", jsNewString(ctx, css_val)); }
                                            }
                                        }
                                        JS_FreeValue(ctx, st_c);
                                    } else {
                                        setFontAttrForCmd(ctx, new_el, cmd, val, alloc);
                                    }
                                    const ins_g = getPropCStr(ctx, grand_c, "insertBefore");
                                    const app_f = getPropCStr(ctx, new_el, "appendChild");
                                    const rem_g = getPropCStr(ctx, grand_c, "removeChild");
                                    if (JS_IsFunction(ctx, ins_g) && JS_IsFunction(ctx, app_f) && JS_IsFunction(ctx, rem_g)) {
                                        let ia: [2]JSValue = [new_el, parent];
                                        const ir = unsafe { JS_Call(ctx, ins_g, grand_c, 2, @ptrCast(&ia[0])) };
                                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                        let aa: [1]JSValue = [sc];
                                        const ar = unsafe { JS_Call(ctx, app_f, new_el, 1, @ptrCast(&aa[0])) };
                                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                                        let ra: [1]JSValue = [parent];
                                        const rr = unsafe { JS_Call(ctx, rem_g, grand_c, 1, @ptrCast(&ra[0])) };
                                        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                                        setRangeEndpoints(ctx, range, sc, 0, sc, eo);
                                    }
                                    JS_FreeValue(ctx, ins_g);
                                    JS_FreeValue(ctx, app_f);
                                    JS_FreeValue(ctx, rem_g);
                                    JS_FreeValue(ctx, new_el);
                                } else {
                                    * = JS_GetException(ctx);
                                }
                            }
                        }
                    }
                }
            }
            return true;
        }
        if (false && is_fontsize && fs_code == 3) {
            if (tryPushDownFontSizeToDefault(ctx, doc, range, ce_fn, ct_fn, sc, so, eo, style_with_css, alloc)) {
                return true;
            }
        }
        const data_v = getPropCStr(ctx, sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) alloc.free(full_s);

        const flen = utf16LenOfUtf8(full_s);
        const c_so = if (so < 0) @as(i32, 0) else if (so > flen) flen else so;
        const c_eo = if (eo < c_so) c_so else if (eo > flen) flen else eo;
        if (c_eo > c_so && jsIsObj(parent)) {
            // If entire text node is sole child of a pure inline value wrapper whose ancestor already matches val, unwrap it!
            if (c_so == 0 && c_eo == flen) {
                const ptag_a = getNodeTagLower(ctx, parent, alloc);
                const is_pure_p = isPureInlineValueElem(ctx, parent, ptag_a, cmd, alloc);
                if (ptag_a.len > 0) alloc.free(ptag_a);
                if (is_pure_p && ancestorMatchesInlineValue(ctx, parent, cmd, val, alloc)) {
                    let grand_mismatch = false;
                    if (std.mem.eql(u8, cmd, "forecolor")) {
                        const gp_a = getPropCStr(ctx, parent, "parentNode");
                        if (jsIsObj(gp_a) && getPropInt(ctx, gp_a, "nodeType", 0) == 1) {
                            const gtag_a = getNodeTagLower(ctx, gp_a, alloc);
                            if (isPureInlineValueElem(ctx, gp_a, gtag_a, cmd, alloc) && std.mem.eql(u8, gtag_a, "font") && !std.mem.eql(u8, gtag_a, wrap_tag)) {
                                grand_mismatch = true;
                            }
                            if (gtag_a.len > 0) alloc.free(gtag_a);
                        }
                        JS_FreeValue(ctx, gp_a);
                    }
                    const pfc_a = getPropCStr(ctx, parent, "firstChild");
                    const plc_a = getPropCStr(ctx, parent, "lastChild");
                    const sole_a = jsIsObj(pfc_a) && jsIsObj(plc_a) && jsStrictEq(pfc_a, plc_a);
                    JS_FreeValue(ctx, pfc_a);
                    JS_FreeValue(ctx, plc_a);
                    if (sole_a && !grand_mismatch) {
                        unwrapPreservingChildren(ctx, parent);
                        return true;
                    }
                }
            }
            // If entire text node is sole child of an existing <font> and !use_span, update attribute in place
            if (!use_span && c_so == 0 && c_eo == flen) {
                const ptag = getNodeTagLower(ctx, parent, alloc);
                const is_font_p = std.mem.eql(u8, ptag, "font");
                if (ptag.len > 0) alloc.free(ptag);
                if (is_font_p) {
                    const pfc = getPropCStr(ctx, parent, "firstChild");
                    const plc = getPropCStr(ctx, parent, "lastChild");
                    const sole = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, plc);
                    JS_FreeValue(ctx, pfc);
                    JS_FreeValue(ctx, plc);
                    if (sole) {
                        setFontAttrForCmd(ctx, parent, cmd, val, alloc);
                        return true;
                    }
                }
            }
            // If entire text node is sole child of a styled <font> or <span> for hilitecolor/backcolor, set backgroundColor in place
            if (is_bg && c_so == 0 && c_eo == flen) {
                const host_bg = getEditingHost(ctx, sc);
                defer JS_FreeValue(ctx, host_bg);
                if (!jsIsObj(host_bg) || !jsStrictEq(parent, host_bg)) {
                    const ptag_bg = getNodeTagLower(ctx, parent, alloc);
                    const is_span_or_font = std.mem.eql(u8, ptag_bg, "span") || std.mem.eql(u8, ptag_bg, "font");
                    const has_own_bg = elemHasOwnInlineValueProp(ctx, parent, ptag_bg, cmd, alloc);
                    if (ptag_bg.len > 0) alloc.free(ptag_bg);
                    if (is_span_or_font && !has_own_bg && elemAttrCount(ctx, parent) > 0) {
                        const pfc_bg = getPropCStr(ctx, parent, "firstChild");
                        const plc_bg = getPropCStr(ctx, parent, "lastChild");
                        const sole_bg = jsIsObj(pfc_bg) && jsIsObj(plc_bg) && jsStrictEq(pfc_bg, plc_bg);
                        JS_FreeValue(ctx, pfc_bg);
                        JS_FreeValue(ctx, plc_bg);
                        if (sole_bg) {
                            const st_bg = getPropCStr(ctx, parent, "style");
                            if (jsIsObj(st_bg)) {
                                unsafe { * = JS_SetPropertyStr(ctx, st_bg, "backgroundColor", jsNewString(ctx, css_val)); }
                                JS_FreeValue(ctx, st_bg);
                                return true;
                            }
                            JS_FreeValue(ctx, st_bg);
                        }
                    }
                }
            }
            if (c_so == 0 && c_eo == flen) {
                const host_s = getEditingHost(ctx, sc);
                defer JS_FreeValue(ctx, host_s);
                const wrap_target = promoteInlineValueWrapTarget(ctx, sc, host_s, cmd, null, alloc);
                defer JS_FreeValue(ctx, wrap_target);
                if (!jsStrictEq(wrap_target, sc)) {
                    const wt_parent = getPropCStr(ctx, wrap_target, "parentNode");
                    defer JS_FreeValue(ctx, wt_parent);
                    if (jsIsObj(wt_parent)) {
                        const tj = jsNewString(ctx, wrap_tag);
                        let ca: [1]JSValue = [tj];
                        const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
                        JS_FreeValue(ctx, tj);
                        if (!jsIsException(wrapper)) {
                            defer JS_FreeValue(ctx, wrapper);
                            if (use_span) {
                                const st_obj = getPropCStr(ctx, wrapper, "style");
                                if (jsIsObj(st_obj)) {
                                    if (std.mem.eql(u8, cmd, "fontname")) {
                                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontFamily", jsNewString(ctx, val)); }
                                    } else if (std.mem.eql(u8, cmd, "fontsize")) {
                                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, fs_css_val)); }
                                    } else if (std.mem.eql(u8, cmd, "forecolor")) {
                                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, css_val)); }
                                    } else {
                                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, css_val)); }
                                    }
                                }
                                JS_FreeValue(ctx, st_obj);
                            } else {
                                setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
                            }
                            const ins_fn = getPropCStr(ctx, wt_parent, "insertBefore");
                            const app_fn = getPropCStr(ctx, wrapper, "appendChild");
                            defer JS_FreeValue(ctx, ins_fn);
                            defer JS_FreeValue(ctx, app_fn);
                            if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                                let ia: [2]JSValue = [wrapper, wrap_target];
                                const ir = unsafe { JS_Call(ctx, ins_fn, wt_parent, 2, @ptrCast(&ia[0])) };
                                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                                let aa: [1]JSValue = [wrap_target];
                                const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                                if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                            }
                            const next_sib = getPropCStr(ctx, wrapper, "nextSibling");
                            defer JS_FreeValue(ctx, next_sib);
                            splitOutOfPureInlineValueParent(ctx, doc, wrapper, cmd, val, alloc);
                            if (ancestorMatchesInlineValue(ctx, wrapper, cmd, val, alloc)) {
                                unwrapPreservingChildren(ctx, wrapper);
                            } else {
                                mergeWithPrevInlineValueWrapper(ctx, wrapper, cmd, alloc);
                                if (jsIsObj(next_sib)) mergeWithPrevInlineValueWrapper(ctx, next_sib, cmd, alloc);
                            }
                            setRangeEndpoints(ctx, range, sc, 0, sc, flen);
                            return true;
                        } else {
                            * = JS_GetException(ctx);
                        }
                    }
                }
            }
            const u_so = utf16OffsetToUtf8Byte(full_s, c_so);
            const u_eo = utf16OffsetToUtf8Byte(full_s, c_eo);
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
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, fs_css_val)); }
                    } else if (std.mem.eql(u8, cmd, "forecolor")) {
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, css_val)); }
                    } else {
                        unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, css_val)); }
                    }
                }
                JS_FreeValue(ctx, st_obj);
            } else {
                setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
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
            splitOutOfPureInlineValueParent(ctx, doc, wrapper, cmd, val, alloc);
            if (is_fontsize && !use_span) {
                stripOrSplitSpanFontSize(ctx, doc, wrapper, alloc);
            }
            // If wrapper now sits inside an ancestor that already matches val, unwrap wrapper
            let kept_split_fc = false;
            if (std.mem.eql(u8, cmd, "forecolor") && c_so == 0 && c_eo == flen && ancestorMatchesInlineValue(ctx, wrapper, cmd, val, alloc)) {
                const wp = getPropCStr(ctx, wrapper, "parentNode");
                if (jsIsObj(wp) && getPropInt(ctx, wp, "nodeType", 0) == 1) {
                    const wptag = getNodeTagLower(ctx, wp, alloc);
                    const wp_is_pure = isPureInlineValueElem(ctx, wp, wptag, cmd, alloc);
                    const wp_mismatch = wp_is_pure && !std.mem.eql(u8, wptag, wrap_tag);
                    if (wptag.len > 0) alloc.free(wptag);
                    if (wp_mismatch) {
                        splitOutOfPureInlineValueParentImpl(ctx, doc, wrapper, cmd, val, false, alloc);
                        kept_split_fc = true;
                    }
                }
                JS_FreeValue(ctx, wp);
            }
            if (!kept_split_fc && ancestorMatchesInlineValue(ctx, wrapper, cmd, val, alloc)) {
                unwrapPreservingChildren(ctx, wrapper);
            } else if (!kept_split_fc) {
                mergeWithPrevInlineValueWrapper(ctx, wrapper, cmd, alloc);
            }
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
                    let ea: [2]JSValue = [fc, jsInt(utf16LenOfUtf8(selected))];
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
    let sel_nodes = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &sel_nodes);
    let was_split_arr = std.ArrayListUnmanaged(bool).empty;
    defer was_split_arr.deinit(alloc);
    let first_sel_t = jsNull();
    let last_sel_t = jsNull();
    defer JS_FreeValue(ctx, first_sel_t);
    defer JS_FreeValue(ctx, last_sel_t);
    let ti: usize = 0;
    while (ti < texts.items.len) : (ti += 1) {
        const t = texts.items[ti];
        if (!isNodeEditable(ctx, t)) continue;
        if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
        if (is_fontsize && getPropInt(ctx, t, "nodeType", 0) == 1) {
            const btag = getNodeTagLower(ctx, t, alloc);
            const is_br = std.mem.eql(u8, btag, "br");
            if (btag.len > 0) alloc.free(btag);
            if (is_br) continue;
        }
        const sel_t = splitTextNodeBoundary(ctx, doc, t, sc, so, ec, eo);
        const was_split = !jsStrictEq(sel_t, t);
        if (!jsIsObj(first_sel_t)) first_sel_t = JS_DupValue(ctx, sel_t);
        JS_FreeValue(ctx, last_sel_t);
        last_sel_t = JS_DupValue(ctx, sel_t);
        sel_nodes.append(alloc, sel_t) catch JS_FreeValue(ctx, sel_t);
        was_split_arr.append(alloc, was_split) catch {};
    }
    const host_m = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host_m);
    let i: usize = 0;
    while (i < sel_nodes.items.len) : (i += 1) {
        const sel_t = sel_nodes.items[i];
        const was_split = if (i < was_split_arr.items.len) was_split_arr.items[i] else false;

        if (is_fontsize && nodeAlreadyHasInlineValue(ctx, sel_t, cmd, val, alloc)) {
            continue;
        }

        splitOutOfPureInlineValueParent(ctx, doc, sel_t, cmd, val, alloc);

        if (nodeAlreadyHasInlineValue(ctx, sel_t, cmd, val, alloc)) {
            continue;
        }

        const wrap_target = promoteInlineValueWrapTarget(ctx, sel_t, host_m, cmd, &sel_nodes, alloc);
        defer JS_FreeValue(ctx, wrap_target);
        const is_promoted = !jsStrictEq(wrap_target, sel_t);

        const t_parent = getPropCStr(ctx, wrap_target, "parentNode");
        if (jsIsObj(t_parent)) {
            let reused_font = false;
            if (!use_span && !was_split && !is_promoted) {
                const ptag = getNodeTagLower(ctx, t_parent, alloc);
                const is_font_p = std.mem.eql(u8, ptag, "font");
                if (ptag.len > 0) alloc.free(ptag);
                if (is_font_p) {
                    const pfc = getPropCStr(ctx, t_parent, "firstChild");
                    const plc = getPropCStr(ctx, t_parent, "lastChild");
                    const sole = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, plc);
                    JS_FreeValue(ctx, pfc);
                    JS_FreeValue(ctx, plc);
                    if (sole) {
                        setFontAttrForCmd(ctx, t_parent, cmd, val, alloc);
                        reused_font = true;
                    }
                }
            }
            if (!reused_font) {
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
                                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, fs_css_val)); }
                            } else if (std.mem.eql(u8, cmd, "forecolor")) {
                                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, css_val)); }
                            } else {
                                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, css_val)); }
                            }
                        }
                        JS_FreeValue(ctx, st_obj);
                    } else {
                        setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
                    }
                    const ins_fn = getPropCStr(ctx, t_parent, "insertBefore");
                    const app_fn = getPropCStr(ctx, wrapper, "appendChild");
                    if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
                        let ia: [2]JSValue = [wrapper, wrap_target];
                        const ir = unsafe { JS_Call(ctx, ins_fn, t_parent, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                        let aa: [1]JSValue = [wrap_target];
                        const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                    }
                    JS_FreeValue(ctx, ins_fn);
                    JS_FreeValue(ctx, app_fn);
                    splitOutOfPureInlineValueParent(ctx, doc, wrapper, cmd, val, alloc);
                    if (is_fontsize && !use_span) {
                        stripOrSplitSpanFontSize(ctx, doc, wrapper, alloc);
                    }
                    const next_sib = getPropCStr(ctx, wrapper, "nextSibling");
                    if (ancestorMatchesInlineValue(ctx, wrapper, cmd, val, alloc)) {
                        unwrapPreservingChildren(ctx, wrapper);
                    } else {
                        mergeWithPrevInlineValueWrapper(ctx, wrapper, cmd, alloc);
                        mergeInlineValueAcrossMonospace(ctx, wrapper, cmd, &sel_nodes, alloc);
                        if (jsIsObj(next_sib)) mergeWithPrevInlineValueWrapper(ctx, next_sib, cmd, alloc);
                    }
                    JS_FreeValue(ctx, next_sib);
                    JS_FreeValue(ctx, wrapper);
                } else {
                    * = JS_GetException(ctx);
                }
            }
        }
        JS_FreeValue(ctx, t_parent);
    }
    if (jsIsObj(first_sel_t) && jsIsObj(last_sel_t)) {
        setRangeAroundSelectedNodes(ctx, range, first_sel_t, last_sel_t);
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

fn delRemoveChild(ctx: *JSContext, parent: JSValue, child: JSValue) {
    if (!jsIsObj(parent) || !jsIsObj(child)) return;
    const rem_fn = getPropCStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, rem_fn);
    if (JS_IsFunction(ctx, rem_fn)) {
        let ra: [1]JSValue = [child];
        const rr = unsafe { JS_Call(ctx, rem_fn, parent, 1, @ptrCast(&ra[0])) };
        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
    }
}

fn delAppendChild(ctx: *JSContext, parent: JSValue, child: JSValue) {
    if (!jsIsObj(parent) || !jsIsObj(child)) return;
    const app_fn = getPropCStr(ctx, parent, "appendChild");
    defer JS_FreeValue(ctx, app_fn);
    if (JS_IsFunction(ctx, app_fn)) {
        let aa: [1]JSValue = [child];
        const ar = unsafe { JS_Call(ctx, app_fn, parent, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
    }
}

fn delGetChildCount(ctx: *JSContext, parent: JSValue): i32 {
    if (!jsIsObj(parent)) return 0;
    const cn = getPropCStr(ctx, parent, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (!jsIsObj(cn)) return 0;
    return getPropInt(ctx, cn, "length", 0);
}

fn delGetChildAt(ctx: *JSContext, parent: JSValue, idx: i32): JSValue {
    if (!jsIsObj(parent) || idx < 0) return jsNull();
    const cn = getPropCStr(ctx, parent, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (!jsIsObj(cn)) return jsNull();
    const len = getPropInt(ctx, cn, "length", 0);
    if (idx >= len) return jsNull();
    return unsafe { JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(idx))) };
}

fn delGetIndexInParent(ctx: *JSContext, node: JSValue, parent: JSValue): i32 {
    if (!jsIsObj(node) || !jsIsObj(parent)) return 0;
    const cn = getPropCStr(ctx, parent, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (!jsIsObj(cn)) return 0;
    const len = getPropInt(ctx, cn, "length", 0);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const ch = unsafe { JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(i))) };
        const eq = jsStrictEq(ch, node);
        JS_FreeValue(ctx, ch);
        if (eq) return i;
    }
    return 0;
}

fn delInsertBefore(ctx: *JSContext, parent: JSValue, child: JSValue, ref_node: JSValue) {
    if (!jsIsObj(parent) || !jsIsObj(child)) return;
    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    defer JS_FreeValue(ctx, ins_fn);
    if (JS_IsFunction(ctx, ins_fn)) {
        let ia: [2]JSValue = [child, ref_node];
        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
    }
}

fn delIsVoidLeafTag(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return std.mem.eql(u8, tag, "br") || std.mem.eql(u8, tag, "img") ||
        std.mem.eql(u8, tag, "hr") || std.mem.eql(u8, tag, "wbr");
}

fn delIsBrNode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return std.mem.eql(u8, tag, "br");
}

fn delIsTableBoundaryElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "caption") || std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "tbody") || std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") || std.mem.eql(u8, tag, "table");
}

fn delIsTableCellElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th");
}

fn delEnsureTableCellPlaceholderBr(ctx: *JSContext, doc: JSValue, range: JSValue, container: JSValue, alloc: std.mem.Allocator) {
    if (!delIsTableCellElem(ctx, container, alloc)) return;
    if (delGetChildCount(ctx, container) != 0) return;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return;
    const bj = jsNewString(ctx, "br");
    let bca: [1]JSValue = [bj];
    const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bca[0])) };
    JS_FreeValue(ctx, bj);
    if (jsIsException(br_el)) {
        * = JS_GetException(ctx);
        return;
    }
    delAppendChild(ctx, container, br_el);
    JS_FreeValue(ctx, br_el);
    setRangeEndpoints(ctx, range, container, 0, container, 0);
}

fn delEnsureEditingHostPlaceholderBr(ctx: *JSContext, doc: JSValue, range: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(host) || getPropInt(ctx, host, "nodeType", 0) != 1) return;
    if (delGetChildCount(ctx, host) != 0) return;
    if (delIsTableCellElem(ctx, host, alloc)) return;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return;
    const bj = jsNewString(ctx, "br");
    let bca: [1]JSValue = [bj];
    const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bca[0])) };
    JS_FreeValue(ctx, bj);
    if (jsIsException(br_el)) {
        * = JS_GetException(ctx);
        return;
    }
    delAppendChild(ctx, host, br_el);
    JS_FreeValue(ctx, br_el);
    setRangeEndpoints(ctx, range, host, 0, host, 0);
}

fn delIsInlinePlaceholderBrDepth(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator, depth: usize): bool {
    if (!jsIsObj(node) || depth >= 12) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (delIsBrNode(ctx, node, alloc)) return true;
    if (isBlockNodeForEditing(ctx, node)) return false;
    const cnt = delGetChildCount(ctx, node);
    if (cnt == 0) return false;
    let found_br = false;
    let i: i32 = 0;
    const limit: i32 = if (cnt > 256) @as(i32, 256) else cnt;
    while (i < limit) : (i += 1) {
        const ch = delGetChildAt(ctx, node, i);
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            const tlen = getNodeTextLen(ctx, ch);
            JS_FreeValue(ctx, ch);
            if (tlen > 0) return false;
            continue;
        }
        if (nt == 1) {
            if (delIsInvisibleElem(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            if (!found_br && delIsInlinePlaceholderBrDepth(ctx, ch, alloc, depth + 1)) {
                found_br = true;
                JS_FreeValue(ctx, ch);
                continue;
            }
            JS_FreeValue(ctx, ch);
            return false;
        }
        JS_FreeValue(ctx, ch);
    }
    return found_br;
}

fn delIsInlinePlaceholderBr(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    return delIsInlinePlaceholderBrDepth(ctx, node, alloc, 0);
}

fn delBlockHasOnlyPlaceholderBr(ctx: *JSContext, block: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(block) || getPropInt(ctx, block, "nodeType", 0) != 1) return false;
    const cnt = delGetChildCount(ctx, block);
    if (cnt == 0) return false;
    let found_br = false;
    let i: i32 = 0;
    const limit: i32 = if (cnt > 256) @as(i32, 256) else cnt;
    while (i < limit) : (i += 1) {
        const ch = delGetChildAt(ctx, block, i);
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            const tlen = getNodeTextLen(ctx, ch);
            JS_FreeValue(ctx, ch);
            if (tlen > 0) return false;
            continue;
        }
        if (nt == 1) {
            if (delIsInvisibleElem(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            if (!found_br && delIsInlinePlaceholderBr(ctx, ch, alloc)) {
                found_br = true;
                JS_FreeValue(ctx, ch);
                continue;
            }
            JS_FreeValue(ctx, ch);
            return false;
        }
        JS_FreeValue(ctx, ch);
    }
    return found_br;
}

fn delDeepestFirstBlock(ctx: *JSContext, block: JSValue, alloc: std.mem.Allocator): JSValue {
    let cur = unsafe { JS_DupValue(ctx, block) };
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (delIsTableBoundaryElem(ctx, cur, alloc)) break;
        const cnt = delGetChildCount(ctx, cur);
        let first_vis = jsNull();
        let i: i32 = 0;
        const limit: i32 = if (cnt > 256) @as(i32, 256) else cnt;
        while (i < limit) : (i += 1) {
            const ch = delGetChildAt(ctx, cur, i);
            if (!jsIsObj(ch)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            const nt = getPropInt(ctx, ch, "nodeType", 0);
            if (nt == 3 && getNodeTextLen(ctx, ch) == 0) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            if (nt == 1 && delIsInvisibleElem(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            first_vis = ch;
            break;
        }
        if (jsIsObj(first_vis) && getPropInt(ctx, first_vis, "nodeType", 0) == 1 &&
            isBlockNodeForEditing(ctx, first_vis) && isNodeEditable(ctx, first_vis) &&
            !delIsTableBoundaryElem(ctx, first_vis, alloc)) {
            JS_FreeValue(ctx, cur);
            cur = first_vis;
            continue;
        }
        JS_FreeValue(ctx, first_vis);
        break;
    }
    return cur;
}

fn delDeepestLastBlock(ctx: *JSContext, block: JSValue, alloc: std.mem.Allocator): JSValue {
    let cur = unsafe { JS_DupValue(ctx, block) };
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (delIsTableBoundaryElem(ctx, cur, alloc)) break;
        const cnt = delGetChildCount(ctx, cur);
        let last_vis = jsNull();
        let i: i32 = cnt - 1;
        let guard: usize = 0;
        while (i >= 0 && guard < 256) : (guard += 1) {
            const ch = delGetChildAt(ctx, cur, i);
            i -= 1;
            if (!jsIsObj(ch)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            const nt = getPropInt(ctx, ch, "nodeType", 0);
            if (nt == 3 && getNodeTextLen(ctx, ch) == 0) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            if (nt == 1 && delIsInvisibleElem(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            last_vis = ch;
            break;
        }
        if (jsIsObj(last_vis) && getPropInt(ctx, last_vis, "nodeType", 0) == 1 &&
            isBlockNodeForEditing(ctx, last_vis) && isNodeEditable(ctx, last_vis) &&
            !delIsTableBoundaryElem(ctx, last_vis, alloc)) {
            JS_FreeValue(ctx, cur);
            cur = last_vis;
            continue;
        }
        JS_FreeValue(ctx, last_vis);
        break;
    }
    return cur;
}

fn delIsAncestorOrSelf(ctx: *JSContext, anc: JSValue, node: JSValue): bool {
    if (!jsIsObj(anc) || !jsIsObj(node)) return false;
    let cur = unsafe { JS_DupValue(ctx, node) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 64) : (guard += 1) {
        if (jsStrictEq(cur, anc)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn delPruneEmptyBlocksUpTo(ctx: *JSContext, start_node: JSValue, keep_node: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    let cur = unsafe { JS_DupValue(ctx, start_node) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (jsIsObj(keep_node) && delIsAncestorOrSelf(ctx, cur, keep_node)) break;
        if (delIsTableBoundaryElem(ctx, cur, alloc)) break;
        if (delGetChildCount(ctx, cur) > 0) break;
        if (!isNodeEditable(ctx, cur)) break;
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        delRemoveChild(ctx, p, cur);
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
}

fn delStripTrailingPlaceholderBr(ctx: *JSContext, block: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(block)) return;
    const last_ch = getPropCStr(ctx, block, "lastChild");
    if (delIsInlinePlaceholderBr(ctx, last_ch, alloc)) {
        delRemoveChild(ctx, block, last_ch);
    }
    JS_FreeValue(ctx, last_ch);
}

fn delDecodeUtf8Codepoint(s: []const u8, byte_pos: usize): u32 {
    if (byte_pos >= s.len) return 0;
    const b0 = s[byte_pos];
    if (b0 < 0x80) return @as(u32, b0);
    if ((b0 & 0xE0) == 0xC0 && byte_pos + 1 < s.len) {
        return (@as(u32, b0 & 0x1F) << 6) | @as(u32, s[byte_pos + 1] & 0x3F);
    }
    if ((b0 & 0xF0) == 0xE0 && byte_pos + 2 < s.len) {
        return (@as(u32, b0 & 0x0F) << 12) | (@as(u32, s[byte_pos + 1] & 0x3F) << 6) | @as(u32, s[byte_pos + 2] & 0x3F);
    }
    if ((b0 & 0xF8) == 0xF0 && byte_pos + 3 < s.len) {
        return (@as(u32, b0 & 0x07) << 18) | (@as(u32, s[byte_pos + 1] & 0x3F) << 12) | (@as(u32, s[byte_pos + 2] & 0x3F) << 6) | @as(u32, s[byte_pos + 3] & 0x3F);
    }
    return @as(u32, b0);
}

fn delIsCombiningMark(cp: u32): bool {
    if (cp >= 0x0300 && cp <= 0x036F) return true;
    if ((cp >= 0x0591 && cp <= 0x05BD) || cp == 0x05BF || cp == 0x05C1 || cp == 0x05C2 || cp == 0x05C4 || cp == 0x05C5 || cp == 0x05C7) return true;
    if ((cp >= 0x0610 && cp <= 0x061A) || (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670 || (cp >= 0x06D6 && cp <= 0x06DC) || (cp >= 0x06DF && cp <= 0x06E4) || cp == 0x06E7 || cp == 0x06E8 || (cp >= 0x06EA && cp <= 0x06ED)) return true;
    if ((cp >= 0x1AB0 && cp <= 0x1AFF) || (cp >= 0x1DC0 && cp <= 0x1DFF) || (cp >= 0x20D0 && cp <= 0x20FF) || (cp >= 0xFE00 && cp <= 0xFE0F) || (cp >= 0xFE20 && cp <= 0xFE2F)) return true;
    return false;
}

fn delIsSpaceOrNbspSlice(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == ' ') {
            i += 1;
        } else if (i + 1 < s.len && s[i] == 0xC2 && s[i + 1] == 0xA0) {
            i += 2;
        } else {
            return false;
        }
    }
    return true;
}

fn delCanonicalizeSpacesAfterDelete(
    ctx: *JSContext,
    tn: JSValue,
    host: JSValue,
    buf_s: []const u8,
    del_byte_pos: usize,
    alloc: std.mem.Allocator,
): i32 {
    let run_start = del_byte_pos;
    while (run_start > 0) {
        if (buf_s[run_start - 1] == ' ') {
            run_start -= 1;
        } else if (run_start >= 2 && buf_s[run_start - 2] == 0xC2 && buf_s[run_start - 1] == 0xA0) {
            run_start -= 2;
        } else {
            break;
        }
    }
    let run_end = del_byte_pos;
    while (run_end < buf_s.len) {
        if (buf_s[run_end] == ' ') {
            run_end += 1;
        } else if (run_end + 1 < buf_s.len && buf_s[run_end] == 0xC2 && buf_s[run_end + 1] == 0xA0) {
            run_end += 2;
        } else {
            break;
        }
    }
    if (run_start == run_end) {
        unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, buf_s)); }
        return utf16LenOfUtf8(buf_s[0..del_byte_pos]);
    }

    const nb_start = (run_start == 0) && !itHasVisibleBeforeInBlock(ctx, tn, host, alloc);
    const nb_end = (run_end == buf_s.len) && !itHasVisibleAfterInBlock(ctx, tn, host, alloc);

    let left_has_nbsp = false;
    let right_has_nbsp = false;
    const left_n = itCountCollapsedSpaces(buf_s[run_start..del_byte_pos], &left_has_nbsp);
    const right_n = itCountCollapsedSpaces(buf_s[del_byte_pos..run_end], &right_has_nbsp);
    const total_n = left_n + right_n;

    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, buf_s[0..run_start]) catch {
        unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, buf_s)); }
        return utf16LenOfUtf8(buf_s[0..del_byte_pos]);
    };

    if (total_n == 1) {
        if (nb_start || nb_end) {
            out.appendSlice(alloc, "\xC2\xA0") catch {};
        } else {
            out.append(alloc, ' ') catch {};
        }
    } else if (total_n >= 2) {
        let rem = total_n;
        if (nb_start) {
            out.appendSlice(alloc, "\xC2\xA0") catch {};
            rem -= 1;
        }
        const body_n = if (nb_end && rem > 0) rem - 1 else rem;
        let k: usize = 0;
        while (k < body_n) : (k += 1) {
            if ((k & 1) == 0) {
                out.append(alloc, ' ') catch {};
            } else {
                out.appendSlice(alloc, "\xC2\xA0") catch {};
            }
        }
        if (nb_end) {
            out.appendSlice(alloc, "\xC2\xA0") catch {};
        }
    }

    out.appendSlice(alloc, buf_s[run_end..buf_s.len]) catch {};
    unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, out.items)); }
    return utf16LenOfUtf8(buf_s[0..run_start]) + @as(i32, @intCast(left_n));
}

fn delIsHiddenInput(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    if (!std.mem.eql(u8, tag, "input")) return false;
    if (tv := callGetAttributeLower(ctx, node, "type", alloc)) {
        defer alloc.free(tv);
        return std.mem.eql(u8, tv, "hidden");
    }
    return false;
}

fn delPruneEmptyInlineAncestors(ctx: *JSContext, range: JSValue, start_node: JSValue, host: JSValue) {
    let cur = unsafe { JS_DupValue(ctx, start_node) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 64) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
            JS_FreeValue(ctx, cur);
            break;
        }
        if (getPropInt(ctx, cur, "nodeType", 0) != 1 || isBlockNodeForEditing(ctx, cur)) {
            JS_FreeValue(ctx, cur);
            break;
        }
        if (delGetChildCount(ctx, cur) > 0) {
            JS_FreeValue(ctx, cur);
            break;
        }
        const parent = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(parent)) {
            JS_FreeValue(ctx, parent);
            JS_FreeValue(ctx, cur);
            break;
        }
        const idx = delGetIndexInParent(ctx, cur, parent);
        delRemoveChild(ctx, parent, cur);
        setRangeEndpoints(ctx, range, parent, idx, parent, idx);
        JS_FreeValue(ctx, cur);
        cur = parent;
    }
}

fn delIsAnchorTag(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return std.mem.eql(u8, tag, "a");
}

fn delFindEdgeTextInBlock(ctx: *JSContext, block: JSValue, from_end: bool, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(block)) return jsNull();
    let cur = getPropCStr(ctx, block, if (from_end) "lastChild" else "firstChild");
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        const nt = getPropInt(ctx, cur, "nodeType", 0);
        if (nt == 3) {
            if (getNodeTextLen(ctx, cur) > 0) return cur;
            const sib = getPropCStr(ctx, cur, if (from_end) "previousSibling" else "nextSibling");
            JS_FreeValue(ctx, cur);
            cur = sib;
            continue;
        }
        if (nt == 1) {
            if (delIsInvisibleElem(ctx, cur, alloc)) {
                const sib = getPropCStr(ctx, cur, if (from_end) "previousSibling" else "nextSibling");
                JS_FreeValue(ctx, cur);
                cur = sib;
                continue;
            }
            if (isBlockNodeForEditing(ctx, cur) || delIsVoidLeafTag(ctx, cur, alloc) || delIsTableBoundaryElem(ctx, cur, alloc)) {
                JS_FreeValue(ctx, cur);
                return jsNull();
            }
            const child = getPropCStr(ctx, cur, if (from_end) "lastChild" else "firstChild");
            if (jsIsObj(child)) {
                JS_FreeValue(ctx, cur);
                cur = child;
                continue;
            }
            JS_FreeValue(ctx, child);
            const sib = getPropCStr(ctx, cur, if (from_end) "previousSibling" else "nextSibling");
            JS_FreeValue(ctx, cur);
            cur = sib;
            continue;
        }
        const sib = getPropCStr(ctx, cur, if (from_end) "previousSibling" else "nextSibling");
        JS_FreeValue(ctx, cur);
        cur = sib;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn delStripBoundarySpacesBeforeMerge(ctx: *JSContext, dst_block: JSValue, src_block: JSValue, alloc: std.mem.Allocator) {
    const dst_tn = delFindEdgeTextInBlock(ctx, dst_block, true, alloc);
    if (jsIsObj(dst_tn)) {
        defer JS_FreeValue(ctx, dst_tn);
        if (lbGetWhiteSpaceMode(ctx, dst_tn, alloc) != 1) {
            const dv = getPropCStr(ctx, dst_tn, "data");
            let ds: []u8 = [];
            if (!jsIsUndefined(dv)) {
                if (s := valueToSlice(ctx, dv, alloc)) ds = s;
            }
            JS_FreeValue(ctx, dv);
            defer if (ds.len > 0) alloc.free(ds);
            let end_i = ds.len;
            while (end_i > 0 && (ds[end_i - 1] == ' ' || ds[end_i - 1] == '\t' || ds[end_i - 1] == '\n' || ds[end_i - 1] == '\r')) {
                end_i -= 1;
            }
            if (end_i < ds.len) {
                unsafe { * = JS_SetPropertyStr(ctx, dst_tn, "data", jsNewString(ctx, ds[0..end_i])); }
            }
        }
    }
    const src_tn = delFindEdgeTextInBlock(ctx, src_block, false, alloc);
    if (jsIsObj(src_tn)) {
        defer JS_FreeValue(ctx, src_tn);
        if (lbGetWhiteSpaceMode(ctx, src_tn, alloc) != 1) {
            const sv = getPropCStr(ctx, src_tn, "data");
            let ss: []u8 = [];
            if (!jsIsUndefined(sv)) {
                if (s := valueToSlice(ctx, sv, alloc)) ss = s;
            }
            JS_FreeValue(ctx, sv);
            defer if (ss.len > 0) alloc.free(ss);
            let start_i: usize = 0;
            while (start_i < ss.len && (ss[start_i] == ' ' || ss[start_i] == '\t' || ss[start_i] == '\n' || ss[start_i] == '\r')) {
                start_i += 1;
            }
            if (start_i > 0) {
                unsafe { * = JS_SetPropertyStr(ctx, src_tn, "data", jsNewString(ctx, ss[start_i..ss.len])); }
            }
        }
    }
}

fn delFindAdjacentTextInBlock(ctx: *JSContext, container: JSValue, idx: i32, host: JSValue, go_left: bool, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(container)) return jsNull();
    let cur_p = unsafe { JS_DupValue(ctx, container) };
    let cur_i = idx;
    let steps: usize = 0;
    while (jsIsObj(cur_p) && steps < 64) : (steps += 1) {
        const cnt = delGetChildCount(ctx, cur_p);
        const has_sib = if (go_left) (cur_i > 0) else (cur_i < cnt);
        if (has_sib) {
            const sib_idx = if (go_left) cur_i - 1 else cur_i;
            const sib = delGetChildAt(ctx, cur_p, sib_idx);
            if (!jsIsObj(sib)) {
                JS_FreeValue(ctx, sib);
                break;
            }
            const nt = getPropInt(ctx, sib, "nodeType", 0);
            if (nt == 3) {
                if (getNodeTextLen(ctx, sib) > 0) {
                    JS_FreeValue(ctx, cur_p);
                    return sib;
                }
                JS_FreeValue(ctx, sib);
                if (go_left) { cur_i -= 1; } else { cur_i += 1; }
                continue;
            }
            if (nt == 1) {
                if (delIsInvisibleElem(ctx, sib, alloc)) {
                    JS_FreeValue(ctx, sib);
                    if (go_left) { cur_i -= 1; } else { cur_i += 1; }
                    continue;
                }
                if (isBlockNodeForEditing(ctx, sib) || delIsVoidLeafTag(ctx, sib, alloc) || delIsTableBoundaryElem(ctx, sib, alloc)) {
                    JS_FreeValue(ctx, sib);
                    break;
                }
                const scnt = delGetChildCount(ctx, sib);
                if (scnt == 0) {
                    JS_FreeValue(ctx, sib);
                    if (go_left) { cur_i -= 1; } else { cur_i += 1; }
                    continue;
                }
                JS_FreeValue(ctx, cur_p);
                cur_p = sib;
                cur_i = if (go_left) scnt else 0;
                continue;
            }
            JS_FreeValue(ctx, sib);
            if (go_left) { cur_i -= 1; } else { cur_i += 1; }
            continue;
        }
        if ((jsIsObj(host) && jsStrictEq(cur_p, host)) || isBlockNodeForEditing(ctx, cur_p) || delIsTableBoundaryElem(ctx, cur_p, alloc)) {
            break;
        }
        const up = getPropCStr(ctx, cur_p, "parentNode");
        if (!jsIsObj(up)) {
            JS_FreeValue(ctx, up);
            break;
        }
        const pidx = delGetIndexInParent(ctx, cur_p, up);
        JS_FreeValue(ctx, cur_p);
        cur_p = up;
        cur_i = if (go_left) pidx else pidx + 1;
    }
    JS_FreeValue(ctx, cur_p);
    return jsNull();
}

fn delExecCommandOnTextControl(ctx: *JSContext, doc: JSValue, is_forward: bool, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(doc)) return false;
    let ae = getPropCStr(ctx, doc, "activeElement");
    let depth: usize = 0;
    while (jsIsObj(ae) && depth < 16) : (depth += 1) {
        const sr = getPropCStr(ctx, ae, "shadowRoot");
        if (!jsIsObj(sr)) {
            JS_FreeValue(ctx, sr);
            break;
        }
        const inner = getPropCStr(ctx, sr, "activeElement");
        JS_FreeValue(ctx, sr);
        if (!jsIsObj(inner) || jsStrictEq(inner, ae)) {
            JS_FreeValue(ctx, inner);
            break;
        }
        JS_FreeValue(ctx, ae);
        ae = inner;
    }
    if (!jsIsObj(ae)) {
        JS_FreeValue(ctx, ae);
        return false;
    }
    defer JS_FreeValue(ctx, ae);

    if (getPropInt(ctx, ae, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, ae, alloc);
    const is_tc = std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "textarea");
    if (tag.len > 0) alloc.free(tag);
    if (!is_tc) return false;

    const ro_v = getPropCStr(ctx, ae, "readOnly");
    const is_ro = jsToBool(ctx, ro_v);
    JS_FreeValue(ctx, ro_v);
    const dis_v = getPropCStr(ctx, ae, "disabled");
    const is_dis = jsToBool(ctx, dis_v);
    JS_FreeValue(ctx, dis_v);
    if (is_ro || is_dis) return false;

    const ss_v = getPropCStr(ctx, ae, "selectionStart");
    const se_v = getPropCStr(ctx, ae, "selectionEnd");
    if (jsIsNull(ss_v) || jsIsUndefined(ss_v) || jsIsNull(se_v) || jsIsUndefined(se_v)) {
        JS_FreeValue(ctx, ss_v);
        JS_FreeValue(ctx, se_v);
        return false;
    }
    let ss_raw: i32 = 0;
    let se_raw: i32 = 0;
    unsafe {
        * = JS_ToInt32(ctx, &ss_raw, ss_v);
        * = JS_ToInt32(ctx, &se_raw, se_v);
    }
    JS_FreeValue(ctx, ss_v);
    JS_FreeValue(ctx, se_v);

    const val_v = getPropCStr(ctx, ae, "value");
    let full_s: []u8 = [];
    if (!jsIsUndefined(val_v) && !jsIsNull(val_v)) {
        if (s := valueToSlice(ctx, val_v, alloc)) full_s = s;
    }
    JS_FreeValue(ctx, val_v);
    defer if (full_s.len > 0) alloc.free(full_s);

    const u16_len = utf16LenOfUtf8(full_s);
    let ss: i32 = if (ss_raw < 0) 0 else if (ss_raw > u16_len) u16_len else ss_raw;
    let se: i32 = if (se_raw < 0) 0 else if (se_raw > u16_len) u16_len else se_raw;
    let del_s: i32 = if (ss < se) ss else se;
    let del_e: i32 = if (ss < se) se else ss;
    if (del_s == del_e) {
        if (!is_forward) {
            if (del_s > 0) {
                const cb = utf16OffsetToUtf8Byte(full_s, del_s);
                const pb = utf8PrevCodepointStart(full_s, cb);
                del_s = utf16LenOfUtf8(full_s[0..pb]);
            }
        } else {
            if (del_e < u16_len) {
                const cb = utf16OffsetToUtf8Byte(full_s, del_e);
                const nb = utf8NextCodepointEnd(full_s, cb);
                del_e = utf16LenOfUtf8(full_s[0..nb]);
            }
        }
    }
    if (del_e <= del_s) return true;

    const b_s = utf16OffsetToUtf8Byte(full_s, del_s);
    const b_e = utf16OffsetToUtf8Byte(full_s, del_e);
    let next_buf = std.ArrayListUnmanaged(u8).empty;
    defer next_buf.deinit(alloc);
    next_buf.appendSlice(alloc, full_s[0..b_s]) catch return true;
    next_buf.appendSlice(alloc, full_s[b_e..full_s.len]) catch return true;

    const ssr_fn = getPropCStr(ctx, ae, "setSelectionRange");
    defer JS_FreeValue(ctx, ssr_fn);
    if (JS_IsFunction(ctx, ssr_fn) && (del_s != ss || del_s != se)) {
        const none_js = jsNewString(ctx, "none");
        let a3: [3]JSValue = [jsInt(del_s), jsInt(del_s), none_js];
        const r1 = unsafe { JS_Call(ctx, ssr_fn, ae, 3, @ptrCast(&a3[0])) };
        JS_FreeValue(ctx, none_js);
        if (jsIsException(r1)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r1);
    }

    unsafe { * = JS_SetPropertyStr(ctx, ae, "value", jsNewString(ctx, next_buf.items)); }

    if (JS_IsFunction(ctx, ssr_fn)) {
        const none_js2 = jsNewString(ctx, "none");
        let a3b: [3]JSValue = [jsInt(del_s), jsInt(del_s), none_js2];
        const r2 = unsafe { JS_Call(ctx, ssr_fn, ae, 3, @ptrCast(&a3b[0])) };
        JS_FreeValue(ctx, none_js2);
        if (jsIsException(r2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r2);
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = getPropCStr(ctx, g, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    const disp_fn = getPropCStr(ctx, ae, "dispatchEvent");
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, ev_ctor) && JS_IsFunction(ctx, disp_fn)) {
        const init_obj = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
            * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
            * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
        }
        const in_t = jsNewString(ctx, "input");
        let ea: [2]JSValue = [in_t, init_obj];
        const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&ea[0])) };
        JS_FreeValue(ctx, in_t);
        JS_FreeValue(ctx, init_obj);
        if (jsIsException(ev)) {
            * = JS_GetException(ctx);
        } else {
            let da: [1]JSValue = [ev];
            const dr = unsafe { JS_Call(ctx, disp_fn, ae, 1, @ptrCast(&da[0])) };
            if (jsIsException(dr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, dr);
            JS_FreeValue(ctx, ev);
        }
    }
    return true;
}

fn delDeleteTextCodepoint(ctx: *JSContext, doc: JSValue, range: JSValue, text_node: JSValue, so: i32, is_forward: bool, host: JSValue, alloc: std.mem.Allocator): bool {
    const data_v = getPropCStr(ctx, text_node, "data");
    let full_s: []u8 = [];
    if (!jsIsUndefined(data_v)) {
        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
    }
    JS_FreeValue(ctx, data_v);
    defer if (full_s.len > 0) alloc.free(full_s);
    const flen = utf16LenOfUtf8(full_s);
    const ws_mode = lbGetWhiteSpaceMode(ctx, text_node, alloc);
    if (!is_forward && so > 0 && so <= flen) {
        const cur_b = utf16OffsetToUtf8Byte(full_s, so);
        let prev_b = utf8PrevCodepointStart(full_s, cur_b);
        if (ws_mode != 1 && prev_b < cur_b && full_s[prev_b] == ' ') {
            while (prev_b > 0 && full_s[prev_b - 1] == ' ') {
                prev_b -= 1;
            }
        }
        const deleted_was_space = delIsSpaceOrNbspSlice(full_s[prev_b..cur_b]);
        const deleted_was_ascii_space = (prev_b < cur_b && full_s[prev_b] == ' ');
        const deleted_was_nbsp = (cur_b >= prev_b + 2 && full_s[prev_b] == 0xC2 && full_s[prev_b + 1] == 0xA0);
        let buf = std.ArrayListUnmanaged(u8).empty;
        defer buf.deinit(alloc);
        buf.appendSlice(alloc, full_s[0..prev_b]) catch return true;
        buf.appendSlice(alloc, full_s[cur_b..full_s.len]) catch return true;
        if (buf.items.len == 0) {
            const parent = getPropCStr(ctx, text_node, "parentNode");
            defer JS_FreeValue(ctx, parent);
            if (jsIsObj(parent)) {
                const idx = delGetIndexInParent(ctx, text_node, parent);
                delRemoveChild(ctx, parent, text_node);
                setRangeEndpoints(ctx, range, parent, idx, parent, idx);
                delPruneEmptyInlineAncestors(ctx, range, parent, host);
                const final_sc = getPropCStr(ctx, range, "startContainer");
                const final_so = getPropInt(ctx, range, "startOffset", 0);
                delEnsureTableCellPlaceholderBr(ctx, doc, range, final_sc, alloc);
                if (ws_mode != 1 && deleted_was_space && jsIsObj(final_sc) && getPropInt(ctx, final_sc, "nodeType", 0) == 1) {
                    const left_tn = delFindAdjacentTextInBlock(ctx, final_sc, final_so, host, true, alloc);
                    const right_tn = delFindAdjacentTextInBlock(ctx, final_sc, final_so, host, false, alloc);
                    if (jsIsObj(left_tn) && jsIsObj(right_tn) &&
                        lbGetWhiteSpaceMode(ctx, left_tn, alloc) != 1 &&
                        lbGetWhiteSpaceMode(ctx, right_tn, alloc) != 1)
                    {
                        const lv = getPropCStr(ctx, left_tn, "data");
                        const rv = getPropCStr(ctx, right_tn, "data");
                        let ls: []u8 = [];
                        let rs: []u8 = [];
                        if (!jsIsUndefined(lv)) {
                            if (s := valueToSlice(ctx, lv, alloc)) ls = s;
                        }
                        if (!jsIsUndefined(rv)) {
                            if (s := valueToSlice(ctx, rv, alloc)) rs = s;
                        }
                        JS_FreeValue(ctx, lv);
                        JS_FreeValue(ctx, rv);
                        if (ls.len > 0 && ls[ls.len - 1] == ' ' && rs.len > 0 && rs[0] == ' ') {
                            let rbuf = std.ArrayListUnmanaged(u8).empty;
                            defer rbuf.deinit(alloc);
                            rbuf.appendSlice(alloc, "\xC2\xA0") catch {};
                            rbuf.appendSlice(alloc, rs[1..rs.len]) catch {};
                            unsafe { * = JS_SetPropertyStr(ctx, right_tn, "data", jsNewString(ctx, rbuf.items)); }
                        }
                        if (ls.len > 0) alloc.free(ls);
                        if (rs.len > 0) alloc.free(rs);
                    }
                    JS_FreeValue(ctx, left_tn);
                    JS_FreeValue(ctx, right_tn);
                }
                JS_FreeValue(ctx, final_sc);
                return true;
            }
        }
        if (ws_mode != 1 && deleted_was_space) {
            if (prev_b == 0) {
                const parent_b = getPropCStr(ctx, text_node, "parentNode");
                if (jsIsObj(parent_b)) {
                    const tidx_b = delGetIndexInParent(ctx, text_node, parent_b);
                    const left_tn = delFindAdjacentTextInBlock(ctx, parent_b, tidx_b, host, true, alloc);
                    if (jsIsObj(left_tn) && lbGetWhiteSpaceMode(ctx, left_tn, alloc) != 1) {
                        const lv = getPropCStr(ctx, left_tn, "data");
                        let ls: []u8 = [];
                        if (!jsIsUndefined(lv)) {
                            if (s := valueToSlice(ctx, lv, alloc)) ls = s;
                        }
                        JS_FreeValue(ctx, lv);
                        if (ls.len > 0 && ls[ls.len - 1] == ' ') {
                            if (deleted_was_ascii_space) {
                                let trim_e = ls.len;
                                while (trim_e > 0 && ls[trim_e - 1] == ' ') {
                                    trim_e -= 1;
                                }
                                unsafe { * = JS_SetPropertyStr(ctx, left_tn, "data", jsNewString(ctx, ls[0..trim_e])); }
                            } else if (deleted_was_nbsp) {
                                let lbuf = std.ArrayListUnmanaged(u8).empty;
                                defer lbuf.deinit(alloc);
                                lbuf.appendSlice(alloc, ls[0..ls.len - 1]) catch {};
                                lbuf.appendSlice(alloc, "\xC2\xA0") catch {};
                                unsafe { * = JS_SetPropertyStr(ctx, left_tn, "data", jsNewString(ctx, lbuf.items)); }
                            }
                        }
                        if (ls.len > 0) alloc.free(ls);
                    }
                    JS_FreeValue(ctx, left_tn);
                }
                JS_FreeValue(ctx, parent_b);
            }
            const new_so = delCanonicalizeSpacesAfterDelete(ctx, text_node, host, buf.items, prev_b, alloc);
            setRangeEndpoints(ctx, range, text_node, new_so, text_node, new_so);
            return true;
        }
        const new_so = utf16LenOfUtf8(full_s[0..prev_b]);
        unsafe { * = JS_SetPropertyStr(ctx, text_node, "data", jsNewString(ctx, buf.items)); }
        setRangeEndpoints(ctx, range, text_node, new_so, text_node, new_so);
        return true;
    } else if (is_forward && so >= 0 && so < flen) {
        const cur_b = utf16OffsetToUtf8Byte(full_s, so);
        let next_b = utf8NextCodepointEnd(full_s, cur_b);
        if (ws_mode != 1 && cur_b < next_b && full_s[cur_b] == ' ') {
            while (next_b < full_s.len && full_s[next_b] == ' ') {
                next_b += 1;
            }
        } else {
            let cm_guard: usize = 0;
            while (next_b < full_s.len && cm_guard < 32) : (cm_guard += 1) {
                const cp = delDecodeUtf8Codepoint(full_s, next_b);
                if (!delIsCombiningMark(cp)) break;
                next_b = utf8NextCodepointEnd(full_s, next_b);
            }
        }
        const deleted_was_space = delIsSpaceOrNbspSlice(full_s[cur_b..next_b]);
        let buf = std.ArrayListUnmanaged(u8).empty;
        defer buf.deinit(alloc);
        buf.appendSlice(alloc, full_s[0..cur_b]) catch return true;
        buf.appendSlice(alloc, full_s[next_b..full_s.len]) catch return true;
        if (buf.items.len == 0) {
            const parent = getPropCStr(ctx, text_node, "parentNode");
            defer JS_FreeValue(ctx, parent);
            if (jsIsObj(parent)) {
                const idx = delGetIndexInParent(ctx, text_node, parent);
                delRemoveChild(ctx, parent, text_node);
                setRangeEndpoints(ctx, range, parent, idx, parent, idx);
                delPruneEmptyInlineAncestors(ctx, range, parent, host);
                const final_sc = getPropCStr(ctx, range, "startContainer");
                delEnsureTableCellPlaceholderBr(ctx, doc, range, final_sc, alloc);
                JS_FreeValue(ctx, final_sc);
                return true;
            }
        }
        if (ws_mode != 1 && deleted_was_space) {
            const new_so = delCanonicalizeSpacesAfterDelete(ctx, text_node, host, buf.items, cur_b, alloc);
            setRangeEndpoints(ctx, range, text_node, new_so, text_node, new_so);
            return true;
        }
        unsafe { * = JS_SetPropertyStr(ctx, text_node, "data", jsNewString(ctx, buf.items)); }
        setRangeEndpoints(ctx, range, text_node, so, text_node, so);
        return true;
    }
    return false;
}

fn delIsInvisibleElem(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (disp := getComputedStyleProp(ctx, node, "display", alloc)) {
        const is_none = std.ascii.eqlIgnoreCase(disp, "none");
        alloc.free(disp);
        if (is_none) return true;
    }
    const tag = getNodeTagLower(ctx, node, alloc);
    const is_inv_tag = std.mem.eql(u8, tag, "script") || std.mem.eql(u8, tag, "style");
    if (tag.len > 0) alloc.free(tag);
    return is_inv_tag;
}

fn delMergeBlocks(ctx: *JSContext, range: JSValue, dst_block: JSValue, src_block: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(dst_block) || !jsIsObj(src_block)) return;
    if (jsStrictEq(dst_block, src_block)) return;
    delStripTrailingPlaceholderBr(ctx, dst_block, alloc);

    const merge_idx = delGetChildCount(ctx, dst_block);
    const dst_last_before = getPropCStr(ctx, dst_block, "lastChild");
    let caret_in_text = false;
    let caret_text_off: i32 = 0;
    if (jsIsObj(dst_last_before) && getPropInt(ctx, dst_last_before, "nodeType", 0) == 3) {
        caret_in_text = true;
        caret_text_off = getNodeTextLen(ctx, dst_last_before);
    }

    const skip_src_br = delBlockHasOnlyPlaceholderBr(ctx, src_block, alloc);
    if (!skip_src_br) {
        let mguard: usize = 0;
        while (delGetChildCount(ctx, src_block) > 0 && mguard < 4096) : (mguard += 1) {
            const ch = delGetChildAt(ctx, src_block, 0);
            if (!jsIsObj(ch)) {
                JS_FreeValue(ctx, ch);
                break;
            }
            delAppendChild(ctx, dst_block, ch);
            JS_FreeValue(ctx, ch);
        }
    }

    const src_parent = getPropCStr(ctx, src_block, "parentNode");
    if (jsIsObj(src_parent)) {
        delRemoveChild(ctx, src_parent, src_block);
        delPruneEmptyBlocksUpTo(ctx, src_parent, dst_block, host, alloc);
    }
    JS_FreeValue(ctx, src_parent);

    if (caret_in_text) {
        setRangeEndpoints(ctx, range, dst_last_before, caret_text_off, dst_last_before, caret_text_off);
    } else {
        setRangeEndpoints(ctx, range, dst_block, merge_idx, dst_block, merge_idx);
    }
    JS_FreeValue(ctx, dst_last_before);
}

fn delMergeInlineRunIntoBlock(ctx: *JSContext, range: JSValue, dst_block: JSValue, start_inline: JSValue, parent_of_inline: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(dst_block) || !jsIsObj(start_inline) || !jsIsObj(parent_of_inline)) return;
    delStripTrailingPlaceholderBr(ctx, dst_block, alloc);

    const merge_idx = delGetChildCount(ctx, dst_block);
    const dst_last_before = getPropCStr(ctx, dst_block, "lastChild");
    let caret_in_text = false;
    let caret_text_off: i32 = 0;
    if (jsIsObj(dst_last_before) && getPropInt(ctx, dst_last_before, "nodeType", 0) == 3) {
        caret_in_text = true;
        caret_text_off = getNodeTextLen(ctx, dst_last_before);
    }

    let to_move = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &to_move);
    let cur = unsafe { JS_DupValue(ctx, start_inline) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 1024) : (guard += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            if (isBlockNodeForEditing(ctx, cur) || delIsTableBoundaryElem(ctx, cur, alloc) || delIsBrNode(ctx, cur, alloc)) {
                break;
            }
        }
        to_move.append(alloc, unsafe { JS_DupValue(ctx, cur) }) catch break;
        const nxt = getPropCStr(ctx, cur, "nextSibling");
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);

    let i: usize = 0;
    while (i < to_move.items.len) : (i += 1) {
        delAppendChild(ctx, dst_block, to_move.items[i]);
    }

    if (caret_in_text) {
        setRangeEndpoints(ctx, range, dst_last_before, caret_text_off, dst_last_before, caret_text_off);
    } else {
        setRangeEndpoints(ctx, range, dst_block, merge_idx, dst_block, merge_idx);
    }
    JS_FreeValue(ctx, dst_last_before);
}

fn delUnwrapBlockBefore(ctx: *JSContext, range: JSValue, insert_parent: JSValue, ref_block: JSValue, inner_src_block: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(insert_parent) || !jsIsObj(ref_block) || !jsIsObj(inner_src_block)) return;
    const ref_idx = delGetIndexInParent(ctx, ref_block, insert_parent);
    const prev_sib = getPropCStr(ctx, ref_block, "previousSibling");
    let caret_in_text = false;
    let caret_text_off: i32 = 0;
    if (jsIsObj(prev_sib) && getPropInt(ctx, prev_sib, "nodeType", 0) == 3) {
        caret_in_text = true;
        caret_text_off = getNodeTextLen(ctx, prev_sib);
    }

    const skip_src_br = delBlockHasOnlyPlaceholderBr(ctx, inner_src_block, alloc);
    if (!skip_src_br) {
        let mguard: usize = 0;
        while (delGetChildCount(ctx, inner_src_block) > 0 && mguard < 4096) : (mguard += 1) {
            const ch = delGetChildAt(ctx, inner_src_block, 0);
            if (!jsIsObj(ch)) {
                JS_FreeValue(ctx, ch);
                break;
            }
            delInsertBefore(ctx, insert_parent, ch, ref_block);
            JS_FreeValue(ctx, ch);
        }
    }

    const src_parent = getPropCStr(ctx, inner_src_block, "parentNode");
    if (jsIsObj(src_parent)) {
        delRemoveChild(ctx, src_parent, inner_src_block);
        if (!jsStrictEq(inner_src_block, ref_block)) {
            delPruneEmptyBlocksUpTo(ctx, src_parent, insert_parent, host, alloc);
        }
    }
    JS_FreeValue(ctx, src_parent);

    if (caret_in_text) {
        setRangeEndpoints(ctx, range, prev_sib, caret_text_off, prev_sib, caret_text_off);
    } else {
        setRangeEndpoints(ctx, range, insert_parent, ref_idx, insert_parent, ref_idx);
    }
    JS_FreeValue(ctx, prev_sib);
}

fn delFindNextSiblingClimbing(ctx: *JSContext, start_block: JSValue, host: JSValue, alloc: std.mem.Allocator, out_parent: *JSValue): JSValue {
    let cur = unsafe { JS_DupValue(ctx, start_block) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (delIsTableBoundaryElem(ctx, cur, alloc)) break;
        const up = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(up)) {
            JS_FreeValue(ctx, up);
            break;
        }
        let sib = getPropCStr(ctx, cur, "nextSibling");
        let sguard: usize = 0;
        while (jsIsObj(sib) && sguard < 128) : (sguard += 1) {
            const nt = getPropInt(ctx, sib, "nodeType", 0);
            if (nt == 3 && getNodeTextLen(ctx, sib) == 0) {
                const nxt = getPropCStr(ctx, sib, "nextSibling");
                JS_FreeValue(ctx, sib);
                sib = nxt;
                continue;
            }
            if (nt == 1 && delIsInvisibleElem(ctx, sib, alloc)) {
                const nxt = getPropCStr(ctx, sib, "nextSibling");
                JS_FreeValue(ctx, sib);
                sib = nxt;
                continue;
            }
            out_parent.* = up;
            JS_FreeValue(ctx, cur);
            return sib;
        }
        JS_FreeValue(ctx, sib);
        JS_FreeValue(ctx, cur);
        cur = up;
    }
    JS_FreeValue(ctx, cur);
    out_parent.* = jsNull();
    return jsNull();
}

fn delHasInlineBeforeIdx(ctx: *JSContext, parent: JSValue, idx: i32, alloc: std.mem.Allocator): bool {
    let i: i32 = idx - 1;
    let guard: usize = 0;
    while (i >= 0 && guard < 128) : (guard += 1) {
        const ch = delGetChildAt(ctx, parent, i);
        i -= 1;
        if (!jsIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            continue;
        }
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            const tlen = getNodeTextLen(ctx, ch);
            JS_FreeValue(ctx, ch);
            if (tlen > 0) return true;
            continue;
        }
        if (nt == 1) {
            if (delIsInvisibleElem(ctx, ch, alloc)) {
                JS_FreeValue(ctx, ch);
                continue;
            }
            const is_blk = isBlockNodeForEditing(ctx, ch);
            JS_FreeValue(ctx, ch);
            return !is_blk;
        }
        JS_FreeValue(ctx, ch);
    }
    return false;
}

fn delMergeNextIntoBlock(ctx: *JSContext, range: JSValue, start_block: JSValue, next_sib: JSValue, up_parent: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(next_sib)) return false;
    if (delIsTableBoundaryElem(ctx, next_sib, alloc)) return true;
    if (delIsBrNode(ctx, next_sib, alloc)) {
        delRemoveChild(ctx, up_parent, next_sib);
        return true;
    }
    if (getPropInt(ctx, next_sib, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, next_sib)) {
        if (isNodeEditable(ctx, next_sib)) {
            const inner_next = delDeepestFirstBlock(ctx, next_sib, alloc);
            delMergeBlocks(ctx, range, start_block, inner_next, host, alloc);
            JS_FreeValue(ctx, inner_next);
        }
        return true;
    }
    delMergeInlineRunIntoBlock(ctx, range, start_block, next_sib, up_parent, alloc);
    return true;
}

fn delFindEnclosingBlock(ctx: *JSContext, node: JSValue, host: JSValue): JSValue {
    let cur = unsafe { JS_DupValue(ctx, node) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 64) : (guard += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        if (getPropInt(ctx, cur, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, cur)) {
            return cur;
        }
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn delEnsureBlockPlaceholderBr(ctx: *JSContext, doc: JSValue, range: JSValue, container: JSValue, alloc: std.mem.Allocator) {
    if (!jsIsObj(container) || getPropInt(ctx, container, "nodeType", 0) != 1) return;
    if (delGetChildCount(ctx, container) != 0) return;
    if (delIsTableCellElem(ctx, container, alloc)) {
        delEnsureTableCellPlaceholderBr(ctx, doc, range, container, alloc);
        return;
    }
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return;
    const bj = jsNewString(ctx, "br");
    let bca: [1]JSValue = [bj];
    const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bca[0])) };
    JS_FreeValue(ctx, bj);
    if (jsIsException(br_el)) {
        * = JS_GetException(ctx);
        return;
    }
    delAppendChild(ctx, container, br_el);
    JS_FreeValue(ctx, br_el);
    setRangeEndpoints(ctx, range, container, 0, container, 0);
}

fn delIsListItemTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "li") || std.mem.eql(u8, tag, "dt") || std.mem.eql(u8, tag, "dd");
}

fn delIsMatchingListTag(item_tag: []const u8, list_tag: []const u8): bool {
    if (std.mem.eql(u8, item_tag, "li")) {
        return std.mem.eql(u8, list_tag, "ol") || std.mem.eql(u8, list_tag, "ul");
    }
    if (std.mem.eql(u8, item_tag, "dt") || std.mem.eql(u8, item_tag, "dd")) {
        return std.mem.eql(u8, list_tag, "dl");
    }
    return false;
}

fn delFindListItemAtStart(ctx: *JSContext, sc: JSValue, so: i32, host: JSValue, alloc: std.mem.Allocator): JSValue {
    if (so != 0 || !jsIsObj(sc)) return jsNull();
    const snt = getPropInt(ctx, sc, "nodeType", 0);
    if (snt == 1) {
        const sc_tag = getNodeTagLower(ctx, sc, alloc);
        const is_item = delIsListItemTag(sc_tag);
        if (sc_tag.len > 0) alloc.free(sc_tag);
        if (is_item) return unsafe { JS_DupValue(ctx, sc) };
        return jsNull();
    }
    if (snt != 3) return jsNull();
    let cur = unsafe { JS_DupValue(ctx, sc) };
    let guard: usize = 0;
    while (jsIsObj(cur) && guard < 32) : (guard += 1) {
        let prev = getPropCStr(ctx, cur, "previousSibling");
        let pguard: usize = 0;
        let has_real_prev = false;
        while (jsIsObj(prev) && pguard < 64) : (pguard += 1) {
            if (getPropInt(ctx, prev, "nodeType", 0) == 3 && getNodeTextLen(ctx, prev) == 0) {
                const pp = getPropCStr(ctx, prev, "previousSibling");
                JS_FreeValue(ctx, prev);
                prev = pp;
                continue;
            }
            has_real_prev = true;
            break;
        }
        JS_FreeValue(ctx, prev);
        if (has_real_prev) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        if (!jsIsObj(p) || (jsIsObj(host) && jsStrictEq(p, host))) {
            JS_FreeValue(ctx, p);
            return jsNull();
        }
        if (getPropInt(ctx, p, "nodeType", 0) == 1) {
            const ptag = getNodeTagLower(ctx, p, alloc);
            const is_item = delIsListItemTag(ptag);
            if (ptag.len > 0) alloc.free(ptag);
            if (is_item) return p;
            if (isBlockNodeForEditing(ctx, p)) {
                JS_FreeValue(ctx, p);
                return jsNull();
            }
        }
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn performDeleteOrForwardDelete(ctx: *JSContext, doc: JSValue, range: JSValue, is_forward: bool, default_sep: []const u8): bool {
    const alloc = std.heap.c_allocator;
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);

    if (!jsStrictEq(sc, ec) || so != eo) {
        const start_block = delFindEnclosingBlock(ctx, sc, host);
        const end_block = delFindEnclosingBlock(ctx, ec, host);
        defer JS_FreeValue(ctx, start_block);
        defer JS_FreeValue(ctx, end_block);

        callRangeDeleteContents(ctx, range);

        const new_sc = getPropCStr(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, new_sc);
        if (jsIsObj(new_sc)) {
            if (getPropInt(ctx, new_sc, "nodeType", 0) == 3 && getNodeTextLen(ctx, new_sc) == 0) {
                const p = getPropCStr(ctx, new_sc, "parentNode");
                defer JS_FreeValue(ctx, p);
                if (jsIsObj(p)) {
                    const idx = delGetIndexInParent(ctx, new_sc, p);
                    delRemoveChild(ctx, p, new_sc);
                    setRangeEndpoints(ctx, range, p, idx, p, idx);
                    delPruneEmptyInlineAncestors(ctx, range, p, host);
                }
            } else {
                delPruneEmptyInlineAncestors(ctx, range, new_sc, host);
            }
        }

        if (jsIsObj(start_block) && jsIsObj(end_block) && !jsStrictEq(start_block, end_block)) {
            const sp = getPropCStr(ctx, start_block, "parentNode");
            const ep = getPropCStr(ctx, end_block, "parentNode");
            const can_merge = jsIsObj(sp) && jsIsObj(ep) &&
                !delIsAncestorOrSelf(ctx, start_block, end_block) &&
                !delIsAncestorOrSelf(ctx, end_block, start_block) &&
                !delIsTableBoundaryElem(ctx, start_block, alloc) &&
                !delIsTableBoundaryElem(ctx, end_block, alloc) &&
                isNodeEditable(ctx, start_block) && isNodeEditable(ctx, end_block) &&
                (!jsIsObj(host) || (delIsAncestorOrSelf(ctx, host, start_block) && delIsAncestorOrSelf(ctx, host, end_block)));
            JS_FreeValue(ctx, sp);
            JS_FreeValue(ctx, ep);
            if (can_merge) {
                delMergeBlocks(ctx, range, start_block, end_block, host, alloc);
            }
        }

        const after_sc = getPropCStr(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, after_sc);
        if (jsIsObj(after_sc) && getPropInt(ctx, after_sc, "nodeType", 0) == 1 && delGetChildCount(ctx, after_sc) == 0) {
            if (delIsTableCellElem(ctx, after_sc, alloc)) {
                delEnsureTableCellPlaceholderBr(ctx, doc, range, after_sc, alloc);
            } else if (jsIsObj(host) && jsStrictEq(after_sc, host)) {
                delEnsureEditingHostPlaceholderBr(ctx, doc, range, host, alloc);
            } else if (isBlockNodeForEditing(ctx, after_sc)) {
                delEnsureBlockPlaceholderBr(ctx, doc, range, after_sc, alloc);
            }
        } else if (jsIsObj(start_block) && delGetChildCount(ctx, start_block) == 0) {
            const sbp = getPropCStr(ctx, start_block, "parentNode");
            if (jsIsObj(sbp)) {
                delEnsureBlockPlaceholderBr(ctx, doc, range, start_block, alloc);
            }
            JS_FreeValue(ctx, sbp);
        }
        return true;
    }

    if (!is_forward && so == 0) {
        const list_item = delFindListItemAtStart(ctx, sc, so, host, alloc);
        defer JS_FreeValue(ctx, list_item);
        if (jsIsObj(list_item)) {
            const item_tag = getNodeTagLower(ctx, list_item, alloc);
            const is_li = std.mem.eql(u8, item_tag, "li");
            const fc = getPropCStr(ctx, list_item, "firstChild");
            const lc = getPropCStr(ctx, list_item, "lastChild");
            let is_empty_item = !jsIsObj(fc);
            if (!is_empty_item && jsIsObj(fc) && jsIsObj(lc) && jsStrictEq(fc, lc) && getPropInt(ctx, fc, "nodeType", 0) == 1) {
                const ftag = getNodeTagLower(ctx, fc, alloc);
                is_empty_item = std.mem.eql(u8, ftag, "br");
                if (ftag.len > 0) alloc.free(ftag);
            }
            JS_FreeValue(ctx, fc);
            JS_FreeValue(ctx, lc);

            const list_elem = getPropCStr(ctx, list_item, "parentNode");
            defer JS_FreeValue(ctx, list_elem);
            let is_matching_list = false;
            if (jsIsObj(list_elem) && getPropInt(ctx, list_elem, "nodeType", 0) == 1) {
                const ltag = getNodeTagLower(ctx, list_elem, alloc);
                is_matching_list = delIsMatchingListTag(item_tag, ltag);
                if (ltag.len > 0) alloc.free(ltag);
            }
            if (item_tag.len > 0) alloc.free(item_tag);

            if (is_matching_list && (!jsIsObj(host) || !jsStrictEq(list_elem, host))) {
                const prev_item = getPropCStr(ctx, list_item, "previousSibling");
                const next_item = getPropCStr(ctx, list_item, "nextSibling");
                defer JS_FreeValue(ctx, prev_item);
                defer JS_FreeValue(ctx, next_item);

                if (is_li && is_empty_item && jsIsObj(prev_item)) {
                    delRemoveChild(ctx, list_elem, list_item);
                    const plc = getPropCStr(ctx, prev_item, "lastChild");
                    defer JS_FreeValue(ctx, plc);
                    if (jsIsObj(plc) && getPropInt(ctx, plc, "nodeType", 0) == 3) {
                        const plen = getNodeTextLen(ctx, plc);
                        setRangeEndpoints(ctx, range, plc, plen, plc, plen);
                    } else {
                        setRangeEndpoints(ctx, range, prev_item, 0, prev_item, 0);
                    }
                    return true;
                }

                const list_parent = getPropCStr(ctx, list_elem, "parentNode");
                defer JS_FreeValue(ctx, list_parent);
                const ce_fn = getPropCStr(ctx, doc, "createElement");
                defer JS_FreeValue(ctx, ce_fn);
                if (jsIsObj(list_parent) && JS_IsFunction(ctx, ce_fn)) {
                    const sep_tag = if (default_sep.len > 0) default_sep else "div";
                    const dj = jsNewString(ctx, sep_tag);
                    let dca: [1]JSValue = [dj];
                    const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&dca[0])) };
                    JS_FreeValue(ctx, dj);
                    if (!jsIsException(wrapper)) {
                        defer JS_FreeValue(ctx, wrapper);
                        let mguard: usize = 0;
                        while (delGetChildCount(ctx, list_item) > 0 && mguard < 4096) : (mguard += 1) {
                            const ch = delGetChildAt(ctx, list_item, 0);
                            if (!jsIsObj(ch)) {
                                JS_FreeValue(ctx, ch);
                                break;
                            }
                            delAppendChild(ctx, wrapper, ch);
                            JS_FreeValue(ctx, ch);
                        }
                        if (delGetChildCount(ctx, wrapper) == 0) {
                            const bj = jsNewString(ctx, "br");
                            let bca: [1]JSValue = [bj];
                            const br_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&bca[0])) };
                            JS_FreeValue(ctx, bj);
                            if (!jsIsException(br_el)) {
                                delAppendChild(ctx, wrapper, br_el);
                                JS_FreeValue(ctx, br_el);
                            } else {
                                * = JS_GetException(ctx);
                            }
                        }

                        if (!jsIsObj(prev_item)) {
                            delInsertBefore(ctx, list_parent, wrapper, list_elem);
                            delRemoveChild(ctx, list_elem, list_item);
                            if (delGetChildCount(ctx, list_elem) == 0) {
                                delRemoveChild(ctx, list_parent, list_elem);
                            }
                        } else if (!jsIsObj(next_item)) {
                            const after_list = getPropCStr(ctx, list_elem, "nextSibling");
                            if (jsIsObj(after_list)) {
                                delInsertBefore(ctx, list_parent, wrapper, after_list);
                            } else {
                                delAppendChild(ctx, list_parent, wrapper);
                            }
                            JS_FreeValue(ctx, after_list);
                            delRemoveChild(ctx, list_elem, list_item);
                            if (delGetChildCount(ctx, list_elem) == 0) {
                                delRemoveChild(ctx, list_parent, list_elem);
                            }
                        } else {
                            const ltag2 = getNodeTagLower(ctx, list_elem, alloc);
                            const ltag_js = jsNewString(ctx, ltag2);
                            if (ltag2.len > 0) alloc.free(ltag2);
                            let nla: [1]JSValue = [ltag_js];
                            const new_list = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&nla[0])) };
                            JS_FreeValue(ctx, ltag_js);
                            const after_list = getPropCStr(ctx, list_elem, "nextSibling");
                            if (jsIsObj(after_list)) {
                                delInsertBefore(ctx, list_parent, wrapper, after_list);
                            } else {
                                delAppendChild(ctx, list_parent, wrapper);
                            }
                            delRemoveChild(ctx, list_elem, list_item);
                            if (!jsIsException(new_list)) {
                                defer JS_FreeValue(ctx, new_list);
                                if (jsIsObj(after_list)) {
                                    delInsertBefore(ctx, list_parent, new_list, after_list);
                                } else {
                                    delAppendChild(ctx, list_parent, new_list);
                                }
                                let cur_mv = unsafe { JS_DupValue(ctx, next_item) };
                                let sguard: usize = 0;
                                while (jsIsObj(cur_mv) && sguard < 4096) : (sguard += 1) {
                                    const nxt_mv = getPropCStr(ctx, cur_mv, "nextSibling");
                                    delAppendChild(ctx, new_list, cur_mv);
                                    JS_FreeValue(ctx, cur_mv);
                                    cur_mv = nxt_mv;
                                }
                                JS_FreeValue(ctx, cur_mv);
                            } else {
                                * = JS_GetException(ctx);
                            }
                            JS_FreeValue(ctx, after_list);
                        }

                        const wfc = getPropCStr(ctx, wrapper, "firstChild");
                        if (jsIsObj(wfc) && getPropInt(ctx, wfc, "nodeType", 0) == 3) {
                            setRangeEndpoints(ctx, range, wfc, 0, wfc, 0);
                        } else {
                            setRangeEndpoints(ctx, range, wrapper, 0, wrapper, 0);
                        }
                        JS_FreeValue(ctx, wfc);
                        return true;
                    } else {
                        * = JS_GetException(ctx);
                    }
                }
            }
        }
    }

    if (getPropInt(ctx, sc, "nodeType", 0) == 3) {
        if (delDeleteTextCodepoint(ctx, doc, range, sc, so, is_forward, host, alloc)) {
            return true;
        }
    }

    // Boundary or Element-container deletion within editing host
    let cur_parent = jsNull();
    let cur_idx: i32 = 0;
    if (getPropInt(ctx, sc, "nodeType", 0) == 3) {
        cur_parent = getPropCStr(ctx, sc, "parentNode");
        if (jsIsObj(cur_parent)) {
            const self_idx = delGetIndexInParent(ctx, sc, cur_parent);
            cur_idx = if (is_forward) self_idx + 1 else self_idx;
        }
    } else if (getPropInt(ctx, sc, "nodeType", 0) == 1) {
        cur_parent = unsafe { JS_DupValue(ctx, sc) };
        cur_idx = so;
    }

    let steps: i32 = 0;
    while (jsIsObj(cur_parent) && steps < 64) : (steps += 1) {
        if (!is_forward) {
            if (cur_idx > 0) {
                const prev = delGetChildAt(ctx, cur_parent, cur_idx - 1);
                if (!jsIsObj(prev)) {
                    JS_FreeValue(ctx, prev);
                    break;
                }
                if (getPropInt(ctx, prev, "nodeType", 0) == 3) {
                    const plen = getNodeTextLen(ctx, prev);
                    if (plen > 0) {
                        const ok = delDeleteTextCodepoint(ctx, doc, range, prev, plen, false, host, alloc);
                        JS_FreeValue(ctx, prev);
                        if (ok) {
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        break;
                    }
                    delRemoveChild(ctx, cur_parent, prev);
                    JS_FreeValue(ctx, prev);
                    cur_idx -= 1;
                    continue;
                }
                if (getPropInt(ctx, prev, "nodeType", 0) == 1) {
                    if (delIsHiddenInput(ctx, prev, alloc)) {
                        JS_FreeValue(ctx, prev);
                        cur_idx -= 1;
                        continue;
                    }
                    if (delIsInvisibleElem(ctx, prev, alloc)) {
                        delRemoveChild(ctx, cur_parent, prev);
                        JS_FreeValue(ctx, prev);
                        cur_idx -= 1;
                        continue;
                    }
                    if (delIsTableBoundaryElem(ctx, prev, alloc)) {
                        JS_FreeValue(ctx, prev);
                        break;
                    }
                    if (!isNodeEditable(ctx, prev)) {
                        delRemoveChild(ctx, cur_parent, prev);
                        JS_FreeValue(ctx, prev);
                        setRangeEndpoints(ctx, range, cur_parent, cur_idx - 1, cur_parent, cur_idx - 1);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    if (delIsAnchorTag(ctx, prev, alloc)) {
                        unwrapPreservingChildren(ctx, prev);
                        JS_FreeValue(ctx, prev);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    if (delIsVoidLeafTag(ctx, prev, alloc)) {
                        delRemoveChild(ctx, cur_parent, prev);
                        JS_FreeValue(ctx, prev);
                        setRangeEndpoints(ctx, range, cur_parent, cur_idx - 1, cur_parent, cur_idx - 1);
                        delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    const pcount = delGetChildCount(ctx, prev);
                    if (pcount == 0) {
                        delRemoveChild(ctx, cur_parent, prev);
                        JS_FreeValue(ctx, prev);
                        cur_idx -= 1;
                        continue;
                    }
                    if (isBlockNodeForEditing(ctx, prev)) {
                        const at_cur = delGetChildAt(ctx, cur_parent, cur_idx);
                        if (jsIsObj(at_cur) && !(getPropInt(ctx, at_cur, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, at_cur))) {
                            const dst_blk = delDeepestLastBlock(ctx, prev, alloc);
                            delMergeInlineRunIntoBlock(ctx, range, dst_blk, at_cur, cur_parent, alloc);
                            JS_FreeValue(ctx, dst_blk);
                            JS_FreeValue(ctx, at_cur);
                            JS_FreeValue(ctx, prev);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        JS_FreeValue(ctx, at_cur);
                    }
                    JS_FreeValue(ctx, cur_parent);
                    cur_parent = prev;
                    cur_idx = pcount;
                    continue;
                }
                JS_FreeValue(ctx, prev);
                cur_idx -= 1;
                continue;
            } else {
                // cur_idx == 0
                if ((jsIsObj(host) && jsStrictEq(cur_parent, host)) || delIsTableBoundaryElem(ctx, cur_parent, alloc)) {
                    break;
                }
                const up_parent = getPropCStr(ctx, cur_parent, "parentNode");
                if (!jsIsObj(up_parent)) {
                    JS_FreeValue(ctx, up_parent);
                    break;
                }
                if (!isBlockNodeForEditing(ctx, cur_parent)) {
                    const pidx = delGetIndexInParent(ctx, cur_parent, up_parent);
                    JS_FreeValue(ctx, cur_parent);
                    cur_parent = up_parent;
                    cur_idx = pidx;
                    continue;
                }
                // cur_parent is a block at offset 0: climb to find previous sibling to merge
                const src_block = unsafe { JS_DupValue(ctx, cur_parent) };
                let climb = unsafe { JS_DupValue(ctx, cur_parent) };
                let cparent = up_parent;
                let cguard: usize = 0;
                let handled = false;
                while (jsIsObj(climb) && jsIsObj(cparent) && cguard < 32) : (cguard += 1) {
                    const prev_sib = getPropCStr(ctx, climb, "previousSibling");
                    if (jsIsObj(prev_sib)) {
                        if (delIsTableBoundaryElem(ctx, prev_sib, alloc)) {
                            JS_FreeValue(ctx, prev_sib);
                            handled = true;
                            break;
                        }
                        if (delIsBrNode(ctx, prev_sib, alloc)) {
                            const before_br = getPropCStr(ctx, prev_sib, "previousSibling");
                            const br_after_inline = jsIsObj(before_br) &&
                                !delIsBrNode(ctx, before_br, alloc) &&
                                !(getPropInt(ctx, before_br, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, before_br));
                            JS_FreeValue(ctx, before_br);
                            delRemoveChild(ctx, cparent, prev_sib);
                            JS_FreeValue(ctx, prev_sib);
                            if (br_after_inline) {
                                delUnwrapBlockBefore(ctx, range, cparent, climb, src_block, host, alloc);
                            }
                            handled = true;
                            break;
                        }
                        if (getPropInt(ctx, prev_sib, "nodeType", 0) == 1) {
                            const ptag_hr = getNodeTagLower(ctx, prev_sib, alloc);
                            const is_hr_sib = std.mem.eql(u8, ptag_hr, "hr");
                            if (ptag_hr.len > 0) alloc.free(ptag_hr);
                            if (is_hr_sib) {
                                delRemoveChild(ctx, cparent, prev_sib);
                                JS_FreeValue(ctx, prev_sib);
                                handled = true;
                                break;
                            }
                        }
                        if (getPropInt(ctx, prev_sib, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, prev_sib) && isNodeEditable(ctx, prev_sib)) {
                            const dst_blk = delDeepestLastBlock(ctx, prev_sib, alloc);
                            delStripBoundarySpacesBeforeMerge(ctx, dst_blk, src_block, alloc);
                            delMergeBlocks(ctx, range, dst_blk, src_block, host, alloc);
                            JS_FreeValue(ctx, dst_blk);
                            JS_FreeValue(ctx, prev_sib);
                            handled = true;
                            break;
                        }
                        if (!isNodeEditable(ctx, prev_sib)) {
                            delRemoveChild(ctx, cparent, prev_sib);
                            JS_FreeValue(ctx, prev_sib);
                            handled = true;
                            break;
                        }
                        // prev_sib is editable inline content: unwrap src_block into cparent before climb
                        delUnwrapBlockBefore(ctx, range, cparent, climb, src_block, host, alloc);
                        JS_FreeValue(ctx, prev_sib);
                        handled = true;
                        break;
                    }
                    JS_FreeValue(ctx, prev_sib);
                    if ((jsIsObj(host) && jsStrictEq(cparent, host)) || delIsTableBoundaryElem(ctx, cparent, alloc)) {
                        break;
                    }
                    const next_up = getPropCStr(ctx, cparent, "parentNode");
                    JS_FreeValue(ctx, climb);
                    climb = cparent;
                    cparent = next_up;
                }
                JS_FreeValue(ctx, climb);
                JS_FreeValue(ctx, cparent);
                JS_FreeValue(ctx, src_block);
                JS_FreeValue(ctx, cur_parent);
                if (handled) return true;
                return true;
            }
        } else {
            // is_forward
            const cnt = delGetChildCount(ctx, cur_parent);
            if (cur_idx < cnt) {
                const nxt = delGetChildAt(ctx, cur_parent, cur_idx);
                if (!jsIsObj(nxt)) {
                    JS_FreeValue(ctx, nxt);
                    break;
                }
                if (getPropInt(ctx, nxt, "nodeType", 0) == 3) {
                    const nlen = getNodeTextLen(ctx, nxt);
                    if (nlen > 0) {
                        const ok = delDeleteTextCodepoint(ctx, doc, range, nxt, 0, true, host, alloc);
                        JS_FreeValue(ctx, nxt);
                        if (ok) {
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        break;
                    }
                    delRemoveChild(ctx, cur_parent, nxt);
                    JS_FreeValue(ctx, nxt);
                    continue;
                }
                if (getPropInt(ctx, nxt, "nodeType", 0) == 1) {
                    if (delIsHiddenInput(ctx, nxt, alloc)) {
                        JS_FreeValue(ctx, nxt);
                        cur_idx += 1;
                        continue;
                    }
                    if (delIsInvisibleElem(ctx, nxt, alloc)) {
                        delRemoveChild(ctx, cur_parent, nxt);
                        JS_FreeValue(ctx, nxt);
                        continue;
                    }
                    if (delIsTableBoundaryElem(ctx, nxt, alloc)) {
                        JS_FreeValue(ctx, nxt);
                        break;
                    }
                    if (!isNodeEditable(ctx, nxt)) {
                        delRemoveChild(ctx, cur_parent, nxt);
                        JS_FreeValue(ctx, nxt);
                        setRangeEndpoints(ctx, range, cur_parent, cur_idx, cur_parent, cur_idx);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    if (delIsInlinePlaceholderBr(ctx, nxt, alloc)) {
                        // Check whether nxt is a collapsed trailing <br> (or <span><br></span>) before a block boundary
                        let has_visible_after = false;
                        let block_after = jsNull();
                        let block_after_parent = jsNull();
                        let walk_node = unsafe { JS_DupValue(ctx, nxt) };
                        let enc_block = jsNull();
                        let wguard: usize = 0;
                        while (jsIsObj(walk_node) && wguard < 32) : (wguard += 1) {
                            let s = getPropCStr(ctx, walk_node, "nextSibling");
                            let sguard: usize = 0;
                            while (jsIsObj(s) && sguard < 128) : (sguard += 1) {
                                const snt = getPropInt(ctx, s, "nodeType", 0);
                                if (snt == 3 && getNodeTextLen(ctx, s) == 0) {
                                    const sn = getPropCStr(ctx, s, "nextSibling");
                                    JS_FreeValue(ctx, s);
                                    s = sn;
                                    continue;
                                }
                                if (snt == 1 && delIsInvisibleElem(ctx, s, alloc)) {
                                    const sn = getPropCStr(ctx, s, "nextSibling");
                                    JS_FreeValue(ctx, s);
                                    s = sn;
                                    continue;
                                }
                                if (snt == 1 && isBlockNodeForEditing(ctx, s)) {
                                    block_after = s;
                                    block_after_parent = getPropCStr(ctx, walk_node, "parentNode");
                                    s = jsNull();
                                    break;
                                }
                                has_visible_after = true;
                                JS_FreeValue(ctx, s);
                                s = jsNull();
                                break;
                            }
                            JS_FreeValue(ctx, s);
                            if (has_visible_after || jsIsObj(block_after)) break;
                            const wp = getPropCStr(ctx, walk_node, "parentNode");
                            JS_FreeValue(ctx, walk_node);
                            walk_node = wp;
                            if (!jsIsObj(walk_node)) break;
                            if ((jsIsObj(host) && jsStrictEq(walk_node, host)) || isBlockNodeForEditing(ctx, walk_node)) {
                                enc_block = unsafe { JS_DupValue(ctx, walk_node) };
                                break;
                            }
                        }
                        JS_FreeValue(ctx, walk_node);

                        if (has_visible_after) {
                            // Real visible <br> with more inline content after it: just delete it
                            JS_FreeValue(ctx, block_after);
                            JS_FreeValue(ctx, block_after_parent);
                            JS_FreeValue(ctx, enc_block);
                            delRemoveChild(ctx, cur_parent, nxt);
                            JS_FreeValue(ctx, nxt);
                            setRangeEndpoints(ctx, range, cur_parent, cur_idx, cur_parent, cur_idx);
                            delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        if (jsIsObj(block_after)) {
                            // Collapsed trailing <br> immediately before a sibling block (e.g. foo[]<br><p>bar</p>)
                            delRemoveChild(ctx, cur_parent, nxt);
                            JS_FreeValue(ctx, nxt);
                            delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                            if (!delIsTableBoundaryElem(ctx, block_after, alloc) && isNodeEditable(ctx, block_after)) {
                                const inner_next = delDeepestFirstBlock(ctx, block_after, alloc);
                                delUnwrapBlockBefore(ctx, range, block_after_parent, block_after, inner_next, host, alloc);
                                JS_FreeValue(ctx, inner_next);
                            }
                            JS_FreeValue(ctx, block_after);
                            JS_FreeValue(ctx, block_after_parent);
                            JS_FreeValue(ctx, enc_block);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                        // Collapsed trailing <br> at the end of enc_block (or host)
                        if (jsIsObj(enc_block) && !(jsIsObj(host) && jsStrictEq(enc_block, host)) && !delIsTableBoundaryElem(ctx, enc_block, alloc)) {
                            let up_p = jsNull();
                            const after_sib = delFindNextSiblingClimbing(ctx, enc_block, host, alloc, *up_p);
                            if (jsIsObj(after_sib) && !delIsTableBoundaryElem(ctx, after_sib, alloc)) {
                                delRemoveChild(ctx, cur_parent, nxt);
                                JS_FreeValue(ctx, nxt);
                                delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                                * = delMergeNextIntoBlock(ctx, range, enc_block, after_sib, up_p, host, alloc);
                                JS_FreeValue(ctx, after_sib);
                                JS_FreeValue(ctx, up_p);
                                JS_FreeValue(ctx, enc_block);
                                JS_FreeValue(ctx, cur_parent);
                                return true;
                            }
                            JS_FreeValue(ctx, after_sib);
                            JS_FreeValue(ctx, up_p);
                        }
                        // No mergeable next line (e.g. end of <td> or end of host): keep placeholder <br>
                        JS_FreeValue(ctx, enc_block);
                        JS_FreeValue(ctx, nxt);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    if (delIsVoidLeafTag(ctx, nxt, alloc)) {
                        delRemoveChild(ctx, cur_parent, nxt);
                        JS_FreeValue(ctx, nxt);
                        setRangeEndpoints(ctx, range, cur_parent, cur_idx, cur_parent, cur_idx);
                        delPruneEmptyInlineAncestors(ctx, range, cur_parent, host);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    if (isBlockNodeForEditing(ctx, nxt)) {
                        if (delHasInlineBeforeIdx(ctx, cur_parent, cur_idx, alloc)) {
                            const inner_next = delDeepestFirstBlock(ctx, nxt, alloc);
                            delUnwrapBlockBefore(ctx, range, cur_parent, nxt, inner_next, host, alloc);
                            JS_FreeValue(ctx, inner_next);
                            JS_FreeValue(ctx, nxt);
                            JS_FreeValue(ctx, cur_parent);
                            return true;
                        }
                    }
                    const ncount = delGetChildCount(ctx, nxt);
                    if (ncount == 0) {
                        delRemoveChild(ctx, cur_parent, nxt);
                        JS_FreeValue(ctx, nxt);
                        continue;
                    }
                    JS_FreeValue(ctx, cur_parent);
                    cur_parent = nxt;
                    cur_idx = 0;
                    continue;
                }
                JS_FreeValue(ctx, nxt);
                cur_idx += 1;
                continue;
            } else {
                // cur_idx >= cnt
                if ((jsIsObj(host) && jsStrictEq(cur_parent, host)) || delIsTableBoundaryElem(ctx, cur_parent, alloc)) {
                    break;
                }
                const up_parent = getPropCStr(ctx, cur_parent, "parentNode");
                if (!jsIsObj(up_parent)) {
                    JS_FreeValue(ctx, up_parent);
                    break;
                }
                if (isBlockNodeForEditing(ctx, cur_parent)) {
                    let found_parent = jsNull();
                    const next_sib = delFindNextSiblingClimbing(ctx, cur_parent, host, alloc, *found_parent);
                    if (jsIsObj(next_sib)) {
                        * = delMergeNextIntoBlock(ctx, range, cur_parent, next_sib, found_parent, host, alloc);
                        JS_FreeValue(ctx, next_sib);
                        JS_FreeValue(ctx, found_parent);
                        JS_FreeValue(ctx, up_parent);
                        JS_FreeValue(ctx, cur_parent);
                        return true;
                    }
                    JS_FreeValue(ctx, next_sib);
                    JS_FreeValue(ctx, found_parent);
                    JS_FreeValue(ctx, up_parent);
                    break;
                }
                const pidx = delGetIndexInParent(ctx, cur_parent, up_parent);
                JS_FreeValue(ctx, cur_parent);
                cur_parent = up_parent;
                cur_idx = pidx + 1;
                continue;
            }
        }
    }
    JS_FreeValue(ctx, cur_parent);
    return true;
}

fn wrapNodeWithStyleOverride(ctx: *JSContext, doc: JSValue, node: JSValue, cmd: []const u8, val: []const u8, style_with_css: bool) {
    if (!jsIsObj(node) || val.len == 0) return;
    const alloc = std.heap.c_allocator;
    const parent = getPropCStr(ctx, node, "parentNode");
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, parent);
    defer JS_FreeValue(ctx, ce_fn);
    if (!jsIsObj(parent) || !JS_IsFunction(ctx, ce_fn)) return;

    const is_fs = std.mem.eql(u8, cmd, "fontsize");
    const fs_ov_code: u8 = if (is_fs) parseFontSizeExecValue(val) else 0;
    const is_bg = std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor");
    const is_fg_non_opaque = std.mem.eql(u8, cmd, "forecolor") && isNonOpaqueCssColor(val);
    const use_span = if (is_fs) (style_with_css && fs_ov_code != 7) else (style_with_css || is_bg || is_fg_non_opaque);
    const wrap_tag: []const u8 = if (use_span) "span" else "font";

    const tj = jsNewString(ctx, wrap_tag);
    let ca: [1]JSValue = [tj];
    const wrapper = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, tj);
    if (jsIsException(wrapper)) {
        * = JS_GetException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, wrapper);

    if (use_span) {
        const st_obj = getPropCStr(ctx, wrapper, "style");
        if (jsIsObj(st_obj)) {
            if (std.mem.eql(u8, cmd, "fontname")) {
                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontFamily", jsNewString(ctx, val)); }
            } else if (std.mem.eql(u8, cmd, "fontsize")) {
                const fs_kw = if (fs_ov_code > 0) legacyFontSizeCodeToCssKeyword(fs_ov_code) else val;
                unsafe { * = JS_SetPropertyStr(ctx, st_obj, "fontSize", jsNewString(ctx, fs_kw)); }
            } else if (std.mem.eql(u8, cmd, "forecolor")) {
                const norm = normalizeColorForCommand(val, alloc);
                if (norm.len > 0) {
                    unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, norm)); }
                    alloc.free(norm);
                } else {
                    unsafe { * = JS_SetPropertyStr(ctx, st_obj, "color", jsNewString(ctx, val)); }
                }
            } else {
                const norm = normalizeColorForCommand(val, alloc);
                if (norm.len > 0) {
                    unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, norm)); }
                    alloc.free(norm);
                } else {
                    unsafe { * = JS_SetPropertyStr(ctx, st_obj, "backgroundColor", jsNewString(ctx, val)); }
                }
            }
        }
        JS_FreeValue(ctx, st_obj);
    } else {
        if (std.mem.eql(u8, cmd, "forecolor")) {
            if (parsed := parseCssColorRgba(val)) {
                const hex = formatCssColorHexLower(&parsed, alloc);
                if (hex.len > 0) {
                    callSetAttribute(ctx, wrapper, "color", hex);
                    alloc.free(hex);
                } else {
                    setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
                }
            } else {
                setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
            }
        } else {
            setFontAttrForCmd(ctx, wrapper, cmd, val, alloc);
        }
    }

    const ins_fn = getPropCStr(ctx, parent, "insertBefore");
    const app_fn = getPropCStr(ctx, wrapper, "appendChild");
    defer JS_FreeValue(ctx, ins_fn);
    defer JS_FreeValue(ctx, app_fn);
    if (JS_IsFunction(ctx, ins_fn) && JS_IsFunction(ctx, app_fn)) {
        let ia: [2]JSValue = [wrapper, node];
        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
        let aa: [1]JSValue = [node];
        const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
        if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
    }
}

fn itIsAsciiSpace(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

fn itNodeHasVisibleContent(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator, depth: usize): bool {
    if (!jsIsObj(node) || depth >= 16) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) {
        const dv = getPropCStr(ctx, node, "data");
        let s: []u8 = [];
        if (!jsIsUndefined(dv) && !jsIsNull(dv)) {
            if (sv := valueToSlice(ctx, dv, alloc)) s = sv;
        }
        JS_FreeValue(ctx, dv);
        defer if (s.len > 0) alloc.free(s);
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            if (!itIsAsciiSpace(s[i])) return true;
        }
        return false;
    }
    if (nt == 1) {
        const tag = getNodeTagLower(ctx, node, alloc);
        defer if (tag.len > 0) alloc.free(tag);
        if (std.mem.eql(u8, tag, "br")) return false;
        if (delIsVoidLeafTag(ctx, node, alloc)) return true;
        let kids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, node, &kids);
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            if (itNodeHasVisibleContent(ctx, kids.items[i], alloc, depth + 1)) return true;
        }
        return false;
    }
    return false;
}

fn itHasVisibleBeforeInBlock(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, node);
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        let sib = getPropCStr(ctx, cur, "previousSibling");
        let guard: usize = 0;
        while (jsIsObj(sib) && guard < 256) : (guard += 1) {
            if (getPropInt(ctx, sib, "nodeType", 0) == 1) {
                if (isBlockNodeForEditing(ctx, sib)) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
                const tag = getNodeTagLower(ctx, sib, alloc);
                const is_br = std.mem.eql(u8, tag, "br");
                if (tag.len > 0) alloc.free(tag);
                if (is_br) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            }
            if (itNodeHasVisibleContent(ctx, sib, alloc, 0)) {
                JS_FreeValue(ctx, sib);
                JS_FreeValue(ctx, cur);
                return true;
            }
            const prev = getPropCStr(ctx, sib, "previousSibling");
            JS_FreeValue(ctx, sib);
            sib = prev;
        }
        JS_FreeValue(ctx, sib);
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
        if (!jsIsObj(cur) || (jsIsObj(host) && jsStrictEq(cur, host)) || isBlockNodeForEditing(ctx, cur)) break;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn itHasVisibleAfterInBlock(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, node);
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 16) : (depth += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        let sib = getPropCStr(ctx, cur, "nextSibling");
        let guard: usize = 0;
        while (jsIsObj(sib) && guard < 256) : (guard += 1) {
            if (getPropInt(ctx, sib, "nodeType", 0) == 1) {
                if (isBlockNodeForEditing(ctx, sib)) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
                const tag = getNodeTagLower(ctx, sib, alloc);
                const is_br = std.mem.eql(u8, tag, "br");
                if (tag.len > 0) alloc.free(tag);
                if (is_br) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            }
            if (itNodeHasVisibleContent(ctx, sib, alloc, 0)) {
                JS_FreeValue(ctx, sib);
                JS_FreeValue(ctx, cur);
                return true;
            }
            const nxt = getPropCStr(ctx, sib, "nextSibling");
            JS_FreeValue(ctx, sib);
            sib = nxt;
        }
        JS_FreeValue(ctx, sib);
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
        if (!jsIsObj(cur) || (jsIsObj(host) && jsStrictEq(cur, host)) || isBlockNodeForEditing(ctx, cur)) break;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn itCountCollapsedSpaces(s: []const u8, has_nbsp: *bool): usize {
    let cnt: usize = 0;
    let prev_ascii = false;
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == ' ') {
            if (!prev_ascii) {
                cnt += 1;
                prev_ascii = true;
            }
            i += 1;
        } else if (i + 1 < s.len && s[i] == 0xC2 && s[i + 1] == 0xA0) {
            cnt += 1;
            prev_ascii = false;
            has_nbsp.* = true;
            i += 2;
        } else {
            prev_ascii = false;
            i += 1;
        }
    }
    return cnt;
}

fn itIsAllAsciiSpaces(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] != ' ') return false;
    }
    return true;
}

fn itHasTrailingSpaceOrNbsp(buf: []const u8, pos: usize): bool {
    if (pos > 0 && buf[pos - 1] == ' ') return true;
    if (pos >= 2 && buf[pos - 2] == 0xC2 && buf[pos - 1] == 0xA0) return true;
    return false;
}

fn itHasLeadingSpaceOrNbsp(buf: []const u8, pos: usize): bool {
    if (pos < buf.len && buf[pos] == ' ') return true;
    if (pos + 1 < buf.len && buf[pos] == 0xC2 && buf[pos + 1] == 0xA0) return true;
    return false;
}

fn nodeHasOwnContentEditableTrue(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const get_attr = getPropCStr(ctx, node, "getAttribute");
    if (!JS_IsFunction(ctx, get_attr)) {
        JS_FreeValue(ctx, get_attr);
        return false;
    }
    const ce_key = jsNewString(ctx, "contenteditable");
    let args: [1]JSValue = [ce_key];
    const ce_val = unsafe { JS_Call(ctx, get_attr, node, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, ce_key);
    JS_FreeValue(ctx, get_attr);
    if (jsIsException(ce_val)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, ce_val);
    if (jsIsNull(ce_val) || jsIsUndefined(ce_val)) return false;
    if (s := valueToLowerSlice(ctx, ce_val, alloc)) {
        defer alloc.free(s);
        return !std.mem.eql(u8, s, "false");
    }
    return true;
}

fn itCanonicalizeInsertedSpace(
    ctx: *JSContext,
    tn: JSValue,
    host: JSValue,
    full_buf: []const u8,
    ins_byte_start: usize,
    ins_byte_end: usize,
    alloc: std.mem.Allocator,
): i32 {
    // Expand [run_start, run_end) across contiguous ' ' and U+00A0 (\xC2\xA0)
    let run_start = ins_byte_start;
    while (run_start > 0) {
        if (full_buf[run_start - 1] == ' ') {
            run_start -= 1;
        } else if (run_start >= 2 && full_buf[run_start - 2] == 0xC2 && full_buf[run_start - 1] == 0xA0) {
            run_start -= 2;
        } else {
            break;
        }
    }
    let run_end = ins_byte_end;
    while (run_end < full_buf.len) {
        if (full_buf[run_end] == ' ') {
            run_end += 1;
        } else if (run_end + 1 < full_buf.len && full_buf[run_end] == 0xC2 && full_buf[run_end + 1] == 0xA0) {
            run_end += 2;
        } else {
            break;
        }
    }

    let at_inline_start = false;
    if (run_start == 0 && ins_byte_start == 0 && ins_byte_end == 1) {
        const ps = getPropCStr(ctx, tn, "previousSibling");
        if (!jsIsObj(ps)) {
            const par = getPropCStr(ctx, tn, "parentNode");
            if (jsIsObj(par) && !(jsIsObj(host) && jsStrictEq(par, host)) && !isBlockNodeForEditing(ctx, par)) {
                at_inline_start = true;
            }
            JS_FreeValue(ctx, par);
        }
        JS_FreeValue(ctx, ps);
    }
    const nb_start = (run_start == 0) && (at_inline_start || !itHasVisibleBeforeInBlock(ctx, tn, host, alloc));
    const nb_end = (run_end == full_buf.len) && !itHasVisibleAfterInBlock(ctx, tn, host, alloc);

    let before_has_nbsp = false;
    let after_has_nbsp = false;
    let before_cnt = itCountCollapsedSpaces(full_buf[run_start..ins_byte_start], &before_has_nbsp);
    let after_cnt = itCountCollapsedSpaces(full_buf[ins_byte_end..run_end], &after_has_nbsp);

    // Collapse invisible leading/trailing ASCII spaces at block boundaries
    if (nb_start && !before_has_nbsp) {
        before_cnt = 0;
        if (!after_has_nbsp) after_cnt = 0;
    }
    if (nb_end && !after_has_nbsp) {
        after_cnt = 0;
        if (!before_has_nbsp) before_cnt = 0;
    }

    let ins_has_nbsp = false;
    const ins_cnt = if (itIsAllAsciiSpaces(full_buf[ins_byte_start..ins_byte_end]))
        ins_byte_end - ins_byte_start
    else
        itCountCollapsedSpaces(full_buf[ins_byte_start..ins_byte_end], &ins_has_nbsp);
    const total_n = before_cnt + ins_cnt + after_cnt;

    let out = std.ArrayListUnmanaged(u8).empty;
    defer out.deinit(alloc);
    out.appendSlice(alloc, full_buf[0..run_start]) catch return utf16LenOfUtf8(full_buf[0..ins_byte_end]);

    if (total_n == 1) {
        if (nb_start || nb_end) {
            out.appendSlice(alloc, "\xC2\xA0") catch {};
        } else {
            out.append(alloc, ' ') catch {};
        }
    } else if (total_n >= 2) {
        let rem = total_n;
        if (nb_start) {
            out.appendSlice(alloc, "\xC2\xA0") catch {};
            rem -= 1;
        }
        const body_n = if (nb_end && rem > 0) rem - 1 else rem;
        let k: usize = 0;
        while (k < body_n) : (k += 1) {
            if ((k & 1) == 0) {
                out.append(alloc, ' ') catch {};
            } else {
                out.appendSlice(alloc, "\xC2\xA0") catch {};
            }
        }
        if (nb_end) {
            out.appendSlice(alloc, "\xC2\xA0") catch {};
        }
    }

    out.appendSlice(alloc, full_buf[run_end..full_buf.len]) catch {};
    unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, out.items)); }
    return utf16LenOfUtf8(full_buf[0..run_start]) + @as(i32, @intCast(before_cnt + ins_cnt));
}

fn ipIsProhibitedParagraphChildTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "address") || std.mem.eql(u8, tag, "article") ||
        std.mem.eql(u8, tag, "aside") || std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "caption") || std.mem.eql(u8, tag, "center") ||
        std.mem.eql(u8, tag, "col") || std.mem.eql(u8, tag, "colgroup") ||
        std.mem.eql(u8, tag, "dd") || std.mem.eql(u8, tag, "details") ||
        std.mem.eql(u8, tag, "dir") || std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "dl") || std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "fieldset") || std.mem.eql(u8, tag, "figcaption") ||
        std.mem.eql(u8, tag, "figure") || std.mem.eql(u8, tag, "footer") ||
        std.mem.eql(u8, tag, "form") || std.mem.eql(u8, tag, "h1") ||
        std.mem.eql(u8, tag, "h2") || std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") || std.mem.eql(u8, tag, "h5") ||
        std.mem.eql(u8, tag, "h6") || std.mem.eql(u8, tag, "header") ||
        std.mem.eql(u8, tag, "hgroup") || std.mem.eql(u8, tag, "hr") ||
        std.mem.eql(u8, tag, "li") || std.mem.eql(u8, tag, "listing") ||
        std.mem.eql(u8, tag, "menu") || std.mem.eql(u8, tag, "nav") ||
        std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "plaintext") || std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "section") || std.mem.eql(u8, tag, "summary") ||
        std.mem.eql(u8, tag, "table") || std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "th") || std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tr") || std.mem.eql(u8, tag, "ul") ||
        std.mem.eql(u8, tag, "xmp");
}

fn ipIsProhibitedParagraphChildNode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const res = ipIsProhibitedParagraphChildTag(tag);
    if (tag.len > 0) alloc.free(tag);
    return res;
}

fn ipIsSingleLineContainerTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "address") || std.mem.eql(u8, tag, "div") ||
        std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") || std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "listing") || std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "xmp") ||
        std.mem.eql(u8, tag, "li") || std.mem.eql(u8, tag, "dt") ||
        std.mem.eql(u8, tag, "dd");
}

fn ipIsSingleLineContainerNode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    const res = ipIsSingleLineContainerTag(tag);
    if (tag.len > 0) alloc.free(tag);
    return res;
}

fn ipIsHeadingTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") || std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6");
}

fn ipIsAllowedChildOfP(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 9 || nt == 10 || nt == 11) return false;
    if (nt != 1) return true;
    return !ipIsProhibitedParagraphChildNode(ctx, node, alloc);
}

fn ipIsTableOrListStructParent(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "colgroup") || std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "tbody") || std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "thead") || std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul") ||
        std.mem.eql(u8, tag, "dl") || std.mem.eql(u8, tag, "script") ||
        std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "plaintext") ||
        std.mem.eql(u8, tag, "xmp");
}

fn ipIsAllowedChildTagOfNode(ctx: *JSContext, child_tag: []const u8, parent: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(parent)) return false;
    const pnt = getPropInt(ctx, parent, "nodeType", 0);
    if (pnt != 1) return false;
    const ptag = getNodeTagLower(ctx, parent, alloc);
    const bad_p = ipIsTableOrListStructParent(ptag);
    if (ptag.len > 0) alloc.free(ptag);
    if (bad_p) return false;
    if (ipIsProhibitedParagraphChildTag(child_tag)) {
        let cur = JS_DupValue(ctx, parent);
        let g: usize = 0;
        while (jsIsObj(cur) && g < 64) : (g += 1) {
            if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
                const ct = getNodeTagLower(ctx, cur, alloc);
                const inline_only = std.mem.eql(u8, ct, "p") || ipIsHeadingTag(ct) ||
                    std.mem.eql(u8, ct, "pre") || std.mem.eql(u8, ct, "address") ||
                    std.mem.eql(u8, ct, "listing") || std.mem.eql(u8, ct, "span") ||
                    std.mem.eql(u8, ct, "a") || std.mem.eql(u8, ct, "b") ||
                    std.mem.eql(u8, ct, "i") || std.mem.eql(u8, ct, "u") ||
                    std.mem.eql(u8, ct, "em") || std.mem.eql(u8, ct, "strong") ||
                    std.mem.eql(u8, ct, "font") || std.mem.eql(u8, ct, "code");
                if (ct.len > 0) alloc.free(ct);
                if (inline_only) {
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            }
            const next = getPropCStr(ctx, cur, "parentNode");
            JS_FreeValue(ctx, cur);
            cur = next;
        }
        JS_FreeValue(ctx, cur);
    }
    return true;
}

fn ipIsNodeVisibleDepth(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator, depth: usize): bool {
    if (!jsIsObj(node) || depth > 32) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) {
        const dv = getPropCStr(ctx, node, "data");
        let s: []u8 = [];
        if (!jsIsUndefined(dv) && !jsIsNull(dv)) {
            if (sv := valueToSlice(ctx, dv, alloc)) s = sv;
        }
        JS_FreeValue(ctx, dv);
        defer if (s.len > 0) alloc.free(s);
        if (s.len == 0) return false;
        if (!isAllAsciiWhitespace(s)) return true;
        const ws = lbGetWhiteSpaceMode(ctx, node, alloc);
        return ws == 1 || ws == 2;
    }
    if (nt == 1) {
        if (disp := getComputedStyleProp(ctx, node, "display", alloc)) {
            const is_none = std.ascii.eqlIgnoreCase(disp, "none");
            alloc.free(disp);
            if (is_none) return false;
        }
        const tag = getNodeTagLower(ctx, node, alloc);
        const is_leaf_vis = std.mem.eql(u8, tag, "br") || std.mem.eql(u8, tag, "img") ||
            std.mem.eql(u8, tag, "hr") || std.mem.eql(u8, tag, "input") ||
            std.mem.eql(u8, tag, "textarea") || std.mem.eql(u8, tag, "select") ||
            std.mem.eql(u8, tag, "button") || std.mem.eql(u8, tag, "iframe") ||
            std.mem.eql(u8, tag, "video") || std.mem.eql(u8, tag, "audio") ||
            std.mem.eql(u8, tag, "canvas") || std.mem.eql(u8, tag, "svg") ||
            std.mem.eql(u8, tag, "object") || std.mem.eql(u8, tag, "embed");
        if (tag.len > 0) alloc.free(tag);
        if (is_leaf_vis) return true;
        if (isBlockNodeForEditing(ctx, node)) return true;
        let kids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, node, &kids);
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            if (ipIsNodeVisibleDepth(ctx, kids.items[i], alloc, depth + 1)) return true;
        }
    }
    return false;
}

fn ipContainerHasVisibleChild(ctx: *JSContext, container: JSValue, alloc: std.mem.Allocator): bool {
    if (jsIsObj(container) && getPropInt(ctx, container, "nodeType", 0) == 1) {
        if (disp := getComputedStyleProp(ctx, container, "display", alloc)) {
            const is_none = std.ascii.eqlIgnoreCase(disp, "none");
            alloc.free(disp);
            if (is_none) return false;
        }
    }
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        if (ipIsNodeVisibleDepth(ctx, kids.items[i], alloc, 0)) return true;
    }
    return false;
}

fn ipCopyAttributesWithoutId(ctx: *JSContext, src: JSValue, dst: JSValue, alloc: std.mem.Allocator) {
    const attrs = getPropCStr(ctx, src, "attributes");
    defer JS_FreeValue(ctx, attrs);
    if (!jsIsObj(attrs)) return;
    const alen = getPropInt(ctx, attrs, "length", 0);
    let i: i32 = 0;
    while (i < alen) : (i += 1) {
        const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
        if (jsIsObj(attr)) {
            const name_v = getPropCStr(ctx, attr, "name");
            const val_v = getPropCStr(ctx, attr, "value");
            if (ns := valueToSlice(ctx, name_v, alloc)) {
                defer alloc.free(ns);
                if (!std.ascii.eqlIgnoreCase(ns, "id")) {
                    if (vs := valueToSlice(ctx, val_v, alloc)) {
                        defer alloc.free(vs);
                        callSetAttribute(ctx, dst, ns, vs);
                    }
                }
            }
            JS_FreeValue(ctx, name_v);
            JS_FreeValue(ctx, val_v);
        }
        JS_FreeValue(ctx, attr);
    }
}

fn ipSubtreeHasId(ctx: *JSContext, root: JSValue, want_id: []const u8, alloc: std.mem.Allocator, depth: usize): bool {
    if (!jsIsObj(root) || depth > 32) return false;
    if (getPropInt(ctx, root, "nodeType", 0) == 1) {
        if (id_s := callGetAttributeExact(ctx, root, "id", alloc)) {
            const matched = std.mem.eql(u8, id_s, want_id);
            alloc.free(id_s);
            if (matched) return true;
        }
        let kids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, root, &kids);
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            if (ipSubtreeHasId(ctx, kids.items[i], want_id, alloc, depth + 1)) return true;
        }
    }
    return false;
}

fn ipStripDuplicateIdsInFrag(ctx: *JSContext, frag_node: JSValue, orig_container: JSValue, alloc: std.mem.Allocator, depth: usize) {
    if (!jsIsObj(frag_node) || depth > 32) return;
    const nt = getPropInt(ctx, frag_node, "nodeType", 0);
    if (nt == 1) {
        if (id_s := callGetAttributeExact(ctx, frag_node, "id", alloc)) {
            const dup = ipSubtreeHasId(ctx, orig_container, id_s, alloc, 0);
            alloc.free(id_s);
            if (dup) callRemoveAttribute(ctx, frag_node, "id");
        }
    }
    if (nt == 1 || nt == 11) {
        let kids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &kids);
        collectNodeChildren(ctx, frag_node, &kids);
        let i: usize = 0;
        while (i < kids.items.len) : (i += 1) {
            ipStripDuplicateIdsInFrag(ctx, kids.items[i], orig_container, alloc, depth + 1);
        }
    }
}

fn ipReplaceTagKeepAttrs(ctx: *JSContext, doc: JSValue, ce_fn: JSValue, elem: JSValue, new_tag: []const u8, alloc: std.mem.Allocator): JSValue {
    const parent = getPropCStr(ctx, elem, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent)) return JS_DupValue(ctx, elem);
    const nb = fbCreateElem(ctx, doc, ce_fn, new_tag);
    if (!jsIsObj(nb)) return JS_DupValue(ctx, elem);
    const attrs = getPropCStr(ctx, elem, "attributes");
    if (jsIsObj(attrs)) {
        const alen = getPropInt(ctx, attrs, "length", 0);
        let i: i32 = 0;
        while (i < alen) : (i += 1) {
            const attr = unsafe { JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i))) };
            if (jsIsObj(attr)) {
                const name_v = getPropCStr(ctx, attr, "name");
                const val_v = getPropCStr(ctx, attr, "value");
                if (ns := valueToSlice(ctx, name_v, alloc)) {
                    defer alloc.free(ns);
                    if (vs := valueToSlice(ctx, val_v, alloc)) {
                        defer alloc.free(vs);
                        callSetAttribute(ctx, nb, ns, vs);
                    }
                }
                JS_FreeValue(ctx, name_v);
                JS_FreeValue(ctx, val_v);
            }
            JS_FreeValue(ctx, attr);
        }
    }
    JS_FreeValue(ctx, attrs);
    fbInsertBefore(ctx, parent, nb, elem);
    fbMoveAllChildren(ctx, elem, nb);
    delRemoveChild(ctx, parent, elem);
    return nb;
}

fn isPrunableEmptyInlineTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "b") ||
        std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "i") ||
        std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "u") ||
        std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") ||
        std.mem.eql(u8, tag, "del") ||
        std.mem.eql(u8, tag, "ins") ||
        std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") ||
        std.mem.eql(u8, tag, "font") ||
        std.mem.eql(u8, tag, "a") ||
        std.mem.eql(u8, tag, "small") ||
        std.mem.eql(u8, tag, "big") ||
        std.mem.eql(u8, tag, "code") ||
        std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "samp") ||
        std.mem.eql(u8, tag, "var") ||
        std.mem.eql(u8, tag, "cite") ||
        std.mem.eql(u8, tag, "dfn") ||
        std.mem.eql(u8, tag, "abbr") ||
        std.mem.eql(u8, tag, "q") ||
        std.mem.eql(u8, tag, "mark") ||
        std.mem.eql(u8, tag, "tt");
}

fn isElemEmptyOrEmptyTextOnly(ctx: *JSContext, elem: JSValue): bool {
    let c = getPropCStr(ctx, elem, "firstChild");
    let guard: usize = 0;
    while (jsIsObj(c) && guard < 128) : (guard += 1) {
        if (getPropInt(ctx, c, "nodeType", 0) != 3 || getNodeTextLen(ctx, c) != 0) {
            JS_FreeValue(ctx, c);
            return false;
        }
        const next = getPropCStr(ctx, c, "nextSibling");
        JS_FreeValue(ctx, c);
        c = next;
    }
    const reached_end = !jsIsObj(c);
    JS_FreeValue(ctx, c);
    return reached_end;
}

fn pruneEmptyInlineSubtreeDepth(
    ctx: *JSContext,
    range: JSValue,
    container: JSValue,
    skip_node: JSValue,
    alloc: std.mem.Allocator,
    depth: usize,
) {
    if (!jsIsObj(container) || depth > 64) return;
    if (getPropInt(ctx, container, "nodeType", 0) != 1) return;
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, container, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (!jsIsObj(ch)) continue;
        if (getPropInt(ctx, ch, "nodeType", 0) != 1) continue;
        pruneEmptyInlineSubtreeDepth(ctx, range, ch, skip_node, alloc, depth + 1);
        if (jsIsObj(skip_node) && delIsAncestorOrSelf(ctx, ch, skip_node)) continue;
        const ctag = getNodeTagLower(ctx, ch, alloc);
        const is_inline = isPrunableEmptyInlineTag(ctag);
        if (ctag.len > 0) alloc.free(ctag);
        if (!is_inline) continue;
        if (!isElemEmptyOrEmptyTextOnly(ctx, ch)) continue;
        if (jsIsObj(range)) {
            const cur_sc = getPropCStr(ctx, range, "startContainer");
            const cur_ec = getPropCStr(ctx, range, "endContainer");
            const cur_so = getPropInt(ctx, range, "startOffset", 0);
            const cur_eo = getPropInt(ctx, range, "endOffset", 0);
            const sc_in_ch = delIsAncestorOrSelf(ctx, ch, cur_sc);
            const ec_in_ch = delIsAncestorOrSelf(ctx, ch, cur_ec);
            const idx = delGetIndexInParent(ctx, ch, container);
            let new_sc = cur_sc;
            let new_ec = cur_ec;
            let new_so = cur_so;
            let new_eo = cur_eo;
            let upd_range = false;
            if (sc_in_ch) {
                JS_FreeValue(ctx, new_sc);
                new_sc = JS_DupValue(ctx, container);
                new_so = idx;
                upd_range = true;
            } else if (jsStrictEq(cur_sc, container) && cur_so > idx) {
                new_so = cur_so - 1;
                upd_range = true;
            }
            if (ec_in_ch) {
                JS_FreeValue(ctx, new_ec);
                new_ec = JS_DupValue(ctx, container);
                new_eo = idx;
                upd_range = true;
            } else if (jsStrictEq(cur_ec, container) && cur_eo > idx) {
                new_eo = cur_eo - 1;
                upd_range = true;
            }
            if (upd_range) {
                setRangeEndpoints(ctx, range, new_sc, new_so, new_ec, new_eo);
            }
            JS_FreeValue(ctx, new_sc);
            JS_FreeValue(ctx, new_ec);
        }
        delRemoveChild(ctx, container, ch);
    }
}

fn pruneEmptyInlineSubtree(
    ctx: *JSContext,
    range: JSValue,
    container: JSValue,
    skip_node: JSValue,
    alloc: std.mem.Allocator,
) {
    pruneEmptyInlineSubtreeDepth(ctx, range, container, skip_node, alloc, 0);
}

fn ipDeleteSelection(ctx: *JSContext, doc: JSValue, range: JSValue, host: JSValue, ce_fn: JSValue, alloc: std.mem.Allocator) {
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    if (jsStrictEq(sc, ec) && so == eo) return;

    // Special case: selection directly selects rows inside tbody/thead/tfoot/table
    if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 1 && eo > so) {
        const stag = getNodeTagLower(ctx, sc, alloc);
        const is_tbl_sec = std.mem.eql(u8, stag, "tbody") || std.mem.eql(u8, stag, "thead") ||
            std.mem.eql(u8, stag, "tfoot") || std.mem.eql(u8, stag, "table");
        if (stag.len > 0) alloc.free(stag);
        if (is_tbl_sec) {
            let skids = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &skids);
            collectNodeChildren(ctx, sc, &skids);
            let lo: usize = @intCast(if (so < 0) @as(i32, 0) else so);
            let hi: usize = @intCast(eo);
            if (hi > skids.items.len) hi = skids.items.len;
            while (lo < hi) : (lo += 1) {
                let cells = std.ArrayListUnmanaged(JSValue).empty;
                defer freeJSValueList(ctx, &cells);
                fbCollectCellsRecursive(ctx, skids.items[lo], &cells, alloc);
                let ci: usize = 0;
                while (ci < cells.items.len) : (ci += 1) {
                    const cell = cells.items[ci];
                    let ckids = std.ArrayListUnmanaged(JSValue).empty;
                    defer freeJSValueList(ctx, &ckids);
                    collectNodeChildren(ctx, cell, &ckids);
                    let ki: usize = 0;
                    while (ki < ckids.items.len) : (ki += 1) {
                        delRemoveChild(ctx, cell, ckids.items[ki]);
                    }
                    const br = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br)) {
                        delAppendChild(ctx, cell, br);
                        JS_FreeValue(ctx, br);
                    }
                }
            }
            setRangeEndpoints(ctx, range, sc, so, sc, so);
            return;
        }
    }

    const sc_cell = hrFindAncestorCell(ctx, sc, host, alloc);
    const ec_cell = hrFindAncestorCell(ctx, ec, host, alloc);
    defer JS_FreeValue(ctx, sc_cell);
    defer JS_FreeValue(ctx, ec_cell);
    const diff_cells = (jsIsObj(sc_cell) || jsIsObj(ec_cell)) && !jsStrictEq(sc_cell, ec_cell);

    if (diff_cells) {
        // Collect all cells touched by text nodes in range before deletion
        let touched_cells = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &touched_cells);
        if (jsIsObj(sc_cell)) touched_cells.append(alloc, JS_DupValue(ctx, sc_cell)) catch {};
        if (jsIsObj(ec_cell)) touched_cells.append(alloc, JS_DupValue(ctx, ec_cell)) catch {};
        {
            let texts = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &texts);
            collectRangeTextNodes(ctx, range, &texts);
            let ti: usize = 0;
            while (ti < texts.items.len) : (ti += 1) {
                const c = hrFindAncestorCell(ctx, texts.items[ti], host, alloc);
                if (jsIsObj(c)) {
                    let dup = false;
                    let ci: usize = 0;
                    while (ci < touched_cells.items.len) : (ci += 1) {
                        if (jsStrictEq(touched_cells.items[ci], c)) {
                            dup = true;
                            break;
                        }
                    }
                    if (!dup) touched_cells.append(alloc, c) catch JS_FreeValue(ctx, c) else JS_FreeValue(ctx, c);
                } else {
                    JS_FreeValue(ctx, c);
                }
            }
        }
        hrDeleteSelectionNoMerge(ctx, range, host, alloc);
        let ci: usize = 0;
        while (ci < touched_cells.items.len) : (ci += 1) {
            const cell = touched_cells.items[ci];
            if (!ipContainerHasVisibleChild(ctx, cell, alloc)) {
                const br = lbCreateBr(ctx, doc, ce_fn);
                if (jsIsObj(br)) {
                    delAppendChild(ctx, cell, br);
                    JS_FreeValue(ctx, br);
                }
            }
        }
        if (jsIsObj(sc_cell) && listIsInSubtree(ctx, host, sc_cell)) {
            const cur_sc = getPropCStr(ctx, range, "startContainer");
            const cur_in_cell = listIsInSubtree(ctx, sc_cell, cur_sc);
            JS_FreeValue(ctx, cur_sc);
            if (!cur_in_cell) {
                setRangeEndpoints(ctx, range, sc_cell, 0, sc_cell, 0);
            }
        }
        return;
    }

    const start_block = delFindEnclosingBlock(ctx, sc, host);
    const end_block = delFindEnclosingBlock(ctx, ec, host);
    defer JS_FreeValue(ctx, start_block);
    defer JS_FreeValue(ctx, end_block);

    callRangeDeleteContents(ctx, range);
    const new_sc = getPropCStr(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, new_sc);
    if (jsIsObj(new_sc)) {
        if (getPropInt(ctx, new_sc, "nodeType", 0) == 3 && getNodeTextLen(ctx, new_sc) == 0) {
            const p = getPropCStr(ctx, new_sc, "parentNode");
            defer JS_FreeValue(ctx, p);
            if (jsIsObj(p)) {
                const idx = delGetIndexInParent(ctx, new_sc, p);
                delRemoveChild(ctx, p, new_sc);
                setRangeEndpoints(ctx, range, p, idx, p, idx);
                delPruneEmptyInlineAncestors(ctx, range, p, host);
            }
        } else {
            delPruneEmptyInlineAncestors(ctx, range, new_sc, host);
        }
    }
    // Prune empty inline formatting siblings immediately adjacent to the collapsed deletion point
    {
        const ps_sc = getPropCStr(ctx, range, "startContainer");
        let ps_off = getPropInt(ctx, range, "startOffset", 0);
        if (jsIsObj(ps_sc) && getPropInt(ctx, ps_sc, "nodeType", 0) == 1) {
            let changed = false;
            let guard_f: usize = 0;
            while (guard_f < 16) : (guard_f += 1) {
                const ch = delGetChildAt(ctx, ps_sc, ps_off);
                if (!jsIsObj(ch)) {
                    JS_FreeValue(ctx, ch);
                    break;
                }
                let is_emp_fmt = false;
                if (getPropInt(ctx, ch, "nodeType", 0) == 1 && delGetChildCount(ctx, ch) == 0 && !isBlockNodeForEditing(ctx, ch)) {
                    const ctag_f = getNodeTagLower(ctx, ch, alloc);
                    is_emp_fmt = ipIsInlineFormatWrapTag(ctag_f);
                    if (ctag_f.len > 0) alloc.free(ctag_f);
                }
                if (!is_emp_fmt) {
                    JS_FreeValue(ctx, ch);
                    break;
                }
                delRemoveChild(ctx, ps_sc, ch);
                JS_FreeValue(ctx, ch);
                changed = true;
            }
            let guard_b: usize = 0;
            while (ps_off > 0 && guard_b < 16) : (guard_b += 1) {
                const ch = delGetChildAt(ctx, ps_sc, ps_off - 1);
                if (!jsIsObj(ch)) {
                    JS_FreeValue(ctx, ch);
                    break;
                }
                let is_emp_fmt = false;
                if (getPropInt(ctx, ch, "nodeType", 0) == 1 && delGetChildCount(ctx, ch) == 0 && !isBlockNodeForEditing(ctx, ch)) {
                    const ctag_b = getNodeTagLower(ctx, ch, alloc);
                    is_emp_fmt = ipIsInlineFormatWrapTag(ctag_b);
                    if (ctag_b.len > 0) alloc.free(ctag_b);
                }
                if (!is_emp_fmt) {
                    JS_FreeValue(ctx, ch);
                    break;
                }
                delRemoveChild(ctx, ps_sc, ch);
                JS_FreeValue(ctx, ch);
                ps_off -= 1;
                changed = true;
            }
            if (changed) {
                setRangeEndpoints(ctx, range, ps_sc, ps_off, ps_sc, ps_off);
            }
        }
        JS_FreeValue(ctx, ps_sc);
    }
    // Bottom-up prune any empty inline formatting elements remaining in the affected block(s)
    {
        const p_root1 = if (jsIsObj(start_block)) start_block else host;
        if (jsIsObj(p_root1)) {
            pruneEmptyInlineSubtree(ctx, range, p_root1, jsNull(), alloc);
        }
        if (jsIsObj(end_block) && (!jsIsObj(p_root1) || !jsStrictEq(end_block, p_root1))) {
            pruneEmptyInlineSubtree(ctx, range, end_block, jsNull(), alloc);
        }
    }

    if (jsIsObj(start_block) && jsIsObj(end_block) && !jsStrictEq(start_block, end_block)) {
        const sp = getPropCStr(ctx, start_block, "parentNode");
        const ep = getPropCStr(ctx, end_block, "parentNode");
        const can_merge = jsIsObj(sp) && jsIsObj(ep) &&
            !delIsAncestorOrSelf(ctx, start_block, end_block) &&
            !delIsAncestorOrSelf(ctx, end_block, start_block) &&
            !delIsTableBoundaryElem(ctx, start_block, alloc) &&
            !delIsTableBoundaryElem(ctx, end_block, alloc) &&
            isNodeEditable(ctx, start_block) && isNodeEditable(ctx, end_block) &&
            (!jsIsObj(host) || (delIsAncestorOrSelf(ctx, host, start_block) && delIsAncestorOrSelf(ctx, host, end_block)));
        JS_FreeValue(ctx, sp);
        JS_FreeValue(ctx, ep);
        if (can_merge) {
            delMergeBlocks(ctx, range, start_block, end_block, host, alloc);
        }
    }
    // If deleting emptied an editing host or td/th, insert placeholder <br> so insertParagraph produces two lines
    const after_sc = getPropCStr(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, after_sc);
    if (jsIsObj(after_sc) && getPropInt(ctx, after_sc, "nodeType", 0) == 1) {
        const atag = getNodeTagLower(ctx, after_sc, alloc);
        const is_host_or_cell = jsStrictEq(after_sc, host) || std.mem.eql(u8, atag, "td") || std.mem.eql(u8, atag, "th");
        if (atag.len > 0) alloc.free(atag);
        if (is_host_or_cell && delGetChildCount(ctx, after_sc) == 0) {
            const br = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br)) {
                delAppendChild(ctx, after_sc, br);
                JS_FreeValue(ctx, br);
            }
            setRangeEndpoints(ctx, range, after_sc, 0, after_sc, 0);
        }
    }
}

fn ipHasDescendantAfterInSubtree(ctx: *JSContext, node: JSValue, root: JSValue): bool {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, root) && g < 64) : (g += 1) {
        const ns = getPropCStr(ctx, cur, "nextSibling");
        if (jsIsObj(ns)) {
            JS_FreeValue(ctx, ns);
            JS_FreeValue(ctx, cur);
            return true;
        }
        JS_FreeValue(ctx, ns);
        const p = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn ipIsNewLineRangeEndOfLine(ctx: *JSContext, start_n: JSValue, start_o: i32, container: JSValue, alloc: std.mem.Allocator): bool {
    if (jsStrictEq(start_n, container)) {
        const cnt = delGetChildCount(ctx, container);
        if (start_o >= cnt) return true;
        if (start_o + 1 == cnt) {
            const ch = delGetChildAt(ctx, container, start_o);
            const is_br = delIsBrNode(ctx, ch, alloc);
            JS_FreeValue(ctx, ch);
            return is_br;
        }
        return false;
    }
    // Check if there is any non-br content after (start_n, start_o) inside container
    let cur = JS_DupValue(ctx, start_n);
    let cur_o = start_o;
    let br_count: usize = 0;
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        const cnt = delGetChildCount(ctx, cur);
        let idx = cur_o;
        while (idx < cnt) : (idx += 1) {
            const ch = delGetChildAt(ctx, cur, idx);
            if (delIsBrNode(ctx, ch, alloc)) {
                br_count += 1;
                JS_FreeValue(ctx, ch);
                if (br_count > 1) {
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            } else {
                JS_FreeValue(ctx, ch);
                JS_FreeValue(ctx, cur);
                return false;
            }
        }
        if (jsStrictEq(cur, container)) break;
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const pidx = delGetIndexInParent(ctx, cur, p);
        JS_FreeValue(ctx, cur);
        cur = p;
        cur_o = pidx + 1;
    }
    JS_FreeValue(ctx, cur);
    return true;
}

fn ipSplitParentAroundContainer(ctx: *JSContext, container: JSValue) {
    const parent = getPropCStr(ctx, container, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsIsObj(parent) || getPropInt(ctx, parent, "nodeType", 0) != 1) return;
    const gp = getPropCStr(ctx, parent, "parentNode");
    defer JS_FreeValue(ctx, gp);
    if (!jsIsObj(gp)) return;

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, parent, &kids);
    const idx = findDirectChildIndexForJustify(ctx, parent, kids.items, container);
    if (idx < 0) return;
    const uidx: usize = @intCast(idx);

    if (uidx == 0) {
        fbInsertBefore(ctx, gp, container, parent);
    } else {
        const p_next = getPropCStr(ctx, parent, "nextSibling");
        defer JS_FreeValue(ctx, p_next);
        fbInsertBefore(ctx, gp, container, p_next);
        if (uidx + 1 < kids.items.len) {
            const tail_p = rfCloneShallowWithoutId(ctx, parent);
            if (jsIsObj(tail_p)) {
                let t: usize = uidx + 1;
                while (t < kids.items.len) : (t += 1) {
                    delAppendChild(ctx, tail_p, kids.items[t]);
                }
                fbInsertBefore(ctx, gp, tail_p, p_next);
                JS_FreeValue(ctx, tail_p);
            }
        }
    }

    const rem_fc = getPropCStr(ctx, parent, "firstChild");
    const empty_p = !jsIsObj(rem_fc);
    JS_FreeValue(ctx, rem_fc);
    if (empty_p) delRemoveChild(ctx, gp, parent);
}

fn ipIsInlineFormatWrapTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") || std.mem.eql(u8, tag, "font") ||
        std.mem.eql(u8, tag, "span");
}

fn ipBuildEmptyLineWithInlineChain(
    ctx: *JSContext,
    doc: JSValue,
    ce_fn: JSValue,
    target_container: JSValue,
    inline_chain: []const JSValue,
    alloc: std.mem.Allocator,
): JSValue {
    let cur = JS_DupValue(ctx, target_container);
    let i: usize = 0;
    while (i < inline_chain.len) : (i += 1) {
        const src = inline_chain[i];
        const tag = getNodeTagLower(ctx, src, alloc);
        if (tag.len == 0) continue;
        const clone_el = fbCreateElem(ctx, doc, ce_fn, tag);
        alloc.free(tag);
        if (!jsIsObj(clone_el)) break;
        ipCopyAttributesWithoutId(ctx, src, clone_el, alloc);
        delAppendChild(ctx, cur, clone_el);
        JS_FreeValue(ctx, cur);
        cur = clone_el;
    }
    const br = lbCreateBr(ctx, doc, ce_fn);
    if (jsIsObj(br)) {
        delAppendChild(ctx, cur, br);
        JS_FreeValue(ctx, br);
    }
    return cur;
}

fn performInsertParagraph(ctx: *JSContext, doc: JSValue, range: JSValue, default_sep_in: []const u8, alloc: std.mem.Allocator): bool {
    const default_sep: []const u8 = if (std.mem.eql(u8, default_sep_in, "p")) "p" else "div";
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return true;

    const sc_init = getPropCStr(ctx, range, "startContainer");
    const host_init = getEditingHost(ctx, sc_init);
    JS_FreeValue(ctx, sc_init);
    defer JS_FreeValue(ctx, host_init);
    if (!jsIsObj(host_init)) return true;

    // 1. Delete the selection
    ipDeleteSelection(ctx, doc, range, host_init, ce_fn, alloc);

    // 2. Check active range start node is editable or editing host
    let node = getPropCStr(ctx, range, "startContainer");
    let offset = getPropInt(ctx, range, "startOffset", 0);
    if (!jsIsObj(node) || !isNodeEditable(ctx, node)) {
        JS_FreeValue(ctx, node);
        return true;
    }
    const host = getEditingHost(ctx, node);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) {
        JS_FreeValue(ctx, node);
        return true;
    }

    // 3. Split Text node if offset is strictly inside, then normalize (node, offset) to Element
    const nt0 = getPropInt(ctx, node, "nodeType", 0);
    if (nt0 == 3) {
        const tlen = getNodeTextLen(ctx, node);
        if (offset > 0 && offset < tlen) {
            const st_fn = getPropCStr(ctx, node, "splitText");
            if (JS_IsFunction(ctx, st_fn)) {
                let sa: [1]JSValue = [jsInt(offset)];
                const sr = unsafe { JS_Call(ctx, st_fn, node, 1, @ptrCast(&sa[0])) };
                if (jsIsException(sr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, st_fn);
        }
        const cur_len = getNodeTextLen(ctx, node);
        const p = getPropCStr(ctx, node, "parentNode");
        if (jsIsObj(p)) {
            const nidx = delGetIndexInParent(ctx, node, p);
            if (offset >= cur_len) {
                offset = 1 + nidx;
            } else {
                offset = nidx;
            }
            JS_FreeValue(ctx, node);
            node = p;
        } else {
            JS_FreeValue(ctx, p);
        }
    } else if (nt0 == 8) {
        const p = getPropCStr(ctx, node, "parentNode");
        if (jsIsObj(p)) {
            offset = delGetIndexInParent(ctx, node, p);
            JS_FreeValue(ctx, node);
            node = p;
        } else {
            JS_FreeValue(ctx, p);
        }
    }
    defer JS_FreeValue(ctx, node);

    setRangeEndpoints(ctx, range, node, offset, node, offset);

    // 4. Find container (editable single-line container strictly inside host)
    let container = JS_DupValue(ctx, node);
    defer JS_FreeValue(ctx, container);
    {
        let g: usize = 0;
        while (!ipIsSingleLineContainerNode(ctx, container, alloc) && !jsStrictEq(container, host) && g < 64) : (g += 1) {
            const p = getPropCStr(ctx, container, "parentNode");
            if (!jsIsObj(p) || !isNodeEditable(ctx, p)) {
                JS_FreeValue(ctx, p);
                break;
            }
            if (jsStrictEq(p, host)) {
                JS_FreeValue(ctx, p);
                break;
            }
            JS_FreeValue(ctx, container);
            container = p;
        }
    }

    // If container is editable p/div inside host, check for outer dd/dt/li ancestor in same host
    if (!jsStrictEq(container, host) && ipIsSingleLineContainerNode(ctx, container, alloc)) {
        const ctag0 = getNodeTagLower(ctx, container, alloc);
        const is_p_div = std.mem.eql(u8, ctag0, "p") || std.mem.eql(u8, ctag0, "div");
        if (ctag0.len > 0) alloc.free(ctag0);
        if (is_p_div) {
            let outer = JS_DupValue(ctx, container);
            let g: usize = 0;
            while (!jsStrictEq(outer, host) && g < 64) : (g += 1) {
                const otag = getNodeTagLower(ctx, outer, alloc);
                const is_item = std.mem.eql(u8, otag, "dd") || std.mem.eql(u8, otag, "dt") || std.mem.eql(u8, otag, "li");
                if (otag.len > 0) alloc.free(otag);
                if (is_item) {
                    JS_FreeValue(ctx, container);
                    container = JS_DupValue(ctx, outer);
                    break;
                }
                const op = getPropCStr(ctx, outer, "parentNode");
                if (!jsIsObj(op) || !isNodeEditable(ctx, op) || jsStrictEq(op, host)) {
                    JS_FreeValue(ctx, op);
                    break;
                }
                JS_FreeValue(ctx, outer);
                outer = op;
            }
            JS_FreeValue(ctx, outer);
        }
    }

    // 5. If container is NOT an editable single-line container strictly inside host, wrap inline run in default_sep
    if (jsStrictEq(container, host) || !isNodeEditable(ctx, container) || !ipIsSingleLineContainerNode(ctx, container, alloc)) {
        // Find nearest block/host parent of node
        let blk_parent = JS_DupValue(ctx, node);
        let child_anchor = jsNull();
        {
            let g: usize = 0;
            while (!jsStrictEq(blk_parent, host) && ipIsAllowedChildOfP(ctx, blk_parent, alloc) && g < 64) : (g += 1) {
                const p = getPropCStr(ctx, blk_parent, "parentNode");
                if (!jsIsObj(p)) {
                    JS_FreeValue(ctx, p);
                    break;
                }
                JS_FreeValue(ctx, child_anchor);
                child_anchor = blk_parent;
                blk_parent = p;
            }
        }
        defer JS_FreeValue(ctx, blk_parent);
        defer JS_FreeValue(ctx, child_anchor);

        let bkids = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &bkids);
        collectNodeChildren(ctx, blk_parent, &bkids);

        let anchor_idx: i32 = -1;
        if (jsIsObj(child_anchor)) {
            anchor_idx = findDirectChildIndexForJustify(ctx, blk_parent, bkids.items, child_anchor);
        } else if (jsStrictEq(blk_parent, node)) {
            if (bkids.items.len > 0) {
                if (offset >= 0 && offset < @as(i32, @intCast(bkids.items.len)) && ipIsAllowedChildOfP(ctx, bkids.items[@as(usize, @intCast(offset))], alloc)) {
                    anchor_idx = offset;
                } else if (offset > 0 && offset <= @as(i32, @intCast(bkids.items.len)) && ipIsAllowedChildOfP(ctx, bkids.items[@as(usize, @intCast(offset - 1))], alloc)) {
                    anchor_idx = offset - 1;
                }
            }
        }

        if (anchor_idx < 0) {
            if (!ipIsAllowedChildTagOfNode(ctx, default_sep, node, alloc)) {
                return true;
            }
            const nb = fbCreateElem(ctx, doc, ce_fn, default_sep);
            if (!jsIsObj(nb)) return true;
            defer JS_FreeValue(ctx, nb);
            const ref_ch = delGetChildAt(ctx, node, offset);
            fbInsertBefore(ctx, node, nb, ref_ch);
            JS_FreeValue(ctx, ref_ch);
            const br = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br)) {
                delAppendChild(ctx, nb, br);
                JS_FreeValue(ctx, br);
            }
            setRangeEndpoints(ctx, range, nb, 0, nb, 0);
            return true;
        }

        // Expand contiguous allowed-child-of-p run around anchor_idx
        let run_lo: usize = @intCast(anchor_idx);
        let run_hi: usize = @intCast(anchor_idx);
        while (run_lo > 0 && ipIsAllowedChildOfP(ctx, bkids.items[run_lo - 1], alloc)) {
            run_lo -= 1;
        }
        while (run_hi + 1 < bkids.items.len && ipIsAllowedChildOfP(ctx, bkids.items[run_hi + 1], alloc)) {
            run_hi += 1;
        }

        const wrap_el = fbCreateElem(ctx, doc, ce_fn, default_sep);
        if (!jsIsObj(wrap_el)) return true;
        fbInsertBefore(ctx, blk_parent, wrap_el, bkids.items[run_lo]);
        let wi: usize = run_lo;
        while (wi <= run_hi) : (wi += 1) {
            delAppendChild(ctx, wrap_el, bkids.items[wi]);
        }
        if (jsStrictEq(node, blk_parent)) {
            JS_FreeValue(ctx, node);
            node = JS_DupValue(ctx, wrap_el);
            offset = offset - @as(i32, @intCast(run_lo));
            if (offset < 0) offset = 0;
            const wcnt = delGetChildCount(ctx, wrap_el);
            if (offset > wcnt) offset = wcnt;
            setRangeEndpoints(ctx, range, node, offset, node, offset);
        }
        JS_FreeValue(ctx, container);
        container = wrap_el;
    }

    const ctag = getNodeTagLower(ctx, container, alloc);
    defer if (ctag.len > 0) alloc.free(ctag);

    // 6. If container is address, listing, or pre: insert <br>
    if (std.mem.eql(u8, ctag, "address") || std.mem.eql(u8, ctag, "listing") || std.mem.eql(u8, ctag, "pre")) {
        const br1 = lbCreateBr(ctx, doc, ce_fn);
        if (jsIsObj(br1)) {
            const ref1 = delGetChildAt(ctx, node, offset);
            fbInsertBefore(ctx, node, br1, ref1);
            JS_FreeValue(ctx, ref1);
            setRangeEndpoints(ctx, range, node, offset + 1, node, offset + 1);
            let prev_ends_nl = false;
            if ((std.mem.eql(u8, ctag, "pre") || std.mem.eql(u8, ctag, "listing")) && offset > 0) {
                const prev_ch = delGetChildAt(ctx, node, offset - 1);
                if (jsIsObj(prev_ch) && getPropInt(ctx, prev_ch, "nodeType", 0) == 3) {
                    const pdv = getPropCStr(ctx, prev_ch, "data");
                    if (!jsIsUndefined(pdv) && !jsIsNull(pdv)) {
                        if (ps := valueToSlice(ctx, pdv, alloc)) {
                            if (ps.len > 0 && ps[ps.len - 1] == '\n') prev_ends_nl = true;
                            alloc.free(ps);
                        }
                    }
                    JS_FreeValue(ctx, pdv);
                }
                JS_FreeValue(ctx, prev_ch);
            }
            if (!prev_ends_nl && !ipHasDescendantAfterInSubtree(ctx, br1, container)) {
                const br2 = lbCreateBr(ctx, doc, ce_fn);
                if (jsIsObj(br2)) {
                    const ref2 = delGetChildAt(ctx, node, offset + 1);
                    fbInsertBefore(ctx, node, br2, ref2);
                    JS_FreeValue(ctx, ref2);
                    JS_FreeValue(ctx, br2);
                }
                setRangeEndpoints(ctx, range, node, offset + 1, node, offset + 1);
            }
            JS_FreeValue(ctx, br1);
        }
        return true;
    }

    // 7. If container is li, dt, or dd and is empty or has a single <br> child: break out of list
    if (std.mem.eql(u8, ctag, "li") || std.mem.eql(u8, ctag, "dt") || std.mem.eql(u8, ctag, "dd")) {
        const ccnt = delGetChildCount(ctx, container);
        let is_empty_item = (ccnt == 0);
        if (!is_empty_item && ccnt == 1) {
            const fc = delGetChildAt(ctx, container, 0);
            is_empty_item = delIsBrNode(ctx, fc, alloc);
            JS_FreeValue(ctx, fc);
        }
        if (is_empty_item) {
            const cp_host_chk = getPropCStr(ctx, container, "parentNode");
            const parent_is_host = !jsIsObj(cp_host_chk) || jsStrictEq(cp_host_chk, host) || !isNodeEditable(ctx, cp_host_chk) || nodeHasOwnContentEditableTrue(ctx, cp_host_chk, alloc);
            JS_FreeValue(ctx, cp_host_chk);
            if (parent_is_host) {
                if (delGetChildCount(ctx, container) == 0) {
                    const br_h = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br_h)) {
                        delAppendChild(ctx, container, br_h);
                        JS_FreeValue(ctx, br_h);
                    }
                }
                setRangeEndpoints(ctx, range, container, 0, container, 0);
                return true;
            }
            ipSplitParentAroundContainer(ctx, container);
            if (std.mem.eql(u8, ctag, "dt") || std.mem.eql(u8, ctag, "dd")) {
                let sg: usize = 0;
                while (sg < 32) : (sg += 1) {
                    const np = getPropCStr(ctx, container, "parentNode");
                    if (!jsIsObj(np) || jsStrictEq(np, host) || !isNodeEditable(ctx, np) || getPropInt(ctx, np, "nodeType", 0) != 1) {
                        JS_FreeValue(ctx, np);
                        break;
                    }
                    const npt = getNodeTagLower(ctx, np, alloc);
                    const np_is_dt_dd = std.mem.eql(u8, npt, "dt") || std.mem.eql(u8, npt, "dd");
                    if (npt.len > 0) alloc.free(npt);
                    if (!np_is_dt_dd) {
                        JS_FreeValue(ctx, np);
                        break;
                    }
                    const gp = getPropCStr(ctx, np, "parentNode");
                    let gp_is_dl = false;
                    if (jsIsObj(gp) && isNodeEditable(ctx, gp) && getPropInt(ctx, gp, "nodeType", 0) == 1) {
                        const gpt = getNodeTagLower(ctx, gp, alloc);
                        gp_is_dl = std.mem.eql(u8, gpt, "dl");
                        if (gpt.len > 0) alloc.free(gpt);
                    }
                    JS_FreeValue(ctx, gp);
                    JS_FreeValue(ctx, np);
                    if (!gp_is_dl) break;
                    ipSplitParentAroundContainer(ctx, container);
                }
            }
            if (delGetChildCount(ctx, container) == 0) {
                const br = lbCreateBr(ctx, doc, ce_fn);
                if (jsIsObj(br)) {
                    delAppendChild(ctx, container, br);
                    JS_FreeValue(ctx, br);
                }
            }
            const new_p = getPropCStr(ctx, container, "parentNode");
            let new_p_is_list = false;
            let new_p_is_dl = false;
            if (jsIsObj(new_p) && getPropInt(ctx, new_p, "nodeType", 0) == 1) {
                const npt = getNodeTagLower(ctx, new_p, alloc);
                new_p_is_list = std.mem.eql(u8, npt, "ol") || std.mem.eql(u8, npt, "ul");
                new_p_is_dl = std.mem.eql(u8, npt, "dl");
                if (npt.len > 0) alloc.free(npt);
            }
            JS_FreeValue(ctx, new_p);

            if ((std.mem.eql(u8, ctag, "li") && !new_p_is_list) ||
                ((std.mem.eql(u8, ctag, "dt") || std.mem.eql(u8, ctag, "dd")) && !new_p_is_dl))
            {
                const replaced = ipReplaceTagKeepAttrs(ctx, doc, ce_fn, container, default_sep, alloc);
                JS_FreeValue(ctx, container);
                container = replaced;
            }
            setRangeEndpoints(ctx, range, container, 0, container, 0);
            return true;
        }
    }

    // 8. Split container using newLineRange
    // Record outermost formatting inline element chain (stopping at non-formatting tags like <a>)
    let ip_inline_chain = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &ip_inline_chain);
    if (!jsStrictEq(node, container)) {
        let rev_chain = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &rev_chain);
        let anc = JS_DupValue(ctx, node);
        let ag: usize = 0;
        while (jsIsObj(anc) && !jsStrictEq(anc, container) && ag < 32) : (ag += 1) {
            if (getPropInt(ctx, anc, "nodeType", 0) == 1) {
                rev_chain.append(alloc, JS_DupValue(ctx, anc)) catch {};
            }
            const ap = getPropCStr(ctx, anc, "parentNode");
            JS_FreeValue(ctx, anc);
            anc = ap;
        }
        JS_FreeValue(ctx, anc);
        let ri: usize = rev_chain.items.len;
        while (ri > 0) {
            ri -= 1;
            const elem = rev_chain.items[ri];
            const etag = getNodeTagLower(ctx, elem, alloc);
            const is_fmt = ipIsInlineFormatWrapTag(etag);
            if (etag.len > 0) alloc.free(etag);
            if (!is_fmt) break;
            ip_inline_chain.append(alloc, JS_DupValue(ctx, elem)) catch {};
        }
    }

    let nl_start = JS_DupValue(ctx, node);
    let nl_off = offset;
    {
        let g: usize = 0;
        while (nl_off == 0 && !jsStrictEq(nl_start, container) && !ipIsProhibitedParagraphChildNode(ctx, nl_start, alloc) && g < 64) : (g += 1) {
            const p = getPropCStr(ctx, nl_start, "parentNode");
            if (!jsIsObj(p)) {
                JS_FreeValue(ctx, p);
                break;
            }
            nl_off = delGetIndexInParent(ctx, nl_start, p);
            JS_FreeValue(ctx, nl_start);
            nl_start = p;
        }
    }
    {
        let g: usize = 0;
        while (!jsStrictEq(nl_start, container) && !ipIsProhibitedParagraphChildNode(ctx, nl_start, alloc) && g < 64) : (g += 1) {
            const nlen = hrGetNodeLen(ctx, nl_start);
            if (nl_off != nlen) break;
            const p = getPropCStr(ctx, nl_start, "parentNode");
            if (!jsIsObj(p)) {
                JS_FreeValue(ctx, p);
                break;
            }
            nl_off = 1 + delGetIndexInParent(ctx, nl_start, p);
            JS_FreeValue(ctx, nl_start);
            nl_start = p;
        }
    }
    defer JS_FreeValue(ctx, nl_start);

    const end_of_line = ipIsNewLineRangeEndOfLine(ctx, nl_start, nl_off, container, alloc);
    let new_tag: []const u8 = ctag;
    if (ipIsHeadingTag(ctag) && end_of_line) {
        new_tag = default_sep;
    } else if (std.mem.eql(u8, ctag, "dt") && end_of_line) {
        new_tag = "dd";
    } else if (std.mem.eql(u8, ctag, "dd") && end_of_line) {
        new_tag = "dt";
    }

    let new_container = fbCreateElem(ctx, doc, ce_fn, new_tag);
    if (!jsIsObj(new_container)) return true;
    defer JS_FreeValue(ctx, new_container);
    ipCopyAttributesWithoutId(ctx, container, new_container, alloc);

    const c_parent = getPropCStr(ctx, container, "parentNode");
    const c_next = getPropCStr(ctx, container, "nextSibling");
    if (jsIsObj(c_parent)) {
        fbInsertBefore(ctx, c_parent, new_container, c_next);
    }
    JS_FreeValue(ctx, c_parent);
    JS_FreeValue(ctx, c_next);

    // Extract contents from (nl_start, nl_off) to (container, container.childNodes.length)
    const cr_fn = getPropCStr(ctx, doc, "createRange");
    defer JS_FreeValue(ctx, cr_fn);
    if (JS_IsFunction(ctx, cr_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const nl_range = unsafe { JS_Call(ctx, cr_fn, doc, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(nl_range)) {
            * = JS_GetException(ctx);
        } else if (jsIsObj(nl_range)) {
            defer JS_FreeValue(ctx, nl_range);
            const c_end_len = delGetChildCount(ctx, container);
            setRangeEndpoints(ctx, nl_range, nl_start, nl_off, container, c_end_len);
            const ext_fn = getPropCStr(ctx, nl_range, "extractContents");
            if (JS_IsFunction(ctx, ext_fn)) {
                let d2: [1]JSValue = [jsUndefined()];
                const frag = unsafe { JS_Call(ctx, ext_fn, nl_range, 0, @ptrCast(&d2[0])) };
                if (jsIsException(frag)) {
                    * = JS_GetException(ctx);
                } else if (jsIsObj(frag)) {
                    ipStripDuplicateIdsInFrag(ctx, frag, container, alloc, 0);
                    delAppendChild(ctx, new_container, frag);
                    JS_FreeValue(ctx, frag);
                } else {
                    JS_FreeValue(ctx, frag);
                }
            }
            JS_FreeValue(ctx, ext_fn);
        } else {
            JS_FreeValue(ctx, nl_range);
        }
    }

    // Descend into trailing prohibited paragraph child if present
    {
        let g: usize = 0;
        while (g < 32) : (g += 1) {
            const lc = getPropCStr(ctx, container, "lastChild");
            if (!ipIsProhibitedParagraphChildNode(ctx, lc, alloc)) {
                JS_FreeValue(ctx, lc);
                break;
            }
            JS_FreeValue(ctx, container);
            container = lc;
        }
    }
    {
        let g: usize = 0;
        while (g < 32) : (g += 1) {
            const lc = getPropCStr(ctx, new_container, "lastChild");
            if (!ipIsProhibitedParagraphChildNode(ctx, lc, alloc)) {
                JS_FreeValue(ctx, lc);
                break;
            }
            JS_FreeValue(ctx, new_container);
            new_container = lc;
        }
    }

    if (!ipContainerHasVisibleChild(ctx, container, alloc)) {
        if (ip_inline_chain.items.len > 0) {
            const inner_c = ipBuildEmptyLineWithInlineChain(ctx, doc, ce_fn, container, ip_inline_chain.items, alloc);
            JS_FreeValue(ctx, inner_c);
        } else {
            const br = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br)) {
                delAppendChild(ctx, container, br);
                JS_FreeValue(ctx, br);
            }
        }
    }
    let caret_container = JS_DupValue(ctx, new_container);
    defer JS_FreeValue(ctx, caret_container);
    if (!ipContainerHasVisibleChild(ctx, new_container, alloc)) {
        if (ip_inline_chain.items.len > 0) {
            const inner_nc = ipBuildEmptyLineWithInlineChain(ctx, doc, ce_fn, new_container, ip_inline_chain.items, alloc);
            JS_FreeValue(ctx, caret_container);
            caret_container = inner_nc;
        } else {
            const br = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br)) {
                delAppendChild(ctx, new_container, br);
                JS_FreeValue(ctx, br);
            }
        }
    }

    setRangeEndpoints(ctx, range, caret_container, 0, caret_container, 0);
    return true;
}

fn itSplitParagraphAtRange(ctx: *JSContext, doc: JSValue, range: JSValue, default_sep: []const u8, alloc: std.mem.Allocator) {
    * = performInsertParagraph(ctx, doc, range, default_sep, alloc);
}

fn itExtractSpanColorFromNode(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let cur = JS_DupValue(ctx, node);
    let depth: usize = 0;
    while (jsIsObj(cur) && depth < 32) : (depth += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            if (isBlockNodeForEditing(ctx, cur)) break;
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_span = std.mem.eql(u8, tag, "span");
            if (tag.len > 0) alloc.free(tag);
            if (is_span) {
                if (col := extractStyleAttrPropLower(ctx, cur, "color", alloc)) {
                    JS_FreeValue(ctx, cur);
                    return col;
                }
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return null;
}

fn itExtractSpanColorAtRangeStart(ctx: *JSContext, sc: JSValue, so: i32, host: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (!jsIsObj(sc)) return null;
    const nt = getPropInt(ctx, sc, "nodeType", 0);
    if (nt == 3) {
        return itExtractSpanColorFromNode(ctx, sc, host, alloc);
    }
    if (nt == 1) {
        const ch = delGetChildAt(ctx, sc, so);
        if (jsIsObj(ch)) {
            const res = itExtractSpanColorFromNode(ctx, ch, host, alloc);
            JS_FreeValue(ctx, ch);
            return res;
        }
        JS_FreeValue(ctx, ch);
    }
    return null;
}

fn performInsertText(ctx: *JSContext, doc: JSValue, range: JSValue, text_val: []const u8, st: JSValue, style_with_css: bool, default_sep: []const u8): bool {
    const alloc = std.heap.c_allocator;
    syncOverridesWithRange(ctx, st, range);
    const sc0 = getPropCStr(ctx, range, "startContainer");
    const ec0 = getPropCStr(ctx, range, "endContainer");
    const so0 = getPropInt(ctx, range, "startOffset", 0);
    const eo0 = getPropInt(ctx, range, "endOffset", 0);
    const non_collapsed = !jsStrictEq(sc0, ec0) || so0 != eo0;
    let saved_fg: ([]u8)? = null;
    defer if (saved_fg != null) alloc.free(saved_fg.?);
    if (non_collapsed) {
        const pt_host0 = getEditingHost(ctx, sc0);
        const pt_sb = delFindEnclosingBlock(ctx, sc0, pt_host0);
        const pt_eb = delFindEnclosingBlock(ctx, ec0, pt_host0);
        if (text_val.len > 0) {
            saved_fg = itExtractSpanColorAtRangeStart(ctx, sc0, so0, pt_host0, alloc);
        }
        JS_FreeValue(ctx, sc0);
        JS_FreeValue(ctx, ec0);
        callRangeDeleteContents(ctx, range);
        const pt_sc = getPropCStr(ctx, range, "startContainer");
        const pt_host = getEditingHost(ctx, pt_sc);
        const pt_block = delFindEnclosingBlock(ctx, pt_sc, pt_host);
        const prune_root = if (jsIsObj(pt_block)) pt_block else pt_host;
        if (jsIsObj(prune_root)) {
            pruneEmptyInlineSubtree(ctx, range, prune_root, pt_sc, alloc);
        }
        if (saved_fg != null) {
            const pt_sc_after = getPropCStr(ctx, range, "startContainer");
            if (existing_col := itExtractSpanColorFromNode(ctx, pt_sc_after, pt_host, alloc)) {
                alloc.free(existing_col);
                alloc.free(saved_fg.?);
                saved_fg = null;
            }
            JS_FreeValue(ctx, pt_sc_after);
        }
        JS_FreeValue(ctx, pt_block);
        JS_FreeValue(ctx, pt_host);
        JS_FreeValue(ctx, pt_sc);
        if (jsIsObj(pt_sb) && jsIsObj(pt_eb) && !jsStrictEq(pt_sb, pt_eb)) {
            const sp = getPropCStr(ctx, pt_sb, "parentNode");
            const ep = getPropCStr(ctx, pt_eb, "parentNode");
            const can_merge = jsIsObj(sp) && jsIsObj(ep) &&
                !delIsAncestorOrSelf(ctx, pt_sb, pt_eb) &&
                !delIsAncestorOrSelf(ctx, pt_eb, pt_sb) &&
                !delIsTableBoundaryElem(ctx, pt_sb, alloc) &&
                !delIsTableBoundaryElem(ctx, pt_eb, alloc) &&
                isNodeEditable(ctx, pt_sb) && isNodeEditable(ctx, pt_eb) &&
                (!jsIsObj(pt_host0) || (delIsAncestorOrSelf(ctx, pt_host0, pt_sb) && delIsAncestorOrSelf(ctx, pt_host0, pt_eb)));
            JS_FreeValue(ctx, sp);
            JS_FreeValue(ctx, ep);
            if (can_merge) {
                delMergeBlocks(ctx, range, pt_sb, pt_eb, pt_host0, alloc);
            }
        }
        JS_FreeValue(ctx, pt_sb);
        JS_FreeValue(ctx, pt_eb);
        JS_FreeValue(ctx, pt_host0);
    } else {
        JS_FreeValue(ctx, sc0);
        JS_FreeValue(ctx, ec0);
    }

    // Handle '\n' in normal/nowrap white-space by splitting into paragraphs
    if (std.mem.indexOfScalar(u8, text_val, '\n') != null) {
        const sc_nl = getPropCStr(ctx, range, "startContainer");
        const ws_nl = lbGetWhiteSpaceMode(ctx, sc_nl, alloc);
        JS_FreeValue(ctx, sc_nl);
        if (ws_nl == 0) {
            let pos: usize = 0;
            while (pos <= text_val.len) {
                const nl_opt = std.mem.indexOfScalarPos(u8, text_val, pos, '\n');
                let seg_end: usize = text_val.len;
                if (nl_i := nl_opt) {
                    seg_end = nl_i;
                }
                if (seg_end > pos) {
                    * = performInsertText(ctx, doc, range, text_val[pos..seg_end], st, style_with_css, default_sep);
                }
                if (nl_opt == null) break;
                itSplitParagraphAtRange(ctx, doc, range, default_sep, alloc);
                pos = seg_end + 1;
            }
            return true;
        }
    }

    const ov_fn = getValueOverrideSlice(ctx, st, "fontname", alloc);
    const ov_fs = getValueOverrideSlice(ctx, st, "fontsize", alloc);
    const ov_fg = getValueOverrideSlice(ctx, st, "forecolor", alloc);
    const ov_bg = getValueOverrideSlice(ctx, st, "backcolor", alloc);
    defer if (ov_fn != null) alloc.free(ov_fn.?);
    defer if (ov_fs != null) alloc.free(ov_fs.?);
    defer if (ov_fg != null) alloc.free(ov_fg.?);
    defer if (ov_bg != null) alloc.free(ov_bg.?);
    const has_bool_overrides = hasAnyBoolStyleOverride(ctx, st);
    const has_overrides = ov_fn != null || ov_fs != null || ov_fg != null || ov_bg != null || has_bool_overrides || saved_fg != null;

    // If range is in an Element, remove empty-block placeholder <br> or step into adjacent Text node
    {
        const sc_pre = getPropCStr(ctx, range, "startContainer");
        const so_pre = getPropInt(ctx, range, "startOffset", 0);
        if (jsIsObj(sc_pre) && getPropInt(ctx, sc_pre, "nodeType", 0) == 1 && text_val.len > 0) {
            const cnt_pre = delGetChildCount(ctx, sc_pre);
            if (cnt_pre == 1 && so_pre == 0) {
                const only_ch = delGetChildAt(ctx, sc_pre, 0);
                if (jsIsObj(only_ch) && getPropInt(ctx, only_ch, "nodeType", 0) == 1) {
                    const tag_ch = getNodeTagLower(ctx, only_ch, alloc);
                    const is_br_ch = std.mem.eql(u8, tag_ch, "br");
                    if (tag_ch.len > 0) alloc.free(tag_ch);
                    if (is_br_ch) {
                        delRemoveChild(ctx, sc_pre, only_ch);
                    }
                }
                JS_FreeValue(ctx, only_ch);
            }
            if (!has_overrides) {
                if (so_pre > 0) {
                    const prev_ch = delGetChildAt(ctx, sc_pre, so_pre - 1);
                    if (jsIsObj(prev_ch) && getPropInt(ctx, prev_ch, "nodeType", 0) == 3 && isNodeEditable(ctx, prev_ch)) {
                        const plen = getNodeTextLen(ctx, prev_ch);
                        setRangeEndpoints(ctx, range, prev_ch, plen, prev_ch, plen);
                    }
                    JS_FreeValue(ctx, prev_ch);
                } else {
                    const next_ch = delGetChildAt(ctx, sc_pre, 0);
                    if (jsIsObj(next_ch) && getPropInt(ctx, next_ch, "nodeType", 0) == 3 && isNodeEditable(ctx, next_ch)) {
                        setRangeEndpoints(ctx, range, next_ch, 0, next_ch, 0);
                    }
                    JS_FreeValue(ctx, next_ch);
                }
            }
        }
        JS_FreeValue(ctx, sc_pre);
    }

    const sc = getPropCStr(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, sc);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const host_it = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host_it);
    const ws_it = lbGetWhiteSpaceMode(ctx, sc, alloc);

    if (getPropInt(ctx, sc, "nodeType", 0) == 3) {
        const data_v = getPropCStr(ctx, sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) alloc.free(full_s);
        const utf16_len = utf16LenOfUtf8(full_s);
        const c_so = if (so < 0) @as(i32, 0) else if (so > utf16_len) utf16_len else so;
        const u_so = utf16OffsetToUtf8Byte(full_s, c_so);

        if (has_overrides && text_val.len > 0) {
            const parent = getPropCStr(ctx, sc, "parentNode");
            const ct_fn = getPropCStr(ctx, doc, "createTextNode");
            const ins_fn = getPropCStr(ctx, parent, "insertBefore");
            const rem_fn = getPropCStr(ctx, parent, "removeChild");
            defer JS_FreeValue(ctx, parent);
            defer JS_FreeValue(ctx, ct_fn);
            defer JS_FreeValue(ctx, ins_fn);
            defer JS_FreeValue(ctx, rem_fn);
            if (jsIsObj(parent) && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                const before = full_s[0..u_so];
                const after = full_s[u_so..full_s.len];
                if (before.len > 0) {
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
                const tj = jsNewString(ctx, text_val);
                let ta: [1]JSValue = [tj];
                const tn = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&ta[0])) };
                JS_FreeValue(ctx, tj);
                if (!jsIsException(tn)) {
                    let ia2: [2]JSValue = [tn, sc];
                    const ir2 = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia2[0])) };
                    if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                    if (after.len > 0) {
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
                    if (ov_fn != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontname", ov_fn.?, style_with_css);
                    if (ov_fs != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontsize", ov_fs.?, style_with_css);
                    if (ov_fg != null) {
                        wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", ov_fg.?, style_with_css);
                    } else if (saved_fg != null) {
                        wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", saved_fg.?, true);
                    }
                    if (ov_bg != null) wrapNodeWithStyleOverride(ctx, doc, tn, "backcolor", ov_bg.?, style_with_css);
                    if (has_bool_overrides) applyBoolStyleOverridesToNode(ctx, doc, tn, st, style_with_css);
                    const end_off = utf16LenOfUtf8(text_val);
                    setRangeEndpoints(ctx, range, tn, end_off, tn, end_off);
                    JS_FreeValue(ctx, tn);
                    clearAllValueOverrides(ctx, st);
                    clearAllStyleOverrides(ctx, st);
                    return true;
                } else {
                    * = JS_GetException(ctx);
                }
            }
        }

        let buf = std.ArrayListUnmanaged(u8).empty;
        defer buf.deinit(alloc);
        buf.appendSlice(alloc, full_s[0..u_so]) catch return true;
        buf.appendSlice(alloc, text_val) catch return true;
        buf.appendSlice(alloc, full_s[u_so..full_s.len]) catch return true;
        let new_off = c_so + utf16LenOfUtf8(text_val);
        if ((ws_it == 0 || ws_it == 2) && itIsAllAsciiSpaces(text_val)) {
            new_off = itCanonicalizeInsertedSpace(ctx, sc, host_it, buf.items, u_so, u_so + text_val.len, alloc);
        } else {
            const after_ins = u_so + text_val.len;
            const need_left = (ws_it == 0 || ws_it == 2) && text_val.len > 0 && itHasTrailingSpaceOrNbsp(buf.items, u_so);
            const need_right = (ws_it == 0 || ws_it == 2) && text_val.len > 0 && itHasLeadingSpaceOrNbsp(buf.items, after_ins);
            if (need_left) {
                const left_end_off = itCanonicalizeInsertedSpace(ctx, sc, host_it, buf.items, u_so, u_so, alloc);
                new_off = left_end_off + utf16LenOfUtf8(text_val);
                if (need_right) {
                    const updated_v = getPropCStr(ctx, sc, "data");
                    if (!jsIsUndefined(updated_v)) {
                        if (updated_s := valueToSlice(ctx, updated_v, alloc)) {
                            const updated_after = utf16OffsetToUtf8Byte(updated_s, new_off);
                            if (itHasLeadingSpaceOrNbsp(updated_s, updated_after)) {
                                * = itCanonicalizeInsertedSpace(ctx, sc, host_it, updated_s, updated_after, updated_after, alloc);
                            }
                            alloc.free(updated_s);
                        }
                    }
                    JS_FreeValue(ctx, updated_v);
                }
            } else if (need_right) {
                * = itCanonicalizeInsertedSpace(ctx, sc, host_it, buf.items, after_ins, after_ins, alloc);
            } else {
                unsafe { * = JS_SetPropertyStr(ctx, sc, "data", jsNewString(ctx, buf.items)); }
            }
        }
        setRangeEndpoints(ctx, range, sc, new_off, sc, new_off);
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
            if ((ws_it == 0 || ws_it == 2) && itIsAllAsciiSpaces(text_val)) {
                const new_off = itCanonicalizeInsertedSpace(ctx, tn, host_it, text_val, 0, text_val.len, alloc);
                if (has_overrides) {
                    if (ov_fn != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontname", ov_fn.?, style_with_css);
                    if (ov_fs != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontsize", ov_fs.?, style_with_css);
                    if (ov_fg != null) {
                        wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", ov_fg.?, style_with_css);
                    } else if (saved_fg != null) {
                        wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", saved_fg.?, true);
                    }
                    if (ov_bg != null) wrapNodeWithStyleOverride(ctx, doc, tn, "backcolor", ov_bg.?, style_with_css);
                    if (has_bool_overrides) applyBoolStyleOverridesToNode(ctx, doc, tn, st, style_with_css);
                    clearAllValueOverrides(ctx, st);
                    clearAllStyleOverrides(ctx, st);
                }
                setRangeEndpoints(ctx, range, tn, new_off, tn, new_off);
                JS_FreeValue(ctx, tn);
                return true;
            }
            if (has_overrides && text_val.len > 0) {
                if (ov_fn != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontname", ov_fn.?, style_with_css);
                if (ov_fs != null) wrapNodeWithStyleOverride(ctx, doc, tn, "fontsize", ov_fs.?, style_with_css);
                if (ov_fg != null) {
                    wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", ov_fg.?, style_with_css);
                } else if (saved_fg != null) {
                    wrapNodeWithStyleOverride(ctx, doc, tn, "forecolor", saved_fg.?, true);
                }
                if (ov_bg != null) wrapNodeWithStyleOverride(ctx, doc, tn, "backcolor", ov_bg.?, style_with_css);
                if (has_bool_overrides) applyBoolStyleOverridesToNode(ctx, doc, tn, st, style_with_css);
                clearAllValueOverrides(ctx, st);
                clearAllStyleOverrides(ctx, st);
                const end_off_el = utf16LenOfUtf8(text_val);
                setRangeEndpoints(ctx, range, tn, end_off_el, tn, end_off_el);
                JS_FreeValue(ctx, tn);
                return true;
            }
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

fn imgFindOuterDirectChild(ctx: *JSContext, node: JSValue, host: JSValue): JSValue {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        if (jsStrictEq(p, host)) {
            JS_FreeValue(ctx, p);
            return cur;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn imgPruneEmptyAncestorsUpTo(ctx: *JSContext, start_node: JSValue, stop_host: JSValue) {
    let cur = JS_DupValue(ctx, start_node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, stop_host) && g < 64) : (g += 1) {
        if (delGetChildCount(ctx, cur) > 0) break;
        const p = getPropCStr(ctx, cur, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        delRemoveChild(ctx, p, cur);
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
}

fn imgRemoveEmptyTextChildren(ctx: *JSContext, elem: JSValue) {
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, elem, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        if (getPropInt(ctx, ch, "nodeType", 0) == 3 && getNodeTextLen(ctx, ch) == 0) {
            delRemoveChild(ctx, elem, ch);
        }
    }
}

fn performInsertImage(ctx: *JSContext, doc: JSValue, range: JSValue, src_s: []const u8, style_with_css: bool, alloc: std.mem.Allocator): bool {
    if (src_s.len == 0) return false;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    const sc0 = getPropCStr(ctx, range, "startContainer");
    const ec0 = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc0);
    defer JS_FreeValue(ctx, ec0);
    const so0 = getPropInt(ctx, range, "startOffset", 0);
    const eo0 = getPropInt(ctx, range, "endOffset", 0);
    const host0 = getEditingHost(ctx, sc0);
    defer JS_FreeValue(ctx, host0);
    if (!jsIsObj(host0)) return true;

    const non_collapsed = !jsStrictEq(sc0, ec0) || so0 != eo0;
    if (non_collapsed) {
        const start_blk = lbFindNearestBlockInHost(ctx, sc0, host0);
        const end_blk = lbFindNearestBlockInHost(ctx, ec0, host0);
        defer JS_FreeValue(ctx, start_blk);
        defer JS_FreeValue(ctx, end_blk);

        callRangeDeleteContents(ctx, range);

        // Clean up 0-length text node at range start
        const cur_s0 = getPropCStr(ctx, range, "startContainer");
        if (jsIsObj(cur_s0) && getPropInt(ctx, cur_s0, "nodeType", 0) == 3 && getNodeTextLen(ctx, cur_s0) == 0) {
            const p_t = getPropCStr(ctx, cur_s0, "parentNode");
            if (jsIsObj(p_t)) {
                const idx_t = delGetIndexInParent(ctx, cur_s0, p_t);
                delRemoveChild(ctx, p_t, cur_s0);
                setRangeEndpoints(ctx, range, p_t, idx_t, p_t, idx_t);
            }
            JS_FreeValue(ctx, p_t);
        }
        JS_FreeValue(ctx, cur_s0);

        const has_sb = jsIsObj(start_blk) && listIsInSubtree(ctx, host0, start_blk) && lbIsMergeableBlock(ctx, start_blk, alloc);
        const has_eb = jsIsObj(end_blk) && listIsInSubtree(ctx, host0, end_blk) && lbIsMergeableBlock(ctx, end_blk, alloc);

        if (has_sb && has_eb && !jsStrictEq(start_blk, end_blk)) {
            const eb_tag = getNodeTagLower(ctx, end_blk, alloc);
            const eb_color = ihExtractInlineColor(ctx, end_blk, eb_tag, alloc);
            if (eb_tag.len > 0) alloc.free(eb_tag);
            if (col_val := eb_color) {
                ihApplyColorToChildTextNodes(ctx, doc, end_blk, col_val, style_with_css);
                alloc.free(col_val);
            }
            const eb_parent = getPropCStr(ctx, end_blk, "parentNode");
            defer JS_FreeValue(ctx, eb_parent);
            delMergeBlocks(ctx, range, start_blk, end_blk, host0, alloc);
            if (jsIsObj(eb_parent) && !jsStrictEq(eb_parent, host0)) {
                imgPruneEmptyAncestorsUpTo(ctx, eb_parent, host0);
            }
        } else if (!has_sb && has_eb) {
            const eb_tag = getNodeTagLower(ctx, end_blk, alloc);
            const eb_color = ihExtractInlineColor(ctx, end_blk, eb_tag, alloc);
            if (eb_tag.len > 0) alloc.free(eb_tag);
            if (col_val := eb_color) {
                ihApplyColorToChildTextNodes(ctx, doc, end_blk, col_val, style_with_css);
                alloc.free(col_val);
            }
            const outer_end = imgFindOuterDirectChild(ctx, end_blk, host0);
            defer JS_FreeValue(ctx, outer_end);
            if (jsIsObj(outer_end)) {
                let first_line = std.ArrayListUnmanaged(JSValue).empty;
                defer freeJSValueList(ctx, &first_line);
                let hit_br = false;
                let hit_blk = false;
                let ekids = std.ArrayListUnmanaged(JSValue).empty;
                defer freeJSValueList(ctx, &ekids);
                collectNodeChildren(ctx, end_blk, &ekids);
                let ei: usize = 0;
                while (ei < ekids.items.len) : (ei += 1) {
                    const ch = ekids.items[ei];
                    if (delIsBrNode(ctx, ch, alloc)) {
                        delRemoveChild(ctx, end_blk, ch);
                        hit_br = true;
                        break;
                    }
                    if (getPropInt(ctx, ch, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, ch)) {
                        hit_blk = true;
                        break;
                    }
                    first_line.append(alloc, JS_DupValue(ctx, ch)) catch {};
                }
                const ins_idx = delGetIndexInParent(ctx, outer_end, host0);
                let fi: usize = 0;
                while (fi < first_line.items.len) : (fi += 1) {
                    fbInsertBefore(ctx, host0, first_line.items[fi], outer_end);
                }
                if (delGetChildCount(ctx, end_blk) == 0) {
                    imgPruneEmptyAncestorsUpTo(ctx, end_blk, host0);
                }
                const outer_removed = !listIsInSubtree(ctx, host0, outer_end);
                if (outer_removed && !hit_br && !hit_blk && first_line.items.len > 0) {
                    const last_moved = first_line.items[first_line.items.len - 1];
                    const after_moved = getPropCStr(ctx, last_moved, "nextSibling");
                    if (jsIsObj(after_moved)) {
                        const ant = getPropInt(ctx, after_moved, "nodeType", 0);
                        const after_is_inline = (ant == 3) || (ant == 1 && !isBlockNodeForEditing(ctx, after_moved));
                        if (after_is_inline) {
                            const br_sep = lbCreateBr(ctx, doc, ce_fn);
                            if (jsIsObj(br_sep)) {
                                fbInsertBefore(ctx, host0, br_sep, after_moved);
                                JS_FreeValue(ctx, br_sep);
                            }
                        }
                    }
                    JS_FreeValue(ctx, after_moved);
                }
                const hcnt = delGetChildCount(ctx, host0);
                const cidx = if (ins_idx < 0) @as(i32, 0) else if (ins_idx > hcnt) hcnt else ins_idx;
                setRangeEndpoints(ctx, range, host0, cidx, host0, cidx);
            }
        } else if (has_sb && !has_eb) {
            const outer_start = imgFindOuterDirectChild(ctx, start_blk, host0);
            defer JS_FreeValue(ctx, outer_start);
            if (jsIsObj(outer_start)) {
                const sb_last = getPropCStr(ctx, start_blk, "lastChild");
                if (delIsBrNode(ctx, sb_last, alloc)) {
                    delRemoveChild(ctx, start_blk, sb_last);
                }
                JS_FreeValue(ctx, sb_last);
                const ins_pos = delGetChildCount(ctx, start_blk);
                let sib = getPropCStr(ctx, outer_start, "nextSibling");
                let guard_s: usize = 0;
                while (jsIsObj(sib) && guard_s < 256) : (guard_s += 1) {
                    if (delIsBrNode(ctx, sib, alloc)) {
                        delRemoveChild(ctx, host0, sib);
                        break;
                    }
                    if (getPropInt(ctx, sib, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, sib)) {
                        break;
                    }
                    const next_s = getPropCStr(ctx, sib, "nextSibling");
                    delAppendChild(ctx, start_blk, sib);
                    JS_FreeValue(ctx, sib);
                    sib = next_s;
                }
                JS_FreeValue(ctx, sib);
                setRangeEndpoints(ctx, range, start_blk, ins_pos, start_blk, ins_pos);
            }
        }

        lbPruneEmptyInlinesAroundRange(ctx, range, host0, alloc);
    }

    const cur_sc = getPropCStr(ctx, range, "startContainer");
    const cur_so = getPropInt(ctx, range, "startOffset", 0);
    defer JS_FreeValue(ctx, cur_sc);
    if (!jsIsObj(cur_sc) || (!isNodeEditable(ctx, cur_sc) && !jsStrictEq(cur_sc, host0))) {
        return true;
    }

    // If range's startContainer is a block node whose sole child is <br> and startOffset == 0, remove <br>
    if (getPropInt(ctx, cur_sc, "nodeType", 0) == 1 && cur_so == 0 &&
        (jsStrictEq(cur_sc, host0) || isBlockNodeForEditing(ctx, cur_sc)) &&
        delGetChildCount(ctx, cur_sc) == 1)
    {
        const only_ch = delGetChildAt(ctx, cur_sc, 0);
        if (delIsBrNode(ctx, only_ch, alloc)) {
            delRemoveChild(ctx, cur_sc, only_ch);
        }
        JS_FreeValue(ctx, only_ch);
    }

    const ij = jsNewString(ctx, "img");
    let ca: [1]JSValue = [ij];
    const img = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, ij);
    if (jsIsException(img)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, img);
    callSetAttribute(ctx, img, "src", src_s);

    const in_fn = getPropCStr(ctx, range, "insertNode");
    defer JS_FreeValue(ctx, in_fn);
    if (JS_IsFunction(ctx, in_fn)) {
        let ia: [1]JSValue = [img];
        const ir = unsafe { JS_Call(ctx, in_fn, range, 1, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
    }

    // Split editable inline ancestors around img so <img> is not nested inside inline wrappers
    let split_guard: usize = 0;
    while (split_guard < 32) : (split_guard += 1) {
        const ip = getPropCStr(ctx, img, "parentNode");
        if (!jsIsObj(ip) || jsStrictEq(ip, host0) || getPropInt(ctx, ip, "nodeType", 0) != 1 ||
            isBlockNodeForEditing(ctx, ip) || !isNodeEditable(ctx, ip))
        {
            JS_FreeValue(ctx, ip);
            break;
        }
        imgRemoveEmptyTextChildren(ctx, ip);
        rfSplitParentAroundNode(ctx, img);
        JS_FreeValue(ctx, ip);
    }

    const final_p = getPropCStr(ctx, img, "parentNode");
    if (jsIsObj(final_p)) {
        const fidx = delGetIndexInParent(ctx, img, final_p);
        setRangeEndpoints(ctx, range, final_p, fidx + 1, final_p, fidx + 1);
    }
    JS_FreeValue(ctx, final_p);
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

fn hrIsDisallowedParentTag(tag: []const u8): bool {
    if (std.mem.eql(u8, tag, "p")) return true;
    if (std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") || std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") || std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6")) return true;
    if (std.mem.eql(u8, tag, "hgroup") || std.mem.eql(u8, tag, "pre") ||
        std.mem.eql(u8, tag, "listing") || std.mem.eql(u8, tag, "xmp")) return true;
    if (std.mem.eql(u8, tag, "script") || std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "plaintext")) return true;
    if (std.mem.eql(u8, tag, "dir") || std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "dl")) return true;
    if (std.mem.eql(u8, tag, "table") || std.mem.eql(u8, tag, "tbody") || std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") || std.mem.eql(u8, tag, "tr") || std.mem.eql(u8, tag, "colgroup")) return true;
    if (std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "abbr") || std.mem.eql(u8, tag, "acronym") ||
        std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "bdi") || std.mem.eql(u8, tag, "bdo") ||
        std.mem.eql(u8, tag, "big") || std.mem.eql(u8, tag, "blink") || std.mem.eql(u8, tag, "cite") ||
        std.mem.eql(u8, tag, "code") || std.mem.eql(u8, tag, "dfn") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "font") || std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "label") || std.mem.eql(u8, tag, "mark") || std.mem.eql(u8, tag, "marquee") ||
        std.mem.eql(u8, tag, "nobr") || std.mem.eql(u8, tag, "q") || std.mem.eql(u8, tag, "rp") ||
        std.mem.eql(u8, tag, "rt") || std.mem.eql(u8, tag, "ruby") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "samp") || std.mem.eql(u8, tag, "small") || std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") || std.mem.eql(u8, tag, "tt") || std.mem.eql(u8, tag, "u") ||
        std.mem.eql(u8, tag, "var")) return true;
    return false;
}

fn hrFindAncestorCell(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): JSValue {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && !jsStrictEq(cur, host) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_cell = std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th");
            if (tag.len > 0) alloc.free(tag);
            if (is_cell) return cur;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn hrGetNodeLen(ctx: *JSContext, node: JSValue): i32 {
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 3) return getNodeTextLen(ctx, node);
    return delGetChildCount(ctx, node);
}

fn hrDeleteSelectionNoMerge(ctx: *JSContext, range: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    const sc = getPropCStr(ctx, range, "startContainer");
    const ec = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    const so = getPropInt(ctx, range, "startOffset", 0);
    const eo = getPropInt(ctx, range, "endOffset", 0);
    if (jsStrictEq(sc, ec) && so == eo) return;

    const sc_cell = hrFindAncestorCell(ctx, sc, host, alloc);
    const ec_cell = hrFindAncestorCell(ctx, ec, host, alloc);
    defer JS_FreeValue(ctx, sc_cell);
    defer JS_FreeValue(ctx, ec_cell);
    const diff_cells = (jsIsObj(sc_cell) || jsIsObj(ec_cell)) && !jsStrictEq(sc_cell, ec_cell);

    let texts = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &texts);
    collectRangeTextNodes(ctx, range, &texts);

    let has_non_editable = false;
    let ti_chk: usize = 0;
    while (ti_chk < texts.items.len) : (ti_chk += 1) {
        if (!isNodeEditable(ctx, texts.items[ti_chk])) {
            has_non_editable = true;
            break;
        }
    }

    if (!diff_cells && !has_non_editable) {
        callRangeDeleteContents(ctx, range);
        return;
    }

    let ti: usize = 0;
    while (ti < texts.items.len) : (ti += 1) {
        const tn = texts.items[ti];
        if (!isNodeEditable(ctx, tn)) continue;
        const is_s = jsStrictEq(tn, sc);
        const is_e = jsStrictEq(tn, ec);
        if (is_s || is_e) {
            const data_v = getPropCStr(ctx, tn, "data");
            let full_s: []u8 = [];
            if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
                if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
            }
            JS_FreeValue(ctx, data_v);
            defer if (full_s.len > 0) alloc.free(full_s);

            const tlen = utf16LenOfUtf8(full_s);
            let keep_prefix_end: i32 = if (is_s) so else 0;
            let keep_suffix_start: i32 = if (is_e) eo else tlen;
            if (keep_prefix_end < 0) keep_prefix_end = 0;
            if (keep_prefix_end > tlen) keep_prefix_end = tlen;
            if (keep_suffix_start < 0) keep_suffix_start = 0;
            if (keep_suffix_start > tlen) keep_suffix_start = tlen;

            if (keep_prefix_end == 0 && keep_suffix_start >= tlen) {
                const tp = getPropCStr(ctx, tn, "parentNode");
                if (jsIsObj(tp)) delRemoveChild(ctx, tp, tn);
                JS_FreeValue(ctx, tp);
            } else {
                const pb = utf16OffsetToUtf8Byte(full_s, keep_prefix_end);
                const sb = utf16OffsetToUtf8Byte(full_s, keep_suffix_start);
                let out_buf = std.ArrayListUnmanaged(u8).empty;
                defer out_buf.deinit(alloc);
                if (pb > 0 && pb <= full_s.len) out_buf.appendSlice(alloc, full_s[0..pb]) catch {};
                if (sb < full_s.len) out_buf.appendSlice(alloc, full_s[sb..full_s.len]) catch {};
                unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, out_buf.items)); }
            }
        } else {
            const tp = getPropCStr(ctx, tn, "parentNode");
            if (jsIsObj(tp)) delRemoveChild(ctx, tp, tn);
            JS_FreeValue(ctx, tp);
        }
    }

    if (listIsInSubtree(ctx, host, sc)) {
        const cur_len = hrGetNodeLen(ctx, sc);
        const clamped_so = if (so > cur_len) cur_len else so;
        setRangeEndpoints(ctx, range, sc, clamped_so, sc, clamped_so);
    } else if (jsIsObj(sc_cell) && listIsInSubtree(ctx, host, sc_cell)) {
        setRangeEndpoints(ctx, range, sc_cell, 0, sc_cell, 0);
    }
}

fn hrFixDisallowedAncestors(ctx: *JSContext, hr: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    let guard: usize = 0;
    while (guard < 64) : (guard += 1) {
        const parent = getPropCStr(ctx, hr, "parentNode");
        if (!jsIsObj(parent) || jsStrictEq(parent, host)) {
            JS_FreeValue(ctx, parent);
            break;
        }
        if (getPropInt(ctx, parent, "nodeType", 0) != 1 || !isNodeEditable(ctx, parent)) {
            JS_FreeValue(ctx, parent);
            break;
        }
        const ptag = getNodeTagLower(ctx, parent, alloc);
        const disallowed = hrIsDisallowedParentTag(ptag);
        if (ptag.len > 0) alloc.free(ptag);
        if (!disallowed) {
            JS_FreeValue(ctx, parent);
            break;
        }

        const gp = getPropCStr(ctx, parent, "parentNode");
        if (!jsIsObj(gp)) {
            JS_FreeValue(ctx, gp);
            JS_FreeValue(ctx, parent);
            break;
        }

        let pkids = std.ArrayListUnmanaged(JSValue).empty;
        collectNodeChildren(ctx, parent, &pkids);
        const idx = delGetIndexInParent(ctx, hr, parent);
        if (idx < 0) {
            freeJSValueList(ctx, &pkids);
            JS_FreeValue(ctx, gp);
            JS_FreeValue(ctx, parent);
            break;
        }
        const uidx: usize = @intCast(idx);
        const p_next = getPropCStr(ctx, parent, "nextSibling");

        if (uidx == 0) {
            fbInsertBefore(ctx, gp, hr, parent);
        } else if (uidx + 1 >= pkids.items.len) {
            fbInsertBefore(ctx, gp, hr, p_next);
        } else {
            const right_clone = rfCloneShallowWithoutId(ctx, parent);
            if (jsIsObj(right_clone)) {
                let k: usize = uidx + 1;
                while (k < pkids.items.len) : (k += 1) {
                    delAppendChild(ctx, right_clone, pkids.items[k]);
                }
                fbInsertBefore(ctx, gp, hr, p_next);
                fbInsertBefore(ctx, gp, right_clone, p_next);
                JS_FreeValue(ctx, right_clone);
            } else {
                fbInsertBefore(ctx, gp, hr, p_next);
            }
        }

        // Remove parent if it became completely empty
        const p_fc = getPropCStr(ctx, parent, "firstChild");
        const p_empty = !jsIsObj(p_fc);
        JS_FreeValue(ctx, p_fc);
        if (p_empty) delRemoveChild(ctx, gp, parent);

        JS_FreeValue(ctx, p_next);
        freeJSValueList(ctx, &pkids);
        JS_FreeValue(ctx, gp);
        JS_FreeValue(ctx, parent);
    }
}

fn performInsertHorizontalRule(ctx: *JSContext, doc: JSValue, range: JSValue, ce_fn: JSValue, alloc: std.mem.Allocator): bool {
    let sc = getPropCStr(ctx, range, "startContainer");
    let ec = getPropCStr(ctx, range, "endContainer");
    let so = getPropInt(ctx, range, "startOffset", 0);
    let eo = getPropInt(ctx, range, "endOffset", 0);
    const host = getEditingHost(ctx, sc);
    defer JS_FreeValue(ctx, host);
    if (!jsIsObj(host)) {
        JS_FreeValue(ctx, sc);
        JS_FreeValue(ctx, ec);
        return true;
    }

    // Expand start/end endpoints outward within editing host
    let eg1: usize = 0;
    while (so == 0 && !jsStrictEq(sc, host) && eg1 < 64) : (eg1 += 1) {
        const p = getPropCStr(ctx, sc, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const idx = delGetIndexInParent(ctx, sc, p);
        if (idx < 0) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, sc);
        sc = p;
        so = idx;
    }
    let eg2: usize = 0;
    while (eo == hrGetNodeLen(ctx, ec) && !jsStrictEq(ec, host) && eg2 < 64) : (eg2 += 1) {
        const p = getPropCStr(ctx, ec, "parentNode");
        if (!jsIsObj(p)) {
            JS_FreeValue(ctx, p);
            break;
        }
        const idx = delGetIndexInParent(ctx, ec, p);
        if (idx < 0) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, ec);
        ec = p;
        eo = idx + 1;
    }
    setRangeEndpoints(ctx, range, sc, so, ec, eo);
    JS_FreeValue(ctx, sc);
    JS_FreeValue(ctx, ec);

    // Delete selection without block merging
    hrDeleteSelectionNoMerge(ctx, range, host, alloc);

    // Re-read collapsed endpoint
    const cur_sc = getPropCStr(ctx, range, "startContainer");
    const cur_so = getPropInt(ctx, range, "startOffset", 0);
    defer JS_FreeValue(ctx, cur_sc);
    if (!jsIsObj(cur_sc)) return true;
    if (!isNodeEditable(ctx, cur_sc) && !jsStrictEq(cur_sc, host)) return true;

    // Normalize collapsed text node boundaries (offset 0 or offset == len)
    if (getPropInt(ctx, cur_sc, "nodeType", 0) == 3) {
        const tlen = getNodeTextLen(ctx, cur_sc);
        if (cur_so == 0 || cur_so >= tlen) {
            const tp = getPropCStr(ctx, cur_sc, "parentNode");
            if (jsIsObj(tp)) {
                const tidx = delGetIndexInParent(ctx, cur_sc, tp);
                if (tidx >= 0) {
                    const noff = if (cur_so == 0) tidx else tidx + 1;
                    setRangeEndpoints(ctx, range, tp, noff, tp, noff);
                }
            }
            JS_FreeValue(ctx, tp);
        }
    }

    const hj = jsNewString(ctx, "hr");
    let ca: [1]JSValue = [hj];
    const hr = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, hj);
    if (jsIsException(hr)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, hr);

    const in_fn = getPropCStr(ctx, range, "insertNode");
    defer JS_FreeValue(ctx, in_fn);
    if (JS_IsFunction(ctx, in_fn)) {
        let ia: [1]JSValue = [hr];
        const ir = unsafe { JS_Call(ctx, in_fn, range, 1, @ptrCast(&ia[0])) };
        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
    }

    hrFixDisallowedAncestors(ctx, hr, host, alloc);

    const hr_p = getPropCStr(ctx, hr, "parentNode");
    if (jsIsObj(hr_p)) {
        const hidx = delGetIndexInParent(ctx, hr, hr_p);
        if (hidx >= 0) {
            setRangeEndpoints(ctx, range, hr_p, hidx + 1, hr_p, hidx + 1);
        }
    }
    JS_FreeValue(ctx, hr_p);
    return true;
}

fn lbIsRawTextTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "xmp") || std.mem.eql(u8, tag, "script") ||
        std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "textarea") ||
        std.mem.eql(u8, tag, "title") || std.mem.eql(u8, tag, "noscript") ||
        std.mem.eql(u8, tag, "plaintext");
}

fn lbIsTableContainerTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "table") || std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") || std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr");
}

fn lbIsTableContainerNode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return lbIsTableContainerTag(tag);
}

fn lbHasRawTextAncestor(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const raw = lbIsRawTextTag(tag);
            if (tag.len > 0) alloc.free(tag);
            if (raw) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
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

// 0 = normal/nowrap, 1 = pre/pre-wrap/break-spaces, 2 = pre-line
fn lbGetWhiteSpaceMode(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): u8 {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const st_obj = getPropCStr(ctx, cur, "style");
            if (jsIsObj(st_obj)) {
                const ws_v = getPropCStr(ctx, st_obj, "whiteSpace");
                if (s := valueToLowerSlice(ctx, ws_v, alloc)) {
                    const tr = std.mem.trim(u8, s, " \t\r\n");
                    if (tr.len > 0) {
                        const mode: u8 = if (std.mem.eql(u8, tr, "pre") || std.mem.eql(u8, tr, "pre-wrap") || std.mem.eql(u8, tr, "break-spaces"))
                            @as(u8, 1)
                        else if (std.mem.eql(u8, tr, "pre-line"))
                            @as(u8, 2)
                        else
                            @as(u8, 0);
                        alloc.free(s);
                        JS_FreeValue(ctx, ws_v);
                        JS_FreeValue(ctx, st_obj);
                        JS_FreeValue(ctx, cur);
                        return mode;
                    }
                    alloc.free(s);
                }
                JS_FreeValue(ctx, ws_v);
            }
            JS_FreeValue(ctx, st_obj);

            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_pre_tag = std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "listing") ||
                std.mem.eql(u8, tag, "xmp") || std.mem.eql(u8, tag, "plaintext");
            if (tag.len > 0) alloc.free(tag);
            if (is_pre_tag) {
                JS_FreeValue(ctx, cur);
                return 1;
            }
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return 0;
}

fn lbIsInFlexOrGridPre(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    const ws_mode = lbGetWhiteSpaceMode(ctx, node, alloc);
    if (ws_mode == 0) return false;
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const st_obj = getPropCStr(ctx, cur, "style");
            if (jsIsObj(st_obj)) {
                const dv = getPropCStr(ctx, st_obj, "display");
                if (ds := valueToLowerSlice(ctx, dv, alloc)) {
                    const tr = std.mem.trim(u8, ds, " \t\r\n");
                    const is_fg = std.mem.eql(u8, tr, "flex") || std.mem.eql(u8, tr, "inline-flex") ||
                        std.mem.eql(u8, tr, "grid") || std.mem.eql(u8, tr, "inline-grid");
                    alloc.free(ds);
                    JS_FreeValue(ctx, dv);
                    JS_FreeValue(ctx, st_obj);
                    if (is_fg) {
                        JS_FreeValue(ctx, cur);
                        return true;
                    }
                } else {
                    JS_FreeValue(ctx, dv);
                    JS_FreeValue(ctx, st_obj);
                }
            } else {
                JS_FreeValue(ctx, st_obj);
            }
        }
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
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

fn lbFindNearestBlockInHost(ctx: *JSContext, node: JSValue, host: JSValue): JSValue {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        if (getPropInt(ctx, cur, "nodeType", 0) == 1 && isBlockNodeForEditing(ctx, cur)) {
            return cur;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn lbIsEmptyInlineElemDepth(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator, depth: usize): bool {
    if (!jsIsObj(node) || depth >= 16) return false;
    if (jsIsObj(host) && jsStrictEq(node, host)) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (isBlockNodeForEditing(ctx, node)) return false;
    if (delIsVoidLeafTag(ctx, node, alloc)) return false;
    if (!isNodeEditable(ctx, node)) return false;
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, node, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            if (getNodeTextLen(ctx, ch) > 0) return false;
        } else if (nt == 1) {
            if (!lbIsEmptyInlineElemDepth(ctx, ch, host, alloc, depth + 1)) return false;
        } else {
            return false;
        }
    }
    return true;
}

fn lbIsEmptyInlineElem(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    return lbIsEmptyInlineElemDepth(ctx, node, host, alloc, 0);
}

fn lbPruneEmptyInlinesAroundRange(ctx: *JSContext, range: JSValue, host: JSValue, alloc: std.mem.Allocator) {
    // First remove empty text node if range is collapsed inside one
    const sc0 = getPropCStr(ctx, range, "startContainer");
    if (jsIsObj(sc0) && getPropInt(ctx, sc0, "nodeType", 0) == 3 && getNodeTextLen(ctx, sc0) == 0) {
        const p0 = getPropCStr(ctx, sc0, "parentNode");
        if (jsIsObj(p0)) {
            const idx0 = delGetIndexInParent(ctx, sc0, p0);
            delRemoveChild(ctx, p0, sc0);
            setRangeEndpoints(ctx, range, p0, idx0, p0, idx0);
        }
        JS_FreeValue(ctx, p0);
    }
    JS_FreeValue(ctx, sc0);

    let pass: usize = 0;
    while (pass < 16) : (pass += 1) {
        const sc = getPropCStr(ctx, range, "startContainer");
        const so = getPropInt(ctx, range, "startOffset", 0);
        if (!jsIsObj(sc)) {
            JS_FreeValue(ctx, sc);
            break;
        }
        const sc_nt = getPropInt(ctx, sc, "nodeType", 0);
        if (sc_nt == 3) {
            let removed_adj = false;
            const p_t = getPropCStr(ctx, sc, "parentNode");
            if (jsIsObj(p_t)) {
                if (so == 0) {
                    const ps = getPropCStr(ctx, sc, "previousSibling");
                    if (lbIsEmptyInlineElem(ctx, ps, host, alloc)) {
                        delRemoveChild(ctx, p_t, ps);
                        removed_adj = true;
                    }
                    JS_FreeValue(ctx, ps);
                } else if (so >= getNodeTextLen(ctx, sc)) {
                    const ns = getPropCStr(ctx, sc, "nextSibling");
                    if (lbIsEmptyInlineElem(ctx, ns, host, alloc)) {
                        delRemoveChild(ctx, p_t, ns);
                        removed_adj = true;
                    }
                    JS_FreeValue(ctx, ns);
                }
            }
            JS_FreeValue(ctx, p_t);
            JS_FreeValue(ctx, sc);
            if (!removed_adj) break;
            continue;
        }
        if (sc_nt != 1) {
            JS_FreeValue(ctx, sc);
            break;
        }
        let changed = false;
        let kids = std.ArrayListUnmanaged(JSValue).empty;
        collectNodeChildren(ctx, sc, &kids);
        if (so >= 0) {
            const uso: usize = @intCast(so);
            if (uso < kids.items.len && lbIsEmptyInlineElem(ctx, kids.items[uso], host, alloc)) {
                delRemoveChild(ctx, sc, kids.items[uso]);
                changed = true;
            } else if (uso > 0 && uso - 1 < kids.items.len && lbIsEmptyInlineElem(ctx, kids.items[uso - 1], host, alloc)) {
                delRemoveChild(ctx, sc, kids.items[uso - 1]);
                setRangeEndpoints(ctx, range, sc, so - 1, sc, so - 1);
                changed = true;
            }
        }
        freeJSValueList(ctx, &kids);
        if (!changed && lbIsEmptyInlineElem(ctx, sc, host, alloc)) {
            let skids = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &skids);
            collectNodeChildren(ctx, sc, &skids);
            let ski: usize = 0;
            while (ski < skids.items.len) : (ski += 1) {
                delRemoveChild(ctx, sc, skids.items[ski]);
            }
            delPruneEmptyInlineAncestors(ctx, range, sc, host);
            JS_FreeValue(ctx, sc);
            changed = true;
            continue;
        }
        JS_FreeValue(ctx, sc);
        if (!changed) break;
    }
}

fn lbIsMergeableBlock(ctx: *JSContext, blk: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(blk) || getPropInt(ctx, blk, "nodeType", 0) != 1) return false;
    const tag = getNodeTagLower(ctx, blk, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    if (lbIsTableContainerTag(tag)) return false;
    if (std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "dl"))
    {
        return false;
    }
    return true;
}

fn lbIsStyleInlineCandidate(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    if (jsIsObj(host) && jsStrictEq(node, host)) return false;
    if (getPropInt(ctx, node, "nodeType", 0) != 1) return false;
    if (isBlockNodeForEditing(ctx, node)) return false;
    if (delIsVoidLeafTag(ctx, node, alloc)) return false;
    if (!isNodeEditable(ctx, node)) return false;
    const tag = getNodeTagLower(ctx, node, alloc);
    defer if (tag.len > 0) alloc.free(tag);
    return std.mem.eql(u8, tag, "span") || std.mem.eql(u8, tag, "font") ||
        std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "i") ||
        std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "strong") ||
        std.mem.eql(u8, tag, "em") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup");
}

fn lbCreateBr(ctx: *JSContext, doc: JSValue, ce_fn: JSValue): JSValue {
    const bj = jsNewString(ctx, "br");
    let ca: [1]JSValue = [bj];
    const br = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, bj);
    if (jsIsException(br)) {
        * = JS_GetException(ctx);
        return jsNull();
    }
    return br;
}

fn performInsertLineBreak(ctx: *JSContext, doc: JSValue, range: JSValue, st: JSValue, alloc: std.mem.Allocator): bool {
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    const ct_fn = getPropCStr(ctx, doc, "createTextNode");
    defer JS_FreeValue(ctx, ce_fn);
    defer JS_FreeValue(ctx, ct_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    const sc0 = getPropCStr(ctx, range, "startContainer");
    const ec0 = getPropCStr(ctx, range, "endContainer");
    defer JS_FreeValue(ctx, sc0);
    defer JS_FreeValue(ctx, ec0);
    const so0 = getPropInt(ctx, range, "startOffset", 0);
    const eo0 = getPropInt(ctx, range, "endOffset", 0);
    const host0 = getEditingHost(ctx, sc0);
    defer JS_FreeValue(ctx, host0);

    if (lbHasRawTextAncestor(ctx, sc0, host0, alloc)) return true;

    const non_collapsed = !jsStrictEq(sc0, ec0) || so0 != eo0;
    if (non_collapsed) {
        const sc_cell = hrFindAncestorCell(ctx, sc0, host0, alloc);
        const ec_cell = hrFindAncestorCell(ctx, ec0, host0, alloc);
        defer JS_FreeValue(ctx, sc_cell);
        defer JS_FreeValue(ctx, ec_cell);
        const diff_cells = (jsIsObj(sc_cell) || jsIsObj(ec_cell)) && !jsStrictEq(sc_cell, ec_cell);
        const is_tbl_sel = diff_cells || lbIsTableContainerNode(ctx, sc0, alloc) || lbIsTableContainerNode(ctx, ec0, alloc);

        if (is_tbl_sel) {
            const sc0_parent = getPropCStr(ctx, sc0, "parentNode");
            defer JS_FreeValue(ctx, sc0_parent);
            const sc0_idx = if (jsIsObj(sc0_parent)) delGetIndexInParent(ctx, sc0, sc0_parent) else @as(i32, 0);

            let texts = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &texts);
            collectRangeTextNodes(ctx, range, &texts);

            let affected_cells = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &affected_cells);

            let ti: usize = 0;
            while (ti < texts.items.len) : (ti += 1) {
                const tn = texts.items[ti];
                if (!isNodeEditable(ctx, tn)) continue;
                const t_cell = hrFindAncestorCell(ctx, tn, host0, alloc);
                if (jsIsObj(t_cell)) {
                    let seen = false;
                    let ci: usize = 0;
                    while (ci < affected_cells.items.len) : (ci += 1) {
                        if (jsStrictEq(affected_cells.items[ci], t_cell)) {
                            seen = true;
                            break;
                        }
                    }
                    if (!seen) {
                        affected_cells.append(alloc, JS_DupValue(ctx, t_cell)) catch {};
                    }
                }
                JS_FreeValue(ctx, t_cell);

                const is_s = jsStrictEq(tn, sc0);
                const is_e = jsStrictEq(tn, ec0);
                if (is_s || is_e) {
                    const data_v = getPropCStr(ctx, tn, "data");
                    let full_s: []u8 = [];
                    if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
                        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
                    }
                    JS_FreeValue(ctx, data_v);
                    defer if (full_s.len > 0) alloc.free(full_s);

                    const tlen = utf16LenOfUtf8(full_s);
                    let keep_prefix_end: i32 = if (is_s) so0 else 0;
                    let keep_suffix_start: i32 = if (is_e) eo0 else tlen;
                    if (keep_prefix_end < 0) keep_prefix_end = 0;
                    if (keep_prefix_end > tlen) keep_prefix_end = tlen;
                    if (keep_suffix_start < 0) keep_suffix_start = 0;
                    if (keep_suffix_start > tlen) keep_suffix_start = tlen;

                    if (keep_prefix_end == 0 && keep_suffix_start >= tlen) {
                        const tp = getPropCStr(ctx, tn, "parentNode");
                        if (jsIsObj(tp)) delRemoveChild(ctx, tp, tn);
                        JS_FreeValue(ctx, tp);
                    } else {
                        const pb = utf16OffsetToUtf8Byte(full_s, keep_prefix_end);
                        const sb = utf16OffsetToUtf8Byte(full_s, keep_suffix_start);
                        let out_buf = std.ArrayListUnmanaged(u8).empty;
                        defer out_buf.deinit(alloc);
                        if (pb > 0 && pb <= full_s.len) out_buf.appendSlice(alloc, full_s[0..pb]) catch {};
                        if (sb < full_s.len) out_buf.appendSlice(alloc, full_s[sb..full_s.len]) catch {};
                        unsafe { * = JS_SetPropertyStr(ctx, tn, "data", jsNewString(ctx, out_buf.items)); }
                    }
                } else {
                    const tp = getPropCStr(ctx, tn, "parentNode");
                    if (jsIsObj(tp)) delRemoveChild(ctx, tp, tn);
                    JS_FreeValue(ctx, tp);
                }
            }

            // Fill empty affected cells (except sc_cell which will receive <br>) with placeholder <br>
            let aci: usize = 0;
            while (aci < affected_cells.items.len) : (aci += 1) {
                const cell = affected_cells.items[aci];
                if (jsIsObj(sc_cell) && jsStrictEq(cell, sc_cell)) continue;
                if (delGetChildCount(ctx, cell) == 0) {
                    const ph = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(ph)) {
                        delAppendChild(ctx, cell, ph);
                        JS_FreeValue(ctx, ph);
                    }
                }
            }

            if (jsIsObj(sc_cell) && listIsInSubtree(ctx, host0, sc_cell)) {
                if (listIsInSubtree(ctx, host0, sc0)) {
                    const clen = hrGetNodeLen(ctx, sc0);
                    const cso = if (so0 > clen) clen else so0;
                    setRangeEndpoints(ctx, range, sc0, cso, sc0, cso);
                } else {
                    setRangeEndpoints(ctx, range, sc_cell, 0, sc_cell, 0);
                }
            } else if (!lbIsTableContainerNode(ctx, sc0, alloc)) {
                if (listIsInSubtree(ctx, host0, sc0)) {
                    const clen = hrGetNodeLen(ctx, sc0);
                    const cso = if (so0 > clen) clen else so0;
                    setRangeEndpoints(ctx, range, sc0, cso, sc0, cso);
                } else if (jsIsObj(sc0_parent) && listIsInSubtree(ctx, host0, sc0_parent) && !lbIsTableContainerNode(ctx, sc0_parent, alloc)) {
                    const pcnt = delGetChildCount(ctx, sc0_parent);
                    const cidx = if (sc0_idx > pcnt) pcnt else if (sc0_idx < 0) @as(i32, 0) else sc0_idx;
                    setRangeEndpoints(ctx, range, sc0_parent, cidx, sc0_parent, cidx);
                } else {
                    return true;
                }
            } else {
                // Selection started on table/tbody/tr outside any cell: do not insert <br> into table container
                return true;
            }
        } else {
            const start_blk = lbFindNearestBlockInHost(ctx, sc0, host0);
            const end_blk = lbFindNearestBlockInHost(ctx, ec0, host0);
            defer JS_FreeValue(ctx, start_blk);
            defer JS_FreeValue(ctx, end_blk);

            let keep_inline = jsNull();
            let keep_inline_orig = jsNull();
            let keep_inline_clone = jsNull();
            defer JS_FreeValue(ctx, keep_inline);
            defer JS_FreeValue(ctx, keep_inline_orig);
            defer JS_FreeValue(ctx, keep_inline_clone);

            const sc0_nt = getPropInt(ctx, sc0, "nodeType", 0);
            if (sc0_nt == 3) {
                const p_sc0 = getPropCStr(ctx, sc0, "parentNode");
                if (lbIsStyleInlineCandidate(ctx, p_sc0, host0, alloc)) {
                    keep_inline = JS_DupValue(ctx, p_sc0);
                }
                JS_FreeValue(ctx, p_sc0);
            } else if (sc0_nt == 1) {
                if (lbIsStyleInlineCandidate(ctx, sc0, host0, alloc)) {
                    keep_inline = JS_DupValue(ctx, sc0);
                } else if (so0 >= 0) {
                    const cand_ch = delGetChildAt(ctx, sc0, so0);
                    if (lbIsStyleInlineCandidate(ctx, cand_ch, host0, alloc)) {
                        keep_inline_orig = JS_DupValue(ctx, cand_ch);
                        keep_inline_clone = rfCloneShallowWithoutId(ctx, cand_ch);
                    }
                    JS_FreeValue(ctx, cand_ch);
                }
            }

            callRangeDeleteContents(ctx, range);

            // Merge blocks if selection spanned two distinct non-table blocks
            if (jsIsObj(start_blk) && jsIsObj(end_blk) && !jsStrictEq(start_blk, end_blk) &&
                listIsInSubtree(ctx, host0, start_blk) && listIsInSubtree(ctx, host0, end_blk) &&
                lbIsMergeableBlock(ctx, start_blk, alloc) && lbIsMergeableBlock(ctx, end_blk, alloc))
            {
                delMergeBlocks(ctx, range, start_blk, end_blk, host0, alloc);
            }

            // Clean up empty text node at range start
            const cur_s0 = getPropCStr(ctx, range, "startContainer");
            if (jsIsObj(cur_s0) && getPropInt(ctx, cur_s0, "nodeType", 0) == 3 && getNodeTextLen(ctx, cur_s0) == 0) {
                const p_t = getPropCStr(ctx, cur_s0, "parentNode");
                if (jsIsObj(p_t)) {
                    const idx_t = delGetIndexInParent(ctx, cur_s0, p_t);
                    delRemoveChild(ctx, p_t, cur_s0);
                    setRangeEndpoints(ctx, range, p_t, idx_t, p_t, idx_t);
                }
                JS_FreeValue(ctx, p_t);
            }
            JS_FreeValue(ctx, cur_s0);

            if (jsIsObj(keep_inline) && listIsInSubtree(ctx, host0, keep_inline)) {
                // Prune any empty inline element immediately following keep_inline
                let nxt = getPropCStr(ctx, keep_inline, "nextSibling");
                let guard_n: usize = 0;
                while (jsIsObj(nxt) && guard_n < 16) : (guard_n += 1) {
                    if (lbIsEmptyInlineElem(ctx, nxt, host0, alloc)) {
                        const nxt2 = getPropCStr(ctx, nxt, "nextSibling");
                        const kp = getPropCStr(ctx, keep_inline, "parentNode");
                        if (jsIsObj(kp)) delRemoveChild(ctx, kp, nxt);
                        JS_FreeValue(ctx, kp);
                        JS_FreeValue(ctx, nxt);
                        nxt = nxt2;
                    } else {
                        break;
                    }
                }
                JS_FreeValue(ctx, nxt);

                if (lbIsEmptyInlineElem(ctx, keep_inline, host0, alloc)) {
                    let kkids = std.ArrayListUnmanaged(JSValue).empty;
                    defer freeJSValueList(ctx, &kkids);
                    collectNodeChildren(ctx, keep_inline, &kkids);
                    let kki: usize = 0;
                    while (kki < kkids.items.len) : (kki += 1) {
                        delRemoveChild(ctx, keep_inline, kkids.items[kki]);
                    }
                    setRangeEndpoints(ctx, range, keep_inline, 0, keep_inline, 0);
                }
            } else if (jsIsObj(keep_inline_clone) && !listIsInSubtree(ctx, host0, keep_inline_orig)) {
                lbPruneEmptyInlinesAroundRange(ctx, range, host0, alloc);
                performInsertNodeAtRange(ctx, range, keep_inline_clone);
                setRangeEndpoints(ctx, range, keep_inline_clone, 0, keep_inline_clone, 0);
            } else {
                lbPruneEmptyInlinesAroundRange(ctx, range, host0, alloc);
            }
        }
    }

    const cur_sc = getPropCStr(ctx, range, "startContainer");
    const cur_so = getPropInt(ctx, range, "startOffset", 0);
    defer JS_FreeValue(ctx, cur_sc);
    const host_lb = getEditingHost(ctx, cur_sc);
    defer JS_FreeValue(ctx, host_lb);

    // Handle white-space: pre* inside display: flex/inline-flex/grid/inline-grid -> insert "\n"
    if (lbIsInFlexOrGridPre(ctx, cur_sc, host_lb, alloc)) {
        const sc_nt_fg = getPropInt(ctx, cur_sc, "nodeType", 0);
        if (sc_nt_fg == 3) {
            const data_v = getPropCStr(ctx, cur_sc, "data");
            let full_s: []u8 = [];
            if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
                if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
            }
            JS_FreeValue(ctx, data_v);
            defer if (full_s.len > 0) alloc.free(full_s);
            const flen = utf16LenOfUtf8(full_s);
            const c_so = if (cur_so < 0) @as(i32, 0) else if (cur_so > flen) flen else cur_so;
            const byte_off = utf16OffsetToUtf8Byte(full_s, c_so);
            let nbuf = std.ArrayListUnmanaged(u8).empty;
            defer nbuf.deinit(alloc);
            nbuf.appendSlice(alloc, full_s[0..byte_off]) catch return false;
            nbuf.append(alloc, '\n') catch return false;
            nbuf.appendSlice(alloc, full_s[byte_off..full_s.len]) catch return false;
            unsafe { * = JS_SetPropertyStr(ctx, cur_sc, "data", jsNewString(ctx, nbuf.items)); }
            if (c_so >= flen && !hasFollowingVisibleContentInBlock(ctx, cur_sc, host_lb)) {
                const p_fg = getPropCStr(ctx, cur_sc, "parentNode");
                if (jsIsObj(p_fg)) {
                    const br_fg = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br_fg)) {
                        const ns_fg = getPropCStr(ctx, cur_sc, "nextSibling");
                        fbInsertBefore(ctx, p_fg, br_fg, ns_fg);
                        JS_FreeValue(ctx, ns_fg);
                        JS_FreeValue(ctx, br_fg);
                    }
                }
                JS_FreeValue(ctx, p_fg);
            }
            setRangeEndpoints(ctx, range, cur_sc, c_so + 1, cur_sc, c_so + 1);
            return true;
        }
    }

    let parent_lb = jsNull();
    let next_sib_lb = jsNull();
    const sc_nt = getPropInt(ctx, cur_sc, "nodeType", 0);
    if (sc_nt == 3) {
        parent_lb = getPropCStr(ctx, cur_sc, "parentNode");
        const data_v = getPropCStr(ctx, cur_sc, "data");
        let full_s: []u8 = [];
        if (!jsIsUndefined(data_v) && !jsIsNull(data_v)) {
            if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
        }
        JS_FreeValue(ctx, data_v);
        defer if (full_s.len > 0) alloc.free(full_s);
        const flen = utf16LenOfUtf8(full_s);
        if (cur_so <= 0) {
            next_sib_lb = JS_DupValue(ctx, cur_sc);
        } else if (cur_so >= flen) {
            next_sib_lb = getPropCStr(ctx, cur_sc, "nextSibling");
        } else if (jsIsObj(parent_lb) && JS_IsFunction(ctx, ct_fn)) {
            const byte_off = utf16OffsetToUtf8Byte(full_s, cur_so);
            const prefix = full_s[0..byte_off];
            const suffix = full_s[byte_off..full_s.len];
            unsafe { * = JS_SetPropertyStr(ctx, cur_sc, "data", jsNewString(ctx, prefix)); }
            const sj = jsNewString(ctx, suffix);
            let sa: [1]JSValue = [sj];
            const after_t = unsafe { JS_Call(ctx, ct_fn, doc, 1, @ptrCast(&sa[0])) };
            JS_FreeValue(ctx, sj);
            if (!jsIsException(after_t)) {
                const old_next = getPropCStr(ctx, cur_sc, "nextSibling");
                const ins_p = getPropCStr(ctx, parent_lb, "insertBefore");
                if (JS_IsFunction(ctx, ins_p)) {
                    let ia: [2]JSValue = [after_t, old_next];
                    const ir = unsafe { JS_Call(ctx, ins_p, parent_lb, 2, @ptrCast(&ia[0])) };
                    if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                }
                JS_FreeValue(ctx, ins_p);
                JS_FreeValue(ctx, old_next);
                next_sib_lb = after_t;
            } else {
                * = JS_GetException(ctx);
                next_sib_lb = getPropCStr(ctx, cur_sc, "nextSibling");
            }
        }
    } else if (sc_nt == 1) {
        parent_lb = JS_DupValue(ctx, cur_sc);
        const cn = getPropCStr(ctx, cur_sc, "childNodes");
        if (jsIsObj(cn)) {
            const clen = getPropInt(ctx, cn, "length", 0);
            if (cur_so >= 0 && cur_so < clen) {
                next_sib_lb = unsafe { JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(cur_so))) };
            }
        }
        JS_FreeValue(ctx, cn);
    }
    defer JS_FreeValue(ctx, parent_lb);
    defer JS_FreeValue(ctx, next_sib_lb);

    if (jsIsObj(parent_lb)) {
        const ins_fn = getPropCStr(ctx, parent_lb, "insertBefore");
        defer JS_FreeValue(ctx, ins_fn);
        if (JS_IsFunction(ctx, ins_fn)) {
            const br1 = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(br1)) {
                defer JS_FreeValue(ctx, br1);
                let ia1: [2]JSValue = [br1, next_sib_lb];
                const ir1 = unsafe { JS_Call(ctx, ins_fn, parent_lb, 2, @ptrCast(&ia1[0])) };
                if (jsIsException(ir1)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir1);

                // Canonicalize collapsible ASCII spaces around br1 when white-space is normal
                const ws_lb = lbGetWhiteSpaceMode(ctx, parent_lb, alloc);
                if (ws_lb == 0) {
                    const prev_s = getPropCStr(ctx, br1, "previousSibling");
                    if (jsIsObj(prev_s) && getPropInt(ctx, prev_s, "nodeType", 0) == 3) {
                        const dv = getPropCStr(ctx, prev_s, "data");
                        let ps: []u8 = [];
                        if (!jsIsUndefined(dv) && !jsIsNull(dv)) {
                            if (s := valueToSlice(ctx, dv, alloc)) ps = s;
                        }
                        JS_FreeValue(ctx, dv);
                        defer if (ps.len > 0) alloc.free(ps);
                        let end_i = ps.len;
                        while (end_i > 0 && ps[end_i - 1] == ' ') : (end_i -= 1) {}
                        if (end_i == 0 && ps.len > 0) {
                            delRemoveChild(ctx, parent_lb, prev_s);
                        } else if (end_i < ps.len) {
                            unsafe { * = JS_SetPropertyStr(ctx, prev_s, "data", jsNewString(ctx, ps[0..end_i])); }
                        }
                    }
                    JS_FreeValue(ctx, prev_s);

                    const next_s = getPropCStr(ctx, br1, "nextSibling");
                    if (jsIsObj(next_s) && getPropInt(ctx, next_s, "nodeType", 0) == 3) {
                        const dv2 = getPropCStr(ctx, next_s, "data");
                        let ns_str: []u8 = [];
                        if (!jsIsUndefined(dv2) && !jsIsNull(dv2)) {
                            if (s := valueToSlice(ctx, dv2, alloc)) ns_str = s;
                        }
                        JS_FreeValue(ctx, dv2);
                        defer if (ns_str.len > 0) alloc.free(ns_str);

                        let all_spaces = ns_str.len > 0;
                        let si: usize = 0;
                        while (si < ns_str.len) : (si += 1) {
                            if (ns_str[si] != ' ') {
                                all_spaces = false;
                                break;
                            }
                        }
                        if (all_spaces && !hasFollowingVisibleContentInBlock(ctx, next_s, host_lb)) {
                            const updated_next = getPropCStr(ctx, next_s, "nextSibling");
                            delRemoveChild(ctx, parent_lb, next_s);
                            JS_FreeValue(ctx, next_sib_lb);
                            next_sib_lb = updated_next;
                        } else if (ns_str.len >= 2 && ns_str[0] == ' ' && ns_str[1] != ' ') {
                            const prev_after = getPropCStr(ctx, br1, "previousSibling");
                            const prev_is_elem = jsIsObj(prev_after) && getPropInt(ctx, prev_after, "nodeType", 0) == 1;
                            JS_FreeValue(ctx, prev_after);
                            if (prev_is_elem) {
                                let nb = std.ArrayListUnmanaged(u8).empty;
                                defer nb.deinit(alloc);
                                nb.appendSlice(alloc, "\xc2\xa0") catch {};
                                nb.appendSlice(alloc, ns_str[1..ns_str.len]) catch {};
                                unsafe { * = JS_SetPropertyStr(ctx, next_s, "data", jsNewString(ctx, nb.items)); }
                            }
                        }
                    }
                    JS_FreeValue(ctx, next_s);
                }

                let inserted_buf: [2]JSValue = [br1, jsUndefined()];
                let inserted_cnt: usize = 1;
                if (!hasFollowingVisibleContentInBlock(ctx, br1, host_lb)) {
                    const br2 = lbCreateBr(ctx, doc, ce_fn);
                    if (jsIsObj(br2)) {
                        const after_br1 = getPropCStr(ctx, br1, "nextSibling");
                        let ia2: [2]JSValue = [br2, after_br1];
                        const ir2 = unsafe { JS_Call(ctx, ins_fn, parent_lb, 2, @ptrCast(&ia2[0])) };
                        if (jsIsException(ir2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir2);
                        JS_FreeValue(ctx, after_br1);
                        inserted_buf[1] = br2;
                        inserted_cnt = 2;
                    }
                }
                pushInsertUndoEntry(ctx, st, parent_lb, inserted_buf[0..inserted_cnt], next_sib_lb);
                if (inserted_cnt == 2) JS_FreeValue(ctx, inserted_buf[1]);

                const sa_fn = getPropCStr(ctx, range, "setStartAfter");
                const col_fn = getPropCStr(ctx, range, "collapse");
                if (JS_IsFunction(ctx, sa_fn)) {
                    let saa: [1]JSValue = [br1];
                    const sar = unsafe { JS_Call(ctx, sa_fn, range, 1, @ptrCast(&saa[0])) };
                    if (jsIsException(sar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, sar);
                }
                if (JS_IsFunction(ctx, col_fn)) {
                    let ca_c: [1]JSValue = [jsBool(true)];
                    const cr = unsafe { JS_Call(ctx, col_fn, range, 1, @ptrCast(&ca_c[0])) };
                    if (jsIsException(cr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, cr);
                }
                JS_FreeValue(ctx, sa_fn);
                JS_FreeValue(ctx, col_fn);
                return true;
            }
        }
    }
    return false;
}

fn ihIsHeadingTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") || std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") || std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6");
}

fn ihIsInlineTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "abbr") || std.mem.eql(u8, tag, "acronym") ||
        std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "bdi") || std.mem.eql(u8, tag, "bdo") ||
        std.mem.eql(u8, tag, "big") || std.mem.eql(u8, tag, "blink") || std.mem.eql(u8, tag, "cite") ||
        std.mem.eql(u8, tag, "code") || std.mem.eql(u8, tag, "dfn") || std.mem.eql(u8, tag, "em") ||
        std.mem.eql(u8, tag, "font") || std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "label") || std.mem.eql(u8, tag, "mark") || std.mem.eql(u8, tag, "marquee") ||
        std.mem.eql(u8, tag, "nobr") || std.mem.eql(u8, tag, "q") || std.mem.eql(u8, tag, "rp") ||
        std.mem.eql(u8, tag, "rt") || std.mem.eql(u8, tag, "ruby") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "samp") || std.mem.eql(u8, tag, "small") || std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "strike") || std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "sub") ||
        std.mem.eql(u8, tag, "sup") || std.mem.eql(u8, tag, "tt") || std.mem.eql(u8, tag, "u") ||
        std.mem.eql(u8, tag, "var");
}

fn ihIsBlockChildTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "p") || std.mem.eql(u8, tag, "div") || ihIsHeadingTag(tag) ||
        std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "dl") ||
        std.mem.eql(u8, tag, "table") || std.mem.eql(u8, tag, "dir") || std.mem.eql(u8, tag, "address");
}

fn ihIsDisallowedParentForChild(parent_tag: []const u8, child_tag: []const u8): bool {
    if (std.mem.eql(u8, child_tag, "hr")) return hrIsDisallowedParentTag(parent_tag);
    if (std.mem.eql(u8, child_tag, "a")) return std.mem.eql(u8, parent_tag, "a");
    if (std.mem.eql(u8, child_tag, "nobr")) return std.mem.eql(u8, parent_tag, "nobr");
    if (std.mem.eql(u8, child_tag, "li")) return std.mem.eql(u8, parent_tag, "li");
    if (std.mem.eql(u8, child_tag, "dt") || std.mem.eql(u8, child_tag, "dd")) {
        return std.mem.eql(u8, parent_tag, "dt") || std.mem.eql(u8, parent_tag, "dd");
    }
    if (ihIsBlockChildTag(child_tag)) {
        if (std.mem.eql(u8, parent_tag, "p") || ihIsHeadingTag(parent_tag) || ihIsInlineTag(parent_tag)) return true;
        if (std.mem.eql(u8, parent_tag, "ol") || std.mem.eql(u8, parent_tag, "ul") || std.mem.eql(u8, parent_tag, "dir")) return true;
    }
    return false;
}

fn ihExtractInlineColor(ctx: *JSContext, elem: JSValue, tag: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    if (std.mem.eql(u8, tag, "font")) {
        const ga = getPropCStr(ctx, elem, "getAttribute");
        defer JS_FreeValue(ctx, ga);
        if (JS_IsFunction(ctx, ga)) {
            const k = jsNewString(ctx, "color");
            let a: [1]JSValue = [k];
            const cv = unsafe { JS_Call(ctx, ga, elem, 1, @ptrCast(&a[0])) };
            JS_FreeValue(ctx, k);
            if (!jsIsException(cv)) {
                defer JS_FreeValue(ctx, cv);
                if (!jsIsNull(cv) && !jsIsUndefined(cv)) {
                    if (s := valueToSlice(ctx, cv, alloc)) {
                        if (s.len > 0) return s;
                        alloc.free(s);
                    }
                }
            } else {
                * = JS_GetException(ctx);
            }
        }
    }
    const st_obj = getPropCStr(ctx, elem, "style");
    defer JS_FreeValue(ctx, st_obj);
    if (jsIsObj(st_obj)) {
        const cv2 = getPropCStr(ctx, st_obj, "color");
        defer JS_FreeValue(ctx, cv2);
        if (!jsIsNull(cv2) && !jsIsUndefined(cv2)) {
            if (s2 := valueToSlice(ctx, cv2, alloc)) {
                if (s2.len > 0) return s2;
                alloc.free(s2);
            }
        }
    }
    return null;
}

fn ihApplyColorToChildTextNodes(ctx: *JSContext, doc: JSValue, elem: JSValue, color_val: []const u8, style_with_css: bool) {
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, elem, &kids);
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 3) {
            if (getNodeTextLen(ctx, ch) > 0) {
                wrapNodeWithStyleOverride(ctx, doc, ch, "forecolor", color_val, style_with_css);
            }
        } else if (nt == 1 && !isBlockNodeForEditing(ctx, ch)) {
            wrapNodeWithStyleOverride(ctx, doc, ch, "forecolor", color_val, style_with_css);
        }
    }
}

fn ihFixDisallowedAncestors(ctx: *JSContext, doc: JSValue, node: JSValue, host: JSValue, style_with_css: bool, alloc: std.mem.Allocator) {
    if (!jsIsObj(node) || getPropInt(ctx, node, "nodeType", 0) != 1) return;
    const ctag = getNodeTagLower(ctx, node, alloc);
    defer if (ctag.len > 0) alloc.free(ctag);
    if (ctag.len == 0) return;

    let guard: usize = 0;
    while (guard < 64) : (guard += 1) {
        const parent = getPropCStr(ctx, node, "parentNode");
        if (!jsIsObj(parent) || (jsIsObj(host) && jsStrictEq(parent, host))) {
            JS_FreeValue(ctx, parent);
            break;
        }
        if (getPropInt(ctx, parent, "nodeType", 0) != 1 || !isNodeEditable(ctx, parent)) {
            JS_FreeValue(ctx, parent);
            break;
        }
        const ptag = getNodeTagLower(ctx, parent, alloc);
        const disallowed = ihIsDisallowedParentForChild(ptag, ctag);
        if (!disallowed) {
            if (ptag.len > 0) alloc.free(ptag);
            JS_FreeValue(ctx, parent);
            break;
        }

        const gp = getPropCStr(ctx, parent, "parentNode");
        if (!jsIsObj(gp)) {
            if (ptag.len > 0) alloc.free(ptag);
            JS_FreeValue(ctx, gp);
            JS_FreeValue(ctx, parent);
            break;
        }

        // Propagate inline color from split <font color> / <span style=color> into block child
        if (ihIsBlockChildTag(ctag) && (std.mem.eql(u8, ptag, "font") || std.mem.eql(u8, ptag, "span"))) {
            if (col_val := ihExtractInlineColor(ctx, parent, ptag, alloc)) {
                ihApplyColorToChildTextNodes(ctx, doc, node, col_val, style_with_css);
                alloc.free(col_val);
            }
        }
        if (ptag.len > 0) alloc.free(ptag);

        let pkids = std.ArrayListUnmanaged(JSValue).empty;
        collectNodeChildren(ctx, parent, &pkids);
        const idx = delGetIndexInParent(ctx, node, parent);
        if (idx < 0) {
            freeJSValueList(ctx, &pkids);
            JS_FreeValue(ctx, gp);
            JS_FreeValue(ctx, parent);
            break;
        }
        const uidx: usize = @intCast(idx);
        const p_next = getPropCStr(ctx, parent, "nextSibling");

        if (uidx == 0) {
            fbInsertBefore(ctx, gp, node, parent);
        } else if (uidx + 1 >= pkids.items.len) {
            fbInsertBefore(ctx, gp, node, p_next);
        } else {
            const right_clone = rfCloneShallowWithoutId(ctx, parent);
            if (jsIsObj(right_clone)) {
                let k: usize = uidx + 1;
                while (k < pkids.items.len) : (k += 1) {
                    delAppendChild(ctx, right_clone, pkids.items[k]);
                }
                fbInsertBefore(ctx, gp, node, p_next);
                fbInsertBefore(ctx, gp, right_clone, p_next);
                JS_FreeValue(ctx, right_clone);
            } else {
                fbInsertBefore(ctx, gp, node, p_next);
            }
        }

        const p_fc = getPropCStr(ctx, parent, "firstChild");
        const p_empty = !jsIsObj(p_fc);
        JS_FreeValue(ctx, p_fc);
        if (p_empty) delRemoveChild(ctx, gp, parent);

        JS_FreeValue(ctx, p_next);
        freeJSValueList(ctx, &pkids);
        JS_FreeValue(ctx, gp);
        JS_FreeValue(ctx, parent);
    }
}

fn ihHasAncestorTag(ctx: *JSContext, node: JSValue, stop_at_host: bool, host: JSValue, want_tag: []const u8, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const matched = std.mem.eql(u8, tag, want_tag);
            if (tag.len > 0) alloc.free(tag);
            if (matched) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        if (stop_at_host && jsIsObj(host) && jsStrictEq(cur, host)) {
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

fn ihHasEditableListAncestor(ctx: *JSContext, node: JSValue, host: JSValue, alloc: std.mem.Allocator): bool {
    let cur = JS_DupValue(ctx, node);
    let g: usize = 0;
    while (jsIsObj(cur) && g < 64) : (g += 1) {
        if (getPropInt(ctx, cur, "nodeType", 0) == 1 && isNodeEditable(ctx, cur)) {
            const tag = getNodeTagLower(ctx, cur, alloc);
            const is_l = std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "ul") ||
                std.mem.eql(u8, tag, "dir") || std.mem.eql(u8, tag, "menu");
            if (tag.len > 0) alloc.free(tag);
            if (is_l) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        if (jsIsObj(host) && jsStrictEq(cur, host)) {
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

fn ihNodeIsVisible(ctx: *JSContext, node: JSValue, ws_mode: u8, alloc: std.mem.Allocator): bool {
    if (!jsIsObj(node)) return false;
    const nt = getPropInt(ctx, node, "nodeType", 0);
    if (nt == 1) return true;
    if (nt == 3) {
        const dv = getPropCStr(ctx, node, "data");
        defer JS_FreeValue(ctx, dv);
        if (s := valueToSlice(ctx, dv, alloc)) {
            defer alloc.free(s);
            if (ws_mode != 0) return s.len > 0;
            return !isAllAsciiWhitespace(s);
        }
    }
    return false;
}

fn ihListHasVisibleContent(ctx: *JSContext, kids: *const std.ArrayListUnmanaged(JSValue), ws_mode: u8, alloc: std.mem.Allocator): bool {
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        if (ihNodeIsVisible(ctx, kids.items[i], ws_mode, alloc)) return true;
    }
    return false;
}

// Find a single placeholder <br> inside `blk` (possibly wrapped in a single inline element like <span><br></span>)
// Returns null if `blk` has any other visible content or more than one <br>.
fn ihFindSinglePlaceholderBr(ctx: *JSContext, blk: JSValue, alloc: std.mem.Allocator): JSValue {
    if (!jsIsObj(blk)) return jsNull();
    let found = jsNull();
    let count: usize = 0;

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, blk, &kids);

    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const ch = kids.items[i];
        const nt = getPropInt(ctx, ch, "nodeType", 0);
        if (nt == 8) continue; // comment
        if (nt == 3) {
            const dv = getPropCStr(ctx, ch, "data");
            let all_ws = true;
            if (s := valueToSlice(ctx, dv, alloc)) {
                all_ws = isAllAsciiWhitespace(s);
                alloc.free(s);
            }
            JS_FreeValue(ctx, dv);
            if (!all_ws) {
                JS_FreeValue(ctx, found);
                return jsNull();
            }
            continue;
        }
        if (nt == 1) {
            if (delIsBrNode(ctx, ch, alloc)) {
                count += 1;
                if (count > 1) {
                    JS_FreeValue(ctx, found);
                    return jsNull();
                }
                found = JS_DupValue(ctx, ch);
                continue;
            }
            if (!isBlockNodeForEditing(ctx, ch) && !delIsVoidLeafTag(ctx, ch, alloc)) {
                const inner_br = ihFindSinglePlaceholderBr(ctx, ch, alloc);
                if (!jsIsObj(inner_br)) {
                    JS_FreeValue(ctx, found);
                    return jsNull();
                }
                count += 1;
                if (count > 1) {
                    JS_FreeValue(ctx, inner_br);
                    JS_FreeValue(ctx, found);
                    return jsNull();
                }
                found = inner_br;
                continue;
            }
            JS_FreeValue(ctx, found);
            return jsNull();
        }
    }
    return found;
}

fn ihBlockHasAnyVisibleContent(ctx: *JSContext, blk: JSValue, ws_mode: u8, alloc: std.mem.Allocator): bool {
    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, blk, &kids);
    return ihListHasVisibleContent(ctx, &kids, ws_mode, alloc);
}

fn performInsertHtml(ctx: *JSContext, doc: JSValue, range: JSValue, html_val: []const u8, style_with_css: bool, default_sep: []const u8): bool {
    const alloc = std.heap.c_allocator;
    const ce_fn = getPropCStr(ctx, doc, "createElement");
    defer JS_FreeValue(ctx, ce_fn);
    if (!JS_IsFunction(ctx, ce_fn)) return false;

    const sc_init = getPropCStr(ctx, range, "startContainer");
    const host_ih = getEditingHost(ctx, sc_init);
    JS_FreeValue(ctx, sc_init);
    defer JS_FreeValue(ctx, host_ih);

    callRangeDeleteContents(ctx, range);
    lbPruneEmptyInlinesAroundRange(ctx, range, host_ih, alloc);

    // If collapsed at start/end of an inline element adjacent to a non-editable child, step outside the inline element
    {
        const sc_e = getPropCStr(ctx, range, "startContainer");
        const so_e = getPropInt(ctx, range, "startOffset", 0);
        if (jsIsObj(sc_e) && getPropInt(ctx, sc_e, "nodeType", 0) == 1 &&
            !jsStrictEq(sc_e, host_ih) && !isBlockNodeForEditing(ctx, sc_e) && isNodeEditable(ctx, sc_e))
        {
            const p_e = getPropCStr(ctx, sc_e, "parentNode");
            if (jsIsObj(p_e)) {
                const cnt_e = delGetChildCount(ctx, sc_e);
                if (so_e == 0 && cnt_e > 0) {
                    const fc_e = delGetChildAt(ctx, sc_e, 0);
                    if (jsIsObj(fc_e) && !isNodeEditable(ctx, fc_e)) {
                        const idx_e = delGetIndexInParent(ctx, sc_e, p_e);
                        setRangeEndpoints(ctx, range, p_e, idx_e, p_e, idx_e);
                    }
                    JS_FreeValue(ctx, fc_e);
                } else if (so_e >= cnt_e && cnt_e > 0) {
                    const lc_e = delGetChildAt(ctx, sc_e, cnt_e - 1);
                    if (jsIsObj(lc_e) && !isNodeEditable(ctx, lc_e)) {
                        const idx_e = delGetIndexInParent(ctx, sc_e, p_e);
                        setRangeEndpoints(ctx, range, p_e, idx_e + 1, p_e, idx_e + 1);
                    }
                    JS_FreeValue(ctx, lc_e);
                }
            }
            JS_FreeValue(ctx, p_e);
        }
        JS_FreeValue(ctx, sc_e);
    }

    // Strip NUL bytes from html_val
    let clean_buf = std.ArrayListUnmanaged(u8).empty;
    defer clean_buf.deinit(alloc);
    let has_nul = false;
    let hi: usize = 0;
    while (hi < html_val.len) : (hi += 1) {
        if (html_val[hi] == 0) {
            has_nul = true;
            break;
        }
    }
    let eff_html = html_val;
    if (has_nul) {
        let hj: usize = 0;
        while (hj < html_val.len) : (hj += 1) {
            if (html_val[hj] != 0) clean_buf.append(alloc, html_val[hj]) catch {};
        }
        eff_html = clean_buf.items;
    }

    const dj = jsNewString(ctx, "div");
    let ca: [1]JSValue = [dj];
    const tmp = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&ca[0])) };
    JS_FreeValue(ctx, dj);
    if (jsIsException(tmp)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tmp);
    unsafe { * = JS_SetPropertyStr(ctx, tmp, "innerHTML", jsNewString(ctx, eff_html)); }

    let kids = std.ArrayListUnmanaged(JSValue).empty;
    defer freeJSValueList(ctx, &kids);
    collectNodeChildren(ctx, tmp, &kids);

    const cur_sc = getPropCStr(ctx, range, "startContainer");
    const cur_so = getPropInt(ctx, range, "startOffset", 0);
    defer JS_FreeValue(ctx, cur_sc);
    const ws_mode = lbGetWhiteSpaceMode(ctx, cur_sc, alloc);
    const kids_has_vis = ihListHasVisibleContent(ctx, &kids, ws_mode, alloc);
    const blk = lbFindNearestBlockInHost(ctx, cur_sc, host_ih);
    defer JS_FreeValue(ctx, blk);

    // Handle white-space: pre / pre-line placeholder "\n" and collapsible trailing space in pre-line
    if (kids_has_vis && (ws_mode == 1 || ws_mode == 2) && getPropInt(ctx, cur_sc, "nodeType", 0) == 3) {
        const dv = getPropCStr(ctx, cur_sc, "data");
        let ts: []u8 = [];
        if (!jsIsUndefined(dv) && !jsIsNull(dv)) {
            if (s := valueToSlice(ctx, dv, alloc)) ts = s;
        }
        JS_FreeValue(ctx, dv);
        defer if (ts.len > 0) alloc.free(ts);
        if (std.mem.eql(u8, ts, "\n") && cur_so == 0) {
            const p_t = getPropCStr(ctx, cur_sc, "parentNode");
            if (jsIsObj(p_t) && delGetChildCount(ctx, p_t) == 1) {
                delRemoveChild(ctx, p_t, cur_sc);
                setRangeEndpoints(ctx, range, p_t, 0, p_t, 0);
            }
            JS_FreeValue(ctx, p_t);
        } else if (ws_mode == 2 && cur_so > 0) {
            const byte_off = utf16OffsetToUtf8Byte(ts, cur_so);
            if (byte_off > 0 && byte_off <= ts.len && ts[byte_off - 1] == ' ' &&
                byte_off < ts.len && ts[byte_off] == '\n')
            {
                let nb = std.ArrayListUnmanaged(u8).empty;
                defer nb.deinit(alloc);
                nb.appendSlice(alloc, ts[0 .. byte_off - 1]) catch {};
                nb.appendSlice(alloc, ts[byte_off..ts.len]) catch {};
                unsafe { * = JS_SetPropertyStr(ctx, cur_sc, "data", jsNewString(ctx, nb.items)); }
                setRangeEndpoints(ctx, range, cur_sc, cur_so - 1, cur_sc, cur_so - 1);
            }
        }
    }

    // Handle inserting <ul>/<ol> into an empty <li> inside <ul>/<ol> -> merge list items into outer list
    if (kids.items.len == 1 && getPropInt(ctx, kids.items[0], "nodeType", 0) == 1) {
        const ktag = getNodeTagLower(ctx, kids.items[0], alloc);
        const k_is_list = std.mem.eql(u8, ktag, "ul") || std.mem.eql(u8, ktag, "ol");
        if (ktag.len > 0) alloc.free(ktag);
        if (k_is_list && jsIsObj(blk)) {
            const btag = getNodeTagLower(ctx, blk, alloc);
            const b_is_li = std.mem.eql(u8, btag, "li");
            if (btag.len > 0) alloc.free(btag);
            if (b_is_li) {
                const ph_li = ihFindSinglePlaceholderBr(ctx, blk, alloc);
                const li_empty = delGetChildCount(ctx, blk) == 0 || jsIsObj(ph_li);
                JS_FreeValue(ctx, ph_li);
                if (li_empty) {
                    const outer_list = getPropCStr(ctx, blk, "parentNode");
                    defer JS_FreeValue(ctx, outer_list);
                    if (jsIsObj(outer_list) && getPropInt(ctx, outer_list, "nodeType", 0) == 1) {
                        const otag = getNodeTagLower(ctx, outer_list, alloc);
                        const o_is_list = std.mem.eql(u8, otag, "ul") || std.mem.eql(u8, otag, "ol");
                        if (otag.len > 0) alloc.free(otag);
                        if (o_is_list) {
                            let lkids = std.ArrayListUnmanaged(JSValue).empty;
                            defer freeJSValueList(ctx, &lkids);
                            collectNodeChildren(ctx, kids.items[0], &lkids);
                            let li_i: usize = 0;
                            while (li_i < lkids.items.len) : (li_i += 1) {
                                fbInsertBefore(ctx, outer_list, lkids.items[li_i], blk);
                            }
                            delRemoveChild(ctx, outer_list, blk);
                            if (lkids.items.len > 0) {
                                const last_li = lkids.items[lkids.items.len - 1];
                                const lc_cnt = delGetChildCount(ctx, last_li);
                                setRangeEndpoints(ctx, range, last_li, lc_cnt, last_li, lc_cnt);
                            }
                            return true;
                        }
                    }
                }
            }
        }
    }

    // Handle single placeholder <br> in block
    if (jsIsObj(blk) && !jsStrictEq(blk, host_ih)) {
        const ph_br = ihFindSinglePlaceholderBr(ctx, blk, alloc);
        if (jsIsObj(ph_br)) {
            defer JS_FreeValue(ctx, ph_br);
            const ph_p = getPropCStr(ctx, ph_br, "parentNode");
            defer JS_FreeValue(ctx, ph_p);
            const cur_sc2 = getPropCStr(ctx, range, "startContainer");
            const cur_so2 = getPropInt(ctx, range, "startOffset", 0);
            defer JS_FreeValue(ctx, cur_sc2);

            // Check if caret is right after inline wrapper containing ph_br (e.g. <span><br></span>{})
            let inserted_into_wrap = false;
            if (jsIsObj(ph_p) && !jsStrictEq(ph_p, blk) && jsStrictEq(cur_sc2, blk) && cur_so2 > 0) {
                const prev_ch = delGetChildAt(ctx, blk, cur_so2 - 1);
                const is_after_wrap = jsIsObj(prev_ch) && jsStrictEq(prev_ch, ph_p);
                JS_FreeValue(ctx, prev_ch);
                if (is_after_wrap) {
                    let ki: usize = 0;
                    while (ki < kids.items.len) : (ki += 1) {
                        fbInsertBefore(ctx, ph_p, kids.items[ki], ph_br);
                    }
                    if (kids_has_vis) {
                        delRemoveChild(ctx, ph_p, ph_br);
                    }
                    inserted_into_wrap = true;
                }
            }
            if (inserted_into_wrap) return true;

            // Otherwise remove placeholder <br> (and its inline wrapper if wrapper != blk)
            if (jsIsObj(ph_p)) {
                if (!jsStrictEq(ph_p, blk)) {
                    const wp = getPropCStr(ctx, ph_p, "parentNode");
                    if (jsIsObj(wp)) {
                        const w_idx = delGetIndexInParent(ctx, ph_p, wp);
                        delRemoveChild(ctx, wp, ph_p);
                        if (jsStrictEq(cur_sc2, wp) && cur_so2 > w_idx && w_idx >= 0) {
                            setRangeEndpoints(ctx, range, wp, cur_so2 - 1, wp, cur_so2 - 1);
                        }
                    }
                    JS_FreeValue(ctx, wp);
                } else {
                    const b_idx = delGetIndexInParent(ctx, ph_br, blk);
                    delRemoveChild(ctx, blk, ph_br);
                    if (jsStrictEq(cur_sc2, blk) && cur_so2 > b_idx && b_idx >= 0) {
                        setRangeEndpoints(ctx, range, blk, cur_so2 - 1, blk, cur_so2 - 1);
                    }
                }
            }
        }
    }

    // Insert each child node with <pre> unwrapping, orphan <li>/<dt>/<dd> fixup, and disallowed ancestor splitting
    let i: usize = 0;
    while (i < kids.items.len) : (i += 1) {
        const kn = kids.items[i];
        const kn_nt = getPropInt(ctx, kn, "nodeType", 0);
        if (kn_nt == 1) {
            const ktag = getNodeTagLower(ctx, kn, alloc);
            defer if (ktag.len > 0) alloc.free(ktag);

            const r_sc = getPropCStr(ctx, range, "startContainer");
            defer JS_FreeValue(ctx, r_sc);

            if (std.mem.eql(u8, ktag, "pre") && ihHasAncestorTag(ctx, r_sc, false, host_ih, "pre", alloc)) {
                let pkids = std.ArrayListUnmanaged(JSValue).empty;
                defer freeJSValueList(ctx, &pkids);
                collectNodeChildren(ctx, kn, &pkids);
                let pi: usize = 0;
                while (pi < pkids.items.len) : (pi += 1) {
                    performInsertNodeAtRange(ctx, range, pkids.items[pi]);
                }
                continue;
            }

            if (std.mem.eql(u8, ktag, "li") && !ihHasEditableListAncestor(ctx, r_sc, host_ih, alloc)) {
                const sep_tag: []const u8 = if (std.mem.eql(u8, default_sep, "p")) "p" else "div";
                const sj = jsNewString(ctx, sep_tag);
                let sa: [1]JSValue = [sj];
                const rep = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sa[0])) };
                JS_FreeValue(ctx, sj);
                if (!jsIsException(rep)) {
                    defer JS_FreeValue(ctx, rep);
                    let lkids = std.ArrayListUnmanaged(JSValue).empty;
                    defer freeJSValueList(ctx, &lkids);
                    collectNodeChildren(ctx, kn, &lkids);
                    let li_k: usize = 0;
                    while (li_k < lkids.items.len) : (li_k += 1) {
                        delAppendChild(ctx, rep, lkids.items[li_k]);
                    }
                    performInsertNodeAtRange(ctx, range, rep);
                    ihFixDisallowedAncestors(ctx, doc, rep, host_ih, style_with_css, alloc);
                    const sa_fn = getPropCStr(ctx, range, "setStartAfter");
                    const col = getPropCStr(ctx, range, "collapse");
                    if (JS_IsFunction(ctx, sa_fn)) {
                        let a1: [1]JSValue = [rep];
                        const r1 = unsafe { JS_Call(ctx, sa_fn, range, 1, @ptrCast(&a1[0])) };
                        if (jsIsException(r1)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r1);
                    }
                    if (JS_IsFunction(ctx, col)) {
                        let a2: [1]JSValue = [jsBool(true)];
                        const r2 = unsafe { JS_Call(ctx, col, range, 1, @ptrCast(&a2[0])) };
                        if (jsIsException(r2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r2);
                    }
                    JS_FreeValue(ctx, sa_fn);
                    JS_FreeValue(ctx, col);
                    continue;
                } else {
                    * = JS_GetException(ctx);
                }
            }

            if ((std.mem.eql(u8, ktag, "dt") || std.mem.eql(u8, ktag, "dd")) &&
                !ihHasAncestorTag(ctx, r_sc, true, host_ih, "dl", alloc))
            {
                const dlj = jsNewString(ctx, "dl");
                let dla: [1]JSValue = [dlj];
                const dl_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&dla[0])) };
                JS_FreeValue(ctx, dlj);
                if (!jsIsException(dl_el)) {
                    defer JS_FreeValue(ctx, dl_el);
                    delAppendChild(ctx, dl_el, kn);
                    performInsertNodeAtRange(ctx, range, dl_el);
                    ihFixDisallowedAncestors(ctx, doc, dl_el, host_ih, style_with_css, alloc);
                    const sa_fn = getPropCStr(ctx, range, "setStartAfter");
                    const col = getPropCStr(ctx, range, "collapse");
                    if (JS_IsFunction(ctx, sa_fn)) {
                        let a1: [1]JSValue = [dl_el];
                        const r1 = unsafe { JS_Call(ctx, sa_fn, range, 1, @ptrCast(&a1[0])) };
                        if (jsIsException(r1)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r1);
                    }
                    if (JS_IsFunction(ctx, col)) {
                        let a2: [1]JSValue = [jsBool(true)];
                        const r2 = unsafe { JS_Call(ctx, col, range, 1, @ptrCast(&a2[0])) };
                        if (jsIsException(r2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r2);
                    }
                    JS_FreeValue(ctx, sa_fn);
                    JS_FreeValue(ctx, col);
                    continue;
                } else {
                    * = JS_GetException(ctx);
                }
            }

            performInsertNodeAtRange(ctx, range, kn);
            ihFixDisallowedAncestors(ctx, doc, kn, host_ih, style_with_css, alloc);
            const sa_fn = getPropCStr(ctx, range, "setStartAfter");
            const col = getPropCStr(ctx, range, "collapse");
            if (JS_IsFunction(ctx, sa_fn)) {
                let a1: [1]JSValue = [kn];
                const r1 = unsafe { JS_Call(ctx, sa_fn, range, 1, @ptrCast(&a1[0])) };
                if (jsIsException(r1)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r1);
            }
            if (JS_IsFunction(ctx, col)) {
                let a2: [1]JSValue = [jsBool(true)];
                const r2 = unsafe { JS_Call(ctx, col, range, 1, @ptrCast(&a2[0])) };
                if (jsIsException(r2)) * = JS_GetException(ctx) else JS_FreeValue(ctx, r2);
            }
            JS_FreeValue(ctx, sa_fn);
            JS_FreeValue(ctx, col);
        } else {
            performInsertNodeAtRange(ctx, range, kn);
        }
    }

    // If we inserted only invisible content into a block that now has no visible content, append placeholder <br>
    if (!kids_has_vis && jsIsObj(blk) && !jsStrictEq(blk, host_ih) && listIsInSubtree(ctx, host_ih, blk)) {
        if (!ihBlockHasAnyVisibleContent(ctx, blk, ws_mode, alloc)) {
            const ph = lbCreateBr(ctx, doc, ce_fn);
            if (jsIsObj(ph)) {
                delAppendChild(ctx, blk, ph);
                JS_FreeValue(ctx, ph);
            }
        }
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
        syncOverridesWithRange(ctx, st, range);

        const r_sc = getPropCStr(ctx, range, "startContainer");
        const r_ec = getPropCStr(ctx, range, "endContainer");
        defer JS_FreeValue(ctx, r_sc);
        defer JS_FreeValue(ctx, r_ec);
        const r_so = getPropInt(ctx, range, "startOffset", 0);
        const r_eo = getPropInt(ctx, range, "endOffset", 0);
        if (jsStrictEq(r_sc, r_ec) && r_so == r_eo) {
            if (ov := getStyleOverride(ctx, st, cmd)) {
                return jsBool(ov);
            }
            return jsBool(isNodeStyledForCommand(ctx, r_sc, cmd));
        }

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);

        let any_editable = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            any_editable = true;
            if (!isNodeStyledForCommand(ctx, t, cmd)) return jsBool(false);
        }
        if (!any_editable) {
            if (ov := getStyleOverride(ctx, st, cmd)) {
                return jsBool(ov);
            }
            return jsBool(isNodeStyledForCommand(ctx, r_sc, cmd));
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
        collectRangeAlignNodes(ctx, range, &texts);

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
    if (isToggleListCommand(cmd)) {
        const target_tag = listCmdTargetTag(cmd);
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
            return jsBool(isNodeInListTag(ctx, sc, target_tag, alloc));
        }
        let any_editable = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (!isNodeEditable(ctx, texts.items[i])) continue;
            if (isInvisibleWhitespaceTextNode(ctx, texts.items[i])) continue;
            any_editable = true;
            if (!isNodeInListTag(ctx, texts.items[i], target_tag, alloc)) return jsBool(false);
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

        const is_sub_sup = std.mem.eql(u8, cmd, "subscript") || std.mem.eql(u8, cmd, "superscript");
        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        if (is_sub_sup && texts.items.len == 0) {
            const sc_i = getPropCStr(ctx, range, "startContainer");
            defer JS_FreeValue(ctx, sc_i);
            if (isNodeEditable(ctx, sc_i) && getVerticalAlignState(ctx, sc_i) == 3) {
                return jsBool(true);
            }
            return jsBool(false);
        }
        if (!is_sub_sup && texts.items.len < 2) return jsBool(false);

        let has_true = false;
        let has_false = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            if (is_sub_sup && getVerticalAlignState(ctx, t) == 3) return jsBool(true);
            if (isNodeStyledForCommand(ctx, t, cmd)) has_true = true else has_false = true;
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
        collectRangeAlignNodes(ctx, range, &texts);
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
    if (isToggleListCommand(cmd)) {
        const target_tag = listCmdTargetTag(cmd);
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
            if (isInvisibleWhitespaceTextNode(ctx, texts.items[i])) continue;
            if (isNodeInListTag(ctx, texts.items[i], target_tag, alloc)) {
                has_true = true;
            } else {
                has_false = true;
            }
            if (has_true && has_false) return jsBool(true);
        }
    }
    if (std.mem.eql(u8, cmd, "fontname") || std.mem.eql(u8, cmd, "fontsize") ||
        std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") ||
        std.mem.eql(u8, cmd, "hilitecolor"))
    {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        if (texts.items.len < 2) return jsBool(false);

        let first_val: []u8 = [];
        defer if (first_val.len > 0) alloc.free(first_val);
        let have_first = false;
        const is_bg = std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor");
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            let cur_val: []u8 = [];
            if (std.mem.eql(u8, cmd, "fontname")) {
                if (v := getNodeFontNameValue(ctx, t, alloc)) cur_val = v;
            } else if (std.mem.eql(u8, cmd, "fontsize")) {
                cur_val = alloc.dupe(u8, getNodeFontSizeIndetermKey(ctx, t, alloc)) catch [];
            } else {
                if (v := getNodeColorValue(ctx, t, is_bg, alloc)) cur_val = v;
            }
            if (!have_first) {
                first_val = cur_val;
                have_first = true;
            } else {
                const is_color_ind = std.mem.eql(u8, cmd, "forecolor") || is_bg;
                const diff = if (is_color_ind) !colorsMatchCss(first_val, cur_val) else !std.ascii.eqlIgnoreCase(first_val, cur_val);
                if (cur_val.len > 0) alloc.free(cur_val);
                if (diff) return jsBool(true);
            }
        }
    }
    if (std.mem.eql(u8, cmd, "formatblock")) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsBool(false);

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        if (texts.items.len < 2) return jsBool(false);

        let first_val: []u8 = [];
        defer if (first_val.len > 0) alloc.free(first_val);
        let have_first = false;
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            let cur_val: []u8 = [];
            if (fb := getNodeFormatBlockValue(ctx, t, alloc)) cur_val = fb;
            if (!have_first) {
                first_val = cur_val;
                have_first = true;
            } else {
                const diff = !std.mem.eql(u8, first_val, cur_val);
                if (cur_val.len > 0) alloc.free(cur_val);
                if (diff) return jsBool(true);
            }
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
    if (isToggleListCommand(cmd)) {
        return jsNewString(ctx, "");
    }
    if (isJustifyCommand(cmd)) {
        const range = getActiveEditingRange(ctx, this_val);
        defer JS_FreeValue(ctx, range);
        if (!jsIsObj(range)) return jsNewString(ctx, "");

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeAlignNodes(ctx, range, &texts);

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
        syncOverridesWithRange(ctx, st, range);
        const sc_o = getPropCStr(ctx, range, "startContainer");
        const ec_o = getPropCStr(ctx, range, "endContainer");
        const is_col = jsStrictEq(sc_o, ec_o) && getPropInt(ctx, range, "startOffset", 0) == getPropInt(ctx, range, "endOffset", 0);
        JS_FreeValue(ctx, sc_o);
        JS_FreeValue(ctx, ec_o);
        if (is_col || !rangeHasEditableTextNodes(ctx, range)) {
            if (ov := getValueOverrideSlice(ctx, st, "fontname", alloc)) {
                defer alloc.free(ov);
                return jsNewString(ctx, ov);
            }
        }
        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let target_node = jsNull();
        let fallback_editable = jsNull();
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                if (!jsIsObj(fallback_editable)) fallback_editable = JS_DupValue(ctx, texts.items[i]);
                if (!isInvisibleWhitespaceTextNode(ctx, texts.items[i])) {
                    target_node = JS_DupValue(ctx, texts.items[i]);
                    break;
                }
            }
        }
        if (!jsIsObj(target_node) && jsIsObj(fallback_editable)) {
            target_node = JS_DupValue(ctx, fallback_editable);
        }
        JS_FreeValue(ctx, fallback_editable);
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
        syncOverridesWithRange(ctx, st, range);
        const sc_o = getPropCStr(ctx, range, "startContainer");
        const ec_o = getPropCStr(ctx, range, "endContainer");
        const is_col = jsStrictEq(sc_o, ec_o) && getPropInt(ctx, range, "startOffset", 0) == getPropInt(ctx, range, "endOffset", 0);
        JS_FreeValue(ctx, sc_o);
        JS_FreeValue(ctx, ec_o);
        if (is_col || !rangeHasEditableTextNodes(ctx, range)) {
            if (ov := getValueOverrideSlice(ctx, st, "fontsize", alloc)) {
                defer alloc.free(ov);
                return jsNewString(ctx, ov);
            }
        }
        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let target_node = jsNull();
        let fallback_editable = jsNull();
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                if (!jsIsObj(fallback_editable)) fallback_editable = JS_DupValue(ctx, texts.items[i]);
                if (!isInvisibleWhitespaceTextNode(ctx, texts.items[i])) {
                    target_node = JS_DupValue(ctx, texts.items[i]);
                    break;
                }
            }
        }
        if (!jsIsObj(target_node) && jsIsObj(fallback_editable)) {
            target_node = JS_DupValue(ctx, fallback_editable);
        }
        JS_FreeValue(ctx, fallback_editable);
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
        syncOverridesWithRange(ctx, st, range);
        const sc_o = getPropCStr(ctx, range, "startContainer");
        const ec_o = getPropCStr(ctx, range, "endContainer");
        const is_col = jsStrictEq(sc_o, ec_o) && getPropInt(ctx, range, "startOffset", 0) == getPropInt(ctx, range, "endOffset", 0);
        JS_FreeValue(ctx, sc_o);
        JS_FreeValue(ctx, ec_o);
        if (is_col || !rangeHasEditableTextNodes(ctx, range)) {
            if (ov := getValueOverrideSlice(ctx, st, cmd, alloc)) {
                defer alloc.free(ov);
                const norm = normalizeColorForCommand(ov, alloc);
                if (norm.len > 0) {
                    defer alloc.free(norm);
                    return jsNewString(ctx, norm);
                }
                return jsNewString(ctx, ov);
            }
        }
        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let target_node = jsNull();
        let fallback_editable = jsNull();
        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            if (isNodeEditable(ctx, texts.items[i])) {
                if (!jsIsObj(fallback_editable)) fallback_editable = JS_DupValue(ctx, texts.items[i]);
                if (!isInvisibleWhitespaceTextNode(ctx, texts.items[i])) {
                    target_node = JS_DupValue(ctx, texts.items[i]);
                    break;
                }
            }
        }
        if (!jsIsObj(target_node) && jsIsObj(fallback_editable)) {
            target_node = JS_DupValue(ctx, fallback_editable);
        }
        JS_FreeValue(ctx, fallback_editable);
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

fn getOrInitStackProp(ctx: *JSContext, st: JSValue, prop_name: [*:0]const u8): JSValue {
    const existing = getPropCStr(ctx, st, prop_name);
    if (jsIsObj(existing)) return existing;
    JS_FreeValue(ctx, existing);
    const arr = JS_NewArray(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, st, prop_name, JS_DupValue(ctx, arr)); }
    return arr;
}

fn isNodeConnectedToDoc(ctx: *JSContext, node: JSValue, doc: JSValue): bool {
    if (!jsIsObj(node)) return false;
    let cur = JS_DupValue(ctx, node);
    let steps: usize = 0;
    while (jsIsObj(cur) && steps < 512) : (steps += 1) {
        if (jsIsObj(doc) && jsStrictEq(cur, doc)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        if (getPropInt(ctx, cur, "nodeType", 0) == 9) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const next = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn hasFollowingVisibleContentInBlock(ctx: *JSContext, node: JSValue, host: JSValue): bool {
    let cur = JS_DupValue(ctx, node);
    let steps: usize = 0;
    while (jsIsObj(cur) && steps < 256) : (steps += 1) {
        let sib = getPropCStr(ctx, cur, "nextSibling");
        while (jsIsObj(sib)) {
            const nt = getPropInt(ctx, sib, "nodeType", 0);
            if (nt == 1) {
                if (isBlockNodeForEditing(ctx, sib)) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
                JS_FreeValue(ctx, sib);
                JS_FreeValue(ctx, cur);
                return true;
            }
            if (nt == 3) {
                const ws_m = lbGetWhiteSpaceMode(ctx, sib, std.heap.c_allocator);
                if (getNodeTextLen(ctx, sib) > 0 && (ws_m != 0 || !isInvisibleWhitespaceTextNode(ctx, sib))) {
                    JS_FreeValue(ctx, sib);
                    JS_FreeValue(ctx, cur);
                    return true;
                }
            }
            const ns = getPropCStr(ctx, sib, "nextSibling");
            JS_FreeValue(ctx, sib);
            sib = ns;
        }
        JS_FreeValue(ctx, sib);
        const parent = getPropCStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = parent;
        if (!jsIsObj(cur)) break;
        if (jsIsObj(host) && jsStrictEq(cur, host)) break;
        if (isBlockNodeForEditing(ctx, cur)) break;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn pushInsertUndoEntry(ctx: *JSContext, st: JSValue, parent: JSValue, nodes: []const JSValue, next_sib: JSValue) {
    const undo_stack = getOrInitStackProp(ctx, st, "undoStack");
    defer JS_FreeValue(ctx, undo_stack);
    const entry = JS_NewObject(ctx);
    const arr = JS_NewArray(ctx);
    let idx: usize = 0;
    while (idx < nodes.len) : (idx += 1) {
        unsafe { * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(idx)), JS_DupValue(ctx, nodes[idx])); }
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, entry, "parent", JS_DupValue(ctx, parent));
        * = JS_SetPropertyStr(ctx, entry, "nodes", arr);
        * = JS_SetPropertyStr(ctx, entry, "nextSibling", JS_DupValue(ctx, next_sib));
    }
    const push_fn = getPropCStr(ctx, undo_stack, "push");
    if (JS_IsFunction(ctx, push_fn)) {
        let pa: [1]JSValue = [entry];
        const pr = unsafe { JS_Call(ctx, push_fn, undo_stack, 1, @ptrCast(&pa[0])) };
        if (jsIsException(pr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, pr);
    }
    JS_FreeValue(ctx, push_fn);
    JS_FreeValue(ctx, entry);
    // Clear redoStack on new edit
    const empty_redo = JS_NewArray(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, st, "redoStack", empty_redo); }
}

fn performUndoOrRedo(ctx: *JSContext, doc: JSValue, st: JSValue, is_redo: bool): bool {
    const src_stack = if (is_redo) getOrInitStackProp(ctx, st, "redoStack") else getOrInitStackProp(ctx, st, "undoStack");
    const dst_stack = if (is_redo) getOrInitStackProp(ctx, st, "undoStack") else getOrInitStackProp(ctx, st, "redoStack");
    defer JS_FreeValue(ctx, src_stack);
    defer JS_FreeValue(ctx, dst_stack);

    const slen = getPropInt(ctx, src_stack, "length", 0);
    if (slen <= 0) return false;

    const pop_fn = getPropCStr(ctx, src_stack, "pop");
    defer JS_FreeValue(ctx, pop_fn);
    if (!JS_IsFunction(ctx, pop_fn)) return false;
    let dummy: [1]JSValue = [jsUndefined()];
    const entry = unsafe { JS_Call(ctx, pop_fn, src_stack, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(entry)) {
        * = JS_GetException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, entry);
    if (!jsIsObj(entry)) return false;

    const parent = getPropCStr(ctx, entry, "parent");
    const nodes = getPropCStr(ctx, entry, "nodes");
    const next_sib = getPropCStr(ctx, entry, "nextSibling");
    defer JS_FreeValue(ctx, parent);
    defer JS_FreeValue(ctx, nodes);
    defer JS_FreeValue(ctx, next_sib);

    const nlen = if (jsIsObj(nodes)) getPropInt(ctx, nodes, "length", 0) else 0;
    if (!is_redo) {
        let i: i32 = 0;
        while (i < nlen) : (i += 1) {
            const n = unsafe { JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(i))) };
            if (jsIsObj(n)) {
                const np = getPropCStr(ctx, n, "parentNode");
                if (jsIsObj(np)) {
                    const rem_fn = getPropCStr(ctx, np, "removeChild");
                    if (JS_IsFunction(ctx, rem_fn)) {
                        let ra: [1]JSValue = [n];
                        const rr = unsafe { JS_Call(ctx, rem_fn, np, 1, @ptrCast(&ra[0])) };
                        if (jsIsException(rr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr);
                    }
                    JS_FreeValue(ctx, rem_fn);
                }
                JS_FreeValue(ctx, np);
            }
            JS_FreeValue(ctx, n);
        }
    } else {
        if (isNodeConnectedToDoc(ctx, parent, doc)) {
            let ref_node = jsNull();
            if (jsIsObj(next_sib)) {
                const nsp = getPropCStr(ctx, next_sib, "parentNode");
                if (jsIsObj(nsp) && jsStrictEq(nsp, parent)) {
                    ref_node = JS_DupValue(ctx, next_sib);
                }
                JS_FreeValue(ctx, nsp);
            }
            defer JS_FreeValue(ctx, ref_node);
            const ins_fn = getPropCStr(ctx, parent, "insertBefore");
            if (JS_IsFunction(ctx, ins_fn)) {
                let i: i32 = 0;
                while (i < nlen) : (i += 1) {
                    const n = unsafe { JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(i))) };
                    if (jsIsObj(n)) {
                        let ia: [2]JSValue = [n, ref_node];
                        const ir = unsafe { JS_Call(ctx, ins_fn, parent, 2, @ptrCast(&ia[0])) };
                        if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                    }
                    JS_FreeValue(ctx, n);
                }
            }
            JS_FreeValue(ctx, ins_fn);
        }
    }

    const push_fn = getPropCStr(ctx, dst_stack, "push");
    if (JS_IsFunction(ctx, push_fn)) {
        let pa: [1]JSValue = [entry];
        const pr = unsafe { JS_Call(ctx, push_fn, dst_stack, 1, @ptrCast(&pa[0])) };
        if (jsIsException(pr)) * = JS_GetException(ctx) else JS_FreeValue(ctx, pr);
    }
    JS_FreeValue(ctx, push_fn);
    return true;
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

    if (std.mem.eql(u8, cmd, "inserttext")) {
        const doc_it0 = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc_it0);
        const ae_it0 = if (jsIsObj(doc_it0)) getPropCStr(ctx, doc_it0, "activeElement") else jsNull();
        defer JS_FreeValue(ctx, ae_it0);
        if (jsIsObj(ae_it0)) {
            const ae_tag = getNodeTagLower(ctx, ae_it0, alloc);
            const is_form_ctrl = std.mem.eql(u8, ae_tag, "input") || std.mem.eql(u8, ae_tag, "textarea");
            if (ae_tag.len > 0) alloc.free(ae_tag);
            if (is_form_ctrl) {
                const dis_v = getPropCStr(ctx, ae_it0, "disabled");
                const ro_v = getPropCStr(ctx, ae_it0, "readOnly");
                const blocked = jsToBool(ctx, dis_v) || jsToBool(ctx, ro_v);
                JS_FreeValue(ctx, dis_v);
                JS_FreeValue(ctx, ro_v);
                if (blocked) return jsBool(false);
                let ins_s: []u8 = [];
                if (!jsIsUndefined(value) && !jsIsNull(value)) {
                    if (vs := valueToSlice(ctx, value, alloc)) ins_s = vs;
                }
                defer if (ins_s.len > 0) alloc.free(ins_s);
                const cur_v = getPropCStr(ctx, ae_it0, "value");
                let cur_s: []u8 = [];
                if (!jsIsUndefined(cur_v) && !jsIsNull(cur_v)) {
                    if (cs := valueToSlice(ctx, cur_v, alloc)) cur_s = cs;
                }
                JS_FreeValue(ctx, cur_v);
                defer if (cur_s.len > 0) alloc.free(cur_s);
                const ss_v = getPropCStr(ctx, ae_it0, "selectionStart");
                const se_v = getPropCStr(ctx, ae_it0, "selectionEnd");
                let ss_i: i32 = @intCast(cur_s.len);
                let se_i: i32 = @intCast(cur_s.len);
                if (!jsIsNull(ss_v) && !jsIsUndefined(ss_v)) { * = JS_ToInt32(ctx, &ss_i, ss_v); }
                if (!jsIsNull(se_v) && !jsIsUndefined(se_v)) { * = JS_ToInt32(ctx, &se_i, se_v); }
                JS_FreeValue(ctx, ss_v);
                JS_FreeValue(ctx, se_v);
                let s_idx: usize = if (ss_i < 0) 0 else @min(@as(usize, @intCast(ss_i)), cur_s.len);
                let e_idx: usize = if (se_i < 0) s_idx else @min(@as(usize, @intCast(se_i)), cur_s.len);
                if (e_idx < s_idx) e_idx = s_idx;
                let nb: std.ArrayList(u8) = .empty;
                defer nb.deinit(alloc);
                * = nb.appendSlice(alloc, cur_s[0..s_idx]) catch {};
                * = nb.appendSlice(alloc, ins_s) catch {};
                * = nb.appendSlice(alloc, cur_s[e_idx..]) catch {};
                unsafe {
                    * = JS_SetPropertyStr(ctx, ae_it0, "value", jsNewString(ctx, nb.items));
                    const new_pos: i32 = @intCast(s_idx + ins_s.len);
                    * = JS_SetPropertyStr(ctx, ae_it0, "selectionStart", jsInt(new_pos));
                    * = JS_SetPropertyStr(ctx, ae_it0, "selectionEnd", jsInt(new_pos));
                }
                const g_ev = JS_GetGlobalObject(ctx);
                defer JS_FreeValue(ctx, g_ev);
                const ie_ctor = getPropCStr(ctx, g_ev, "InputEvent");
                defer JS_FreeValue(ctx, ie_ctor);
                const ev_init = JS_NewObject(ctx);
                defer JS_FreeValue(ctx, ev_init);
                unsafe {
                    * = JS_SetPropertyStr(ctx, ev_init, "bubbles", jsBool(true));
                    * = JS_SetPropertyStr(ctx, ev_init, "cancelable", jsBool(false));
                    * = JS_SetPropertyStr(ctx, ev_init, "inputType", jsNewString(ctx, "insertText"));
                    * = JS_SetPropertyStr(ctx, ev_init, "data", jsNewString(ctx, ins_s));
                }
                const ev_type_s = jsNewString(ctx, "input");
                defer JS_FreeValue(ctx, ev_type_s);
                let ev_args: [2]JSValue = [ev_type_s, ev_init];
                const ev_obj = if (JS_IsFunction(ctx, ie_ctor))
                    JS_CallConstructor(ctx, ie_ctor, 2, &ev_args)
                else
                    jsUndefined();
                if (jsIsObj(ev_obj)) {
                    const disp_fn = getPropCStr(ctx, ae_it0, "dispatchEvent");
                    if (JS_IsFunction(ctx, disp_fn)) {
                        let dargs: [1]JSValue = [ev_obj];
                        const dr = unsafe { JS_Call(ctx, disp_fn, ae_it0, 1, &dargs) };
                        JS_FreeValue(ctx, dr);
                    }
                    JS_FreeValue(ctx, disp_fn);
                }
                JS_FreeValue(ctx, ev_obj);
                return jsBool(true);
            } else if (isNodeEditable(ctx, ae_it0)) {
                const existing_rng = getActiveEditingRange(ctx, this_val);
                let has_editable_rng = false;
                if (jsIsObj(existing_rng)) {
                    const sc_it = getPropCStr(ctx, existing_rng, "startContainer");
                    const ec_it = getPropCStr(ctx, existing_rng, "endContainer");
                    has_editable_rng = isNodeEditable(ctx, sc_it) && isNodeEditable(ctx, ec_it);
                    JS_FreeValue(ctx, sc_it);
                    JS_FreeValue(ctx, ec_it);
                }
                JS_FreeValue(ctx, existing_rng);
                if (!has_editable_rng) {
                    let ins_ce: []u8 = [];
                    if (!jsIsUndefined(value) && !jsIsNull(value)) {
                        if (vs := valueToSlice(ctx, value, alloc)) ins_ce = vs;
                    }
                    defer if (ins_ce.len > 0) alloc.free(ins_ce);
                    const ctn_fn = getPropCStr(ctx, doc_it0, "createTextNode");
                    const app_fn = getPropCStr(ctx, ae_it0, "appendChild");
                    if (JS_IsFunction(ctx, ctn_fn) && JS_IsFunction(ctx, app_fn)) {
                        let t_arg: [1]JSValue = [jsNewString(ctx, ins_ce)];
                        const tn = unsafe { JS_Call(ctx, ctn_fn, doc_it0, 1, &t_arg) };
                        JS_FreeValue(ctx, t_arg[0]);
                        if (jsIsObj(tn)) {
                            let a_arg: [1]JSValue = [tn];
                            const ar = unsafe { JS_Call(ctx, app_fn, ae_it0, 1, &a_arg) };
                            JS_FreeValue(ctx, ar);
                        }
                        JS_FreeValue(ctx, tn);
                    }
                    JS_FreeValue(ctx, ctn_fn);
                    JS_FreeValue(ctx, app_fn);
                    const g_ev3 = JS_GetGlobalObject(ctx);
                    defer JS_FreeValue(ctx, g_ev3);
                    const ie_ctor3 = getPropCStr(ctx, g_ev3, "InputEvent");
                    defer JS_FreeValue(ctx, ie_ctor3);
                    const ev_init3 = JS_NewObject(ctx);
                    defer JS_FreeValue(ctx, ev_init3);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, ev_init3, "bubbles", jsBool(true));
                        * = JS_SetPropertyStr(ctx, ev_init3, "cancelable", jsBool(false));
                        * = JS_SetPropertyStr(ctx, ev_init3, "inputType", jsNewString(ctx, "insertText"));
                        * = JS_SetPropertyStr(ctx, ev_init3, "data", jsNewString(ctx, ins_ce));
                    }
                    const ev_type_s3 = jsNewString(ctx, "input");
                    defer JS_FreeValue(ctx, ev_type_s3);
                    let ev_args3: [2]JSValue = [ev_type_s3, ev_init3];
                    const ev_obj3 = if (JS_IsFunction(ctx, ie_ctor3))
                        JS_CallConstructor(ctx, ie_ctor3, 2, &ev_args3)
                    else
                        jsUndefined();
                    if (jsIsObj(ev_obj3)) {
                        const disp_fn3 = getPropCStr(ctx, ae_it0, "dispatchEvent");
                        if (JS_IsFunction(ctx, disp_fn3)) {
                            let dargs3: [1]JSValue = [ev_obj3];
                            const dr3 = unsafe { JS_Call(ctx, disp_fn3, ae_it0, 1, &dargs3) };
                            JS_FreeValue(ctx, dr3);
                        }
                        JS_FreeValue(ctx, disp_fn3);
                    }
                    JS_FreeValue(ctx, ev_obj3);
                    return jsBool(true);
                }
            }
        }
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

    if (std.mem.eql(u8, cmd, "undo") || std.mem.eql(u8, cmd, "redo")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        return jsBool(performUndoOrRedo(ctx, doc, st, std.mem.eql(u8, cmd, "redo")));
    }

    if (std.mem.eql(u8, cmd, "delete") || std.mem.eql(u8, cmd, "forwarddelete")) {
        const doc_tc = getDocForEditing(ctx, this_val);
        const handled_tc = delExecCommandOnTextControl(ctx, doc_tc, std.mem.eql(u8, cmd, "forwarddelete"), alloc);
        JS_FreeValue(ctx, doc_tc);
        if (handled_tc) return jsBool(true);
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

        const swc_v_s = getPropCStr(ctx, st, "styleWithCSS");
        const style_with_css_s = jsToBool(ctx, swc_v_s);
        JS_FreeValue(ctx, swc_v_s);

        syncOverridesWithRange(ctx, st, range);
        const sc_so = getPropInt(ctx, range, "startOffset", 0);
        const ec_eo = getPropInt(ctx, range, "endOffset", 0);
        if (jsStrictEq(sc, ec) && sc_so == ec_eo) {
            if (!isNodeEditable(ctx, sc)) return jsBool(false);
            let cur_state = isNodeStyledForCommand(ctx, sc, cmd);
            if (ov := getStyleOverride(ctx, st, cmd)) {
                cur_state = ov;
            }
            setStyleOverride(ctx, st, cmd, !cur_state);
            recordOverrideRange(ctx, st, range);
            return jsBool(true);
        }

        // Check if all editable text nodes in range are ALREADY styled -> toggle OFF
        let pre_texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &pre_texts);
        collectRangeTextNodes(ctx, range, &pre_texts);
        let any_editable_t = false;
        let all_styled_t = true;
        let pi: usize = 0;
        while (pi < pre_texts.items.len) : (pi += 1) {
            if (!isNodeEditable(ctx, pre_texts.items[pi])) continue;
            if (isInvisibleWhitespaceTextNode(ctx, pre_texts.items[pi])) continue;
            any_editable_t = true;
            if (!isNodeStyledForCommand(ctx, pre_texts.items[pi], cmd)) {
                all_styled_t = false;
                break;
            }
        }
        if (!any_editable_t) {
            let cur_state = isNodeStyledForCommand(ctx, sc, cmd);
            if (ov := getStyleOverride(ctx, st, cmd)) {
                cur_state = ov;
            }
            setStyleOverride(ctx, st, cmd, !cur_state);
            recordOverrideRange(ctx, st, range);
            return jsBool(true);
        }
        clearStyleOverride(ctx, st, cmd);
        if (any_editable_t && all_styled_t) {
            const r_so_off = getPropInt(ctx, range, "startOffset", 0);
            const r_eo_off = getPropInt(ctx, range, "endOffset", 0);
            let sel_nodes = std.ArrayListUnmanaged(JSValue).empty;
            defer freeJSValueList(ctx, &sel_nodes);
            let si: usize = 0;
            while (si < pre_texts.items.len) : (si += 1) {
                const t = pre_texts.items[si];
                if (!isNodeEditable(ctx, t)) continue;
                if (jsStrictEq(t, sc) && jsStrictEq(t, ec)) {
                    const data_v = getPropCStr(ctx, t, "data");
                    let full_s: []u8 = [];
                    if (!jsIsUndefined(data_v)) {
                        if (s := valueToSlice(ctx, data_v, alloc)) full_s = s;
                    }
                    JS_FreeValue(ctx, data_v);
                    defer if (full_s.len > 0) alloc.free(full_s);
                    const flen = utf16LenOfUtf8(full_s);
                    const c_so = if (r_so_off < 0) @as(i32, 0) else if (r_so_off > flen) flen else r_so_off;
                    const c_eo = if (r_eo_off < c_so) c_so else if (r_eo_off > flen) flen else r_eo_off;
                    if (c_eo > c_so && (c_so > 0 || c_eo < flen)) {
                        const t_parent = getPropCStr(ctx, t, "parentNode");
                        defer JS_FreeValue(ctx, t_parent);
                        const ins_fn = getPropCStr(ctx, t_parent, "insertBefore");
                        const rem_fn = getPropCStr(ctx, t_parent, "removeChild");
                        defer JS_FreeValue(ctx, ins_fn);
                        defer JS_FreeValue(ctx, rem_fn);
                        if (jsIsObj(t_parent) && JS_IsFunction(ctx, ct_fn) && JS_IsFunction(ctx, ins_fn)) {
                            const u_so = utf16OffsetToUtf8Byte(full_s, c_so);
                            const u_eo = utf16OffsetToUtf8Byte(full_s, c_eo);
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
                                sel_nodes.append(alloc, sn) catch JS_FreeValue(ctx, sn);
                                continue;
                            } else {
                                * = JS_GetException(ctx);
                            }
                        }
                    }
                    sel_nodes.append(alloc, JS_DupValue(ctx, t)) catch {};
                } else {
                    const split_n = splitTextNodeBoundary(ctx, doc, t, sc, r_so_off, ec, r_eo_off);
                    sel_nodes.append(alloc, split_n) catch JS_FreeValue(ctx, split_n);
                }
            }
            let ui: usize = 0;
            while (ui < sel_nodes.items.len) : (ui += 1) {
                unwrapStyleAncestorForNode(ctx, doc, sel_nodes.items[ui], cmd, &sel_nodes, style_with_css_s);
            }
            if (sel_nodes.items.len > 0) {
                const first_s = sel_nodes.items[0];
                const last_s = sel_nodes.items[sel_nodes.items.len - 1];
                const last_len = getNodeTextLen(ctx, last_s);
                setRangeEndpoints(ctx, range, first_s, 0, last_s, last_len);
            }
            return jsBool(true);
        }

        const is_sub_sup_cmd = std.mem.eql(u8, cmd, "subscript") || std.mem.eql(u8, cmd, "superscript");
        if (jsStrictEq(sc, ec) && getPropInt(ctx, sc, "nodeType", 0) == 3 && !(is_sub_sup_cmd && hasAnyVerticalAlignAncestor(ctx, sc))) {
            const text_node = sc;
            let parent = getPropCStr(ctx, text_node, "parentNode");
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
            const flen = utf16LenOfUtf8(full_s);
            const so = if (r_so < 0) @as(i32, 0) else if (r_so > flen) flen else r_so;
            const eo = if (r_eo < so) so else if (r_eo > flen) flen else r_eo;

            if (eo > so && jsIsObj(parent) && JS_IsFunction(ctx, ce_fn)) {
                if (so == 0 && eo == flen) {
                    const ptag_neg = getNodeTagLower(ctx, parent, alloc);
                    const is_pure_neg = isPureNegatingStyleSpanForCmd(ctx, parent, ptag_neg, cmd, alloc);
                    const pfc_n = getPropCStr(ctx, parent, "firstChild");
                    const plc_n = getPropCStr(ctx, parent, "lastChild");
                    const sole_n = jsIsObj(pfc_n) && jsIsObj(plc_n) && jsStrictEq(pfc_n, plc_n);
                    JS_FreeValue(ctx, pfc_n);
                    JS_FreeValue(ctx, plc_n);
                    if (is_pure_neg && sole_n) {
                        if (ptag_neg.len > 0) alloc.free(ptag_neg);
                        unwrapPreservingChildren(ctx, parent);
                        JS_FreeValue(ctx, parent);
                        parent = getPropCStr(ctx, text_node, "parentNode");
                        if (isNodeStyledForCommand(ctx, text_node, cmd)) {
                            setRangeEndpoints(ctx, range, text_node, 0, text_node, flen);
                            return jsBool(true);
                        }
                    } else if (sole_n && (std.mem.eql(u8, cmd, "underline") || std.mem.eql(u8, cmd, "strikethrough"))) {
                        const other_td_cmd: []const u8 = if (std.mem.eql(u8, cmd, "underline")) "strikethrough" else "underline";
                        const is_other_pure_span = isPureConvertibleStyleElem(ctx, parent, ptag_neg, other_td_cmd, false);
                        const is_other_pure_tag = elemAttrCount(ctx, parent) == 0 &&
                            ((std.mem.eql(u8, cmd, "strikethrough") && std.mem.eql(u8, ptag_neg, "u")) ||
                            (std.mem.eql(u8, cmd, "underline") && (std.mem.eql(u8, ptag_neg, "s") || std.mem.eql(u8, ptag_neg, "strike"))));
                        const is_del_for_ul = style_with_css_s && std.mem.eql(u8, cmd, "underline") &&
                            std.mem.eql(u8, ptag_neg, "del") && elemAttrCount(ctx, parent) == 0;
                        let td_merge_attr: []const u8 = "";
                        let td_replace_attr: []const u8 = "";
                        if (is_del_for_ul) {
                            td_merge_attr = "text-decoration: underline line-through";
                        } else if (style_with_css_s && !is_other_pure_span && std.mem.eql(u8, ptag_neg, "span") &&
                            elemAttrCount(ctx, parent) == 1 && isPureTextDecoStyleAttr(ctx, parent, alloc))
                        {
                            if (tds := getElemTextDecoLower(ctx, parent, alloc)) {
                                const has_ov = std.mem.indexOf(u8, tds, "overline") != null;
                                const has_lt = std.mem.indexOf(u8, tds, "line-through") != null;
                                const has_ul = std.mem.indexOf(u8, tds, "underline") != null;
                                if (std.mem.eql(u8, cmd, "underline") && !has_ul && (has_ov || has_lt)) {
                                    if (has_ov && has_lt) {
                                        td_merge_attr = "text-decoration: underline overline line-through";
                                    } else if (has_ov) {
                                        td_merge_attr = "text-decoration: underline overline";
                                    } else {
                                        td_merge_attr = "text-decoration: underline line-through";
                                    }
                                } else if (std.mem.eql(u8, cmd, "strikethrough") && !has_lt && (has_ov || has_ul)) {
                                    if (has_ul && has_ov) {
                                        td_merge_attr = "text-decoration: underline overline line-through";
                                    } else if (has_ul) {
                                        td_merge_attr = "text-decoration: underline line-through";
                                    } else {
                                        td_merge_attr = "text-decoration: overline line-through";
                                    }
                                }
                                alloc.free(tds);
                            }
                        } else if (style_with_css_s && std.mem.eql(u8, cmd, "underline") &&
                            (std.mem.eql(u8, ptag_neg, "s") || std.mem.eql(u8, ptag_neg, "strike")) &&
                            elemAttrCount(ctx, parent) == 1 && isPureTextDecoStyleAttr(ctx, parent, alloc))
                        {
                            if (tds := getElemTextDecoLower(ctx, parent, alloc)) {
                                const has_ov = std.mem.indexOf(u8, tds, "overline") != null;
                                const has_lt = std.mem.indexOf(u8, tds, "line-through") != null;
                                const has_ul = std.mem.indexOf(u8, tds, "underline") != null;
                                if (!has_ul && has_ov && !has_lt) {
                                    td_replace_attr = "text-decoration: underline overline";
                                } else if (!has_ul && has_ov && has_lt) {
                                    td_replace_attr = "text-decoration: underline overline line-through";
                                }
                                alloc.free(tds);
                            }
                        } else if (style_with_css_s && std.mem.eql(u8, cmd, "underline") &&
                            std.mem.eql(u8, ptag_neg, "span") && elemHasIdOrClass(ctx, parent, alloc))
                        {
                            const existing_st = callGetAttributeLower(ctx, parent, "style", alloc);
                            const no_inline_st = if (es := existing_st) std.mem.trim(u8, es, " \t\r\n").len == 0 else true;
                            if (es := existing_st) alloc.free(es);
                            if (no_inline_st) {
                                if (ctd := getComputedStyleProp(ctx, parent, "textDecoration", alloc)) {
                                    if (std.mem.indexOf(u8, ctd, "line-through") != null && std.mem.indexOf(u8, ctd, "underline") == null) {
                                        td_merge_attr = "text-decoration: underline";
                                    }
                                    alloc.free(ctd);
                                }
                            }
                        }
                        let is_u_other_td_css = false;
                        if (style_with_css_s && std.mem.eql(u8, cmd, "underline") &&
                            std.mem.eql(u8, ptag_neg, "u") &&
                            elemAttrCount(ctx, parent) == 1 && isPureTextDecoStyleAttr(ctx, parent, alloc))
                        {
                            if (tds_u := getElemTextDecoLower(ctx, parent, alloc)) {
                                const has_ul_u = std.mem.indexOf(u8, tds_u, "underline") != null;
                                const has_ov_u = std.mem.indexOf(u8, tds_u, "overline") != null;
                                const has_lt_u = std.mem.indexOf(u8, tds_u, "line-through") != null;
                                if (!has_ul_u && (has_ov_u || has_lt_u)) {
                                    is_u_other_td_css = true;
                                }
                                alloc.free(tds_u);
                            }
                        }
                        const is_s_ov_noncss = !style_with_css_s && std.mem.eql(u8, cmd, "underline") &&
                            (std.mem.eql(u8, ptag_neg, "s") || std.mem.eql(u8, ptag_neg, "strike") || std.mem.eql(u8, ptag_neg, "u")) &&
                            elemAttrCount(ctx, parent) == 1 && isPureTextDecoStyleAttr(ctx, parent, alloc);
                        if (ptag_neg.len > 0) alloc.free(ptag_neg);
                        if (td_merge_attr.len > 0) {
                            callSetAttribute(ctx, parent, "style", td_merge_attr);
                            setRangeEndpoints(ctx, range, text_node, 0, text_node, flen);
                            return jsBool(true);
                        } else if (style_with_css_s && is_other_pure_span) {
                            callSetAttribute(ctx, parent, "style", "text-decoration: underline line-through");
                            setRangeEndpoints(ctx, range, text_node, 0, text_node, flen);
                            return jsBool(true);
                        } else if (style_with_css_s && (is_other_pure_tag || td_replace_attr.len > 0)) {
                            const repl_style: []const u8 = if (td_replace_attr.len > 0) td_replace_attr else "text-decoration: underline line-through";
                            const gp = getPropCStr(ctx, parent, "parentNode");
                            defer JS_FreeValue(ctx, gp);
                            if (jsIsObj(gp)) {
                                const sp_tj = jsNewString(ctx, "span");
                                let sp_ca: [1]JSValue = [sp_tj];
                                const sp_el = unsafe { JS_Call(ctx, ce_fn, doc, 1, @ptrCast(&sp_ca[0])) };
                                JS_FreeValue(ctx, sp_tj);
                                if (jsIsObj(sp_el) && !jsIsException(sp_el)) {
                                    callSetAttribute(ctx, sp_el, "style", repl_style);
                                    const ins_gp = getPropCStr(ctx, gp, "insertBefore");
                                    const rem_gp = getPropCStr(ctx, gp, "removeChild");
                                    const app_sp = getPropCStr(ctx, sp_el, "appendChild");
                                    if (JS_IsFunction(ctx, ins_gp) && JS_IsFunction(ctx, app_sp)) {
                                        let ia_sp: [2]JSValue = [sp_el, parent];
                                        const ir_sp = unsafe { JS_Call(ctx, ins_gp, gp, 2, @ptrCast(&ia_sp[0])) };
                                        if (jsIsException(ir_sp)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_sp);
                                        let aa_sp: [1]JSValue = [text_node];
                                        const ar_sp = unsafe { JS_Call(ctx, app_sp, sp_el, 1, @ptrCast(&aa_sp[0])) };
                                        if (jsIsException(ar_sp)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_sp);
                                        if (JS_IsFunction(ctx, rem_gp)) {
                                            let ra_sp: [1]JSValue = [parent];
                                            const rr_sp = unsafe { JS_Call(ctx, rem_gp, gp, 1, @ptrCast(&ra_sp[0])) };
                                            if (jsIsException(rr_sp)) * = JS_GetException(ctx) else JS_FreeValue(ctx, rr_sp);
                                        }
                                    }
                                    JS_FreeValue(ctx, ins_gp);
                                    JS_FreeValue(ctx, rem_gp);
                                    JS_FreeValue(ctx, app_sp);
                                    JS_FreeValue(ctx, sp_el);
                                    setRangeEndpoints(ctx, range, text_node, 0, text_node, flen);
                                    return jsBool(true);
                                } else if (jsIsException(sp_el)) {
                                    * = JS_GetException(ctx);
                                }
                            }
                        } else if ((!style_with_css_s && (is_other_pure_span || is_s_ov_noncss)) || is_u_other_td_css) {
                            const gp = getPropCStr(ctx, parent, "parentNode");
                            defer JS_FreeValue(ctx, gp);
                            if (jsIsObj(gp)) {
                                const w_outer = createStyleWrapperForCmd(ctx, doc, cmd, tag_name, style_with_css_s);
                                if (jsIsObj(w_outer)) {
                                    const ins_gp = getPropCStr(ctx, gp, "insertBefore");
                                    const app_wo = getPropCStr(ctx, w_outer, "appendChild");
                                    if (JS_IsFunction(ctx, ins_gp) && JS_IsFunction(ctx, app_wo)) {
                                        let ia_wo: [2]JSValue = [w_outer, parent];
                                        const ir_wo = unsafe { JS_Call(ctx, ins_gp, gp, 2, @ptrCast(&ia_wo[0])) };
                                        if (jsIsException(ir_wo)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir_wo);
                                        let aa_wo: [1]JSValue = [parent];
                                        const ar_wo = unsafe { JS_Call(ctx, app_wo, w_outer, 1, @ptrCast(&aa_wo[0])) };
                                        if (jsIsException(ar_wo)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar_wo);
                                    }
                                    JS_FreeValue(ctx, ins_gp);
                                    JS_FreeValue(ctx, app_wo);
                                    mergeAdjacentStyleWrapper(ctx, w_outer, cmd, style_with_css_s, alloc);
                                    JS_FreeValue(ctx, w_outer);
                                    setRangeEndpoints(ctx, range, text_node, 0, text_node, flen);
                                    return jsBool(true);
                                }
                            }
                        }
                    } else {
                        if (ptag_neg.len > 0) alloc.free(ptag_neg);
                    }
                }
                if (!jsIsObj(parent)) return jsBool(true);
                const u_so = utf16OffsetToUtf8Byte(full_s, so);
                const u_eo = utf16OffsetToUtf8Byte(full_s, eo);
                const before = full_s[0..u_so];
                const selected = full_s[u_so..u_eo];
                const after = full_s[u_eo..full_s.len];

                const wrapper = createStyleWrapperForCmd(ctx, doc, cmd, tag_name, style_with_css_s);
                if (!jsIsObj(wrapper)) {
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

                mergeAdjacentStyleWrapper(ctx, wrapper, cmd, style_with_css_s, alloc);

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
                        end_off = utf16LenOfUtf8(selected);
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

        const r_so_m = getPropInt(ctx, range, "startOffset", 0);
        const r_eo_m = getPropInt(ctx, range, "endOffset", 0);
        const host_m = getEditingHost(ctx, sc);
        defer JS_FreeValue(ctx, host_m);

        let texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &texts);
        collectRangeTextNodes(ctx, range, &texts);
        let sel_texts = std.ArrayListUnmanaged(JSValue).empty;
        defer freeJSValueList(ctx, &sel_texts);
        let first_sel_t = jsNull();
        let last_sel_t = jsNull();
        defer JS_FreeValue(ctx, first_sel_t);
        defer JS_FreeValue(ctx, last_sel_t);

        let i: usize = 0;
        while (i < texts.items.len) : (i += 1) {
            const t = texts.items[i];
            if (!isNodeEditable(ctx, t)) continue;
            if (isInvisibleWhitespaceTextNode(ctx, t)) continue;
            const sel_t = splitTextNodeBoundary(ctx, doc, t, sc, r_so_m, ec, r_eo_m);
            defer JS_FreeValue(ctx, sel_t);
            const was_split = !jsStrictEq(sel_t, t);
            sel_texts.append(alloc, JS_DupValue(ctx, sel_t)) catch {};
            if (!jsIsObj(first_sel_t)) first_sel_t = JS_DupValue(ctx, sel_t);
            JS_FreeValue(ctx, last_sel_t);
            last_sel_t = JS_DupValue(ctx, sel_t);

            if (!isNodeStyledForCommand(ctx, sel_t, cmd)) {
                const neg_p = getPropCStr(ctx, sel_t, "parentNode");
                if (jsIsObj(neg_p) && (!jsIsObj(host_m) || !jsStrictEq(neg_p, host_m))) {
                    const nptag = getNodeTagLower(ctx, neg_p, alloc);
                    const is_pneg = isPureNegatingStyleSpanForCmd(ctx, neg_p, nptag, cmd, alloc);
                    if (nptag.len > 0) alloc.free(nptag);
                    if (is_pneg) {
                        const npfc = getPropCStr(ctx, neg_p, "firstChild");
                        const nplc = getPropCStr(ctx, neg_p, "lastChild");
                        const nsole = jsIsObj(npfc) && jsIsObj(nplc) && jsStrictEq(npfc, nplc);
                        JS_FreeValue(ctx, npfc);
                        JS_FreeValue(ctx, nplc);
                        if (nsole) {
                            unwrapPreservingChildren(ctx, neg_p);
                        }
                    }
                }
                JS_FreeValue(ctx, neg_p);
            }

            const needs_style_wrap = !isNodeStyledForCommand(ctx, sel_t, cmd) ||
                (std.mem.eql(u8, cmd, "italic") && isNodeObliqueFontStyle(ctx, sel_t));
            if (needs_style_wrap) {
                if (is_sub_sup_cmd) {
                    unwrapStyleAncestorForNode(ctx, doc, sel_t, cmd, null, style_with_css_s);
                }
                let wrap_target = JS_DupValue(ctx, sel_t);
                let reused_plain_span = false;
                const t_parent = getPropCStr(ctx, sel_t, "parentNode");
                if (!was_split && jsIsObj(t_parent) && (!jsIsObj(host_m) || !jsStrictEq(t_parent, host_m)) && !jsStrictEq(t_parent, sc) && !jsStrictEq(t_parent, ec)) {
                    const ptag = getNodeTagLower(ctx, t_parent, alloc);
                    const is_plain_span = std.mem.eql(u8, ptag, "span") && elemAttrCount(ctx, t_parent) == 0;
                    const is_other_inline_w = !std.mem.eql(u8, ptag, "span") && isSimpleInlineWrapperTag(ptag) && !jsStrictEq(sel_t, sc) && !jsStrictEq(sel_t, ec);
                    if (ptag.len > 0) alloc.free(ptag);
                    if (is_plain_span || is_other_inline_w) {
                        const pfc = getPropCStr(ctx, t_parent, "firstChild");
                        const plc = getPropCStr(ctx, t_parent, "lastChild");
                        const sole = jsIsObj(pfc) && jsIsObj(plc) && jsStrictEq(pfc, plc);
                        JS_FreeValue(ctx, pfc);
                        JS_FreeValue(ctx, plc);
                        if (sole) {
                            const reuse_td_span = is_plain_span && style_with_css_s &&
                                (std.mem.eql(u8, cmd, "underline") || std.mem.eql(u8, cmd, "strikethrough")) &&
                                !jsStrictEq(sel_t, sc) && !jsStrictEq(sel_t, ec);
                            if (reuse_td_span) {
                                if (std.mem.eql(u8, cmd, "underline")) {
                                    callSetAttribute(ctx, t_parent, "style", "text-decoration: underline");
                                } else {
                                    callSetAttribute(ctx, t_parent, "style", "text-decoration: line-through");
                                }
                                mergeAdjacentStyleWrapper(ctx, t_parent, cmd, style_with_css_s, alloc);
                                reused_plain_span = true;
                            } else {
                                JS_FreeValue(ctx, wrap_target);
                                wrap_target = JS_DupValue(ctx, t_parent);
                            }
                        }
                    }
                }
                JS_FreeValue(ctx, t_parent);
                defer JS_FreeValue(ctx, wrap_target);

                if (!reused_plain_span) {
                    const wt_parent = getPropCStr(ctx, wrap_target, "parentNode");
                    if (jsIsObj(wt_parent) && JS_IsFunction(ctx, ce_fn)) {
                        const wrapper = createStyleWrapperForCmd(ctx, doc, cmd, tag_name, style_with_css_s);
                        if (jsIsObj(wrapper)) {
                            const ins_fn = getPropCStr(ctx, wt_parent, "insertBefore");
                            const app_fn = getPropCStr(ctx, wrapper, "appendChild");
                            if (JS_IsFunction(ctx, ins_fn)) {
                                let ia: [2]JSValue = [wrapper, wrap_target];
                                const ir = unsafe { JS_Call(ctx, ins_fn, wt_parent, 2, @ptrCast(&ia[0])) };
                                if (jsIsException(ir)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ir);
                            }
                            if (JS_IsFunction(ctx, app_fn)) {
                                let aa: [1]JSValue = [wrap_target];
                                const ar = unsafe { JS_Call(ctx, app_fn, wrapper, 1, @ptrCast(&aa[0])) };
                                if (jsIsException(ar)) * = JS_GetException(ctx) else JS_FreeValue(ctx, ar);
                            }
                            JS_FreeValue(ctx, ins_fn);
                            JS_FreeValue(ctx, app_fn);
                            mergeAdjacentStyleWrapper(ctx, wrapper, cmd, style_with_css_s, alloc);
                            JS_FreeValue(ctx, wrapper);
                        }
                    }
                    JS_FreeValue(ctx, wt_parent);
                }
            }
        }
        if (std.mem.eql(u8, cmd, "italic")) {
            let ti_m: usize = 0;
            while (ti_m < sel_texts.items.len) : (ti_m += 1) {
                const t_m = sel_texts.items[ti_m];
                const p_m = getPropCStr(ctx, t_m, "parentNode");
                if (!jsIsObj(p_m) || !isSamePureStyleElem(ctx, p_m, p_m, cmd, style_with_css_s, alloc)) {
                    JS_FreeValue(ctx, p_m);
                    continue;
                }
                const gp_m = getPropCStr(ctx, p_m, "parentNode");
                if (!jsIsObj(gp_m)) {
                    JS_FreeValue(ctx, gp_m);
                    JS_FreeValue(ctx, p_m);
                    continue;
                }
                let mg: usize = 0;
                while (mg < 16) : (mg += 1) {
                    const prev_m = getPropCStr(ctx, p_m, "previousSibling");
                    if (!jsIsObj(prev_m) || getPropInt(ctx, prev_m, "nodeType", 0) != 1) {
                        JS_FreeValue(ctx, prev_m);
                        break;
                    }
                    if (!subtreeContainsAnySelected(ctx, prev_m, &sel_texts) || subtreeHasUnselectedEditableText(ctx, prev_m, &sel_texts)) {
                        JS_FreeValue(ctx, prev_m);
                        break;
                    }
                    const ptag_m = getNodeTagLower(ctx, prev_m, alloc);
                    const is_unwrap_m = (elemAttrCount(ctx, prev_m) == 0) &&
                        (std.mem.eql(u8, ptag_m, "em") || (style_with_css_s && std.mem.eql(u8, ptag_m, "i")));
                    const is_keep_m = std.mem.eql(u8, ptag_m, "cite") || std.mem.eql(u8, ptag_m, "dfn") || std.mem.eql(u8, ptag_m, "var");
                    if (ptag_m.len > 0) alloc.free(ptag_m);
                    if (!is_unwrap_m && !is_keep_m) {
                        JS_FreeValue(ctx, prev_m);
                        break;
                    }
                    if (is_keep_m) {
                        const prev2_m = getPropCStr(ctx, prev_m, "previousSibling");
                        const has_prev2_match = isSamePureStyleElem(ctx, prev2_m, p_m, cmd, style_with_css_s, alloc);
                        JS_FreeValue(ctx, prev2_m);
                        if (!has_prev2_match) {
                            JS_FreeValue(ctx, prev_m);
                            break;
                        }
                    }
                    const fc_pm = getPropCStr(ctx, p_m, "firstChild");
                    if (is_unwrap_m) {
                        while (true) {
                            const lch = getPropCStr(ctx, prev_m, "lastChild");
                            if (!jsIsObj(lch)) {
                                JS_FreeValue(ctx, lch);
                                break;
                            }
                            const cur_fc = getPropCStr(ctx, p_m, "firstChild");
                            fbInsertBefore(ctx, p_m, lch, cur_fc);
                            JS_FreeValue(ctx, cur_fc);
                            JS_FreeValue(ctx, lch);
                        }
                        delRemoveChild(ctx, gp_m, prev_m);
                    } else {
                        fbInsertBefore(ctx, p_m, prev_m, fc_pm);
                    }
                    JS_FreeValue(ctx, fc_pm);
                    JS_FreeValue(ctx, prev_m);
                    mergeAdjacentStyleWrapper(ctx, p_m, cmd, style_with_css_s, alloc);
                }
                let mg2: usize = 0;
                while (mg2 < 16) : (mg2 += 1) {
                    const next_m = getPropCStr(ctx, p_m, "nextSibling");
                    if (!jsIsObj(next_m) || getPropInt(ctx, next_m, "nodeType", 0) != 1) {
                        JS_FreeValue(ctx, next_m);
                        break;
                    }
                    if (!subtreeContainsAnySelected(ctx, next_m, &sel_texts) || subtreeHasUnselectedEditableText(ctx, next_m, &sel_texts)) {
                        JS_FreeValue(ctx, next_m);
                        break;
                    }
                    const ntag_m = getNodeTagLower(ctx, next_m, alloc);
                    const is_unwrap_n = (elemAttrCount(ctx, next_m) == 0) &&
                        (std.mem.eql(u8, ntag_m, "em") || (style_with_css_s && std.mem.eql(u8, ntag_m, "i")));
                    const is_keep_n = std.mem.eql(u8, ntag_m, "cite") || std.mem.eql(u8, ntag_m, "dfn") || std.mem.eql(u8, ntag_m, "var");
                    if (ntag_m.len > 0) alloc.free(ntag_m);
                    if (!is_unwrap_n && !is_keep_n) {
                        JS_FreeValue(ctx, next_m);
                        break;
                    }
                    if (is_unwrap_n) {
                        fbMoveAllChildren(ctx, next_m, p_m);
                        delRemoveChild(ctx, gp_m, next_m);
                    } else {
                        delAppendChild(ctx, p_m, next_m);
                    }
                    JS_FreeValue(ctx, next_m);
                    mergeAdjacentStyleWrapper(ctx, p_m, cmd, style_with_css_s, alloc);
                }
                JS_FreeValue(ctx, gp_m);
                JS_FreeValue(ctx, p_m);
            }
        }
        if (jsIsObj(first_sel_t) && jsIsObj(last_sel_t)) {
            setRangeAroundSelectedNodes(ctx, range, first_sel_t, last_sel_t);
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

        syncOverridesWithRange(ctx, st, range);
        const had_ov_j = hasAnyActiveOverride(ctx, st);
        performJustify(ctx, doc, range, target_align);
        if (had_ov_j) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(true);
    }

    if (std.mem.eql(u8, cmd, "unlink")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const swc_u = getPropCStr(ctx, st, "styleWithCSS");
        const swc_ul = jsToBool(ctx, swc_u);
        JS_FreeValue(ctx, swc_u);
        performUnlink(ctx, doc, range, swc_ul);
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
        syncOverridesWithRange(ctx, st, range);
        const had_ov_fb = hasAnyActiveOverride(ctx, st);
        const ok_fb = performFormatBlock(ctx, doc, range, raw_s);
        if (ok_fb && had_ov_fb) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_fb);
    }

    if (std.mem.eql(u8, cmd, "removeformat")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        return jsBool(performRemoveFormat(ctx, doc, range, st));
    }

    if (std.mem.eql(u8, cmd, "outdent")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const dps_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        defer JS_FreeValue(ctx, dps_v);
        let dps_s: []u8 = [];
        if (jsToBool(ctx, dps_v)) {
            if (s := valueToLowerSlice(ctx, dps_v, alloc)) dps_s = s;
        }
        defer if (dps_s.len > 0) alloc.free(dps_s);
        syncOverridesWithRange(ctx, st, range);
        const had_ov_od = hasAnyActiveOverride(ctx, st);
        const ok_od = performOutdent(ctx, doc, range, dps_s);
        if (ok_od && had_ov_od) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_od);
    }

    if (std.mem.eql(u8, cmd, "indent")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const swc_i = getPropCStr(ctx, st, "styleWithCSS");
        const swc_ib = jsToBool(ctx, swc_i);
        JS_FreeValue(ctx, swc_i);
        syncOverridesWithRange(ctx, st, range);
        const had_ov_in = hasAnyActiveOverride(ctx, st);
        const ok_in = performIndent(ctx, doc, range, swc_ib);
        if (ok_in && had_ov_in) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_in);
    }

    if (isToggleListCommand(cmd)) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const dps_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        defer JS_FreeValue(ctx, dps_v);
        let dps_s: []u8 = [];
        if (jsToBool(ctx, dps_v)) {
            if (s := valueToLowerSlice(ctx, dps_v, alloc)) dps_s = s;
        }
        defer if (dps_s.len > 0) alloc.free(dps_s);
        syncOverridesWithRange(ctx, st, range);
        const had_ov_tl = hasAnyActiveOverride(ctx, st);
        const ok_tl = performToggleList(ctx, doc, range, listCmdTargetTag(cmd), dps_s);
        if (ok_tl && had_ov_tl) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_tl);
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
        if (std.mem.eql(u8, cmd, "forecolor") || std.mem.eql(u8, cmd, "backcolor") || std.mem.eql(u8, cmd, "hilitecolor")) {
            if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, val_s, " \t\r\n"), "currentcolor")) return jsBool(false);
            if (val_s.len == 0 || parseCssColorRgba(val_s) == null) return jsBool(true);
        }
        if (std.mem.eql(u8, cmd, "fontsize")) {
            if (parseFontSizeExecValue(val_s) == 0) return jsBool(false);
        }
        syncOverridesWithRange(ctx, st, range);
        const so_v = getPropInt(ctx, range, "startOffset", 0);
        const eo_v = getPropInt(ctx, range, "endOffset", 0);
        if ((jsStrictEq(sc, ec) && so_v == eo_v) || !rangeHasEditableTextNodes(ctx, range)) {
            if (val_s.len > 0) {
                const ov_val = if (std.mem.eql(u8, cmd, "fontsize"))
                    legacyFontSizeCodeToStr(parseFontSizeExecValue(val_s))
                else
                    val_s;
                setValueOverride(ctx, st, cmd, ov_val);
                recordOverrideRange(ctx, st, range);
            }
            return jsBool(val_s.len > 0);
        }
        clearValueOverride(ctx, st, cmd);
        const swc_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc = jsToBool(ctx, swc_v);
        JS_FreeValue(ctx, swc_v);
        return jsBool(applyInlineValueStyle(ctx, doc, range, cmd, val_s, swc));
    }

    if (std.mem.eql(u8, cmd, "delete") || std.mem.eql(u8, cmd, "forwarddelete")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const dps_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        defer JS_FreeValue(ctx, dps_v);
        let dps_s: []u8 = [];
        if (jsToBool(ctx, dps_v)) {
            if (s := valueToLowerSlice(ctx, dps_v, alloc)) dps_s = s;
        }
        defer if (dps_s.len > 0) alloc.free(dps_s);
        syncOverridesWithRange(ctx, st, range);
        const had_ov_del = hasAnyActiveOverride(ctx, st);
        const sc_del = getPropCStr(ctx, range, "startContainer");
        const host_del = getEditingHost(ctx, sc_del);
        JS_FreeValue(ctx, sc_del);
        defer JS_FreeValue(ctx, host_del);
        const host_had_children = jsIsObj(host_del) && delGetChildCount(ctx, host_del) > 0;
        const ok_del = performDeleteOrForwardDelete(ctx, doc, range, std.mem.eql(u8, cmd, "forwarddelete"), dps_s);
        if (ok_del && host_had_children) {
            delEnsureEditingHostPlaceholderBr(ctx, doc, range, host_del, alloc);
        }
        if (ok_del && had_ov_del) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_del);
    }

    if (std.mem.eql(u8, cmd, "inserttext")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let text_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) text_s = vs;
        }
        defer if (text_s.len > 0) alloc.free(text_s);
        const swc_it_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc_it = jsToBool(ctx, swc_it_v);
        JS_FreeValue(ctx, swc_it_v);
        const dps_it_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        let dps_it: []u8 = [];
        if (s := valueToLowerSlice(ctx, dps_it_v, alloc)) dps_it = s;
        JS_FreeValue(ctx, dps_it_v);
        defer if (dps_it.len > 0) alloc.free(dps_it);
        const sep_it: []const u8 = if (std.mem.eql(u8, dps_it, "p")) "p" else "div";
        const ok_it = performInsertText(ctx, doc, range, text_s, st, swc_it, sep_it);
        if (ok_it) {
            const ae_ce = if (jsIsObj(doc)) getPropCStr(ctx, doc, "activeElement") else jsNull();
            defer JS_FreeValue(ctx, ae_ce);
            let target_ce = jsNull();
            if (jsIsObj(ae_ce) && isNodeEditable(ctx, ae_ce)) {
                target_ce = JS_DupValue(ctx, ae_ce);
            }
            if (!jsIsObj(target_ce)) {
                const sc_ev = getPropCStr(ctx, range, "startContainer");
                if (jsIsObj(sc_ev)) {
                    if (getPropInt(ctx, sc_ev, "nodeType", 0) == 1) {
                        target_ce = JS_DupValue(ctx, sc_ev);
                    } else {
                        target_ce = getPropCStr(ctx, sc_ev, "parentElement");
                    }
                }
                JS_FreeValue(ctx, sc_ev);
            }
            defer JS_FreeValue(ctx, target_ce);
            if (jsIsObj(target_ce) && isNodeEditable(ctx, target_ce)) {
                const g_ev2 = JS_GetGlobalObject(ctx);
                defer JS_FreeValue(ctx, g_ev2);
                let ie_ctor2 = getPropCStr(ctx, g_ev2, "InputEvent");
                if (!JS_IsFunction(ctx, ie_ctor2)) {
                    JS_FreeValue(ctx, ie_ctor2);
                    ie_ctor2 = getPropCStr(ctx, g_ev2, "Event");
                }
                defer JS_FreeValue(ctx, ie_ctor2);
                const ev_init2 = JS_NewObject(ctx);
                defer JS_FreeValue(ctx, ev_init2);
                unsafe {
                    * = JS_SetPropertyStr(ctx, ev_init2, "bubbles", jsBool(true));
                    * = JS_SetPropertyStr(ctx, ev_init2, "cancelable", jsBool(false));
                    * = JS_SetPropertyStr(ctx, ev_init2, "composed", jsBool(true));
                    * = JS_SetPropertyStr(ctx, ev_init2, "inputType", jsNewString(ctx, "insertText"));
                    * = JS_SetPropertyStr(ctx, ev_init2, "data", jsNewString(ctx, text_s));
                }
                const ev_type_s2 = jsNewString(ctx, "input");
                defer JS_FreeValue(ctx, ev_type_s2);
                let ev_args2: [2]JSValue = [ev_type_s2, ev_init2];
                let ev_obj2 = jsUndefined();
                if (JS_IsFunction(ctx, ie_ctor2)) {
                    ev_obj2 = JS_CallConstructor(ctx, ie_ctor2, 2, &ev_args2);
                }
                if (jsIsException(ev_obj2)) {
                    * = JS_GetException(ctx);
                    const ev_ctor_fb = getPropCStr(ctx, g_ev2, "Event");
                    if (JS_IsFunction(ctx, ev_ctor_fb)) {
                        ev_obj2 = JS_CallConstructor(ctx, ev_ctor_fb, 2, &ev_args2);
                        if (jsIsException(ev_obj2)) {
                            * = JS_GetException(ctx);
                            ev_obj2 = jsUndefined();
                        }
                    } else {
                        ev_obj2 = jsUndefined();
                    }
                    JS_FreeValue(ctx, ev_ctor_fb);
                }
                if (jsIsObj(ev_obj2)) {
                    const disp_fn2 = getPropCStr(ctx, target_ce, "dispatchEvent");
                    if (JS_IsFunction(ctx, disp_fn2)) {
                        let dargs2: [1]JSValue = [ev_obj2];
                        const dr2 = unsafe { JS_Call(ctx, disp_fn2, target_ce, 1, &dargs2) };
                        if (jsIsException(dr2)) {
                            * = JS_GetException(ctx);
                        } else {
                            JS_FreeValue(ctx, dr2);
                        }
                    }
                    JS_FreeValue(ctx, disp_fn2);
                }
                JS_FreeValue(ctx, ev_obj2);
            }
        }
        return jsBool(ok_it);
    }

    if (std.mem.eql(u8, cmd, "insertlinebreak")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        syncOverridesWithRange(ctx, st, range);
        const had_ov_lb = hasAnyActiveOverride(ctx, st);
        const ok_lb = performInsertLineBreak(ctx, doc, range, st, alloc);
        if (ok_lb && had_ov_lb) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_lb);
    }

    if (std.mem.eql(u8, cmd, "insertparagraph")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const dps_ip_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        let dps_ip: []u8 = [];
        if (s := valueToLowerSlice(ctx, dps_ip_v, alloc)) dps_ip = s;
        JS_FreeValue(ctx, dps_ip_v);
        defer if (dps_ip.len > 0) alloc.free(dps_ip);
        const sep_ip: []const u8 = if (std.mem.eql(u8, dps_ip, "p")) "p" else "div";
        syncOverridesWithRange(ctx, st, range);
        const had_ov_ip = hasAnyActiveOverride(ctx, st);
        const ok_ip = performInsertParagraph(ctx, doc, range, sep_ip, alloc);
        if (ok_ip && had_ov_ip) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_ip);
    }

    if (std.mem.eql(u8, cmd, "inserthorizontalrule")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const ce_fn = getPropCStr(ctx, doc, "createElement");
        defer JS_FreeValue(ctx, ce_fn);
        if (JS_IsFunction(ctx, ce_fn)) {
            syncOverridesWithRange(ctx, st, range);
            const had_ov_hr = hasAnyActiveOverride(ctx, st);
            const ok_hr = performInsertHorizontalRule(ctx, doc, range, ce_fn, alloc);
            if (ok_hr && had_ov_hr) refreshOverrideRangeIfActive(ctx, this_val, st, range);
            return jsBool(ok_hr);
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
        const swc_im_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc_im = jsToBool(ctx, swc_im_v);
        JS_FreeValue(ctx, swc_im_v);
        syncOverridesWithRange(ctx, st, range);
        const had_ov_im = hasAnyActiveOverride(ctx, st);
        const ok_im = performInsertImage(ctx, doc, range, src_s, swc_im, alloc);
        if (ok_im && had_ov_im) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_im);
    }

    if (std.mem.eql(u8, cmd, "inserthtml")) {
        const doc = getDocForEditing(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        let html_s: []u8 = [];
        if (!jsIsUndefined(value) && !jsIsNull(value)) {
            if (vs := valueToSlice(ctx, value, alloc)) html_s = vs;
        }
        defer if (html_s.len > 0) alloc.free(html_s);
        const swc_ih_v = getPropCStr(ctx, st, "styleWithCSS");
        const swc_ih = jsToBool(ctx, swc_ih_v);
        JS_FreeValue(ctx, swc_ih_v);
        const dps_ih_v = getPropCStr(ctx, st, "defaultParagraphSeparator");
        let dps_ih: []u8 = [];
        if (s := valueToLowerSlice(ctx, dps_ih_v, alloc)) dps_ih = s;
        JS_FreeValue(ctx, dps_ih_v);
        defer if (dps_ih.len > 0) alloc.free(dps_ih);
        const sep_ih: []const u8 = if (std.mem.eql(u8, dps_ih, "p")) "p" else "div";
        syncOverridesWithRange(ctx, st, range);
        const had_ov_ih = hasAnyActiveOverride(ctx, st);
        const ok_ih = performInsertHtml(ctx, doc, range, html_s, swc_ih, sep_ih);
        if (ok_ih && had_ov_ih) refreshOverrideRangeIfActive(ctx, this_val, st, range);
        return jsBool(ok_ih);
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

@c fn qjs_mc_sync_decl_tool(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 6) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const data = getOrInitModelContextData(ctx, this_val) orelse return jsBool(false);
    const doc = mcGetDoc(ctx, this_val);
    defer JS_FreeValue(ctx, doc);
    if (mcIsDocDetached(ctx, doc)) return jsBool(false);

    const name_s = valueToSlice(ctx, unsafe { argv[0] }, alloc) orelse return jsBool(false);
    defer alloc.free(name_s);
    if (!mcIsValidToolName(name_s)) return jsBool(false);

    const title_s = valueToSlice(ctx, unsafe { argv[1] }, alloc) orelse (alloc.dupe(u8, "") catch return jsBool(false));
    defer alloc.free(title_s);
    const desc_s = valueToSlice(ctx, unsafe { argv[2] }, alloc) orelse (alloc.dupe(u8, "") catch return jsBool(false));
    defer alloc.free(desc_s);
    if (desc_s.len == 0) return jsBool(false);
    const schema_s = valueToSlice(ctx, unsafe { argv[3] }, alloc) orelse (alloc.dupe(u8, "") catch return jsBool(false));
    defer alloc.free(schema_s);
    const tool_obj = unsafe { argv[4] };
    const old_name_s = valueToSlice(ctx, unsafe { argv[5] }, alloc) orelse (alloc.dupe(u8, "") catch return jsBool(false));
    defer alloc.free(old_name_s);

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
        if (ent.title.len > 0) alloc.free(ent.title);
        ent.title = alloc.dupe(u8, title_s) catch "";
        if (ent.description.len > 0) alloc.free(ent.description);
        ent.description = alloc.dupe(u8, desc_s) catch "";
        if (ent.input_schema_json.len > 0) alloc.free(ent.input_schema_json);
        if (schema_s.len > 0) {
            ent.has_schema = true;
            ent.input_schema_json = alloc.dupe(u8, schema_s) catch "";
        } else {
            ent.has_schema = false;
            ent.input_schema_json = [];
        }
        let empty_exp = std.ArrayListUnmanaged([]u8).empty;
        mcBroadcastToolChange(ctx, this_val, ent.origin, &empty_exp);
        return jsBool(true);
    }

    const doc_origin = mcGetDocOrigin(ctx, doc, alloc) orelse (alloc.dupe(u8, "null") catch return jsBool(false));
    const name_copy = alloc.dupe(u8, name_s) catch {
        alloc.free(doc_origin);
        return jsBool(false);
    };
    const title_copy = alloc.dupe(u8, title_s) catch {
        alloc.free(name_copy);
        alloc.free(doc_origin);
        return jsBool(false);
    };
    const desc_copy = alloc.dupe(u8, desc_s) catch {
        alloc.free(name_copy);
        alloc.free(title_copy);
        alloc.free(doc_origin);
        return jsBool(false);
    };
    const has_schema = schema_s.len > 0;
    const schema_copy: []u8 = if (has_schema) (alloc.dupe(u8, schema_s) catch {
        alloc.free(name_copy);
        alloc.free(title_copy);
        alloc.free(desc_copy);
        alloc.free(doc_origin);
        return jsBool(false);
    }) else [];

    const tool_id = g_mc_next_tool_id;
    g_mc_next_tool_id += 1;

    data.tools.append(alloc, ToolEntry{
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
        origin: doc_origin,
        exposed_to: std.ArrayListUnmanaged([]u8).empty,
        tool_val: JS_DupValue(ctx, tool_obj),
    }) catch {
        alloc.free(name_copy);
        alloc.free(title_copy);
        alloc.free(desc_copy);
        alloc.free(doc_origin);
        if (schema_copy.len > 0) alloc.free(schema_copy);
        return jsBool(false);
    };

    mcRegisterInFrameTree(ctx, this_val);
    let empty_exp = std.ArrayListUnmanaged([]u8).empty;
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

@c fn qjs_mc_remove_decl_tool(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const data = getOrInitModelContextData(ctx, this_val) orelse return jsBool(false);
    const name_s = valueToSlice(ctx, unsafe { argv[0] }, alloc) orelse return jsBool(false);
    defer alloc.free(name_s);
    if (mcDeleteTool(ctx, data, name_s)) {
        const doc = mcGetDoc(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        const doc_origin = mcGetDocOrigin(ctx, doc, alloc) orelse (alloc.dupe(u8, "null") catch {
            dispatchToolChangeEvent(ctx, this_val);
            return jsBool(true);
        });
        defer alloc.free(doc_origin);
        let empty_exp = std.ArrayListUnmanaged([]u8).empty;
        mcBroadcastToolChange(ctx, this_val, doc_origin, &empty_exp);
        return jsBool(true);
    }
    return jsBool(false);
}

const DECLARATIVE_WEBMCP_BOOTSTRAP_JS: []const u8 =
    \\(function() {
    \\  if (globalThis.__capsurf_decl_webmcp_installed) return;
    \\  globalThis.__capsurf_decl_webmcp_installed = true;
    \\
    \\  const activeToolForms = new WeakSet();
    \\  const activeToolSubmits = new WeakSet();
    \\  const observedDocs = new WeakSet();
    \\  const docTrackedForms = new WeakMap();
    \\
    \\  // 1. Pseudo-classes :tool-form-active and :tool-submit-active in Element.prototype.matches
    \\  if (typeof globalThis.validateSelector === 'function' && !globalThis.validateSelector.__capsurfToolPseudoWrapped) {
    \\    const origValidateSelector = globalThis.validateSelector;
    \\    const wrappedValidateSelector = function validateSelector(selector) {
    \\      if (typeof selector === 'string') {
    \\        const s = selector.trim();
    \\        if (s === ':tool-form-active' || s === ':tool-submit-active') return s;
    \\      }
    \\      return origValidateSelector.call(this, selector);
    \\    };
    \\    wrappedValidateSelector.__capsurfToolPseudoWrapped = true;
    \\    globalThis.validateSelector = wrappedValidateSelector;
    \\  }
    \\  if (globalThis.Element && globalThis.Element.prototype && typeof globalThis.Element.prototype.matches === 'function') {
    \\    const origMatches = globalThis.Element.prototype.matches;
    \\    globalThis.Element.prototype.matches = function matches(selector) {
    \\      if (typeof selector === 'string') {
    \\        const s = selector.trim();
    \\        if (s === ':tool-form-active') return activeToolForms.has(this);
    \\        if (s === ':tool-submit-active') return activeToolSubmits.has(this);
    \\      }
    \\      return origMatches.call(this, selector);
    \\    };
    \\  }
    \\
    \\  function isActiveDoc(doc) {
    \\    if (!doc) return false;
    \\    let dv = null;
    \\    try { dv = doc.defaultView; } catch (_) { return false; }
    \\    if (!dv) return false;
    \\    if (dv._detached || dv._closed || dv.closed) return false;
    \\    const fe = dv._frameElement || dv.frameElement || doc._iframeElement;
    \\    if (fe && (fe._capsurf_disconnected || fe.isConnected === false)) return false;
    \\    return true;
    \\  }
    \\
    \\  function buildFormToolSchema(form) {
    \\    const properties = {};
    \\    const required = [];
    \\    const requiredSet = new Set();
    \\    const radioGroups = new Map();
    \\    const controls = form.querySelectorAll ? form.querySelectorAll('input, select, textarea') : [];
    \\    for (let i = 0; i < controls.length; i++) {
    \\      const el = controls[i];
    \\      if (!el) continue;
    \\      if (el.disabled || (el.hasAttribute && el.hasAttribute('disabled'))) continue;
    \\      const name = el.getAttribute ? el.getAttribute('name') : el.name;
    \\      if (!name) continue;
    \\      const tag = (el.tagName || '').toUpperCase();
    \\      const isReq = !!(el.required || (el.hasAttribute && el.hasAttribute('required')));
    \\      const paramTitle = el.getAttribute ? el.getAttribute('toolparamtitle') : null;
    \\      const paramDesc = el.getAttribute ? el.getAttribute('toolparamdescription') : null;
    \\      let prop = null;
    \\
    \\      if (tag === 'INPUT') {
    \\        const rawType = (el.getAttribute && el.getAttribute('type')) || el.type || 'text';
    \\        const t = String(rawType).toLowerCase();
    \\        if (t === 'submit' || t === 'button' || t === 'reset' || t === 'image' || t === 'hidden') continue;
    \\        if (t === 'checkbox') {
    \\          prop = { type: 'boolean' };
    \\        } else if (t === 'number' || t === 'range') {
    \\          prop = { type: 'number' };
    \\          const stepAttr = el.getAttribute ? el.getAttribute('step') : null;
    \\          if (stepAttr !== 'any') {
    \\            const stepNum = stepAttr !== null ? Number(stepAttr) : 1;
    \\            prop.multipleOf = (Number.isFinite(stepNum) && stepNum > 0) ? stepNum : 1;
    \\          }
    \\        } else if (t === 'radio') {
    \\          let grp = radioGroups.get(name);
    \\          if (!grp) {
    \\            grp = { type: 'string', enum: [] };
    \\            radioGroups.set(name, grp);
    \\            properties[name] = grp;
    \\          }
    \\          const val = el.getAttribute ? el.getAttribute('value') : el.value;
    \\          if (val !== null && val !== undefined && grp.enum.indexOf(String(val)) < 0) {
    \\            grp.enum.push(String(val));
    \\          }
    \\          if (paramTitle && !grp.title) grp.title = paramTitle;
    \\          if (paramDesc && !grp.description) grp.description = paramDesc;
    \\          if (isReq && !requiredSet.has(name)) {
    \\            requiredSet.add(name);
    \\            required.push(name);
    \\          }
    \\          continue;
    \\        } else {
    \\          prop = { type: 'string' };
    \\        }
    \\      } else if (tag === 'TEXTAREA') {
    \\        prop = { type: 'string' };
    \\      } else if (tag === 'SELECT') {
    \\        const opts = [];
    \\        const optEls = el.options || (el.querySelectorAll ? el.querySelectorAll('option') : []);
    \\        for (let oi = 0; oi < optEls.length; oi++) {
    \\          const o = optEls[oi];
    \\          if (o && !o.disabled) opts.push(String(o.value !== undefined ? o.value : (o.textContent || '')));
    \\        }
    \\        const isMult = !!(el.multiple || (el.hasAttribute && el.hasAttribute('multiple')));
    \\        if (isMult) {
    \\          prop = { type: 'array', items: opts.length > 0 ? { type: 'string', enum: opts } : { type: 'string' } };
    \\        } else {
    \\          prop = opts.length > 0 ? { type: 'string', enum: opts } : { type: 'string' };
    \\        }
    \\      } else {
    \\        continue;
    \\      }
    \\
    \\      if (paramTitle) prop.title = paramTitle;
    \\      if (paramDesc) prop.description = paramDesc;
    \\      properties[name] = prop;
    \\      if (isReq && !requiredSet.has(name)) {
    \\        requiredSet.add(name);
    \\        required.push(name);
    \\      }
    \\    }
    \\    return JSON.stringify({ type: 'object', properties, required });
    \\  }
    \\
    \\  function dispatchInputAndChange(el) {
    \\    try {
    \\      const Ev = (el.ownerDocument && el.ownerDocument.defaultView && el.ownerDocument.defaultView.Event) || globalThis.Event;
    \\      if (typeof Ev === 'function') {
    \\        el.dispatchEvent(new Ev('input', { bubbles: true }));
    \\        el.dispatchEvent(new Ev('change', { bubbles: true }));
    \\      }
    \\    } catch (_) {}
    \\  }
    \\
    \\  function fillFormControls(form, args) {
    \\    if (!args || typeof args !== 'object') return;
    \\    const controls = form.querySelectorAll ? form.querySelectorAll('input, select, textarea') : [];
    \\    const handledRadios = new Set();
    \\    for (let i = 0; i < controls.length; i++) {
    \\      const el = controls[i];
    \\      if (!el || el.disabled) continue;
    \\      const name = el.getAttribute ? el.getAttribute('name') : el.name;
    \\      if (!name || !Object.prototype.hasOwnProperty.call(args, name)) continue;
    \\      const val = args[name];
    \\      const tag = (el.tagName || '').toUpperCase();
    \\      if (tag === 'INPUT') {
    \\        const rawType = (el.getAttribute && el.getAttribute('type')) || el.type || 'text';
    \\        const t = String(rawType).toLowerCase();
    \\        if (t === 'checkbox') {
    \\          const nextChecked = Boolean(val);
    \\          if (Boolean(el.checked) !== nextChecked) {
    \\            el.checked = nextChecked;
    \\            dispatchInputAndChange(el);
    \\          }
    \\        } else if (t === 'radio') {
    \\          if (handledRadios.has(name)) continue;
    \\          handledRadios.add(name);
    \\          const targetVal = String(val);
    \\          let newlyChecked = null;
    \\          for (let ri = 0; ri < controls.length; ri++) {
    \\            const r = controls[ri];
    \\            if (!r || (r.tagName || '').toUpperCase() !== 'INPUT') continue;
    \\            const rt = String((r.getAttribute && r.getAttribute('type')) || r.type || '').toLowerCase();
    \\            if (rt !== 'radio') continue;
    \\            const rname = r.getAttribute ? r.getAttribute('name') : r.name;
    \\            if (rname !== name) continue;
    \\            const match = (String(r.value) === targetVal);
    \\            if (match && !r.checked) newlyChecked = r;
    \\            r.checked = match;
    \\          }
    \\          if (newlyChecked) dispatchInputAndChange(newlyChecked);
    \\        } else if (t !== 'submit' && t !== 'button' && t !== 'reset' && t !== 'image' && t !== 'hidden') {
    \\          const strVal = (val === null || val === undefined) ? '' : String(val);
    \\          if (String(el.value) !== strVal) {
    \\            el.value = strVal;
    \\            dispatchInputAndChange(el);
    \\          }
    \\        }
    \\      } else if (tag === 'TEXTAREA') {
    \\        const strVal = (val === null || val === undefined) ? '' : String(val);
    \\        if (String(el.value) !== strVal) {
    \\          el.value = strVal;
    \\          dispatchInputAndChange(el);
    \\        }
    \\      } else if (tag === 'SELECT') {
    \\        const isMult = !!(el.multiple || (el.hasAttribute && el.hasAttribute('multiple')));
    \\        const optEls = el.options || (el.querySelectorAll ? el.querySelectorAll('option') : []);
    \\        if (isMult && Array.isArray(val)) {
    \\          const wanted = new Set(val.map(v => String(v)));
    \\          let changed = false;
    \\          for (let oi = 0; oi < optEls.length; oi++) {
    \\            const o = optEls[oi];
    \\            if (!o) continue;
    \\            const nextSel = wanted.has(String(o.value));
    \\            if (Boolean(o.selected) !== nextSel) {
    \\              o.selected = nextSel;
    \\              changed = true;
    \\            }
    \\          }
    \\          if (changed) dispatchInputAndChange(el);
    \\        } else {
    \\          const strVal = (val === null || val === undefined) ? '' : String(val);
    \\          if (String(el.value) !== strVal) {
    \\            el.value = strVal;
    \\            for (let oi = 0; oi < optEls.length; oi++) {
    \\              const o = optEls[oi];
    \\              if (o) o.selected = (String(o.value) === strVal);
    \\            }
    \\            dispatchInputAndChange(el);
    \\          }
    \\        }
    \\      }
    \\    }
    \\  }
    \\
    \\  function findDefaultSubmitButton(form) {
    \\    if (!form || !form.querySelectorAll) return null;
    \\    const btns = form.querySelectorAll('button, input');
    \\    for (let i = 0; i < btns.length; i++) {
    \\      const el = btns[i];
    \\      if (!el || el.disabled) continue;
    \\      const tag = (el.tagName || '').toUpperCase();
    \\      if (tag === 'BUTTON') {
    \\        const t = String((el.getAttribute && el.getAttribute('type')) || 'submit').toLowerCase();
    \\        if (t === 'submit' || t === '') return el;
    \\      } else if (tag === 'INPUT') {
    \\        const t = String((el.getAttribute && el.getAttribute('type')) || '').toLowerCase();
    \\        if (t === 'submit' || t === 'image') return el;
    \\      }
    \\    }
    \\    return null;
    \\  }
    \\
    \\  function createDeclTool(form, doc) {
    \\    return {
    \\      _isDeclarativeFormTool: true,
    \\      execute(args, opts) {
    \\        fillFormControls(form, args);
    \\        const submitBtn = findDefaultSubmitButton(form);
    \\        activeToolForms.add(form);
    \\        if (submitBtn) activeToolSubmits.add(submitBtn);
    \\        let cleaned = false;
    \\        function cleanup() {
    \\          if (cleaned) return;
    \\          cleaned = true;
    \\          activeToolForms.delete(form);
    \\          if (submitBtn) activeToolSubmits.delete(submitBtn);
    \\        }
    \\        const sig = opts && opts.signal;
    \\        if (sig) {
    \\          if (sig.aborted) {
    \\            cleanup();
    \\            return Promise.reject(sig.reason || new DOMException('Aborted', 'AbortError'));
    \\          }
    \\          sig.addEventListener('abort', () => cleanup(), { once: true });
    \\        }
    \\        const autoSubmit = !!(form.hasAttribute && form.hasAttribute('toolautosubmit'));
    \\        if (autoSubmit) {
    \\          return new Promise((resolve, reject) => {
    \\            Promise.resolve().then(() => {
    \\              if (sig && sig.aborted) {
    \\                cleanup();
    \\                reject(sig.reason || new DOMException('Aborted', 'AbortError'));
    \\                return;
    \\              }
    \\              const win = (doc && doc.defaultView) || globalThis;
    \\              const SE = (win && win.SubmitEvent) || globalThis.SubmitEvent || globalThis.Event;
    \\              const ev = new SE('submit', {
    \\                bubbles: true,
    \\                cancelable: true,
    \\                submitter: submitBtn || null,
    \\                agentInvoked: true,
    \\              });
    \\              let dispatched = true;
    \\              try {
    \\                dispatched = form.dispatchEvent(ev);
    \\              } catch (_) {}
    \\              if (ev._capsurf_hasRespondWith) {
    \\                Promise.resolve(ev._capsurf_respondWithPromise).then(
    \\                  v => { cleanup(); resolve(v); },
    \\                  e => { cleanup(); reject(e); }
    \\                );
    \\              } else {
    \\                if (dispatched && !ev.defaultPrevented && typeof form.submit === 'function') {
    \\                  try { form.submit(); } catch (_) {}
    \\                }
    \\                cleanup();
    \\                resolve(undefined);
    \\              }
    \\            });
    \\          });
    \\        }
    \\        return new Promise((resolve, reject) => {
    \\          if (sig) {
    \\            sig.addEventListener('abort', () => {
    \\              cleanup();
    \\              reject(sig.reason || new DOMException('Aborted', 'AbortError'));
    \\            }, { once: true });
    \\          }
    \\          const onSubmit = (ev) => {
    \\            form.removeEventListener('submit', onSubmit);
    \\            if (ev && ev._capsurf_hasRespondWith) {
    \\              Promise.resolve(ev._capsurf_respondWithPromise).then(
    \\                v => { cleanup(); resolve(v); },
    \\                e => { cleanup(); reject(e); }
    \\              );
    \\            } else {
    \\              cleanup();
    \\              resolve(undefined);
    \\            }
    \\          };
    \\          try { form.addEventListener('submit', onSubmit); } catch (_) {}
    \\        });
    \\      }
    \\    };
    \\  }
    \\
    \\  function syncDocDeclarativeForms(doc) {
    \\    if (!isActiveDoc(doc)) return;
    \\    const mc = doc.modelContext;
    \\    if (!mc || typeof mc.__capsurf_syncDeclTool !== 'function') return;
    \\    observeDoc(doc);
    \\
    \\    let tracked = docTrackedForms.get(doc);
    \\    if (!tracked) {
    \\      tracked = new Map();
    \\      docTrackedForms.set(doc, tracked);
    \\    }
    \\
    \\    const forms = doc.querySelectorAll ? doc.querySelectorAll('form') : [];
    \\    const currentSet = new Set();
    \\    for (let i = 0; i < forms.length; i++) currentSet.add(forms[i]);
    \\
    \\    // 1. Remove tracked forms that were disconnected or lost required attributes
    \\    for (const [form, rec] of Array.from(tracked.entries())) {
    \\      const connected = currentSet.has(form) && form.isConnected !== false;
    \\      const tn = (connected && form.getAttribute) ? (form.getAttribute('toolname') || '') : '';
    \\      const td = (connected && form.getAttribute) ? (form.getAttribute('tooldescription') || '') : '';
    \\      if (!connected || !tn || !td) {
    \\        tracked.delete(form);
    \\        mc.__capsurf_removeDeclTool(rec.name);
    \\      }
    \\    }
    \\
    \\    // 2. Register or update qualifying forms in DOM order
    \\    for (let i = 0; i < forms.length; i++) {
    \\      const form = forms[i];
    \\      if (!form || !form.getAttribute) continue;
    \\      const tn = form.getAttribute('toolname') || '';
    \\      const td = form.getAttribute('tooldescription') || '';
    \\      if (!tn || !td) continue;
    \\      const tt = form.getAttribute('tooltitle') || '';
    \\      const autoSub = !!(form.hasAttribute && form.hasAttribute('toolautosubmit'));
    \\      const schema = buildFormToolSchema(form);
    \\      const rec = tracked.get(form);
    \\      if (rec) {
    \\        if (rec.name !== tn || rec.title !== tt || rec.desc !== td || rec.schema !== schema || rec.autoSub !== autoSub) {
    \\          const ok = mc.__capsurf_syncDeclTool(tn, tt, td, schema, rec.toolObj, rec.name);
    \\          if (ok) {
    \\            rec.name = tn;
    \\            rec.title = tt;
    \\            rec.desc = td;
    \\            rec.schema = schema;
    \\            rec.autoSub = autoSub;
    \\          }
    \\        }
    \\      } else {
    \\        const toolObj = createDeclTool(form, doc);
    \\        const ok = mc.__capsurf_syncDeclTool(tn, tt, td, schema, toolObj, '');
    \\        if (ok) {
    \\          tracked.set(form, { name: tn, title: tt, desc: td, schema, autoSub, toolObj });
    \\        }
    \\      }
    \\    }
    \\
    \\    // 3. Also sync connected same-origin iframes
    \\    const iframes = doc.querySelectorAll ? doc.querySelectorAll('iframe') : [];
    \\    for (let i = 0; i < iframes.length; i++) {
    \\      try {
    \\        const idoc = iframes[i].contentDocument;
    \\        if (idoc && idoc !== doc && isActiveDoc(idoc)) {
    \\          syncDocDeclarativeForms(idoc);
    \\        }
    \\      } catch (_) {}
    \\    }
    \\  }
    \\
    \\  function observeDoc(doc) {
    \\    if (!doc || observedDocs.has(doc)) return;
    \\    if (typeof globalThis.MutationObserver !== 'function') return;
    \\    observedDocs.add(doc);
    \\    try {
    \\      const mo = new globalThis.MutationObserver(() => {
    \\        syncDocDeclarativeForms(doc);
    \\      });
    \\      const root = doc.documentElement || doc;
    \\      mo.observe(root, {
    \\        childList: true,
    \\        subtree: true,
    \\        attributes: true,
    \\        attributeFilter: [
    \\          'toolname', 'tooldescription', 'tooltitle', 'toolautosubmit',
    \\          'name', 'type', 'required', 'multiple', 'disabled', 'step', 'value',
    \\          'toolparamdescription', 'toolparamtitle'
    \\        ]
    \\      });
    \\    } catch (_) {}
    \\  }
    \\
    \\  globalThis.__capsurf_syncDeclarativeForms = syncDocDeclarativeForms;
    \\  globalThis.__capsurf_ensureDeclObserved = observeDoc;
    \\
    \\  function ensureDocModelContextEnumerable() {
    \\    try {
    \\      const dp = globalThis.Document && globalThis.Document.prototype;
    \\      if (dp) {
    \\        const desc = Object.getOwnPropertyDescriptor(dp, 'modelContext');
    \\        if (desc && desc.get && !desc.enumerable) {
    \\          Object.defineProperty(dp, 'modelContext', {
    \\            get: desc.get,
    \\            set: desc.set,
    \\            enumerable: true,
    \\            configurable: true,
    \\          });
    \\        }
    \\      }
    \\    } catch (_) {}
    \\  }
    \\  ensureDocModelContextEnumerable();
    \\  if (typeof Promise === 'function') {
    \\    Promise.resolve().then(ensureDocModelContextEnumerable);
    \\  }
    \\
    \\  if (globalThis.document) {
    \\    try { syncDocDeclarativeForms(globalThis.document); } catch (_) {}
    \\    if (typeof Promise === 'function') {
    \\      Promise.resolve().then(() => {
    \\        try { syncDocDeclarativeForms(globalThis.document); } catch (_) {}
    \\      });
    \\    }
    \\    if (typeof globalThis.document.addEventListener === 'function') {
    \\      globalThis.document.addEventListener('DOMContentLoaded', () => {
    \\        ensureDocModelContextEnumerable();
    \\        try { syncDocDeclarativeForms(globalThis.document); } catch (_) {}
    \\      }, { once: true });
    \\    }
    \\  }
    \\})();
;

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
    webidlDefineMethod(ctx, mc_proto, "registerTool", qjs_mc_register_tool, 1);
    webidlDefineMethod(ctx, mc_proto, "unregisterTool", qjs_mc_unregister_tool, 1);
    webidlDefineMethod(ctx, mc_proto, "getTools", qjs_mc_get_tools, 0);
    webidlDefineMethod(ctx, mc_proto, "executeTool", qjs_mc_execute_tool, 3);
    webidlDefineGetterSetter(ctx, mc_proto, "ontoolchange", qjs_mc_get_ontoolchange, qjs_mc_set_ontoolchange);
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

    // 4. Bootstrap Declarative WebMCP (<form toolname=...>)
    {
        const code = DECLARATIVE_WEBMCP_BOOTSTRAP_JS;
        let zbuf = std.heap.page_allocator.alloc(u8, code.len + 1) catch return;
        defer std.heap.page_allocator.free(zbuf);
        @memcpy(zbuf[0..code.len], code);
        zbuf[code.len] = 0;
        const eval_res = unsafe { JS_Eval(ctx, @ptrCast(zbuf.ptr), code.len, "<declarative_webmcp>", 0) };
        if (jsIsException(eval_res)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, eval_res);
    }
}
