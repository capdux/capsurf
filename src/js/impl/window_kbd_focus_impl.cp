// src/js/impl/window_kbd_focus_impl.cp
// Native CP implementation for window.js sections:
// - 14. Named Globals on window for elements with IDs inserted into document
//       (stampNamedGlobals, wrappedAppendChild, wrappedInsertBefore)
// - 13. Keyboard Event Dispatch & Sequential Tab Navigation
//       (tabindex/focusability, contenteditable editing, select keydown, dispatchKeyEvent)
// - Window postMessage / evalInIframe
// - Pointer / Mouse / Wheel / Touch Event Dispatch & elementFromPoint pseudo-element wrapper

import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_BOOL,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_GetProperty,
    JS_SetProperty,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_SetPrototype,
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
    JS_IsArray,
    JS_IsFunction,
    JS_JSONStringify,
    JS_ParseJSON,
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
    webidlDefineMethod,
    webidlThrowTypeError,
    webidlThrowDOMException,
} from "../webidl_runtime.cp";

import { OwnedBytes, ManagedVec } from "cap:col";

@c {
    "quickjs.h",
    fn JS_HasProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): i32;
    fn JS_IsConstructor(ctx: *JSContext, val: JSValue): i32;
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_Eval(ctx: *JSContext, input: [*]const u8, input_len: usize, filename: [*:0]const u8, eval_flags: i32): JSValue;
    fn JS_EnqueueJob(
        ctx: *JSContext,
        job_func: (@c fn(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue),
        argc: i32,
        argv: [*]const JSValue!,
    ): i32;
}

const WKF_EVAL_TYPE_GLOBAL: i32 = 0;

// ============================================================================
// Per-module scalar state (mirrors window.js closure state)
// ============================================================================

let wkf_last_key_down_prevented: bool = false;
let wkf_pointer_down_prevented: bool = false;
let wkf_drag_sel_active: bool = false;
let wkf_held_buttons_mask: i32 = 0;
let wkf_has_last_mouse: bool = false;
let wkf_last_mouse_x: f64 = 0.0;
let wkf_last_mouse_y: f64 = 0.0;
let wkf_pseudo_epoch: f64 = -1.0;
let wkf_pseudo_has_rules: bool = false;

// ============================================================================
// Common Helpers
// ============================================================================

fn wkfOwnedSlice(alloc: std.mem.Allocator, s: []const u8): []u8 {
    if (s.len == 0) return "";
    let buf = OwnedBytes.fromSlice(alloc, s) catch return "";
    return buf.toOwnedSlice() catch "";
}

fn wkfFreeSlice(alloc: std.mem.Allocator, s: []const u8) {
    if (s.len == 0) return;
    // Free slice transferred out of OwnedBytes / wkfOwnedSlice back to caller.
    unsafe {
        alloc.free(s);
    }
}

fn wkfFreeZ(alloc: std.mem.Allocator, s: [:0]u8) {
    // Free null-terminated C-FFI sentinel buffer allocated by wkfDupeZ.
    unsafe {
        alloc.free(s);
    }
}

fn wkfDupeZ(alloc: std.mem.Allocator, s: []const u8): ([:0]u8)? {
    // QuickJS C-FFI requires null-terminated sentinel buffer.
    const buf = unsafe { alloc.allocSentinel(u8, s.len, 0) } catch return null;
    if (s.len > 0) unsafe { @memcpy(buf[0..s.len], s); }
    return buf;
}

fn wkfClearExc(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn wkfIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v);
}

fn wkfSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn wkfIsNum(v: JSValue): bool {
    return v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64;
}

fn wkfToF64(ctx: *JSContext, val: JSValue, fallback: f64): f64 {
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, val) != 0) {
        wkfClearExc(ctx);
        return fallback;
    }
    if (std.math.isNan(out)) return fallback;
    return out;
}

fn wkfToI32(ctx: *JSContext, val: JSValue, fallback: i32): i32 {
    let out: i32 = 0;
    if (JS_ToInt32(ctx, &out, val) != 0) {
        wkfClearExc(ctx);
        return fallback;
    }
    return out;
}

fn wkfToSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        wkfClearExc(ctx);
        return "";
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return "";
    let out = OwnedBytes.init(alloc);
    unsafe {
        out.appendSlice(ptr.?[0..len]) catch return "";
    }
    return out.toOwnedSlice() catch "";
}

fn wkfToLower(alloc: std.mem.Allocator, s: []const u8): []u8 {
    if (s.len == 0) return "";
    let out = OwnedBytes.fromSlice(alloc, s) catch return "";
    let buf = out.asMutSlice();
    let i: usize = 0;
    while (i < buf.len) : (i += 1) {
        const ch = buf[i];
        if (ch >= 'A' && ch <= 'Z') buf[i] = ch + 32;
    }
    return out.toOwnedSlice() catch "";
}

fn wkfToUpper(alloc: std.mem.Allocator, s: []const u8): []u8 {
    if (s.len == 0) return "";
    let out = OwnedBytes.fromSlice(alloc, s) catch return "";
    let buf = out.asMutSlice();
    let i: usize = 0;
    while (i < buf.len) : (i += 1) {
        const ch = buf[i];
        if (ch >= 'a' && ch <= 'z') buf[i] = ch - 32;
    }
    return out.toOwnedSlice() catch "";
}

fn wkfTrimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) : (end -= 1) {}
    return s[start..end];
}

fn wkfEql(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

fn wkfStartsWith(s: []const u8, prefix: []const u8): bool {
    return std.mem.startsWith(u8, s, prefix);
}

fn wkfEndsWith(s: []const u8, suffix: []const u8): bool {
    return std.mem.endsWith(u8, s, suffix);
}

fn wkfContains(s: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, s, needle) != null;
}

fn wkfGetStrProp(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    if (!wkfIsObj(obj)) return jsUndefined();
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    if (jsIsException(v)) {
        wkfClearExc(ctx);
        return jsUndefined();
    }
    return v;
}

fn wkfGetPropBool(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    const v = wkfGetStrProp(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    return jsToBool(ctx, v);
}

fn wkfGetPropI32(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, fallback: i32): i32 {
    const v = wkfGetStrProp(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (!wkfIsNum(v)) return fallback;
    return wkfToI32(ctx, v, fallback);
}

fn wkfGetPropF64(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, fallback: f64): f64 {
    const v = wkfGetStrProp(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (!wkfIsNum(v)) return fallback;
    return wkfToF64(ctx, v, fallback);
}

fn wkfGetPropSlice(ctx: *JSContext, alloc: std.mem.Allocator, obj: JSValue, name: [*:0]const u8): []u8 {
    const v = wkfGetStrProp(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return wkfOwnedSlice(alloc, "");
    return wkfToSlice(ctx, alloc, v);
}

fn wkfGetNodeType(ctx: *JSContext, node: JSValue): i32 {
    return wkfGetPropI32(ctx, node, "nodeType", 0);
}

fn wkfGetTagLower(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): []u8 {
    const ln = wkfGetStrProp(ctx, el, "localName");
    if (!jsIsUndefined(ln) && !jsIsNull(ln)) {
        const s = wkfToSlice(ctx, alloc, ln);
        JS_FreeValue(ctx, ln);
        if (s.len > 0) {
            const low = wkfToLower(alloc, s);
            wkfFreeSlice(alloc, s);
            return low;
        }
        wkfFreeSlice(alloc, s);
    } else {
        JS_FreeValue(ctx, ln);
    }
    const tn = wkfGetStrProp(ctx, el, "tagName");
    defer JS_FreeValue(ctx, tn);
    if (jsIsUndefined(tn) || jsIsNull(tn)) return wkfOwnedSlice(alloc, "");
    const s = wkfToSlice(ctx, alloc, tn);
    const low = wkfToLower(alloc, s);
    wkfFreeSlice(alloc, s);
    return low;
}

fn wkfCallMethod0(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    if (!wkfIsObj(obj)) return jsUndefined();
    const fn_val = wkfGetStrProp(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let empty_args: [0]JSValue = [];
    const res = unsafe { JS_Call(ctx, fn_val, obj, 0, &empty_args) };
    if (jsIsException(res)) {
        wkfClearExc(ctx);
        return jsUndefined();
    }
    return res;
}

fn wkfCallMethod1(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, arg0: JSValue): JSValue {
    if (!wkfIsObj(obj)) return jsUndefined();
    const fn_val = wkfGetStrProp(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [arg0];
    const res = unsafe { JS_Call(ctx, fn_val, obj, 1, &args) };
    if (jsIsException(res)) {
        wkfClearExc(ctx);
        return jsUndefined();
    }
    return res;
}

fn wkfCallMethod2(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, arg0: JSValue, arg1: JSValue): JSValue {
    if (!wkfIsObj(obj)) return jsUndefined();
    const fn_val = wkfGetStrProp(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [2]JSValue = [arg0, arg1];
    const res = unsafe { JS_Call(ctx, fn_val, obj, 2, &args) };
    if (jsIsException(res)) {
        wkfClearExc(ctx);
        return jsUndefined();
    }
    return res;
}

fn wkfHasAttribute(ctx: *JSContext, el: JSValue, attr_name: []const u8): bool {
    if (!wkfIsObj(el)) return false;
    const fn_val = wkfGetStrProp(ctx, el, "hasAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    const s = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, s);
    let args: [1]JSValue = [s];
    const res = unsafe { JS_Call(ctx, fn_val, el, 1, &args) };
    if (jsIsException(res)) {
        wkfClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return jsToBool(ctx, res);
}

fn wkfGetAttribute(ctx: *JSContext, el: JSValue, attr_name: []const u8): JSValue {
    if (!wkfIsObj(el)) return jsNull();
    const fn_val = wkfGetStrProp(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    const s = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, s);
    let args: [1]JSValue = [s];
    const res = unsafe { JS_Call(ctx, fn_val, el, 1, &args) };
    if (jsIsException(res)) {
        wkfClearExc(ctx);
        return jsNull();
    }
    return res;
}

fn wkfGetDoc(ctx: *JSContext, global: JSValue): JSValue {
    return wkfGetStrProp(ctx, global, "document");
}

fn wkfSetOnAllGlobals(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, global, name, JS_DupValue(ctx, val)); }
    const win = wkfGetStrProp(ctx, global, "window");
    if (wkfIsObj(win) && !wkfSameObj(win, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, win, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, win);
    const gt = wkfGetStrProp(ctx, global, "globalThis");
    if (wkfIsObj(gt) && !wkfSameObj(gt, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, gt);
}

fn wkfGetEventCtor(ctx: *JSContext, global: JSValue, name: [*:0]const u8): JSValue {
    const ne = wkfGetStrProp(ctx, global, "__capsurf_nativeEvents");
    if (wkfIsObj(ne)) {
        const ctor = wkfGetStrProp(ctx, ne, name);
        if (JS_IsFunction(ctx, ctor)) {
            JS_FreeValue(ctx, ne);
            return ctor;
        }
        JS_FreeValue(ctx, ctor);
    }
    JS_FreeValue(ctx, ne);
    const gc = wkfGetStrProp(ctx, global, name);
    if (JS_IsFunction(ctx, gc)) return gc;
    JS_FreeValue(ctx, gc);
    return jsUndefined();
}

fn wkfGetEventCtorFallback(ctx: *JSContext, global: JSValue, primary: [*:0]const u8, secondary: [*:0]const u8): JSValue {
    const c1 = wkfGetEventCtor(ctx, global, primary);
    if (JS_IsFunction(ctx, c1)) return c1;
    JS_FreeValue(ctx, c1);
    const c2 = wkfGetEventCtor(ctx, global, secondary);
    if (JS_IsFunction(ctx, c2)) return c2;
    JS_FreeValue(ctx, c2);
    return wkfGetEventCtor(ctx, global, "Event");
}

fn wkfNewEvent2(ctx: *JSContext, ctor: JSValue, type_str: []const u8, opts: JSValue): JSValue {
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    const t = jsNewString(ctx, type_str);
    defer JS_FreeValue(ctx, t);
    let args: [2]JSValue = [t, opts];
    const ev = unsafe { JS_CallConstructor(ctx, ctor, 2, &args) };
    if (jsIsException(ev)) {
        wkfClearExc(ctx);
        return jsUndefined();
    }
    return ev;
}

fn wkfDispatchTrusted(ctx: *JSContext, global: JSValue, target: JSValue, ev: JSValue): bool {
    if (!wkfIsObj(target) || !wkfIsObj(ev)) return true;
    const dt = wkfGetStrProp(ctx, global, "__capsurf_dispatchTrustedEvent");
    if (JS_IsFunction(ctx, dt)) {
        let args: [2]JSValue = [target, ev];
        const res = unsafe { JS_Call(ctx, dt, global, 2, &args) };
        JS_FreeValue(ctx, dt);
        if (jsIsException(res)) {
            wkfClearExc(ctx);
            return true;
        }
        defer JS_FreeValue(ctx, res);
        return jsToBool(ctx, res);
    }
    JS_FreeValue(ctx, dt);
    const res = wkfCallMethod1(ctx, target, "dispatchEvent", ev);
    defer JS_FreeValue(ctx, res);
    return jsToBool(ctx, res);
}

fn wkfGetComputedStyle(ctx: *JSContext, global: JSValue, el: JSValue, pseudo: ([]const u8)?): JSValue {
    const gcs = wkfGetStrProp(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return jsNull();
    if (p := pseudo) {
        const ps = jsNewString(ctx, p);
        defer JS_FreeValue(ctx, ps);
        let args: [2]JSValue = [el, ps];
        const res = unsafe { JS_Call(ctx, gcs, global, 2, &args) };
        if (jsIsException(res)) {
            wkfClearExc(ctx);
            return jsNull();
        }
        return res;
    }
    let args: [1]JSValue = [el];
    const res = unsafe { JS_Call(ctx, gcs, global, 1, &args) };
    if (jsIsException(res)) {
        wkfClearExc(ctx);
        return jsNull();
    }
    return res;
}

fn wkfGetArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!wkfIsObj(arr)) return 0;
    const lv = wkfGetStrProp(ctx, arr, "length");
    defer JS_FreeValue(ctx, lv);
    const n = wkfToI32(ctx, lv, 0);
    return if (n > 0) @as(u32, @intCast(n)) else 0;
}

fn wkfNodeIsConnected(ctx: *JSContext, global: JSValue, container: JSValue): bool {
    if (!wkfIsObj(container)) return false;
    const doc = wkfGetDoc(ctx, global);
    defer JS_FreeValue(ctx, doc);
    if (wkfSameObj(container, doc)) return true;
    const body = wkfGetStrProp(ctx, doc, "body");
    defer JS_FreeValue(ctx, body);
    if (wkfIsObj(body) && wkfSameObj(container, body)) return true;
    return wkfGetPropBool(ctx, container, "isConnected");
}

// ============================================================================
// Section 14: Named Globals on window for elements with IDs
// ============================================================================

@c fn wkfNamedGetterFn(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    return unsafe { JS_DupValue(ctx, func_data[0]) };
}

@c fn wkfNamedSetterFn(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { func_data[0] }, 0);
    if (ptr != null) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, global, ptr.?, JS_DupValue(ctx, val), JS_PROP_C_W_E); }
        JS_FreeCString(ctx, ptr);
    } else {
        wkfClearExc(ctx);
    }
    return jsUndefined();
}

fn wkfHasOwnOrProtoProp(ctx: *JSContext, obj: JSValue, name_z: [*:0]const u8): bool {
    const atom = JS_NewAtom(ctx, name_z);
    defer JS_FreeAtom(ctx, atom);
    const has = JS_HasProperty(ctx, obj, atom);
    if (has < 0) {
        wkfClearExc(ctx);
        return true;
    }
    return has != 0;
}

fn wkfDefineNamedPropOn(ctx: *JSContext, target: JSValue, name_z: [*:0]const u8, getter: JSValue, setter: JSValue) {
    const atom = JS_NewAtom(ctx, name_z);
    defer JS_FreeAtom(ctx, atom);
    * = JS_DefinePropertyGetSet(
        ctx,
        target,
        atom,
        JS_DupValue(ctx, getter),
        JS_DupValue(ctx, setter),
        JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE,
    );
}

fn wkfStampNamedGlobals(ctx: *JSContext, global: JSValue, node: JSValue) {
    if (!wkfIsObj(node)) return;
    const alloc = std.heap.page_allocator;
    const nt = wkfGetNodeType(ctx, node);
    if (nt == 1) {
        const id_val = wkfGetStrProp(ctx, node, "id");
        if (id_val.tag == JS_TAG_STRING) {
            const id_slice = wkfToSlice(ctx, alloc, id_val);
            defer wkfFreeSlice(alloc, id_slice);
            if (id_slice.len > 0) {
                const c0 = id_slice[0];
                const bad_start = (c0 >= '0' && c0 <= '9') || c0 == '_' || c0 == '$';
                if (!bad_start) {
                    const id_z = wkfDupeZ(alloc, id_slice);
                    if (z := id_z) {
                        defer wkfFreeZ(alloc, z);
                        if (!wkfHasOwnOrProtoProp(ctx, global, z.ptr)) {
                            let gdata: [1]JSValue = [JS_DupValue(ctx, node)];
                            const getter = unsafe { JS_NewCFunctionData2(ctx, wkfNamedGetterFn, "get", 0, 0, 1, &gdata) };
                            JS_FreeValue(ctx, gdata[0]);

                            let sdata: [1]JSValue = [JS_DupValue(ctx, id_val)];
                            const setter = unsafe { JS_NewCFunctionData2(ctx, wkfNamedSetterFn, "set", 1, 0, 1, &sdata) };
                            JS_FreeValue(ctx, sdata[0]);

                            wkfDefineNamedPropOn(ctx, global, z.ptr, getter, setter);

                            const win = wkfGetStrProp(ctx, global, "window");
                            if (wkfIsObj(win) && !wkfSameObj(win, global) && !wkfHasOwnOrProtoProp(ctx, win, z.ptr)) {
                                wkfDefineNamedPropOn(ctx, win, z.ptr, getter, setter);
                            }
                            JS_FreeValue(ctx, win);

                            const gt = wkfGetStrProp(ctx, global, "globalThis");
                            if (wkfIsObj(gt) && !wkfSameObj(gt, global) && !wkfHasOwnOrProtoProp(ctx, gt, z.ptr)) {
                                wkfDefineNamedPropOn(ctx, gt, z.ptr, getter, setter);
                            }
                            JS_FreeValue(ctx, gt);

                            JS_FreeValue(ctx, getter);
                            JS_FreeValue(ctx, setter);
                        }
                    }
                }
            }
        }
        JS_FreeValue(ctx, id_val);
    }

    let kids = wkfGetStrProp(ctx, node, "childNodes");
    if (!wkfIsObj(kids)) {
        JS_FreeValue(ctx, kids);
        kids = wkfGetStrProp(ctx, node, "_children");
    }
    defer JS_FreeValue(ctx, kids);
    const klen = wkfGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        wkfStampNamedGlobals(ctx, global, k);
        JS_FreeValue(ctx, k);
    }
}

fn wkfStampFragmentChildren(ctx: *JSContext, global: JSValue, frag: JSValue) {
    if (!wkfIsObj(frag)) return;
    if (wkfGetNodeType(ctx, frag) != 11) return;
    let kids = wkfGetStrProp(ctx, frag, "childNodes");
    if (!wkfIsObj(kids)) {
        JS_FreeValue(ctx, kids);
        kids = wkfGetStrProp(ctx, frag, "_children");
    }
    defer JS_FreeValue(ctx, kids);
    const klen = wkfGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        wkfStampNamedGlobals(ctx, global, k);
        JS_FreeValue(ctx, k);
    }
}

fn wkfDispatchSimpleEvent(ctx: *JSContext, global: JSValue, target: JSValue, ev_type: []const u8) {
    if (!wkfIsObj(target)) return;
    const dp = wkfGetStrProp(ctx, target, "dispatchEvent");
    defer JS_FreeValue(ctx, dp);
    if (!JS_IsFunction(ctx, dp)) return;
    const ev_ctor = wkfGetEventCtor(ctx, global, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;
    const t = jsNewString(ctx, ev_type);
    defer JS_FreeValue(ctx, t);
    let cargs: [1]JSValue = [t];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, &cargs) };
    if (jsIsException(ev)) {
        wkfClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, ev);
    let dargs: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, dp, target, 1, &dargs) };
    if (jsIsException(r)) wkfClearExc(ctx);
    else JS_FreeValue(ctx, r);
}

fn wkfIsJsMime(ct: []const u8): bool {
    return wkfEql(ct, "text/javascript") ||
        wkfEql(ct, "application/javascript") ||
        wkfEql(ct, "application/x-javascript") ||
        wkfEql(ct, "text/ecmascript") ||
        wkfEql(ct, "application/ecmascript") ||
        wkfEql(ct, "text/jscript") ||
        wkfEql(ct, "text/livescript") ||
        wkfEql(ct, "text/javascript1.0") ||
        wkfEql(ct, "text/javascript1.1") ||
        wkfEql(ct, "text/javascript1.2") ||
        wkfEql(ct, "text/javascript1.3") ||
        wkfEql(ct, "text/javascript1.4") ||
        wkfEql(ct, "text/javascript1.5");
}

@c fn wkfScriptBufThenFn(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const child = unsafe { func_data[0] };
    const enc_val = unsafe { func_data[1] };
    const buf = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const td_ctor = wkfGetStrProp(ctx, global, "TextDecoder");
    const u8_ctor = wkfGetStrProp(ctx, global, "Uint8Array");
    defer JS_FreeValue(ctx, td_ctor);
    defer JS_FreeValue(ctx, u8_ctor);

    let code_val = jsNewString(ctx, "");
    if (JS_IsFunction(ctx, td_ctor) && JS_IsFunction(ctx, u8_ctor)) {
        let u8args: [1]JSValue = [buf];
        const u8arr = unsafe { JS_CallConstructor(ctx, u8_ctor, 1, &u8args) };
        if (!jsIsException(u8arr)) {
            defer JS_FreeValue(ctx, u8arr);
            let tdargs: [1]JSValue = [enc_val];
            let td = unsafe { JS_CallConstructor(ctx, td_ctor, 1, &tdargs) };
            if (jsIsException(td)) {
                wkfClearExc(ctx);
                const utf8_s = jsNewString(ctx, "utf-8");
                defer JS_FreeValue(ctx, utf8_s);
                let fb_args: [1]JSValue = [utf8_s];
                td = unsafe { JS_CallConstructor(ctx, td_ctor, 1, &fb_args) };
            }
            if (!jsIsException(td)) {
                defer JS_FreeValue(ctx, td);
                const dec_buf = wkfCallMethod1(ctx, td, "decode", u8arr);
                if (!jsIsUndefined(dec_buf)) {
                    JS_FreeValue(ctx, code_val);
                    code_val = dec_buf;
                } else {
                    JS_FreeValue(ctx, dec_buf);
                }
            } else {
                wkfClearExc(ctx);
            }
        } else {
            wkfClearExc(ctx);
        }
    }
    defer JS_FreeValue(ctx, code_val);

    let clen: usize = 0;
    const cptr = JS_ToCStringLen2(ctx, &clen, code_val, 0);
    if (cptr != null) {
        const eval_res = JS_Eval(ctx, cptr.?, clen, "<script>", WKF_EVAL_TYPE_GLOBAL);
        JS_FreeCString(ctx, cptr);
        if (jsIsException(eval_res)) {
            wkfClearExc(ctx);
            wkfDispatchSimpleEvent(ctx, global, child, "error");
        } else {
            JS_FreeValue(ctx, eval_res);
            wkfDispatchSimpleEvent(ctx, global, child, "load");
        }
    } else {
        wkfClearExc(ctx);
        wkfDispatchSimpleEvent(ctx, global, child, "error");
    }
    return jsUndefined();
}

@c fn wkfScriptFetchThenFn(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const alloc = std.heap.page_allocator;
    const child = unsafe { func_data[0] };
    const resp = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const headers = wkfGetStrProp(ctx, resp, "headers");
    defer JS_FreeValue(ctx, headers);

    let xcto_slice = wkfOwnedSlice(alloc, "");
    defer wkfFreeSlice(alloc, xcto_slice);
    let raw_ct_slice = wkfOwnedSlice(alloc, "");
    defer wkfFreeSlice(alloc, raw_ct_slice);

    if (wkfIsObj(headers)) {
        const k1 = jsNewString(ctx, "x-content-type-options");
        defer JS_FreeValue(ctx, k1);
        const v1 = wkfCallMethod1(ctx, headers, "get", k1);
        if (!jsIsNull(v1) && !jsIsUndefined(v1)) {
            wkfFreeSlice(alloc, xcto_slice);
            xcto_slice = wkfToSlice(ctx, alloc, v1);
        }
        JS_FreeValue(ctx, v1);

        const k2 = jsNewString(ctx, "content-type");
        defer JS_FreeValue(ctx, k2);
        const v2 = wkfCallMethod1(ctx, headers, "get", k2);
        if (!jsIsNull(v2) && !jsIsUndefined(v2)) {
            wkfFreeSlice(alloc, raw_ct_slice);
            raw_ct_slice = wkfToSlice(ctx, alloc, v2);
        }
        JS_FreeValue(ctx, v2);
    }

    const comma_pos = std.mem.indexOfScalar(u8, xcto_slice, ',') orelse xcto_slice.len;
    const first_tok_low = wkfToLower(alloc, wkfTrimAscii(xcto_slice[0..comma_pos]));
    defer wkfFreeSlice(alloc, first_tok_low);

    let ct_essence = wkfOwnedSlice(alloc, "");
    defer wkfFreeSlice(alloc, ct_essence);
    let charset_val = jsUndefined();
    defer JS_FreeValue(ctx, charset_val);

    const extract_fn = wkfGetStrProp(ctx, global, "__capsurf_extractMimeInfo");
    if (raw_ct_slice.len > 0 && JS_IsFunction(ctx, extract_fn)) {
        const rct_js = jsNewString(ctx, raw_ct_slice);
        defer JS_FreeValue(ctx, rct_js);
        let eargs: [1]JSValue = [rct_js];
        const info = unsafe { JS_Call(ctx, extract_fn, global, 1, &eargs) };
        if (!jsIsException(info) && wkfIsObj(info)) {
            wkfFreeSlice(alloc, ct_essence);
            ct_essence = wkfGetPropSlice(ctx, alloc, info, "essence");
            JS_FreeValue(ctx, charset_val);
            charset_val = wkfGetStrProp(ctx, info, "charset");
            JS_FreeValue(ctx, info);
        } else {
            if (jsIsException(info)) wkfClearExc(ctx);
            else JS_FreeValue(ctx, info);
        }
    } else {
        const semi_pos = std.mem.indexOfScalar(u8, raw_ct_slice, ';') orelse raw_ct_slice.len;
        wkfFreeSlice(alloc, ct_essence);
        ct_essence = wkfToLower(alloc, wkfTrimAscii(raw_ct_slice[0..semi_pos]));
    }
    JS_FreeValue(ctx, extract_fn);

    if (wkfEql(first_tok_low, "nosniff") && !wkfIsJsMime(ct_essence)) {
        wkfDispatchSimpleEvent(ctx, global, child, "error");
        return jsUndefined();
    }

    let enc_label = jsUndefined();
    if (!jsIsUndefined(charset_val) && !jsIsNull(charset_val) && jsToBool(ctx, charset_val)) {
        enc_label = JS_DupValue(ctx, charset_val);
    } else {
        const cc = wkfGetStrProp(ctx, child, "charset");
        if (!jsIsUndefined(cc) && !jsIsNull(cc) && jsToBool(ctx, cc)) {
            enc_label = cc;
        } else {
            JS_FreeValue(ctx, cc);
            enc_label = jsNewString(ctx, "utf-8");
        }
    }
    defer JS_FreeValue(ctx, enc_label);

    const ab_prom = wkfCallMethod0(ctx, resp, "arrayBuffer");
    defer JS_FreeValue(ctx, ab_prom);
    if (!wkfIsObj(ab_prom)) return jsUndefined();

    let bdata: [2]JSValue = [JS_DupValue(ctx, child), JS_DupValue(ctx, enc_label)];
    const on_buf = unsafe { JS_NewCFunctionData2(ctx, wkfScriptBufThenFn, "", 1, 0, 2, &bdata) };
    JS_FreeValue(ctx, bdata[0]);
    JS_FreeValue(ctx, bdata[1]);
    defer JS_FreeValue(ctx, on_buf);

    return wkfCallMethod1(ctx, ab_prom, "then", on_buf);
}

@c fn wkfScriptFetchErrFn(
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
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    wkfDispatchSimpleEvent(ctx, global, unsafe { func_data[0] }, "error");
    return jsUndefined();
}

@c fn wkfMediaFetchThenFn(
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
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    wkfDispatchSimpleEvent(ctx, global, unsafe { func_data[0] }, "progress");
    return jsUndefined();
}

@c fn wkfNoopFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn wkfWrappedAppendChildFn(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const alloc = std.heap.page_allocator;
    const orig_fn = unsafe { func_data[0] };
    const child = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let cargs: [1]JSValue = [child];
    const res = unsafe { JS_Call(ctx, orig_fn, this_val, argc, &cargs) };
    if (jsIsException(res)) return res;

    if (wkfIsObj(child) && wkfNodeIsConnected(ctx, global, this_val)) {
        const tag = wkfGetTagLower(ctx, alloc, child);
        defer wkfFreeSlice(alloc, tag);
        if (wkfEql(tag, "iframe") || wkfEql(tag, "frame")) {
            const cw = wkfGetStrProp(ctx, child, "contentWindow");
            JS_FreeValue(ctx, cw);
        } else if (wkfEql(tag, "audio") || wkfEql(tag, "video")) {
            const queued_v = wkfGetStrProp(ctx, child, "__capsurf_media_src_queued");
            const src_already_queued = jsToBool(ctx, queued_v);
            JS_FreeValue(ctx, queued_v);
            const src_val = if (src_already_queued) jsUndefined() else wkfGetStrProp(ctx, child, "src");
            defer JS_FreeValue(ctx, src_val);
            if (!src_already_queued && jsToBool(ctx, src_val)) {
                const s_src = wkfToSlice(ctx, alloc, src_val);
                defer wkfFreeSlice(alloc, s_src);
                const fetch_fn = wkfGetStrProp(ctx, global, "fetch");
                defer JS_FreeValue(ctx, fetch_fn);
                if (JS_IsFunction(ctx, fetch_fn)) {
                    let co_is_null = true;
                    let co_use_creds = false;
                    const ga_fn = wkfGetStrProp(ctx, child, "getAttribute");
                    if (JS_IsFunction(ctx, ga_fn)) {
                        const co_key = jsNewString(ctx, "crossorigin");
                        const co_v = wkfCallMethod1(ctx, child, "getAttribute", co_key);
                        JS_FreeValue(ctx, co_key);
                        if (!jsIsException(co_v) && !jsIsNull(co_v) && !jsIsUndefined(co_v)) {
                            co_is_null = false;
                            const co_s = wkfToSlice(ctx, alloc, co_v);
                            if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, co_s, " \t\r\n"), "use-credentials")) {
                                co_use_creds = true;
                            }
                            wkfFreeSlice(alloc, co_s);
                        }
                        if (jsIsException(co_v)) wkfClearExc(ctx) else JS_FreeValue(ctx, co_v);
                    }
                    JS_FreeValue(ctx, ga_fn);
                    const f_mode: []const u8 = if (co_is_null) "no-cors" else "cors";
                    const f_creds: []const u8 = if (co_is_null || co_use_creds) "include" else "same-origin";
                    let fetch_this = global;
                    let owns_ft = false;
                    const od_m = wkfGetStrProp(ctx, child, "ownerDocument");
                    if (wkfIsObj(od_m)) {
                        const dv_m = wkfGetStrProp(ctx, od_m, "defaultView");
                        if (wkfIsObj(dv_m)) {
                            fetch_this = dv_m;
                            owns_ft = true;
                        } else {
                            JS_FreeValue(ctx, dv_m);
                        }
                    }
                    JS_FreeValue(ctx, od_m);
                    defer if (owns_ft) JS_FreeValue(ctx, fetch_this);
                    const src_js = jsNewString(ctx, s_src);
                    const init_obj = JS_NewObject(ctx);
                    const hdrs = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, hdrs, "Range", jsNewString(ctx, "bytes=0-"));
                        * = JS_SetPropertyStr(ctx, init_obj, "headers", hdrs);
                        * = JS_SetPropertyStr(ctx, init_obj, "mode", jsNewString(ctx, f_mode));
                        * = JS_SetPropertyStr(ctx, init_obj, "credentials", jsNewString(ctx, f_creds));
                        * = JS_SetPropertyStr(ctx, init_obj, "_resourceType", jsNewString(ctx, tag));
                    }
                    defer JS_FreeValue(ctx, src_js);
                    defer JS_FreeValue(ctx, init_obj);
                    let fargs: [2]JSValue = [src_js, init_obj];
                    const prom = unsafe { JS_Call(ctx, fetch_fn, fetch_this, 2, &fargs) };
                    if (jsIsException(prom)) {
                        wkfClearExc(ctx);
                    } else {
                        defer JS_FreeValue(ctx, prom);
                        if (wkfIsObj(prom)) {
                            let tdata: [1]JSValue = [JS_DupValue(ctx, child)];
                            const on_ok = unsafe { JS_NewCFunctionData2(ctx, wkfMediaFetchThenFn, "", 0, 0, 1, &tdata) };
                            JS_FreeValue(ctx, tdata[0]);
                            const on_err = unsafe { JS_NewCFunction2(ctx, wkfNoopFn, "", 0, JS_CFUNC_generic, 0) };
                            defer JS_FreeValue(ctx, on_ok);
                            defer JS_FreeValue(ctx, on_err);
                            const p2 = wkfCallMethod2(ctx, prom, "then", on_ok, on_err);
                            JS_FreeValue(ctx, p2);
                        }
                    }
                }
            }
        }
    }
    return res;
}

@c fn wkfWrappedInsertBeforeFn(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0] };
    const new_child = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const ref_child = if (argc > 1) unsafe { argv[1] } else jsUndefined();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let cargs: [2]JSValue = [new_child, ref_child];
    const res = unsafe { JS_Call(ctx, orig_fn, this_val, argc, &cargs) };
    if (jsIsException(res)) return res;

    return res;
}

fn installNamedGlobalsHooks(ctx: *JSContext, global: JSValue) {
    const node_ctor = wkfGetStrProp(ctx, global, "Node");
    const el_ctor = wkfGetStrProp(ctx, global, "Element");
    const node_proto = wkfGetStrProp(ctx, node_ctor, "prototype");
    const el_proto = wkfGetStrProp(ctx, el_ctor, "prototype");
    defer JS_FreeValue(ctx, node_ctor);
    defer JS_FreeValue(ctx, el_ctor);
    defer JS_FreeValue(ctx, node_proto);
    defer JS_FreeValue(ctx, el_proto);

    let orig_append = wkfGetStrProp(ctx, el_proto, "appendChild");
    if (!JS_IsFunction(ctx, orig_append)) {
        JS_FreeValue(ctx, orig_append);
        orig_append = wkfGetStrProp(ctx, node_proto, "appendChild");
    }
    if (JS_IsFunction(ctx, orig_append)) {
        let adata: [1]JSValue = [orig_append];
        const wrapped = unsafe { JS_NewCFunctionData2(ctx, wkfWrappedAppendChildFn, "appendChild", 1, 0, 1, &adata) };
        if (wkfIsObj(node_proto)) unsafe { * = JS_SetPropertyStr(ctx, node_proto, "appendChild", JS_DupValue(ctx, wrapped)); }
        if (wkfIsObj(el_proto)) unsafe { * = JS_SetPropertyStr(ctx, el_proto, "appendChild", JS_DupValue(ctx, wrapped)); }
        JS_FreeValue(ctx, wrapped);
    }
    JS_FreeValue(ctx, orig_append);

    let orig_insert = wkfGetStrProp(ctx, el_proto, "insertBefore");
    if (!JS_IsFunction(ctx, orig_insert)) {
        JS_FreeValue(ctx, orig_insert);
        orig_insert = wkfGetStrProp(ctx, node_proto, "insertBefore");
    }
    if (JS_IsFunction(ctx, orig_insert)) {
        let idata: [1]JSValue = [orig_insert];
        const wrapped = unsafe { JS_NewCFunctionData2(ctx, wkfWrappedInsertBeforeFn, "insertBefore", 2, 0, 1, &idata) };
        if (wkfIsObj(node_proto)) unsafe { * = JS_SetPropertyStr(ctx, node_proto, "insertBefore", JS_DupValue(ctx, wrapped)); }
        if (wkfIsObj(el_proto)) unsafe { * = JS_SetPropertyStr(ctx, el_proto, "insertBefore", JS_DupValue(ctx, wrapped)); }
        JS_FreeValue(ctx, wrapped);
    }
    JS_FreeValue(ctx, orig_insert);
}

// ============================================================================
// Section 13: Sequential Tab Focus & ContentEditable Helpers
// ============================================================================

fn wkfIsTabFocusHidden(ctx: *JSContext, global: JSValue, el: JSValue): bool {
    if (!wkfIsObj(el) || wkfGetNodeType(ctx, el) != 1) return true;
    if (wkfGetPropBool(ctx, el, "hidden") || wkfHasAttribute(ctx, el, "hidden")) return true;
    const alloc = std.heap.page_allocator;
    const st = wkfGetStrProp(ctx, el, "style");
    if (wkfIsObj(st)) {
        const disp = wkfGetPropSlice(ctx, alloc, st, "display");
        const is_none = wkfEql(disp, "none");
        wkfFreeSlice(alloc, disp);
        if (is_none) {
            JS_FreeValue(ctx, st);
            return true;
        }
    }
    JS_FreeValue(ctx, st);
    const cs = wkfGetComputedStyle(ctx, global, el, null);
    defer JS_FreeValue(ctx, cs);
    if (wkfIsObj(cs)) {
        const disp = wkfGetPropSlice(ctx, alloc, cs, "display");
        const is_none = wkfEql(disp, "none");
        wkfFreeSlice(alloc, disp);
        if (is_none) return true;
    }
    return false;
}

fn wkfIsTabFocusDisabled(ctx: *JSContext, el: JSValue): bool {
    if (!wkfIsObj(el)) return false;
    return wkfGetPropBool(ctx, el, "disabled") || wkfHasAttribute(ctx, el, "disabled");
}

fn wkfIsTabFocusInert(ctx: *JSContext, el: JSValue): bool {
    if (!wkfIsObj(el)) return false;
    return wkfGetPropBool(ctx, el, "inert") || wkfHasAttribute(ctx, el, "inert");
}

fn wkfIsNaturallyFocusable(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): bool {
    if (!wkfIsObj(el) || wkfGetNodeType(ctx, el) != 1) return false;
    const tag = wkfGetTagLower(ctx, alloc, el);
    defer wkfFreeSlice(alloc, tag);
    if (wkfEql(tag, "a")) {
        return wkfHasAttribute(ctx, el, "href") || wkfGetPropBool(ctx, el, "href");
    }
    if (wkfEql(tag, "button") || wkfEql(tag, "select") || wkfEql(tag, "textarea")) return true;
    if (wkfEql(tag, "input")) {
        const av = wkfGetAttribute(ctx, el, "type");
        let type_s = wkfOwnedSlice(alloc, "");
        if (!jsIsNull(av) && !jsIsUndefined(av)) {
            wkfFreeSlice(alloc, type_s);
            type_s = wkfToSlice(ctx, alloc, av);
        } else {
            wkfFreeSlice(alloc, type_s);
            type_s = wkfGetPropSlice(ctx, alloc, el, "type");
        }
        JS_FreeValue(ctx, av);
        const low = wkfToLower(alloc, type_s);
        wkfFreeSlice(alloc, type_s);
        defer wkfFreeSlice(alloc, low);
        return !wkfEql(low, "hidden");
    }
    const ce_attr = wkfGetAttribute(ctx, el, "contenteditable");
    defer JS_FreeValue(ctx, ce_attr);
    if (ce_attr.tag == JS_TAG_STRING) {
        const ce_s = wkfToSlice(ctx, alloc, ce_attr);
        defer wkfFreeSlice(alloc, ce_s);
        if (wkfEql(ce_s, "true") || ce_s.len == 0) return true;
    }
    const ce_prop = wkfGetPropSlice(ctx, alloc, el, "contentEditable");
    defer wkfFreeSlice(alloc, ce_prop);
    return wkfEql(ce_prop, "true");
}

fn wkfParseSignedInt(s: []const u8): i32? {
    if (s.len == 0) return null;
    let idx: usize = 0;
    let neg = false;
    if (s[0] == '-') {
        neg = true;
        idx = 1;
    } else if (s[0] == '+') {
        idx = 1;
    }
    if (idx >= s.len) return null;
    let acc: i64 = 0;
    while (idx < s.len) : (idx += 1) {
        const ch = s[idx];
        if (ch < '0' || ch > '9') return null;
        acc = acc * 10 + @as(i64, ch - '0');
        if (acc > 2147483647) acc = 2147483647;
    }
    return if (neg) @as(i32, @intCast(-acc)) else @as(i32, @intCast(acc));
}

fn wkfParseTabIndex(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): i32? {
    const attr_val = wkfGetAttribute(ctx, el, "tabindex");
    defer JS_FreeValue(ctx, attr_val);
    const has_attr = wkfHasAttribute(ctx, el, "tabindex") || !jsIsNull(attr_val);
    if (has_attr) {
        const raw = wkfToSlice(ctx, alloc, attr_val);
        defer wkfFreeSlice(alloc, raw);
        const trimmed = wkfTrimAscii(raw);
        if (v := wkfParseSignedInt(trimmed)) return v;
        if (wkfIsNaturallyFocusable(ctx, alloc, el)) return 0;
        return null;
    }
    if (wkfIsNaturallyFocusable(ctx, alloc, el)) return 0;
    return null;
}

const WkfFocusItem = struct {
    el: JSValue,
    tabindex: i32,
    order: usize,
};

fn wkfTraverseFocusTree(
    ctx: *JSContext,
    global: JSValue,
    alloc: std.mem.Allocator,
    node: JSValue,
    parent_inert: bool,
    parent_hidden: bool,
    items: *ManagedVec<WkfFocusItem>,
) {
    if (!wkfIsObj(node) || wkfGetNodeType(ctx, node) != 1) return;
    const inert = parent_inert || wkfIsTabFocusInert(ctx, node);
    if (inert) return;
    const hidden = parent_hidden || wkfIsTabFocusHidden(ctx, global, node);
    if (hidden) return;

    if (!wkfIsTabFocusDisabled(ctx, node)) {
        if (ti := wkfParseTabIndex(ctx, alloc, node)) {
            if (ti >= 0) {
                items.push(WkfFocusItem{
                    el: JS_DupValue(ctx, node),
                    tabindex: ti,
                    order: items.items.len,
                }) catch {};
            }
        }
    }

    let kids = wkfGetStrProp(ctx, node, "children");
    if (!wkfIsObj(kids)) {
        JS_FreeValue(ctx, kids);
        kids = wkfGetStrProp(ctx, node, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    const klen = wkfGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, kids, i);
        if (wkfGetNodeType(ctx, ch) == 1) {
            wkfTraverseFocusTree(ctx, global, alloc, ch, inert, hidden, items);
        }
        JS_FreeValue(ctx, ch);
    }
}

fn wkfFocusItemLessThan(_: void, a: WkfFocusItem, b: WkfFocusItem): bool {
    if (a.tabindex != b.tabindex) return a.tabindex < b.tabindex;
    return a.order < b.order;
}

fn wkfNavigateTabFocus(ctx: *JSContext, global: JSValue, is_shift: bool) {
    const doc = wkfGetDoc(ctx, global);
    defer JS_FreeValue(ctx, doc);
    if (!wkfIsObj(doc)) return;

    const alloc = std.heap.page_allocator;
    let items = ManagedVec<WkfFocusItem>.init(alloc);
    defer {
        for (it of items.items) JS_FreeValue(ctx, it.el);
        items.deinit();
    }

    let root = wkfGetStrProp(ctx, doc, "documentElement");
    if (!wkfIsObj(root)) {
        JS_FreeValue(ctx, root);
        root = wkfGetStrProp(ctx, doc, "body");
    }
    if (!wkfIsObj(root)) {
        JS_FreeValue(ctx, root);
        root = JS_DupValue(ctx, doc);
    }
    defer JS_FreeValue(ctx, root);

    wkfTraverseFocusTree(ctx, global, alloc, root, false, false, &items);
    if (items.items.len == 0) return;

    let pos = ManagedVec<WkfFocusItem>.init(alloc);
    defer pos.deinit();
    let zero = ManagedVec<WkfFocusItem>.init(alloc);
    defer zero.deinit();

    for (it of items.items) {
        if (it.tabindex > 0) pos.push(it) catch {}
        else zero.push(it) catch {};
    }
    std.mem.sort(WkfFocusItem, pos.items, {}, wkfFocusItemLessThan);

    let ordered = ManagedVec<JSValue>.init(alloc);
    defer ordered.deinit();
    for (it of pos.items) ordered.push(it.el) catch {};
    for (it of zero.items) ordered.push(it.el) catch {};

    const total = ordered.items.len;
    if (total == 0) return;

    const current = wkfGetStrProp(ctx, doc, "activeElement");
    defer JS_FreeValue(ctx, current);
    let cur_idx: isize = -1;
    if (wkfIsObj(current)) {
        let i: usize = 0;
        while (i < total) : (i += 1) {
            if (wkfSameObj(ordered.items[i], current)) {
                cur_idx = @as(isize, @intCast(i));
                break;
            }
        }
    }

    let next_idx: usize = 0;
    if (cur_idx == -1) {
        next_idx = if (is_shift) total - 1 else 0;
    } else {
        const cur_u = @as(usize, @intCast(cur_idx));
        if (!is_shift) {
            next_idx = (cur_u + 1) % total;
        } else {
            next_idx = (cur_u + total - 1) % total;
        }
    }

    const next_el = ordered.items[next_idx];
    if (wkfIsObj(current) && !wkfSameObj(current, next_el)) {
        const br = wkfCallMethod0(ctx, current, "blur");
        JS_FreeValue(ctx, br);
    }
    if (wkfIsObj(next_el)) {
        const fr = wkfCallMethod0(ctx, next_el, "focus");
        JS_FreeValue(ctx, fr);
    }
}

fn wkfIsTargetContentEditable(ctx: *JSContext, el: JSValue): bool {
    if (!wkfIsObj(el)) return false;
    const ice = wkfGetStrProp(ctx, el, "isContentEditable");
    const is_ce_true = (ice.tag == 1) && jsToBool(ctx, ice);
    JS_FreeValue(ctx, ice);
    if (is_ce_true) return true;

    const alloc = std.heap.page_allocator;
    let cur = if (wkfGetNodeType(ctx, el) == 1) JS_DupValue(ctx, el) else wkfGetStrProp(ctx, el, "parentNode");
    while (wkfIsObj(cur)) {
        const nt = wkfGetNodeType(ctx, cur);
        if (nt == 1 && wkfHasAttribute(ctx, cur, "contenteditable")) {
            const raw = wkfGetAttribute(ctx, cur, "contenteditable");
            const s = if (jsIsNull(raw) || jsIsUndefined(raw)) wkfOwnedSlice(alloc, "") else wkfToSlice(ctx, alloc, raw);
            JS_FreeValue(ctx, raw);
            const low = wkfToLower(alloc, s);
            wkfFreeSlice(alloc, s);
            defer wkfFreeSlice(alloc, low);
            if (wkfEql(low, "false")) {
                JS_FreeValue(ctx, cur);
                return false;
            }
            if (low.len == 0 || wkfEql(low, "true") || wkfEql(low, "plaintext-only")) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        if (nt == 9) {
            const dm = wkfGetPropSlice(ctx, alloc, cur, "designMode");
            const dm_low = wkfToLower(alloc, dm);
            wkfFreeSlice(alloc, dm);
            const is_on = wkfEql(dm_low, "on");
            wkfFreeSlice(alloc, dm_low);
            JS_FreeValue(ctx, cur);
            return is_on;
        }
        let nxt = wkfGetStrProp(ctx, cur, "parentElement");
        if (!wkfIsObj(nxt)) {
            JS_FreeValue(ctx, nxt);
            nxt = wkfGetStrProp(ctx, cur, "parentNode");
        }
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn wkfFindEditingHost(ctx: *JSContext, el: JSValue): JSValue {
    let host = jsNull();
    let cur = if (wkfIsObj(el) && wkfGetNodeType(ctx, el) == 1) JS_DupValue(ctx, el) else wkfGetStrProp(ctx, el, "parentNode");
    while (wkfIsObj(cur) && wkfGetNodeType(ctx, cur) == 1) {
        if (wkfIsTargetContentEditable(ctx, cur)) {
            JS_FreeValue(ctx, host);
            host = JS_DupValue(ctx, cur);
        } else if (wkfIsObj(host)) {
            break;
        }
        let nxt = wkfGetStrProp(ctx, cur, "parentElement");
        if (!wkfIsObj(nxt)) {
            JS_FreeValue(ctx, nxt);
            nxt = wkfGetStrProp(ctx, cur, "parentNode");
        }
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);
    return host;
}

fn wkfGetSelectionInHost(ctx: *JSContext, global: JSValue, doc: JSValue, host: JSValue, out_sel: *JSValue, out_range: *JSValue) {
    out_sel.* = jsNull();
    out_range.* = jsNull();

    let sel = wkfCallMethod0(ctx, doc, "getSelection");
    if (!wkfIsObj(sel)) {
        JS_FreeValue(ctx, sel);
        sel = wkfCallMethod0(ctx, global, "getSelection");
    }
    if (!wkfIsObj(sel)) {
        JS_FreeValue(ctx, sel);
        return;
    }
    out_sel.* = sel;

    const rc = wkfGetPropI32(ctx, sel, "rangeCount", 0);
    if (rc > 0) {
        const r = wkfCallMethod1(ctx, sel, "getRangeAt", jsInt(0));
        if (wkfIsObj(r)) {
            const sc = wkfGetStrProp(ctx, r, "startContainer");
            defer JS_FreeValue(ctx, sc);
            if (wkfIsObj(sc)) {
                let inside = !wkfIsObj(host) || wkfSameObj(host, sc);
                if (!inside) {
                    const c_res = wkfCallMethod1(ctx, host, "contains", sc);
                    inside = jsToBool(ctx, c_res);
                    JS_FreeValue(ctx, c_res);
                }
                if (inside) {
                    out_range.* = r;
                    return;
                }
            }
        }
        JS_FreeValue(ctx, r);
    }
}

fn wkfMakeStaticTargetRange(ctx: *JSContext, sc: JSValue, so: i32, ec: JSValue, eo: i32): JSValue {
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "startContainer", JS_DupValue(ctx, sc));
        * = JS_SetPropertyStr(ctx, obj, "startOffset", jsInt(so));
        * = JS_SetPropertyStr(ctx, obj, "endContainer", JS_DupValue(ctx, ec));
        * = JS_SetPropertyStr(ctx, obj, "endOffset", jsInt(eo));
        * = JS_SetPropertyStr(ctx, obj, "collapsed", jsBool(wkfSameObj(sc, ec) && so == eo));
    }
    return obj;
}

@c fn wkfGetTargetRangesFn(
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
    return wkfCallMethod0(ctx, unsafe { func_data[0] }, "slice");
}

fn wkfCreateContentEditableInputEvent(
    ctx: *JSContext,
    global: JSValue,
    ev_type: []const u8,
    cancelable: bool,
    input_type: []const u8,
    data_val: JSValue,
    target_ranges: JSValue,
): JSValue {
    const in_ctor = wkfGetEventCtor(ctx, global, "InputEvent");
    const ev_ctor = wkfGetEventCtor(ctx, global, "Event");
    defer JS_FreeValue(ctx, in_ctor);
    defer JS_FreeValue(ctx, ev_ctor);

    const opts = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(cancelable));
        * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(true));
    }
    let ev = jsUndefined();
    if (JS_IsFunction(ctx, in_ctor)) {
        unsafe {
            * = JS_SetPropertyStr(ctx, opts, "inputType", jsNewString(ctx, input_type));
            * = JS_SetPropertyStr(ctx, opts, "data", JS_DupValue(ctx, data_val));
        }
        ev = wkfNewEvent2(ctx, in_ctor, ev_type, opts);
    } else {
        ev = wkfNewEvent2(ctx, ev_ctor, ev_type, opts);
        if (wkfIsObj(ev)) {
            unsafe {
                * = JS_SetPropertyStr(ctx, ev, "inputType", jsNewString(ctx, input_type));
                * = JS_SetPropertyStr(ctx, ev, "data", JS_DupValue(ctx, data_val));
            }
        }
    }
    JS_FreeValue(ctx, opts);

    if (wkfIsObj(ev) && wkfIsObj(target_ranges)) {
        const frozen = wkfCallMethod0(ctx, target_ranges, "slice");
        let fdata: [1]JSValue = [frozen];
        const gtr = unsafe { JS_NewCFunctionData2(ctx, wkfGetTargetRangesFn, "getTargetRanges", 0, 0, 1, &fdata) };
        JS_FreeValue(ctx, fdata[0]);
        unsafe { * = JS_SetPropertyStr(ctx, ev, "getTargetRanges", gtr); }
    }
    return ev;
}

fn wkfDispatchTextInputEvent(ctx: *JSContext, global: JSValue, target: JSValue, data: []const u8): bool {
    const ev_ctor = wkfGetEventCtor(ctx, global, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    const opts = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(true));
        * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(true));
    }
    const ev = wkfNewEvent2(ctx, ev_ctor, "textInput", opts);
    JS_FreeValue(ctx, opts);
    if (!wkfIsObj(ev)) return true;
    defer JS_FreeValue(ctx, ev);

    const data_js = jsNewString(ctx, data);
    unsafe { * = JS_DefinePropertyValueStr(ctx, ev, "data", data_js, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE); }
    const r = wkfCallMethod1(ctx, target, "dispatchEvent", ev);
    JS_FreeValue(ctx, r);
    return !wkfGetPropBool(ctx, ev, "defaultPrevented");
}

fn wkfFindFirstTextNode(ctx: *JSContext, node: JSValue): JSValue {
    if (!wkfIsObj(node)) return jsNull();
    const nt = wkfGetNodeType(ctx, node);
    if (nt == 3) return JS_DupValue(ctx, node);
    if (nt == 1) {
        const alloc = std.heap.page_allocator;
        const tag = wkfGetTagLower(ctx, alloc, node);
        const skip = wkfEql(tag, "head") || wkfEql(tag, "style") || wkfEql(tag, "script") || wkfEql(tag, "template") || wkfEql(tag, "title") || wkfEql(tag, "meta") || wkfEql(tag, "link");
        wkfFreeSlice(alloc, tag);
        if (skip) return jsNull();
    }
    const cs = wkfGetStrProp(ctx, node, "childNodes");
    defer JS_FreeValue(ctx, cs);
    const len = wkfGetArrayLen(ctx, cs);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const child_node = JS_GetPropertyUint32(ctx, cs, i);
        const found = wkfFindFirstTextNode(ctx, child_node);
        JS_FreeValue(ctx, child_node);
        if (wkfIsObj(found)) return found;
    }
    return jsNull();
}

fn wkfGetTextData(ctx: *JSContext, alloc: std.mem.Allocator, node: JSValue): []u8 {
    const dv = wkfGetStrProp(ctx, node, "data");
    if (!jsIsUndefined(dv)) {
        defer JS_FreeValue(ctx, dv);
        return wkfToSlice(ctx, alloc, dv);
    }
    JS_FreeValue(ctx, dv);
    return wkfGetPropSlice(ctx, alloc, node, "textContent");
}

fn wkfSetTextData(ctx: *JSContext, node: JSValue, txt: []const u8) {
    const dv = wkfGetStrProp(ctx, node, "data");
    const is_str = dv.tag == JS_TAG_STRING;
    JS_FreeValue(ctx, dv);
    const js_s = jsNewString(ctx, txt);
    if (is_str) {
        unsafe { * = JS_SetPropertyStr(ctx, node, "data", js_s); }
    } else {
        unsafe { * = JS_SetPropertyStr(ctx, node, "textContent", js_s); }
    }
}

fn wkfSelCollapse(ctx: *JSContext, sel: JSValue, node: JSValue, offset: i32) {
    if (!wkfIsObj(sel)) return;
    const r = wkfCallMethod2(ctx, sel, "collapse", node, jsInt(offset));
    JS_FreeValue(ctx, r);
}

fn wkfSelExtend(ctx: *JSContext, sel: JSValue, node: JSValue, offset: i32) {
    if (!wkfIsObj(sel)) return;
    const r = wkfCallMethod2(ctx, sel, "extend", node, jsInt(offset));
    JS_FreeValue(ctx, r);
}

fn wkfCallMethod3(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, arg0: JSValue, arg1: JSValue, arg2: JSValue): JSValue {
    if (!wkfIsObj(obj)) return jsUndefined();
    const func = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    if (!JS_IsFunction(ctx, func)) {
        JS_FreeValue(ctx, func);
        return jsUndefined();
    }
    let args: [3]JSValue = [arg0, arg1, arg2];
    const res = unsafe { JS_Call(ctx, func, obj, 3, &args) };
    JS_FreeValue(ctx, func);
    if (jsIsException(res)) {
        wkfClearExc(ctx);
        return jsUndefined();
    }
    return res;
}

fn wkfDecodeUtf8At(bytes: []const u8, idx: usize): struct { cp: u32, byte_len: usize, u16_len: u32 } {
    if (idx >= bytes.len) return .{ cp: 0, byte_len: 0, u16_len: 0 };
    const b0 = bytes[idx];
    if (b0 < 0x80) return .{ cp: @as(u32, b0), byte_len: 1, u16_len: 1 };
    if ((b0 & 0xE0) == 0xC0 && idx + 1 < bytes.len) {
        const cp = ((@as(u32, b0 & 0x1F)) << 6) | @as(u32, bytes[idx + 1] & 0x3F);
        return .{ cp: cp, byte_len: 2, u16_len: 1 };
    }
    if ((b0 & 0xF0) == 0xE0 && idx + 2 < bytes.len) {
        const cp = ((@as(u32, b0 & 0x0F)) << 12) | ((@as(u32, bytes[idx + 1] & 0x3F)) << 6) | @as(u32, bytes[idx + 2] & 0x3F);
        return .{ cp: cp, byte_len: 3, u16_len: 1 };
    }
    if ((b0 & 0xF8) == 0xF0 && idx + 3 < bytes.len) {
        const cp = ((@as(u32, b0 & 0x07)) << 18) | ((@as(u32, bytes[idx + 1] & 0x3F)) << 12) | ((@as(u32, bytes[idx + 2] & 0x3F)) << 6) | @as(u32, bytes[idx + 3] & 0x3F);
        return .{ cp: cp, byte_len: 4, u16_len: 2 };
    }
    return .{ cp: @as(u32, b0), byte_len: 1, u16_len: 1 };
}

fn wkfUtf8U16Len(bytes: []const u8): u32 {
    let bidx: usize = 0;
    let u16_len: u32 = 0;
    while (bidx < bytes.len) {
        const d = wkfDecodeUtf8At(bytes, bidx);
        if (d.byte_len == 0) break;
        bidx += d.byte_len;
        u16_len += d.u16_len;
    }
    return u16_len;
}

fn wkfU16OffsetToByteIdx(bytes: []const u8, target_u16: u32): usize {
    let bidx: usize = 0;
    let u16_pos: u32 = 0;
    while (bidx < bytes.len && u16_pos < target_u16) {
        const d = wkfDecodeUtf8At(bytes, bidx);
        if (d.byte_len == 0) break;
        bidx += d.byte_len;
        u16_pos += d.u16_len;
    }
    return bidx;
}

fn wkfWordCharClass(cp: u32): u8 {
    if (cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r' || cp == 0x00A0) return 0;
    if ((cp >= 0xAC00 && cp <= 0xD7A3) ||
        (cp >= 0x1100 && cp <= 0x11FF) ||
        (cp >= 0x3130 && cp <= 0x318F) ||
        (cp >= 0xA960 && cp <= 0xA97F) ||
        (cp >= 0xD7B0 && cp <= 0xD7FF))
    {
        return 1;
    }
    return 2;
}

fn wkfWordStepFwd(bytes: []const u8, start_u16: u32): u32 {
    let bidx = wkfU16OffsetToByteIdx(bytes, start_u16);
    let u16_pos = start_u16;
    while (bidx < bytes.len) {
        const d = wkfDecodeUtf8At(bytes, bidx);
        if (d.byte_len == 0) break;
        if (wkfWordCharClass(d.cp) != 0) break;
        bidx += d.byte_len;
        u16_pos += d.u16_len;
    }
    if (bidx < bytes.len) {
        const first = wkfDecodeUtf8At(bytes, bidx);
        const cls = wkfWordCharClass(first.cp);
        while (bidx < bytes.len) {
            const d = wkfDecodeUtf8At(bytes, bidx);
            if (d.byte_len == 0) break;
            if (wkfWordCharClass(d.cp) != cls) break;
            bidx += d.byte_len;
            u16_pos += d.u16_len;
        }
    }
    return u16_pos;
}

fn wkfWordStepBwd(bytes: []const u8, start_u16: u32): u32 {
    const alloc = std.heap.page_allocator;
    let cur_u16: u32 = 0;
    let bidx: usize = 0;
    let starts = ManagedVec<u32>.init(alloc);
    defer starts.deinit();
    let classes = ManagedVec<u8>.init(alloc);
    defer classes.deinit();
    while (bidx < bytes.len && cur_u16 < start_u16) {
        const d = wkfDecodeUtf8At(bytes, bidx);
        if (d.byte_len == 0) break;
        * = starts.push(cur_u16) catch {};
        * = classes.push(wkfWordCharClass(d.cp)) catch {};
        bidx += d.byte_len;
        cur_u16 += d.u16_len;
    }
    let idx = starts.items.len;
    while (idx > 0 && classes.items[idx - 1] == 0) {
        idx -= 1;
    }
    if (idx > 0) {
        const cls = classes.items[idx - 1];
        while (idx > 0 && classes.items[idx - 1] == cls) {
            idx -= 1;
        }
    }
    return if (idx < starts.items.len) starts.items[idx] else start_u16;
}

fn wkfIsDblClickWordChar(cp: u32): bool {
    if ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9') || cp == '_') return true;
    if (cp >= 0x80 && cp != 0x00A0) return true;
    return false;
}

fn wkfCollectTextNodesIn(ctx: *JSContext, alloc: std.mem.Allocator, root: JSValue, out_list: *ManagedVec<JSValue>, depth: u32) {
    if (!wkfIsObj(root) || depth > 256) return;
    const nt = wkfGetNodeType(ctx, root);
    if (nt == 3) {
        * = out_list.push(JS_DupValue(ctx, root)) catch {};
        return;
    }
    const clist = wkfGetStrProp(ctx, root, "childNodes");
    if (!wkfIsObj(clist)) {
        JS_FreeValue(ctx, clist);
        return;
    }
    defer JS_FreeValue(ctx, clist);
    const clen = wkfGetPropI32(ctx, clist, "length", 0);
    let i: i32 = 0;
    while (i < clen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(i)));
        wkfCollectTextNodesIn(ctx, alloc, ch, out_list, depth + 1);
        JS_FreeValue(ctx, ch);
    }
}

fn wkfIsUserSelectNone(ctx: *JSContext, global: JSValue, alloc: std.mem.Allocator, node: JSValue): bool {
    if (!wkfIsObj(node)) return false;
    let cur = if (wkfGetNodeType(ctx, node) == 1) JS_DupValue(ctx, node) else wkfGetStrProp(ctx, node, "parentNode");
    let guard: usize = 0;
    while (wkfIsObj(cur) && guard < 256) : (guard += 1) {
        if (wkfGetNodeType(ctx, cur) == 1) {
            const tag = wkfGetTagLower(ctx, alloc, cur);
            const is_ctrl = wkfEql(tag, "input") || wkfEql(tag, "textarea");
            wkfFreeSlice(alloc, tag);
            if (is_ctrl || wkfIsTargetContentEditable(ctx, cur)) {
                JS_FreeValue(ctx, cur);
                return false;
            }
            const cs = wkfCallMethod1(ctx, global, "getComputedStyle", cur);
            if (wkfIsObj(cs)) {
                let us = wkfGetPropSlice(ctx, alloc, cs, "userSelect");
                if (us.len == 0) {
                    wkfFreeSlice(alloc, us);
                    us = wkfGetPropSlice(ctx, alloc, cs, "webkitUserSelect");
                }
                JS_FreeValue(ctx, cs);
                const us_low = wkfToLower(alloc, us);
                wkfFreeSlice(alloc, us);
                const is_none = wkfEql(us_low, "none");
                const is_sel = wkfEql(us_low, "text") || wkfEql(us_low, "all") || wkfEql(us_low, "contain");
                wkfFreeSlice(alloc, us_low);
                if (is_none) {
                    JS_FreeValue(ctx, cur);
                    return true;
                }
                if (is_sel) {
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            } else {
                JS_FreeValue(ctx, cs);
            }
        }
        const p = wkfGetStrProp(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn wkfGetTextRangeRect(ctx: *JSContext, doc: JSValue, node: JSValue): JSValue {
    if (!wkfIsObj(doc) || !wkfIsObj(node)) return jsNull();
    const range = wkfCallMethod0(ctx, doc, "createRange");
    if (!wkfIsObj(range)) {
        JS_FreeValue(ctx, range);
        return jsNull();
    }
    const sr = wkfCallMethod1(ctx, range, "selectNodeContents", node);
    JS_FreeValue(ctx, sr);
    const rect = wkfCallMethod0(ctx, range, "getBoundingClientRect");
    JS_FreeValue(ctx, range);
    if (!wkfIsObj(rect)) {
        JS_FreeValue(ctx, rect);
        return jsNull();
    }
    return rect;
}

fn wkfFindHitTextNodeRec(ctx: *JSContext, doc: JSValue, el: JSValue, x: f64, y: f64, best_node: *JSValue, best_dist: *f64, exact: *bool) {
    if (exact.* || !wkfIsObj(el)) return;
    const cn = wkfGetStrProp(ctx, el, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (!wkfIsObj(cn)) return;
    const len_v = wkfGetStrProp(ctx, cn, "length");
    const len = @as(i32, @intFromFloat(wkfGetPropF64(ctx, cn, "length", 0.0)));
    JS_FreeValue(ctx, len_v);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const child = JS_GetPropertyUint32(ctx, cn, @as(u32, @intCast(i)));
        if (!wkfIsObj(child)) {
            JS_FreeValue(ctx, child);
            continue;
        }
        const cnt = wkfGetNodeType(ctx, child);
        if (cnt == 3) {
            const rect = wkfGetTextRangeRect(ctx, doc, child);
            if (wkfIsObj(rect)) {
                const rl = wkfGetPropF64(ctx, rect, "left", 0.0);
                const rt = wkfGetPropF64(ctx, rect, "top", 0.0);
                const rw = wkfGetPropF64(ctx, rect, "width", 0.0);
                const rh = wkfGetPropF64(ctx, rect, "height", 0.0);
                JS_FreeValue(ctx, rect);
                if (rw > 0.0 || rh > 0.0) {
                    const dx = if (x < rl) (rl - x) else if (x > rl + rw) (x - (rl + rw)) else 0.0;
                    const dy = if (y < rt) (rt - y) else if (y > rt + rh) (y - (rt + rh)) else 0.0;
                    if (dx == 0.0 && dy == 0.0) {
                        JS_FreeValue(ctx, best_node.*);
                        best_node.* = child;
                        best_dist.* = 0.0;
                        exact.* = true;
                        return;
                    }
                    const dist = dy * 10000.0 + dx;
                    if (dist < best_dist.*) {
                        JS_FreeValue(ctx, best_node.*);
                        best_node.* = JS_DupValue(ctx, child);
                        best_dist.* = dist;
                    }
                }
            } else {
                JS_FreeValue(ctx, rect);
            }
        } else if (cnt == 1) {
            wkfFindHitTextNodeRec(ctx, doc, child, x, y, best_node, best_dist, exact);
            if (exact.*) {
                JS_FreeValue(ctx, child);
                return;
            }
        }
        JS_FreeValue(ctx, child);
    }
}

fn wkfFindClickCaretPos(ctx: *JSContext, alloc: std.mem.Allocator, target: JSValue, x: f64, y: f64, out_node: *JSValue, out_off: *i32): bool {
    if (!wkfIsObj(target)) return false;
    const nt = wkfGetNodeType(ctx, target);
    if (nt == 3) {
        const td = wkfGetTextData(ctx, alloc, target);
        const u16_len = @as(i32, @intCast(wkfUtf8U16Len(td)));
        wkfFreeSlice(alloc, td);
        let offset: i32 = 0;
        const parent = wkfGetStrProp(ctx, target, "parentNode");
        if (wkfIsObj(parent) && wkfGetNodeType(ctx, parent) == 1) {
            const r = wkfCallMethod0(ctx, parent, "getBoundingClientRect");
            if (wkfIsObj(r)) {
                const rw = wkfGetPropF64(ctx, r, "width", 0.0);
                if (rw > 0.0) {
                    const rel_x = x - wkfGetPropF64(ctx, r, "left", 0.0);
                    if (rel_x <= 4.0 || (u16_len <= 1 && rel_x <= rw * 0.55)) {
                        offset = 0;
                    } else {
                        const rounded = @as(i32, @intFromFloat(@round(rel_x / 8.0)));
                        offset = @max(@as(i32, 0), @min(u16_len, rounded));
                    }
                }
            }
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, parent);
        out_node.* = JS_DupValue(ctx, target);
        out_off.* = offset;
        return true;
    }
    if (nt != 1) return false;
    const tag = wkfGetTagLower(ctx, alloc, target);
    const skip_tag = wkfEql(tag, "button") || wkfEql(tag, "input") || wkfEql(tag, "textarea") || wkfEql(tag, "select") || wkfEql(tag, "option");
    const is_anchor = wkfEql(tag, "a");
    const is_img = wkfEql(tag, "img");
    wkfFreeSlice(alloc, tag);
    if (skip_tag) return false;
    if (is_anchor && wkfHasAttribute(ctx, target, "href")) return false;

    if (is_img) {
        const parent = wkfGetStrProp(ctx, target, "parentNode");
        if (wkfIsObj(parent)) {
            let idx: i32 = 0;
            let prev = wkfGetStrProp(ctx, target, "previousSibling");
            while (wkfIsObj(prev)) {
                idx += 1;
                const p2 = wkfGetStrProp(ctx, prev, "previousSibling");
                JS_FreeValue(ctx, prev);
                prev = p2;
            }
            JS_FreeValue(ctx, prev);
            const r = wkfCallMethod0(ctx, target, "getBoundingClientRect");
            if (wkfIsObj(r)) {
                const rl = wkfGetPropF64(ctx, r, "left", 0.0);
                const rw = wkfGetPropF64(ctx, r, "width", 0.0);
                if (x > rl + rw * 0.5) idx += 1;
            }
            JS_FreeValue(ctx, r);
            out_node.* = parent;
            out_off.* = idx;
            return true;
        }
        JS_FreeValue(ctx, parent);
        return false;
    }

    let tn = jsNull();
    const doc = wkfGetStrProp(ctx, target, "ownerDocument");
    if (wkfIsObj(doc)) {
        let best_dist: f64 = 1.0e30;
        let exact = false;
        wkfFindHitTextNodeRec(ctx, doc, target, x, y, &tn, &best_dist, &exact);
    }
    if (!wkfIsObj(tn)) {
        JS_FreeValue(ctx, tn);
        tn = wkfFindFirstTextNode(ctx, target);
    }
    if (wkfIsObj(tn)) {
        const td = wkfGetTextData(ctx, alloc, tn);
        const u16_len = @as(i32, @intCast(wkfUtf8U16Len(td)));
        wkfFreeSlice(alloc, td);
        let offset: i32 = 0;
        let r = if (wkfIsObj(doc)) wkfGetTextRangeRect(ctx, doc, tn) else jsNull();
        if (!wkfIsObj(r) || wkfGetPropF64(ctx, r, "width", 0.0) <= 0.0) {
            JS_FreeValue(ctx, r);
            r = wkfCallMethod0(ctx, target, "getBoundingClientRect");
        }
        if (wkfIsObj(r)) {
            const rw = wkfGetPropF64(ctx, r, "width", 0.0);
            if (rw > 0.0) {
                const rel_x = x - wkfGetPropF64(ctx, r, "left", 0.0);
                if (rel_x <= 4.0 || (u16_len <= 1 && rel_x <= rw * 0.55)) {
                    offset = 0;
                } else {
                    const rounded = @as(i32, @intFromFloat(@round(rel_x / 8.0)));
                    offset = @max(@as(i32, 0), @min(u16_len, rounded));
                }
            }
        }
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, doc);
        out_node.* = tn;
        out_off.* = offset;
        return true;
    }
    JS_FreeValue(ctx, doc);
    JS_FreeValue(ctx, tn);
    if (wkfIsTargetContentEditable(ctx, target)) {
        out_node.* = JS_DupValue(ctx, target);
        out_off.* = 0;
        return true;
    }
    return false;
}

fn wkfApplyCEInsertText(ctx: *JSContext, doc: JSValue, host: JSValue, sel: JSValue, range: JSValue, text: []const u8) {
    const alloc = std.heap.page_allocator;
    if (!wkfIsObj(range)) {
        const ft = wkfFindFirstTextNode(ctx, host);
        defer JS_FreeValue(ctx, ft);
        if (wkfIsObj(ft)) {
            const cur = wkfGetTextData(ctx, alloc, ft);
            defer wkfFreeSlice(alloc, cur);
            const parts: [2][]const u8 = [text, cur];
            const next = std.mem.concat(alloc, u8, &parts) catch return;
            defer wkfFreeSlice(alloc, next);
            wkfSetTextData(ctx, ft, next);
            wkfSelCollapse(ctx, sel, ft, @as(i32, @intCast(text.len)));
            return;
        }
        const tjs = jsNewString(ctx, text);
        defer JS_FreeValue(ctx, tjs);
        const tn = wkfCallMethod1(ctx, doc, "createTextNode", tjs);
        defer JS_FreeValue(ctx, tn);
        const ar = wkfCallMethod1(ctx, host, "appendChild", tn);
        JS_FreeValue(ctx, ar);
        wkfSelCollapse(ctx, sel, tn, @as(i32, @intCast(text.len)));
        return;
    }

    if (!wkfGetPropBool(ctx, range, "collapsed")) {
        const dr = wkfCallMethod0(ctx, range, "deleteContents");
        JS_FreeValue(ctx, dr);
    }
    const sc = wkfGetStrProp(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, sc);
    const so = wkfGetPropI32(ctx, range, "startOffset", 0);
    const nt = wkfGetNodeType(ctx, sc);
    if (nt == 3) {
        const cur = wkfGetTextData(ctx, alloc, sc);
        defer wkfFreeSlice(alloc, cur);
        const split_u = if (so < 0) @as(usize, 0) else @min(@as(usize, @intCast(so)), cur.len);
        const parts: [3][]const u8 = [cur[0..split_u], text, cur[split_u..]];
        const next = std.mem.concat(alloc, u8, &parts) catch return;
        defer wkfFreeSlice(alloc, next);
        wkfSetTextData(ctx, sc, next);
        wkfSelCollapse(ctx, sel, sc, so + @as(i32, @intCast(text.len)));
    } else if (nt == 1) {
        const tjs = jsNewString(ctx, text);
        defer JS_FreeValue(ctx, tjs);
        const tn = wkfCallMethod1(ctx, doc, "createTextNode", tjs);
        defer JS_FreeValue(ctx, tn);
        const cs = wkfGetStrProp(ctx, sc, "childNodes");
        defer JS_FreeValue(ctx, cs);
        const ref_node = if (so >= 0 && @as(u32, @intCast(so)) < wkfGetArrayLen(ctx, cs))
            JS_GetPropertyUint32(ctx, cs, @as(u32, @intCast(so)))
        else
            jsNull();
        defer JS_FreeValue(ctx, ref_node);
        const ir = wkfCallMethod2(ctx, sc, "insertBefore", tn, ref_node);
        JS_FreeValue(ctx, ir);
        wkfSelCollapse(ctx, sel, tn, @as(i32, @intCast(text.len)));
    }
}

fn wkfCEIsSameObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn wkfCEIsWsOnly(s: []const u8): bool {
    for (ch of s) {
        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') return false;
    }
    return true;
}

fn wkfCEIsNonEditableEl(ctx: *JSContext, el: JSValue): bool {
    if (wkfGetNodeType(ctx, el) != 1) return false;
    if (!wkfHasAttribute(ctx, el, "contenteditable")) return false;
    const raw = wkfGetAttribute(ctx, el, "contenteditable");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return false;
    const alloc = std.heap.page_allocator;
    const s = wkfToSlice(ctx, alloc, raw);
    defer wkfFreeSlice(alloc, s);
    return std.ascii.eqlIgnoreCase(s, "false");
}

fn wkfCEIsBlockTag(tag: []const u8): bool {
    return wkfEql(tag, "p") || wkfEql(tag, "div") || wkfEql(tag, "li") ||
        wkfEql(tag, "blockquote") || wkfEql(tag, "pre") ||
        wkfEql(tag, "h1") || wkfEql(tag, "h2") || wkfEql(tag, "h3") ||
        wkfEql(tag, "h4") || wkfEql(tag, "h5") || wkfEql(tag, "h6") ||
        wkfEql(tag, "dt") || wkfEql(tag, "dd") || wkfEql(tag, "tr") ||
        wkfEql(tag, "section") || wkfEql(tag, "article") || wkfEql(tag, "header") ||
        wkfEql(tag, "footer") || wkfEql(tag, "main") || wkfEql(tag, "nav") || wkfEql(tag, "aside");
}

fn wkfCEHasChildBlock(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): bool {
    const clist = wkfGetStrProp(ctx, el, "childNodes");
    if (!wkfIsObj(clist)) {
        JS_FreeValue(ctx, clist);
        return false;
    }
    defer JS_FreeValue(ctx, clist);
    const clen = wkfGetPropI32(ctx, clist, "length", 0);
    let i: i32 = 0;
    while (i < clen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(i)));
        if (wkfGetNodeType(ctx, ch) == 1) {
            const ctag = wkfGetTagLower(ctx, alloc, ch);
            const is_blk = wkfCEIsBlockTag(ctag) || wkfEql(ctag, "ul") || wkfEql(ctag, "ol") || wkfEql(ctag, "table");
            wkfFreeSlice(alloc, ctag);
            if (is_blk) {
                JS_FreeValue(ctx, ch);
                return true;
            }
        }
        JS_FreeValue(ctx, ch);
    }
    return false;
}

fn wkfCECollectLineBlocks(ctx: *JSContext, alloc: std.mem.Allocator, node: JSValue, out_blocks: *ManagedVec<JSValue>, depth: u32) {
    if (depth > 32 || !wkfIsObj(node)) return;
    const clist = wkfGetStrProp(ctx, node, "childNodes");
    if (!wkfIsObj(clist)) {
        JS_FreeValue(ctx, clist);
        return;
    }
    defer JS_FreeValue(ctx, clist);
    const clen = wkfGetPropI32(ctx, clist, "length", 0);
    let i: i32 = 0;
    while (i < clen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(i)));
        if (wkfGetNodeType(ctx, ch) == 1) {
            const ctag = wkfGetTagLower(ctx, alloc, ch);
            const is_list = wkfEql(ctag, "ul") || wkfEql(ctag, "ol") || wkfEql(ctag, "table") || wkfEql(ctag, "tbody");
            const is_blk = wkfCEIsBlockTag(ctag);
            wkfFreeSlice(alloc, ctag);
            if (is_list) {
                wkfCECollectLineBlocks(ctx, alloc, ch, out_blocks, depth + 1);
            } else if (is_blk) {
                if (wkfCEHasChildBlock(ctx, alloc, ch)) {
                    wkfCECollectLineBlocks(ctx, alloc, ch, out_blocks, depth + 1);
                } else {
                    out_blocks.push(JS_DupValue(ctx, ch)) catch {};
                }
            }
        }
        JS_FreeValue(ctx, ch);
    }
}

fn wkfCEContainsNode(ctx: *JSContext, parent: JSValue, target: JSValue): bool {
    if (wkfCEIsSameObj(parent, target)) return true;
    const res = wkfCallMethod1(ctx, parent, "contains", target);
    const ok = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return ok;
}

fn wkfCEFindChildIndex(ctx: *JSContext, parent: JSValue, child: JSValue): i32 {
    const clist = wkfGetStrProp(ctx, parent, "childNodes");
    if (!wkfIsObj(clist)) {
        JS_FreeValue(ctx, clist);
        return -1;
    }
    defer JS_FreeValue(ctx, clist);
    const clen = wkfGetPropI32(ctx, clist, "length", 0);
    let i: i32 = 0;
    while (i < clen) : (i += 1) {
        const cur_child = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(i)));
        const eq = wkfCEIsSameObj(cur_child, child);
        JS_FreeValue(ctx, cur_child);
        if (eq) return i;
    }
    return -1;
}

fn wkfCEGetFirstPosInBlock(ctx: *JSContext, alloc: std.mem.Allocator, block: JSValue, out_node: *JSValue, out_off: *i32) {
    const clist = wkfGetStrProp(ctx, block, "childNodes");
    if (wkfIsObj(clist)) {
        defer JS_FreeValue(ctx, clist);
        const clen = wkfGetPropI32(ctx, clist, "length", 0);
        let i: i32 = 0;
        while (i < clen) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(i)));
            const nt = wkfGetNodeType(ctx, ch);
            if (nt == 3) {
                const td = wkfGetTextData(ctx, alloc, ch);
                const ws = wkfCEIsWsOnly(td);
                wkfFreeSlice(alloc, td);
                if (!ws) {
                    out_node.* = ch;
                    out_off.* = 0;
                    return;
                }
            } else if (nt == 1) {
                if (wkfCEIsNonEditableEl(ctx, ch)) {
                    JS_FreeValue(ctx, ch);
                    out_node.* = JS_DupValue(ctx, block);
                    out_off.* = i;
                    return;
                }
                const ctag = wkfGetTagLower(ctx, alloc, ch);
                const is_br = wkfEql(ctag, "br");
                wkfFreeSlice(alloc, ctag);
                if (is_br) {
                    JS_FreeValue(ctx, ch);
                    out_node.* = JS_DupValue(ctx, block);
                    out_off.* = i;
                    return;
                }
                let sub_n = jsNull();
                let sub_o: i32 = 0;
                wkfCEGetFirstPosInBlock(ctx, alloc, ch, &sub_n, &sub_o);
                JS_FreeValue(ctx, ch);
                if (wkfIsObj(sub_n)) {
                    out_node.* = sub_n;
                    out_off.* = sub_o;
                    return;
                }
                JS_FreeValue(ctx, sub_n);
            }
            JS_FreeValue(ctx, ch);
        }
    } else {
        JS_FreeValue(ctx, clist);
    }
    out_node.* = JS_DupValue(ctx, block);
    out_off.* = 0;
}

fn wkfCEGetLastPosInBlock(ctx: *JSContext, alloc: std.mem.Allocator, block: JSValue, out_node: *JSValue, out_off: *i32) {
    const clist = wkfGetStrProp(ctx, block, "childNodes");
    if (wkfIsObj(clist)) {
        defer JS_FreeValue(ctx, clist);
        const clen = wkfGetPropI32(ctx, clist, "length", 0);
        let i: i32 = clen;
        while (i > 0) {
            i -= 1;
            const ch = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(i)));
            const nt = wkfGetNodeType(ctx, ch);
            if (nt == 3) {
                const td = wkfGetTextData(ctx, alloc, ch);
                const tlen = @as(i32, @intCast(td.len));
                const ws = wkfCEIsWsOnly(td);
                wkfFreeSlice(alloc, td);
                if (!ws) {
                    out_node.* = ch;
                    out_off.* = tlen;
                    return;
                }
            } else if (nt == 1) {
                if (wkfCEIsNonEditableEl(ctx, ch)) {
                    JS_FreeValue(ctx, ch);
                    out_node.* = JS_DupValue(ctx, block);
                    out_off.* = i + 1;
                    return;
                }
                const ctag = wkfGetTagLower(ctx, alloc, ch);
                const is_br = wkfEql(ctag, "br");
                wkfFreeSlice(alloc, ctag);
                if (is_br) {
                    JS_FreeValue(ctx, ch);
                    out_node.* = JS_DupValue(ctx, block);
                    out_off.* = i;
                    return;
                }
                let sub_n = jsNull();
                let sub_o: i32 = 0;
                wkfCEGetLastPosInBlock(ctx, alloc, ch, &sub_n, &sub_o);
                JS_FreeValue(ctx, ch);
                if (wkfIsObj(sub_n)) {
                    out_node.* = sub_n;
                    out_off.* = sub_o;
                    return;
                }
                JS_FreeValue(ctx, sub_n);
            }
            JS_FreeValue(ctx, ch);
        }
    } else {
        JS_FreeValue(ctx, clist);
    }
    out_node.* = JS_DupValue(ctx, block);
    out_off.* = 0;
}

fn wkfCEParseCssLenCh(s: []const u8): f64 {
    let i: usize = 0;
    while (i < s.len && (s[i] == ' ' || s[i] == '\t')) : (i += 1) {}
    let num_end = i;
    while (num_end < s.len && ((s[num_end] >= '0' && s[num_end] <= '9') || s[num_end] == '.' || s[num_end] == '-')) : (num_end += 1) {}
    if (num_end == i) return 0.0;
    const val = std.fmt.parseFloat(f64, s[i..num_end]) catch return 0.0;
    const unit = s[num_end..];
    if (std.mem.startsWith(u8, unit, "ch")) return val;
    if (std.mem.startsWith(u8, unit, "px")) return val / 8.0;
    return 0.0;
}

fn wkfCEGetBlockMarginCh(ctx: *JSContext, global: JSValue, alloc: std.mem.Allocator, block: JSValue): i32 {
    const cs = wkfCallMethod1(ctx, global, "getComputedStyle", block);
    if (wkfIsObj(cs)) {
        defer JS_FreeValue(ctx, cs);
        const ml = wkfGetPropSlice(ctx, alloc, cs, "marginLeft");
        const ml_ch = wkfCEParseCssLenCh(ml);
        wkfFreeSlice(alloc, ml);
        if (ml_ch > 0.1) return @as(i32, @intFromFloat(@round(ml_ch)));
        const mis = wkfGetPropSlice(ctx, alloc, cs, "marginInlineStart");
        const mis_ch = wkfCEParseCssLenCh(mis);
        wkfFreeSlice(alloc, mis);
        if (mis_ch > 0.1) return @as(i32, @intFromFloat(@round(mis_ch)));
    } else {
        JS_FreeValue(ctx, cs);
    }
    const ctag = wkfGetTagLower(ctx, alloc, block);
    const is_bq = wkfEql(ctag, "blockquote");
    wkfFreeSlice(alloc, ctag);
    if (is_bq) return 5;
    return 0;
}

fn wkfCEGetPosForCol(ctx: *JSContext, alloc: std.mem.Allocator, block: JSValue, target_col: i32, out_node: *JSValue, out_off: *i32) {
    let first_n = jsNull();
    let first_o: i32 = 0;
    wkfCEGetFirstPosInBlock(ctx, alloc, block, &first_n, &first_o);
    if (wkfIsObj(first_n) && wkfGetNodeType(ctx, first_n) == 3) {
        const td = wkfGetTextData(ctx, alloc, first_n);
        const tlen = @as(i32, @intCast(td.len));
        wkfFreeSlice(alloc, td);
        const clamped = if (target_col < 0) 0 else if (target_col > tlen) tlen else target_col;
        out_node.* = first_n;
        out_off.* = clamped;
        return;
    }
    out_node.* = first_n;
    out_off.* = first_o;
}

const WkfCEVisSeg = struct {
    node: JSValue,
    start_off: i32,
    end_off: i32,
};

const WkfCEVisLine = struct {
    blk_idx: usize,
    segs: ManagedVec<WkfCEVisSeg>,
    total_chars: i32,
};

fn wkfCEParseCssPx(s: []const u8, default_v: f64): f64 {
    let i: usize = 0;
    while (i < s.len && (s[i] == ' ' || s[i] == '\t')) : (i += 1) {}
    let num_end = i;
    while (num_end < s.len && ((s[num_end] >= '0' && s[num_end] <= '9') || s[num_end] == '.' || s[num_end] == '-')) : (num_end += 1) {}
    if (num_end == i) return default_v;
    return std.fmt.parseFloat(f64, s[i..num_end]) catch default_v;
}

fn wkfCEPreserveWs(ctx: *JSContext, global: JSValue, alloc: std.mem.Allocator, el: JSValue): bool {
    const cs = wkfCallMethod1(ctx, global, "getComputedStyle", el);
    if (!wkfIsObj(cs)) {
        JS_FreeValue(ctx, cs);
        return false;
    }
    defer JS_FreeValue(ctx, cs);
    const ws = wkfGetPropSlice(ctx, alloc, cs, "whiteSpace");
    defer wkfFreeSlice(alloc, ws);
    return wkfEql(ws, "pre") || wkfEql(ws, "pre-wrap") || wkfEql(ws, "pre-line") || wkfEql(ws, "break-spaces");
}

fn wkfCEBuildVisLinesRec(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    node: JSValue,
    blk_idx: usize,
    max_chars: i32,
    preserve_ws: bool,
    out_lines: *ManagedVec<WkfCEVisLine>,
    cur_line: *WkfCEVisLine,
    pending_wbr: *bool,
    depth: u32,
) {
    if (depth > 32 || !wkfIsObj(node)) return;
    const clist = wkfGetStrProp(ctx, node, "childNodes");
    if (!wkfIsObj(clist)) {
        JS_FreeValue(ctx, clist);
        return;
    }
    defer JS_FreeValue(ctx, clist);
    const clen = wkfGetPropI32(ctx, clist, "length", 0);
    let i: i32 = 0;
    while (i < clen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(i)));
        const nt = wkfGetNodeType(ctx, ch);
        if (nt == 3) {
            const td = wkfGetTextData(ctx, alloc, ch);
            const u16_len = @as(i32, @intCast(wkfUtf8U16Len(td)));
            const ws_only = wkfCEIsWsOnly(td);
            wkfFreeSlice(alloc, td);
            if (u16_len > 0 && (preserve_ws || !ws_only)) {
                if (pending_wbr.* && cur_line.total_chars > 0 && (cur_line.total_chars + u16_len > max_chars || cur_line.total_chars >= max_chars)) {
                    out_lines.push(cur_line.*) catch {};
                    cur_line.* = WkfCEVisLine{ blk_idx: blk_idx, segs: ManagedVec<WkfCEVisSeg>.init(alloc), total_chars: 0 };
                }
                pending_wbr.* = false;
                let pos: i32 = 0;
                while (pos < u16_len) {
                    if (cur_line.total_chars >= max_chars && cur_line.total_chars > 0) {
                        out_lines.push(cur_line.*) catch {};
                        cur_line.* = WkfCEVisLine{ blk_idx: blk_idx, segs: ManagedVec<WkfCEVisSeg>.init(alloc), total_chars: 0 };
                    }
                    const avail = if (max_chars > cur_line.total_chars) (max_chars - cur_line.total_chars) else max_chars;
                    const take = @min(u16_len - pos, avail);
                    cur_line.segs.push(WkfCEVisSeg{
                        node: JS_DupValue(ctx, ch),
                        start_off: pos,
                        end_off: pos + take,
                    }) catch {};
                    cur_line.total_chars += take;
                    pos += take;
                }
            }
        } else if (nt == 1) {
            const ctag = wkfGetTagLower(ctx, alloc, ch);
            const is_br = wkfEql(ctag, "br");
            const is_wbr = wkfEql(ctag, "wbr");
            wkfFreeSlice(alloc, ctag);
            if (is_br) {
                pending_wbr.* = false;
                out_lines.push(cur_line.*) catch {};
                cur_line.* = WkfCEVisLine{ blk_idx: blk_idx, segs: ManagedVec<WkfCEVisSeg>.init(alloc), total_chars: 0 };
            } else if (is_wbr) {
                pending_wbr.* = true;
            } else {
                wkfCEBuildVisLinesRec(ctx, alloc, ch, blk_idx, max_chars, preserve_ws, out_lines, cur_line, pending_wbr, depth + 1);
            }
        }
        JS_FreeValue(ctx, ch);
    }
}

fn wkfCEIsMonospace(ff: []const u8): bool {
    const needle = "monospace";
    if (ff.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= ff.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(ff[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn wkfCECollectVisualLinesInBlock(
    ctx: *JSContext,
    global: JSValue,
    alloc: std.mem.Allocator,
    blk: JSValue,
    blk_idx: usize,
    out_lines: *ManagedVec<WkfCEVisLine>,
) {
    let max_chars: i32 = 0x3fffffff;
    let preserve_ws = false;
    let pad_l: f64 = 0.0;
    let pad_r: f64 = 0.0;
    let font_px: f64 = 16.0;
    let is_mono = false;
    const cs = wkfCallMethod1(ctx, global, "getComputedStyle", blk);
    if (wkfIsObj(cs)) {
        const pl_s = wkfGetPropSlice(ctx, alloc, cs, "paddingLeft");
        const pr_s = wkfGetPropSlice(ctx, alloc, cs, "paddingRight");
        const fs_s = wkfGetPropSlice(ctx, alloc, cs, "fontSize");
        const ws_s = wkfGetPropSlice(ctx, alloc, cs, "whiteSpace");
        const ff_s = wkfGetPropSlice(ctx, alloc, cs, "fontFamily");
        pad_l = wkfCEParseCssPx(pl_s, 0.0);
        pad_r = wkfCEParseCssPx(pr_s, 0.0);
        font_px = wkfCEParseCssPx(fs_s, 16.0);
        is_mono = wkfCEIsMonospace(ff_s);
        preserve_ws = wkfEql(ws_s, "pre") || wkfEql(ws_s, "pre-wrap") || wkfEql(ws_s, "pre-line") || wkfEql(ws_s, "break-spaces");
        const no_wrap = wkfEql(ws_s, "nowrap") || wkfEql(ws_s, "pre");
        wkfFreeSlice(alloc, pl_s);
        wkfFreeSlice(alloc, pr_s);
        wkfFreeSlice(alloc, fs_s);
        wkfFreeSlice(alloc, ws_s);
        wkfFreeSlice(alloc, ff_s);
        if (!no_wrap) {
            const rect = wkfCallMethod0(ctx, blk, "getBoundingClientRect");
            if (wkfIsObj(rect)) {
                const rw = wkfGetPropF64(ctx, rect, "width", 0.0);
                const content_w = rw - pad_l - pad_r;
                const ch_w = if (font_px > 0.0) (font_px * (if (is_mono) 0.60 else 0.5)) else 8.0;
                if (content_w > 0.5 && ch_w > 0.0) {
                    max_chars = @max(@as(i32, 1), @as(i32, @intFromFloat(@floor(content_w / ch_w + 0.001))));
                }
            }
            JS_FreeValue(ctx, rect);
        }
    }
    JS_FreeValue(ctx, cs);

    let cur_line = WkfCEVisLine{ blk_idx: blk_idx, segs: ManagedVec<WkfCEVisSeg>.init(alloc), total_chars: 0 };
    let pending_wbr = false;
    wkfCEBuildVisLinesRec(ctx, alloc, blk, blk_idx, max_chars, preserve_ws, out_lines, &cur_line, &pending_wbr, 0);
    if (cur_line.segs.items.len > 0 || out_lines.items.len == 0) {
        out_lines.push(cur_line) catch {};
    } else {
        cur_line.segs.deinit();
    }
}

fn wkfCEFreeVisLines(ctx: *JSContext, alloc: std.mem.Allocator, lines: *ManagedVec<WkfCEVisLine>) {
    for (*ln of lines.items) {
        for (sg of ln.segs.items) JS_FreeValue(ctx, sg.node);
        ln.segs.deinit();
    }
    lines.deinit();
}

fn wkfCEPosInVisLine(ctx: *JSContext, line: *const WkfCEVisLine, target_col: i32, out_node: *JSValue, out_off: *i32) {
    if (line.segs.items.len == 0) {
        out_node.* = jsNull();
        out_off.* = 0;
        return;
    }
    const clamped = if (target_col <= 0) 0 else if (target_col >= line.total_chars) line.total_chars else target_col;
    let acc: i32 = 0;
    for (sg of line.segs.items) {
        const slen = sg.end_off - sg.start_off;
        if (clamped <= acc + slen) {
            out_node.* = JS_DupValue(ctx, sg.node);
            out_off.* = sg.start_off + (clamped - acc);
            return;
        }
        acc += slen;
    }
    const last_sg = line.segs.items[line.segs.items.len - 1];
    out_node.* = JS_DupValue(ctx, last_sg.node);
    out_off.* = last_sg.end_off;
}

fn wkfFindClickCaretPosXY(
    ctx: *JSContext,
    global: JSValue,
    alloc: std.mem.Allocator,
    target: JSValue,
    x: f64,
    y: f64,
    out_node: *JSValue,
    out_off: *i32,
    out_vis_line: *i32,
): bool {
    out_vis_line.* = -1;
    if (wkfIsTargetContentEditable(ctx, target)) {
        let host = wkfFindEditingHost(ctx, target);
        if (!wkfIsObj(host)) {
            JS_FreeValue(ctx, host);
            host = JS_DupValue(ctx, target);
        }
        defer JS_FreeValue(ctx, host);

        let lines = ManagedVec<WkfCEVisLine>.init(alloc);
        defer wkfCEFreeVisLines(ctx, alloc, &lines);
        wkfCECollectVisualLinesInBlock(ctx, global, alloc, host, 0, &lines);
        if (lines.items.len > 0 && lines.items[0].segs.items.len > 0) {
            let pad_l: f64 = 0.0;
            let pad_r: f64 = 0.0;
            let pad_t: f64 = 0.0;
            let font_px: f64 = 16.0;
            let line_h: f64 = 20.0;
            let is_mono = false;
            const cs = wkfCallMethod1(ctx, global, "getComputedStyle", host);
            if (wkfIsObj(cs)) {
                const pl_s = wkfGetPropSlice(ctx, alloc, cs, "paddingLeft");
                const pr_s = wkfGetPropSlice(ctx, alloc, cs, "paddingRight");
                const pt_s = wkfGetPropSlice(ctx, alloc, cs, "paddingTop");
                const fs_s = wkfGetPropSlice(ctx, alloc, cs, "fontSize");
                const lh_s = wkfGetPropSlice(ctx, alloc, cs, "lineHeight");
                const ff_s = wkfGetPropSlice(ctx, alloc, cs, "fontFamily");
                pad_l = wkfCEParseCssPx(pl_s, 0.0);
                pad_r = wkfCEParseCssPx(pr_s, 0.0);
                pad_t = wkfCEParseCssPx(pt_s, 0.0);
                font_px = wkfCEParseCssPx(fs_s, 16.0);
                is_mono = wkfCEIsMonospace(ff_s);
                line_h = wkfCEParseCssPx(lh_s, font_px * 1.25);
                if (line_h <= 0.0) line_h = 20.0;
                wkfFreeSlice(alloc, pl_s);
                wkfFreeSlice(alloc, pr_s);
                wkfFreeSlice(alloc, pt_s);
                wkfFreeSlice(alloc, fs_s);
                wkfFreeSlice(alloc, lh_s);
                wkfFreeSlice(alloc, ff_s);
            }
            JS_FreeValue(ctx, cs);

            const rect = wkfCallMethod0(ctx, host, "getBoundingClientRect");
            if (wkfIsObj(rect)) {
                const rl = wkfGetPropF64(ctx, rect, "left", 0.0);
                const rt = wkfGetPropF64(ctx, rect, "top", 0.0);
                const rw = wkfGetPropF64(ctx, rect, "width", 0.0);
                JS_FreeValue(ctx, rect);
                const rel_y = y - rt - pad_t;
                const raw_li = @as(i32, @intFromFloat(@floor(rel_y / line_h)));
                const max_li = @as(i32, @intCast(lines.items.len - 1));
                const li: i32 = @max(@as(i32, 0), @min(max_li, raw_li));
                const ln = &lines.items[@as(usize, @intCast(li))];
                if (ln.segs.items.len > 0) {
                    const content_w = rw - pad_l - pad_r;
                    const rel_x = x - rl - pad_l;
                    const ch_w = if (font_px > 0.0) (font_px * (if (is_mono) 0.60 else 0.5)) else 8.0;
                    let col: i32 = 0;
                    if (rel_x <= 4.0) {
                        col = 0;
                    } else if (content_w > 0.0 && rel_x >= content_w - 4.0) {
                        col = ln.total_chars;
                    } else {
                        col = @max(@as(i32, 0), @min(ln.total_chars, @as(i32, @intFromFloat(@round(rel_x / ch_w)))));
                    }
                    let nn = jsNull();
                    let no: i32 = 0;
                    wkfCEPosInVisLine(ctx, ln, col, &nn, &no);
                    if (wkfIsObj(nn)) {
                        out_node.* = nn;
                        out_off.* = no;
                        out_vis_line.* = li;
                        return true;
                    }
                }
            } else {
                JS_FreeValue(ctx, rect);
            }
        }
    }
    return wkfFindClickCaretPos(ctx, alloc, target, x, y, out_node, out_off);
}

fn wkfCEUpdateGoalCol(ctx: *JSContext, host: JSValue, col: i32, node: JSValue, off: i32) {
    unsafe {
        * = JS_SetPropertyStr(ctx, host, "_ceGoalCol", jsInt(col));
        * = JS_SetPropertyStr(ctx, host, "_ceLastNode", JS_DupValue(ctx, node));
        * = JS_SetPropertyStr(ctx, host, "_ceLastOff", jsInt(off));
    }
}

fn wkfHandleCEArrowKey(ctx: *JSContext, global: JSValue, doc: JSValue, target: JSValue, key_s: []const u8, is_shift: bool) {
    const is_left = wkfEql(key_s, "ArrowLeft");
    const is_right = wkfEql(key_s, "ArrowRight");
    const is_up = wkfEql(key_s, "ArrowUp");
    const is_down = wkfEql(key_s, "ArrowDown");
    const is_home = wkfEql(key_s, "Home");
    const is_end = wkfEql(key_s, "End");
    if (!is_left && !is_right && !is_up && !is_down && !is_home && !is_end) return;

    let host = wkfFindEditingHost(ctx, target);
    if (!wkfIsObj(host)) {
        JS_FreeValue(ctx, host);
        host = JS_DupValue(ctx, target);
    }
    defer JS_FreeValue(ctx, host);

    let sel = jsNull();
    let range = jsNull();
    wkfGetSelectionInHost(ctx, global, doc, host, &sel, &range);
    defer JS_FreeValue(ctx, sel);
    defer JS_FreeValue(ctx, range);
    if (!wkfIsObj(sel) || !wkfIsObj(range)) return;

    const cur_node = wkfGetStrProp(ctx, sel, "focusNode");
    defer JS_FreeValue(ctx, cur_node);
    if (!wkfIsObj(cur_node)) return;
    const cur_off = wkfGetPropI32(ctx, sel, "focusOffset", 0);

    const alloc = std.heap.page_allocator;
    let blocks = ManagedVec<JSValue>.init(alloc);
    defer {
        for (b of blocks.items) JS_FreeValue(ctx, b);
        blocks.deinit();
    }
    wkfCECollectLineBlocks(ctx, alloc, host, &blocks, 0);
    if (blocks.items.len == 0) {
        blocks.push(JS_DupValue(ctx, host)) catch {};
    }
    if (blocks.items.len == 0) return;

    let b_idx: usize = blocks.items.len;
    let bi: usize = 0;
    while (bi < blocks.items.len) : (bi += 1) {
        if (wkfCEContainsNode(ctx, blocks.items[bi], cur_node)) {
            b_idx = bi;
            break;
        }
    }
    if (b_idx >= blocks.items.len) return;

    if (is_home || is_end) {
        let nn = jsNull();
        let no: i32 = 0;
        if (is_home) {
            wkfCEGetFirstPosInBlock(ctx, alloc, blocks.items[b_idx], &nn, &no);
        } else {
            wkfCEGetLastPosInBlock(ctx, alloc, blocks.items[b_idx], &nn, &no);
        }
        defer JS_FreeValue(ctx, nn);
        if (wkfIsObj(nn)) {
            if (is_shift) wkfSelExtend(ctx, sel, nn, no) else wkfSelCollapse(ctx, sel, nn, no);
        }
        return;
    }

    if (is_up || is_down) {
        let vis_lines = ManagedVec<WkfCEVisLine>.init(alloc);
        defer wkfCEFreeVisLines(ctx, alloc, &vis_lines);
        let bki: usize = 0;
        while (bki < blocks.items.len) : (bki += 1) {
            wkfCECollectVisualLinesInBlock(ctx, global, alloc, blocks.items[bki], bki, &vis_lines);
        }
        if (vis_lines.items.len >= 2) {
            const last_node = wkfGetStrProp(ctx, host, "_ceLastNode");
            const last_off = wkfGetPropI32(ctx, host, "_ceLastOff", -1);
            const last_vl = wkfGetPropI32(ctx, host, "_ceVisLine", -1);
            const same_last = wkfIsObj(last_node) && wkfCEIsSameObj(last_node, cur_node) && last_off == cur_off;
            JS_FreeValue(ctx, last_node);

            let v_idx: usize = vis_lines.items.len;
            if (same_last && last_vl >= 0 && @as(usize, @intCast(last_vl)) < vis_lines.items.len) {
                const cand_ln = &vis_lines.items[@as(usize, @intCast(last_vl))];
                for (sg of cand_ln.segs.items) {
                    if (wkfCEIsSameObj(sg.node, cur_node) && cur_off >= sg.start_off && cur_off <= sg.end_off) {
                        v_idx = @as(usize, @intCast(last_vl));
                        break;
                    }
                }
            }
            if (v_idx >= vis_lines.items.len) {
                let vi: usize = 0;
                while (vi < vis_lines.items.len) : (vi += 1) {
                    const ln = &vis_lines.items[vi];
                    for (sg of ln.segs.items) {
                        if (wkfCEIsSameObj(sg.node, cur_node) && cur_off >= sg.start_off && cur_off <= sg.end_off) {
                            if (v_idx >= vis_lines.items.len || is_up) {
                                v_idx = vi;
                            }
                            if (is_down) break;
                        }
                    }
                    if (is_down && v_idx < vis_lines.items.len) break;
                }
            }
            if (v_idx >= vis_lines.items.len) {
                let vi2: usize = 0;
                while (vi2 < vis_lines.items.len) : (vi2 += 1) {
                    if (vis_lines.items[vi2].blk_idx == b_idx) {
                        v_idx = vi2;
                        if (is_down) break;
                    }
                }
            }
            if (v_idx < vis_lines.items.len) {
                if (is_down && v_idx + 1 >= vis_lines.items.len) return;
                if (is_up && v_idx == 0) return;
                const tgt_v_idx = if (is_down) v_idx + 1 else v_idx - 1;
                const cur_ln = &vis_lines.items[v_idx];
                const tgt_ln = &vis_lines.items[tgt_v_idx];
                let cur_local_col: i32 = 0;
                let found_col = false;
                for (sg of cur_ln.segs.items) {
                    if (wkfCEIsSameObj(sg.node, cur_node) && cur_off >= sg.start_off && cur_off <= sg.end_off) {
                        cur_local_col += cur_off - sg.start_off;
                        found_col = true;
                        break;
                    }
                    cur_local_col += sg.end_off - sg.start_off;
                }
                if (!found_col) cur_local_col = if (wkfGetNodeType(ctx, cur_node) == 3) cur_off else 0;
                const cur_margin = wkfCEGetBlockMarginCh(ctx, global, alloc, blocks.items[cur_ln.blk_idx]);
                let goal_col = cur_margin + cur_local_col;
                if (same_last) {
                    goal_col = wkfGetPropI32(ctx, host, "_ceGoalCol", goal_col);
                }
                const tgt_margin = wkfCEGetBlockMarginCh(ctx, global, alloc, blocks.items[tgt_ln.blk_idx]);
                const tgt_local = if (goal_col > tgt_margin) (goal_col - tgt_margin) else 0;
                let nn = jsNull();
                let no: i32 = 0;
                wkfCEPosInVisLine(ctx, tgt_ln, tgt_local, &nn, &no);
                defer JS_FreeValue(ctx, nn);
                if (wkfIsObj(nn)) {
                    if (is_shift) wkfSelExtend(ctx, sel, nn, no) else wkfSelCollapse(ctx, sel, nn, no);
                    wkfCEUpdateGoalCol(ctx, host, goal_col, nn, no);
                    unsafe { * = JS_SetPropertyStr(ctx, host, "_ceVisLine", jsInt(@as(i32, @intCast(tgt_v_idx)))); }
                }
                return;
            }
        }

        let tgt_idx: usize = 0;
        if (is_down) {
            if (b_idx + 1 >= blocks.items.len) return;
            tgt_idx = b_idx + 1;
        } else {
            if (b_idx == 0) return;
            tgt_idx = b_idx - 1;
        }
        const cur_blk = blocks.items[b_idx];
        const tgt_blk = blocks.items[tgt_idx];
        const cur_margin = wkfCEGetBlockMarginCh(ctx, global, alloc, cur_blk);
        const cur_local_col = if (wkfGetNodeType(ctx, cur_node) == 3) cur_off else 0;
        let goal_col = cur_margin + cur_local_col;
        const last_node = wkfGetStrProp(ctx, host, "_ceLastNode");
        const last_off = wkfGetPropI32(ctx, host, "_ceLastOff", -1);
        const same_last = wkfIsObj(last_node) && wkfCEIsSameObj(last_node, cur_node) && last_off == cur_off;
        JS_FreeValue(ctx, last_node);
        if (same_last) {
            goal_col = wkfGetPropI32(ctx, host, "_ceGoalCol", goal_col);
        }
        const tgt_margin = wkfCEGetBlockMarginCh(ctx, global, alloc, tgt_blk);
        const tgt_local = if (goal_col > tgt_margin) (goal_col - tgt_margin) else 0;
        let nn = jsNull();
        let no: i32 = 0;
        wkfCEGetPosForCol(ctx, alloc, tgt_blk, tgt_local, &nn, &no);
        defer JS_FreeValue(ctx, nn);
        if (wkfIsObj(nn)) {
            if (is_shift) wkfSelExtend(ctx, sel, nn, no) else wkfSelCollapse(ctx, sel, nn, no);
            wkfCEUpdateGoalCol(ctx, host, goal_col, nn, no);
        }
        return;
    }

    // Horizontal: ArrowRight / ArrowLeft
    let new_node = jsNull();
    let new_off: i32 = 0;
    let moved = false;
    const nt = wkfGetNodeType(ctx, cur_node);

    if (is_right) {
        if (nt == 3) {
            const td = wkfGetTextData(ctx, alloc, cur_node);
            const tlen = @as(i32, @intCast(wkfUtf8U16Len(td)));
            wkfFreeSlice(alloc, td);
            if (cur_off < tlen) {
                new_node = JS_DupValue(ctx, cur_node);
                new_off = cur_off + 1;
                moved = true;
            } else {
                const parent = wkfGetStrProp(ctx, cur_node, "parentNode");
                if (wkfIsObj(parent)) {
                    const idx = wkfCEFindChildIndex(ctx, parent, cur_node);
                    const clist = wkfGetStrProp(ctx, parent, "childNodes");
                    if (idx >= 0 && wkfIsObj(clist)) {
                        const clen = wkfGetPropI32(ctx, clist, "length", 0);
                        if (idx + 1 < clen) {
                            const sib = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(idx + 1)));
                            if (wkfCEIsNonEditableEl(ctx, sib)) {
                                new_node = JS_DupValue(ctx, parent);
                                new_off = idx + 1;
                                moved = true;
                            } else if (wkfGetNodeType(ctx, sib) == 3) {
                                new_node = JS_DupValue(ctx, sib);
                                new_off = 0;
                                moved = true;
                            }
                            JS_FreeValue(ctx, sib);
                        }
                    }
                    JS_FreeValue(ctx, clist);
                }
                JS_FreeValue(ctx, parent);
                if (!moved) {
                    let tnodes = ManagedVec<JSValue>.init(alloc);
                    defer {
                        for (tn of tnodes.items) JS_FreeValue(ctx, tn);
                        tnodes.deinit();
                    }
                    const pws = wkfCEPreserveWs(ctx, global, alloc, blocks.items[b_idx]);
                    wkfCollectTextNodesIn(ctx, alloc, blocks.items[b_idx], &tnodes, 0);
                    let ti: usize = 0;
                    while (ti < tnodes.items.len) : (ti += 1) {
                        if (wkfCEIsSameObj(tnodes.items[ti], cur_node)) {
                            let nj = ti + 1;
                            while (nj < tnodes.items.len) : (nj += 1) {
                                const ntd = wkfGetTextData(ctx, alloc, tnodes.items[nj]);
                                const nl = @as(i32, @intCast(wkfUtf8U16Len(ntd)));
                                const ws_only = wkfCEIsWsOnly(ntd);
                                wkfFreeSlice(alloc, ntd);
                                if (nl > 0 && (pws || !ws_only)) {
                                    new_node = JS_DupValue(ctx, tnodes.items[nj]);
                                    new_off = 1;
                                    moved = true;
                                    break;
                                }
                            }
                            break;
                        }
                    }
                }
                if (!moved && b_idx + 1 < blocks.items.len) {
                    wkfCEGetFirstPosInBlock(ctx, alloc, blocks.items[b_idx + 1], &new_node, &new_off);
                    moved = wkfIsObj(new_node);
                }
            }
        } else if (nt == 1) {
            const ctag = wkfGetTagLower(ctx, alloc, cur_node);
            const is_br = wkfEql(ctag, "br");
            wkfFreeSlice(alloc, ctag);
            if (is_br) {
                if (b_idx + 1 < blocks.items.len) {
                    wkfCEGetFirstPosInBlock(ctx, alloc, blocks.items[b_idx + 1], &new_node, &new_off);
                    moved = wkfIsObj(new_node);
                }
            } else {
                const clist = wkfGetStrProp(ctx, cur_node, "childNodes");
                if (wkfIsObj(clist)) {
                    const clen = wkfGetPropI32(ctx, clist, "length", 0);
                    if (cur_off >= 0 && cur_off < clen) {
                        const ch = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(cur_off)));
                        if (wkfCEIsNonEditableEl(ctx, ch)) {
                            if (cur_off + 1 < clen) {
                                const nxt = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(cur_off + 1)));
                                if (wkfGetNodeType(ctx, nxt) == 3) {
                                    new_node = JS_DupValue(ctx, nxt);
                                    new_off = 0;
                                    moved = true;
                                } else {
                                    new_node = JS_DupValue(ctx, cur_node);
                                    new_off = cur_off + 1;
                                    moved = true;
                                }
                                JS_FreeValue(ctx, nxt);
                            } else {
                                new_node = JS_DupValue(ctx, cur_node);
                                new_off = cur_off + 1;
                                moved = true;
                            }
                        } else if (wkfGetNodeType(ctx, ch) == 3) {
                            new_node = JS_DupValue(ctx, ch);
                            new_off = 1;
                            moved = true;
                        } else {
                            const ch_tag = wkfGetTagLower(ctx, alloc, ch);
                            const ch_br = wkfEql(ch_tag, "br");
                            wkfFreeSlice(alloc, ch_tag);
                            if (ch_br && b_idx + 1 < blocks.items.len) {
                                wkfCEGetFirstPosInBlock(ctx, alloc, blocks.items[b_idx + 1], &new_node, &new_off);
                                moved = wkfIsObj(new_node);
                            }
                        }
                        JS_FreeValue(ctx, ch);
                    } else if (b_idx + 1 < blocks.items.len) {
                        wkfCEGetFirstPosInBlock(ctx, alloc, blocks.items[b_idx + 1], &new_node, &new_off);
                        moved = wkfIsObj(new_node);
                    }
                }
                JS_FreeValue(ctx, clist);
            }
        }
    } else {
        // ArrowLeft
        if (nt == 3) {
            if (cur_off > 0) {
                new_node = JS_DupValue(ctx, cur_node);
                new_off = cur_off - 1;
                moved = true;
            } else {
                const parent = wkfGetStrProp(ctx, cur_node, "parentNode");
                if (wkfIsObj(parent)) {
                    const idx = wkfCEFindChildIndex(ctx, parent, cur_node);
                    const clist = wkfGetStrProp(ctx, parent, "childNodes");
                    if (idx > 0 && wkfIsObj(clist)) {
                        const sib = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(idx - 1)));
                        if (wkfCEIsNonEditableEl(ctx, sib)) {
                            new_node = JS_DupValue(ctx, parent);
                            new_off = idx - 1;
                            moved = true;
                        } else if (wkfGetNodeType(ctx, sib) == 3) {
                            const td = wkfGetTextData(ctx, alloc, sib);
                            new_off = @as(i32, @intCast(wkfUtf8U16Len(td)));
                            wkfFreeSlice(alloc, td);
                            new_node = JS_DupValue(ctx, sib);
                            moved = true;
                        }
                        JS_FreeValue(ctx, sib);
                    }
                    JS_FreeValue(ctx, clist);
                }
                JS_FreeValue(ctx, parent);
                if (!moved) {
                    let tnodes = ManagedVec<JSValue>.init(alloc);
                    defer {
                        for (tn of tnodes.items) JS_FreeValue(ctx, tn);
                        tnodes.deinit();
                    }
                    const pws = wkfCEPreserveWs(ctx, global, alloc, blocks.items[b_idx]);
                    wkfCollectTextNodesIn(ctx, alloc, blocks.items[b_idx], &tnodes, 0);
                    let ti: usize = 0;
                    while (ti < tnodes.items.len) : (ti += 1) {
                        if (wkfCEIsSameObj(tnodes.items[ti], cur_node)) {
                            let pj = ti;
                            while (pj > 0) {
                                pj -= 1;
                                const ptd = wkfGetTextData(ctx, alloc, tnodes.items[pj]);
                                const pl = @as(i32, @intCast(wkfUtf8U16Len(ptd)));
                                const ws_only = wkfCEIsWsOnly(ptd);
                                wkfFreeSlice(alloc, ptd);
                                if (pl > 0 && (pws || !ws_only)) {
                                    new_node = JS_DupValue(ctx, tnodes.items[pj]);
                                    new_off = pl - 1;
                                    moved = true;
                                    break;
                                }
                            }
                            break;
                        }
                    }
                }
                if (!moved && b_idx > 0) {
                    wkfCEGetLastPosInBlock(ctx, alloc, blocks.items[b_idx - 1], &new_node, &new_off);
                    moved = wkfIsObj(new_node);
                }
            }
        } else if (nt == 1) {
            const ctag = wkfGetTagLower(ctx, alloc, cur_node);
            const is_br = wkfEql(ctag, "br");
            wkfFreeSlice(alloc, ctag);
            if (is_br) {
                if (b_idx > 0) {
                    wkfCEGetLastPosInBlock(ctx, alloc, blocks.items[b_idx - 1], &new_node, &new_off);
                    moved = wkfIsObj(new_node);
                }
            } else {
                const clist = wkfGetStrProp(ctx, cur_node, "childNodes");
                if (wkfIsObj(clist)) {
                    if (cur_off > 0) {
                        const prev = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(cur_off - 1)));
                        if (wkfCEIsNonEditableEl(ctx, prev)) {
                            new_node = JS_DupValue(ctx, cur_node);
                            new_off = cur_off - 1;
                            moved = true;
                        } else if (wkfGetNodeType(ctx, prev) == 3) {
                            const td = wkfGetTextData(ctx, alloc, prev);
                            const plen = @as(i32, @intCast(wkfUtf8U16Len(td)));
                            wkfFreeSlice(alloc, td);
                            new_node = JS_DupValue(ctx, prev);
                            new_off = if (plen > 0) (plen - 1) else 0;
                            moved = true;
                        } else {
                            const p_tag = wkfGetTagLower(ctx, alloc, prev);
                            const p_br = wkfEql(p_tag, "br");
                            wkfFreeSlice(alloc, p_tag);
                            if (p_br && b_idx > 0) {
                                wkfCEGetLastPosInBlock(ctx, alloc, blocks.items[b_idx - 1], &new_node, &new_off);
                                moved = wkfIsObj(new_node);
                            }
                        }
                        JS_FreeValue(ctx, prev);
                    } else {
                        const blk_p = wkfGetStrProp(ctx, blocks.items[b_idx], "parentNode");
                        if (wkfIsObj(blk_p)) {
                            const b_ci = wkfCEFindChildIndex(ctx, blk_p, blocks.items[b_idx]);
                            const b_clist = wkfGetStrProp(ctx, blk_p, "childNodes");
                            if (b_ci > 0 && wkfIsObj(b_clist)) {
                                let k = b_ci;
                                while (k > 0) {
                                    k -= 1;
                                    const psib = JS_GetPropertyUint32(ctx, b_clist, @as(u32, @intCast(k)));
                                    const pnt = wkfGetNodeType(ctx, psib);
                                    if (pnt == 3) {
                                        const ptd = wkfGetTextData(ctx, alloc, psib);
                                        const ws_only = wkfCEIsWsOnly(ptd);
                                        wkfFreeSlice(alloc, ptd);
                                        JS_FreeValue(ctx, psib);
                                        if (ws_only) continue;
                                        break;
                                    } else if (pnt == 1) {
                                        const ptag = wkfGetTagLower(ctx, alloc, psib);
                                        const p_is_br = wkfEql(ptag, "br");
                                        wkfFreeSlice(alloc, ptag);
                                        JS_FreeValue(ctx, psib);
                                        if (p_is_br) {
                                            new_node = JS_DupValue(ctx, blk_p);
                                            new_off = k;
                                            moved = true;
                                        }
                                        break;
                                    } else {
                                        JS_FreeValue(ctx, psib);
                                        break;
                                    }
                                }
                            }
                            JS_FreeValue(ctx, b_clist);
                        }
                        JS_FreeValue(ctx, blk_p);
                        if (!moved && b_idx > 0) {
                            wkfCEGetLastPosInBlock(ctx, alloc, blocks.items[b_idx - 1], &new_node, &new_off);
                            moved = wkfIsObj(new_node);
                        }
                    }
                }
                JS_FreeValue(ctx, clist);
            }
        }
    }

    defer JS_FreeValue(ctx, new_node);
    if (moved && wkfIsObj(new_node)) {
        if (is_shift) wkfSelExtend(ctx, sel, new_node, new_off) else wkfSelCollapse(ctx, sel, new_node, new_off);
        let new_b_idx = b_idx;
        let nbi: usize = 0;
        while (nbi < blocks.items.len) : (nbi += 1) {
            if (wkfCEContainsNode(ctx, blocks.items[nbi], new_node)) {
                new_b_idx = nbi;
                break;
            }
        }
        const m_ch = wkfCEGetBlockMarginCh(ctx, global, alloc, blocks.items[new_b_idx]);
        const local_col = if (wkfGetNodeType(ctx, new_node) == 3) new_off else 0;
        wkfCEUpdateGoalCol(ctx, host, m_ch + local_col, new_node, new_off);
    }
}

fn wkfCEHasVisibleContent(ctx: *JSContext, alloc: std.mem.Allocator, node: JSValue, depth: u32): bool {
    if (depth > 32 || !wkfIsObj(node)) return false;
    const clist = wkfGetStrProp(ctx, node, "childNodes");
    if (!wkfIsObj(clist)) {
        JS_FreeValue(ctx, clist);
        return false;
    }
    defer JS_FreeValue(ctx, clist);
    const clen = wkfGetPropI32(ctx, clist, "length", 0);
    let i: i32 = 0;
    while (i < clen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, clist, @as(u32, @intCast(i)));
        const nt = wkfGetNodeType(ctx, ch);
        if (nt == 3) {
            const td = wkfGetTextData(ctx, alloc, ch);
            const non_empty = td.len > 0;
            wkfFreeSlice(alloc, td);
            if (non_empty) {
                JS_FreeValue(ctx, ch);
                return true;
            }
        } else if (nt == 1) {
            const ctag = wkfGetTagLower(ctx, alloc, ch);
            const is_void_vis = wkfEql(ctag, "br") || wkfEql(ctag, "img") || wkfEql(ctag, "hr") ||
                wkfEql(ctag, "input") || wkfEql(ctag, "textarea") || wkfEql(ctag, "select") ||
                wkfEql(ctag, "video") || wkfEql(ctag, "audio") || wkfEql(ctag, "canvas") ||
                wkfEql(ctag, "svg") || wkfEql(ctag, "iframe");
            wkfFreeSlice(alloc, ctag);
            if (is_void_vis || wkfCEHasVisibleContent(ctx, alloc, ch, depth + 1)) {
                JS_FreeValue(ctx, ch);
                return true;
            }
        }
        JS_FreeValue(ctx, ch);
    }
    return false;
}

fn wkfCENormalizeEmptyHost(ctx: *JSContext, doc: JSValue, alloc: std.mem.Allocator, host: JSValue, sel: JSValue) {
    if (!wkfIsObj(host) || !wkfIsObj(doc)) return;
    if (wkfCEHasVisibleContent(ctx, alloc, host, 0)) return;
    const empty_js = jsNewString(ctx, "");
    unsafe { * = JS_SetPropertyStr(ctx, host, "textContent", empty_js); }
    const br_tag = jsNewString(ctx, "br");
    const br_el = wkfCallMethod1(ctx, doc, "createElement", br_tag);
    JS_FreeValue(ctx, br_tag);
    if (wkfIsObj(br_el)) {
        const ar = wkfCallMethod1(ctx, host, "appendChild", br_el);
        JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, br_el);
    }
    wkfSelCollapse(ctx, sel, host, 0);
}

fn wkfApplyCEBackspace(ctx: *JSContext, doc: JSValue, host: JSValue, sel: JSValue, range: JSValue) {
    if (!wkfIsObj(range)) return;
    const alloc = std.heap.page_allocator;
    if (!wkfGetPropBool(ctx, range, "collapsed")) {
        const dr = wkfCallMethod0(ctx, range, "deleteContents");
        JS_FreeValue(ctx, dr);
        const sc = wkfGetStrProp(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, sc);
        const so = wkfGetPropI32(ctx, range, "startOffset", 0);
        wkfSelCollapse(ctx, sel, sc, so);
        wkfCENormalizeEmptyHost(ctx, doc, alloc, host, sel);
        return;
    }
    const sc = wkfGetStrProp(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, sc);
    const so = wkfGetPropI32(ctx, range, "startOffset", 0);
    if (wkfGetNodeType(ctx, sc) == 3 && so > 0) {
        const cur = wkfGetTextData(ctx, alloc, sc);
        defer wkfFreeSlice(alloc, cur);
        const u16_len = wkfUtf8U16Len(cur);
        const so_u = @min(@as(u32, @intCast(so)), u16_len);
        if (so_u > 0) {
            const b_prev = wkfU16OffsetToByteIdx(cur, so_u - 1);
            const b_cur = wkfU16OffsetToByteIdx(cur, so_u);
            const parts: [2][]const u8 = [cur[0..b_prev], cur[b_cur..]];
            const next = std.mem.concat(alloc, u8, &parts) catch return;
            defer wkfFreeSlice(alloc, next);
            wkfSetTextData(ctx, sc, next);
            wkfSelCollapse(ctx, sel, sc, @as(i32, @intCast(so_u - 1)));
            wkfCENormalizeEmptyHost(ctx, doc, alloc, host, sel);
        }
        return;
    }
    if (wkfGetNodeType(ctx, sc) == 3 && so == 0 && wkfIsObj(host)) {
        let tnodes = ManagedVec<JSValue>.init(alloc);
        defer {
            for (tn of tnodes.items) JS_FreeValue(ctx, tn);
            tnodes.deinit();
        }
        wkfCollectTextNodesIn(ctx, alloc, host, &tnodes, 0);
        let ti: usize = 0;
        while (ti < tnodes.items.len) : (ti += 1) {
            if (wkfCEIsSameObj(tnodes.items[ti], sc)) {
                let pj = ti;
                while (pj > 0) {
                    pj -= 1;
                    const ptn = tnodes.items[pj];
                    const cur = wkfGetTextData(ctx, alloc, ptn);
                    const u16_len = wkfUtf8U16Len(cur);
                    if (u16_len > 0) {
                        const b_prev = wkfU16OffsetToByteIdx(cur, u16_len - 1);
                        wkfSetTextData(ctx, ptn, cur[0..b_prev]);
                        wkfFreeSlice(alloc, cur);
                        wkfSelCollapse(ctx, sel, ptn, @as(i32, @intCast(u16_len - 1)));
                        wkfCENormalizeEmptyHost(ctx, doc, alloc, host, sel);
                        return;
                    }
                    wkfFreeSlice(alloc, cur);
                }
                break;
            }
        }
    }
}

fn wkfApplyCEDelete(ctx: *JSContext, doc: JSValue, host: JSValue, sel: JSValue, range: JSValue) {
    if (!wkfIsObj(range)) return;
    const alloc = std.heap.page_allocator;
    if (!wkfGetPropBool(ctx, range, "collapsed")) {
        const dr = wkfCallMethod0(ctx, range, "deleteContents");
        JS_FreeValue(ctx, dr);
        const sc = wkfGetStrProp(ctx, range, "startContainer");
        defer JS_FreeValue(ctx, sc);
        const so = wkfGetPropI32(ctx, range, "startOffset", 0);
        wkfSelCollapse(ctx, sel, sc, so);
        wkfCENormalizeEmptyHost(ctx, doc, alloc, host, sel);
        return;
    }
    const sc = wkfGetStrProp(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, sc);
    const so = wkfGetPropI32(ctx, range, "startOffset", 0);
    if (wkfGetNodeType(ctx, sc) == 3 && so >= 0) {
        const cur = wkfGetTextData(ctx, alloc, sc);
        defer wkfFreeSlice(alloc, cur);
        const u16_len = wkfUtf8U16Len(cur);
        const so_u = @as(u32, @intCast(so));
        if (so_u < u16_len) {
            const b_cur = wkfU16OffsetToByteIdx(cur, so_u);
            const b_nxt = wkfU16OffsetToByteIdx(cur, so_u + 1);
            const parts: [2][]const u8 = [cur[0..b_cur], cur[b_nxt..]];
            const next = std.mem.concat(alloc, u8, &parts) catch return;
            defer wkfFreeSlice(alloc, next);
            wkfSetTextData(ctx, sc, next);
            wkfSelCollapse(ctx, sel, sc, so);
            wkfCENormalizeEmptyHost(ctx, doc, alloc, host, sel);
            return;
        }
    }
    if (wkfGetNodeType(ctx, sc) == 3 && wkfIsObj(host)) {
        let tnodes = ManagedVec<JSValue>.init(alloc);
        defer {
            for (tn of tnodes.items) JS_FreeValue(ctx, tn);
            tnodes.deinit();
        }
        wkfCollectTextNodesIn(ctx, alloc, host, &tnodes, 0);
        let ti: usize = 0;
        while (ti < tnodes.items.len) : (ti += 1) {
            if (wkfCEIsSameObj(tnodes.items[ti], sc)) {
                let nj = ti + 1;
                while (nj < tnodes.items.len) : (nj += 1) {
                    const ntn = tnodes.items[nj];
                    const cur = wkfGetTextData(ctx, alloc, ntn);
                    const u16_len = wkfUtf8U16Len(cur);
                    if (u16_len > 0) {
                        const b_nxt = wkfU16OffsetToByteIdx(cur, 1);
                        wkfSetTextData(ctx, ntn, cur[b_nxt..]);
                        wkfFreeSlice(alloc, cur);
                        wkfSelCollapse(ctx, sel, ntn, 0);
                        wkfCENormalizeEmptyHost(ctx, doc, alloc, host, sel);
                        return;
                    }
                    wkfFreeSlice(alloc, cur);
                }
                break;
            }
        }
    }
}

fn wkfApplyCEInsertParagraph(ctx: *JSContext, doc: JSValue, host: JSValue, sel: JSValue, range: JSValue) {
    if (!wkfIsObj(range)) return;
    if (!wkfGetPropBool(ctx, range, "collapsed")) {
        const dr = wkfCallMethod0(ctx, range, "deleteContents");
        JS_FreeValue(ctx, dr);
    }
    const sc = wkfGetStrProp(ctx, range, "startContainer");
    defer JS_FreeValue(ctx, sc);
    const so = wkfGetPropI32(ctx, range, "startOffset", 0);
    const alloc = std.heap.page_allocator;

    let block = if (wkfGetNodeType(ctx, sc) == 1) JS_DupValue(ctx, sc) else wkfGetStrProp(ctx, sc, "parentNode");
    while (wkfIsObj(block) && !wkfSameObj(block, host)) {
        const bp = wkfGetStrProp(ctx, block, "parentNode");
        const is_direct = wkfSameObj(bp, host);
        if (is_direct) {
            JS_FreeValue(ctx, bp);
            break;
        }
        JS_FreeValue(ctx, block);
        block = bp;
    }
    defer JS_FreeValue(ctx, block);

    const bp2 = wkfGetStrProp(ctx, block, "parentNode");
    const block_in_host = wkfIsObj(block) && !wkfSameObj(block, host) && wkfSameObj(bp2, host);
    JS_FreeValue(ctx, bp2);

    if (block_in_host && wkfGetNodeType(ctx, sc) == 3) {
        const cur = wkfGetTextData(ctx, alloc, sc);
        defer wkfFreeSlice(alloc, cur);
        const split_u = if (so < 0) @as(usize, 0) else @min(@as(usize, @intCast(so)), cur.len);
        const before_txt = cur[0..split_u];
        const after_txt = cur[split_u..];
        wkfSetTextData(ctx, sc, before_txt);

        const btag = wkfGetTagLower(ctx, alloc, block);
        defer wkfFreeSlice(alloc, btag);
        const tag_js = jsNewString(ctx, if (btag.len > 0) btag else "p");
        defer JS_FreeValue(ctx, tag_js);
        const new_block = wkfCallMethod1(ctx, doc, "createElement", tag_js);
        defer JS_FreeValue(ctx, new_block);

        const bnext = wkfGetStrProp(ctx, block, "nextSibling");
        defer JS_FreeValue(ctx, bnext);
        const ir = wkfCallMethod2(ctx, host, "insertBefore", new_block, bnext);
        JS_FreeValue(ctx, ir);

        if (after_txt.len > 0) {
            unsafe { * = JS_SetPropertyStr(ctx, new_block, "textContent", jsNewString(ctx, after_txt)); }
        }

        let sib = wkfGetStrProp(ctx, sc, "nextSibling");
        while (wkfIsObj(sib)) {
            const ns = wkfGetStrProp(ctx, sib, "nextSibling");
            const ar = wkfCallMethod1(ctx, new_block, "appendChild", sib);
            JS_FreeValue(ctx, ar);
            JS_FreeValue(ctx, sib);
            sib = ns;
        }
        JS_FreeValue(ctx, sib);

        let caret_tgt = wkfGetStrProp(ctx, new_block, "firstChild");
        if (!wkfIsObj(caret_tgt)) {
            JS_FreeValue(ctx, caret_tgt);
            caret_tgt = JS_DupValue(ctx, new_block);
        }
        defer JS_FreeValue(ctx, caret_tgt);
        wkfSelCollapse(ctx, sel, caret_tgt, 0);
    } else if (wkfGetNodeType(ctx, sc) == 3) {
        const cur = wkfGetTextData(ctx, alloc, sc);
        defer wkfFreeSlice(alloc, cur);
        const split_u = if (so < 0) @as(usize, 0) else @min(@as(usize, @intCast(so)), cur.len);
        const parts: [3][]const u8 = [cur[0..split_u], "\n", cur[split_u..]];
        const next = std.mem.concat(alloc, u8, &parts) catch return;
        defer wkfFreeSlice(alloc, next);
        wkfSetTextData(ctx, sc, next);
        wkfSelCollapse(ctx, sel, sc, so + 1);
    }
}

fn wkfSelectOptEnabled(ctx: *JSContext, alloc: std.mem.Allocator, options: JSValue, idx: u32): bool {
    const opt = JS_GetPropertyUint32(ctx, options, idx);
    defer JS_FreeValue(ctx, opt);
    if (!wkfIsObj(opt)) return false;
    if (wkfGetPropBool(ctx, opt, "disabled") || wkfHasAttribute(ctx, opt, "disabled")) return false;
    const parent = wkfGetStrProp(ctx, opt, "parentElement");
    defer JS_FreeValue(ctx, parent);
    if (wkfIsObj(parent)) {
        const ptag = wkfGetTagLower(ctx, alloc, parent);
        const is_og = wkfEql(ptag, "optgroup");
        wkfFreeSlice(alloc, ptag);
        if (is_og && (wkfGetPropBool(ctx, parent, "disabled") || wkfHasAttribute(ctx, parent, "disabled"))) {
            return false;
        }
    }
    return true;
}

fn wkfHandleSelectKeyDown(ctx: *JSContext, global: JSValue, select_el: JSValue, key_str: []const u8) {
    if (!wkfIsObj(select_el) || wkfGetPropBool(ctx, select_el, "disabled") || wkfHasAttribute(ctx, select_el, "disabled")) return;
    const options = wkfGetStrProp(ctx, select_el, "options");
    defer JS_FreeValue(ctx, options);
    if (!wkfIsObj(options)) return;
    const length = wkfGetArrayLen(ctx, options);
    if (length == 0) return;

    const alloc = std.heap.page_allocator;
    const current = wkfGetPropI32(ctx, select_el, "selectedIndex", -1);
    let next_index: i32 = -1;

    if (wkfEql(key_str, "ArrowDown") || wkfEql(key_str, "ArrowRight")) {
        let i: i32 = current + 1;
        if (i < 0) i = 0;
        while (i < @as(i32, @intCast(length))) : (i += 1) {
            if (wkfSelectOptEnabled(ctx, alloc, options, @as(u32, @intCast(i)))) {
                next_index = i;
                break;
            }
        }
    } else if (wkfEql(key_str, "ArrowUp") || wkfEql(key_str, "ArrowLeft")) {
        let i: i32 = current - 1;
        while (i >= 0) : (i -= 1) {
            if (wkfSelectOptEnabled(ctx, alloc, options, @as(u32, @intCast(i)))) {
                next_index = i;
                break;
            }
        }
    } else if (wkfEql(key_str, "Home")) {
        let i: u32 = 0;
        while (i < length) : (i += 1) {
            if (wkfSelectOptEnabled(ctx, alloc, options, i)) {
                next_index = @as(i32, @intCast(i));
                break;
            }
        }
    } else if (wkfEql(key_str, "End")) {
        let i: i32 = @as(i32, @intCast(length)) - 1;
        while (i >= 0) : (i -= 1) {
            if (wkfSelectOptEnabled(ctx, alloc, options, @as(u32, @intCast(i)))) {
                next_index = i;
                break;
            }
        }
    } else if (key_str.len == 1) {
        const code = key_str[0];
        if (code > 0x20 && code != 0x7f) {
            const needle = wkfToLower(alloc, key_str);
            defer wkfFreeSlice(alloc, needle);
            const base: i32 = if (current >= 0) current else -1;
            let offset: i32 = 1;
            while (offset <= @as(i32, @intCast(length))) : (offset += 1) {
                const idx = @as(u32, @intCast(@mod(base + offset, @as(i32, @intCast(length)))));
                if (!wkfSelectOptEnabled(ctx, alloc, options, idx)) continue;
                const opt = JS_GetPropertyUint32(ctx, options, idx);
                const tc = wkfGetPropSlice(ctx, alloc, opt, "textContent");
                JS_FreeValue(ctx, opt);
                const low = wkfToLower(alloc, wkfTrimAscii(tc));
                wkfFreeSlice(alloc, tc);
                const matched = wkfStartsWith(low, needle);
                wkfFreeSlice(alloc, low);
                if (matched) {
                    next_index = @as(i32, @intCast(idx));
                    break;
                }
            }
        }
    }

    if (next_index == -1 || next_index == current) return;
    unsafe { * = JS_SetPropertyStr(ctx, select_el, "selectedIndex", jsInt(next_index)); }

    const ev_ctor = wkfGetEventCtor(ctx, global, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    if (JS_IsFunction(ctx, ev_ctor)) {
        const o1 = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, o1, "bubbles", jsBool(true));
            * = JS_SetPropertyStr(ctx, o1, "cancelable", jsBool(false));
            * = JS_SetPropertyStr(ctx, o1, "composed", jsBool(true));
        }
        const ev1 = wkfNewEvent2(ctx, ev_ctor, "input", o1);
        JS_FreeValue(ctx, o1);
        * = wkfDispatchTrusted(ctx, global, select_el, ev1);
        JS_FreeValue(ctx, ev1);

        const o2 = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, o2, "bubbles", jsBool(true));
            * = JS_SetPropertyStr(ctx, o2, "cancelable", jsBool(false));
        }
        const ev2 = wkfNewEvent2(ctx, ev_ctor, "change", o2);
        JS_FreeValue(ctx, o2);
        * = wkfDispatchTrusted(ctx, global, select_el, ev2);
        JS_FreeValue(ctx, ev2);
    }
}

fn wkfGetActiveNid(ctx: *JSContext, doc: JSValue): i32 {
    if (!wkfIsObj(doc)) return 0;
    const active = wkfGetStrProp(ctx, doc, "activeElement");
    defer JS_FreeValue(ctx, active);
    return wkfGetPropI32(ctx, active, "_nid", 0);
}

fn wkfGetValueRaw(ctx: *JSContext, global: JSValue, alloc: std.mem.Allocator, target: JSValue): []u8 {
    const gvr = wkfGetStrProp(ctx, global, "getValueRaw");
    if (JS_IsFunction(ctx, gvr)) {
        let args: [1]JSValue = [target];
        const res = unsafe { JS_Call(ctx, gvr, global, 1, &args) };
        JS_FreeValue(ctx, gvr);
        if (!jsIsException(res)) {
            defer JS_FreeValue(ctx, res);
            return wkfToSlice(ctx, alloc, res);
        }
        wkfClearExc(ctx);
    } else {
        JS_FreeValue(ctx, gvr);
    }
    const uv = wkfGetStrProp(ctx, target, "_value");
    if (!jsIsUndefined(uv)) {
        defer JS_FreeValue(ctx, uv);
        return wkfToSlice(ctx, alloc, uv);
    }
    JS_FreeValue(ctx, uv);
    return wkfGetPropSlice(ctx, alloc, target, "value");
}

fn wkfSetValueRaw(ctx: *JSContext, global: JSValue, target: JSValue, val: []const u8) {
    const svr = wkfGetStrProp(ctx, global, "setValueRaw");
    const vjs = jsNewString(ctx, val);
    if (JS_IsFunction(ctx, svr)) {
        let args: [2]JSValue = [target, vjs];
        const res = unsafe { JS_Call(ctx, svr, global, 2, &args) };
        JS_FreeValue(ctx, svr);
        JS_FreeValue(ctx, vjs);
        if (jsIsException(res)) wkfClearExc(ctx);
        else JS_FreeValue(ctx, res);
        return;
    }
    JS_FreeValue(ctx, svr);
    unsafe { * = JS_SetPropertyStr(ctx, target, "_value", vjs); }
}

fn wkfFindAssociatedForm(ctx: *JSContext, global: JSValue, el: JSValue): JSValue {
    const faf = wkfGetStrProp(ctx, global, "findAssociatedForm");
    if (JS_IsFunction(ctx, faf)) {
        let args: [1]JSValue = [el];
        const res = unsafe { JS_Call(ctx, faf, global, 1, &args) };
        JS_FreeValue(ctx, faf);
        if (!jsIsException(res)) return res;
        wkfClearExc(ctx);
    } else {
        JS_FreeValue(ctx, faf);
    }
    return wkfGetStrProp(ctx, el, "form");
}

fn wkfSubmitForm(ctx: *JSContext, global: JSValue, form: JSValue, submitter: JSValue) {
    let sf = wkfGetStrProp(ctx, global, "__capsurf_submitForm");
    if (!JS_IsFunction(ctx, sf)) {
        JS_FreeValue(ctx, sf);
        sf = wkfGetStrProp(ctx, global, "submitForm");
    }
    if (JS_IsFunction(ctx, sf)) {
        let args: [2]JSValue = [form, submitter];
        const res = unsafe { JS_Call(ctx, sf, global, 2, &args) };
        JS_FreeValue(ctx, sf);
        if (jsIsException(res)) wkfClearExc(ctx);
        else JS_FreeValue(ctx, res);
        return;
    }
    JS_FreeValue(ctx, sf);
    if (wkfIsObj(submitter)) {
        const rs = wkfGetStrProp(ctx, form, "requestSubmit");
        if (JS_IsFunction(ctx, rs)) {
            let args: [1]JSValue = [submitter];
            const r = unsafe { JS_Call(ctx, rs, form, 1, &args) };
            JS_FreeValue(ctx, rs);
            if (jsIsException(r)) wkfClearExc(ctx);
            else JS_FreeValue(ctx, r);
            return;
        }
        JS_FreeValue(ctx, rs);
    }
    const r = wkfCallMethod0(ctx, form, "submit");
    JS_FreeValue(ctx, r);
}

fn wkfFindAccessKeyEl(ctx: *JSContext, alloc: std.mem.Allocator, root: JSValue, key_ch: u8, depth: u32): JSValue {
    if (!wkfIsObj(root) || depth > 32) return jsNull();
    if (wkfGetNodeType(ctx, root) == 1) {
        const av = wkfGetAttribute(ctx, root, "accesskey");
        if (!jsIsNull(av) && !jsIsUndefined(av)) {
            const ak = wkfToSlice(ctx, alloc, av);
            const matched = ak.len == 1 && std.ascii.toLower(ak[0]) == std.ascii.toLower(key_ch);
            wkfFreeSlice(alloc, ak);
            JS_FreeValue(ctx, av);
            if (matched) return JS_DupValue(ctx, root);
        } else {
            JS_FreeValue(ctx, av);
        }
        const sr = wkfGetStrProp(ctx, root, "_shadowRoot");
        if (wkfIsObj(sr)) {
            const found = wkfFindAccessKeyEl(ctx, alloc, sr, key_ch, depth + 1);
            JS_FreeValue(ctx, sr);
            if (wkfIsObj(found)) return found;
            JS_FreeValue(ctx, found);
        } else {
            JS_FreeValue(ctx, sr);
        }
    }
    const kids = wkfGetStrProp(ctx, root, "childNodes");
    defer JS_FreeValue(ctx, kids);
    const klen = wkfGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const child = JS_GetPropertyUint32(ctx, kids, i);
        const found = wkfFindAccessKeyEl(ctx, alloc, child, key_ch, depth + 1);
        JS_FreeValue(ctx, child);
        if (wkfIsObj(found)) return found;
        JS_FreeValue(ctx, found);
    }
    return jsNull();
}

fn wkfCollectFormControls(ctx: *JSContext, global: JSValue, form: JSValue): JSValue {
    const cfc = wkfGetStrProp(ctx, global, "collectFormControls");
    if (JS_IsFunction(ctx, cfc)) {
        let args: [1]JSValue = [form];
        const res = unsafe { JS_Call(ctx, cfc, global, 1, &args) };
        JS_FreeValue(ctx, cfc);
        if (!jsIsException(res) && wkfIsObj(res)) return res;
        if (jsIsException(res)) wkfClearExc(ctx);
        else JS_FreeValue(ctx, res);
    } else {
        JS_FreeValue(ctx, cfc);
    }
    const els = wkfGetStrProp(ctx, form, "elements");
    if (wkfIsObj(els)) return els;
    JS_FreeValue(ctx, els);
    return JS_NewArray(ctx);
}

fn wkfIsImplicitSubmitInputType(t: []const u8): bool {
    return wkfEql(t, "text") || wkfEql(t, "search") || wkfEql(t, "url") ||
        wkfEql(t, "tel") || wkfEql(t, "email") || wkfEql(t, "password") ||
        wkfEql(t, "date") || wkfEql(t, "month") || wkfEql(t, "week") ||
        wkfEql(t, "time") || wkfEql(t, "datetime-local") || wkfEql(t, "number");
}

@c fn wkfDispatchKeyEventFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.page_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const type_s = if (argc > 0) wkfToSlice(ctx, alloc, unsafe { argv[0] }) else wkfOwnedSlice(alloc, "");
    const key_s = if (argc > 1 && !jsIsUndefined(unsafe { argv[1] }) && !jsIsNull(unsafe { argv[1] }))
        wkfToSlice(ctx, alloc, unsafe { argv[1] })
    else
        wkfOwnedSlice(alloc, "");
    const code_s = if (argc > 2 && !jsIsUndefined(unsafe { argv[2] }) && !jsIsNull(unsafe { argv[2] }))
        wkfToSlice(ctx, alloc, unsafe { argv[2] })
    else
        wkfOwnedSlice(alloc, "");
    defer wkfFreeSlice(alloc, type_s);
    defer wkfFreeSlice(alloc, key_s);
    defer wkfFreeSlice(alloc, code_s);

    const mods: i32 = if (argc > 3) wkfToI32(ctx, unsafe { argv[3] }, 0) else 0;
    const is_repeat: bool = if (argc > 4) jsToBool(ctx, unsafe { argv[4] }) else false;
    const is_alt = (mods & 1) != 0;
    const is_ctrl = (mods & 2) != 0;
    const is_meta = (mods & 4) != 0;
    const is_shift = (mods & 8) != 0;

    const doc = wkfGetDoc(ctx, global);
    defer JS_FreeValue(ctx, doc);

    let target = wkfGetStrProp(ctx, doc, "activeElement");
    if (!wkfIsObj(target)) {
        JS_FreeValue(ctx, target);
        target = JS_DupValue(ctx, doc);
    }
    let sr_depth: i32 = 0;
    while (wkfIsObj(target) && sr_depth < 32) : (sr_depth += 1) {
        let sr = wkfGetStrProp(ctx, target, "shadowRoot");
        if (!wkfIsObj(sr)) {
            JS_FreeValue(ctx, sr);
            sr = wkfGetStrProp(ctx, target, "_shadowRoot");
        }
        if (!wkfIsObj(sr)) {
            JS_FreeValue(ctx, sr);
            break;
        }
        const sa = wkfGetStrProp(ctx, sr, "activeElement");
        JS_FreeValue(ctx, sr);
        if (!wkfIsObj(sa)) {
            JS_FreeValue(ctx, sa);
            break;
        }
        JS_FreeValue(ctx, target);
        target = sa;
    }
    defer JS_FreeValue(ctx, target);
    if (!wkfIsObj(target)) return jsInt(0);

    const kbd_ctor = wkfGetEventCtorFallback(ctx, global, "KeyboardEvent", "Event");
    defer JS_FreeValue(ctx, kbd_ctor);

    if (wkfEql(type_s, "keyup")) {
        const down_prevented = wkf_last_key_down_prevented;
        wkf_last_key_down_prevented = false;
        const opts = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, opts, "key", jsNewString(ctx, key_s));
            * = JS_SetPropertyStr(ctx, opts, "code", jsNewString(ctx, code_s));
            * = JS_SetPropertyStr(ctx, opts, "ctrlKey", jsBool(is_ctrl));
            * = JS_SetPropertyStr(ctx, opts, "altKey", jsBool(is_alt));
            * = JS_SetPropertyStr(ctx, opts, "metaKey", jsBool(is_meta));
            * = JS_SetPropertyStr(ctx, opts, "shiftKey", jsBool(is_shift));
            * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(true));
            * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(true));
            * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(true));
        }
        const evt = wkfNewEvent2(ctx, kbd_ctor, "keyup", opts);
        JS_FreeValue(ctx, opts);
        * = wkfDispatchTrusted(ctx, global, target, evt);
        const ev_prev = wkfGetPropBool(ctx, evt, "defaultPrevented");
        JS_FreeValue(ctx, evt);
        if (!down_prevented && !ev_prev && (wkfEql(key_s, " ") || wkfEql(key_s, "Spacebar"))) {
            const up_tag = wkfGetTagLower(ctx, alloc, target);
            const is_btn = wkfEql(up_tag, "button");
            wkfFreeSlice(alloc, up_tag);
            if (is_btn && !wkfGetPropBool(ctx, target, "disabled")) {
                const cr = wkfCallMethod0(ctx, target, "click");
                JS_FreeValue(ctx, cr);
            }
        }
        return jsInt(wkfGetActiveNid(ctx, doc));
    }

    if (wkfEql(type_s, "keypress")) {
        if (wkf_last_key_down_prevented) {
            return jsInt(wkfGetActiveNid(ctx, doc));
        }
        const is_enter = wkfEql(key_s, "Enter") || wkfEql(key_s, "\r") || wkfEql(key_s, "\\r") || wkfEql(code_s, "Enter");
        const kp_key: []const u8 = if (is_enter) "Enter" else key_s;
        const kp_char: i32 = if (is_enter) 13 else if (kp_key.len > 0) @as(i32, kp_key[0]) else 0;
        const opts = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, opts, "key", jsNewString(ctx, kp_key));
            * = JS_SetPropertyStr(ctx, opts, "code", jsNewString(ctx, code_s));
            * = JS_SetPropertyStr(ctx, opts, "charCode", jsInt(kp_char));
            * = JS_SetPropertyStr(ctx, opts, "ctrlKey", jsBool(is_ctrl));
            * = JS_SetPropertyStr(ctx, opts, "altKey", jsBool(is_alt));
            * = JS_SetPropertyStr(ctx, opts, "metaKey", jsBool(is_meta));
            * = JS_SetPropertyStr(ctx, opts, "shiftKey", jsBool(is_shift));
            * = JS_SetPropertyStr(ctx, opts, "repeat", jsBool(is_repeat));
            * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(true));
            * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(true));
            * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(true));
        }
        const kp_evt = wkfNewEvent2(ctx, kbd_ctor, "keypress", opts);
        JS_FreeValue(ctx, opts);
        * = wkfDispatchTrusted(ctx, global, target, kp_evt);
        const kp_prev = wkfGetPropBool(ctx, kp_evt, "defaultPrevented");
        JS_FreeValue(ctx, kp_evt);

        let ti_allowed_all = true;
        if (!kp_prev) {
            if (wkfIsTargetContentEditable(ctx, target)) {
                let host = wkfFindEditingHost(ctx, target);
                if (!wkfIsObj(host)) {
                    JS_FreeValue(ctx, host);
                    host = JS_DupValue(ctx, target);
                }
                defer JS_FreeValue(ctx, host);
                let sel = jsNull();
                let range = jsNull();
                wkfGetSelectionInHost(ctx, global, doc, host, &sel, &range);
                defer JS_FreeValue(ctx, sel);
                defer JS_FreeValue(ctx, range);

                const input_type: []const u8 = if (is_enter) "insertParagraph" else "insertText";
                const bi_data = if (is_enter) jsNull() else jsNewString(ctx, kp_key);
                defer JS_FreeValue(ctx, bi_data);
                const ti_data: []const u8 = if (is_enter) "\n" else kp_key;

                const tr_arr = JS_NewArray(ctx);
                if (wkfIsObj(range)) {
                    const sc = wkfGetStrProp(ctx, range, "startContainer");
                    const ec = wkfGetStrProp(ctx, range, "endContainer");
                    const so = wkfGetPropI32(ctx, range, "startOffset", 0);
                    const eo = wkfGetPropI32(ctx, range, "endOffset", 0);
                    const sr = wkfMakeStaticTargetRange(ctx, sc, so, ec, eo);
                    JS_FreeValue(ctx, sc);
                    JS_FreeValue(ctx, ec);
                    * = JS_SetPropertyUint32(ctx, tr_arr, 0, sr);
                }
                const bi_evt = wkfCreateContentEditableInputEvent(ctx, global, "beforeinput", true, input_type, bi_data, tr_arr);
                JS_FreeValue(ctx, tr_arr);
                const dr1 = wkfCallMethod1(ctx, target, "dispatchEvent", bi_evt);
                JS_FreeValue(ctx, dr1);
                const bi_prev = wkfGetPropBool(ctx, bi_evt, "defaultPrevented");
                JS_FreeValue(ctx, bi_evt);

                if (!bi_prev) {
                    const ti_allowed = wkfDispatchTextInputEvent(ctx, global, target, ti_data);
                    ti_allowed_all = ti_allowed;
                    if (ti_allowed) {
                        if (is_enter) wkfApplyCEInsertParagraph(ctx, doc, host, sel, range);
                        else wkfApplyCEInsertText(ctx, doc, host, sel, range, kp_key);
                        const empty_arr = JS_NewArray(ctx);
                        const in_evt = wkfCreateContentEditableInputEvent(ctx, global, "input", false, input_type, bi_data, empty_arr);
                        JS_FreeValue(ctx, empty_arr);
                        const dr2 = wkfCallMethod1(ctx, target, "dispatchEvent", in_evt);
                        JS_FreeValue(ctx, dr2);
                        JS_FreeValue(ctx, in_evt);
                    }
                } else {
                    ti_allowed_all = false;
                }
            } else if (wkfGetNodeType(ctx, target) == 1) {
                const t_tag = wkfGetTagLower(ctx, alloc, target);
                const is_inp_ta = (wkfEql(t_tag, "input") || wkfEql(t_tag, "textarea")) && kp_key.len == 1;
                wkfFreeSlice(alloc, t_tag);
                if (is_inp_ta) {
                    ti_allowed_all = wkfDispatchTextInputEvent(ctx, global, target, kp_key);
                }
            }
        }
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_last_key_prevented", jsBool(wkf_last_key_down_prevented || kp_prev || !ti_allowed_all)); }
        return jsInt(wkfGetActiveNid(ctx, doc));
    }

    if (wkfEql(type_s, "keydown")) {
        wkf_last_key_down_prevented = false;
        if (wkfEql(key_s, "Enter") && wkfGetNodeType(ctx, target) == 1) {
            const t_tag = wkfGetTagLower(ctx, alloc, target);
            const is_inp = wkfEql(t_tag, "input");
            wkfFreeSlice(alloc, t_tag);
            if (is_inp) {
                const pre_attr = wkfGetStrProp(ctx, target, "_capsurfPreEnterAttr");
                if (jsIsUndefined(pre_attr)) {
                    const av = wkfGetAttribute(ctx, target, "value");
                    unsafe { * = JS_SetPropertyStr(ctx, target, "_capsurfPreEnterAttr", av); }
                } else {
                    JS_FreeValue(ctx, pre_attr);
                }
            }
        }

        const opts = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, opts, "key", jsNewString(ctx, key_s));
            * = JS_SetPropertyStr(ctx, opts, "code", jsNewString(ctx, code_s));
            * = JS_SetPropertyStr(ctx, opts, "ctrlKey", jsBool(is_ctrl));
            * = JS_SetPropertyStr(ctx, opts, "altKey", jsBool(is_alt));
            * = JS_SetPropertyStr(ctx, opts, "metaKey", jsBool(is_meta));
            * = JS_SetPropertyStr(ctx, opts, "shiftKey", jsBool(is_shift));
            * = JS_SetPropertyStr(ctx, opts, "repeat", jsBool(is_repeat));
            * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(true));
            * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(true));
            * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(true));
        }
        const evt = wkfNewEvent2(ctx, kbd_ctor, "keydown", opts);
        JS_FreeValue(ctx, opts);
        * = wkfDispatchTrusted(ctx, global, target, evt);
        const default_prevented = wkfGetPropBool(ctx, evt, "defaultPrevented");
        JS_FreeValue(ctx, evt);

        wkf_last_key_down_prevented = default_prevented;
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_last_key_prevented", jsBool(default_prevented)); }

        if (!default_prevented) {
            if (wkfEql(key_s, "Escape") && wkfIsObj(doc)) {
                const sel_s = jsNewString(ctx, "dialog[open]");
                const dialogs = wkfCallMethod1(ctx, doc, "querySelectorAll", sel_s);
                JS_FreeValue(ctx, sel_s);
                if (wkfIsObj(dialogs)) {
                    const dlen = wkfGetArrayLen(ctx, dialogs);
                    let di: i32 = @as(i32, @intCast(dlen)) - 1;
                    while (di >= 0) : (di -= 1) {
                        const dlg = JS_GetPropertyUint32(ctx, dialogs, @as(u32, @intCast(di)));
                        if (wkfIsObj(dlg) && wkfGetPropBool(ctx, dlg, "_isModalDialog")) {
                            const rc_fn = wkfGetStrProp(ctx, dlg, "requestClose");
                            if (JS_IsFunction(ctx, rc_fn)) {
                                JS_FreeValue(ctx, rc_fn);
                                const r = wkfCallMethod0(ctx, dlg, "requestClose");
                                JS_FreeValue(ctx, r);
                            } else {
                                JS_FreeValue(ctx, rc_fn);
                                const r = wkfCallMethod0(ctx, dlg, "close");
                                JS_FreeValue(ctx, r);
                            }
                            JS_FreeValue(ctx, dlg);
                            break;
                        }
                        JS_FreeValue(ctx, dlg);
                    }
                    JS_FreeValue(ctx, dialogs);
                } else {
                    JS_FreeValue(ctx, dialogs);
                }
            }

            const is_ce = wkfIsTargetContentEditable(ctx, target);
            const is_bs_del = wkfEql(key_s, "Backspace") || wkfEql(key_s, "Delete");
            const is_nav_key = wkfEql(key_s, "ArrowLeft") || wkfEql(key_s, "ArrowRight") || wkfEql(key_s, "Home") || wkfEql(key_s, "End");

            if (!is_ce && (is_bs_del || is_nav_key)) {
                const t_tag = wkfGetTagLower(ctx, alloc, target);
                const is_ta_inp = wkfEql(t_tag, "textarea") || wkfEql(t_tag, "input");
                wkfFreeSlice(alloc, t_tag);
                if (is_ta_inp) {
                    const ss_v = wkfGetStrProp(ctx, target, "selectionStart");
                    const has_sel = !jsIsNull(ss_v) && !jsIsUndefined(ss_v);
                    const s_idx = if (has_sel) wkfToI32(ctx, ss_v, 0) else -1;
                    JS_FreeValue(ctx, ss_v);
                    if (has_sel && s_idx >= 0) {
                        const raw_val = wkfGetValueRaw(ctx, global, alloc, target);
                        defer wkfFreeSlice(alloc, raw_val);
                        const u16_len = wkfUtf8U16Len(raw_val);
                        const e_idx = wkfGetPropI32(ctx, target, "selectionEnd", s_idx);
                        const s_u = @min(@as(u32, @intCast(s_idx)), u16_len);
                        const e_u = @min(@as(u32, @intCast(if (e_idx < 0) s_idx else e_idx)), u16_len);
                        if (is_bs_del) {
                            const is_ro = wkfGetPropBool(ctx, target, "readOnly") || wkfGetPropBool(ctx, target, "disabled");
                            if (!is_ro) {
                                let del_s: u32 = @min(s_u, e_u);
                                let del_e: u32 = @max(s_u, e_u);
                                if (del_s == del_e) {
                                    if (wkfEql(key_s, "Backspace")) {
                                        if (del_s > 0) del_s -= 1;
                                    } else {
                                        if (del_e < u16_len) del_e += 1;
                                    }
                                }
                                if (del_e > del_s) {
                                    const input_type: []const u8 = if (wkfEql(key_s, "Backspace")) "deleteContentBackward" else "deleteContentForward";
                                    const tr_arr = JS_NewArray(ctx);
                                    const bi_evt = wkfCreateContentEditableInputEvent(ctx, global, "beforeinput", true, input_type, jsNull(), tr_arr);
                                    JS_FreeValue(ctx, tr_arr);
                                    const dr1 = wkfCallMethod1(ctx, target, "dispatchEvent", bi_evt);
                                    JS_FreeValue(ctx, dr1);
                                    const bi_prev = wkfGetPropBool(ctx, bi_evt, "defaultPrevented");
                                    JS_FreeValue(ctx, bi_evt);
                                    if (!bi_prev) {
                                        const b_s = wkfU16OffsetToByteIdx(raw_val, del_s);
                                        const b_e = wkfU16OffsetToByteIdx(raw_val, del_e);
                                        const parts: [2][]const u8 = [raw_val[0..b_s], raw_val[b_e..]];
                                        if (next_val := std.mem.concat(alloc, u8, &parts) catch null) {
                                            defer wkfFreeSlice(alloc, next_val);
                                            wkfSetValueRaw(ctx, global, target, next_val);
                                            const none_js = jsNewString(ctx, "none");
                                            const sr_res = wkfCallMethod3(ctx, target, "setSelectionRange", jsInt(@as(i32, @intCast(del_s))), jsInt(@as(i32, @intCast(del_s))), none_js);
                                            JS_FreeValue(ctx, sr_res);
                                            JS_FreeValue(ctx, none_js);
                                            const empty_arr = JS_NewArray(ctx);
                                            const in_evt = wkfCreateContentEditableInputEvent(ctx, global, "input", false, input_type, jsNull(), empty_arr);
                                            JS_FreeValue(ctx, empty_arr);
                                            const dr2 = wkfCallMethod1(ctx, target, "dispatchEvent", in_evt);
                                            JS_FreeValue(ctx, dr2);
                                            JS_FreeValue(ctx, in_evt);
                                        }
                                    }
                                }
                            }
                        } else if (!is_meta) {
                            const dir_s = wkfGetPropSlice(ctx, alloc, target, "selectionDirection");
                            const is_bwd = wkfEql(dir_s, "backward");
                            wkfFreeSlice(alloc, dir_s);
                            const anchor: u32 = if (is_bwd) e_u else s_u;
                            const focus: u32 = if (is_bwd) s_u else e_u;
                            let new_focus: u32 = focus;
                            if (wkfEql(key_s, "Home")) {
                                new_focus = 0;
                            } else if (wkfEql(key_s, "End")) {
                                new_focus = u16_len;
                            } else if (wkfEql(key_s, "ArrowRight")) {
                                if (is_ctrl || is_alt) {
                                    new_focus = wkfWordStepFwd(raw_val, focus);
                                } else if (!is_shift && s_u != e_u) {
                                    new_focus = e_u;
                                } else if (focus < u16_len) {
                                    new_focus = focus + 1;
                                }
                            } else if (wkfEql(key_s, "ArrowLeft")) {
                                if (is_ctrl || is_alt) {
                                    new_focus = wkfWordStepBwd(raw_val, focus);
                                } else if (!is_shift && s_u != e_u) {
                                    new_focus = s_u;
                                } else if (focus > 0) {
                                    new_focus = focus - 1;
                                }
                            }
                            let new_s: u32 = new_focus;
                            let new_e: u32 = new_focus;
                            let new_dir: []const u8 = "none";
                            if (is_shift) {
                                new_s = @min(anchor, new_focus);
                                new_e = @max(anchor, new_focus);
                                new_dir = if (new_focus < anchor) "backward" else if (new_focus > anchor) "forward" else "none";
                            }
                            const dir_js = jsNewString(ctx, new_dir);
                            const sr_res = wkfCallMethod3(ctx, target, "setSelectionRange", jsInt(@as(i32, @intCast(new_s))), jsInt(@as(i32, @intCast(new_e))), dir_js);
                            JS_FreeValue(ctx, sr_res);
                            JS_FreeValue(ctx, dir_js);
                        }
                    }
                }
            }

            const is_cut = is_ce && (is_ctrl || is_meta) && !is_alt && (wkfEql(key_s, "x") || wkfEql(key_s, "X"));
            if (is_ce && (is_bs_del || is_cut)) {
                let host = wkfFindEditingHost(ctx, target);
                if (!wkfIsObj(host)) {
                    JS_FreeValue(ctx, host);
                    host = JS_DupValue(ctx, target);
                }
                defer JS_FreeValue(ctx, host);
                let sel = jsNull();
                let range = jsNull();
                wkfGetSelectionInHost(ctx, global, doc, host, &sel, &range);
                defer JS_FreeValue(ctx, sel);
                defer JS_FreeValue(ctx, range);

                if (is_cut && (!wkfIsObj(range) || wkfGetPropBool(ctx, range, "collapsed"))) {
                    return jsInt(wkfGetActiveNid(ctx, doc));
                }

                const input_type: []const u8 = if (is_cut) "deleteByCut" else if (wkfEql(key_s, "Backspace")) "deleteContentBackward" else "deleteContentForward";
                const tr_arr = JS_NewArray(ctx);
                if (wkfIsObj(range)) {
                    const sc = wkfGetStrProp(ctx, range, "startContainer");
                    const ec = wkfGetStrProp(ctx, range, "endContainer");
                    const so = wkfGetPropI32(ctx, range, "startOffset", 0);
                    const eo = wkfGetPropI32(ctx, range, "endOffset", 0);
                    if (!wkfGetPropBool(ctx, range, "collapsed")) {
                        * = JS_SetPropertyUint32(ctx, tr_arr, 0, wkfMakeStaticTargetRange(ctx, sc, so, ec, eo));
                    } else if (wkfEql(key_s, "Backspace") && wkfGetNodeType(ctx, sc) == 3 && so > 0) {
                        * = JS_SetPropertyUint32(ctx, tr_arr, 0, wkfMakeStaticTargetRange(ctx, sc, so - 1, sc, so));
                    } else if (wkfEql(key_s, "Delete") && wkfGetNodeType(ctx, sc) == 3) {
                        const td = wkfGetTextData(ctx, alloc, sc);
                        const td_len = @as(i32, @intCast(td.len));
                        wkfFreeSlice(alloc, td);
                        if (so < td_len) {
                            * = JS_SetPropertyUint32(ctx, tr_arr, 0, wkfMakeStaticTargetRange(ctx, sc, so, sc, so + 1));
                        }
                    }
                    JS_FreeValue(ctx, sc);
                    JS_FreeValue(ctx, ec);
                }
                const bi_evt = wkfCreateContentEditableInputEvent(ctx, global, "beforeinput", true, input_type, jsNull(), tr_arr);
                JS_FreeValue(ctx, tr_arr);
                const dr1 = wkfCallMethod1(ctx, target, "dispatchEvent", bi_evt);
                JS_FreeValue(ctx, dr1);
                const bi_prev = wkfGetPropBool(ctx, bi_evt, "defaultPrevented");
                JS_FreeValue(ctx, bi_evt);
                if (!bi_prev) {
                    if (is_cut || wkfEql(key_s, "Backspace")) wkfApplyCEBackspace(ctx, doc, host, sel, range)
                    else wkfApplyCEDelete(ctx, doc, host, sel, range);
                    const empty_arr = JS_NewArray(ctx);
                    const in_evt = wkfCreateContentEditableInputEvent(ctx, global, "input", false, input_type, jsNull(), empty_arr);
                    JS_FreeValue(ctx, empty_arr);
                    const dr2 = wkfCallMethod1(ctx, target, "dispatchEvent", in_evt);
                    JS_FreeValue(ctx, dr2);
                    JS_FreeValue(ctx, in_evt);
                }
            } else if (is_ce && !is_ctrl && !is_alt && !is_meta && (wkfEql(key_s, "ArrowLeft") || wkfEql(key_s, "ArrowRight") || wkfEql(key_s, "ArrowUp") || wkfEql(key_s, "ArrowDown") || wkfEql(key_s, "Home") || wkfEql(key_s, "End"))) {
                wkfHandleCEArrowKey(ctx, global, doc, target, key_s, is_shift);
            } else if (wkfEql(key_s, "Tab")) {
                wkfNavigateTabFocus(ctx, global, is_shift);
            } else if (wkfEql(key_s, "Enter")) {
                const active = wkfGetStrProp(ctx, doc, "activeElement");
                defer JS_FreeValue(ctx, active);
                if (wkfIsObj(active)) {
                    const tag = wkfGetTagLower(ctx, alloc, active);
                    defer wkfFreeSlice(alloc, tag);
                    const is_btn = wkfEql(tag, "button");
                    const is_link = wkfEql(tag, "a") && (wkfHasAttribute(ctx, active, "href") || wkfGetPropBool(ctx, active, "href"));
                    if (is_btn || is_link) {
                        const cr = wkfCallMethod0(ctx, active, "click");
                        JS_FreeValue(ctx, cr);
                    } else if (wkfEql(tag, "input")) {
                        let itype = wkfGetPropSlice(ctx, alloc, active, "type");
                        if (itype.len == 0) {
                            wkfFreeSlice(alloc, itype);
                            const av = wkfGetAttribute(ctx, active, "type");
                            itype = if (!jsIsNull(av) && !jsIsUndefined(av)) wkfToSlice(ctx, alloc, av) else wkfOwnedSlice(alloc, "text");
                            JS_FreeValue(ctx, av);
                        }
                        const itype_low = wkfToLower(alloc, itype);
                        wkfFreeSlice(alloc, itype);
                        defer wkfFreeSlice(alloc, itype_low);
                        if (wkfIsImplicitSubmitInputType(itype_low)) {
                            const form = wkfFindAssociatedForm(ctx, global, active);
                            defer JS_FreeValue(ctx, form);
                            if (wkfIsObj(form)) {
                                const controls = wkfCollectFormControls(ctx, global, form);
                                defer JS_FreeValue(ctx, controls);
                                const clen = wkfGetArrayLen(ctx, controls);
                                let default_btn = jsNull();
                                defer JS_FreeValue(ctx, default_btn);
                                let text_field_count: u32 = 0;
                                let ci: u32 = 0;
                                while (ci < clen) : (ci += 1) {
                                    const ctrl = JS_GetPropertyUint32(ctx, controls, ci);
                                    if (wkfIsObj(ctrl)) {
                                        const ctag = wkfGetTagLower(ctx, alloc, ctrl);
                                        let ctype = wkfGetPropSlice(ctx, alloc, ctrl, "type");
                                        if (ctype.len == 0) {
                                            wkfFreeSlice(alloc, ctype);
                                            const cav = wkfGetAttribute(ctx, ctrl, "type");
                                            ctype = if (!jsIsNull(cav) && !jsIsUndefined(cav)) wkfToSlice(ctx, alloc, cav) else wkfOwnedSlice(alloc, "");
                                            JS_FreeValue(ctx, cav);
                                        }
                                        const ctype_low = wkfToLower(alloc, ctype);
                                        wkfFreeSlice(alloc, ctype);
                                        if (!wkfIsObj(default_btn)) {
                                            const is_btn_sub = (wkfEql(ctag, "button") && (wkfEql(ctype_low, "submit") || ctype_low.len == 0)) ||
                                                (wkfEql(ctag, "input") && (wkfEql(ctype_low, "submit") || wkfEql(ctype_low, "image")));
                                            if (is_btn_sub) default_btn = JS_DupValue(ctx, ctrl);
                                        }
                                        const effective_ct = if (ctype_low.len == 0) "text" else ctype_low;
                                        if (wkfEql(ctag, "input") && wkfIsImplicitSubmitInputType(effective_ct)) {
                                            text_field_count += 1;
                                        }
                                        wkfFreeSlice(alloc, ctype_low);
                                        wkfFreeSlice(alloc, ctag);
                                    }
                                    JS_FreeValue(ctx, ctrl);
                                }
                                if (wkfIsObj(default_btn)) {
                                    if (!wkfGetPropBool(ctx, default_btn, "disabled") && !wkfHasAttribute(ctx, default_btn, "disabled")) {
                                        wkfSubmitForm(ctx, global, form, default_btn);
                                    }
                                } else if (text_field_count <= 1) {
                                    wkfSubmitForm(ctx, global, form, jsNull());
                                }
                            }
                        }
                    }
                }
            } else if (((is_alt && is_shift && !is_ctrl && !is_meta) || (is_ctrl && is_alt && !is_shift && !is_meta)) && key_s.len == 1) {
                const ak_el = wkfFindAccessKeyEl(ctx, alloc, doc, key_s[0], 0);
                defer JS_FreeValue(ctx, ak_el);
                if (wkfIsObj(ak_el)) {
                    const fr = wkfCallMethod0(ctx, ak_el, "focus");
                    JS_FreeValue(ctx, fr);
                    const cr = wkfCallMethod0(ctx, ak_el, "click");
                    JS_FreeValue(ctx, cr);
                }
            } else if (!is_alt && !is_meta) {
                let is_editing_target = is_ce;
                if (!is_editing_target && wkfGetNodeType(ctx, target) == 1) {
                    const ed_tag = wkfGetTagLower(ctx, alloc, target);
                    if (wkfEql(ed_tag, "input") || wkfEql(ed_tag, "textarea") || wkfEql(ed_tag, "select")) {
                        is_editing_target = true;
                    }
                    wkfFreeSlice(alloc, ed_tag);
                }
                if (!is_editing_target) {
                    const tty_css = wkfGetPropSlice(ctx, alloc, global, "__capsurf_tty_ua_css_text");
                    const has_tty_css = tty_css.len > 0;
                    wkfFreeSlice(alloc, tty_css);
                    const tty_kbd = has_tty_css || wkfGetPropBool(ctx, global, "__capsurf_tty_keyboard");
                    const explicit_ch = wkfGetPropF64(ctx, global, "__capsurf_tty_cell_h", 0.0);
                    const explicit_cw = wkfGetPropF64(ctx, global, "__capsurf_tty_cell_w", 0.0);
                    const stripped = wkfGetPropBool(ctx, global, "__capsurf_nav_tty_stripped");
                    const cell_h: f64 = if (explicit_ch > 0.0) explicit_ch else if (stripped) 17.0 else 0.0;
                    const cell_w: f64 = if (explicit_cw > 0.0) explicit_cw else if (stripped) 8.0 else 0.0;
                    const line_h: f64 = if (cell_h > 0.0) cell_h else 40.0;
                    const line_w: f64 = if (cell_w > 0.0) cell_w else 40.0;
                    const vh_raw = wkfGetPropF64(ctx, global, "innerHeight", 600.0);
                    const vh: f64 = if (vh_raw > 0.0) vh_raw else 600.0;
                    const page_h: f64 = @max(line_h, vh - line_h);
                    let sdx: f64 = 0.0;
                    let sdy: f64 = 0.0;
                    if (is_ctrl) {
                        if (tty_kbd) {
                            const half_page: f64 = @max(line_h, @floor(vh / (2.0 * line_h)) * line_h);
                            if (wkfEql(key_s, "f")) sdy = page_h;
                            else if (wkfEql(key_s, "b")) sdy = -page_h;
                            else if (wkfEql(key_s, "d")) sdy = half_page;
                            else if (wkfEql(key_s, "u")) sdy = -half_page;
                        }
                    } else {
                        const is_space = wkfEql(key_s, " ") || wkfEql(key_s, "Spacebar");
                        const tgt_tag = if (wkfGetNodeType(ctx, target) == 1) wkfGetTagLower(ctx, alloc, target) else wkfOwnedSlice(alloc, "");
                        const skip_space = is_space && (wkfEql(tgt_tag, "button") || wkfEql(tgt_tag, "summary"));
                        wkfFreeSlice(alloc, tgt_tag);
                        if (!skip_space) {
                            if (wkfEql(key_s, "ArrowDown") || (tty_kbd && !is_shift && wkfEql(key_s, "j"))) sdy = line_h;
                            else if (wkfEql(key_s, "ArrowUp") || (tty_kbd && !is_shift && wkfEql(key_s, "k"))) sdy = -line_h;
                            else if (wkfEql(key_s, "ArrowRight") || (tty_kbd && !is_shift && wkfEql(key_s, "l"))) sdx = line_w;
                            else if (wkfEql(key_s, "ArrowLeft") || (tty_kbd && !is_shift && wkfEql(key_s, "h"))) sdx = -line_w;
                            else if (wkfEql(key_s, "PageDown") || (is_space && !is_shift)) sdy = page_h;
                            else if (wkfEql(key_s, "PageUp") || (is_space && is_shift)) sdy = -page_h;
                        }
                    }
                    if (sdx != 0.0 || sdy != 0.0) {
                        const r = wkfCallMethod2(ctx, global, "scrollBy", jsFloat(sdx), jsFloat(sdy));
                        JS_FreeValue(ctx, r);
                    }
                }
            }

            if (wkfGetNodeType(ctx, target) == 1 && !is_ctrl && !is_meta && !is_alt) {
                const st = wkfGetTagLower(ctx, alloc, target);
                const is_sel = wkfEql(st, "select");
                wkfFreeSlice(alloc, st);
                if (is_sel) wkfHandleSelectKeyDown(ctx, global, target, key_s);
            }
        }
        return jsInt(wkfGetActiveNid(ctx, doc));
    }

    return jsInt(0);
}

// ============================================================================
// Window postMessage & evalInIframe
// ============================================================================

fn wkfGetWindowOrigin(ctx: *JSContext, global: JSValue, alloc: std.mem.Allocator, win: JSValue): []u8 {
    if (!wkfIsObj(win)) return wkfOwnedSlice(alloc, "null");
    if (wkfGetPropBool(ctx, win, "_opaqueSandbox")) return wkfOwnedSlice(alloc, "null");
    const fe = wkfGetStrProp(ctx, win, "frameElement");
    const fe_opaque = wkfGetPropBool(ctx, fe, "_opaqueSandbox");
    JS_FreeValue(ctx, fe);
    if (fe_opaque) return wkfOwnedSlice(alloc, "null");

    const orig = wkfGetPropSlice(ctx, alloc, win, "origin");
    if (orig.len > 0 && !wkfEql(orig, "null")) return orig;
    wkfFreeSlice(alloc, orig);

    const url_ctor = wkfGetStrProp(ctx, global, "URL");
    defer JS_FreeValue(ctx, url_ctor);

    const loc = wkfGetStrProp(ctx, win, "location");
    defer JS_FreeValue(ctx, loc);
    if (wkfIsObj(loc)) {
        const href = wkfGetPropSlice(ctx, alloc, loc, "href");
        defer wkfFreeSlice(alloc, href);
        const is_about_inherited = wkfEql(href, "about:srcdoc") || wkfEql(href, "about:blank");

        const lo = wkfGetPropSlice(ctx, alloc, loc, "origin");
        if (lo.len > 0 && !wkfEql(lo, "about:") && !(is_about_inherited && wkfEql(lo, "null"))) return lo;
        wkfFreeSlice(alloc, lo);

        if (href.len > 0 && !is_about_inherited && JS_IsFunction(ctx, url_ctor)) {
            const hjs = jsNewString(ctx, href);
            defer JS_FreeValue(ctx, hjs);
            let uargs: [1]JSValue = [hjs];
            const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, &uargs) };
            if (!jsIsException(uobj)) {
                defer JS_FreeValue(ctx, uobj);
                const uo = wkfGetPropSlice(ctx, alloc, uobj, "origin");
                if (uo.len > 0) return uo;
                wkfFreeSlice(alloc, uo);
            } else {
                wkfClearExc(ctx);
            }
        }
    }

    const doc = wkfGetStrProp(ctx, win, "document");
    defer JS_FreeValue(ctx, doc);
    if (wkfIsObj(doc)) {
        const bu = wkfGetPropSlice(ctx, alloc, doc, "_baseUrl");
        defer wkfFreeSlice(alloc, bu);
        if (bu.len > 0 && JS_IsFunction(ctx, url_ctor)) {
            const bjs = jsNewString(ctx, bu);
            defer JS_FreeValue(ctx, bjs);
            let uargs: [1]JSValue = [bjs];
            const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, &uargs) };
            if (!jsIsException(uobj)) {
                defer JS_FreeValue(ctx, uobj);
                const uo = wkfGetPropSlice(ctx, alloc, uobj, "origin");
                if (uo.len > 0) return uo;
                wkfFreeSlice(alloc, uo);
            } else {
                wkfClearExc(ctx);
            }
        }
    }
    return wkfOwnedSlice(alloc, "null");
}

fn wkfGetActiveWindowStack(ctx: *JSContext, global: JSValue): JSValue {
    let stk = wkfGetStrProp(ctx, global, "__capsurf_active_window_stack");
    if (!JS_IsArray(stk)) {
        JS_FreeValue(ctx, stk);
        stk = JS_NewArray(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_active_window_stack", JS_DupValue(ctx, stk)); }
    }
    return stk;
}

fn wkfContainsCryptoKeyRec(ctx: *JSContext, ck_ctor: JSValue, val: JSValue, depth: i32): bool {
    if (depth >= 16 || !wkfIsObj(val)) return false;
    const inst = JS_IsInstanceOf(ctx, val, ck_ctor);
    if (inst < 0) {
        wkfClearExc(ctx);
    } else if (inst > 0) {
        return true;
    }
    if (JS_IsArray(val)) {
        const len = wkfGetArrayLen(ctx, val);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, val, i);
            const found = wkfContainsCryptoKeyRec(ctx, ck_ctor, elem, depth + 1);
            JS_FreeValue(ctx, elem);
            if (found) return true;
        }
        return false;
    }
    let ptab: [*]JSPropertyEnum! = undefined;
    let plen: u32 = 0;
    if (unsafe { JS_GetOwnPropertyNames(ctx, &ptab, &plen, val, 1 | 16) } == 0) {
        let ki: u32 = 0;
        while (ki < plen) : (ki += 1) {
            const atom = unsafe { ptab[ki].atom };
            const prop_val = JS_GetProperty(ctx, val, atom);
            const found = wkfContainsCryptoKeyRec(ctx, ck_ctor, prop_val, depth + 1);
            JS_FreeValue(ctx, prop_val);
            if (found) {
                JS_FreePropertyEnum(ctx, ptab, plen);
                return true;
            }
        }
        JS_FreePropertyEnum(ctx, ptab, plen);
    }
    return false;
}

fn wkfContainsCryptoKey(ctx: *JSContext, val: JSValue, depth: i32): bool {
    if (depth >= 16 || !wkfIsObj(val)) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ck_ctor = wkfGetStrProp(ctx, global, "CryptoKey");
    defer JS_FreeValue(ctx, ck_ctor);
    if (!JS_IsFunction(ctx, ck_ctor)) return false;
    return wkfContainsCryptoKeyRec(ctx, ck_ctor, val, depth);
}

@c fn wkfXOriginPostMessageFn(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'postMessage' on 'Window': 1 argument required, but only 0 present.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const target_win = unsafe { func_data[0] };
    const sender_win = unsafe { func_data[1] };
    const stk = wkfGetActiveWindowStack(ctx, global);
    defer JS_FreeValue(ctx, stk);
    const pr = wkfCallMethod1(ctx, stk, "push", sender_win);
    JS_FreeValue(ctx, pr);
    defer {
        const pop_r = wkfCallMethod0(ctx, stk, "pop");
        JS_FreeValue(ctx, pop_r);
    }

    if (argc >= 3) {
        let args: [4]JSValue = [target_win, unsafe { argv[0] }, unsafe { argv[1] }, unsafe { argv[2] }];
        return wkfDispatchPostMessageFn(ctx, global, 4, &args);
    }
    if (argc >= 2) {
        let args: [3]JSValue = [target_win, unsafe { argv[0] }, unsafe { argv[1] }];
        return wkfDispatchPostMessageFn(ctx, global, 3, &args);
    }
    let args: [2]JSValue = [target_win, unsafe { argv[0] }];
    return wkfDispatchPostMessageFn(ctx, global, 2, &args);
}

@c fn wkfXOriginSourceGetFn(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsUndefined();
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    let is_post_msg = false;
    if (prop.tag == JS_TAG_STRING) {
        const alloc = std.heap.page_allocator;
        const pname = wkfToSlice(ctx, alloc, prop);
        defer wkfFreeSlice(alloc, pname);
        if (wkfEql(pname, "document")) {
            return webidlThrowDOMException(
                ctx,
                "Blocked a frame with origin from accessing a cross-origin frame.",
                "SecurityError",
            );
        }
        if (wkfEql(pname, "postMessage")) {
            is_post_msg = true;
        }
    }
    const atom = JS_ValueToAtom(ctx, prop);
    if (atom == 0) return jsUndefined();
    const val = JS_GetProperty(ctx, target, atom);
    JS_FreeAtom(ctx, atom);
    if (JS_IsFunction(ctx, val)) {
        if (is_post_msg) {
            JS_FreeValue(ctx, val);
            let pdata: [2]JSValue = [target, unsafe { func_data[0] }];
            return unsafe { JS_NewCFunctionData2(ctx, wkfXOriginPostMessageFn, "postMessage", 1, 0, 2, &pdata) };
        }
        const bind_fn = wkfGetStrProp(ctx, val, "bind");
        if (JS_IsFunction(ctx, bind_fn)) {
            let bargs: [1]JSValue = [target];
            const bound = unsafe { JS_Call(ctx, bind_fn, val, 1, &bargs) };
            JS_FreeValue(ctx, bind_fn);
            if (!jsIsException(bound) && JS_IsFunction(ctx, bound)) {
                JS_FreeValue(ctx, val);
                return bound;
            }
            if (jsIsException(bound)) wkfClearExc(ctx);
            else JS_FreeValue(ctx, bound);
        } else {
            JS_FreeValue(ctx, bind_fn);
        }
    }
    return val;
}

@c fn wkfDeliverMsgFn(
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
    const target_win = unsafe { func_data[0] };
    const sender_win = unsafe { func_data[1] };
    const sender_orig = unsafe { func_data[2] };
    const cloned_data = unsafe { func_data[3] };
    const cloned_ports = unsafe { func_data[4] };
    const is_error = jsToBool(ctx, unsafe { func_data[5] });

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let source_val = JS_DupValue(ctx, sender_win);
    const alloc = std.heap.page_allocator;
    const sender_orig_s = wkfToSlice(ctx, alloc, sender_orig);
    const target_orig_s = wkfGetWindowOrigin(ctx, global, alloc, target_win);
    const sender_is_opaque = wkfEql(sender_orig_s, "null");
    const target_is_opaque = wkfEql(target_orig_s, "null");
    const is_xorigin = wkfIsObj(sender_win) && wkfIsObj(target_win) &&
        (!wkfEql(sender_orig_s, target_orig_s) || sender_is_opaque || target_is_opaque);
    wkfFreeSlice(alloc, sender_orig_s);
    wkfFreeSlice(alloc, target_orig_s);
    // Preserve `e.source === iframe.contentWindow` identity when an opaque-origin
    // sandboxed iframe posts to its non-opaque embedder (embedder holds contentWindow
    // directly, not a separate wkfXOriginSourceGetFn Proxy). Real cross-origin
    // windows keep the Proxy wrapper so e.g. webmessaging/event.source.xorigin.sub.htm
    // still throws SecurityError on e.source.document.
    if (is_xorigin && !(sender_is_opaque && !target_is_opaque)) {
        const proxy_ctor = wkfGetStrProp(ctx, global, "Proxy");
        if (JS_IsFunction(ctx, proxy_ctor)) {
            const handler = JS_NewObject(ctx);
            let gdata: [1]JSValue = [target_win];
            const get_fn = unsafe { JS_NewCFunctionData2(ctx, wkfXOriginSourceGetFn, "get", 3, 0, 1, &gdata) };
            unsafe {
                * = JS_SetPropertyStr(ctx, handler, "get", get_fn);
            }
            let pargs: [2]JSValue = [sender_win, handler];
            const proxied = unsafe { JS_CallConstructor(ctx, proxy_ctor, 2, &pargs) };
            JS_FreeValue(ctx, handler);
            if (!jsIsException(proxied) && wkfIsObj(proxied)) {
                JS_FreeValue(ctx, source_val);
                source_val = proxied;
            } else {
                if (jsIsException(proxied)) wkfClearExc(ctx);
                else JS_FreeValue(ctx, proxied);
            }
        }
        JS_FreeValue(ctx, proxy_ctor);
    }

    const msg_ctor = wkfGetEventCtorFallback(ctx, global, "MessageEvent", "Event");
    defer JS_FreeValue(ctx, msg_ctor);
    const opts = JS_NewObject(ctx);
    unsafe {
        if (is_error) {
            * = JS_SetPropertyStr(ctx, opts, "data", jsNull());
            * = JS_SetPropertyStr(ctx, opts, "ports", JS_NewArray(ctx));
        } else {
            * = JS_SetPropertyStr(ctx, opts, "data", JS_DupValue(ctx, cloned_data));
            * = JS_SetPropertyStr(ctx, opts, "ports", JS_DupValue(ctx, cloned_ports));
        }
        * = JS_SetPropertyStr(ctx, opts, "origin", JS_DupValue(ctx, sender_orig));
        * = JS_SetPropertyStr(ctx, opts, "source", source_val);
        * = JS_SetPropertyStr(ctx, opts, "_preserveUndefinedData", jsBool(true));
    }
    const evt_type: []const u8 = if (is_error) "messageerror" else "message";
    const evt = wkfNewEvent2(ctx, msg_ctor, evt_type, opts);
    JS_FreeValue(ctx, opts);
    if (!wkfIsObj(evt)) return jsUndefined();
    defer JS_FreeValue(ctx, evt);

    const stk = wkfGetActiveWindowStack(ctx, global);
    defer JS_FreeValue(ctx, stk);
    const pr = wkfCallMethod1(ctx, stk, "push", target_win);
    JS_FreeValue(ctx, pr);

    const dt = wkfGetStrProp(ctx, global, "__capsurf_dispatchTrustedEvent");
    const tw_de = wkfGetStrProp(ctx, target_win, "dispatchEvent");
    const tw_om = if (is_error) wkfGetStrProp(ctx, target_win, "onmessageerror") else wkfGetStrProp(ctx, target_win, "onmessage");
    const dbg_pm = std.c.getenv("WPT_DEBUG_IFRAME") != null;
    if (dbg_pm) {
        std.debug.print("[postMessage:deliver] type='{s}' has_dt={} has_de={} has_om={}\n", .{ evt_type, JS_IsFunction(ctx, dt), JS_IsFunction(ctx, tw_de), JS_IsFunction(ctx, tw_om) });
    }
    if (JS_IsFunction(ctx, dt) && JS_IsFunction(ctx, tw_de)) {
        let args: [2]JSValue = [target_win, evt];
        const r = unsafe { JS_Call(ctx, dt, global, 2, &args) };
        if (jsIsException(r)) {
            if (dbg_pm) {
                const exc = JS_GetException(ctx);
                const es = wkfToSlice(ctx, alloc, exc);
                std.debug.print("[postMessage:deliver] dt exc: {s}\n", .{es});
                wkfFreeSlice(alloc, es);
                JS_FreeValue(ctx, exc);
            } else {
                wkfClearExc(ctx);
            }
        } else {
            JS_FreeValue(ctx, r);
        }
    } else if (JS_IsFunction(ctx, tw_de)) {
        let args: [1]JSValue = [evt];
        const r = unsafe { JS_Call(ctx, tw_de, target_win, 1, &args) };
        if (jsIsException(r)) {
            if (dbg_pm) {
                const exc = JS_GetException(ctx);
                const es = wkfToSlice(ctx, alloc, exc);
                std.debug.print("[postMessage:deliver] tw_de exc: {s}\n", .{es});
                wkfFreeSlice(alloc, es);
                JS_FreeValue(ctx, exc);
            } else {
                wkfClearExc(ctx);
            }
        } else {
            JS_FreeValue(ctx, r);
        }
    } else if (JS_IsFunction(ctx, tw_om)) {
        let args: [1]JSValue = [evt];
        const r = unsafe { JS_Call(ctx, tw_om, target_win, 1, &args) };
        if (jsIsException(r)) {
            if (dbg_pm) {
                const exc = JS_GetException(ctx);
                const es = wkfToSlice(ctx, alloc, exc);
                std.debug.print("[postMessage:deliver] tw_om exc: {s}\n", .{es});
                wkfFreeSlice(alloc, es);
                JS_FreeValue(ctx, exc);
            } else {
                wkfClearExc(ctx);
            }
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    JS_FreeValue(ctx, dt);
    JS_FreeValue(ctx, tw_de);
    JS_FreeValue(ctx, tw_om);

    const pop_r = wkfCallMethod0(ctx, stk, "pop");
    JS_FreeValue(ctx, pop_r);
    return jsUndefined();
}

fn wkfContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn wkfIsWasmModule(ctx: *JSContext, global: JSValue, val: JSValue): bool {
    if (!wkfIsObj(val)) return false;
    const wasm_ns = wkfGetStrProp(ctx, global, "WebAssembly");
    defer JS_FreeValue(ctx, wasm_ns);
    if (!wkfIsObj(wasm_ns)) return false;
    const mod_ctor = wkfGetStrProp(ctx, wasm_ns, "Module");
    defer JS_FreeValue(ctx, mod_ctor);
    if (!JS_IsFunction(ctx, mod_ctor)) return false;
    const r = unsafe { JS_IsInstanceOf(ctx, val, mod_ctor) };
    if (r < 0) {
        wkfClearExc(ctx);
        return false;
    }
    return r > 0;
}

fn wkfDispatchWasmCspViolation(ctx: *JSContext, global: JSValue, target_win: JSValue, policy_val: JSValue) {
    const spv_ctor = wkfGetStrProp(ctx, global, "SecurityPolicyViolationEvent");
    defer JS_FreeValue(ctx, spv_ctor);
    const has_spv = JS_IsFunction(ctx, spv_ctor);
    const ev_ctor = if (has_spv) spv_ctor else wkfGetStrProp(ctx, global, "Event");
    defer if (!has_spv) JS_FreeValue(ctx, ev_ctor);

    const init_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_obj);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
        * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "violatedDirective", jsNewString(ctx, "script-src"));
        * = JS_SetPropertyStr(ctx, init_obj, "effectiveDirective", jsNewString(ctx, "script-src"));
        * = JS_SetPropertyStr(ctx, init_obj, "blockedURI", jsNewString(ctx, "wasm-eval"));
        * = JS_SetPropertyStr(ctx, init_obj, "originalPolicy", JS_DupValue(ctx, policy_val));
        * = JS_SetPropertyStr(ctx, init_obj, "disposition", jsNewString(ctx, "enforce"));
        * = JS_SetPropertyStr(ctx, init_obj, "sample", jsNewString(ctx, ""));
        * = JS_SetPropertyStr(ctx, init_obj, "statusCode", jsInt(200));
    }
    const ev = wkfNewEvent2(ctx, ev_ctor, "securitypolicyviolation", init_obj);
    if (!wkfIsObj(ev)) return;
    defer JS_FreeValue(ctx, ev);

    const disp_fn = wkfGetStrProp(ctx, target_win, "dispatchEvent");
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, disp_fn)) {
        let dargs: [1]JSValue = [ev];
        const dres = unsafe { JS_Call(ctx, disp_fn, target_win, 1, &dargs) };
        if (jsIsException(dres)) wkfClearExc(ctx) else JS_FreeValue(ctx, dres);
    }
}

@c fn wkfDispatchPostMessageFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || !wkfIsObj(unsafe { argv[0] })) return jsUndefined();
    const target_win = unsafe { argv[0] };
    const message = if (argc > 1) unsafe { argv[1] } else jsUndefined();
    const arg2 = if (argc > 2) unsafe { argv[2] } else jsUndefined();
    const arg3 = if (argc > 3) unsafe { argv[3] } else jsUndefined();

    const alloc = std.heap.page_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const stk = wkfGetActiveWindowStack(ctx, global);
    defer JS_FreeValue(ctx, stk);
    const stk_len = wkfGetArrayLen(ctx, stk);
    let sender_win = jsUndefined();
    if (stk_len > 0) {
        sender_win = JS_GetPropertyUint32(ctx, stk, stk_len - 1);
    } else {
        const infer_src =
            "(function(g){try{var st=String((new Error()).stack||'');if(!st||!g.document||typeof g.document.querySelectorAll!=='function')return null;var fs=g.document.querySelectorAll('iframe');for(var i=0;i<fs.length;i++){var fw=fs[i].contentWindow;var fd=fs[i].contentDocument;if(!fw||!fd)continue;var fu=String(fd.URL||fd._url||'').split('#')[0];if(fu&&st.indexOf(fu)!==-1)return fw;}}catch(_e){}return null;})\x00";
        const infer_fn = unsafe { JS_Eval(ctx, infer_src.ptr, infer_src.len - 1, "<pm-infer-src>", 0) };
        if (JS_IsFunction(ctx, infer_fn)) {
            let iargs: [1]JSValue = [global];
            const ir = unsafe { JS_Call(ctx, infer_fn, global, 1, @ptrCast(&iargs[0])) };
            if (!jsIsException(ir) && wkfIsObj(ir)) {
                sender_win = ir;
            } else if (jsIsException(ir)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                JS_FreeValue(ctx, ir);
            }
        }
        if (jsIsException(infer_fn)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, infer_fn);
        if (!wkfIsObj(sender_win)) {
            JS_FreeValue(ctx, sender_win);
            sender_win = wkfGetStrProp(ctx, global, "window");
        }
    }
    if (!wkfIsObj(sender_win)) {
        JS_FreeValue(ctx, sender_win);
        sender_win = JS_DupValue(ctx, global);
    }
    defer JS_FreeValue(ctx, sender_win);

    const sender_origin = wkfGetWindowOrigin(ctx, global, alloc, sender_win);
    defer wkfFreeSlice(alloc, sender_origin);

    let target_origin = wkfOwnedSlice(alloc, "/");
    defer wkfFreeSlice(alloc, target_origin);
    let transfer_list = jsUndefined();

    if (wkfIsObj(arg2)) {
        const to_v = wkfGetStrProp(ctx, arg2, "targetOrigin");
        if (!jsIsUndefined(to_v)) {
            wkfFreeSlice(alloc, target_origin);
            target_origin = wkfToSlice(ctx, alloc, to_v);
        }
        JS_FreeValue(ctx, to_v);
        transfer_list = wkfGetStrProp(ctx, arg2, "transfer");
    } else {
        if (argc >= 3 && !jsIsUndefined(arg2)) {
            wkfFreeSlice(alloc, target_origin);
            target_origin = wkfToSlice(ctx, alloc, arg2);
        }
        if (argc >= 4) transfer_list = JS_DupValue(ctx, arg3);
    }
    defer JS_FreeValue(ctx, transfer_list);

    const receiver_origin = wkfGetWindowOrigin(ctx, global, alloc, target_win);
    defer wkfFreeSlice(alloc, receiver_origin);

    if (std.c.getenv("WPT_DEBUG_IFRAME") != null) {
        std.debug.print("[postMessage] target_origin='{s}' sender_origin='{s}' receiver_origin='{s}' stk_len={d}\n", .{ target_origin, sender_origin, receiver_origin, stk_len });
    }

    if (wkfEql(target_origin, "*")) {
        // allow any
    } else if (wkfEql(target_origin, "/")) {
        if (wkfEql(sender_origin, "null") || !wkfEql(receiver_origin, sender_origin)) return jsUndefined();
    } else {
        const url_ctor = wkfGetStrProp(ctx, global, "URL");
        defer JS_FreeValue(ctx, url_ctor);
        let parsed_orig = wkfOwnedSlice(alloc, "");
        defer wkfFreeSlice(alloc, parsed_orig);
        let parse_ok = false;
        if (JS_IsFunction(ctx, url_ctor)) {
            const tjs = jsNewString(ctx, target_origin);
            defer JS_FreeValue(ctx, tjs);
            let uargs: [1]JSValue = [tjs];
            const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, &uargs) };
            if (!jsIsException(uobj)) {
                parse_ok = true;
                wkfFreeSlice(alloc, parsed_orig);
                parsed_orig = wkfGetPropSlice(ctx, alloc, uobj, "origin");
                JS_FreeValue(ctx, uobj);
            } else {
                wkfClearExc(ctx);
            }
        }
        if (!parse_ok) {
            let msg_buf = OwnedBytes.init(alloc);
            msg_buf.appendFmt(
                "Failed to execute 'postMessage' on 'Window': Invalid target origin '{s}' in a call to 'postMessage'.",
                .{target_origin},
            ) catch {};
            const msg = if (msg_buf.length() > 0) msg_buf.asSlice() else "Invalid target origin.";
            return webidlThrowDOMException(ctx, msg, "SyntaxError");
        }
        if (parsed_orig.len == 0 || wkfEql(parsed_orig, "null") || !wkfEql(receiver_origin, parsed_orig)) {
            return jsUndefined();
        }
    }

    if (wkfIsWasmModule(ctx, global, message)) {
        const hdr_v = wkfGetStrProp(ctx, target_win, "_cspHdr");
        defer JS_FreeValue(ctx, hdr_v);
        if (hdr_v.tag == JS_TAG_STRING) {
            const hdr_s = wkfToSlice(ctx, alloc, hdr_v);
            defer wkfFreeSlice(alloc, hdr_s);
            if (hdr_s.len > 0 && !wkfContainsIgnoreCase(hdr_s, "unsafe-eval") && !wkfContainsIgnoreCase(hdr_s, "wasm-unsafe-eval")) {
                wkfDispatchWasmCspViolation(ctx, global, target_win, hdr_v);
                return jsUndefined();
            }
        }
    }

    const sc_fn = wkfGetStrProp(ctx, global, "__capsurf_structured_clone");
    defer JS_FreeValue(ctx, sc_fn);
    let cloned_data = JS_DupValue(ctx, message);
    let cloned_ports = JS_NewArray(ctx);
    if (JS_IsFunction(ctx, sc_fn)) {
        let sargs: [4]JSValue = [message, transfer_list, jsNull(), target_win];
        const cloned = unsafe { JS_Call(ctx, sc_fn, global, 4, &sargs) };
        if (jsIsException(cloned)) return cloned;
        if (wkfIsObj(cloned)) {
            JS_FreeValue(ctx, cloned_data);
            JS_FreeValue(ctx, cloned_ports);
            cloned_data = wkfGetStrProp(ctx, cloned, "data");
            cloned_ports = wkfGetStrProp(ctx, cloned, "ports");
        }
        JS_FreeValue(ctx, cloned);
    }
    defer JS_FreeValue(ctx, cloned_data);
    defer JS_FreeValue(ctx, cloned_ports);

    let is_error = false;
    const is_sc_val = wkfGetStrProp(ctx, target_win, "isSecureContext");
    if (is_sc_val.tag == JS_TAG_BOOL && !jsToBool(ctx, is_sc_val)) {
        if (wkfContainsCryptoKey(ctx, message, 0)) {
            is_error = true;
        }
    }
    JS_FreeValue(ctx, is_sc_val);

    let ddata: [6]JSValue = [
        JS_DupValue(ctx, target_win),
        JS_DupValue(ctx, sender_win),
        jsNewString(ctx, sender_origin),
        JS_DupValue(ctx, cloned_data),
        JS_DupValue(ctx, cloned_ports),
        jsBool(is_error),
    ];
    const deliver_fn = unsafe { JS_NewCFunctionData2(ctx, wkfDeliverMsgFn, "", 0, 0, 6, &ddata) };
    let di: usize = 0;
    while (di < 6) : (di += 1) JS_FreeValue(ctx, ddata[di]);
    defer JS_FreeValue(ctx, deliver_fn);

    const st_fn = wkfGetStrProp(ctx, global, "setTimeout");
    if (JS_IsFunction(ctx, st_fn)) {
        let targs: [2]JSValue = [deliver_fn, jsInt(0)];
        const r = unsafe { JS_Call(ctx, st_fn, global, 2, &targs) };
        if (jsIsException(r)) wkfClearExc(ctx);
        else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, st_fn);
        return jsUndefined();
    }
    JS_FreeValue(ctx, st_fn);

    const prom_ctor = wkfGetStrProp(ctx, global, "Promise");
    defer JS_FreeValue(ctx, prom_ctor);
    if (wkfIsObj(prom_ctor)) {
        const resolved = wkfCallMethod0(ctx, prom_ctor, "resolve");
        defer JS_FreeValue(ctx, resolved);
        const r = wkfCallMethod1(ctx, resolved, "then", deliver_fn);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wkfWindowPostMessageFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'postMessage' on 'Window': 1 argument required, but only 0 present.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let target = jsUndefined();
    if (wkfIsObj(this_val)) {
        const de = wkfGetStrProp(ctx, this_val, "dispatchEvent");
        if (JS_IsFunction(ctx, de)) target = JS_DupValue(ctx, this_val);
        JS_FreeValue(ctx, de);
    }
    if (!wkfIsObj(target)) {
        target = wkfGetStrProp(ctx, global, "window");
        if (!wkfIsObj(target)) {
            JS_FreeValue(ctx, target);
            target = JS_DupValue(ctx, global);
        }
    }
    defer JS_FreeValue(ctx, target);

    if (argc >= 3) {
        let args: [4]JSValue = [target, unsafe { argv[0] }, unsafe { argv[1] }, unsafe { argv[2] }];
        return wkfDispatchPostMessageFn(ctx, global, 4, &args);
    }
    if (argc >= 2) {
        let args: [3]JSValue = [target, unsafe { argv[0] }, unsafe { argv[1] }];
        return wkfDispatchPostMessageFn(ctx, global, 3, &args);
    }
    let args: [2]JSValue = [target, unsafe { argv[0] }];
    return wkfDispatchPostMessageFn(ctx, global, 2, &args);
}

fn wkfCollectEvalFrames(ctx: *JSContext, alloc: std.mem.Allocator, doc: JSValue, out: *ManagedVec<JSValue>) {
    if (!wkfIsObj(doc)) return;
    const sel = jsNewString(ctx, "iframe, frame");
    defer JS_FreeValue(ctx, sel);
    const list = wkfCallMethod1(ctx, doc, "querySelectorAll", sel);
    defer JS_FreeValue(ctx, list);
    const len = wkfGetArrayLen(ctx, list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const f = JS_GetPropertyUint32(ctx, list, i);
        if (wkfIsObj(f)) {
            out.push(JS_DupValue(ctx, f)) catch {};
            let cd = wkfGetStrProp(ctx, f, "_contentDocument");
            if (!wkfIsObj(cd)) {
                JS_FreeValue(ctx, cd);
                const cw = wkfGetStrProp(ctx, f, "_contentWindow");
                cd = wkfGetStrProp(ctx, cw, "document");
                JS_FreeValue(ctx, cw);
            }
            if (!wkfIsObj(cd)) {
                JS_FreeValue(ctx, cd);
                cd = wkfGetStrProp(ctx, f, "contentDocument");
            }
            if (wkfIsObj(cd)) wkfCollectEvalFrames(ctx, alloc, cd, out);
            JS_FreeValue(ctx, cd);
        }
        JS_FreeValue(ctx, f);
    }
}

fn wkfCompileIframeFn(ctx: *JSContext, fn_ctor: JSValue, body: []const u8): JSValue {
    if (!JS_IsFunction(ctx, fn_ctor)) return jsUndefined();
    let args: [18]JSValue = [
        jsNewString(ctx, "window"),
        jsNewString(ctx, "document"),
        jsNewString(ctx, "location"),
        jsNewString(ctx, "fetch"),
        jsNewString(ctx, "self"),
        jsNewString(ctx, "globalThis"),
        jsNewString(ctx, "addEventListener"),
        jsNewString(ctx, "removeEventListener"),
        jsNewString(ctx, "postMessage"),
        jsNewString(ctx, "innerWidth"),
        jsNewString(ctx, "innerHeight"),
        jsNewString(ctx, "outerWidth"),
        jsNewString(ctx, "outerHeight"),
        jsNewString(ctx, "parent"),
        jsNewString(ctx, "top"),
        jsNewString(ctx, "frames"),
        jsNewString(ctx, "frameElement"),
        jsNewString(ctx, body),
    ];
    defer {
        let i: usize = 0;
        while (i < 18) : (i += 1) JS_FreeValue(ctx, args[i]);
    }
    return unsafe { JS_CallConstructor(ctx, fn_ctor, 18, &args) };
}

fn wkfBindMethod(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    const m = wkfGetStrProp(ctx, obj, name);
    if (!JS_IsFunction(ctx, m)) return m;
    const bound = wkfCallMethod1(ctx, m, "bind", obj);
    JS_FreeValue(ctx, m);
    return bound;
}

@c fn wkfEvalInIframeFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.page_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const expr = if (argc > 0) wkfToSlice(ctx, alloc, unsafe { argv[0] }) else wkfOwnedSlice(alloc, "");
    defer wkfFreeSlice(alloc, expr);
    const has_idx = argc > 1 && wkfIsNum(unsafe { argv[1] });
    const iframe_idx = if (has_idx) wkfToI32(ctx, unsafe { argv[1] }, -1) else -1;
    const iframe_fid = if (argc > 2 && unsafe { argv[2] }.tag == JS_TAG_STRING)
        wkfToSlice(ctx, alloc, unsafe { argv[2] })
    else
        wkfOwnedSlice(alloc, "");
    defer wkfFreeSlice(alloc, iframe_fid);

    const doc = wkfGetDoc(ctx, global);
    defer JS_FreeValue(ctx, doc);

    let frames = ManagedVec<JSValue>.init(alloc);
    defer {
        for (f of frames.items) JS_FreeValue(ctx, f);
        frames.deinit();
    }
    wkfCollectEvalFrames(ctx, alloc, doc, &frames);

    let matched = jsNull();
    if (iframe_fid.len > 0) {
        for (f of frames.items) {
            const fid1 = wkfGetPropSlice(ctx, alloc, f, "_capsurf_frame_id");
            const eq1 = wkfEql(fid1, iframe_fid);
            wkfFreeSlice(alloc, fid1);
            if (eq1) {
                matched = JS_DupValue(ctx, f);
                break;
            }
            const cw = wkfGetStrProp(ctx, f, "_contentWindow");
            const fid2 = wkfGetPropSlice(ctx, alloc, cw, "__capsurf_frame_id");
            JS_FreeValue(ctx, cw);
            const eq2 = wkfEql(fid2, iframe_fid);
            wkfFreeSlice(alloc, fid2);
            if (eq2) {
                matched = JS_DupValue(ctx, f);
                break;
            }
        }
    }

    let iframe_el = matched;
    if (!wkfIsObj(iframe_el)) {
        if (has_idx && iframe_idx >= 0 && @as(usize, @intCast(iframe_idx)) < frames.items.len) {
            iframe_el = JS_DupValue(ctx, frames.items[@as(usize, @intCast(iframe_idx))]);
        } else if (frames.items.len > 0) {
            iframe_el = JS_DupValue(ctx, frames.items[0]);
        } else {
            const q = jsNewString(ctx, "iframe, frame");
            iframe_el = wkfCallMethod1(ctx, doc, "querySelector", q);
            JS_FreeValue(ctx, q);
        }
    }
    defer JS_FreeValue(ctx, iframe_el);

    let win = wkfGetStrProp(ctx, iframe_el, "contentWindow");
    if (!wkfIsObj(win)) {
        JS_FreeValue(ctx, win);
        win = wkfGetStrProp(ctx, global, "window");
        if (!wkfIsObj(win)) {
            JS_FreeValue(ctx, win);
            win = JS_DupValue(ctx, global);
        }
    }
    defer JS_FreeValue(ctx, win);

    const fn_ctor = wkfGetStrProp(ctx, global, "Function");
    defer JS_FreeValue(ctx, fn_ctor);

    let compiled = jsUndefined();
    let b1_buf = OwnedBytes.init(alloc);
    b1_buf.appendFmt("return (\n{s}\n);", .{expr}) catch {};
    compiled = wkfCompileIframeFn(ctx, fn_ctor, b1_buf.asSlice());
    if (jsIsException(compiled)) {
        wkfClearExc(ctx);
        let end_trim = expr.len;
        while (end_trim > 0 && (expr[end_trim - 1] == ' ' || expr[end_trim - 1] == '\t' || expr[end_trim - 1] == '\r' || expr[end_trim - 1] == '\n' || expr[end_trim - 1] == ';')) : (end_trim -= 1) {}
        const trimmed = expr[0..end_trim];
        if (trimmed.len > 0) {
            let b2_buf = OwnedBytes.init(alloc);
            b2_buf.appendFmt("return (\n{s}\n);", .{trimmed}) catch {};
            compiled = wkfCompileIframeFn(ctx, fn_ctor, b2_buf.asSlice());
            if (jsIsException(compiled)) {
                wkfClearExc(ctx);
                if (semi := std.mem.lastIndexOfScalar(u8, trimmed, ';')) {
                    const prefix = trimmed[0..(semi + 1)];
                    const last = wkfTrimAscii(trimmed[(semi + 1)..]);
                    if (last.len > 0) {
                        let b3_buf = OwnedBytes.init(alloc);
                        b3_buf.appendFmt("{s}\nreturn (\n{s}\n);", .{ prefix, last }) catch {};
                        compiled = wkfCompileIframeFn(ctx, fn_ctor, b3_buf.asSlice());
                        if (jsIsException(compiled)) wkfClearExc(ctx);
                    }
                }
            }
        }
        if (jsIsException(compiled) || !JS_IsFunction(ctx, compiled)) {
            compiled = wkfCompileIframeFn(ctx, fn_ctor, expr);
            if (jsIsException(compiled)) return compiled;
        }
    }
    defer JS_FreeValue(ctx, compiled);

    let call_args: [17]JSValue = [
        JS_DupValue(ctx, win),
        wkfGetStrProp(ctx, win, "document"),
        wkfGetStrProp(ctx, win, "location"),
        wkfGetStrProp(ctx, win, "fetch"),
        JS_DupValue(ctx, win),
        JS_DupValue(ctx, win),
        wkfBindMethod(ctx, win, "addEventListener"),
        wkfBindMethod(ctx, win, "removeEventListener"),
        wkfBindMethod(ctx, win, "postMessage"),
        wkfGetStrProp(ctx, win, "innerWidth"),
        wkfGetStrProp(ctx, win, "innerHeight"),
        wkfGetStrProp(ctx, win, "outerWidth"),
        wkfGetStrProp(ctx, win, "outerHeight"),
        wkfGetStrProp(ctx, win, "parent"),
        wkfGetStrProp(ctx, win, "top"),
        wkfGetStrProp(ctx, win, "frames"),
        wkfGetStrProp(ctx, win, "frameElement"),
    ];
    defer {
        let ai: usize = 0;
        while (ai < 17) : (ai += 1) JS_FreeValue(ctx, call_args[ai]);
    }

    const stk = wkfGetActiveWindowStack(ctx, global);
    defer JS_FreeValue(ctx, stk);
    const pr = wkfCallMethod1(ctx, stk, "push", win);
    JS_FreeValue(ctx, pr);
    const res = unsafe { JS_Call(ctx, compiled, win, 17, &call_args) };
    const pop_r = wkfCallMethod0(ctx, stk, "pop");
    JS_FreeValue(ctx, pop_r);
    return res;
}

// ============================================================================
// Pointer, Mouse, Wheel, Touch Event Dispatch & elementFromPoint wrapper
// ============================================================================

fn wkfMouseButtonToNum(ctx: *JSContext, btn: JSValue): i32 {
    if (wkfIsNum(btn)) return wkfToI32(ctx, btn, 0);
    const alloc = std.heap.page_allocator;
    const s = wkfToSlice(ctx, alloc, btn);
    defer wkfFreeSlice(alloc, s);
    if (wkfEql(s, "middle")) return 1;
    if (wkfEql(s, "right")) return 2;
    return 0;
}

fn wkfMouseButtonToMask(ctx: *JSContext, btn: JSValue): i32 {
    if (wkfIsNum(btn)) {
        const n = wkfToI32(ctx, btn, -1);
        if (n == 0) return 1;
        if (n == 2) return 2;
        if (n == 1) return 4;
        if (n == 3) return 8;
        if (n == 4) return 16;
        return 0;
    }
    const alloc = std.heap.page_allocator;
    const s = wkfToSlice(ctx, alloc, btn);
    defer wkfFreeSlice(alloc, s);
    if (wkfEql(s, "left")) return 1;
    if (wkfEql(s, "right")) return 2;
    if (wkfEql(s, "middle")) return 4;
    if (wkfEql(s, "back")) return 8;
    if (wkfEql(s, "forward")) return 16;
    return 0;
}

fn wkfFindFocusableAncestor(ctx: *JSContext, el: JSValue): JSValue {
    const alloc = std.heap.page_allocator;
    let cur = JS_DupValue(ctx, el);
    while (wkfIsObj(cur) && wkfGetNodeType(ctx, cur) == 1) {
        const tag = wkfGetTagLower(ctx, alloc, cur);
        const disabled = wkfGetPropBool(ctx, cur, "disabled") || wkfHasAttribute(ctx, cur, "disabled");
        if (!disabled) {
            if (wkfEql(tag, "button") || wkfEql(tag, "input") || wkfEql(tag, "textarea") || wkfEql(tag, "select")) {
                wkfFreeSlice(alloc, tag);
                return cur;
            }
            if (wkfEql(tag, "a") && wkfHasAttribute(ctx, cur, "href")) {
                wkfFreeSlice(alloc, tag);
                return cur;
            }
            if (wkfHasAttribute(ctx, cur, "tabindex") || wkfGetPropBool(ctx, cur, "isContentEditable")) {
                wkfFreeSlice(alloc, tag);
                return cur;
            }
        }
        wkfFreeSlice(alloc, tag);
        let nxt = wkfGetStrProp(ctx, cur, "parentElement");
        if (!wkfIsObj(nxt)) {
            JS_FreeValue(ctx, nxt);
            nxt = wkfGetStrProp(ctx, cur, "parentNode");
        }
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

fn wkfHasPseudoElementRules(ctx: *JSContext, global: JSValue): bool {
    const ep = wkfGetPropF64(ctx, global, "__capsurf_domMutationEpoch", 0.0);
    if (wkf_pseudo_epoch == ep) return wkf_pseudo_has_rules;
    wkf_pseudo_epoch = ep;
    wkf_pseudo_has_rules = false;

    const alloc = std.heap.page_allocator;
    const doc = wkfGetDoc(ctx, global);
    defer JS_FreeValue(ctx, doc);
    if (wkfIsObj(doc)) {
        const q = jsNewString(ctx, "style");
        const st_els = wkfCallMethod1(ctx, doc, "querySelectorAll", q);
        JS_FreeValue(ctx, q);
        if (wkfIsObj(st_els)) {
            const slen = wkfGetArrayLen(ctx, st_els);
            let i: u32 = 0;
            while (i < slen) : (i += 1) {
                const st = JS_GetPropertyUint32(ctx, st_els, i);
                const txt = wkfGetPropSlice(ctx, alloc, st, "textContent");
                JS_FreeValue(ctx, st);
                const has = wkfContains(txt, ":before") || wkfContains(txt, ":after");
                wkfFreeSlice(alloc, txt);
                if (has) {
                    wkf_pseudo_has_rules = true;
                    JS_FreeValue(ctx, st_els);
                    return true;
                }
            }
        }
        JS_FreeValue(ctx, st_els);

        const sheets = wkfGetStrProp(ctx, doc, "styleSheets");
        defer JS_FreeValue(ctx, sheets);
        const sh_len = wkfGetArrayLen(ctx, sheets);
        let si: u32 = 0;
        while (si < sh_len) : (si += 1) {
            const sh = JS_GetPropertyUint32(ctx, sheets, si);
            if (wkfIsObj(sh)) {
                const ct = wkfGetPropSlice(ctx, alloc, sh, "_cssText");
                const has_ct = wkfContains(ct, ":before") || wkfContains(ct, ":after");
                wkfFreeSlice(alloc, ct);
                if (has_ct) {
                    wkf_pseudo_has_rules = true;
                    JS_FreeValue(ctx, sh);
                    return true;
                }
                const rules = wkfGetStrProp(ctx, sh, "cssRules");
                const rlen = wkfGetArrayLen(ctx, rules);
                let ri: u32 = 0;
                while (ri < rlen) : (ri += 1) {
                    const rule = JS_GetPropertyUint32(ctx, rules, ri);
                    const sel_txt = wkfGetPropSlice(ctx, alloc, rule, "selectorText");
                    JS_FreeValue(ctx, rule);
                    const has_r = wkfContains(sel_txt, ":before") || wkfContains(sel_txt, ":after");
                    wkfFreeSlice(alloc, sel_txt);
                    if (has_r) {
                        wkf_pseudo_has_rules = true;
                        JS_FreeValue(ctx, rules);
                        JS_FreeValue(ctx, sh);
                        return true;
                    }
                }
                JS_FreeValue(ctx, rules);
            }
            JS_FreeValue(ctx, sh);
        }
    }
    return wkf_pseudo_has_rules;
}

fn wkfParseCssFloat(ctx: *JSContext, alloc: std.mem.Allocator, cs: JSValue, prop: [*:0]const u8): f64? {
    const s = wkfGetPropSlice(ctx, alloc, cs, prop);
    defer wkfFreeSlice(alloc, s);
    if (s.len == 0) return null;
    let end: usize = 0;
    if (s[0] == '-' || s[0] == '+') end = 1;
    let seen_dot = false;
    let has_digit = false;
    while (end < s.len) : (end += 1) {
        const ch = s[end];
        if (ch >= '0' && ch <= '9') {
            has_digit = true;
        } else if (ch == '.' && !seen_dot) {
            seen_dot = true;
        } else {
            break;
        }
    }
    if (!has_digit) return null;
    const v = std.fmt.parseFloat(f64, s[0..end]) catch return null;
    if (std.math.isNan(v)) return null;
    return v;
}

fn wkfResolvePseudoHit(ctx: *JSContext, global: JSValue, hit: JSValue, x: f64, y: f64): JSValue {
    if (!wkfHasPseudoElementRules(ctx, global) || !wkfIsObj(hit)) return JS_DupValue(ctx, hit);
    const q = jsNewString(ctx, "*");
    const desc = wkfCallMethod1(ctx, hit, "querySelectorAll", q);
    JS_FreeValue(ctx, q);
    defer JS_FreeValue(ctx, desc);
    if (!wkfIsObj(desc)) return JS_DupValue(ctx, hit);

    const hr = wkfCallMethod0(ctx, hit, "getBoundingClientRect");
    defer JS_FreeValue(ctx, hr);
    const hr_l = wkfGetPropF64(ctx, hr, "left", 0.0);
    const hr_t = wkfGetPropF64(ctx, hr, "top", 0.0);
    const hr_r = wkfGetPropF64(ctx, hr, "right", 0.0);
    const hr_b = wkfGetPropF64(ctx, hr, "bottom", 0.0);

    const alloc = std.heap.page_allocator;
    const dlen = wkfGetArrayLen(ctx, desc);
    let di: i32 = @as(i32, @intCast(dlen)) - 1;
    while (di >= 0) : (di -= 1) {
        const el = JS_GetPropertyUint32(ctx, desc, @as(u32, @intCast(di)));
        if (wkfIsObj(el) && wkfGetNodeType(ctx, el) == 1) {
            let pi: usize = 0;
            while (pi < 2) : (pi += 1) {
                const pseudo: []const u8 = if (pi == 0) "::after" else "::before";
                const pcs = wkfGetComputedStyle(ctx, global, el, pseudo);
                if (wkfIsObj(pcs)) {
                    const content = wkfGetPropSlice(ctx, alloc, pcs, "content");
                    const ok_c = content.len > 0 && !wkfEql(content, "none") && !wkfEql(content, "normal");
                    wkfFreeSlice(alloc, content);
                    if (ok_c) {
                        const disp = wkfGetPropSlice(ctx, alloc, pcs, "display");
                        const vis = wkfGetPropSlice(ctx, alloc, pcs, "visibility");
                        const pe = wkfGetPropSlice(ctx, alloc, pcs, "pointerEvents");
                        const hidden = wkfEql(disp, "none") || wkfEql(vis, "hidden") || wkfEql(pe, "none");
                        wkfFreeSlice(alloc, disp);
                        wkfFreeSlice(alloc, vis);
                        wkfFreeSlice(alloc, pe);
                        if (!hidden) {
                            const pos = wkfGetPropSlice(ctx, alloc, pcs, "position");
                            const is_abs = wkfEql(pos, "absolute");
                            const is_fix = wkfEql(pos, "fixed");
                            wkfFreeSlice(alloc, pos);
                            if (is_abs || is_fix) {
                                const has_cb = is_fix || wkfIsObj(hr);
                                if (has_cb) {
                                    const cb_l: f64 = if (is_fix) 0.0 else hr_l;
                                    const cb_t: f64 = if (is_fix) 0.0 else hr_t;
                                    const cb_r: f64 = if (is_fix) wkfGetPropF64(ctx, global, "innerWidth", 1280.0) else hr_r;
                                    const cb_b: f64 = if (is_fix) wkfGetPropF64(ctx, global, "innerHeight", 720.0) else hr_b;
                                    let pL = cb_l;
                                    if (lv := wkfParseCssFloat(ctx, alloc, pcs, "left")) pL = cb_l + lv;
                                    let pT = cb_t;
                                    if (tv := wkfParseCssFloat(ctx, alloc, pcs, "top")) pT = cb_t + tv;
                                    let pR = cb_r;
                                    if (rv := wkfParseCssFloat(ctx, alloc, pcs, "right")) pR = cb_r - rv;
                                    let pB = cb_b;
                                    if (bv := wkfParseCssFloat(ctx, alloc, pcs, "bottom")) pB = cb_b - bv;
                                    if (x >= pL && x <= pR && y >= pT && y <= pB) {
                                        JS_FreeValue(ctx, pcs);
                                        return el;
                                    }
                                }
                            }
                        }
                    }
                }
                JS_FreeValue(ctx, pcs);
            }
        }
        JS_FreeValue(ctx, el);
    }
    return JS_DupValue(ctx, hit);
}

fn wkfRectContains(ctx: *JSContext, r: JSValue, x: f64, y: f64): bool {
    if (!wkfIsObj(r)) return false;
    const w = wkfGetPropF64(ctx, r, "width", 0.0);
    const h = wkfGetPropF64(ctx, r, "height", 0.0);
    if (w <= 0.0 || h <= 0.0) return false;
    const left = wkfGetPropF64(ctx, r, "left", 0.0);
    const right = wkfGetPropF64(ctx, r, "right", left + w);
    const top = wkfGetPropF64(ctx, r, "top", 0.0);
    const bottom = wkfGetPropF64(ctx, r, "bottom", top + h);
    return x >= left && x <= right && y >= top && y <= bottom;
}

fn wkfIsStr(v: JSValue): bool {
    return v.tag == JS_TAG_STRING;
}

fn wkfIsSvgNumDelim(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',';
}

fn wkfParseNextNum(s: []const u8, pos: *usize): f64? {
    while (pos.* < s.len && wkfIsSvgNumDelim(s[pos.*])) : (pos.* += 1) {}
    if (pos.* >= s.len) return null;
    const start = pos.*;
    if (s[pos.*] == '+' || s[pos.*] == '-') pos.* += 1;
    let has_digit = false;
    while (pos.* < s.len && s[pos.*] >= '0' && s[pos.*] <= '9') : (pos.* += 1) {
        has_digit = true;
    }
    if (pos.* < s.len && s[pos.*] == '.') {
        pos.* += 1;
        while (pos.* < s.len && s[pos.*] >= '0' && s[pos.*] <= '9') : (pos.* += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return null;
    if (pos.* < s.len && (s[pos.*] == 'e' || s[pos.*] == 'E')) {
        const esave = pos.*;
        pos.* += 1;
        if (pos.* < s.len && (s[pos.*] == '+' || s[pos.*] == '-')) pos.* += 1;
        let has_exp = false;
        while (pos.* < s.len && s[pos.*] >= '0' && s[pos.*] <= '9') : (pos.* += 1) {
            has_exp = true;
        }
        if (!has_exp) pos.* = esave;
    }
    return std.fmt.parseFloat(f64, s[start..pos.*]) catch null;
}

fn wkfParsePxVal(s: []const u8, default_v: f64): f64 {
    let p: usize = 0;
    return wkfParseNextNum(s, &p) ?? default_v;
}

fn wkfExtractUrlHashId(s: []const u8): ([]const u8)? {
    const idx = std.mem.indexOf(u8, s, "url(") ?? return null;
    let rest = wkfTrimAscii(s[idx + 4..]);
    if (rest.len == 0) return null;
    if (rest[0] == '"' || rest[0] == '\'') rest = rest[1..];
    if (rest.len == 0 || rest[0] != '#') return null;
    rest = rest[1..];
    let end: usize = 0;
    while (end < rest.len && rest[end] != ')' && rest[end] != '"' && rest[end] != '\'' && !wkfIsSvgNumDelim(rest[end])) : (end += 1) {}
    if (end == 0) return null;
    return rest[0..end];
}

fn wkfPointInPolyPts(px: f64, py: f64, pts: []const f64, evenodd: bool): bool {
    const cnt = pts.len / 2;
    if (cnt < 3) return false;
    if (evenodd) {
        let inside = false;
        let i: usize = 0;
        let j: usize = cnt - 1;
        while (i < cnt) : (i += 1) {
            const xi = pts[i * 2];
            const yi = pts[i * 2 + 1];
            const xj = pts[j * 2];
            const yj = pts[j * 2 + 1];
            if ((yi > py) != (yj > py)) {
                const ix = xj + (py - yj) * (xi - xj) / (yi - yj);
                if (px < ix) inside = !inside;
            }
            j = i;
        }
        return inside;
    }
    let winding: i32 = 0;
    let i: usize = 0;
    let j: usize = cnt - 1;
    while (i < cnt) : (i += 1) {
        const xj = pts[j * 2];
        const yj = pts[j * 2 + 1];
        const xi = pts[i * 2];
        const yi = pts[i * 2 + 1];
        if (yj <= py) {
            if (yi > py && (xi - xj) * (py - yj) - (px - xj) * (yi - yj) > 0.0) winding += 1;
        } else {
            if (yi <= py && (xi - xj) * (py - yj) - (px - xj) * (yi - yj) < 0.0) winding -= 1;
        }
        j = i;
    }
    return winding != 0;
}

fn wkfInvertClipTransform(lx: *f64, ly: *f64, xf: []const u8) {
    if (si := std.mem.indexOf(u8, xf, "scale(")) {
        let p: usize = si + 6;
        const sx = wkfParseNextNum(xf, &p) ?? 1.0;
        const sy = wkfParseNextNum(xf, &p) ?? sx;
        if (sx != 0.0) lx.* = lx.* / sx;
        if (sy != 0.0) ly.* = ly.* / sy;
    } else if (ti := std.mem.indexOf(u8, xf, "translate(")) {
        let p: usize = ti + 10;
        const tx = wkfParseNextNum(xf, &p) ?? 0.0;
        const ty = wkfParseNextNum(xf, &p) ?? 0.0;
        lx.* = lx.* - tx;
        ly.* = ly.* - ty;
    }
}

fn wkfPointInSvgClipPathEl(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    doc: JSValue,
    clip_el: JSValue,
    el_l: f64,
    el_t: f64,
    el_w: f64,
    el_h: f64,
    px: f64,
    py: f64,
    depth: i32,
): bool {
    if (depth > 8 || !wkfIsObj(clip_el)) return true;

    const nested_attr = wkfGetAttribute(ctx, clip_el, "clip-path");
    defer JS_FreeValue(ctx, nested_attr);
    if (wkfIsObj(nested_attr) || wkfIsStr(nested_attr)) {
        const ns = wkfToSlice(ctx, alloc, nested_attr);
        defer wkfFreeSlice(alloc, ns);
        if (nid := wkfExtractUrlHashId(ns)) {
            const nid_js = jsNewString(ctx, nid);
            const nested_el = wkfCallMethod1(ctx, doc, "getElementById", nid_js);
            JS_FreeValue(ctx, nid_js);
            defer JS_FreeValue(ctx, nested_el);
            if (wkfIsObj(nested_el)) {
                if (!wkfPointInSvgClipPathEl(ctx, alloc, doc, nested_el, el_l, el_t, el_w, el_h, px, py, depth + 1)) {
                    return false;
                }
            }
        }
    }

    const units_v = wkfGetAttribute(ctx, clip_el, "clipPathUnits");
    defer JS_FreeValue(ctx, units_v);
    let is_obb = false;
    if (wkfIsStr(units_v)) {
        const us = wkfToSlice(ctx, alloc, units_v);
        defer wkfFreeSlice(alloc, us);
        is_obb = wkfEql(wkfTrimAscii(us), "objectBoundingBox");
    }

    let lx = px - el_l;
    let ly = py - el_t;
    if (is_obb) {
        if (el_w <= 0.0 || el_h <= 0.0) return false;
        lx = lx / el_w;
        ly = ly / el_h;
    }

    const xf_v = wkfGetAttribute(ctx, clip_el, "transform");
    defer JS_FreeValue(ctx, xf_v);
    if (wkfIsStr(xf_v)) {
        const xfs = wkfToSlice(ctx, alloc, xf_v);
        defer wkfFreeSlice(alloc, xfs);
        wkfInvertClipTransform(&lx, &ly, xfs);
    }

    const kids = wkfGetStrProp(ctx, clip_el, "children");
    defer JS_FreeValue(ctx, kids);
    if (!wkfIsObj(kids)) return false;
    const klen = wkfGetArrayLen(ctx, kids);
    if (klen == 0) return false;

    let ki: u32 = 0;
    while (ki < klen) : (ki += 1) {
        const kd = JS_GetPropertyUint32(ctx, kids, ki);
        defer JS_FreeValue(ctx, kd);
        if (!wkfIsObj(kd) || wkfGetNodeType(ctx, kd) != 1) continue;
        const tag = wkfGetTagLower(ctx, alloc, kd);
        defer wkfFreeSlice(alloc, tag);

        if (wkfEql(tag, "polygon")) {
            const pv = wkfGetAttribute(ctx, kd, "points");
            defer JS_FreeValue(ctx, pv);
            if (!wkfIsStr(pv)) continue;
            const ps = wkfToSlice(ctx, alloc, pv);
            defer wkfFreeSlice(alloc, ps);
            let pts = ManagedVec<f64>.init(alloc);
            defer pts.deinit();
            let p: usize = 0;
            while (num := wkfParseNextNum(ps, &p)) {
                * = pts.push(num) catch break;
            }
            if (wkfPointInPolyPts(lx, ly, pts.items, false)) return true;
        } else if (wkfEql(tag, "circle")) {
            const cxv = wkfGetAttribute(ctx, kd, "cx");
            const cyv = wkfGetAttribute(ctx, kd, "cy");
            const rv = wkfGetAttribute(ctx, kd, "r");
            defer JS_FreeValue(ctx, cxv);
            defer JS_FreeValue(ctx, cyv);
            defer JS_FreeValue(ctx, rv);
            const cxs = if (wkfIsStr(cxv)) wkfToSlice(ctx, alloc, cxv) else "";
            const cys = if (wkfIsStr(cyv)) wkfToSlice(ctx, alloc, cyv) else "";
            const rs = if (wkfIsStr(rv)) wkfToSlice(ctx, alloc, rv) else "";
            defer if (cxs.len > 0) wkfFreeSlice(alloc, unsafe { @constCast(cxs) });
            defer if (cys.len > 0) wkfFreeSlice(alloc, unsafe { @constCast(cys) });
            defer if (rs.len > 0) wkfFreeSlice(alloc, unsafe { @constCast(rs) });
            const cx = wkfParsePxVal(cxs, 0.0);
            const cy = wkfParsePxVal(cys, 0.0);
            const rad = wkfParsePxVal(rs, 0.0);
            const dx = lx - cx;
            const dy = ly - cy;
            if (rad > 0.0 && dx * dx + dy * dy <= rad * rad) return true;
        } else if (wkfEql(tag, "rect")) {
            const xv = wkfGetAttribute(ctx, kd, "x");
            const yv = wkfGetAttribute(ctx, kd, "y");
            const wv = wkfGetAttribute(ctx, kd, "width");
            const hv = wkfGetAttribute(ctx, kd, "height");
            defer JS_FreeValue(ctx, xv);
            defer JS_FreeValue(ctx, yv);
            defer JS_FreeValue(ctx, wv);
            defer JS_FreeValue(ctx, hv);
            const xs = if (wkfIsStr(xv)) wkfToSlice(ctx, alloc, xv) else "";
            const ys = if (wkfIsStr(yv)) wkfToSlice(ctx, alloc, yv) else "";
            const ws = if (wkfIsStr(wv)) wkfToSlice(ctx, alloc, wv) else "";
            const hs = if (wkfIsStr(hv)) wkfToSlice(ctx, alloc, hv) else "";
            defer if (xs.len > 0) wkfFreeSlice(alloc, unsafe { @constCast(xs) });
            defer wkfFreeSlice(alloc, ys);
            defer wkfFreeSlice(alloc, ws);
            defer wkfFreeSlice(alloc, unsafe { @constCast(hs) });
            const rx = wkfParsePxVal(xs, 0.0);
            const ry = wkfParsePxVal(ys, 0.0);
            const rw = wkfParsePxVal(ws, 0.0);
            const rh = wkfParsePxVal(hs, 0.0);
            if (rw > 0.0 && rh > 0.0 && lx >= rx && lx <= rx + rw && ly >= ry && ly <= ry + rh) return true;
        }
    }
    return false;
}

fn wkfParseInsetBox(s: []const u8, t_out: *f64, r_out: *f64, b_out: *f64, l_out: *f64): bool {
    const idx = std.mem.indexOf(u8, s, "inset(") ?? return false;
    let p: usize = idx + 6;
    const end_rel = std.mem.indexOf(u8, s[p..], ")") ?? return false;
    const inner = s[p..p + end_rel];
    let vals: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    let n: usize = 0;
    let q: usize = 0;
    while (n < 4) {
        if (v := wkfParseNextNum(inner, &q)) {
            vals[n] = v;
            n += 1;
            while (q < inner.len && !wkfIsSvgNumDelim(inner[q])) : (q += 1) {}
        } else {
            break;
        }
    }
    if (n == 0) return false;
    if (n == 1) {
        t_out.* = vals[0];
        r_out.* = vals[0];
        b_out.* = vals[0];
        l_out.* = vals[0];
    } else if (n == 2) {
        t_out.* = vals[0];
        r_out.* = vals[1];
        b_out.* = vals[0];
        l_out.* = vals[1];
    } else if (n == 3) {
        t_out.* = vals[0];
        r_out.* = vals[1];
        b_out.* = vals[2];
        l_out.* = vals[1];
    } else {
        t_out.* = vals[0];
        r_out.* = vals[1];
        b_out.* = vals[2];
        l_out.* = vals[3];
    }
    return true;
}

fn wkfHitTestSvgGeometryChild(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global: JSValue,
    svg_el: JSValue,
    x: f64,
    y: f64,
): JSValue {
    const sr = wkfCallMethod0(ctx, svg_el, "getBoundingClientRect");
    defer JS_FreeValue(ctx, sr);
    if (!wkfIsObj(sr)) return jsNull();
    const sl = wkfGetPropF64(ctx, sr, "left", 0.0);
    const st = wkfGetPropF64(ctx, sr, "top", 0.0);
    const sw = wkfGetPropF64(ctx, sr, "width", 0.0);
    const sh = wkfGetPropF64(ctx, sr, "height", 0.0);
    if (sw <= 0.0 || sh <= 0.0) return jsNull();

    const q = jsNewString(ctx, "rect");
    const rects = wkfCallMethod1(ctx, svg_el, "querySelectorAll", q);
    JS_FreeValue(ctx, q);
    defer JS_FreeValue(ctx, rects);
    if (!wkfIsObj(rects)) return jsNull();
    const rlen = wkfGetArrayLen(ctx, rects);
    let ri: i32 = @as(i32, @intCast(rlen)) - 1;
    while (ri >= 0) : (ri -= 1) {
        const rect_el = JS_GetPropertyUint32(ctx, rects, @as(u32, @intCast(ri)));
        if (!wkfIsObj(rect_el)) {
            JS_FreeValue(ctx, rect_el);
            continue;
        }
        const cs = wkfGetComputedStyle(ctx, global, rect_el, null);
        defer JS_FreeValue(ctx, cs);
        const xv = wkfGetAttribute(ctx, rect_el, "x");
        const yv = wkfGetAttribute(ctx, rect_el, "y");
        defer JS_FreeValue(ctx, xv);
        defer JS_FreeValue(ctx, yv);
        const xs = if (wkfIsStr(xv)) wkfToSlice(ctx, alloc, xv) else "";
        const ys = if (wkfIsStr(yv)) wkfToSlice(ctx, alloc, yv) else "";
        defer if (xs.len > 0) wkfFreeSlice(alloc, unsafe { @constCast(xs) });
        defer if (ys.len > 0) wkfFreeSlice(alloc, unsafe { @constCast(ys) });
        const rx = sl + wkfParsePxVal(xs, 0.0);
        const ry = st + wkfParsePxVal(ys, 0.0);
        const ws = wkfGetPropSlice(ctx, alloc, cs, "width");
        const hs = wkfGetPropSlice(ctx, alloc, cs, "height");
        const sws = wkfGetPropSlice(ctx, alloc, cs, "strokeWidth");
        defer wkfFreeSlice(alloc, ws);
        defer wkfFreeSlice(alloc, unsafe { @constCast(hs) });
        defer wkfFreeSlice(alloc, sws);
        const rw = wkfParsePxVal(ws, 0.0);
        const rh = wkfParsePxVal(hs, 0.0);
        const stroke_w = wkfParsePxVal(sws, 0.0);
        const half_sw = stroke_w * 0.5;
        if (rw <= 0.0 && rh <= 0.0) {
            JS_FreeValue(ctx, rect_el);
            continue;
        }
        // Check clipped bounds from rect_el itself and ancestor <g> elements up to svg_el.
        let allowed = x >= rx - half_sw && x <= rx + rw + half_sw && y >= ry - half_sw && y <= ry + rh + half_sw;
        if (allowed) {
            let cur = JS_DupValue(ctx, rect_el);
            let depth: i32 = 0;
            while (wkfIsObj(cur) && !wkfSameObj(cur, svg_el) && depth < 16) : (depth += 1) {
                const ccs = wkfGetComputedStyle(ctx, global, cur, null);
                const cps = wkfGetPropSlice(ctx, alloc, ccs, "clipPath");
                JS_FreeValue(ctx, ccs);
                if (cps.len > 0 && !wkfEql(wkfTrimAscii(cps), "none")) {
                    let it: f64 = 0.0;
                    let ir: f64 = 0.0;
                    let ib: f64 = 0.0;
                    let il: f64 = 0.0;
                    if (wkfParseInsetBox(cps, &it, &ir, &ib, &il)) {
                        let bx = rx;
                        let by = ry;
                        let bw = rw;
                        let bh = rh;
                        if (wkfContains(cps, "stroke-box")) {
                            bx = rx - half_sw;
                            by = ry - half_sw;
                            bw = rw + stroke_w;
                            bh = rh + stroke_w;
                        } else if (wkfContains(cps, "view-box")) {
                            bx = sl;
                            by = st;
                            bw = sw;
                            bh = sh;
                        }
                        if (x < bx + il || x > bx + bw - ir || y < by + it || y > by + bh - ib) {
                            allowed = false;
                        }
                    }
                }
                wkfFreeSlice(alloc, cps);
                if (!allowed) break;
                const pe = wkfGetStrProp(ctx, cur, "parentElement");
                JS_FreeValue(ctx, cur);
                cur = pe;
            }
            JS_FreeValue(ctx, cur);
        }
        if (allowed) return rect_el;
        JS_FreeValue(ctx, rect_el);
    }
    return jsNull();
}

fn wkfHitTestTransformTree(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global: JSValue,
    el: JSValue,
    x: f64,
    y: f64,
    in_transform: bool,
    stop_el: JSValue,
    stop_hit: *bool,
    depth: u32,
): JSValue {
    if (depth > 64 || !wkfIsObj(el) || wkfGetNodeType(ctx, el) != 1 || stop_hit.*) return jsNull();
    if (wkfGetPropBool(ctx, el, "hidden") || wkfHasAttribute(ctx, el, "hidden")) return jsNull();

    let has_tf = false;
    const st = wkfGetStrProp(ctx, el, "style");
    if (wkfIsObj(st)) {
        const disp = wkfGetPropSlice(ctx, alloc, st, "display");
        const is_none = wkfEql(disp, "none");
        wkfFreeSlice(alloc, disp);
        if (is_none) {
            JS_FreeValue(ctx, st);
            return jsNull();
        }
        const tf = wkfGetPropSlice(ctx, alloc, st, "transform");
        const tf_t = wkfTrimAscii(tf);
        has_tf = tf_t.len > 0 && !wkfEql(tf_t, "none");
        wkfFreeSlice(alloc, tf);
    }
    JS_FreeValue(ctx, st);

    const sub_tf = in_transform || has_tf;
    const kids = wkfGetStrProp(ctx, el, "children");
    if (wkfIsObj(kids)) {
        const klen = wkfGetArrayLen(ctx, kids);
        let ki: i32 = @as(i32, @intCast(klen)) - 1;
        while (ki >= 0) : (ki -= 1) {
            const kd = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
            const khit = wkfHitTestTransformTree(ctx, alloc, global, kd, x, y, sub_tf, stop_el, stop_hit, depth + 1);
            JS_FreeValue(ctx, kd);
            if (wkfIsObj(khit)) {
                JS_FreeValue(ctx, kids);
                return khit;
            }
            JS_FreeValue(ctx, khit);
            if (stop_hit.*) break;
        }
    }
    JS_FreeValue(ctx, kids);
    if (stop_hit.*) return jsNull();

    if (wkfIsObj(stop_el) && wkfSameObj(el, stop_el)) {
        stop_hit.* = true;
        return jsNull();
    }

    if (sub_tf) {
        const r = wkfCallMethod0(ctx, el, "getBoundingClientRect");
        const inside = wkfRectContains(ctx, r, x, y);
        JS_FreeValue(ctx, r);
        if (inside) {
            let vis_ok = true;
            const cs = wkfGetComputedStyle(ctx, global, el, null);
            if (wkfIsObj(cs)) {
                const cdisp = wkfGetPropSlice(ctx, alloc, cs, "display");
                if (wkfEql(cdisp, "none")) vis_ok = false;
                wkfFreeSlice(alloc, cdisp);
                if (vis_ok) {
                    const cvis = wkfGetPropSlice(ctx, alloc, cs, "visibility");
                    if (wkfEql(cvis, "hidden") || wkfEql(cvis, "collapse")) vis_ok = false;
                    wkfFreeSlice(alloc, cvis);
                }
                if (vis_ok) {
                    const cpe = wkfGetPropSlice(ctx, alloc, cs, "pointerEvents");
                    if (wkfEql(cpe, "none")) vis_ok = false;
                    wkfFreeSlice(alloc, cpe);
                }
            }
            JS_FreeValue(ctx, cs);
            if (vis_ok) return JS_DupValue(ctx, el);
        }
    }
    return jsNull();
}

@c fn wkfElementFromPointWrapperFn(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_efp = unsafe { func_data[0] };
    const x = if (argc > 0) wkfToF64(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const y = if (argc > 1) wkfToF64(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let eargs: [2]JSValue = [jsFloat(x), jsFloat(y)];
    let hit = unsafe { JS_Call(ctx, orig_efp, this_val, argc, &eargs) };
    if (jsIsException(hit)) return hit;

    const doc_el = wkfGetStrProp(ctx, this_val, "documentElement");
    const body = wkfGetStrProp(ctx, this_val, "body");
    defer JS_FreeValue(ctx, doc_el);
    defer JS_FreeValue(ctx, body);

    const hit_is_root = !wkfIsObj(hit) || wkfSameObj(hit, doc_el) || wkfSameObj(hit, body);
    const tf_root = if (wkfIsObj(body)) body else doc_el;
    if (wkfIsObj(tf_root)) {
        const stop_el = if (hit_is_root) jsNull() else hit;
        let stop_hit = false;
        const tf_alloc = std.heap.page_allocator;
        const tf_hit = wkfHitTestTransformTree(ctx, tf_alloc, global, tf_root, x, y, false, stop_el, &stop_hit, 0);
        if (wkfIsObj(tf_hit)) {
            JS_FreeValue(ctx, hit);
            hit = tf_hit;
        } else {
            JS_FreeValue(ctx, tf_hit);
        }
    }

    if (!wkfIsObj(hit) || wkfSameObj(hit, doc_el) || wkfSameObj(hit, body)) {
        if (wkfIsObj(body)) {
            const bsr = wkfGetStrProp(ctx, body, "_shadowRoot");
            if (wkfIsObj(bsr)) {
                const br = wkfCallMethod0(ctx, body, "getBoundingClientRect");
                if (wkfIsObj(br)) {
                    const bl = wkfGetPropF64(ctx, br, "left", 0.0);
                    const brr = wkfGetPropF64(ctx, br, "right", 0.0);
                    const bt = wkfGetPropF64(ctx, br, "top", 0.0);
                    const bb = wkfGetPropF64(ctx, br, "bottom", 0.0);
                    if (x >= bl && x <= brr && y >= bt && y <= bb) {
                        JS_FreeValue(ctx, hit);
                        hit = JS_DupValue(ctx, body);
                    }
                }
                JS_FreeValue(ctx, br);
            }
            JS_FreeValue(ctx, bsr);
        }
        const scope = if (wkfIsObj(hit)) hit else if (wkfIsObj(body)) body else doc_el;
        if (wkfIsObj(scope)) {
            const q = jsNewString(ctx, "*");
            const hosts = wkfCallMethod1(ctx, scope, "querySelectorAll", q);
            JS_FreeValue(ctx, q);
            if (wkfIsObj(hosts)) {
                const hlen = wkfGetArrayLen(ctx, hosts);
                let hi: i32 = @as(i32, @intCast(hlen)) - 1;
                while (hi >= 0) : (hi -= 1) {
                    const h = JS_GetPropertyUint32(ctx, hosts, @as(u32, @intCast(hi)));
                    const hsr = wkfGetStrProp(ctx, h, "_shadowRoot");
                    if (wkfIsObj(hsr)) {
                        const hr = wkfCallMethod0(ctx, h, "getBoundingClientRect");
                        if (wkfRectContains(ctx, hr, x, y)) {
                            JS_FreeValue(ctx, hr);
                            JS_FreeValue(ctx, hsr);
                            JS_FreeValue(ctx, hit);
                            hit = h;
                            break;
                        }
                        JS_FreeValue(ctx, hr);
                    }
                    JS_FreeValue(ctx, hsr);
                    JS_FreeValue(ctx, h);
                }
            }
            JS_FreeValue(ctx, hosts);
        }
    }

    const hsr2 = wkfGetStrProp(ctx, hit, "_shadowRoot");
    if (wkfIsObj(hsr2)) {
        let kids = wkfGetStrProp(ctx, hit, "children");
        if (!wkfIsObj(kids)) {
            JS_FreeValue(ctx, kids);
            kids = wkfGetStrProp(ctx, hit, "_children");
        }
        const klen = wkfGetArrayLen(ctx, kids);
        let ki: i32 = @as(i32, @intCast(klen)) - 1;
        while (ki >= 0) : (ki -= 1) {
            const kd = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
            if (wkfIsObj(kd) && wkfGetNodeType(ctx, kd) == 1) {
                const aslot = wkfGetStrProp(ctx, kd, "assignedSlot");
                if (wkfIsObj(aslot) && !wkfHasAttribute(ctx, aslot, "inert")) {
                    const kr = wkfCallMethod0(ctx, kd, "getBoundingClientRect");
                    if (wkfRectContains(ctx, kr, x, y)) {
                        JS_FreeValue(ctx, kr);
                        JS_FreeValue(ctx, aslot);
                        JS_FreeValue(ctx, hit);
                        hit = kd;
                        break;
                    }
                    JS_FreeValue(ctx, kr);
                }
                JS_FreeValue(ctx, aslot);
            }
            JS_FreeValue(ctx, kd);
        }
        JS_FreeValue(ctx, kids);
    }
    JS_FreeValue(ctx, hsr2);

    const alloc = std.heap.page_allocator;
    let check = JS_DupValue(ctx, hit);
    let highest_non_inert = JS_DupValue(ctx, hit);
    while (wkfIsObj(check) && wkfGetNodeType(ctx, check) == 1) {
        const ns = wkfGetPropSlice(ctx, alloc, check, "namespaceURI");
        const is_html = ns.len == 0 || wkfEql(ns, "http://www.w3.org/1999/xhtml");
        wkfFreeSlice(alloc, ns);
        if (is_html && wkfHasAttribute(ctx, check, "inert")) {
            JS_FreeValue(ctx, highest_non_inert);
            let pe = wkfGetStrProp(ctx, check, "parentElement");
            if (!wkfIsObj(pe)) {
                JS_FreeValue(ctx, pe);
                pe = if (wkfIsObj(body)) JS_DupValue(ctx, body) else JS_DupValue(ctx, doc_el);
            }
            highest_non_inert = pe;
        }
        const aslot = wkfGetStrProp(ctx, check, "assignedSlot");
        if (wkfIsObj(aslot) && wkfHasAttribute(ctx, aslot, "inert")) {
            const rn = wkfCallMethod0(ctx, aslot, "getRootNode");
            let sh = wkfGetStrProp(ctx, rn, "host");
            JS_FreeValue(ctx, rn);
            if (!wkfIsObj(sh)) {
                JS_FreeValue(ctx, sh);
                sh = wkfGetStrProp(ctx, check, "parentElement");
            }
            if (!wkfIsObj(sh)) {
                JS_FreeValue(ctx, sh);
                sh = JS_DupValue(ctx, body);
            }
            JS_FreeValue(ctx, highest_non_inert);
            highest_non_inert = sh;
        }
        JS_FreeValue(ctx, aslot);

        let nxt = wkfGetStrProp(ctx, check, "parentElement");
        if (!wkfIsObj(nxt)) {
            JS_FreeValue(ctx, nxt);
            const pn = wkfGetStrProp(ctx, check, "parentNode");
            if (wkfIsObj(pn) && wkfGetNodeType(ctx, pn) == 11) {
                nxt = wkfGetStrProp(ctx, pn, "host");
            } else {
                nxt = jsNull();
            }
            JS_FreeValue(ctx, pn);
        }
        JS_FreeValue(ctx, check);
        check = nxt;
    }
    JS_FreeValue(ctx, check);
    JS_FreeValue(ctx, hit);
    hit = highest_non_inert;

    let rn_depth: i32 = 0;
    while (wkfIsObj(hit) && rn_depth < 32) : (rn_depth += 1) {
        const rn = wkfCallMethod0(ctx, hit, "getRootNode");
        if (wkfIsObj(rn) && wkfGetNodeType(ctx, rn) == 11) {
            const rhost = wkfGetStrProp(ctx, rn, "host");
            JS_FreeValue(ctx, rn);
            if (wkfIsObj(rhost)) {
                JS_FreeValue(ctx, hit);
                hit = rhost;
                continue;
            }
            JS_FreeValue(ctx, rhost);
        } else {
            JS_FreeValue(ctx, rn);
        }
        break;
    }

    // SVG clip-path: url(#...) hit-testing: if the hit element is clipped out, fall back to its parent.
    let cp_depth: i32 = 0;
    while (wkfIsObj(hit) && wkfGetNodeType(ctx, hit) == 1 && !wkfSameObj(hit, body) && !wkfSameObj(hit, doc_el) && cp_depth < 16) : (cp_depth += 1) {
        const hcs = wkfGetComputedStyle(ctx, global, hit, null);
        const hcps = wkfGetPropSlice(ctx, alloc, hcs, "clipPath");
        JS_FreeValue(ctx, hcs);
        let clipped_out = false;
        if (cid := wkfExtractUrlHashId(hcps)) {
            const cid_js = jsNewString(ctx, cid);
            const clip_el = wkfCallMethod1(ctx, this_val, "getElementById", cid_js);
            JS_FreeValue(ctx, cid_js);
            if (wkfIsObj(clip_el)) {
                const hr = wkfCallMethod0(ctx, hit, "getBoundingClientRect");
                const hl = wkfGetPropF64(ctx, hr, "left", 0.0);
                const ht = wkfGetPropF64(ctx, hr, "top", 0.0);
                const hw = wkfGetPropF64(ctx, hr, "width", 0.0);
                const hh = wkfGetPropF64(ctx, hr, "height", 0.0);
                JS_FreeValue(ctx, hr);
                if (!wkfPointInSvgClipPathEl(ctx, alloc, this_val, clip_el, hl, ht, hw, hh, x, y, 0)) {
                    clipped_out = true;
                }
            }
            JS_FreeValue(ctx, clip_el);
        }
        wkfFreeSlice(alloc, hcps);
        if (!clipped_out) break;
        let pe = wkfGetStrProp(ctx, hit, "parentElement");
        if (!wkfIsObj(pe)) {
            JS_FreeValue(ctx, pe);
            pe = if (wkfIsObj(body)) JS_DupValue(ctx, body) else JS_DupValue(ctx, doc_el);
        }
        JS_FreeValue(ctx, hit);
        hit = pe;
    }

    // SVG geometry-box hit-testing for <rect> children inside <svg>.
    if (wkfIsObj(hit) && wkfGetNodeType(ctx, hit) == 1) {
        const htag = wkfGetTagLower(ctx, alloc, hit);
        if (wkfEql(htag, "svg")) {
            const svg_child = wkfHitTestSvgGeometryChild(ctx, alloc, global, hit, x, y);
            if (wkfIsObj(svg_child)) {
                JS_FreeValue(ctx, hit);
                hit = svg_child;
            } else {
                JS_FreeValue(ctx, svg_child);
            }
        }
        wkfFreeSlice(alloc, htag);
    }

    const resolved = wkfResolvePseudoHit(ctx, global, hit, x, y);
    JS_FreeValue(ctx, hit);
    return resolved;
}

fn installElementFromPointWrapper(ctx: *JSContext, global: JSValue) {
    const doc_ctor = wkfGetStrProp(ctx, global, "Document");
    const doc_proto = wkfGetStrProp(ctx, doc_ctor, "prototype");
    defer JS_FreeValue(ctx, doc_ctor);
    defer JS_FreeValue(ctx, doc_proto);
    if (!wkfIsObj(doc_proto)) return;
    if (wkfGetPropBool(ctx, doc_proto, "_capsurfPseudoWrapped")) return;

    const orig_efp = wkfGetStrProp(ctx, doc_proto, "elementFromPoint");
    defer JS_FreeValue(ctx, orig_efp);
    if (!JS_IsFunction(ctx, orig_efp)) return;

    unsafe { * = JS_SetPropertyStr(ctx, doc_proto, "_capsurfPseudoWrapped", jsBool(true)); }
    let edata: [1]JSValue = [JS_DupValue(ctx, orig_efp)];
    const wrapped = unsafe { JS_NewCFunctionData2(ctx, wkfElementFromPointWrapperFn, "elementFromPoint", 2, 0, 1, &edata) };
    JS_FreeValue(ctx, edata[0]);
    unsafe { * = JS_SetPropertyStr(ctx, doc_proto, "elementFromPoint", JS_DupValue(ctx, wrapped)); }

    const doc = wkfGetDoc(ctx, global);
    if (wkfIsObj(doc)) {
        const bound = wkfCallMethod1(ctx, wrapped, "bind", doc);
        if (JS_IsFunction(ctx, bound)) {
            unsafe { * = JS_SetPropertyStr(ctx, doc, "elementFromPoint", bound); }
        } else {
            JS_FreeValue(ctx, bound);
        }
    }
    JS_FreeValue(ctx, doc);
    JS_FreeValue(ctx, wrapped);
}

fn wkfHitTestElement(ctx: *JSContext, global: JSValue, x: f64, y: f64, target_doc: JSValue, depth: i32): JSValue {
    if (depth > 16) return jsNull();
    let doc = if (wkfIsObj(target_doc)) JS_DupValue(ctx, target_doc) else wkfGetDoc(ctx, global);
    defer JS_FreeValue(ctx, doc);
    if (!wkfIsObj(doc)) return jsNull();

    let hit = jsNull();
    const efp = wkfCallMethod2(ctx, doc, "elementFromPoint", jsFloat(x), jsFloat(y));
    if (wkfIsObj(efp)) {
        hit = wkfResolvePseudoHit(ctx, global, efp, x, y);
    }
    JS_FreeValue(ctx, efp);

    if (!wkfIsObj(hit)) {
        const q = jsNewString(ctx, "*");
        const all = wkfCallMethod1(ctx, doc, "querySelectorAll", q);
        JS_FreeValue(ctx, q);
        if (wkfIsObj(all)) {
            const alen = wkfGetArrayLen(ctx, all);
            let i: i32 = @as(i32, @intCast(alen)) - 1;
            while (i >= 0) : (i -= 1) {
                const item = JS_GetPropertyUint32(ctx, all, @as(u32, @intCast(i)));
                if (wkfIsObj(item)) {
                    const r = wkfCallMethod0(ctx, item, "getBoundingClientRect");
                    const ok = wkfRectContains(ctx, r, x, y);
                    JS_FreeValue(ctx, r);
                    if (ok) {
                        JS_FreeValue(ctx, hit);
                        hit = item;
                        break;
                    }
                }
                JS_FreeValue(ctx, item);
            }
        }
        JS_FreeValue(ctx, all);
    }

    if (!wkfIsObj(hit)) {
        JS_FreeValue(ctx, hit);
        hit = wkfGetStrProp(ctx, doc, "body");
        if (!wkfIsObj(hit)) {
            JS_FreeValue(ctx, hit);
            hit = wkfGetStrProp(ctx, doc, "documentElement");
        }
    }

    if (wkfIsObj(hit) && wkfGetNodeType(ctx, hit) == 1) {
        const alloc = std.heap.page_allocator;
        const tag = wkfGetTagLower(ctx, alloc, hit);
        const is_frame = wkfEql(tag, "iframe") || wkfEql(tag, "frame");
        wkfFreeSlice(alloc, tag);
        if (is_frame) {
            let cdoc = wkfGetStrProp(ctx, hit, "contentDocument");
            if (!wkfIsObj(cdoc)) {
                JS_FreeValue(ctx, cdoc);
                const cw = wkfGetStrProp(ctx, hit, "contentWindow");
                cdoc = wkfGetStrProp(ctx, cw, "document");
                JS_FreeValue(ctx, cw);
            }
            defer JS_FreeValue(ctx, cdoc);
            if (wkfIsObj(cdoc)) {
                const rect = wkfCallMethod0(ctx, hit, "getBoundingClientRect");
                defer JS_FreeValue(ctx, rect);
                if (wkfIsObj(rect)) {
                    let ox = wkfGetPropF64(ctx, rect, "left", 0.0);
                    let oy = wkfGetPropF64(ctx, rect, "top", 0.0);
                    const cs = wkfGetComputedStyle(ctx, global, hit, null);
                    if (wkfIsObj(cs)) {
                        ox += (wkfParseCssFloat(ctx, alloc, cs, "borderLeftWidth") ?? 0.0) +
                            (wkfParseCssFloat(ctx, alloc, cs, "paddingLeft") ?? 0.0);
                        oy += (wkfParseCssFloat(ctx, alloc, cs, "borderTopWidth") ?? 0.0) +
                            (wkfParseCssFloat(ctx, alloc, cs, "paddingTop") ?? 0.0);
                    }
                    JS_FreeValue(ctx, cs);
                    const inner = wkfHitTestElement(ctx, global, x - ox, y - oy, cdoc, depth + 1);
                    if (wkfIsObj(inner)) {
                        JS_FreeValue(ctx, hit);
                        return inner;
                    }
                    JS_FreeValue(ctx, inner);
                }
            }
        }
    }
    return hit;
}

fn wkfGetElementAncestors(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): ManagedVec<JSValue> {
    let list = ManagedVec<JSValue>.init(alloc);
    let cur = JS_DupValue(ctx, el);
    while (wkfIsObj(cur) && wkfGetNodeType(ctx, cur) == 1) {
        list.push(JS_DupValue(ctx, cur)) catch {};
        let nxt = wkfGetStrProp(ctx, cur, "parentElement");
        if (!wkfIsObj(nxt)) {
            JS_FreeValue(ctx, nxt);
            nxt = wkfGetStrProp(ctx, cur, "parentNode");
        }
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);
    return list;
}

fn wkfMakePointerOrMouseOpts(
    ctx: *JSContext,
    is_ptr: bool,
    bubbles: bool,
    cancelable: bool,
    composed: bool,
    x: f64,
    y: f64,
    dx: f64,
    dy: f64,
    btn_num: i32,
    effective_buttons: i32,
    related: JSValue,
): JSValue {
    const o = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, o, "bubbles", jsBool(bubbles));
        * = JS_SetPropertyStr(ctx, o, "cancelable", jsBool(cancelable));
        * = JS_SetPropertyStr(ctx, o, "composed", jsBool(composed));
        * = JS_SetPropertyStr(ctx, o, "clientX", jsFloat(x));
        * = JS_SetPropertyStr(ctx, o, "clientY", jsFloat(y));
        * = JS_SetPropertyStr(ctx, o, "movementX", jsFloat(dx));
        * = JS_SetPropertyStr(ctx, o, "movementY", jsFloat(dy));
        * = JS_SetPropertyStr(ctx, o, "button", jsInt(btn_num));
        * = JS_SetPropertyStr(ctx, o, "buttons", jsInt(effective_buttons));
        * = JS_SetPropertyStr(ctx, o, "relatedTarget", if (wkfIsObj(related)) JS_DupValue(ctx, related) else jsNull());
        if (is_ptr) {
            * = JS_SetPropertyStr(ctx, o, "pointerId", jsInt(1));
            * = JS_SetPropertyStr(ctx, o, "pointerType", jsNewString(ctx, "mouse"));
            * = JS_SetPropertyStr(ctx, o, "isPrimary", jsBool(true));
        }
    }
    return o;
}

fn wkfDispatchBoundarySeq(
    ctx: *JSContext,
    global: JSValue,
    ctor: JSValue,
    is_ptr: bool,
    prev: JSValue,
    target: JSValue,
    left_els: []JSValue,
    entered_els: []JSValue,
    x: f64,
    y: f64,
    dx: f64,
    dy: f64,
    btn_num: i32,
    effective_buttons: i32,
) {
    const out_name: []const u8 = if (is_ptr) "pointerout" else "mouseout";
    const leave_name: []const u8 = if (is_ptr) "pointerleave" else "mouseleave";
    const over_name: []const u8 = if (is_ptr) "pointerover" else "mouseover";
    const enter_name: []const u8 = if (is_ptr) "pointerenter" else "mouseenter";

    if (wkfIsObj(prev)) {
        const o1 = wkfMakePointerOrMouseOpts(ctx, is_ptr, true, true, true, x, y, dx, dy, btn_num, effective_buttons, target);
        const ev1 = wkfNewEvent2(ctx, ctor, out_name, o1);
        JS_FreeValue(ctx, o1);
        * = wkfDispatchTrusted(ctx, global, prev, ev1);
        JS_FreeValue(ctx, ev1);

        for (le of left_els) {
            const ol = wkfMakePointerOrMouseOpts(ctx, is_ptr, false, false, false, x, y, dx, dy, btn_num, effective_buttons, target);
            const evl = wkfNewEvent2(ctx, ctor, leave_name, ol);
            JS_FreeValue(ctx, ol);
            * = wkfDispatchTrusted(ctx, global, le, evl);
            JS_FreeValue(ctx, evl);
        }
    }
    if (wkfIsObj(target)) {
        const o2 = wkfMakePointerOrMouseOpts(ctx, is_ptr, true, true, true, x, y, dx, dy, btn_num, effective_buttons, prev);
        const ev2 = wkfNewEvent2(ctx, ctor, over_name, o2);
        JS_FreeValue(ctx, o2);
        * = wkfDispatchTrusted(ctx, global, target, ev2);
        JS_FreeValue(ctx, ev2);

        for (ee of entered_els) {
            const oe = wkfMakePointerOrMouseOpts(ctx, is_ptr, false, false, false, x, y, dx, dy, btn_num, effective_buttons, prev);
            const eve = wkfNewEvent2(ctx, ctor, enter_name, oe);
            JS_FreeValue(ctx, oe);
            * = wkfDispatchTrusted(ctx, global, ee, eve);
            JS_FreeValue(ctx, eve);
        }
    }
}

fn wkfDispatchPointerAndMouseBoundary(
    ctx: *JSContext,
    global: JSValue,
    target: JSValue,
    x: f64,
    y: f64,
    dx: f64,
    dy: f64,
    btn_num: i32,
    effective_buttons: i32,
) {
    const nid = if (wkfIsObj(target)) wkfGetPropI32(ctx, target, "_nid", 0) else 0;
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_hovered_nid", jsInt(nid)); }

    const prev = wkfGetStrProp(ctx, global, "__capsurf_last_hovered_el");
    defer JS_FreeValue(ctx, prev);
    if ((wkfIsObj(prev) && wkfIsObj(target) && wkfSameObj(prev, target)) || (!wkfIsObj(prev) && !wkfIsObj(target))) {
        return;
    }
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_last_hovered_el", if (wkfIsObj(target)) JS_DupValue(ctx, target) else jsNull()); }

    const alloc = std.heap.page_allocator;
    let prev_anc = ManagedVec<JSValue>.init(alloc);
    if (wkfIsObj(prev)) prev_anc = wkfGetElementAncestors(ctx, alloc, prev);
    let next_anc = ManagedVec<JSValue>.init(alloc);
    if (wkfIsObj(target)) next_anc = wkfGetElementAncestors(ctx, alloc, target);
    defer {
        for (a of prev_anc.items) JS_FreeValue(ctx, a);
        prev_anc.deinit();
        for (a of next_anc.items) JS_FreeValue(ctx, a);
        next_anc.deinit();
    }

    let common_idx_prev: usize = prev_anc.items.len;
    let pi: usize = 0;
    outer: while (pi < prev_anc.items.len) : (pi += 1) {
        for (na of next_anc.items) {
            if (wkfSameObj(prev_anc.items[pi], na)) {
                common_idx_prev = pi;
                break :outer;
            }
        }
    }
    const common_el = if (common_idx_prev < prev_anc.items.len) prev_anc.items[common_idx_prev] else jsNull();
    const left_els = prev_anc.items[0..common_idx_prev];

    let entered_els = ManagedVec<JSValue>.init(alloc);
    defer entered_els.deinit();
    for (na of next_anc.items) {
        if (wkfIsObj(common_el) && wkfSameObj(na, common_el)) break;
        entered_els.push(na) catch {};
    }
    std.mem.reverse(JSValue, entered_els.items);

    const ptr_ctor = wkfGetEventCtorFallback(ctx, global, "PointerEvent", "MouseEvent");
    const mouse_ctor = wkfGetEventCtorFallback(ctx, global, "MouseEvent", "Event");
    defer JS_FreeValue(ctx, ptr_ctor);
    defer JS_FreeValue(ctx, mouse_ctor);

    wkfDispatchBoundarySeq(ctx, global, ptr_ctor, true, prev, target, left_els, entered_els.items, x, y, dx, dy, btn_num, effective_buttons);
    if (!wkf_pointer_down_prevented) {
        wkfDispatchBoundarySeq(ctx, global, mouse_ctor, false, prev, target, left_els, entered_els.items, x, y, dx, dy, btn_num, effective_buttons);
    }
}

fn wkfResetForm(ctx: *JSContext, global: JSValue, form: JSValue) {
    const ctor = wkfGetStrProp(ctx, global, "HTMLFormElement");
    defer JS_FreeValue(ctx, ctor);
    if (wkfIsObj(ctor) || JS_IsFunction(ctx, ctor)) {
        const proto = wkfGetStrProp(ctx, ctor, "prototype");
        defer JS_FreeValue(ctx, proto);
        if (wkfIsObj(proto)) {
            const proto_reset = wkfGetStrProp(ctx, proto, "reset");
            defer JS_FreeValue(ctx, proto_reset);
            if (JS_IsFunction(ctx, proto_reset)) {
                let empty_args: [0]JSValue = [];
                const r = unsafe { JS_Call(ctx, proto_reset, form, 0, &empty_args) };
                if (jsIsException(r)) wkfClearExc(ctx);
                else JS_FreeValue(ctx, r);
                return;
            }
        }
    }
    const r = wkfCallMethod0(ctx, form, "reset");
    JS_FreeValue(ctx, r);
}

@c fn wkfResetFormJob(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsUndefined();
    const global = unsafe { argv[0] };
    const form = unsafe { argv[1] };
    if (wkfIsObj(form)) {
        wkfResetForm(ctx, global, form);
    }
    return jsUndefined();
}

fn wkfScheduleResetForm(ctx: *JSContext, global: JSValue, form: JSValue) {
    let job_args: [2]JSValue = [global, form];
    * = unsafe { JS_EnqueueJob(ctx, wkfResetFormJob, 2, @ptrCast(&job_args[0])) };
}

fn wkfActivateControl(ctx: *JSContext, global: JSValue, alloc: std.mem.Allocator, ctrl: JSValue) {
    if (!wkfIsObj(ctrl) || wkfGetPropBool(ctx, ctrl, "disabled") || wkfHasAttribute(ctx, ctrl, "disabled")) return;
    const tag = wkfGetTagLower(ctx, alloc, ctrl);
    defer wkfFreeSlice(alloc, tag);
    if (wkfEql(tag, "input")) {
        const av = wkfGetAttribute(ctx, ctrl, "type");
        let itype = if (!jsIsNull(av) && !jsIsUndefined(av)) wkfToSlice(ctx, alloc, av) else wkfOwnedSlice(alloc, "text");
        JS_FreeValue(ctx, av);
        const low = wkfToLower(alloc, itype);
        wkfFreeSlice(alloc, itype);
        defer wkfFreeSlice(alloc, low);
        if (wkfEql(low, "submit") || wkfEql(low, "image")) {
            const form = wkfFindAssociatedForm(ctx, global, ctrl);
            defer JS_FreeValue(ctx, form);
            if (wkfIsObj(form)) wkfSubmitForm(ctx, global, form, ctrl);
        } else if (wkfEql(low, "reset")) {
            const form = wkfFindAssociatedForm(ctx, global, ctrl);
            defer JS_FreeValue(ctx, form);
            if (wkfIsObj(form)) wkfScheduleResetForm(ctx, global, form);
        } else if (wkfEql(low, "file")) {
            const nfc = wkfGetStrProp(ctx, global, "__capsurf_notifyFileChooser");
            if (JS_IsFunction(ctx, nfc)) {
                let args: [1]JSValue = [ctrl];
                const r = unsafe { JS_Call(ctx, nfc, global, 1, &args) };
                if (jsIsException(r)) wkfClearExc(ctx);
                else JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, nfc);
        }
    } else if (wkfEql(tag, "button")) {
        const av = wkfGetAttribute(ctx, ctrl, "type");
        let btype = if (!jsIsNull(av) && !jsIsUndefined(av)) wkfToSlice(ctx, alloc, av) else wkfOwnedSlice(alloc, "submit");
        JS_FreeValue(ctx, av);
        const low = wkfToLower(alloc, btype);
        wkfFreeSlice(alloc, btype);
        defer wkfFreeSlice(alloc, low);
        if (wkfEql(low, "submit")) {
            const form = wkfFindAssociatedForm(ctx, global, ctrl);
            defer JS_FreeValue(ctx, form);
            if (wkfIsObj(form)) wkfSubmitForm(ctx, global, form, ctrl);
        } else if (wkfEql(low, "reset")) {
            const form = wkfFindAssociatedForm(ctx, global, ctrl);
            defer JS_FreeValue(ctx, form);
            if (wkfIsObj(form)) wkfScheduleResetForm(ctx, global, form);
        }
    }
}

@c fn wkfForwardClickDispatchFn(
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
    const control = unsafe { func_data[0] };
    const fwd_ev = unsafe { func_data[1] };
    const is_trusted = jsToBool(ctx, unsafe { func_data[2] });
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (is_trusted) return jsBool(wkfDispatchTrusted(ctx, global, control, fwd_ev));
    const de = wkfGetStrProp(ctx, control, "dispatchEvent");
    if (JS_IsFunction(ctx, de)) {
        JS_FreeValue(ctx, de);
        return wkfCallMethod1(ctx, control, "dispatchEvent", fwd_ev);
    }
    JS_FreeValue(ctx, de);
    return jsBool(true);
}

fn wkfActivateClickedElement(ctx: *JSContext, global: JSValue, target: JSValue, is_trusted_click: bool, x: f64, y: f64, detail: i32) {
    const alloc = std.heap.page_allocator;
    const mouse_ctor = wkfGetEventCtorFallback(ctx, global, "MouseEvent", "Event");
    defer JS_FreeValue(ctx, mouse_ctor);

    const upg_fn = wkfGetStrProp(ctx, global, "__capsurf_upgradeElement");
    defer JS_FreeValue(ctx, upg_fn);

    let cur = JS_DupValue(ctx, target);
    let d: i32 = 0;
    while (wkfIsObj(cur) && d < 64) : (d += 1) {
        if (wkfGetNodeType(ctx, cur) == 1) {
            if (JS_IsFunction(ctx, upg_fn)) {
                let uargs: [1]JSValue = [cur];
                const ur = unsafe { JS_Call(ctx, upg_fn, global, 1, &uargs) };
                if (jsIsException(ur)) wkfClearExc(ctx);
                else JS_FreeValue(ctx, ur);
            }
            const ctag = wkfGetTagLower(ctx, alloc, cur);
            if (wkfEql(ctag, "button") || wkfEql(ctag, "input")) {
                wkfFreeSlice(alloc, ctag);
                wkfActivateControl(ctx, global, alloc, cur);
                break;
            }
            if (wkfEql(ctag, "select") || wkfEql(ctag, "textarea")) {
                wkfFreeSlice(alloc, ctag);
                break;
            }
            if (wkfEql(ctag, "a") || wkfEql(ctag, "area")) {
                const href_v = wkfGetAttribute(ctx, cur, "href");
                if (!jsIsNull(href_v) && !jsIsUndefined(href_v)) {
                    const href = wkfToSlice(ctx, alloc, href_v);
                    JS_FreeValue(ctx, href_v);
                    defer wkfFreeSlice(alloc, href);

                    const tgt_v = wkfGetAttribute(ctx, cur, "target");
                    let tgt_s = if (!jsIsNull(tgt_v) && !jsIsUndefined(tgt_v)) wkfToSlice(ctx, alloc, tgt_v) else wkfGetPropSlice(ctx, alloc, cur, "target");
                    JS_FreeValue(ctx, tgt_v);
                    const tgt_low = wkfToLower(alloc, tgt_s);
                    wkfFreeSlice(alloc, tgt_s);
                    defer wkfFreeSlice(alloc, tgt_low);

                    if (wkfEql(tgt_low, "_blank")) {
                        const rel_v = wkfGetAttribute(ctx, cur, "rel");
                        let rel_s = if (!jsIsNull(rel_v) && !jsIsUndefined(rel_v)) wkfToSlice(ctx, alloc, rel_v) else wkfGetPropSlice(ctx, alloc, cur, "rel");
                        JS_FreeValue(ctx, rel_v);
                        const rel_low = wkfToLower(alloc, rel_s);
                        wkfFreeSlice(alloc, rel_s);
                        const is_noop = wkfContains(rel_low, "noopener") || wkfContains(rel_low, "noreferrer");
                        wkfFreeSlice(alloc, rel_low);

                        let opener_win = JS_DupValue(ctx, global);
                        const od = wkfGetStrProp(ctx, cur, "ownerDocument");
                        if (wkfIsObj(od)) {
                            const dv = wkfGetStrProp(ctx, od, "defaultView");
                            if (wkfIsObj(dv)) {
                                JS_FreeValue(ctx, opener_win);
                                opener_win = dv;
                            } else {
                                JS_FreeValue(ctx, dv);
                            }
                        }
                        JS_FreeValue(ctx, od);
                        let open_fn = if (wkfIsObj(opener_win)) wkfGetStrProp(ctx, opener_win, "open") else jsUndefined();
                        if (!JS_IsFunction(ctx, open_fn)) {
                            JS_FreeValue(ctx, open_fn);
                            open_fn = wkfGetStrProp(ctx, global, "open");
                        }
                        if (JS_IsFunction(ctx, open_fn)) {
                            const ujs = jsNewString(ctx, href);
                            const tjs = jsNewString(ctx, "_blank");
                            const fjs = jsNewString(ctx, if (is_noop) "noopener" else "");
                            let oargs: [3]JSValue = [ujs, tjs, fjs];
                            const open_res = unsafe { JS_Call(ctx, open_fn, opener_win, 3, &oargs) };
                            if (jsIsException(open_res)) wkfClearExc(ctx);
                            else JS_FreeValue(ctx, open_res);
                            JS_FreeValue(ctx, ujs);
                            JS_FreeValue(ctx, tjs);
                            JS_FreeValue(ctx, fjs);
                        }
                        JS_FreeValue(ctx, open_fn);
                        JS_FreeValue(ctx, opener_win);
                    } else {
                        const loc = wkfGetStrProp(ctx, global, "location");
                        defer JS_FreeValue(ctx, loc);
                        if (wkfIsObj(loc) && href.len > 0) {
                            if (wkfStartsWith(href, "#")) {
                                unsafe { * = JS_SetPropertyStr(ctx, loc, "hash", jsNewString(ctx, href)); }
                            } else {
                                if (wkfHasAttribute(ctx, cur, "download")) {
                                    const dl_v = wkfGetAttribute(ctx, cur, "download");
                                    let dl_s = if (!jsIsNull(dl_v) && !jsIsUndefined(dl_v)) wkfToSlice(ctx, alloc, dl_v) else wkfOwnedSlice(alloc, "");
                                    JS_FreeValue(ctx, dl_v);
                                    const dl_final: []const u8 = if (dl_s.len > 0) dl_s else "__1__";
                                    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_pending_download", jsNewString(ctx, dl_final)); }
                                    wkfFreeSlice(alloc, dl_s);
                                }
                                const chref = wkfGetPropSlice(ctx, alloc, cur, "href");
                                const final_href: []const u8 = if (chref.len > 0) chref else href;
                                unsafe { * = JS_SetPropertyStr(ctx, loc, "href", jsNewString(ctx, final_href)); }
                                wkfFreeSlice(alloc, chref);
                            }
                        }
                    }
                    wkfFreeSlice(alloc, ctag);
                    break;
                }
                JS_FreeValue(ctx, href_v);
            }
            if (wkfEql(ctag, "label")) {
                wkfFreeSlice(alloc, ctag);
                const control = wkfGetStrProp(ctx, cur, "control");
                defer JS_FreeValue(ctx, control);
                if (wkfIsObj(control) && JS_IsFunction(ctx, upg_fn)) {
                    let uargs: [1]JSValue = [control];
                    const ur = unsafe { JS_Call(ctx, upg_fn, global, 1, &uargs) };
                    if (jsIsException(ur)) wkfClearExc(ctx);
                    else JS_FreeValue(ctx, ur);
                }
                let ctrl_contains_tgt = false;
                if (wkfIsObj(control)) {
                    const cr = wkfCallMethod1(ctx, control, "contains", target);
                    ctrl_contains_tgt = jsToBool(ctx, cr);
                    JS_FreeValue(ctx, cr);
                }
                if (wkfIsObj(control) && !wkfSameObj(control, target) && !ctrl_contains_tgt) {
                    const is_ctrl_dis = wkfGetPropBool(ctx, control, "disabled") || wkfHasAttribute(ctx, control, "disabled");
                    if (!is_ctrl_dis) {
                        const opts = JS_NewObject(ctx);
                        unsafe {
                            * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(true));
                            * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(true));
                            * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(true));
                            * = JS_SetPropertyStr(ctx, opts, "clientX", jsFloat(x));
                            * = JS_SetPropertyStr(ctx, opts, "clientY", jsFloat(y));
                            * = JS_SetPropertyStr(ctx, opts, "button", jsInt(0));
                            * = JS_SetPropertyStr(ctx, opts, "detail", jsInt(if (detail > 0) detail else 1));
                        }
                        const fwd_ev = wkfNewEvent2(ctx, mouse_ctor, "click", opts);
                        JS_FreeValue(ctx, opts);
                        defer JS_FreeValue(ctx, fwd_ev);

                        let fdata: [3]JSValue = [JS_DupValue(ctx, control), JS_DupValue(ctx, fwd_ev), jsBool(is_trusted_click)];
                        const disp_fwd = unsafe { JS_NewCFunctionData2(ctx, wkfForwardClickDispatchFn, "", 0, 0, 3, &fdata) };
                        JS_FreeValue(ctx, fdata[0]);
                        JS_FreeValue(ctx, fdata[1]);
                        defer JS_FreeValue(ctx, disp_fwd);

                        const run_act = wkfGetStrProp(ctx, global, "__capsurf_runCheckableClickActivation");
                        if (JS_IsFunction(ctx, run_act) && is_trusted_click) {
                            let rargs: [3]JSValue = [control, fwd_ev, disp_fwd];
                            const rr = unsafe { JS_Call(ctx, run_act, global, 3, &rargs) };
                            if (jsIsException(rr)) wkfClearExc(ctx);
                            else JS_FreeValue(ctx, rr);
                        } else {
                            let empty_args: [0]JSValue = [];
                            const rr = unsafe { JS_Call(ctx, disp_fwd, global, 0, &empty_args) };
                            if (jsIsException(rr)) wkfClearExc(ctx);
                            else JS_FreeValue(ctx, rr);
                        }
                        JS_FreeValue(ctx, run_act);

                        if (!wkfGetPropBool(ctx, fwd_ev, "defaultPrevented") && !wkfGetPropBool(ctx, fwd_ev, "_activationHandled")) {
                            wkfActivateControl(ctx, global, alloc, control);
                        }
                    }
                }
                break;
            }
            wkfFreeSlice(alloc, ctag);
        }
        const pn = wkfGetStrProp(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = pn;
    }
    JS_FreeValue(ctx, cur);
}

@c fn wkfActivateClickedElementFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const target = unsafe { argv[0] };
    const is_trusted = if (argc > 1) jsToBool(ctx, unsafe { argv[1] }) else false;
    const x = if (argc > 2) wkfToF64(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const y = if (argc > 3) wkfToF64(ctx, unsafe { argv[3] }, 0.0) else 0.0;
    const detail = if (argc > 4) wkfToI32(ctx, unsafe { argv[4] }, 1) else 1;
    wkfActivateClickedElement(ctx, global, target, is_trusted, x, y, detail);
    return jsUndefined();
}

@c fn wkfClickDispatchFn(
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
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    return jsBool(wkfDispatchTrusted(ctx, global, unsafe { func_data[0] }, unsafe { func_data[1] }));
}

fn wkfMakeHandledObj(ctx: *JSContext, handled: bool): JSValue {
    const o = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, o, "handled", jsBool(handled)); }
    return o;
}

@c fn wkfDispatchMouseEventFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.page_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const type_s = if (argc > 0) wkfToSlice(ctx, alloc, unsafe { argv[0] }) else wkfOwnedSlice(alloc, "");
    defer wkfFreeSlice(alloc, type_s);
    const x = if (argc > 1) wkfToF64(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const y = if (argc > 2) wkfToF64(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const button = if (argc > 3) unsafe { argv[3] } else jsUndefined();
    const buttons_v = if (argc > 4) unsafe { argv[4] } else jsUndefined();
    const click_count = if (argc > 5) wkfToI32(ctx, unsafe { argv[5] }, 1) else 1;
    const skip_synth = if (argc > 6) jsToBool(ctx, unsafe { argv[6] }) else false;

    const doc = wkfGetDoc(ctx, global);
    defer JS_FreeValue(ctx, doc);

    const target = wkfHitTestElement(ctx, global, x, y, jsUndefined(), 0);
    defer JS_FreeValue(ctx, target);
    if (!wkfIsObj(target)) return wkfMakeHandledObj(ctx, false);

    const btn_num = wkfMouseButtonToNum(ctx, button);
    const btn_mask = wkfMouseButtonToMask(ctx, button);
    const has_explicit_buttons = wkfIsNum(buttons_v);
    const explicit_buttons = if (has_explicit_buttons) wkfToI32(ctx, buttons_v, 0) else 0;
    const detail: i32 = if (click_count > 0) click_count else 1;

    const ptr_ctor = wkfGetEventCtorFallback(ctx, global, "PointerEvent", "MouseEvent");
    const mouse_ctor = wkfGetEventCtorFallback(ctx, global, "MouseEvent", "Event");
    defer JS_FreeValue(ctx, ptr_ctor);
    defer JS_FreeValue(ctx, mouse_ctor);

    if (wkfEql(type_s, "mousePressed")) {
        const eff = if (has_explicit_buttons) (explicit_buttons | btn_mask) else (wkf_held_buttons_mask | btn_mask);
        wkf_held_buttons_mask = eff;
        wkf_has_last_mouse = true;
        wkf_last_mouse_x = x;
        wkf_last_mouse_y = y;
        wkf_pointer_down_prevented = false;

        const po = wkfMakePointerOrMouseOpts(ctx, true, true, true, true, x, y, 0.0, 0.0, btn_num, eff, jsNull());
        const ptr_ev = wkfNewEvent2(ctx, ptr_ctor, "pointerdown", po);
        JS_FreeValue(ctx, po);
        * = wkfDispatchTrusted(ctx, global, target, ptr_ev);
        const pd_prev = wkfGetPropBool(ctx, ptr_ev, "defaultPrevented");
        JS_FreeValue(ctx, ptr_ev);

        if (pd_prev) {
            wkf_pointer_down_prevented = true;
        } else {
            const mo = wkfMakePointerOrMouseOpts(ctx, false, true, true, true, x, y, 0.0, 0.0, btn_num, eff, jsNull());
            unsafe { * = JS_SetPropertyStr(ctx, mo, "detail", jsInt(detail)); }
            const md_ev = wkfNewEvent2(ctx, mouse_ctor, "mousedown", mo);
            JS_FreeValue(ctx, mo);
            * = wkfDispatchTrusted(ctx, global, target, md_ev);
            const md_prev = wkfGetPropBool(ctx, md_ev, "defaultPrevented");
            JS_FreeValue(ctx, md_ev);

            if (!md_prev) {
                const focusable = wkfFindFocusableAncestor(ctx, target);
                defer JS_FreeValue(ctx, focusable);
                if (wkfIsObj(focusable)) {
                    if (wkfIsObj(doc)) {
                        const ae = wkfGetStrProp(ctx, doc, "activeElement");
                        const same = wkfSameObj(ae, focusable);
                        JS_FreeValue(ctx, ae);
                        if (!same) {
                            const fr = wkfCallMethod0(ctx, focusable, "focus");
                            JS_FreeValue(ctx, fr);
                        }
                    }
                } else if (wkfIsObj(doc)) {
                    const ae = wkfGetStrProp(ctx, doc, "activeElement");
                    const body = wkfGetStrProp(ctx, doc, "body");
                    const de = wkfGetStrProp(ctx, doc, "documentElement");
                    if (wkfIsObj(ae) && !wkfSameObj(ae, body) && !wkfSameObj(ae, de)) {
                        const br = wkfCallMethod0(ctx, ae, "blur");
                        JS_FreeValue(ctx, br);
                        const next_ae = if (wkfIsObj(body)) JS_DupValue(ctx, body) else if (wkfIsObj(de)) JS_DupValue(ctx, de) else jsNull();
                        unsafe { * = JS_SetPropertyStr(ctx, doc, "_activeElement", next_ae); }
                    }
                    JS_FreeValue(ctx, ae);
                    JS_FreeValue(ctx, body);
                    JS_FreeValue(ctx, de);
                }

                const tag = wkfGetTagLower(ctx, alloc, target);
                const is_ta_inp = wkfEql(tag, "textarea") || wkfEql(tag, "input");
                wkfFreeSlice(alloc, tag);
                if (is_ta_inp) {
                    const raw_val = wkfGetValueRaw(ctx, global, alloc, target);
                    defer wkfFreeSlice(alloc, raw_val);
                    let offset: i32 = @as(i32, @intCast(raw_val.len));
                    const r = wkfCallMethod0(ctx, target, "getBoundingClientRect");
                    if (wkfIsObj(r)) {
                        const rw = wkfGetPropF64(ctx, r, "width", 0.0);
                        if (rw > 0.0) {
                            const rel_x = x - wkfGetPropF64(ctx, r, "left", 0.0);
                            if (rel_x <= 4.0) {
                                offset = 0;
                            } else {
                                const rounded = @as(i32, @intFromFloat(@round(rel_x / 8.0)));
                                offset = @max(@as(i32, 0), @min(@as(i32, @intCast(raw_val.len)), rounded));
                            }
                        }
                    }
                    JS_FreeValue(ctx, r);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, target, "_selectionStart", jsInt(offset));
                        * = JS_SetPropertyStr(ctx, target, "_selectionEnd", jsInt(offset));
                        * = JS_SetPropertyStr(ctx, target, "_selectionDirection", jsNewString(ctx, "none"));
                    }
                } else if (btn_num == 0 && wkfIsObj(doc)) {
                    wkf_drag_sel_active = false;
                    if (!wkfIsUserSelectNone(ctx, global, alloc, target)) {
                        let caret_node = jsNull();
                        let caret_off: i32 = 0;
                        let vis_line: i32 = -1;
                        if (wkfFindClickCaretPosXY(ctx, global, alloc, target, x, y, &caret_node, &caret_off, &vis_line)) {
                            defer JS_FreeValue(ctx, caret_node);
                            const sel = wkfCallMethod0(ctx, doc, "getSelection");
                            defer JS_FreeValue(ctx, sel);
                            if (wkfIsObj(sel)) {
                                if (detail <= 1) {
                                    wkfSelCollapse(ctx, sel, caret_node, caret_off);
                                    if (vis_line >= 0 && wkfIsTargetContentEditable(ctx, target)) {
                                        let host = wkfFindEditingHost(ctx, target);
                                        if (!wkfIsObj(host)) {
                                            JS_FreeValue(ctx, host);
                                            host = JS_DupValue(ctx, target);
                                        }
                                        unsafe {
                                            * = JS_SetPropertyStr(ctx, host, "_ceVisLine", jsInt(vis_line));
                                            * = JS_SetPropertyStr(ctx, host, "_ceLastNode", JS_DupValue(ctx, caret_node));
                                            * = JS_SetPropertyStr(ctx, host, "_ceLastOff", jsInt(caret_off));
                                        }
                                        JS_FreeValue(ctx, host);
                                    }
                                    wkf_drag_sel_active = true;
                                } else if (detail == 2 && wkfGetNodeType(ctx, caret_node) == 3) {
                                    const td = wkfGetTextData(ctx, alloc, caret_node);
                                    defer wkfFreeSlice(alloc, td);
                                    const u16_len = wkfUtf8U16Len(td);
                                    const co = @min(@as(u32, @intCast(if (caret_off < 0) 0 else caret_off)), u16_len);
                                    let ws: u32 = co;
                                    let we: u32 = co;
                                    let b_cur = wkfU16OffsetToByteIdx(td, co);
                                    if (b_cur < td.len) {
                                        const d0 = wkfDecodeUtf8At(td, b_cur);
                                        if (wkfIsDblClickWordChar(d0.cp)) {
                                            let b_r = b_cur;
                                            let u_r = co;
                                            while (b_r < td.len) {
                                                const dr = wkfDecodeUtf8At(td, b_r);
                                                if (dr.byte_len == 0 || !wkfIsDblClickWordChar(dr.cp)) break;
                                                b_r += dr.byte_len;
                                                u_r += dr.u16_len;
                                            }
                                            we = u_r;
                                            let b_scan: usize = 0;
                                            let u_scan: u32 = 0;
                                            let run_start: u32 = 0;
                                            let in_run = false;
                                            while (b_scan < b_cur) {
                                                const ds = wkfDecodeUtf8At(td, b_scan);
                                                if (ds.byte_len == 0) break;
                                                if (wkfIsDblClickWordChar(ds.cp)) {
                                                    if (!in_run) {
                                                        run_start = u_scan;
                                                        in_run = true;
                                                    }
                                                } else {
                                                    in_run = false;
                                                }
                                                b_scan += ds.byte_len;
                                                u_scan += ds.u16_len;
                                            }
                                            if (in_run) ws = run_start;
                                        }
                                    }
                                    const rng = wkfCallMethod0(ctx, doc, "createRange");
                                    defer JS_FreeValue(ctx, rng);
                                    if (wkfIsObj(rng)) {
                                        const r1 = wkfCallMethod2(ctx, rng, "setStart", caret_node, jsInt(@as(i32, @intCast(ws))));
                                        JS_FreeValue(ctx, r1);
                                        const r2 = wkfCallMethod2(ctx, rng, "setEnd", caret_node, jsInt(@as(i32, @intCast(we))));
                                        JS_FreeValue(ctx, r2);
                                        const r3 = wkfCallMethod0(ctx, sel, "removeAllRanges");
                                        JS_FreeValue(ctx, r3);
                                        const r4 = wkfCallMethod1(ctx, sel, "addRange", rng);
                                        JS_FreeValue(ctx, r4);
                                        const r5 = wkfCallMethod1(ctx, global, "__capsurf_sel_set_directionless", sel);
                                        JS_FreeValue(ctx, r5);
                                    }
                                } else if (detail >= 3) {
                                    let blk = if (wkfGetNodeType(ctx, caret_node) == 1) JS_DupValue(ctx, caret_node) else wkfGetStrProp(ctx, caret_node, "parentNode");
                                    let guard: usize = 0;
                                    while (wkfIsObj(blk) && guard < 128) : (guard += 1) {
                                        if (wkfGetNodeType(ctx, blk) == 1) {
                                            const btag = wkfGetTagLower(ctx, alloc, blk);
                                            const is_blk = wkfCEIsBlockTag(btag);
                                            wkfFreeSlice(alloc, btag);
                                            if (is_blk) break;
                                        }
                                        const bp = wkfGetStrProp(ctx, blk, "parentNode");
                                        if (!wkfIsObj(bp) || wkfGetNodeType(ctx, bp) != 1) {
                                            JS_FreeValue(ctx, bp);
                                            break;
                                        }
                                        JS_FreeValue(ctx, blk);
                                        blk = bp;
                                    }
                                    defer JS_FreeValue(ctx, blk);
                                    const rng = wkfCallMethod0(ctx, doc, "createRange");
                                    defer JS_FreeValue(ctx, rng);
                                    if (wkfIsObj(rng) && wkfIsObj(blk)) {
                                        const r1 = wkfCallMethod1(ctx, rng, "selectNodeContents", blk);
                                        JS_FreeValue(ctx, r1);
                                        const r2 = wkfCallMethod0(ctx, sel, "removeAllRanges");
                                        JS_FreeValue(ctx, r2);
                                        const r3 = wkfCallMethod1(ctx, sel, "addRange", rng);
                                        JS_FreeValue(ctx, r3);
                                        const r4 = wkfCallMethod1(ctx, global, "__capsurf_sel_set_directionless", sel);
                                        JS_FreeValue(ctx, r4);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        return wkfMakeHandledObj(ctx, true);
    }

    if (wkfEql(type_s, "mouseMoved")) {
        const eff = if (has_explicit_buttons) explicit_buttons else (wkf_held_buttons_mask | btn_mask);
        const dx: f64 = if (!wkf_has_last_mouse) 0.0 else (x - wkf_last_mouse_x);
        const dy: f64 = if (!wkf_has_last_mouse) 0.0 else (y - wkf_last_mouse_y);
        wkf_has_last_mouse = true;
        wkf_last_mouse_x = x;
        wkf_last_mouse_y = y;

        wkfDispatchPointerAndMouseBoundary(ctx, global, target, x, y, dx, dy, btn_num, eff);

        const po = wkfMakePointerOrMouseOpts(ctx, true, true, false, true, x, y, dx, dy, btn_num, eff, jsNull());
        const ptr_ev = wkfNewEvent2(ctx, ptr_ctor, "pointermove", po);
        JS_FreeValue(ctx, po);
        * = wkfDispatchTrusted(ctx, global, target, ptr_ev);
        JS_FreeValue(ctx, ptr_ev);

        if (!wkf_pointer_down_prevented) {
            const mo = wkfMakePointerOrMouseOpts(ctx, false, true, true, true, x, y, dx, dy, btn_num, eff, jsNull());
            const mm_ev = wkfNewEvent2(ctx, mouse_ctor, "mousemove", mo);
            JS_FreeValue(ctx, mo);
            * = wkfDispatchTrusted(ctx, global, target, mm_ev);
            JS_FreeValue(ctx, mm_ev);
            if ((eff & 1) != 0 && wkf_drag_sel_active && wkfIsObj(doc)) {
                if (!wkfIsUserSelectNone(ctx, global, alloc, target)) {
                    let cur_n = jsNull();
                    let cur_o: i32 = 0;
                    if (wkfFindClickCaretPos(ctx, alloc, target, x, y, &cur_n, &cur_o)) {
                        defer JS_FreeValue(ctx, cur_n);
                        const sel = wkfCallMethod0(ctx, doc, "getSelection");
                        defer JS_FreeValue(ctx, sel);
                        if (wkfIsObj(sel)) {
                            wkfSelExtend(ctx, sel, cur_n, cur_o);
                        }
                    }
                }
            }
        }
        return wkfMakeHandledObj(ctx, true);
    }

    if (wkfEql(type_s, "mouseReleased")) {
        wkf_drag_sel_active = false;
        const eff = if (has_explicit_buttons) (explicit_buttons & ~btn_mask) else (wkf_held_buttons_mask & ~btn_mask);
        wkf_held_buttons_mask = eff;
        wkf_has_last_mouse = true;
        wkf_last_mouse_x = x;
        wkf_last_mouse_y = y;

        const po = wkfMakePointerOrMouseOpts(ctx, true, true, true, true, x, y, 0.0, 0.0, btn_num, eff, jsNull());
        const ptr_ev = wkfNewEvent2(ctx, ptr_ctor, "pointerup", po);
        JS_FreeValue(ctx, po);
        * = wkfDispatchTrusted(ctx, global, target, ptr_ev);
        JS_FreeValue(ctx, ptr_ev);

        const suppressed = wkf_pointer_down_prevented;
        wkf_pointer_down_prevented = false;
        if (!suppressed) {
            const mo = wkfMakePointerOrMouseOpts(ctx, false, true, true, true, x, y, 0.0, 0.0, btn_num, eff, jsNull());
            unsafe { * = JS_SetPropertyStr(ctx, mo, "detail", jsInt(detail)); }
            const mu_ev = wkfNewEvent2(ctx, mouse_ctor, "mouseup", mo);
            JS_FreeValue(ctx, mo);
            * = wkfDispatchTrusted(ctx, global, target, mu_ev);
            JS_FreeValue(ctx, mu_ev);
        }

        const has_pending_nav = wkfGetPropBool(ctx, global, "__capsurf_pending_navigation");
        if (!skip_synth && !has_pending_nav && btn_num == 0) {
            const co = wkfMakePointerOrMouseOpts(ctx, true, true, true, true, x, y, 0.0, 0.0, 0, eff, jsNull());
            unsafe { * = JS_SetPropertyStr(ctx, co, "detail", jsInt(detail)); }
            const click_ctor = if (JS_IsFunction(ctx, ptr_ctor)) ptr_ctor else mouse_ctor;
            const click_ev = wkfNewEvent2(ctx, click_ctor, "click", co);
            JS_FreeValue(ctx, co);
            defer JS_FreeValue(ctx, click_ev);

            const run_act = wkfGetStrProp(ctx, global, "__capsurf_runCheckableClickActivation");
            if (JS_IsFunction(ctx, run_act)) {
                let cdata: [2]JSValue = [JS_DupValue(ctx, target), JS_DupValue(ctx, click_ev)];
                const disp_cb = unsafe { JS_NewCFunctionData2(ctx, wkfClickDispatchFn, "", 0, 0, 2, &cdata) };
                JS_FreeValue(ctx, cdata[0]);
                JS_FreeValue(ctx, cdata[1]);
                let rargs: [3]JSValue = [target, click_ev, disp_cb];
                const rr = unsafe { JS_Call(ctx, run_act, global, 3, &rargs) };
                if (jsIsException(rr)) wkfClearExc(ctx);
                else JS_FreeValue(ctx, rr);
                JS_FreeValue(ctx, disp_cb);
            } else {
                * = wkfDispatchTrusted(ctx, global, target, click_ev);
            }
            JS_FreeValue(ctx, run_act);

            if (!wkfGetPropBool(ctx, click_ev, "defaultPrevented") && !wkfGetPropBool(ctx, click_ev, "_activationHandled")) {
                wkfActivateClickedElement(ctx, global, target, true, x, y, detail);
            }
        }
        return wkfMakeHandledObj(ctx, true);
    }

    return wkfMakeHandledObj(ctx, false);
}

fn wkfSnapWheelDelta(before: f64, delta: f64, max_scroll: f64?, cell: f64): f64 {
    let movement = delta;
    if (ms := max_scroll) {
        movement = @max(-before, @min(delta, ms - before));
    } else if (before + delta < 0.0) {
        movement = -before;
    }
    if (cell > 0.0) movement = @trunc(movement / cell) * cell;
    return movement;
}

@c fn wkfDispatchWheelEventFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.page_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const x = if (argc > 0) wkfToF64(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const y = if (argc > 1) wkfToF64(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const dx = if (argc > 2) wkfToF64(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const dy = if (argc > 3) wkfToF64(ctx, unsafe { argv[3] }, 0.0) else 0.0;
    const mods = if (argc > 4) wkfToI32(ctx, unsafe { argv[4] }, 0) else 0;

    const doc = wkfGetDoc(ctx, global);
    defer JS_FreeValue(ctx, doc);

    let target = wkfHitTestElement(ctx, global, x, y, jsUndefined(), 0);
    if (!wkfIsObj(target) && wkfIsObj(doc)) {
        JS_FreeValue(ctx, target);
        target = wkfGetStrProp(ctx, doc, "body");
        if (!wkfIsObj(target)) {
            JS_FreeValue(ctx, target);
            target = wkfGetStrProp(ctx, doc, "documentElement");
        }
    }
    defer JS_FreeValue(ctx, target);

    if (!wkfIsObj(target)) {
        const ret = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, ret, 0, jsFloat(wkfGetPropF64(ctx, global, "scrollX", 0.0)));
        * = JS_SetPropertyUint32(ctx, ret, 1, jsFloat(wkfGetPropF64(ctx, global, "scrollY", 0.0)));
        return ret;
    }

    const wheel_ctor = wkfGetEventCtorFallback(ctx, global, "WheelEvent", "MouseEvent");
    defer JS_FreeValue(ctx, wheel_ctor);
    const opts = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(true));
        * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(true));
        * = JS_SetPropertyStr(ctx, opts, "clientX", jsFloat(x));
        * = JS_SetPropertyStr(ctx, opts, "clientY", jsFloat(y));
        * = JS_SetPropertyStr(ctx, opts, "deltaX", jsFloat(dx));
        * = JS_SetPropertyStr(ctx, opts, "deltaY", jsFloat(dy));
        * = JS_SetPropertyStr(ctx, opts, "deltaZ", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, opts, "deltaMode", jsInt(0));
        * = JS_SetPropertyStr(ctx, opts, "altKey", jsBool((mods & 1) != 0));
        * = JS_SetPropertyStr(ctx, opts, "ctrlKey", jsBool((mods & 2) != 0));
        * = JS_SetPropertyStr(ctx, opts, "metaKey", jsBool((mods & 4) != 0));
        * = JS_SetPropertyStr(ctx, opts, "shiftKey", jsBool((mods & 8) != 0));
        * = JS_SetPropertyStr(ctx, opts, "relatedTarget", JS_DupValue(ctx, target));
    }
    const ev = wkfNewEvent2(ctx, wheel_ctor, "wheel", opts);
    JS_FreeValue(ctx, opts);
    * = wkfDispatchTrusted(ctx, global, target, ev);
    const ev_prev = wkfGetPropBool(ctx, ev, "defaultPrevented");
    JS_FreeValue(ctx, ev);

    if (!ev_prev) {
        let cell_x: f64 = 0.0;
        let cell_y: f64 = 0.0;
        const sym_ctor = wkfGetStrProp(ctx, global, "Symbol");
        if (JS_IsFunction(ctx, sym_ctor)) {
            const sk = jsNewString(ctx, "kitesurf.internals");
            const sym = wkfCallMethod1(ctx, sym_ctor, "for", sk);
            JS_FreeValue(ctx, sk);
            if (!jsIsUndefined(sym)) {
                const atom = JS_ValueToAtom(ctx, sym);
                const ksi = JS_GetProperty(ctx, global, atom);
                JS_FreeAtom(ctx, atom);
                if (wkfIsObj(ksi)) {
                    cell_x = @max(0.0, wkfGetPropF64(ctx, ksi, "ttyCellWidth", 0.0));
                    cell_y = @max(0.0, wkfGetPropF64(ctx, ksi, "ttyCellHeight", 0.0));
                }
                JS_FreeValue(ctx, ksi);
            }
            JS_FreeValue(ctx, sym);
        }
        JS_FreeValue(ctx, sym_ctor);

        let rem_x = dx;
        let rem_y = dy;
        let scroll_win = JS_DupValue(ctx, global);
        let scroll_doc = JS_DupValue(ctx, doc);
        let cur = JS_DupValue(ctx, target);
        defer JS_FreeValue(ctx, scroll_win);
        defer JS_FreeValue(ctx, scroll_doc);

        let cur_tag = wkfGetPropSlice(ctx, alloc, cur, "tagName");
        if (std.ascii.eqlIgnoreCase(cur_tag, "iframe")) {
            let c_doc = wkfGetStrProp(ctx, cur, "_contentDocument");
            if (!wkfIsObj(c_doc)) {
                JS_FreeValue(ctx, c_doc);
                c_doc = wkfGetStrProp(ctx, cur, "contentDocument");
            }
            let c_win = wkfGetStrProp(ctx, cur, "_contentWindow");
            if (!wkfIsObj(c_win)) {
                JS_FreeValue(ctx, c_win);
                c_win = wkfGetStrProp(ctx, cur, "contentWindow");
            }
            if (wkfIsObj(c_win) || wkfIsObj(c_doc)) {
                let lx = x;
                let ly = y;
                const fr = wkfCallMethod0(ctx, cur, "getBoundingClientRect");
                if (wkfIsObj(fr)) {
                    lx = x - wkfGetPropF64(ctx, fr, "left", 0.0);
                    ly = y - wkfGetPropF64(ctx, fr, "top", 0.0);
                }
                JS_FreeValue(ctx, fr);
                let inner_t = jsUndefined();
                if (wkfIsObj(c_doc)) {
                    inner_t = wkfCallMethod2(ctx, c_doc, "elementFromPoint", jsFloat(lx), jsFloat(ly));
                    if (!wkfIsObj(inner_t)) {
                        JS_FreeValue(ctx, inner_t);
                        inner_t = wkfGetStrProp(ctx, c_doc, "body");
                    }
                    if (!wkfIsObj(inner_t)) {
                        JS_FreeValue(ctx, inner_t);
                        inner_t = wkfGetStrProp(ctx, c_doc, "documentElement");
                    }
                }
                if (wkfIsObj(c_win)) {
                    JS_FreeValue(ctx, scroll_win);
                    scroll_win = JS_DupValue(ctx, c_win);
                }
                if (wkfIsObj(c_doc)) {
                    JS_FreeValue(ctx, scroll_doc);
                    scroll_doc = JS_DupValue(ctx, c_doc);
                }
                JS_FreeValue(ctx, cur);
                cur = inner_t;
            }
            JS_FreeValue(ctx, c_doc);
            JS_FreeValue(ctx, c_win);
        } else {
            const t_doc = wkfGetStrProp(ctx, cur, "ownerDocument");
            if (wkfIsObj(t_doc) && !wkfSameObj(t_doc, doc)) {
                let t_win = wkfGetStrProp(ctx, t_doc, "defaultView");
                if (!wkfIsObj(t_win)) {
                    JS_FreeValue(ctx, t_win);
                    const t_frame = wkfGetStrProp(ctx, t_doc, "_iframeElement");
                    t_win = wkfGetStrProp(ctx, t_frame, "_contentWindow");
                    JS_FreeValue(ctx, t_frame);
                }
                if (wkfIsObj(t_win)) {
                    JS_FreeValue(ctx, scroll_win);
                    scroll_win = JS_DupValue(ctx, t_win);
                }
                JS_FreeValue(ctx, t_win);
                JS_FreeValue(ctx, scroll_doc);
                scroll_doc = t_doc;
            } else {
                JS_FreeValue(ctx, t_doc);
            }
        }
        wkfFreeSlice(alloc, cur_tag);

        const doc_el = wkfGetStrProp(ctx, scroll_doc, "documentElement");
        const doc_body = wkfGetStrProp(ctx, scroll_doc, "body");
        defer JS_FreeValue(ctx, doc_el);
        defer JS_FreeValue(ctx, doc_body);

        let safety: i32 = 0;
        while (wkfIsObj(cur) && safety < 64) : (safety += 1) {
            if (wkfSameObj(cur, scroll_doc) || wkfSameObj(cur, doc_el) || wkfSameObj(cur, doc_body)) break;
            if (wkfGetNodeType(ctx, cur) == 1) {
                let cs = wkfGetComputedStyle(ctx, scroll_win, cur, null);
                if (!wkfIsObj(cs)) {
                    JS_FreeValue(ctx, cs);
                    cs = wkfGetComputedStyle(ctx, global, cur, null);
                }
                if (!wkfIsObj(cs)) {
                    JS_FreeValue(ctx, cs);
                    cs = wkfGetStrProp(ctx, cur, "style");
                }
                defer JS_FreeValue(ctx, cs);
                let ox = wkfGetPropSlice(ctx, alloc, cs, "overflowX");
                if (ox.len == 0) {
                    wkfFreeSlice(alloc, ox);
                    ox = wkfGetPropSlice(ctx, alloc, cs, "overflow");
                }
                let oy = wkfGetPropSlice(ctx, alloc, cs, "overflowY");
                if (oy.len == 0) {
                    wkfFreeSlice(alloc, oy);
                    oy = wkfGetPropSlice(ctx, alloc, cs, "overflow");
                }
                if ((wkfEql(ox, "auto") || wkfEql(ox, "scroll")) && rem_x != 0.0) {
                    const cw = wkfGetPropF64(ctx, cur, "clientWidth", 0.0);
                    const sw = wkfGetPropF64(ctx, cur, "scrollWidth", 0.0);
                    const max_x: f64? = if (cw > 0.0) @max(0.0, sw - cw) else null;
                    const cur_x = wkfGetPropF64(ctx, cur, "scrollLeft", 0.0);
                    const mv_x = wkfSnapWheelDelta(cur_x, rem_x, max_x, cell_x);
                    if (mv_x != 0.0) {
                        unsafe { * = JS_SetPropertyStr(ctx, cur, "scrollLeft", jsFloat(cur_x + mv_x)); }
                        const after_x = wkfGetPropF64(ctx, cur, "scrollLeft", cur_x);
                        rem_x -= (after_x - cur_x);
                    }
                }
                if ((wkfEql(oy, "auto") || wkfEql(oy, "scroll")) && rem_y != 0.0) {
                    const ch = wkfGetPropF64(ctx, cur, "clientHeight", 0.0);
                    const sh = wkfGetPropF64(ctx, cur, "scrollHeight", 0.0);
                    const max_y: f64? = if (ch > 0.0) @max(0.0, sh - ch) else null;
                    const cur_y = wkfGetPropF64(ctx, cur, "scrollTop", 0.0);
                    const mv_y = wkfSnapWheelDelta(cur_y, rem_y, max_y, cell_y);
                    if (mv_y != 0.0) {
                        unsafe { * = JS_SetPropertyStr(ctx, cur, "scrollTop", jsFloat(cur_y + mv_y)); }
                        const after_y = wkfGetPropF64(ctx, cur, "scrollTop", cur_y);
                        rem_y -= (after_y - cur_y);
                    }
                }
                wkfFreeSlice(alloc, ox);
                wkfFreeSlice(alloc, oy);

                let obx = wkfGetPropSlice(ctx, alloc, cs, "overscrollBehaviorX");
                if (obx.len == 0) {
                    wkfFreeSlice(alloc, obx);
                    obx = wkfGetPropSlice(ctx, alloc, cs, "overscrollBehavior");
                }
                let oby = wkfGetPropSlice(ctx, alloc, cs, "overscrollBehaviorY");
                if (oby.len == 0) {
                    wkfFreeSlice(alloc, oby);
                    oby = wkfGetPropSlice(ctx, alloc, cs, "overscrollBehavior");
                }
                if (wkfEql(obx, "contain") || wkfEql(obx, "none")) rem_x = 0.0;
                if (wkfEql(oby, "contain") || wkfEql(oby, "none")) rem_y = 0.0;
                wkfFreeSlice(alloc, obx);
                wkfFreeSlice(alloc, oby);
                if (rem_x == 0.0 && rem_y == 0.0) break;
            }
            let nxt = wkfGetStrProp(ctx, cur, "parentElement");
            if (!wkfIsObj(nxt)) {
                JS_FreeValue(ctx, nxt);
                nxt = wkfGetStrProp(ctx, cur, "parentNode");
            }
            if (!wkfIsObj(nxt)) {
                JS_FreeValue(ctx, nxt);
                nxt = wkfGetStrProp(ctx, cur, "host");
            }
            JS_FreeValue(ctx, cur);
            cur = nxt;
        }
        JS_FreeValue(ctx, cur);

        if (cell_x > 0.0) rem_x = @trunc(rem_x / cell_x) * cell_x;
        if (cell_y > 0.0) rem_y = @trunc(rem_y / cell_y) * cell_y;
        if (rem_x != 0.0 || rem_y != 0.0) {
            const sr = wkfCallMethod2(ctx, scroll_win, "scrollBy", jsFloat(rem_x), jsFloat(rem_y));
            JS_FreeValue(ctx, sr);
        }
    }

    const ret = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, ret, 0, jsFloat(wkfGetPropF64(ctx, global, "scrollX", 0.0)));
    * = JS_SetPropertyUint32(ctx, ret, 1, jsFloat(wkfGetPropF64(ctx, global, "scrollY", 0.0)));
    return ret;
}

@c (){
    "quickjs.h",
    fn JS_ValueToAtom(ctx: *JSContext, val: JSValue): u32;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *[*]JSPropertyEnum!, plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: [*]JSPropertyEnum!, len: u32);
    struct JSPropertyEnum {
        is_enumerable: i32,
        atom: u32,
    }
}

fn wkfMakeTouchObj(
    ctx: *JSContext,
    touch_ctor: JSValue,
    id: f64,
    target: JSValue,
    x: f64,
    y: f64,
    sx: f64,
    sy: f64,
    rx: f64,
    ry: f64,
    rot: f64,
    force: f64,
): JSValue {
    const init = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init, "identifier", jsFloat(id));
        * = JS_SetPropertyStr(ctx, init, "target", JS_DupValue(ctx, target));
        * = JS_SetPropertyStr(ctx, init, "clientX", jsFloat(x));
        * = JS_SetPropertyStr(ctx, init, "clientY", jsFloat(y));
        * = JS_SetPropertyStr(ctx, init, "screenX", jsFloat(x));
        * = JS_SetPropertyStr(ctx, init, "screenY", jsFloat(y));
        * = JS_SetPropertyStr(ctx, init, "pageX", jsFloat(x + sx));
        * = JS_SetPropertyStr(ctx, init, "pageY", jsFloat(y + sy));
        * = JS_SetPropertyStr(ctx, init, "radiusX", jsFloat(rx));
        * = JS_SetPropertyStr(ctx, init, "radiusY", jsFloat(ry));
        * = JS_SetPropertyStr(ctx, init, "rotationAngle", jsFloat(rot));
        * = JS_SetPropertyStr(ctx, init, "force", jsFloat(force));
    }
    if (JS_IsFunction(ctx, touch_ctor)) {
        let args: [1]JSValue = [init];
        const t = unsafe { JS_CallConstructor(ctx, touch_ctor, 1, &args) };
        JS_FreeValue(ctx, init);
        if (!jsIsException(t)) return t;
        wkfClearExc(ctx);
        return jsUndefined();
    }
    return init;
}

fn wkfGetActiveTouchesMap(ctx: *JSContext, global: JSValue): JSValue {
    let m = wkfGetStrProp(ctx, global, "__capsurf_active_touches");
    if (!wkfIsObj(m)) {
        JS_FreeValue(ctx, m);
        m = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_active_touches", JS_DupValue(ctx, m)); }
    }
    return m;
}

@c fn wkfDispatchTouchEventFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.page_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const cdp_type = if (argc > 0) wkfToSlice(ctx, alloc, unsafe { argv[0] }) else wkfOwnedSlice(alloc, "");
    defer wkfFreeSlice(alloc, cdp_type);

    let dom_type: []const u8 = "";
    if (wkfEql(cdp_type, "touchStart")) dom_type = "touchstart";
    else if (wkfEql(cdp_type, "touchMove")) dom_type = "touchmove";
    else if (wkfEql(cdp_type, "touchEnd")) dom_type = "touchend";
    else if (wkfEql(cdp_type, "touchCancel")) dom_type = "touchcancel";
    else return wkfMakeHandledObj(ctx, false);

    const doc = wkfGetDoc(ctx, global);
    defer JS_FreeValue(ctx, doc);
    let fallback_target = wkfGetStrProp(ctx, doc, "body");
    if (!wkfIsObj(fallback_target)) {
        JS_FreeValue(ctx, fallback_target);
        fallback_target = wkfGetStrProp(ctx, doc, "documentElement");
    }
    if (!wkfIsObj(fallback_target)) {
        JS_FreeValue(ctx, fallback_target);
        fallback_target = JS_DupValue(ctx, global);
    }
    defer JS_FreeValue(ctx, fallback_target);

    const pts_arg = if (argc > 1 && JS_IsArray(unsafe { argv[1] })) unsafe { argv[1] } else jsUndefined();
    const pts_len = wkfGetArrayLen(ctx, pts_arg);
    const mods = if (argc > 2) wkfToI32(ctx, unsafe { argv[2] }, 0) else 0;
    const sx = wkfGetPropF64(ctx, global, "scrollX", 0.0);
    const sy = wkfGetPropF64(ctx, global, "scrollY", 0.0);

    const touch_ctor = wkfGetEventCtor(ctx, global, "Touch");
    const touch_ev_ctor = wkfGetEventCtorFallback(ctx, global, "TouchEvent", "Event");
    defer JS_FreeValue(ctx, touch_ctor);
    defer JS_FreeValue(ctx, touch_ev_ctor);

    const active_map = wkfGetActiveTouchesMap(ctx, global);
    defer JS_FreeValue(ctx, active_map);

    let changed = ManagedVec<JSValue>.init(alloc);
    defer {
        for (ch_it of changed.items) JS_FreeValue(ctx, ch_it);
        changed.deinit();
    }

    if (wkfEql(cdp_type, "touchStart") || wkfEql(cdp_type, "touchMove")) {
        const is_move = wkfEql(cdp_type, "touchMove");
        let i: u32 = 0;
        while (i < pts_len) : (i += 1) {
            const pt = JS_GetPropertyUint32(ctx, pts_arg, i);
            const id = wkfGetPropF64(ctx, pt, "id", @as(f64, @floatFromInt(i)));
            const x = wkfGetPropF64(ctx, pt, "x", 0.0);
            const y = wkfGetPropF64(ctx, pt, "y", 0.0);
            const rx = wkfGetPropF64(ctx, pt, "radiusX", 1.0);
            const ry = wkfGetPropF64(ctx, pt, "radiusY", 1.0);
            const rot = wkfGetPropF64(ctx, pt, "rotationAngle", 0.0);
            const force = wkfGetPropF64(ctx, pt, "force", 1.0);
            JS_FreeValue(ctx, pt);

            let key_buf = OwnedBytes.init(alloc);
            key_buf.appendFmt("{d}", .{id}) catch {};
            const key_z = wkfDupeZ(alloc, if (key_buf.length() > 0) key_buf.asSlice() else "0");

            let tgt = jsUndefined();
            if (is_move) {
                if (kz := key_z) {
                    const prev = wkfGetStrProp(ctx, active_map, kz.ptr);
                    tgt = wkfGetStrProp(ctx, prev, "target");
                    JS_FreeValue(ctx, prev);
                }
            }
            if (!wkfIsObj(tgt)) {
                JS_FreeValue(ctx, tgt);
                tgt = wkfHitTestElement(ctx, global, x, y, jsUndefined(), 0);
            }
            if (!wkfIsObj(tgt)) {
                JS_FreeValue(ctx, tgt);
                tgt = JS_DupValue(ctx, fallback_target);
            }
            const t = wkfMakeTouchObj(ctx, touch_ctor, id, tgt, x, y, sx, sy, rx, ry, rot, force);
            JS_FreeValue(ctx, tgt);
            if (kz := key_z) {
                unsafe { * = JS_SetPropertyStr(ctx, active_map, kz.ptr, JS_DupValue(ctx, t)); }
                wkfFreeZ(alloc, kz);
            }
            changed.push(t) catch JS_FreeValue(ctx, t);
        }
    } else {
        if (pts_len == 0) {
            let ptab: [*]JSPropertyEnum! = undefined;
            let plen: u32 = 0;
            if (unsafe { JS_GetOwnPropertyNames(ctx, &ptab, &plen, active_map, 1) } == 0) {
                let ki: u32 = 0;
                while (ki < plen) : (ki += 1) {
                    const atom = unsafe { ptab[ki].atom };
                    const prev = JS_GetProperty(ctx, active_map, atom);
                    if (wkfIsObj(prev)) {
                        let tgt = wkfGetStrProp(ctx, prev, "target");
                        if (!wkfIsObj(tgt)) {
                            JS_FreeValue(ctx, tgt);
                            tgt = JS_DupValue(ctx, fallback_target);
                        }
                        const t = wkfMakeTouchObj(
                            ctx,
                            touch_ctor,
                            wkfGetPropF64(ctx, prev, "identifier", 0.0),
                            tgt,
                            wkfGetPropF64(ctx, prev, "clientX", 0.0),
                            wkfGetPropF64(ctx, prev, "clientY", 0.0),
                            sx,
                            sy,
                            wkfGetPropF64(ctx, prev, "radiusX", 1.0),
                            wkfGetPropF64(ctx, prev, "radiusY", 1.0),
                            wkfGetPropF64(ctx, prev, "rotationAngle", 0.0),
                            0.0,
                        );
                        JS_FreeValue(ctx, tgt);
                        changed.push(t) catch JS_FreeValue(ctx, t);
                    }
                    JS_FreeValue(ctx, prev);
                    * = JS_DeleteProperty(ctx, active_map, atom, 0);
                }
                JS_FreePropertyEnum(ctx, ptab, plen);
            }
        } else {
            let i: u32 = 0;
            while (i < pts_len) : (i += 1) {
                const pt = JS_GetPropertyUint32(ctx, pts_arg, i);
                const id = wkfGetPropF64(ctx, pt, "id", @as(f64, @floatFromInt(i)));
                let key_buf = OwnedBytes.init(alloc);
                key_buf.appendFmt("{d}", .{id}) catch {};
                const key_z = wkfDupeZ(alloc, if (key_buf.length() > 0) key_buf.asSlice() else "0");

                const prev = if (kz := key_z) wkfGetStrProp(ctx, active_map, kz.ptr) else jsUndefined();
                const x = wkfGetPropF64(ctx, pt, "x", wkfGetPropF64(ctx, prev, "clientX", 0.0));
                const y = wkfGetPropF64(ctx, pt, "y", wkfGetPropF64(ctx, prev, "clientY", 0.0));
                const rx = wkfGetPropF64(ctx, pt, "radiusX", wkfGetPropF64(ctx, prev, "radiusX", 1.0));
                const ry = wkfGetPropF64(ctx, pt, "radiusY", wkfGetPropF64(ctx, prev, "radiusY", 1.0));
                const rot = wkfGetPropF64(ctx, pt, "rotationAngle", wkfGetPropF64(ctx, prev, "rotationAngle", 0.0));
                const force = wkfGetPropF64(ctx, pt, "force", 0.0);

                let tgt = wkfGetStrProp(ctx, prev, "target");
                if (!wkfIsObj(tgt)) {
                    JS_FreeValue(ctx, tgt);
                    tgt = wkfHitTestElement(ctx, global, x, y, jsUndefined(), 0);
                }
                if (!wkfIsObj(tgt)) {
                    JS_FreeValue(ctx, tgt);
                    tgt = JS_DupValue(ctx, fallback_target);
                }
                const t = wkfMakeTouchObj(ctx, touch_ctor, id, tgt, x, y, sx, sy, rx, ry, rot, force);
                JS_FreeValue(ctx, tgt);
                JS_FreeValue(ctx, prev);
                JS_FreeValue(ctx, pt);
                if (kz := key_z) {
                    const atom = JS_NewAtom(ctx, kz.ptr);
                    * = JS_DeleteProperty(ctx, active_map, atom, 0);
                    JS_FreeAtom(ctx, atom);
                    wkfFreeZ(alloc, kz);
                }
                changed.push(t) catch JS_FreeValue(ctx, t);
            }
        }
    }

    const all_active = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, all_active);
    let all_items = ManagedVec<JSValue>.init(alloc);
    defer {
        for (a of all_items.items) JS_FreeValue(ctx, a);
        all_items.deinit();
    }
    let ptab2: [*]JSPropertyEnum! = undefined;
    let plen2: u32 = 0;
    if (unsafe { JS_GetOwnPropertyNames(ctx, &ptab2, &plen2, active_map, 1) } == 0) {
        let ki: u32 = 0;
        let idx: u32 = 0;
        while (ki < plen2) : (ki += 1) {
            const val = JS_GetProperty(ctx, active_map, unsafe { ptab2[ki].atom });
            if (wkfIsObj(val)) {
                * = JS_SetPropertyUint32(ctx, all_active, idx, JS_DupValue(ctx, val));
                all_items.push(val) catch JS_FreeValue(ctx, val);
                idx += 1;
            } else {
                JS_FreeValue(ctx, val);
            }
        }
        JS_FreePropertyEnum(ctx, ptab2, plen2);
    }

    const alt_k = (mods & 1) != 0;
    const ctrl_k = (mods & 2) != 0;
    const meta_k = (mods & 4) != 0;
    const shift_k = (mods & 8) != 0;
    const cancelable = !wkfEql(dom_type, "touchcancel");

    if (changed.items.len == 0) {
        const de_fn = wkfGetStrProp(ctx, fallback_target, "dispatchEvent");
        const is_fn = JS_IsFunction(ctx, de_fn);
        JS_FreeValue(ctx, de_fn);
        if (is_fn) {
            const tt = JS_NewArray(ctx);
            let ti: u32 = 0;
            for (a of all_items.items) {
                const at = wkfGetStrProp(ctx, a, "target");
                const same = wkfSameObj(at, fallback_target);
                JS_FreeValue(ctx, at);
                if (same) {
                    * = JS_SetPropertyUint32(ctx, tt, ti, JS_DupValue(ctx, a));
                    ti += 1;
                }
            }
            const ct = JS_NewArray(ctx);
            const opts = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(true));
                * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(cancelable));
                * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(true));
                * = JS_SetPropertyStr(ctx, opts, "view", JS_DupValue(ctx, global));
                * = JS_SetPropertyStr(ctx, opts, "touches", JS_DupValue(ctx, all_active));
                * = JS_SetPropertyStr(ctx, opts, "targetTouches", tt);
                * = JS_SetPropertyStr(ctx, opts, "changedTouches", ct);
                * = JS_SetPropertyStr(ctx, opts, "altKey", jsBool(alt_k));
                * = JS_SetPropertyStr(ctx, opts, "ctrlKey", jsBool(ctrl_k));
                * = JS_SetPropertyStr(ctx, opts, "metaKey", jsBool(meta_k));
                * = JS_SetPropertyStr(ctx, opts, "shiftKey", jsBool(shift_k));
            }
            const ev = wkfNewEvent2(ctx, touch_ev_ctor, dom_type, opts);
            JS_FreeValue(ctx, opts);
            * = wkfDispatchTrusted(ctx, global, fallback_target, ev);
            JS_FreeValue(ctx, ev);
        }
    } else {
        let targets = ManagedVec<JSValue>.init(alloc);
        defer {
            for (t of targets.items) JS_FreeValue(ctx, t);
            targets.deinit();
        }
        for (ch_it of changed.items) {
            let tgt = wkfGetStrProp(ctx, ch_it, "target");
            if (!wkfIsObj(tgt)) {
                JS_FreeValue(ctx, tgt);
                tgt = JS_DupValue(ctx, fallback_target);
            }
            let seen = false;
            for (existing of targets.items) {
                if (wkfSameObj(existing, tgt)) {
                    seen = true;
                    break;
                }
            }
            if (!seen) targets.push(tgt) catch JS_FreeValue(ctx, tgt);
            else JS_FreeValue(ctx, tgt);
        }

        for (tgt of targets.items) {
            const de_fn = wkfGetStrProp(ctx, tgt, "dispatchEvent");
            const is_fn = JS_IsFunction(ctx, de_fn);
            JS_FreeValue(ctx, de_fn);
            if (!is_fn) continue;

            const changed_for_tgt = JS_NewArray(ctx);
            let ci: u32 = 0;
            for (ch_it of changed.items) {
                let ct_v = wkfGetStrProp(ctx, ch_it, "target");
                if (!wkfIsObj(ct_v)) {
                    JS_FreeValue(ctx, ct_v);
                    ct_v = JS_DupValue(ctx, fallback_target);
                }
                const same = wkfSameObj(ct_v, tgt);
                JS_FreeValue(ctx, ct_v);
                if (same) {
                    * = JS_SetPropertyUint32(ctx, changed_for_tgt, ci, JS_DupValue(ctx, ch_it));
                    ci += 1;
                }
            }

            const target_touches = JS_NewArray(ctx);
            let ti: u32 = 0;
            for (a of all_items.items) {
                let at_v = wkfGetStrProp(ctx, a, "target");
                if (!wkfIsObj(at_v)) {
                    JS_FreeValue(ctx, at_v);
                    at_v = JS_DupValue(ctx, fallback_target);
                }
                const same = wkfSameObj(at_v, tgt);
                JS_FreeValue(ctx, at_v);
                if (same) {
                    * = JS_SetPropertyUint32(ctx, target_touches, ti, JS_DupValue(ctx, a));
                    ti += 1;
                }
            }

            const opts = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(true));
                * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(cancelable));
                * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(true));
                * = JS_SetPropertyStr(ctx, opts, "view", JS_DupValue(ctx, global));
                * = JS_SetPropertyStr(ctx, opts, "touches", JS_DupValue(ctx, all_active));
                * = JS_SetPropertyStr(ctx, opts, "targetTouches", target_touches);
                * = JS_SetPropertyStr(ctx, opts, "changedTouches", changed_for_tgt);
                * = JS_SetPropertyStr(ctx, opts, "altKey", jsBool(alt_k));
                * = JS_SetPropertyStr(ctx, opts, "ctrlKey", jsBool(ctrl_k));
                * = JS_SetPropertyStr(ctx, opts, "metaKey", jsBool(meta_k));
                * = JS_SetPropertyStr(ctx, opts, "shiftKey", jsBool(shift_k));
            }
            const ev = wkfNewEvent2(ctx, touch_ev_ctor, dom_type, opts);
            JS_FreeValue(ctx, opts);
            * = wkfDispatchTrusted(ctx, global, tgt, ev);
            JS_FreeValue(ctx, ev);
        }
    }

    return wkfMakeHandledObj(ctx, true);
}

// ============================================================================
// Entry Point & Installer
// ============================================================================

@c fn wkfPlaceCaretAtPointFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const target = unsafe { argv[0] };
    if (!wkfIsObj(target)) return jsUndefined();
    const x = wkfToF64(ctx, unsafe { argv[1] }, 0.0);
    const y = wkfToF64(ctx, unsafe { argv[2] }, 0.0);
    const has_detail = argc >= 4;
    const detail: i32 = if (has_detail) @as(i32, @intFromFloat(wkfToF64(ctx, unsafe { argv[3] }, 1.0))) else 1;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = wkfGetDoc(ctx, global);
    defer JS_FreeValue(ctx, doc);
    if (!wkfIsObj(doc)) return jsUndefined();
    const is_ce = wkfIsTargetContentEditable(ctx, target);
    if (!has_detail && !is_ce) return jsUndefined();
    const alloc = std.heap.page_allocator;
    if (wkfIsUserSelectNone(ctx, global, alloc, target)) return jsUndefined();
    let caret_node = jsNull();
    let caret_off: i32 = 0;
    let vis_line: i32 = -1;
    if (wkfFindClickCaretPosXY(ctx, global, alloc, target, x, y, &caret_node, &caret_off, &vis_line)) {
        defer JS_FreeValue(ctx, caret_node);
        const sel = wkfCallMethod0(ctx, doc, "getSelection");
        defer JS_FreeValue(ctx, sel);
        if (wkfIsObj(sel)) {
            if (detail <= 1) {
                wkfSelCollapse(ctx, sel, caret_node, caret_off);
                if (vis_line >= 0 && is_ce) {
                    let host = wkfFindEditingHost(ctx, target);
                    if (!wkfIsObj(host)) {
                        JS_FreeValue(ctx, host);
                        host = JS_DupValue(ctx, target);
                    }
                    unsafe {
                        * = JS_SetPropertyStr(ctx, host, "_ceVisLine", jsInt(vis_line));
                        * = JS_SetPropertyStr(ctx, host, "_ceLastNode", JS_DupValue(ctx, caret_node));
                        * = JS_SetPropertyStr(ctx, host, "_ceLastOff", jsInt(caret_off));
                    }
                    JS_FreeValue(ctx, host);
                }
            } else if (detail == 2 && wkfGetNodeType(ctx, caret_node) == 3) {
                const td = wkfGetTextData(ctx, alloc, caret_node);
                defer wkfFreeSlice(alloc, td);
                const u16_len = wkfUtf8U16Len(td);
                const co = @min(@as(u32, @intCast(if (caret_off < 0) 0 else caret_off)), u16_len);
                let ws: u32 = co;
                let we: u32 = co;
                const b_cur = wkfU16OffsetToByteIdx(td, co);
                if (b_cur < td.len) {
                    const d0 = wkfDecodeUtf8At(td, b_cur);
                    if (wkfIsDblClickWordChar(d0.cp)) {
                        let b_r = b_cur;
                        let u_r = co;
                        while (b_r < td.len) {
                            const dr = wkfDecodeUtf8At(td, b_r);
                            if (dr.byte_len == 0 || !wkfIsDblClickWordChar(dr.cp)) break;
                            b_r += dr.byte_len;
                            u_r += dr.u16_len;
                        }
                        we = u_r;
                        let b_scan: usize = 0;
                        let u_scan: u32 = 0;
                        let run_start: u32 = 0;
                        let in_run = false;
                        while (b_scan < b_cur) {
                            const ds = wkfDecodeUtf8At(td, b_scan);
                            if (ds.byte_len == 0) break;
                            if (wkfIsDblClickWordChar(ds.cp)) {
                                if (!in_run) {
                                    run_start = u_scan;
                                    in_run = true;
                                }
                            } else {
                                in_run = false;
                            }
                            b_scan += ds.byte_len;
                            u_scan += ds.u16_len;
                        }
                        if (in_run) ws = run_start;
                    }
                }
                const rng = wkfCallMethod0(ctx, doc, "createRange");
                defer JS_FreeValue(ctx, rng);
                if (wkfIsObj(rng)) {
                    const r1 = wkfCallMethod2(ctx, rng, "setStart", caret_node, jsInt(@as(i32, @intCast(ws))));
                    JS_FreeValue(ctx, r1);
                    const r2 = wkfCallMethod2(ctx, rng, "setEnd", caret_node, jsInt(@as(i32, @intCast(we))));
                    JS_FreeValue(ctx, r2);
                    const r3 = wkfCallMethod0(ctx, sel, "removeAllRanges");
                    JS_FreeValue(ctx, r3);
                    const r4 = wkfCallMethod1(ctx, sel, "addRange", rng);
                    JS_FreeValue(ctx, r4);
                    const r5 = wkfCallMethod1(ctx, global, "__capsurf_sel_set_directionless", sel);
                    JS_FreeValue(ctx, r5);
                }
            } else if (detail >= 3) {
                let blk = if (wkfGetNodeType(ctx, caret_node) == 1) JS_DupValue(ctx, caret_node) else wkfGetStrProp(ctx, caret_node, "parentNode");
                let guard: usize = 0;
                while (wkfIsObj(blk) && guard < 128) : (guard += 1) {
                    if (wkfGetNodeType(ctx, blk) == 1) {
                        const btag = wkfGetTagLower(ctx, alloc, blk);
                        const is_blk = wkfCEIsBlockTag(btag);
                        wkfFreeSlice(alloc, btag);
                        if (is_blk) break;
                    }
                    const bp = wkfGetStrProp(ctx, blk, "parentNode");
                    if (!wkfIsObj(bp) || wkfGetNodeType(ctx, bp) != 1) {
                        JS_FreeValue(ctx, bp);
                        break;
                    }
                    JS_FreeValue(ctx, blk);
                    blk = bp;
                }
                defer JS_FreeValue(ctx, blk);
                const rng = wkfCallMethod0(ctx, doc, "createRange");
                defer JS_FreeValue(ctx, rng);
                if (wkfIsObj(rng) && wkfIsObj(blk)) {
                    const r1 = wkfCallMethod1(ctx, rng, "selectNodeContents", blk);
                    JS_FreeValue(ctx, r1);
                    const r2 = wkfCallMethod0(ctx, sel, "removeAllRanges");
                    JS_FreeValue(ctx, r2);
                    const r3 = wkfCallMethod1(ctx, sel, "addRange", rng);
                    JS_FreeValue(ctx, r3);
                    const r4 = wkfCallMethod1(ctx, global, "__capsurf_sel_set_directionless", sel);
                    JS_FreeValue(ctx, r4);
                }
            }
            return jsBool(true);
        }
    }
    return jsUndefined();
}

@c fn installWindowKbdFocusFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    wkf_last_key_down_prevented = false;
    wkf_pointer_down_prevented = false;
    wkf_drag_sel_active = false;
    wkf_held_buttons_mask = 0;
    wkf_has_last_mouse = false;
    wkf_pseudo_epoch = -1.0;
    wkf_pseudo_has_rules = false;

    installNamedGlobalsHooks(ctx, global);
    installElementFromPointWrapper(ctx, global);

    const kbd_fn = JS_NewCFunction2(ctx, wkfDispatchKeyEventFn, "__capsurf_dispatch_key_event", 5, JS_CFUNC_generic, 0);
    wkfSetOnAllGlobals(ctx, global, "__capsurf_dispatch_key_event", kbd_fn);
    JS_FreeValue(ctx, kbd_fn);

    const pcp_fn = JS_NewCFunction2(ctx, wkfPlaceCaretAtPointFn, "__capsurf_place_caret_at_point", 3, JS_CFUNC_generic, 0);
    wkfSetOnAllGlobals(ctx, global, "__capsurf_place_caret_at_point", pcp_fn);
    JS_FreeValue(ctx, pcp_fn);

    const stk = wkfGetActiveWindowStack(ctx, global);
    JS_FreeValue(ctx, stk);

    const pm_fn = JS_NewCFunction2(ctx, wkfDispatchPostMessageFn, "__capsurf_postMessage", 4, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_postMessage", JS_DupValue(ctx, pm_fn)); }
    const gt = wkfGetStrProp(ctx, global, "globalThis");
    if (wkfIsObj(gt) && !wkfSameObj(gt, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, "__capsurf_postMessage", JS_DupValue(ctx, pm_fn)); }
    }
    JS_FreeValue(ctx, gt);
    JS_FreeValue(ctx, pm_fn);

    const wpm_fn = JS_NewCFunction2(ctx, wkfWindowPostMessageFn, "postMessage", 1, JS_CFUNC_generic, 0);
    wkfSetOnAllGlobals(ctx, global, "postMessage", wpm_fn);
    JS_FreeValue(ctx, wpm_fn);

    const eval_fn = JS_NewCFunction2(ctx, wkfEvalInIframeFn, "__capsurf_eval_in_iframe", 3, JS_CFUNC_generic, 0);
    wkfSetOnAllGlobals(ctx, global, "__capsurf_eval_in_iframe", eval_fn);
    JS_FreeValue(ctx, eval_fn);

    const act_fn = JS_NewCFunction2(ctx, wkfActivateClickedElementFn, "__capsurf_activate_clicked_element", 5, JS_CFUNC_generic, 0);
    wkfSetOnAllGlobals(ctx, global, "__capsurf_activate_clicked_element", act_fn);
    JS_FreeValue(ctx, act_fn);

    const mouse_fn = JS_NewCFunction2(ctx, wkfDispatchMouseEventFn, "__capsurf_dispatch_mouse_event", 7, JS_CFUNC_generic, 0);
    wkfSetOnAllGlobals(ctx, global, "__capsurf_dispatch_mouse_event", mouse_fn);
    JS_FreeValue(ctx, mouse_fn);

    const wheel_fn = JS_NewCFunction2(ctx, wkfDispatchWheelEventFn, "__capsurf_dispatch_wheel_event", 5, JS_CFUNC_generic, 0);
    wkfSetOnAllGlobals(ctx, global, "__capsurf_dispatch_wheel_event", wheel_fn);
    JS_FreeValue(ctx, wheel_fn);

    const touch_fn = JS_NewCFunction2(ctx, wkfDispatchTouchEventFn, "__capsurf_dispatch_touch_event", 3, JS_CFUNC_generic, 0);
    wkfSetOnAllGlobals(ctx, global, "__capsurf_dispatch_touch_event", touch_fn);
    JS_FreeValue(ctx, touch_fn);

    return jsUndefined();
}

pub fn registerWindowKbdFocus(ctx: *JSContext, global: JSValue) {
    const fn_val = JS_NewCFunction2(ctx, installWindowKbdFocusFn, "__capsurf_install_window_kbd_focus", 0, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_install_window_kbd_focus", fn_val); }
}
