import { OwnedBytes } from "cap:col";

// src/js/impl/html_forms_core_impl.cp
// Native CP implementation for HTMLFormElement, HTMLOptionElement, HTMLOptGroupElement,
// HTMLSelectElement, and HTMLTextAreaElement
// (aligned with src/js/shim/element/forms/form.js, select.js, textarea.js)

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsFunction,
    JS_IsArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewAtom,
    JS_FreeAtom,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_GetException,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_MarkValue,
    JS_GetGlobalObject,
    JS_GetRuntime,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    jsInt,
    jsFloat,
    jsBool,
    jsNull,
    jsUndefined,
    jsException,
    jsNewString,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlToBoolean,
} from "../webidl_runtime.cp";
import {
    htmlReflectGetStr,
    htmlReflectSetStr,
    htmlReflectGetBool,
    htmlReflectSetBool,
} from "./html_reflect_impl.cp";

@c {
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_GetPrototype(ctx: *JSContext, val: JSValue): JSValue;
    fn JS_CallConstructor2(ctx: *JSContext, func_obj: JSValue, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
}

const HTML_NS: []const u8 = "http://www.w3.org/1999/xhtml";

pub let g_forms_core_realm_state_class_id: u32 = 0;
pub let g_html_form_element_class_id: u32 = 0;
pub let g_html_option_element_class_id: u32 = 0;
pub let g_html_optgroup_element_class_id: u32 = 0;
pub let g_html_select_element_class_id: u32 = 0;
pub let g_html_textarea_element_class_id: u32 = 0;

struct FormsCoreRealmState {
    form_elements_map: JSValue,
    validity_cache: JSValue,
    orig_opt_set_attr: JSValue,
    orig_opt_remove_attr: JSValue,
    base_select_child_nodes_get: JSValue,
    form_ctor: JSValue,
    form_proto: JSValue,
    form_proxy: JSValue,
    option_ctor: JSValue,
    option_proto: JSValue,
    optgroup_ctor: JSValue,
    select_ctor: JSValue,
    select_proto: JSValue,
    textarea_ctor: JSValue,
    open_select_overlay: JSValue,
    open_select_el: JSValue,
    open_select_listener: JSValue,
    in_form_named_lookup: bool,
}

@c fn qjs_forms_core_realm_state_gc_mark(
    rt: *JSRuntime,
    val: JSValue,
    mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?,
) {
    if (ptr := JS_GetOpaque(val, g_forms_core_realm_state_class_id)) {
        const s = unsafe { @as(*FormsCoreRealmState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.form_elements_map, mark_func);
        JS_MarkValue(rt, s.validity_cache, mark_func);
        JS_MarkValue(rt, s.orig_opt_set_attr, mark_func);
        JS_MarkValue(rt, s.orig_opt_remove_attr, mark_func);
        JS_MarkValue(rt, s.base_select_child_nodes_get, mark_func);
        JS_MarkValue(rt, s.form_ctor, mark_func);
        JS_MarkValue(rt, s.form_proto, mark_func);
        JS_MarkValue(rt, s.form_proxy, mark_func);
        JS_MarkValue(rt, s.option_ctor, mark_func);
        JS_MarkValue(rt, s.option_proto, mark_func);
        JS_MarkValue(rt, s.optgroup_ctor, mark_func);
        JS_MarkValue(rt, s.select_ctor, mark_func);
        JS_MarkValue(rt, s.select_proto, mark_func);
        JS_MarkValue(rt, s.textarea_ctor, mark_func);
        JS_MarkValue(rt, s.open_select_overlay, mark_func);
        JS_MarkValue(rt, s.open_select_el, mark_func);
        JS_MarkValue(rt, s.open_select_listener, mark_func);
    }
}

@c fn qjs_forms_core_realm_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_forms_core_realm_state_class_id)) {
        const s = unsafe { @as(*FormsCoreRealmState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.form_elements_map);
        JS_FreeValueRT(rt, s.validity_cache);
        JS_FreeValueRT(rt, s.orig_opt_set_attr);
        JS_FreeValueRT(rt, s.orig_opt_remove_attr);
        JS_FreeValueRT(rt, s.base_select_child_nodes_get);
        JS_FreeValueRT(rt, s.form_ctor);
        JS_FreeValueRT(rt, s.form_proto);
        JS_FreeValueRT(rt, s.form_proxy);
        JS_FreeValueRT(rt, s.option_ctor);
        JS_FreeValueRT(rt, s.option_proto);
        JS_FreeValueRT(rt, s.optgroup_ctor);
        JS_FreeValueRT(rt, s.select_ctor);
        JS_FreeValueRT(rt, s.select_proto);
        JS_FreeValueRT(rt, s.textarea_ctor);
        JS_FreeValueRT(rt, s.open_select_overlay);
        JS_FreeValueRT(rt, s.open_select_el);
        JS_FreeValueRT(rt, s.open_select_listener);
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

// ============================================================================
// JS Value, Property & String Helpers
// ============================================================================

// Heap helpers for QuickJS C-string copies and opaque GC-finalized form state objects.
fn hfCAlloc(n: usize): ([]u8)? {
    return unsafe { std.heap.c_allocator.alloc(u8, n) } catch null;
}

fn hfCFree(s: []const u8) {
    unsafe { std.heap.c_allocator.free(s); }
}

fn fcIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn fcArgAt(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) {
        return unsafe { argv[@as(usize, @intCast(idx))] };
    }
    return jsUndefined();
}

fn fcCall0(ctx: *JSContext, func: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, func, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn fcCall1(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, func, this_val, 1, unsafe { @ptrCast(&args[0]) });
}

fn fcCall2(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, func, this_val, 2, unsafe { @ptrCast(&args[0]) });
}

fn fcCall3(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    let args: [3]JSValue = [a0, a1, a2];
    return JS_Call(ctx, func, this_val, 3, unsafe { @ptrCast(&args[0]) });
}

fn fcCall4(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue, a2: JSValue, a3: JSValue): JSValue {
    let args: [4]JSValue = [a0, a1, a2, a3];
    return JS_Call(ctx, func, this_val, 4, unsafe { @ptrCast(&args[0]) });
}

fn fcCallMethod0(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    if (!fcIsObj(obj)) return jsUndefined();
    const m = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, m);
    if (!JS_IsFunction(ctx, m)) return jsUndefined();
    return fcCall0(ctx, m, obj);
}

fn fcCallMethod1(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue): JSValue {
    if (!fcIsObj(obj)) return jsUndefined();
    const m = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, m);
    if (!JS_IsFunction(ctx, m)) return jsUndefined();
    return fcCall1(ctx, m, obj, a0);
}

fn fcCallMethod2(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    if (!fcIsObj(obj)) return jsUndefined();
    const m = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, m);
    if (!JS_IsFunction(ctx, m)) return jsUndefined();
    return fcCall2(ctx, m, obj, a0, a1);
}

fn fcSetProp(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, val: JSValue) {
    if (!fcIsObj(obj)) {
        JS_FreeValue(ctx, val);
        return;
    }
    * = unsafe { JS_SetPropertyStr(ctx, obj, name, val) };
}

fn fcDeleteProp(ctx: *JSContext, obj: JSValue, name: [*:0]const u8) {
    if (!fcIsObj(obj)) return;
    const atom = unsafe { JS_NewAtom(ctx, name) };
    * = unsafe { JS_DeleteProperty(ctx, obj, atom, 0) };
    JS_FreeAtom(ctx, atom);
}

fn fcNewGlobal0(ctx: *JSContext, ctor_name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_CallConstructor(ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn fcNewGlobal1(ctx: *JSContext, ctor_name: [*:0]const u8, a0: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
}

fn fcNewGlobal2(ctx: *JSContext, ctor_name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return JS_CallConstructor(ctx, ctor, 2, unsafe { @ptrCast(&args[0]) });
}

fn fcGetRealmState(ctx: *JSContext): (*FormsCoreRealmState)? {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_forms_core_realm_state") };
    defer JS_FreeValue(ctx, holder);
    if (jsIsUndefined(holder) || jsIsNull(holder)) return null;
    if (ptr := JS_GetOpaque(holder, g_forms_core_realm_state_class_id)) {
        return unsafe { @as(*FormsCoreRealmState, @ptrCast(ptr)) };
    }
    return null;
}

fn fcJsValToAlloc(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const c_ptr = unsafe { JS_ToCStringLen2(ctx, &len, val, 0) };
    if (c_ptr == null) return null;
    defer JS_FreeCString(ctx, c_ptr);
    const buf = hfCAlloc(len) orelse return null;
    if (len > 0) {
        const src = unsafe { @as([*]const u8, @ptrCast(c_ptr))[0..len] };
        @memcpy(buf, src);
    }
    return buf;
}

fn fcGetPropAlloc(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): ([]u8)? {
    if (!fcIsObj(obj)) return null;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return null;
    return fcJsValToAlloc(ctx, v);
}

fn fcGetPropBool(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    if (!fcIsObj(obj)) return false;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    return webidlToBoolean(ctx, v);
}

fn fcGetPropI32(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, fallback: i32): i32 {
    if (!fcIsObj(obj)) return fallback;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return fallback;
    let out: i32 = fallback;
    if (unsafe { JS_ToInt32(ctx, &out, v) } != 0) return fallback;
    return out;
}

fn fcGetPropU32(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): u32 {
    if (!fcIsObj(obj) && obj.tag != -7) return 0;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    let out: i32 = 0;
    if (unsafe { JS_ToInt32(ctx, &out, v) } != 0) return 0;
    if (out < 0) return 0;
    return @as(u32, @intCast(out));
}

fn fcAsciiLowerLen(src: []const u8, out: []u8): usize {
    const n = if (src.len < out.len) src.len else out.len;
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const c = src[i];
        out[i] = if (c >= 'A' && c <= 'Z') c + 32 else c;
    }
    return n;
}

fn fcAsciiLowerBuf(src: []const u8, out: []u8): []const u8 {
    const n = fcAsciiLowerLen(src, out);
    return out[0..n];
}

fn fcAsciiEqIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        const ca = if (a[i] >= 'A' && a[i] <= 'Z') a[i] + 32 else a[i];
        const cb = if (b[i] >= 'A' && b[i] <= 'Z') b[i] + 32 else b[i];
        if (ca != cb) return false;
    }
    return true;
}

fn fcAsciiStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return fcAsciiEqIgnoreCase(s[0..prefix.len], prefix);
}

fn fcTrimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && (s[start] == ' ' || s[start] == '\t' || s[start] == '\n' || s[start] == '\r' || s[start] == '\x0c')) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\n' || s[end - 1] == '\r' || s[end - 1] == '\x0c')) : (end -= 1) {}
    return s[start..end];
}

fn fcGetTagLowerLen(ctx: *JSContext, el: JSValue, buf: []u8): usize {
    if (!fcIsObj(el)) return 0;
    const tv = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    defer JS_FreeValue(ctx, tv);
    if (!jsIsNull(tv) && !jsIsUndefined(tv)) {
        if (s := fcJsValToAlloc(ctx, tv)) {
            const n = fcAsciiLowerLen(s, buf);
            hfCFree(s);
            return n;
        }
    }
    const lv = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
    defer JS_FreeValue(ctx, lv);
    if (!jsIsNull(lv) && !jsIsUndefined(lv)) {
        if (s := fcJsValToAlloc(ctx, lv)) {
            const n = fcAsciiLowerLen(s, buf);
            hfCFree(s);
            return n;
        }
    }
    return 0;
}

fn fcIsTag(ctx: *JSContext, el: JSValue, expected: []const u8): bool {
    let buf: [32]u8 = [0; 32];
    const n = fcGetTagLowerLen(ctx, el, buf[0..]);
    return std.mem.eql(u8, buf[0..n], expected);
}

fn fcHasAttr(ctx: *JSContext, el: JSValue, name: [*:0]const u8): bool {
    const k = jsNewString(ctx, std.mem.span(name));
    defer JS_FreeValue(ctx, k);
    const res = fcCallMethod1(ctx, el, "hasAttribute", k);
    defer JS_FreeValue(ctx, res);
    return webidlToBoolean(ctx, res);
}

fn fcGetAttrVal(ctx: *JSContext, el: JSValue, name: [*:0]const u8): JSValue {
    const k = jsNewString(ctx, std.mem.span(name));
    defer JS_FreeValue(ctx, k);
    return fcCallMethod1(ctx, el, "getAttribute", k);
}

fn fcSetAttrStr(ctx: *JSContext, el: JSValue, name: [*:0]const u8, val: []const u8) {
    const k = jsNewString(ctx, std.mem.span(name));
    const v = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, k);
    defer JS_FreeValue(ctx, v);
    const res = fcCallMethod2(ctx, el, "setAttribute", k, v);
    JS_FreeValue(ctx, res);
}

fn fcRemoveAttr(ctx: *JSContext, el: JSValue, name: [*:0]const u8) {
    const k = jsNewString(ctx, std.mem.span(name));
    defer JS_FreeValue(ctx, k);
    const res = fcCallMethod1(ctx, el, "removeAttribute", k);
    JS_FreeValue(ctx, res);
}

fn fcIsSameElement(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (!fcIsObj(a) || !fcIsObj(b)) return false;
    if (a.u.uint64 == b.u.uint64) return true;
    const na = unsafe { JS_GetPropertyStr(ctx, a, "_nid") };
    defer JS_FreeValue(ctx, na);
    const nb = unsafe { JS_GetPropertyStr(ctx, b, "_nid") };
    defer JS_FreeValue(ctx, nb);
    if (na.tag == JS_TAG_INT && nb.tag == JS_TAG_INT) {
        let ia: i32 = 0;
        let ib: i32 = 0;
        if (unsafe { JS_ToInt32(ctx, &ia, na) } == 0 && unsafe { JS_ToInt32(ctx, &ib, nb) } == 0) {
            if (ia > 0 && ia == ib) return true;
        }
    }
    return false;
}

fn fcUpgradeElement(ctx: *JSContext, el: JSValue): JSValue {
    if (!fcIsObj(el)) return JS_DupValue(ctx, el);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const up = unsafe { JS_GetPropertyStr(ctx, g, "upgradeElement") };
    defer JS_FreeValue(ctx, up);
    if (JS_IsFunction(ctx, up)) {
        const res = fcCall1(ctx, up, g, el);
        if (fcIsObj(res)) return res;
        JS_FreeValue(ctx, res);
    }
    return JS_DupValue(ctx, el);
}

fn fcMakeHtmlCollection(ctx: *JSContext, getter_fn: JSValue, target_opt: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let make_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_makeHtmlCollection") };
    if (!JS_IsFunction(ctx, make_fn)) {
        JS_FreeValue(ctx, make_fn);
        make_fn = unsafe { JS_GetPropertyStr(ctx, g, "makeHtmlCollection") };
    }
    defer JS_FreeValue(ctx, make_fn);
    if (JS_IsFunction(ctx, make_fn)) {
        if (fcIsObj(target_opt)) {
            return fcCall2(ctx, make_fn, g, getter_fn, target_opt);
        }
        return fcCall1(ctx, make_fn, g, getter_fn);
    }
    return fcCall0(ctx, getter_fn, g);
}

fn fcDispatchTrustedEvent(ctx: *JSContext, target: JSValue, evt: JSValue): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let d_fn = unsafe { JS_GetPropertyStr(ctx, g, "dispatchTrustedEvent") };
    if (!JS_IsFunction(ctx, d_fn)) {
        JS_FreeValue(ctx, d_fn);
        d_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_dispatchTrustedEvent") };
    }
    defer JS_FreeValue(ctx, d_fn);
    if (JS_IsFunction(ctx, d_fn)) {
        const res = fcCall2(ctx, d_fn, g, target, evt);
        defer JS_FreeValue(ctx, res);
        return webidlToBoolean(ctx, res);
    }
    const res = fcCallMethod1(ctx, target, "dispatchEvent", evt);
    defer JS_FreeValue(ctx, res);
    return webidlToBoolean(ctx, res);
}

fn fcSetGlobalOnAll(ctx: *JSContext, global_obj: JSValue, name: [*:0]const u8, val: JSValue, also_window: bool) {
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name, JS_DupValue(ctx, val), JS_PROP_C_W_E); }
    const gt = unsafe { JS_GetPropertyStr(ctx, global_obj, "globalThis") };
    if (fcIsObj(gt)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, gt, name, JS_DupValue(ctx, val), JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, gt);
    if (also_window) {
        const win = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
        if (fcIsObj(win)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, win, name, JS_DupValue(ctx, val), JS_PROP_C_W_E); }
        }
        JS_FreeValue(ctx, win);
    }
}

// ============================================================================
// Form Association & Control Discovery
// ============================================================================

fn isFormListedTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "button") ||
        std.mem.eql(u8, tag, "fieldset") ||
        std.mem.eql(u8, tag, "input") ||
        std.mem.eql(u8, tag, "object") ||
        std.mem.eql(u8, tag, "output") ||
        std.mem.eql(u8, tag, "select") ||
        std.mem.eql(u8, tag, "textarea");
}

fn fcIsFormAssociatedCustomElement(ctx: *JSContext, el: JSValue, tag: []const u8): bool {
    if (std.mem.indexOfScalar(u8, tag, '-') == null) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctor = unsafe { JS_GetPropertyStr(ctx, el, "constructor") };
    if (fcIsObj(ctor)) {
        const def_by_ctor = fcCallMethod1(ctx, global, "__capsurf_getCustomElementByCtor", ctor);
        JS_FreeValue(ctx, ctor);
        if (fcIsObj(def_by_ctor)) {
            const fa_v = unsafe { JS_GetPropertyStr(ctx, def_by_ctor, "formAssociated") };
            const is_fa = webidlToBoolean(ctx, fa_v);
            JS_FreeValue(ctx, fa_v);
            JS_FreeValue(ctx, def_by_ctor);
            return is_fa;
        }
        JS_FreeValue(ctx, def_by_ctor);
    } else {
        JS_FreeValue(ctx, ctor);
    }

    const tag_js = jsNewString(ctx, tag);
    const def_by_tag = fcCallMethod1(ctx, global, "__capsurf_getCustomElementDefinition", tag_js);
    JS_FreeValue(ctx, tag_js);
    if (fcIsObj(def_by_tag)) {
        const fa_v = unsafe { JS_GetPropertyStr(ctx, def_by_tag, "formAssociated") };
        const is_fa = webidlToBoolean(ctx, fa_v);
        JS_FreeValue(ctx, fa_v);
        JS_FreeValue(ctx, def_by_tag);
        return is_fa;
    }
    JS_FreeValue(ctx, def_by_tag);
    return false;
}

fn isFormListed(ctx: *JSContext, el: JSValue): bool {
    if (!fcIsObj(el)) return false;
    if (fcGetPropI32(ctx, el, "nodeType", 0) != 1) return false;
    let buf: [128]u8 = [0; 128];
    const n = fcGetTagLowerLen(ctx, el, buf[0..]);
    const tag = buf[0..n];
    if (isFormListedTag(tag)) return true;
    return fcIsFormAssociatedCustomElement(ctx, el, tag);
}

fn walkFindFormById(ctx: *JSContext, node: JSValue, target_id: []const u8): JSValue {
    if (!fcIsObj(node)) return jsNull();
    let child = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    while (fcIsObj(child)) {
        if (fcGetPropI32(ctx, child, "nodeType", 0) == 1) {
            if (fcIsTag(ctx, child, "form")) {
                const id_v = fcGetAttrVal(ctx, child, "id");
                const matched = blk: {
                    defer JS_FreeValue(ctx, id_v);
                    if (jsIsNull(id_v) || jsIsUndefined(id_v)) break :blk false;
                    if (id_s := fcJsValToAlloc(ctx, id_v)) {
                        defer hfCFree(id_s);
                        break :blk std.mem.eql(u8, id_s, target_id);
                    }
                    break :blk false;
                };
                if (matched) return child;
            }
            const found = walkFindFormById(ctx, child, target_id);
            if (fcIsObj(found)) {
                JS_FreeValue(ctx, child);
                return found;
            }
            JS_FreeValue(ctx, found);
        }
        const next = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
    return jsNull();
}

fn walkFindFormByNid(ctx: *JSContext, node: JSValue, target_nid: i32): JSValue {
    if (!fcIsObj(node)) return jsNull();
    let child = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    while (fcIsObj(child)) {
        if (fcGetPropI32(ctx, child, "nodeType", 0) == 1) {
            if (fcGetPropI32(ctx, child, "_nid", 0) == target_nid && fcIsTag(ctx, child, "form")) {
                return child;
            }
            const found = walkFindFormByNid(ctx, child, target_nid);
            if (fcIsObj(found)) {
                JS_FreeValue(ctx, child);
                return found;
            }
            JS_FreeValue(ctx, found);
        }
        const next = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
    return jsNull();
}

fn fcFindAssociatedForm(ctx: *JSContext, element: JSValue): JSValue {
    if (!fcIsObj(element)) return jsNull();
    if (fcHasAttr(ctx, element, "form")) {
        const ic = unsafe { JS_GetPropertyStr(ctx, element, "isConnected") };
        const is_conn = JS_ToBool(ctx, ic) > 0;
        JS_FreeValue(ctx, ic);
        if (!is_conn) return jsNull();
        const form_attr_v = fcGetAttrVal(ctx, element, "form");
        defer JS_FreeValue(ctx, form_attr_v);
        if (jsIsNull(form_attr_v) || jsIsUndefined(form_attr_v)) return jsNull();
        const form_id = fcJsValToAlloc(ctx, form_attr_v) ?? return jsNull();
        defer hfCFree(form_id);
        if (form_id.len == 0) return jsNull();

        const root = fcCallMethod0(ctx, element, "getRootNode");
        defer JS_FreeValue(ctx, root);
        if (fcIsObj(root)) {
            const get_by_id = unsafe { JS_GetPropertyStr(ctx, root, "getElementById") };
            defer JS_FreeValue(ctx, get_by_id);
            if (JS_IsFunction(ctx, get_by_id)) {
                const f = fcCall1(ctx, get_by_id, root, form_attr_v);
                if (fcIsObj(f)) {
                    if (fcIsTag(ctx, f, "form")) {
                        return f;
                    }
                }
                JS_FreeValue(ctx, f);
                return jsNull();
            }
        }
        let walk_root = if (fcIsObj(root)) JS_DupValue(ctx, root) else JS_DupValue(ctx, element);
        if (!fcIsObj(root)) {
            while (true) {
                const p = unsafe { JS_GetPropertyStr(ctx, walk_root, "parentNode") };
                if (!fcIsObj(p)) {
                    JS_FreeValue(ctx, p);
                    break;
                }
                JS_FreeValue(ctx, walk_root);
                walk_root = p;
            }
        }
        defer JS_FreeValue(ctx, walk_root);
        return walkFindFormById(ctx, walk_root, form_id);
    }

    let curr = unsafe { JS_GetPropertyStr(ctx, element, "parentElement") };
    if (!fcIsObj(curr)) {
        JS_FreeValue(ctx, curr);
        curr = unsafe { JS_GetPropertyStr(ctx, element, "parentNode") };
    }
    while (fcIsObj(curr)) {
        if (fcIsTag(ctx, curr, "form")) {
            return curr;
        }
        let next = unsafe { JS_GetPropertyStr(ctx, curr, "parentElement") };
        if (!fcIsObj(next)) {
            JS_FreeValue(ctx, next);
            next = unsafe { JS_GetPropertyStr(ctx, curr, "parentNode") };
        }
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    const pfo_nid = fcGetPropI32(ctx, element, "_parserFormOwner", 0);
    if (pfo_nid > 0) {
        const ic = unsafe { JS_GetPropertyStr(ctx, element, "isConnected") };
        const is_conn = JS_ToBool(ctx, ic) > 0;
        JS_FreeValue(ctx, ic);
        if (is_conn) {
            const root = fcCallMethod0(ctx, element, "getRootNode");
            defer JS_FreeValue(ctx, root);
            if (fcIsObj(root)) {
                const found = walkFindFormByNid(ctx, root, pfo_nid);
                if (fcIsObj(found)) return found;
                JS_FreeValue(ctx, found);
            }
        }
    }
    return jsNull();
}

fn walkCollectFormControls(ctx: *JSContext, node: JSValue, form: JSValue, arr: JSValue, out_len: *u32) {
    if (!fcIsObj(node)) return;
    let child = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    while (fcIsObj(child)) {
        if (fcGetPropI32(ctx, child, "nodeType", 0) == 1) {
            if (isFormListed(ctx, child)) {
                const assoc = fcFindAssociatedForm(ctx, child);
                const same = fcIsSameElement(ctx, assoc, form);
                JS_FreeValue(ctx, assoc);
                if (same) {
                    * = JS_SetPropertyUint32(ctx, arr, out_len.*, JS_DupValue(ctx, child));
                    out_len.* += 1;
                }
            }
            walkCollectFormControls(ctx, child, form, arr, out_len);
        }
        const next = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
}

fn collectFormControls(ctx: *JSContext, form: JSValue): JSValue {
    const arr = JS_NewArray(ctx);
    if (!fcIsObj(form)) return arr;

    const form_id = fcGetAttrVal(ctx, form, "id");
    const has_id = blk: {
        defer JS_FreeValue(ctx, form_id);
        if (jsIsNull(form_id) || jsIsUndefined(form_id)) break :blk false;
        break :blk webidlToBoolean(ctx, form_id);
    };

    let root = JS_DupValue(ctx, form);
    if (has_id) {
        while (true) {
            const p = unsafe { JS_GetPropertyStr(ctx, root, "parentNode") };
            if (!fcIsObj(p)) {
                JS_FreeValue(ctx, p);
                break;
            }
            JS_FreeValue(ctx, root);
            root = p;
        }
    }
    defer JS_FreeValue(ctx, root);

    let len: u32 = 0;
    walkCollectFormControls(ctx, root, form, arr, &len);
    return arr;
}

// ============================================================================
// Constraint Validation Helpers (shared by select & textarea)
// ============================================================================

fn fcIsControlDisabled(ctx: *JSContext, control: JSValue): bool {
    if (fcGetPropBool(ctx, control, "disabled")) return true;
    return fcHasAttr(ctx, control, "disabled");
}

fn fcIsDisabledByAncestorFieldset(ctx: *JSContext, control: JSValue): bool {
    let cur = unsafe { JS_GetPropertyStr(ctx, control, "parentNode") };
    let prev = JS_DupValue(ctx, control);
    while (fcIsObj(cur)) {
        const is_fs = fcIsTag(ctx, cur, "fieldset");
        if (is_fs && fcHasAttr(ctx, cur, "disabled")) {
            let in_first_legend = false;
            let ch = unsafe { JS_GetPropertyStr(ctx, cur, "firstChild") };
            while (fcIsObj(ch)) {
                if (fcGetPropI32(ctx, ch, "nodeType", 0) == 1) {
                    if (fcIsTag(ctx, ch, "legend")) {
                        const contains_res = fcCallMethod1(ctx, ch, "contains", prev);
                        const c_bool = webidlToBoolean(ctx, contains_res);
                        in_first_legend = c_bool || fcIsSameElement(ctx, ch, prev);
                        JS_FreeValue(ctx, contains_res);
                        JS_FreeValue(ctx, ch);
                        break;
                    }
                }
                const nxt = unsafe { JS_GetPropertyStr(ctx, ch, "nextSibling") };
                JS_FreeValue(ctx, ch);
                ch = nxt;
            }
            if (!fcIsObj(ch)) JS_FreeValue(ctx, ch);
            if (!in_first_legend) {
                JS_FreeValue(ctx, cur);
                JS_FreeValue(ctx, prev);
                return true;
            }
        }
        JS_FreeValue(ctx, prev);
        prev = cur;
        cur = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
    }
    JS_FreeValue(ctx, cur);
    JS_FreeValue(ctx, prev);
    return false;
}

fn fcHasAncestorDatalist(ctx: *JSContext, control: JSValue): bool {
    let cur = unsafe { JS_GetPropertyStr(ctx, control, "parentNode") };
    while (fcIsObj(cur)) {
        if (fcIsTag(ctx, cur, "datalist")) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const nxt = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn fcComputeWillValidate(ctx: *JSContext, control: JSValue): bool {
    if (!fcIsObj(control)) return false;
    let tag_buf: [32]u8 = [0; 32];
    const tag_n = fcGetTagLowerLen(ctx, control, tag_buf[0..]);
    const tag = tag_buf[0..tag_n];
    if (std.mem.eql(u8, tag, "textarea")) {
        if (fcIsControlDisabled(ctx, control)) return false;
        if (fcGetPropBool(ctx, control, "readOnly")) return false;
    } else if (std.mem.eql(u8, tag, "select")) {
        if (fcIsControlDisabled(ctx, control)) return false;
    } else {
        return false;
    }
    if (fcIsDisabledByAncestorFieldset(ctx, control)) return false;
    if (fcHasAncestorDatalist(ctx, control)) return false;
    return true;
}

struct FcValidityFlags {
    value_missing: bool,
    too_long: bool,
    too_short: bool,
    custom_error: bool,
    valid: bool,
}

fn fcComputeValidityFlags(ctx: *JSContext, control: JSValue): FcValidityFlags {
    let f = FcValidityFlags{
        value_missing: false,
        too_long: false,
        too_short: false,
        custom_error: false,
        valid: true,
    };
    if (!fcIsObj(control)) return f;

    const cvm = unsafe { JS_GetPropertyStr(ctx, control, "_customValidityMessage") };
    if (webidlToBoolean(ctx, cvm)) f.custom_error = true;
    JS_FreeValue(ctx, cvm);

    let tag_buf: [32]u8 = [0; 32];
    const tag_n = fcGetTagLowerLen(ctx, control, tag_buf[0..]);
    const tag = tag_buf[0..tag_n];
    if (std.mem.eql(u8, tag, "textarea")) {
        const dis = fcIsControlDisabled(ctx, control);
        const ro = if (dis) false else fcGetPropBool(ctx, control, "readOnly");
        if (!dis && !ro) {
            const val_v = unsafe { JS_GetPropertyStr(ctx, control, "value") };
            defer JS_FreeValue(ctx, val_v);
            const val_s = fcJsValToAlloc(ctx, val_v) ?? "";
            const is_alloc = !jsIsNull(val_v) && !jsIsUndefined(val_v);
            defer if (is_alloc) hfCFree(val_s);
            if (fcGetPropBool(ctx, control, "required") && val_s.len == 0) {
                f.value_missing = true;
            }
            if (fcGetPropBool(ctx, control, "_userEdited")) {
                const vlen = fcGetPropU32(ctx, val_v, "length");
                const ml = fcGetPropI32(ctx, control, "maxLength", -1);
                if (ml >= 0 && vlen > @as(u32, @intCast(ml))) f.too_long = true;
                const mn = fcGetPropI32(ctx, control, "minLength", -1);
                if (mn >= 0 && vlen > 0 && vlen < @as(u32, @intCast(mn))) f.too_short = true;
            }
        }
    } else if (std.mem.eql(u8, tag, "select")) {
        if (fcGetPropBool(ctx, control, "required")) {
            const val_v = unsafe { JS_GetPropertyStr(ctx, control, "value") };
            defer JS_FreeValue(ctx, val_v);
            if (jsIsNull(val_v) || jsIsUndefined(val_v)) {
                f.value_missing = true;
            } else if (s := fcJsValToAlloc(ctx, val_v)) {
                defer hfCFree(s);
                if (s.len == 0) f.value_missing = true;
            }
        }
    }
    f.valid = !(f.value_missing || f.too_long || f.too_short || f.custom_error);
    return f;
}

@c fn qjs_fc_get_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return jsBool(fcComputeWillValidate(ctx, this_val));
}

@c fn qjs_fc_get_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (rs := fcGetRealmState(ctx)) {
        if (fcIsObj(rs.validity_cache) && fcIsObj(this_val)) {
            const cached = fcCallMethod1(ctx, rs.validity_cache, "get", this_val);
            if (!jsIsUndefined(cached) && !jsIsNull(cached)) return cached;
            JS_FreeValue(ctx, cached);
        }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const make_fn = unsafe { JS_GetPropertyStr(ctx, g, "makeValidityState") };
    defer JS_FreeValue(ctx, make_fn);
    let st = if (JS_IsFunction(ctx, make_fn)) fcCall1(ctx, make_fn, jsUndefined(), this_val) else JS_NewObject(ctx);
    if (jsIsUndefined(st) || jsIsException(st)) {
        if (jsIsException(st)) JS_FreeValue(ctx, st);
        st = JS_NewObject(ctx);
    }
    if (fcIsObj(st) && fcIsObj(this_val)) {
        if (rs := fcGetRealmState(ctx)) {
            if (fcIsObj(rs.validity_cache)) {
                const res = fcCallMethod2(ctx, rs.validity_cache, "set", this_val, st);
                JS_FreeValue(ctx, res);
            }
        }
    }
    return st;
}

@c fn qjs_fc_get_validation_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcComputeWillValidate(ctx, this_val)) return jsNewString(ctx, "");
    const f = fcComputeValidityFlags(ctx, this_val);
    if (f.valid) return jsNewString(ctx, "");
    if (f.custom_error) {
        const cvm = unsafe { JS_GetPropertyStr(ctx, this_val, "_customValidityMessage") };
        if (!jsIsUndefined(cvm) && !jsIsNull(cvm) && webidlToBoolean(ctx, cvm)) return cvm;
        JS_FreeValue(ctx, cvm);
    }
    if (f.value_missing) {
        if (fcIsTag(ctx, this_val, "select")) return jsNewString(ctx, "Please select an item in the list.");
        return jsNewString(ctx, "Please fill out this field.");
    }
    if (f.too_long) return jsNewString(ctx, "Please shorten this text.");
    if (f.too_short) return jsNewString(ctx, "Please lengthen this text.");
    return jsNewString(ctx, "");
}

@c fn qjs_fc_set_custom_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const msg_v = fcArgAt(argc, argv, 0);
    if (jsIsNull(msg_v) || jsIsUndefined(msg_v)) {
        fcSetProp(ctx, this_val, "_customValidityMessage", jsNewString(ctx, ""));
        return jsUndefined();
    }
    const s = fcJsValToAlloc(ctx, msg_v) ?? return jsUndefined();
    defer hfCFree(s);
    fcSetProp(ctx, this_val, "_customValidityMessage", jsNewString(ctx, s));
    return jsUndefined();
}

@c fn qjs_fc_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcComputeWillValidate(ctx, this_val)) return jsBool(true);
    const val_v = unsafe { JS_GetPropertyStr(ctx, this_val, "validity") };
    defer JS_FreeValue(ctx, val_v);
    const is_valid = fcGetPropBool(ctx, val_v, "valid");
    if (!is_valid) {
        const opts = JS_NewObject(ctx);
        fcSetProp(ctx, opts, "bubbles", jsBool(false));
        fcSetProp(ctx, opts, "cancelable", jsBool(true));
        const ev_type = jsNewString(ctx, "invalid");
        const evt = fcNewGlobal2(ctx, "Event", ev_type, opts);
        JS_FreeValue(ctx, ev_type);
        JS_FreeValue(ctx, opts);
        if (fcIsObj(evt)) {
            * = fcDispatchTrustedEvent(ctx, this_val, evt);
        }
        JS_FreeValue(ctx, evt);
        return jsBool(false);
    }
    return jsBool(true);
}

@c fn qjs_fc_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return qjs_fc_check_validity(ctx, this_val, argc, argv);
}

// ============================================================================
// Select & Option State Helpers
// ============================================================================

fn getSelectStateMap(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    const holder = if (fcIsObj(gt)) gt else JS_DupValue(ctx, g);
    defer JS_FreeValue(ctx, holder);
    let m = unsafe { JS_GetPropertyStr(ctx, holder, "__capsurf_selectState") };
    if (!fcIsObj(m)) {
        JS_FreeValue(ctx, m);
        m = fcNewGlobal0(ctx, "Map");
        if (fcIsObj(m)) {
            fcSetProp(ctx, holder, "__capsurf_selectState", JS_DupValue(ctx, m));
        }
    }
    return m;
}

fn getOptionStateMap(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    const holder = if (fcIsObj(gt)) gt else JS_DupValue(ctx, g);
    defer JS_FreeValue(ctx, holder);
    let m = unsafe { JS_GetPropertyStr(ctx, holder, "__capsurf_optionState") };
    if (!fcIsObj(m)) {
        JS_FreeValue(ctx, m);
        m = fcNewGlobal0(ctx, "Map");
        if (fcIsObj(m)) {
            fcSetProp(ctx, holder, "__capsurf_optionState", JS_DupValue(ctx, m));
        }
    }
    return m;
}

fn getSelectState(ctx: *JSContext, el: JSValue): JSValue {
    if (!fcIsObj(el)) {
        const st = JS_NewObject(ctx);
        fcSetProp(ctx, st, "selectedIndex", jsUndefined());
        return st;
    }
    const existing = unsafe { JS_GetPropertyStr(ctx, el, "_selState") };
    if (fcIsObj(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const nid = fcGetPropI32(ctx, el, "_nid", 0);
    const map_obj = getSelectStateMap(ctx);
    defer JS_FreeValue(ctx, map_obj);

    let st = jsUndefined();
    if (nid > 0 && fcIsObj(map_obj)) {
        const k = jsInt(nid);
        st = fcCallMethod1(ctx, map_obj, "get", k);
        JS_FreeValue(ctx, k);
    }
    if (!fcIsObj(st)) {
        JS_FreeValue(ctx, st);
        st = JS_NewObject(ctx);
        fcSetProp(ctx, st, "selectedIndex", jsUndefined());
        if (nid > 0 && fcIsObj(map_obj)) {
            const k = jsInt(nid);
            const res = fcCallMethod2(ctx, map_obj, "set", k, st);
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, k);
        }
    }
    fcSetProp(ctx, el, "_selState", JS_DupValue(ctx, st));
    return st;
}

fn getOptionState(ctx: *JSContext, el: JSValue): JSValue {
    if (!fcIsObj(el)) {
        const st = JS_NewObject(ctx);
        fcSetProp(ctx, st, "selected", jsUndefined());
        fcSetProp(ctx, st, "value", jsUndefined());
        fcSetProp(ctx, st, "dirty", jsBool(false));
        return st;
    }
    const existing = unsafe { JS_GetPropertyStr(ctx, el, "_optState") };
    if (fcIsObj(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const nid = fcGetPropI32(ctx, el, "_nid", 0);
    const map_obj = getOptionStateMap(ctx);
    defer JS_FreeValue(ctx, map_obj);

    let st = jsUndefined();
    if (nid > 0 && fcIsObj(map_obj)) {
        const k = jsInt(nid);
        st = fcCallMethod1(ctx, map_obj, "get", k);
        JS_FreeValue(ctx, k);
    }
    if (!fcIsObj(st)) {
        JS_FreeValue(ctx, st);
        st = JS_NewObject(ctx);
        fcSetProp(ctx, st, "selected", jsUndefined());
        fcSetProp(ctx, st, "value", jsUndefined());
        fcSetProp(ctx, st, "dirty", jsBool(false));
        if (nid > 0 && fcIsObj(map_obj)) {
            const k = jsInt(nid);
            const res = fcCallMethod2(ctx, map_obj, "set", k, st);
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, k);
        }
    }
    fcSetProp(ctx, el, "_optState", JS_DupValue(ctx, st));
    return st;
}

// ============================================================================
// Form Navigation & Submission Helpers
// ============================================================================

fn navigateTo(ctx: *JSContext, url: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
    defer JS_FreeValue(ctx, win);
    let loc = if (fcIsObj(win)) unsafe { JS_GetPropertyStr(ctx, win, "location") } else jsUndefined();
    if (!fcIsObj(loc)) {
        JS_FreeValue(ctx, loc);
        const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
        if (fcIsObj(gt)) loc = unsafe { JS_GetPropertyStr(ctx, gt, "location") };
        JS_FreeValue(ctx, gt);
    }
    if (!fcIsObj(loc)) {
        JS_FreeValue(ctx, loc);
        loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    }
    defer JS_FreeValue(ctx, loc);
    if (fcIsObj(loc)) {
        fcSetProp(ctx, loc, "href", JS_DupValue(ctx, url));
    }
}

fn resolveBaseUrl(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
    defer JS_FreeValue(ctx, win);
    if (fcIsObj(win)) {
        const wloc = unsafe { JS_GetPropertyStr(ctx, win, "location") };
        defer JS_FreeValue(ctx, wloc);
        if (fcIsObj(wloc)) {
            const href = unsafe { JS_GetPropertyStr(ctx, wloc, "href") };
            if (webidlToBoolean(ctx, href)) return href;
            JS_FreeValue(ctx, href);
        }
    }
    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    defer JS_FreeValue(ctx, loc);
    if (fcIsObj(loc)) {
        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (webidlToBoolean(ctx, href)) return href;
        JS_FreeValue(ctx, href);
    }
    return jsNewString(ctx, "about:blank");
}

fn appendEscapedHtml(out: *OwnedBytes, s: []const u8) {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '&') {
            out.appendSlice("&amp;") catch {};
        } else if (c == '<') {
            out.appendSlice("&lt;") catch {};
        } else if (c == '>') {
            out.appendSlice("&gt;") catch {};
        } else {
            out.appendByte(c) catch {};
        }
    }
}

fn appendReplaceQuotes(out: *OwnedBytes, s: []const u8) {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '"') {
            out.appendSlice("%22") catch {};
        } else {
            out.appendByte(s[i]) catch {};
        }
    }
}

fn encodeUriComponentJs(ctx: *JSContext, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = unsafe { JS_GetPropertyStr(ctx, g, "encodeURIComponent") };
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        return fcCall1(ctx, fn_v, g, val);
    }
    return JS_DupValue(ctx, val);
}

fn utf8BytesToJsStr(ctx: *JSContext, u8_arr: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = unsafe { JS_GetPropertyStr(ctx, g, "utf8ToString") };
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        return fcCall1(ctx, fn_v, g, u8_arr);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_form_fd_collect_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const entries = unsafe { func_data[0] };
    const val = fcArgAt(argc, argv, 0);
    const key = fcArgAt(argc, argv, 1);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const file_ctor = unsafe { JS_GetPropertyStr(ctx, g, "File") };
    defer JS_FreeValue(ctx, file_ctor);

    const ent = JS_NewObject(ctx);
    fcSetProp(ctx, ent, "name", JS_DupValue(ctx, key));
    if (JS_IsFunction(ctx, file_ctor) && unsafe { JS_IsInstanceOf(ctx, val, file_ctor) } > 0) {
        fcSetProp(ctx, ent, "file", JS_DupValue(ctx, val));
        const fname = unsafe { JS_GetPropertyStr(ctx, val, "name") };
        if (webidlToBoolean(ctx, fname)) {
            fcSetProp(ctx, ent, "value", fname);
        } else {
            JS_FreeValue(ctx, fname);
            fcSetProp(ctx, ent, "value", jsNewString(ctx, ""));
        }
    } else {
        fcSetProp(ctx, ent, "file", jsNull());
        if (s := fcJsValToAlloc(ctx, val)) {
            defer hfCFree(s);
            fcSetProp(ctx, ent, "value", jsNewString(ctx, s));
        } else {
            fcSetProp(ctx, ent, "value", jsNewString(ctx, ""));
        }
    }

    const len = fcGetPropU32(ctx, entries, "length");
    * = JS_SetPropertyUint32(ctx, entries, len, ent);
    return jsUndefined();
}

@c fn qjs_form_post_iframe_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const frame = unsafe { func_data[0] };
    const post_url = unsafe { func_data[1] };
    const body_payload = unsafe { func_data[2] };
    const content_type = unsafe { func_data[3] };
    const ref_policy = unsafe { func_data[4] };

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    const holder = if (fcIsObj(gt)) gt else JS_DupValue(ctx, g);
    defer JS_FreeValue(ctx, holder);

    const nav_fn = unsafe { JS_GetPropertyStr(ctx, holder, "__capsurf_navigate_iframe") };
    defer JS_FreeValue(ctx, nav_fn);
    if (JS_IsFunction(ctx, nav_fn)) {
        const hdrs = JS_NewObject(ctx);
        fcSetProp(ctx, hdrs, "content-type", JS_DupValue(ctx, content_type));
        const opts = JS_NewObject(ctx);
        fcSetProp(ctx, opts, "method", jsNewString(ctx, "POST"));
        fcSetProp(ctx, opts, "body", JS_DupValue(ctx, body_payload));
        fcSetProp(ctx, opts, "headers", hdrs);
        fcSetProp(ctx, opts, "referrerPolicy", JS_DupValue(ctx, ref_policy));
        const res = fcCall3(ctx, nav_fn, holder, frame, post_url, opts);
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, opts);
    }
    return jsUndefined();
}

@c fn qjs_form_echo_iframe_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const frame = unsafe { func_data[0] };
    const post_url = unsafe { func_data[1] };
    const echo_html = unsafe { func_data[2] };

    const cw_chk = unsafe { JS_GetPropertyStr(ctx, frame, "_contentWindow") };
    const has_cw = webidlToBoolean(ctx, cw_chk);
    JS_FreeValue(ctx, cw_chk);
    if (!has_cw) {
        const cw = unsafe { JS_GetPropertyStr(ctx, frame, "contentWindow") };
        JS_FreeValue(ctx, cw);
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    const holder = if (fcIsObj(gt)) gt else JS_DupValue(ctx, g);
    defer JS_FreeValue(ctx, holder);

    const apply_fn = unsafe { JS_GetPropertyStr(ctx, holder, "__capsurf_apply_iframe_html") };
    defer JS_FreeValue(ctx, apply_fn);
    if (JS_IsFunction(ctx, apply_fn)) {
        const opts = JS_NewObject(ctx);
        fcSetProp(ctx, opts, "charset", jsNewString(ctx, "UTF-8"));
        let args: [4]JSValue = [frame, post_url, echo_html, opts];
        const res = JS_Call(ctx, apply_fn, holder, 4, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, opts);
    }
    const fire_fn = unsafe { JS_GetPropertyStr(ctx, holder, "__capsurf_fire_iframe_load") };
    defer JS_FreeValue(ctx, fire_fn);
    if (JS_IsFunction(ctx, fire_fn)) {
        const res = fcCall1(ctx, fire_fn, holder, frame);
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

fn scheduleMicrotask(ctx: *JSContext, cb: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    if (fcIsObj(p_ctor)) {
        const p = fcCallMethod0(ctx, p_ctor, "resolve");
        defer JS_FreeValue(ctx, p);
        if (fcIsObj(p)) {
            const res = fcCallMethod1(ctx, p, "then", cb);
            JS_FreeValue(ctx, res);
        }
    }
}

@c fn qjs_form_nav_dispatch_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const nav_inst = unsafe { func_data[0] };
    const ev = unsafe { func_data[1] };
    const res = fcCallMethod1(ctx, nav_inst, "dispatchEvent", ev);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_form_dest_get_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

fn fcStripTrailingEmptyQuery(s: []const u8): []const u8 {
    if (s.len > 0 && s[s.len - 1] == '?') return s[0 .. s.len - 1];
    return s;
}

fn fcStripHash(s: []const u8): []const u8 {
    if (idx := std.mem.indexOfScalar(u8, s, '#')) return s[0..idx];
    return s;
}

fn fcUrlOriginToBuf(ctx: *JSContext, url_s: []const u8, out_buf: *OwnedBytes): bool {
    const js_u = jsNewString(ctx, url_s);
    const u_obj = fcNewGlobal1(ctx, "URL", js_u);
    JS_FreeValue(ctx, js_u);
    if (jsIsException(u_obj) || !fcIsObj(u_obj)) {
        if (jsIsException(u_obj)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
        JS_FreeValue(ctx, u_obj);
        return false;
    }
    defer JS_FreeValue(ctx, u_obj);
    const orig_v = unsafe { JS_GetPropertyStr(ctx, u_obj, "origin") };
    defer JS_FreeValue(ctx, orig_v);
    if (os := fcJsValToAlloc(ctx, orig_v)) {
        out_buf.appendSlice(os) catch {};
        hfCFree(os);
        return true;
    }
    return false;
}

fn fcGetIframeTargetWindow(ctx: *JSContext, target_iframe: JSValue): JSValue {
    const raw_win = unsafe { JS_GetPropertyStr(ctx, target_iframe, "_contentWindow") };
    if (jsIsException(raw_win)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        JS_FreeValue(ctx, raw_win);
    } else if (fcIsObj(raw_win)) {
        return raw_win;
    } else {
        JS_FreeValue(ctx, raw_win);
    }
    const cw = unsafe { JS_GetPropertyStr(ctx, target_iframe, "contentWindow") };
    if (jsIsException(cw)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        JS_FreeValue(ctx, cw);
        return jsNull();
    }
    if (fcIsObj(cw)) {
        const unwrapped = unsafe { JS_GetPropertyStr(ctx, cw, "__capsurf_raw_win") };
        if (fcIsObj(unwrapped)) {
            JS_FreeValue(ctx, cw);
            return unwrapped;
        }
        JS_FreeValue(ctx, unwrapped);
        return cw;
    }
    JS_FreeValue(ctx, cw);
    return jsNull();
}

fn fcGetIframeTargetCurrentUrl(ctx: *JSContext, target_win: JSValue, out_buf: *OwnedBytes): bool {
    const loc = unsafe { JS_GetPropertyStr(ctx, target_win, "location") };
    if (jsIsException(loc)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
    } else if (fcIsObj(loc)) {
        const href_v = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (jsIsException(href_v)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else if (hs := fcJsValToAlloc(ctx, href_v)) {
            if (hs.len > 0) {
                out_buf.appendSlice(hs) catch {};
                hfCFree(hs);
                JS_FreeValue(ctx, href_v);
                JS_FreeValue(ctx, loc);
                return true;
            }
            hfCFree(hs);
        }
        JS_FreeValue(ctx, href_v);
    }
    JS_FreeValue(ctx, loc);

    const tdoc = unsafe { JS_GetPropertyStr(ctx, target_win, "document") };
    if (jsIsException(tdoc)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
    } else if (fcIsObj(tdoc)) {
        const durl = unsafe { JS_GetPropertyStr(ctx, tdoc, "_url") };
        if (ds := fcJsValToAlloc(ctx, durl)) {
            if (ds.len > 0) {
                out_buf.appendSlice(ds) catch {};
                hfCFree(ds);
                JS_FreeValue(ctx, durl);
                JS_FreeValue(ctx, tdoc);
                return true;
            }
            hfCFree(ds);
        }
        JS_FreeValue(ctx, durl);
    }
    JS_FreeValue(ctx, tdoc);
    return false;
}

fn fcSandboxAttrLacksSameOrigin(sb: []const u8): bool {
    let i: usize = 0;
    while (i < sb.len) {
        while (i < sb.len && (sb[i] == ' ' || sb[i] == '\t' || sb[i] == '\n' || sb[i] == '\r')) : (i += 1) {}
        const start = i;
        while (i < sb.len && sb[i] != ' ' && sb[i] != '\t' && sb[i] != '\n' && sb[i] != '\r') : (i += 1) {}
        if (i > start && std.ascii.eqlIgnoreCase(sb[start..i], "allow-same-origin")) return false;
    }
    return true;
}

fn fcAttachNewAbortSignal(ctx: *JSContext, primary_win: JSValue, fallback_g: JSValue, init_obj: JSValue): JSValue {
    let ac_ctor = unsafe { JS_GetPropertyStr(ctx, primary_win, "AbortController") };
    if (!JS_IsFunction(ctx, ac_ctor)) {
        JS_FreeValue(ctx, ac_ctor);
        ac_ctor = unsafe { JS_GetPropertyStr(ctx, fallback_g, "AbortController") };
    }
    defer JS_FreeValue(ctx, ac_ctor);
    if (JS_IsFunction(ctx, ac_ctor)) {
        let ac_args: [1]JSValue = [jsUndefined()];
        const ac = unsafe { JS_CallConstructor(ctx, ac_ctor, 0, @ptrCast(&ac_args[0])) };
        if (!jsIsException(ac) && ac.tag == JS_TAG_OBJECT) {
            const sig = unsafe { JS_GetPropertyStr(ctx, ac, "signal") };
            fcSetProp(ctx, init_obj, "signal", sig);
            return ac;
        }
        if (jsIsException(ac)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
        JS_FreeValue(ctx, ac);
    }
    const sig = JS_NewObject(ctx);
    fcSetProp(ctx, sig, "aborted", jsBool(false));
    fcSetProp(ctx, sig, "reason", jsUndefined());
    fcSetProp(ctx, sig, "addEventListener", JS_NewCFunction2(ctx, qjs_form_dest_get_state, "addEventListener", 2, JS_CFUNC_generic, 0));
    fcSetProp(ctx, sig, "removeEventListener", JS_NewCFunction2(ctx, qjs_form_dest_get_state, "removeEventListener", 2, JS_CFUNC_generic, 0));
    fcSetProp(ctx, init_obj, "signal", sig);
    return jsUndefined();
}

fn fcDispatchTargetIframeNavigateEvent(
    ctx: *JSContext,
    g: JSValue,
    target_iframe: JSValue,
    form: JSValue,
    submitter: JSValue,
    target_url_v: JSValue,
    is_post: bool,
    form_data_obj: JSValue,
    out_is_same_doc_hash: *bool,
): bool {
    out_is_same_doc_hash.* = false;
    const raw_win = fcGetIframeTargetWindow(ctx, target_iframe);
    defer JS_FreeValue(ctx, raw_win);
    if (!fcIsObj(raw_win)) return true;

    const nav_inst = unsafe { JS_GetPropertyStr(ctx, raw_win, "navigation") };
    defer JS_FreeValue(ctx, nav_inst);
    if (jsIsException(nav_inst)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
        return true;
    }
    if (!fcIsObj(nav_inst)) return true;

    const nav_disp = unsafe { JS_GetPropertyStr(ctx, nav_inst, "dispatchEvent") };
    defer JS_FreeValue(ctx, nav_disp);
    if (!JS_IsFunction(ctx, nav_disp)) return true;

    let nav_ev_ctor = unsafe { JS_GetPropertyStr(ctx, raw_win, "NavigateEvent") };
    if (!JS_IsFunction(ctx, nav_ev_ctor)) {
        JS_FreeValue(ctx, nav_ev_ctor);
        nav_ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "NavigateEvent") };
    }
    defer JS_FreeValue(ctx, nav_ev_ctor);
    if (!JS_IsFunction(ctx, nav_ev_ctor)) return true;

    let cur_buf = OwnedBytes.init(std.heap.c_allocator);
    defer cur_buf.deinit();
    * = fcGetIframeTargetCurrentUrl(ctx, raw_win, &cur_buf);

    const tgt_s = fcJsValToAlloc(ctx, target_url_v) ?? return true;
    defer hfCFree(tgt_s);

    const cur_s = cur_buf.items;
    const cur_no_hash = fcStripHash(cur_s);
    const res_no_hash = fcStripHash(tgt_s);
    const has_hash = (std.mem.indexOfScalar(u8, tgt_s, '#') != null) || (std.mem.indexOfScalar(u8, cur_s, '#') != null);
    const is_same_doc_hash = !is_post && cur_no_hash.len > 0 && std.mem.eql(u8, cur_no_hash, res_no_hash) && has_hash;
    const is_hash_change = is_same_doc_hash && !std.mem.eql(u8, cur_s, tgt_s);
    const is_replace = !is_same_doc_hash && cur_s.len > 0 && std.mem.eql(u8, fcStripTrailingEmptyQuery(tgt_s), fcStripTrailingEmptyQuery(cur_s));
    out_is_same_doc_hash.* = is_same_doc_hash;

    let tgt_orig = OwnedBytes.init(std.heap.c_allocator);
    defer tgt_orig.deinit();
    let is_opaque_sandbox = fcGetPropBool(ctx, target_iframe, "_opaqueSandbox");
    if (!is_opaque_sandbox) {
        const sb_v = fcGetAttrVal(ctx, target_iframe, "sandbox");
        if (!jsIsNull(sb_v) && !jsIsUndefined(sb_v)) {
            if (sbs := fcJsValToAlloc(ctx, sb_v)) {
                is_opaque_sandbox = fcSandboxAttrLacksSameOrigin(sbs);
                hfCFree(sbs);
            }
        }
        JS_FreeValue(ctx, sb_v);
    }
    if (is_opaque_sandbox) {
        tgt_orig.appendSlice("null") catch {};
    } else if (!fcUrlOriginToBuf(ctx, cur_s, &tgt_orig)) {
        tgt_orig.appendSlice("null") catch {};
    }

    let res_orig = OwnedBytes.init(std.heap.c_allocator);
    defer res_orig.deinit();
    if (!fcUrlOriginToBuf(ctx, tgt_s, &res_orig)) {
        res_orig.appendSlice("null") catch {};
    }

    let caller_orig = OwnedBytes.init(std.heap.c_allocator);
    defer caller_orig.deinit();
    const gloc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    if (fcIsObj(gloc)) {
        const gorig_v = unsafe { JS_GetPropertyStr(ctx, gloc, "origin") };
        if (gos := fcJsValToAlloc(ctx, gorig_v)) {
            if (gos.len > 0) caller_orig.appendSlice(gos) catch {};
            hfCFree(gos);
        }
        JS_FreeValue(ctx, gorig_v);
        if (caller_orig.items.len == 0) {
            const ghref_v = unsafe { JS_GetPropertyStr(ctx, gloc, "href") };
            if (ghs := fcJsValToAlloc(ctx, ghref_v)) {
                * = fcUrlOriginToBuf(ctx, ghs, &caller_orig);
                hfCFree(ghs);
            }
            JS_FreeValue(ctx, ghref_v);
        }
    }
    JS_FreeValue(ctx, gloc);

    const tgt_o = tgt_orig.items;
    const res_o = res_orig.items;
    const caller_o = caller_orig.items;
    const caller_same_origin = caller_o.len == 0 || (!std.mem.eql(u8, tgt_o, "null") && std.mem.eql(u8, caller_o, tgt_o));
    const dest_same_origin = is_same_doc_hash || (!std.mem.eql(u8, tgt_o, "null") && !std.mem.eql(u8, res_o, "null") && std.mem.eql(u8, tgt_o, res_o));
    const should_fire = is_same_doc_hash || caller_same_origin;
    if (!should_fire) return true;

    const dest = JS_NewObject(ctx);
    fcSetProp(ctx, dest, "url", JS_DupValue(ctx, target_url_v));
    fcSetProp(ctx, dest, "key", jsNewString(ctx, ""));
    fcSetProp(ctx, dest, "id", jsNewString(ctx, ""));
    fcSetProp(ctx, dest, "index", jsInt(-1));
    fcSetProp(ctx, dest, "sameDocument", jsBool(is_same_doc_hash));
    fcSetProp(ctx, dest, "getState", JS_NewCFunction2(ctx, qjs_form_dest_get_state, "getState", 0, JS_CFUNC_generic, 0));

    const init_obj = JS_NewObject(ctx);
    fcSetProp(ctx, init_obj, "cancelable", jsBool(true));
    fcSetProp(ctx, init_obj, "canIntercept", jsBool(dest_same_origin));
    fcSetProp(ctx, init_obj, "navigationType", jsNewString(ctx, if (is_replace) "replace" else "push"));
    fcSetProp(ctx, init_obj, "hashChange", jsBool(is_hash_change));
    fcSetProp(ctx, init_obj, "userInitiated", jsBool(false));
    fcSetProp(ctx, init_obj, "destination", dest);
    fcSetProp(ctx, init_obj, "formData", if (is_post && fcIsObj(form_data_obj)) JS_DupValue(ctx, form_data_obj) else jsNull());
    fcSetProp(ctx, init_obj, "sourceElement", if (caller_same_origin) (if (fcIsObj(submitter)) JS_DupValue(ctx, submitter) else JS_DupValue(ctx, form)) else jsNull());
    const nav_ac = fcAttachNewAbortSignal(ctx, raw_win, g, init_obj);

    const nav_type_v = jsNewString(ctx, "navigate");
    let ctor_args: [2]JSValue = [nav_type_v, init_obj];
    const nav_ev = JS_CallConstructor(ctx, nav_ev_ctor, 2, unsafe { @ptrCast(&ctor_args[0]) });
    JS_FreeValue(ctx, nav_type_v);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(nav_ev) || !fcIsObj(nav_ev)) {
        JS_FreeValue(ctx, nav_ac);
        if (jsIsException(nav_ev)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
        JS_FreeValue(ctx, nav_ev);
        return true;
    }
    defer JS_FreeValue(ctx, nav_ev);
    if (nav_ac.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, nav_ev, "__ne_abort_controller", nav_ac, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    } else {
        JS_FreeValue(ctx, nav_ac);
    }

    unsafe {
        * = JS_DefinePropertyValueStr(ctx, nav_ev, "__nav_trusted", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, nav_ev, "__nav_owner", JS_DupValue(ctx, nav_inst), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }

    const disp_res = fcCall1(ctx, nav_disp, nav_inst, nav_ev);
    if (jsIsException(disp_res)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
    } else {
        JS_FreeValue(ctx, disp_res);
    }

    if (fcGetPropBool(ctx, nav_ev, "defaultPrevented")) {
        return false;
    }
    return true;
}

fn fcApplyIframeSameDocHash(ctx: *JSContext, target_iframe: JSValue, final_url_v: JSValue): bool {
    const raw_win = fcGetIframeTargetWindow(ctx, target_iframe);
    defer JS_FreeValue(ctx, raw_win);
    if (!fcIsObj(raw_win)) return false;
    const loc = unsafe { JS_GetPropertyStr(ctx, raw_win, "location") };
    if (jsIsException(loc) || !fcIsObj(loc)) {
        if (jsIsException(loc)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
        JS_FreeValue(ctx, loc);
        return false;
    }
    defer JS_FreeValue(ctx, loc);
    fcSetProp(ctx, loc, "_capsurf_inHistoryRestore", jsBool(true));
    const assign_fn = unsafe { JS_GetPropertyStr(ctx, loc, "assign") };
    if (JS_IsFunction(ctx, assign_fn)) {
        const r = fcCall1(ctx, assign_fn, loc, final_url_v);
        if (jsIsException(r)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else {
            JS_FreeValue(ctx, r);
        }
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, loc, "href", JS_DupValue(ctx, final_url_v)) };
    }
    JS_FreeValue(ctx, assign_fn);
    fcDeleteProp(ctx, loc, "_capsurf_inHistoryRestore");
    return true;
}

fn fcDispatchFormNavigateEvent(
    ctx: *JSContext,
    g: JSValue,
    form: JSValue,
    submitter: JSValue,
    target_url_v: JSValue,
    is_post: bool,
    form_data_obj: JSValue,
): bool {
    const nav_inst = unsafe { JS_GetPropertyStr(ctx, g, "navigation") };
    defer JS_FreeValue(ctx, nav_inst);
    if (!fcIsObj(nav_inst)) return true;

    const nav_disp = unsafe { JS_GetPropertyStr(ctx, nav_inst, "dispatchEvent") };
    const nav_ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "NavigateEvent") };
    defer {
        JS_FreeValue(ctx, nav_disp);
        JS_FreeValue(ctx, nav_ev_ctor);
    }
    if (!JS_IsFunction(ctx, nav_disp) || !JS_IsFunction(ctx, nav_ev_ctor)) return true;

    let is_replace = false;
    const loc_obj = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    if (fcIsObj(loc_obj)) {
        const href_v = unsafe { JS_GetPropertyStr(ctx, loc_obj, "href") };
        if (cur_s := fcJsValToAlloc(ctx, href_v)) {
            if (tgt_s := fcJsValToAlloc(ctx, target_url_v)) {
                is_replace = std.mem.eql(u8, fcStripTrailingEmptyQuery(tgt_s), fcStripTrailingEmptyQuery(cur_s));
                hfCFree(tgt_s);
            }
            hfCFree(cur_s);
        }
        JS_FreeValue(ctx, href_v);
    }
    JS_FreeValue(ctx, loc_obj);

    const dest = JS_NewObject(ctx);
    fcSetProp(ctx, dest, "url", JS_DupValue(ctx, target_url_v));
    fcSetProp(ctx, dest, "key", jsNewString(ctx, ""));
    fcSetProp(ctx, dest, "id", jsNewString(ctx, ""));
    fcSetProp(ctx, dest, "index", jsInt(-1));
    fcSetProp(ctx, dest, "sameDocument", jsBool(false));

    const init_obj = JS_NewObject(ctx);
    fcSetProp(ctx, init_obj, "cancelable", jsBool(true));
    fcSetProp(ctx, init_obj, "canIntercept", jsBool(true));
    fcSetProp(ctx, init_obj, "navigationType", jsNewString(ctx, if (is_replace) "replace" else "push"));
    fcSetProp(ctx, init_obj, "hashChange", jsBool(false));
    fcSetProp(ctx, init_obj, "userInitiated", jsBool(false));
    fcSetProp(ctx, init_obj, "destination", dest);
    fcSetProp(ctx, init_obj, "formData", if (is_post && fcIsObj(form_data_obj)) JS_DupValue(ctx, form_data_obj) else jsNull());
    fcSetProp(ctx, init_obj, "sourceElement", if (fcIsObj(submitter)) JS_DupValue(ctx, submitter) else JS_DupValue(ctx, form));
    const nav_ac = fcAttachNewAbortSignal(ctx, g, g, init_obj);

    const nav_type_v = jsNewString(ctx, "navigate");
    const nav_ev = fcNewGlobal2(ctx, "NavigateEvent", nav_type_v, init_obj);
    JS_FreeValue(ctx, nav_type_v);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(nav_ev) || !fcIsObj(nav_ev)) {
        JS_FreeValue(ctx, nav_ac);
        if (jsIsException(nav_ev)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
        JS_FreeValue(ctx, nav_ev);
        return true;
    }
    defer JS_FreeValue(ctx, nav_ev);
    if (nav_ac.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, nav_ev, "__ne_abort_controller", nav_ac, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    } else {
        JS_FreeValue(ctx, nav_ac);
    }

    unsafe {
        * = JS_DefinePropertyValueStr(ctx, nav_ev, "__nav_trusted", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, nav_ev, "__nav_owner", JS_DupValue(ctx, nav_inst), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }

    const disp_res = fcCall1(ctx, nav_disp, nav_inst, nav_ev);
    if (jsIsException(disp_res)) {
        const ex = JS_GetException(ctx);
        JS_FreeValue(ctx, ex);
    } else {
        JS_FreeValue(ctx, disp_res);
    }

    if (fcGetPropBool(ctx, nav_ev, "defaultPrevented")) {
        const err_type = jsNewString(ctx, "navigateerror");
        const err_init = JS_NewObject(ctx);
        const msg_v = jsNewString(ctx, "Navigation was aborted");
        fcSetProp(ctx, err_init, "message", msg_v);
        const abort_msg_v = jsNewString(ctx, "Navigation was aborted");
        const abort_name_v = jsNewString(ctx, "AbortError");
        const dom_ex = fcNewGlobal2(ctx, "DOMException", abort_msg_v, abort_name_v);
        JS_FreeValue(ctx, abort_msg_v);
        JS_FreeValue(ctx, abort_name_v);
        if (!jsIsException(dom_ex) && fcIsObj(dom_ex)) {
            fcSetProp(ctx, err_init, "error", dom_ex);
        } else {
            if (jsIsException(dom_ex)) {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
            }
            JS_FreeValue(ctx, dom_ex);
            fcSetProp(ctx, err_init, "error", jsUndefined());
        }
        let err_ev = fcNewGlobal2(ctx, "ErrorEvent", err_type, err_init);
        if (jsIsException(err_ev) || !fcIsObj(err_ev)) {
            if (jsIsException(err_ev)) {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
            }
            JS_FreeValue(ctx, err_ev);
            err_ev = fcNewGlobal2(ctx, "Event", err_type, jsUndefined());
        }
        JS_FreeValue(ctx, err_type);
        JS_FreeValue(ctx, err_init);
        if (fcIsObj(err_ev)) {
            let cb_data: [2]JSValue = [nav_inst, err_ev];
            const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_form_nav_dispatch_cb, "navErr", 0, 0, 2, @ptrCast(&cb_data[0])) };
            scheduleMicrotask(ctx, cb);
            JS_FreeValue(ctx, cb);
        }
        JS_FreeValue(ctx, err_ev);
        return false;
    }

    if (fcGetPropBool(ctx, nav_ev, "_intercepted")) {
        const handlers = unsafe { JS_GetPropertyStr(ctx, nav_ev, "_interceptHandlers") };
        if (JS_IsArray(handlers)) {
            const hlen = fcGetPropU32(ctx, handlers, "length");
            let hi: u32 = 0;
            while (hi < hlen) : (hi += 1) {
                const h = JS_GetPropertyUint32(ctx, handlers, hi);
                if (JS_IsFunction(ctx, h)) {
                    const hres = fcCall0(ctx, h, jsUndefined());
                    if (jsIsException(hres)) {
                        const ex = JS_GetException(ctx);
                        JS_FreeValue(ctx, ex);
                    } else {
                        JS_FreeValue(ctx, hres);
                    }
                }
                JS_FreeValue(ctx, h);
            }
        }
        JS_FreeValue(ctx, handlers);
        const ok_type = jsNewString(ctx, "navigatesuccess");
        const ok_ev = fcNewGlobal2(ctx, "Event", ok_type, jsUndefined());
        JS_FreeValue(ctx, ok_type);
        if (!jsIsException(ok_ev) && fcIsObj(ok_ev)) {
            let cb_data: [2]JSValue = [nav_inst, ok_ev];
            const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_form_nav_dispatch_cb, "navOk", 0, 0, 2, @ptrCast(&cb_data[0])) };
            scheduleMicrotask(ctx, cb);
            JS_FreeValue(ctx, cb);
        } else if (jsIsException(ok_ev)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
        JS_FreeValue(ctx, ok_ev);
        return false;
    }

    return true;
}

fn performFormSubmission(ctx: *JSContext, form: JSValue, submitter: JSValue) {
    if (!fcIsObj(form)) return;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    const holder = if (fcIsObj(gt)) gt else JS_DupValue(ctx, g);
    defer JS_FreeValue(ctx, holder);

    // 1. Resolve method
    let is_post = false;
    let method_buf: [32]u8 = [0; 32];
    const m_attr = fcGetAttrVal(ctx, form, "method");
    if (!jsIsNull(m_attr) && !jsIsUndefined(m_attr)) {
        if (ms := fcJsValToAlloc(ctx, m_attr)) {
            defer hfCFree(ms);
            const trimmed = fcTrimAscii(ms);
            if (fcAsciiEqIgnoreCase(trimmed, "post")) is_post = true;
            * = fcAsciiLowerBuf(trimmed, method_buf[0..]);
        }
    }
    JS_FreeValue(ctx, m_attr);
    if (fcIsObj(submitter)) {
        const fm_attr = fcGetAttrVal(ctx, submitter, "formmethod");
        if (!jsIsNull(fm_attr) && !jsIsUndefined(fm_attr)) {
            if (fms := fcJsValToAlloc(ctx, fm_attr)) {
                defer hfCFree(fms);
                const trimmed = fcTrimAscii(fms);
                if (trimmed.len > 0) {
                    is_post = fcAsciiEqIgnoreCase(trimmed, "post");
                }
            }
        }
        JS_FreeValue(ctx, fm_attr);
    }

    // 2. Resolve action URL
    let action_v = fcGetAttrVal(ctx, form, "action");
    if (jsIsNull(action_v) || jsIsUndefined(action_v) || !webidlToBoolean(ctx, action_v)) {
        JS_FreeValue(ctx, action_v);
        action_v = unsafe { JS_GetPropertyStr(ctx, form, "action") };
        if (jsIsNull(action_v) || jsIsUndefined(action_v)) {
            JS_FreeValue(ctx, action_v);
            action_v = jsNewString(ctx, "");
        }
    }
    if (fcIsObj(submitter)) {
        const fa_v = fcGetAttrVal(ctx, submitter, "formaction");
        if (!jsIsNull(fa_v) && !jsIsUndefined(fa_v) && webidlToBoolean(ctx, fa_v)) {
            JS_FreeValue(ctx, action_v);
            action_v = fa_v;
        } else {
            JS_FreeValue(ctx, fa_v);
        }
    }
    defer JS_FreeValue(ctx, action_v);

    const base_v = resolveBaseUrl(ctx);
    defer JS_FreeValue(ctx, base_v);

    let target_url_v = JS_DupValue(ctx, action_v);
    if (!webidlToBoolean(ctx, action_v)) {
        JS_FreeValue(ctx, target_url_v);
        target_url_v = JS_DupValue(ctx, base_v);
    } else {
        const resolve_hl_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_resolveHyperlinkHrefWithCharset") };
        let used_hl = false;
        if (JS_IsFunction(ctx, resolve_hl_fn)) {
            const hl_res = fcCall2(ctx, resolve_hl_fn, g, form, action_v);
            if (!jsIsException(hl_res) && !jsIsUndefined(hl_res) && !jsIsNull(hl_res)) {
                JS_FreeValue(ctx, target_url_v);
                target_url_v = hl_res;
                used_hl = true;
            } else {
                JS_FreeValue(ctx, hl_res);
            }
        }
        JS_FreeValue(ctx, resolve_hl_fn);
        if (!used_hl) {
            const resolved = fcNewGlobal2(ctx, "URL", action_v, base_v);
            if (!jsIsException(resolved) && fcIsObj(resolved)) {
                const s = fcCallMethod0(ctx, resolved, "toString");
                if (!jsIsException(s) && !jsIsUndefined(s)) {
                    JS_FreeValue(ctx, target_url_v);
                    target_url_v = s;
                } else {
                    JS_FreeValue(ctx, s);
                }
            }
            JS_FreeValue(ctx, resolved);
        }
    }
    defer JS_FreeValue(ctx, target_url_v);

    // 3. Resolve enctype: 0 = urlencoded, 1 = multipart/form-data, 2 = text/plain
    let enctype_kind: i32 = 0;
    const enc_attr = fcGetAttrVal(ctx, form, "enctype");
    if (!jsIsNull(enc_attr) && !jsIsUndefined(enc_attr)) {
        if (es := fcJsValToAlloc(ctx, enc_attr)) {
            defer hfCFree(es);
            const t = fcTrimAscii(es);
            if (fcAsciiEqIgnoreCase(t, "multipart/form-data")) enctype_kind = 1
            else if (fcAsciiEqIgnoreCase(t, "text/plain")) enctype_kind = 2;
        }
    }
    JS_FreeValue(ctx, enc_attr);
    if (fcIsObj(submitter)) {
        const fe_attr = fcGetAttrVal(ctx, submitter, "formenctype");
        if (!jsIsNull(fe_attr) && !jsIsUndefined(fe_attr)) {
            if (fes := fcJsValToAlloc(ctx, fe_attr)) {
                defer hfCFree(fes);
                const t = fcTrimAscii(fes);
                if (t.len > 0) {
                    if (fcAsciiEqIgnoreCase(t, "multipart/form-data")) enctype_kind = 1
                    else if (fcAsciiEqIgnoreCase(t, "text/plain")) enctype_kind = 2
                    else enctype_kind = 0;
                }
            }
        }
        JS_FreeValue(ctx, fe_attr);
    }

    // 4. Pick submission encoding from accept-charset or document.characterSet
    let doc = unsafe { JS_GetPropertyStr(ctx, form, "ownerDocument") };
    {
        let has_ifr = false;
        if (fcIsObj(doc)) {
            const chk_ifr = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
            has_ifr = fcIsObj(chk_ifr);
            JS_FreeValue(ctx, chk_ifr);
        }
        if (!has_ifr) {
            let cur = JS_DupValue(ctx, form);
            let g_i: usize = 0;
            while (fcIsObj(cur) && g_i < 128) : (g_i += 1) {
                const nt = fcGetPropI32(ctx, cur, "nodeType", 0);
                if (nt == 9) {
                    JS_FreeValue(ctx, doc);
                    doc = cur;
                    cur = jsUndefined();
                    break;
                }
                const pn = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
                JS_FreeValue(ctx, cur);
                cur = pn;
            }
            JS_FreeValue(ctx, cur);
        }
    }
    if (!fcIsObj(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    }
    defer JS_FreeValue(ctx, doc);

    let submit_charset_v = if (fcIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "characterSet") } else jsUndefined();
    if (!webidlToBoolean(ctx, submit_charset_v)) {
        JS_FreeValue(ctx, submit_charset_v);
        submit_charset_v = jsNewString(ctx, "UTF-8");
    }
    const accept_cs_v = fcGetAttrVal(ctx, form, "accept-charset");
    if (!jsIsNull(accept_cs_v) && !jsIsUndefined(accept_cs_v)) {
        const res_enc_fn = unsafe { JS_GetPropertyStr(ctx, holder, "__capsurf_resolveEncodingLabel") };
        if (JS_IsFunction(ctx, res_enc_fn)) {
            if (acs := fcJsValToAlloc(ctx, accept_cs_v)) {
                defer hfCFree(acs);
                let i: usize = 0;
                while (i < acs.len) {
                    while (i < acs.len && (acs[i] == ' ' || acs[i] == '\t' || acs[i] == '\n' || acs[i] == '\r' || acs[i] == ',')) : (i += 1) {}
                    const start = i;
                    while (i < acs.len && acs[i] != ' ' && acs[i] != '\t' && acs[i] != '\n' && acs[i] != '\r' && acs[i] != ',') : (i += 1) {}
                    if (i > start) {
                        const tok_v = jsNewString(ctx, acs[start..i]);
                        const resolved = fcCall1(ctx, res_enc_fn, holder, tok_v);
                        JS_FreeValue(ctx, tok_v);
                        if (webidlToBoolean(ctx, resolved)) {
                            JS_FreeValue(ctx, submit_charset_v);
                            submit_charset_v = resolved;
                            break;
                        }
                        JS_FreeValue(ctx, resolved);
                    }
                }
            }
        }
        JS_FreeValue(ctx, res_enc_fn);
    }
    JS_FreeValue(ctx, accept_cs_v);
    defer JS_FreeValue(ctx, submit_charset_v);

    // 5. Collect FormData entries
    const entries = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, entries);
    let form_data_obj = jsNull();
    defer JS_FreeValue(ctx, form_data_obj);
    const fd_ctor = unsafe { JS_GetPropertyStr(ctx, g, "FormData") };
    defer JS_FreeValue(ctx, fd_ctor);
    if (JS_IsFunction(ctx, fd_ctor)) {
        fcSetProp(ctx, form, "_capsurfSubmitCharset", JS_DupValue(ctx, submit_charset_v));
        let fd_args: [2]JSValue = [form, if (fcIsObj(submitter)) submitter else jsUndefined()];
        const fd = JS_CallConstructor(ctx, fd_ctor, 2, unsafe { @ptrCast(&fd_args[0]) });
        fcDeleteProp(ctx, form, "_capsurfSubmitCharset");
        if (!jsIsException(fd) && fcIsObj(fd)) {
            let cb_data: [1]JSValue = [entries];
            const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_form_fd_collect_cb, "collect", 2, 0, 1, @ptrCast(&cb_data[0])) };
            const res = fcCallMethod1(ctx, fd, "forEach", cb);
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, cb);
            form_data_obj = fd;
        } else {
            JS_FreeValue(ctx, fd);
        }
    }

    // 6. Encode query params
    const enc_form_fn = unsafe { JS_GetPropertyStr(ctx, holder, "__capsurf_encodeQueryInCharset") };
    defer JS_FreeValue(ctx, enc_form_fn);
    const has_enc_form = JS_IsFunction(ctx, enc_form_fn);

    let encoded_buf = OwnedBytes.init(std.heap.c_allocator);
    defer encoded_buf.deinit();
    const entries_len = fcGetPropU32(ctx, entries, "length");
    let ei: u32 = 0;
    while (ei < entries_len) : (ei += 1) {
        const ent = JS_GetPropertyUint32(ctx, entries, ei);
        const k_v = unsafe { JS_GetPropertyStr(ctx, ent, "name") };
        const v_v = unsafe { JS_GetPropertyStr(ctx, ent, "value") };
        const k_enc = if (has_enc_form) fcCall3(ctx, enc_form_fn, holder, k_v, submit_charset_v, jsBool(true)) else encodeUriComponentJs(ctx, k_v);
        const v_enc = if (has_enc_form) fcCall3(ctx, enc_form_fn, holder, v_v, submit_charset_v, jsBool(true)) else encodeUriComponentJs(ctx, v_v);
        if (ei > 0) encoded_buf.appendByte('&') catch {};
        if (ks := fcJsValToAlloc(ctx, k_enc)) {
            encoded_buf.appendSlice(ks) catch {};
            hfCFree(ks);
        }
        encoded_buf.appendByte('=') catch {};
        if (vs := fcJsValToAlloc(ctx, v_enc)) {
            encoded_buf.appendSlice(vs) catch {};
            hfCFree(vs);
        }
        JS_FreeValue(ctx, k_enc);
        JS_FreeValue(ctx, v_enc);
        JS_FreeValue(ctx, k_v);
        JS_FreeValue(ctx, v_v);
        JS_FreeValue(ctx, ent);
    }

    // 7. Resolve target iframe
    let form_target_s: []u8 = "";
    let has_form_target_alloc = false;
    const ft_attr = fcGetAttrVal(ctx, form, "target");
    if (!jsIsNull(ft_attr) && !jsIsUndefined(ft_attr)) {
        if (s := fcJsValToAlloc(ctx, ft_attr)) {
            form_target_s = s;
            has_form_target_alloc = true;
        }
    }
    JS_FreeValue(ctx, ft_attr);
    if (fcIsObj(submitter)) {
        const sft_attr = fcGetAttrVal(ctx, submitter, "formtarget");
        if (!jsIsNull(sft_attr) && !jsIsUndefined(sft_attr)) {
            if (s := fcJsValToAlloc(ctx, sft_attr)) {
                if (fcTrimAscii(s).len > 0) {
                    if (has_form_target_alloc) hfCFree(form_target_s);
                    form_target_s = s;
                    has_form_target_alloc = true;
                } else {
                    hfCFree(s);
                }
            }
        }
        JS_FreeValue(ctx, sft_attr);
    }
    defer if (has_form_target_alloc) hfCFree(form_target_s);
    const ft_trimmed = fcTrimAscii(form_target_s);

    const nav_iframe_fn = unsafe { JS_GetPropertyStr(ctx, holder, "__capsurf_navigate_iframe") };
    defer JS_FreeValue(ctx, nav_iframe_fn);
    const has_nav_iframe = JS_IsFunction(ctx, nav_iframe_fn);

    let target_iframe = jsNull();
    if (ft_trimmed.len > 0 &&
        !std.mem.eql(u8, ft_trimmed, "_self") &&
        !std.mem.eql(u8, ft_trimmed, "_top") &&
        !std.mem.eql(u8, ft_trimmed, "_parent") &&
        !std.mem.eql(u8, ft_trimmed, "_blank"))
    {
        if (fcIsObj(doc)) {
            const sel_s = jsNewString(ctx, "iframe");
            const frames = fcCallMethod1(ctx, doc, "querySelectorAll", sel_s);
            JS_FreeValue(ctx, sel_s);
            if (fcIsObj(frames)) {
                const flen = fcGetPropU32(ctx, frames, "length");
                let fi: u32 = 0;
                while (fi < flen) : (fi += 1) {
                    const fr = JS_GetPropertyUint32(ctx, frames, fi);
                    if (fcIsObj(fr)) {
                        const fn_v = fcGetAttrVal(ctx, fr, "name");
                        let matched = false;
                        if (!jsIsNull(fn_v) && !jsIsUndefined(fn_v)) {
                            if (fns := fcJsValToAlloc(ctx, fn_v)) {
                                matched = std.mem.eql(u8, fns, ft_trimmed);
                                hfCFree(fns);
                            }
                        }
                        JS_FreeValue(ctx, fn_v);
                        if (matched) {
                            target_iframe = fr;
                            break;
                        }
                    }
                    JS_FreeValue(ctx, fr);
                }
            }
            JS_FreeValue(ctx, frames);
        }
    }
    if (!fcIsObj(target_iframe) && fcIsObj(doc) && has_nav_iframe && (ft_trimmed.len == 0 || std.mem.eql(u8, ft_trimmed, "_self") || blk: {
        const dv_chk = unsafe { JS_GetPropertyStr(ctx, doc, "defaultView") };
        defer JS_FreeValue(ctx, dv_chk);
        if (!fcIsObj(dv_chk)) break :blk false;
        const nm_v = unsafe { JS_GetPropertyStr(ctx, dv_chk, "name") };
        defer JS_FreeValue(ctx, nm_v);
        if (nm_v.tag != JS_TAG_STRING) break :blk false;
        if (nm_s := fcJsValToAlloc(ctx, nm_v)) {
            defer hfCFree(nm_s);
            break :blk std.mem.eql(u8, nm_s, ft_trimmed);
        }
        break :blk false;
    })) {
        let ifr = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
        if (!fcIsObj(ifr)) {
            JS_FreeValue(ctx, ifr);
            const dv = unsafe { JS_GetPropertyStr(ctx, doc, "defaultView") };
            if (fcIsObj(dv)) {
                ifr = unsafe { JS_GetPropertyStr(ctx, dv, "frameElement") };
            } else {
                ifr = jsUndefined();
            }
            JS_FreeValue(ctx, dv);
        }
        if (fcIsObj(ifr)) {
            target_iframe = ifr;
        } else {
            JS_FreeValue(ctx, ifr);
        }
    }
    defer JS_FreeValue(ctx, target_iframe);

    const target_url_s = fcJsValToAlloc(ctx, target_url_v) ?? return;
    defer hfCFree(target_url_s);

    if (!is_post) {
        // GET submission
        if (fcAsciiStartsWithIgnoreCase(fcTrimAscii(target_url_s), "javascript:")) {
            if (fcIsObj(target_iframe) && has_nav_iframe) {
                let is_same_doc_hash = false;
                if (!fcDispatchTargetIframeNavigateEvent(ctx, g, target_iframe, form, submitter, target_url_v, false, jsNull(), &is_same_doc_hash)) return;
                const res = fcCall2(ctx, nav_iframe_fn, holder, target_iframe, target_url_v);
                JS_FreeValue(ctx, res);
                return;
            }
            fcDeleteProp(ctx, holder, "__capsurf_pending_navigation_post");
            if (!fcDispatchFormNavigateEvent(ctx, g, form, submitter, target_url_v, false, jsNull())) return;
            navigateTo(ctx, target_url_v);
            return;
        }
        let base_end: usize = target_url_s.len;
        if (q_idx := std.mem.indexOfScalar(u8, target_url_s, '?')) base_end = q_idx;
        if (h_idx := std.mem.indexOfScalar(u8, target_url_s[0..base_end], '#')) base_end = h_idx;

        let frag_slice: []const u8 = "";
        if (fh_idx := std.mem.indexOfScalar(u8, target_url_s, '#')) {
            frag_slice = target_url_s[fh_idx..];
        }

        let final_url_buf = OwnedBytes.init(std.heap.c_allocator);
        defer final_url_buf.deinit();
        final_url_buf.appendSlice(target_url_s[0..base_end]) catch {};
        final_url_buf.appendByte('?') catch {};
        if (encoded_buf.items.len > 0) {
            final_url_buf.appendSlice(encoded_buf.items) catch {};
        }
        if (frag_slice.len > 0) {
            final_url_buf.appendSlice(frag_slice) catch {};
        }
        const final_url_v = jsNewString(ctx, final_url_buf.items);
        defer JS_FreeValue(ctx, final_url_v);

        if (fcIsObj(target_iframe) && has_nav_iframe) {
            let is_same_doc_hash = false;
            if (!fcDispatchTargetIframeNavigateEvent(ctx, g, target_iframe, form, submitter, final_url_v, false, jsNull(), &is_same_doc_hash)) return;
            if (is_same_doc_hash) {
                if (fcApplyIframeSameDocHash(ctx, target_iframe, final_url_v)) return;
            }
            const res = fcCall2(ctx, nav_iframe_fn, holder, target_iframe, final_url_v);
            JS_FreeValue(ctx, res);
            return;
        }
        if (std.mem.eql(u8, ft_trimmed, "_blank")) {
            const open_popup_fn = unsafe { JS_GetPropertyStr(ctx, holder, "__capsurf_open_popup") };
            defer JS_FreeValue(ctx, open_popup_fn);
            if (JS_IsFunction(ctx, open_popup_fn)) {
                let has_noopener = false;
                let has_opener = false;
                const rel_attr = fcGetAttrVal(ctx, form, "rel");
                if (!jsIsNull(rel_attr) && !jsIsUndefined(rel_attr)) {
                    if (rel_s := fcJsValToAlloc(ctx, rel_attr)) {
                        defer hfCFree(rel_s);
                        let ri: usize = 0;
                        while (ri < rel_s.len) {
                            while (ri < rel_s.len && (rel_s[ri] == ' ' || rel_s[ri] == '\t' || rel_s[ri] == '\n' || rel_s[ri] == '\r')) : (ri += 1) {}
                            const rstart = ri;
                            while (ri < rel_s.len && rel_s[ri] != ' ' && rel_s[ri] != '\t' && rel_s[ri] != '\n' && rel_s[ri] != '\r') : (ri += 1) {}
                            if (ri > rstart) {
                                const tok = rel_s[rstart..ri];
                                if (std.ascii.eqlIgnoreCase(tok, "noopener") || std.ascii.eqlIgnoreCase(tok, "noreferrer")) {
                                    has_noopener = true;
                                } else if (std.ascii.eqlIgnoreCase(tok, "opener")) {
                                    has_opener = true;
                                }
                            }
                        }
                    }
                }
                JS_FreeValue(ctx, rel_attr);
                const is_noopener = if (has_opener) false else has_noopener;
                const owner_win = if (fcIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "defaultView") } else jsUndefined();
                defer JS_FreeValue(ctx, owner_win);
                const pop_res = fcCall3(ctx, open_popup_fn, holder, final_url_v, jsBool(is_noopener), owner_win);
                JS_FreeValue(ctx, pop_res);
                return;
            }
        }
        fcDeleteProp(ctx, holder, "__capsurf_pending_navigation_post");
        if (!fcDispatchFormNavigateEvent(ctx, g, form, submitter, final_url_v, false, jsNull())) return;
        navigateTo(ctx, final_url_v);
        return;
    }

    // POST submission
    let post_end: usize = target_url_s.len;
    if (h_idx := std.mem.indexOfScalar(u8, target_url_s, '#')) post_end = h_idx;
    const post_url_v = jsNewString(ctx, target_url_s[0..post_end]);
    defer JS_FreeValue(ctx, post_url_v);

    let body_str_v = jsNewString(ctx, encoded_buf.items);
    let body_payload_v = JS_DupValue(ctx, body_str_v);
    let content_type_v = jsNewString(ctx, "application/x-www-form-urlencoded");
    defer JS_FreeValue(ctx, body_str_v);
    defer JS_FreeValue(ctx, body_payload_v);
    defer JS_FreeValue(ctx, content_type_v);

    if (enctype_kind == 2) {
        // text/plain
        let lines_buf = OwnedBytes.init(std.heap.c_allocator);
        defer lines_buf.deinit();
        let li: u32 = 0;
        while (li < entries_len) : (li += 1) {
            const ent = JS_GetPropertyUint32(ctx, entries, li);
            const k_v = unsafe { JS_GetPropertyStr(ctx, ent, "name") };
            const v_v = unsafe { JS_GetPropertyStr(ctx, ent, "value") };
            if (ks := fcJsValToAlloc(ctx, k_v)) {
                lines_buf.appendSlice(ks) catch {};
                hfCFree(ks);
            }
            lines_buf.appendByte('=') catch {};
            if (vs := fcJsValToAlloc(ctx, v_v)) {
                lines_buf.appendSlice(vs) catch {};
                hfCFree(vs);
            }
            lines_buf.appendSlice("\r\n") catch {};
            JS_FreeValue(ctx, k_v);
            JS_FreeValue(ctx, v_v);
            JS_FreeValue(ctx, ent);
        }
        JS_FreeValue(ctx, body_str_v);
        JS_FreeValue(ctx, body_payload_v);
        JS_FreeValue(ctx, content_type_v);
        body_str_v = jsNewString(ctx, lines_buf.items);
        body_payload_v = JS_DupValue(ctx, body_str_v);
        content_type_v = jsNewString(ctx, "text/plain");
    } else if (enctype_kind == 1) {
        // multipart/form-data
        const boundary = "----CapSurfFormBoundary7MA4YWxkTrZu0gW";
        const enc = fcNewGlobal0(ctx, "TextEncoder");
        defer JS_FreeValue(ctx, enc);
        const u8_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Uint8Array") };
        defer JS_FreeValue(ctx, u8_ctor);

        const chunks = JS_NewArray(ctx);
        defer JS_FreeValue(ctx, chunks);
        let chunk_count: u32 = 0;
        let total_len: u32 = 0;

        const crlf_s = jsNewString(ctx, "\r\n");
        const crlf_bytes = fcCallMethod1(ctx, enc, "encode", crlf_s);
        JS_FreeValue(ctx, crlf_s);
        defer JS_FreeValue(ctx, crlf_bytes);

        let mi: u32 = 0;
        while (mi < entries_len) : (mi += 1) {
            const ent = JS_GetPropertyUint32(ctx, entries, mi);
            const f_v = unsafe { JS_GetPropertyStr(ctx, ent, "file") };
            const n_v = unsafe { JS_GetPropertyStr(ctx, ent, "name") };
            const v_v = unsafe { JS_GetPropertyStr(ctx, ent, "value") };
            const n_s = fcJsValToAlloc(ctx, n_v) ?? "";
            const has_n = !jsIsNull(n_v) && !jsIsUndefined(n_v);

            if (fcIsObj(f_v)) {
                const fn_v = unsafe { JS_GetPropertyStr(ctx, f_v, "name") };
                const ft_v = unsafe { JS_GetPropertyStr(ctx, f_v, "type") };
                let hdr = OwnedBytes.init(std.heap.c_allocator);
                hdr.appendSlice("--") catch {};
                hdr.appendSlice(boundary) catch {};
                hdr.appendSlice("\r\nContent-Disposition: form-data; name=\"") catch {};
                appendReplaceQuotes(&hdr, n_s);
                hdr.appendSlice("\"; filename=\"") catch {};
                if (!jsIsNull(fn_v) && !jsIsUndefined(fn_v)) {
                    if (fns := fcJsValToAlloc(ctx, fn_v)) {
                        appendReplaceQuotes(&hdr, fns);
                        hfCFree(fns);
                    }
                }
                hdr.appendSlice("\"\r\nContent-Type: ") catch {};
                if (webidlToBoolean(ctx, ft_v)) {
                    if (fts := fcJsValToAlloc(ctx, ft_v)) {
                        hdr.appendSlice(fts) catch {};
                        hfCFree(fts);
                    }
                } else {
                    hdr.appendSlice("application/octet-stream") catch {};
                }
                hdr.appendSlice("\r\n\r\n") catch {};
                const hdr_js = jsNewString(ctx, hdr.items);
                hdr.deinit();
                const hdr_u8 = fcCallMethod1(ctx, enc, "encode", hdr_js);
                JS_FreeValue(ctx, hdr_js);
                if (fcIsObj(hdr_u8)) {
                    total_len += fcGetPropU32(ctx, hdr_u8, "length");
                    * = JS_SetPropertyUint32(ctx, chunks, chunk_count, hdr_u8);
                    chunk_count += 1;
                } else {
                    JS_FreeValue(ctx, hdr_u8);
                }

                const fbytes = unsafe { JS_GetPropertyStr(ctx, f_v, "_bytes") };
                if (fcIsObj(fbytes)) {
                    const fblen = fcGetPropU32(ctx, fbytes, "length");
                    if (fblen > 0) {
                        let u8_chunk = if (JS_IsFunction(ctx, u8_ctor) && unsafe { JS_IsInstanceOf(ctx, fbytes, u8_ctor) } > 0)
                            JS_DupValue(ctx, fbytes)
                        else
                            fcNewGlobal1(ctx, "Uint8Array", fbytes);
                        if (fcIsObj(u8_chunk)) {
                            total_len += fcGetPropU32(ctx, u8_chunk, "length");
                            * = JS_SetPropertyUint32(ctx, chunks, chunk_count, u8_chunk);
                            chunk_count += 1;
                        } else {
                            JS_FreeValue(ctx, u8_chunk);
                        }
                    }
                }
                JS_FreeValue(ctx, fbytes);

                if (fcIsObj(crlf_bytes)) {
                    total_len += fcGetPropU32(ctx, crlf_bytes, "length");
                    * = JS_SetPropertyUint32(ctx, chunks, chunk_count, JS_DupValue(ctx, crlf_bytes));
                    chunk_count += 1;
                }
                JS_FreeValue(ctx, fn_v);
                JS_FreeValue(ctx, ft_v);
            } else {
                const val_s = fcJsValToAlloc(ctx, v_v) ?? "";
                const has_v = !jsIsNull(v_v) && !jsIsUndefined(v_v);
                let part = OwnedBytes.init(std.heap.c_allocator);
                part.appendSlice("--") catch {};
                part.appendSlice(boundary) catch {};
                part.appendSlice("\r\nContent-Disposition: form-data; name=\"") catch {};
                appendReplaceQuotes(&part, n_s);
                part.appendSlice("\"\r\n\r\n") catch {};
                part.appendSlice(val_s) catch {};
                part.appendSlice("\r\n") catch {};
                if (has_v) hfCFree(val_s);
                const part_js = jsNewString(ctx, part.items);
                part.deinit();
                const part_u8 = fcCallMethod1(ctx, enc, "encode", part_js);
                JS_FreeValue(ctx, part_js);
                if (fcIsObj(part_u8)) {
                    total_len += fcGetPropU32(ctx, part_u8, "length");
                    * = JS_SetPropertyUint32(ctx, chunks, chunk_count, part_u8);
                    chunk_count += 1;
                } else {
                    JS_FreeValue(ctx, part_u8);
                }
            }
            if (has_n) hfCFree(n_s);
            JS_FreeValue(ctx, f_v);
            JS_FreeValue(ctx, n_v);
            JS_FreeValue(ctx, v_v);
            JS_FreeValue(ctx, ent);
        }

        const end_js = jsNewString(ctx, "--" ++ boundary ++ "--\r\n");
        const end_u8 = fcCallMethod1(ctx, enc, "encode", end_js);
        JS_FreeValue(ctx, end_js);
        if (fcIsObj(end_u8)) {
            total_len += fcGetPropU32(ctx, end_u8, "length");
            * = JS_SetPropertyUint32(ctx, chunks, chunk_count, end_u8);
            chunk_count += 1;
        } else {
            JS_FreeValue(ctx, end_u8);
        }

        const total_v = jsInt(@as(i32, @intCast(total_len)));
        const out_u8 = fcNewGlobal1(ctx, "Uint8Array", total_v);
        JS_FreeValue(ctx, total_v);
        if (fcIsObj(out_u8)) {
            let offset: u32 = 0;
            let ci: u32 = 0;
            while (ci < chunk_count) : (ci += 1) {
                const ch = JS_GetPropertyUint32(ctx, chunks, ci);
                const off_v = jsInt(@as(i32, @intCast(offset)));
                const res = fcCallMethod2(ctx, out_u8, "set", ch, off_v);
                JS_FreeValue(ctx, res);
                JS_FreeValue(ctx, off_v);
                offset += fcGetPropU32(ctx, ch, "length");
                JS_FreeValue(ctx, ch);
            }
            JS_FreeValue(ctx, body_payload_v);
            body_payload_v = out_u8;
            if (fcIsObj(target_iframe)) {
                JS_FreeValue(ctx, body_str_v);
                body_str_v = utf8BytesToJsStr(ctx, out_u8);
            }
        } else {
            JS_FreeValue(ctx, out_u8);
        }
        JS_FreeValue(ctx, content_type_v);
        content_type_v = jsNewString(ctx, "multipart/form-data; boundary=" ++ boundary);
    }

    if (fcIsObj(target_iframe) && has_nav_iframe) {
        let is_same_doc_hash = false;
        if (!fcDispatchTargetIframeNavigateEvent(ctx, g, target_iframe, form, submitter, post_url_v, true, form_data_obj, &is_same_doc_hash)) return;
        let ref_pol = if (fcIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "_referrerPolicy") } else jsUndefined();
        if (!webidlToBoolean(ctx, ref_pol)) {
            JS_FreeValue(ctx, ref_pol);
            ref_pol = jsNewString(ctx, "");
        }
        defer JS_FreeValue(ctx, ref_pol);
        let cb_data: [5]JSValue = [target_iframe, post_url_v, body_payload_v, content_type_v, ref_pol];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_form_post_iframe_cb, "postIframe", 0, 0, 5, @ptrCast(&cb_data[0])) };
        scheduleMicrotask(ctx, cb);
        JS_FreeValue(ctx, cb);
        return;
    }

    const apply_iframe_fn = unsafe { JS_GetPropertyStr(ctx, holder, "__capsurf_apply_iframe_html") };
    defer JS_FreeValue(ctx, apply_iframe_fn);
    if (fcIsObj(target_iframe) && JS_IsFunction(ctx, apply_iframe_fn)) {
        let req_query: []const u8 = "";
        if (q_idx := std.mem.indexOfScalar(u8, target_url_s[0..post_end], '?')) {
            req_query = target_url_s[q_idx..post_end];
        }
        let echo = OwnedBytes.init(std.heap.c_allocator);
        defer echo.deinit();
        echo.appendSlice("<!doctype html><html><body><div id=\"method\">POST</div><div id=\"ctype\">") catch {};
        if (cts := fcJsValToAlloc(ctx, content_type_v)) {
            appendEscapedHtml(&echo, cts);
            hfCFree(cts);
        }
        echo.appendSlice("</div><div id=\"body\">") catch {};
        if (bs := fcJsValToAlloc(ctx, body_str_v)) {
            appendEscapedHtml(&echo, bs);
            hfCFree(bs);
        }
        echo.appendSlice("</div><div id=\"query\">") catch {};
        appendEscapedHtml(&echo, req_query);
        echo.appendSlice("</div></body></html>") catch {};

        const echo_v = jsNewString(ctx, echo.items);
        defer JS_FreeValue(ctx, echo_v);
        let cb_data: [3]JSValue = [target_iframe, post_url_v, echo_v];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_form_echo_iframe_cb, "echoIframe", 0, 0, 3, @ptrCast(&cb_data[0])) };
        scheduleMicrotask(ctx, cb);
        JS_FreeValue(ctx, cb);
        return;
    }

    if (!fcDispatchFormNavigateEvent(ctx, g, form, submitter, post_url_v, true, form_data_obj)) return;
    const pending = JS_NewObject(ctx);
    fcSetProp(ctx, pending, "url", JS_DupValue(ctx, post_url_v));
    fcSetProp(ctx, pending, "method", jsNewString(ctx, "POST"));
    fcSetProp(ctx, pending, "body", JS_DupValue(ctx, body_payload_v));
    fcSetProp(ctx, pending, "contentType", JS_DupValue(ctx, content_type_v));
    fcSetProp(ctx, holder, "__capsurf_pending_navigation_post", pending);
    navigateTo(ctx, post_url_v);
}

fn submitForm(ctx: *JSContext, form: JSValue, submitter: JSValue) {
    if (!fcIsObj(form) || !fcGetPropBool(ctx, form, "isConnected")) return;
    const no_val = fcHasAttr(ctx, form, "novalidate") || (fcIsObj(submitter) && fcHasAttr(ctx, submitter, "formnovalidate"));
    if (!no_val) {
        let dummy_argv: [1]JSValue = [jsUndefined()];
        const cv_res = qjs_form_check_validity(ctx, form, 0, unsafe { @ptrCast(&dummy_argv[0]) });
        const cv_ok = webidlToBoolean(ctx, cv_res);
        JS_FreeValue(ctx, cv_res);
        if (!cv_ok) return;
    }

    let eff_method: []u8 = "";
    let has_eff_alloc = false;
    if (fcIsObj(submitter)) {
        const sm = fcGetAttrVal(ctx, submitter, "formmethod");
        if (!jsIsNull(sm) && !jsIsUndefined(sm)) {
            if (s := fcJsValToAlloc(ctx, sm)) {
                if (s.len > 0) {
                    eff_method = s;
                    has_eff_alloc = true;
                } else {
                    hfCFree(s);
                }
            }
        }
        JS_FreeValue(ctx, sm);
    }
    if (!has_eff_alloc) {
        const fm = fcGetAttrVal(ctx, form, "method");
        if (!jsIsNull(fm) && !jsIsUndefined(fm)) {
            if (s := fcJsValToAlloc(ctx, fm)) {
                eff_method = s;
                has_eff_alloc = true;
            }
        }
        JS_FreeValue(ctx, fm);
    }
    defer if (has_eff_alloc) hfCFree(eff_method);
    const is_dialog = fcAsciiEqIgnoreCase(eff_method, "dialog");

    const ev_type = jsNewString(ctx, "submit");
    const opts = JS_NewObject(ctx);
    fcSetProp(ctx, opts, "bubbles", jsBool(true));
    fcSetProp(ctx, opts, "cancelable", jsBool(true));
    fcSetProp(ctx, opts, "submitter", if (fcIsObj(submitter)) JS_DupValue(ctx, submitter) else jsNull());
    let ev = fcNewGlobal2(ctx, "SubmitEvent", ev_type, opts);
    if (jsIsException(ev) || !fcIsObj(ev)) {
        if (jsIsException(ev)) JS_FreeValue(ctx, ev);
        ev = fcNewGlobal2(ctx, "Event", ev_type, opts);
        if (fcIsObj(ev)) {
            fcSetProp(ctx, ev, "submitter", if (fcIsObj(submitter)) JS_DupValue(ctx, submitter) else jsNull());
        }
    }
    JS_FreeValue(ctx, ev_type);
    JS_FreeValue(ctx, opts);
    defer JS_FreeValue(ctx, ev);

    const disp_res = fcCallMethod1(ctx, form, "dispatchEvent", ev);
    JS_FreeValue(ctx, disp_res);
    if (fcGetPropBool(ctx, ev, "defaultPrevented")) return;

    if (is_dialog) {
        let dlg = unsafe { JS_GetPropertyStr(ctx, form, "parentNode") };
        while (fcIsObj(dlg)) {
            if (fcGetPropI32(ctx, dlg, "nodeType", 0) == 1) {
                if (fcIsTag(ctx, dlg, "dialog")) break;
            }
            const nxt = unsafe { JS_GetPropertyStr(ctx, dlg, "parentNode") };
            JS_FreeValue(ctx, dlg);
            dlg = nxt;
        }
        defer JS_FreeValue(ctx, dlg);
        if (fcIsObj(dlg) && fcGetPropBool(ctx, dlg, "open")) {
            const close_fn = unsafe { JS_GetPropertyStr(ctx, dlg, "close") };
            defer JS_FreeValue(ctx, close_fn);
            if (JS_IsFunction(ctx, close_fn)) {
                if (fcIsObj(submitter) && fcHasAttr(ctx, submitter, "value")) {
                    const rv = fcGetAttrVal(ctx, submitter, "value");
                    const res = fcCall1(ctx, close_fn, dlg, rv);
                    JS_FreeValue(ctx, res);
                    JS_FreeValue(ctx, rv);
                } else {
                    const res = fcCall0(ctx, close_fn, dlg);
                    JS_FreeValue(ctx, res);
                }
            }
        }
        return;
    }

    performFormSubmission(ctx, form, submitter);
}

// ============================================================================
// HTMLFormElement Implementation
// ============================================================================

fn fcRequireLocalNameBrand(ctx: *JSContext, this_val: JSValue, expected: []const u8): bool {
    if (!fcIsObj(this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        taClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        taClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        taClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        taClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != expected.len) return false;
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, expected);
}

fn fcHasOwnProp(ctx: *JSContext, obj: JSValue, prop_name: [*:0]const u8): bool {
    if (!fcIsObj(obj)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    if (!fcIsObj(obj_ctor)) return false;
    const obj_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
    defer JS_FreeValue(ctx, obj_proto);
    if (!fcIsObj(obj_proto)) return false;
    const hop = unsafe { JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty") };
    defer JS_FreeValue(ctx, hop);
    if (!JS_IsFunction(ctx, hop)) return false;
    const key = jsNewString(ctx, std.mem.span(prop_name));
    defer JS_FreeValue(ctx, key);
    const res = fcCall1(ctx, hop, obj, key);
    if (jsIsException(res)) {
        taClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn fcRequireFormRelListBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!fcIsObj(this_val)) return false;
    if (fcHasOwnProp(ctx, this_val, "constructor")) return false;
    return fcRequireLocalNameBrand(ctx, this_val, "form");
}

fn fcRequireFormBrand(ctx: *JSContext, this_val: JSValue): bool {
    return fcRequireLocalNameBrand(ctx, this_val, "form");
}

fn fcRequireOptionBrand(ctx: *JSContext, this_val: JSValue): bool {
    return fcRequireLocalNameBrand(ctx, this_val, "option");
}

fn fcRequireOptGroupBrand(ctx: *JSContext, this_val: JSValue): bool {
    return fcRequireLocalNameBrand(ctx, this_val, "optgroup");
}

fn fcRequireSelectBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!fcIsObj(this_val)) return false;
    if (fcHasOwnProp(ctx, this_val, "constructor")) return false;
    return fcRequireLocalNameBrand(ctx, this_val, "select");
}

fn fcRequireTextAreaBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!fcIsObj(this_val)) return false;
    if (fcHasOwnProp(ctx, this_val, "constructor")) return false;
    return fcRequireLocalNameBrand(ctx, this_val, "textarea");
}

fn fcDefineReadonlyGetter(
    ctx: *JSContext,
    proto: JSValue,
    prop_name: [*:0]const u8,
    getter_name: [*:0]const u8,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
) {
    const atom = JS_NewAtom(ctx, prop_name);
    defer JS_FreeAtom(ctx, atom);
    const g_fn = unsafe { JS_NewCFunction2(ctx, getter, getter_name, 0, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g_fn, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
}

@c fn qjs_select_get_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_fc_get_will_validate(ctx, this_val, argc, argv);
}

@c fn qjs_select_get_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_fc_get_validity(ctx, this_val, argc, argv);
}

@c fn qjs_select_get_validation_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_fc_get_validation_message(ctx, this_val, argc, argv);
}

@c fn qjs_select_set_custom_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'setCustomValidity' on 'HTMLSelectElement': 1 argument required, but only 0 present.");
    return qjs_fc_set_custom_validity(ctx, this_val, argc, argv);
}

@c fn qjs_select_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_fc_check_validity(ctx, this_val, argc, argv);
}

@c fn qjs_select_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_fc_report_validity(ctx, this_val, argc, argv);
}

fn fcGetLabelsForControl(ctx: *JSContext, this_val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getLabelsForControl") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    return fcCall1(ctx, fn_val, jsUndefined(), this_val);
}

@c fn qjs_select_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return fcGetLabelsForControl(ctx, this_val);
}

@c fn qjs_select_show_picker(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

@c fn qjs_textarea_get_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_fc_get_will_validate(ctx, this_val, argc, argv);
}

@c fn qjs_textarea_get_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_fc_get_validity(ctx, this_val, argc, argv);
}

@c fn qjs_textarea_get_validation_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_fc_get_validation_message(ctx, this_val, argc, argv);
}

@c fn qjs_textarea_set_custom_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'setCustomValidity' on 'HTMLTextAreaElement': 1 argument required, but only 0 present.");
    return qjs_fc_set_custom_validity(ctx, this_val, argc, argv);
}

@c fn qjs_textarea_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_fc_check_validity(ctx, this_val, argc, argv);
}

@c fn qjs_textarea_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_fc_report_validity(ctx, this_val, argc, argv);
}

@c fn qjs_textarea_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return fcGetLabelsForControl(ctx, this_val);
}

@c fn qjs_html_form_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Illegal constructor");
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_CallConstructor2(ctx, html_el, new_target, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
        if (!jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_form_elements_getter_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const form = unsafe { func_data[0] };
    return collectFormControls(ctx, form);
}

@c fn qjs_form_get_elements(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const rs = fcGetRealmState(ctx);
    if (r := rs) {
        if (fcIsObj(r.form_elements_map)) {
            const cached = fcCallMethod1(ctx, r.form_elements_map, "get", this_val);
            if (fcIsObj(cached)) return cached;
            JS_FreeValue(ctx, cached);
        }
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let col_ctor = unsafe { JS_GetPropertyStr(ctx, g, "HTMLFormControlsCollection") };
    if (!fcIsObj(col_ctor)) {
        JS_FreeValue(ctx, col_ctor);
        col_ctor = unsafe { JS_GetPropertyStr(ctx, g, "HTMLCollection") };
    }
    defer JS_FreeValue(ctx, col_ctor);
    const col_proto = if (fcIsObj(col_ctor)) unsafe { JS_GetPropertyStr(ctx, col_ctor, "prototype") } else jsUndefined();
    defer JS_FreeValue(ctx, col_proto);

    const target = JS_NewObject(ctx);
    if (fcIsObj(col_proto)) {
        * = JS_SetPrototype(ctx, target, col_proto);
    }
    fcSetProp(ctx, target, "_isFormControlsCollection", jsBool(true));

    let cb_data: [1]JSValue = [this_val];
    const getter_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_form_elements_getter_cb, "getElements", 0, 0, 1, @ptrCast(&cb_data[0])) };
    const col = fcMakeHtmlCollection(ctx, getter_fn, target);
    JS_FreeValue(ctx, getter_fn);
    JS_FreeValue(ctx, target);

    if (r := rs) {
        if (fcIsObj(r.form_elements_map) && fcIsObj(col)) {
            const res = fcCallMethod2(ctx, r.form_elements_map, "set", this_val, col);
            JS_FreeValue(ctx, res);
        }
    }
    return col;
}

@c fn qjs_form_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const els = unsafe { JS_GetPropertyStr(ctx, this_val, "elements") };
    defer JS_FreeValue(ctx, els);
    if (!fcIsObj(els)) return jsInt(0);
    const len = fcGetPropU32(ctx, els, "length");
    let count: i32 = 0;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const e = JS_GetPropertyUint32(ctx, els, i);
        if (fcIsObj(e)) {
            if (fcIsTag(ctx, e, "input")) {
                let tv = unsafe { JS_GetPropertyStr(ctx, e, "type") };
                if (jsIsNull(tv) || jsIsUndefined(tv) || !webidlToBoolean(ctx, tv)) {
                    JS_FreeValue(ctx, tv);
                    tv = fcGetAttrVal(ctx, e, "type");
                }
                let is_img = false;
                if (!jsIsNull(tv) && !jsIsUndefined(tv)) {
                    if (ts := fcJsValToAlloc(ctx, tv)) {
                        is_img = fcAsciiEqIgnoreCase(ts, "image");
                        hfCFree(ts);
                    }
                }
                JS_FreeValue(ctx, tv);
                if (is_img) {
                    JS_FreeValue(ctx, e);
                    continue;
                }
            }
        }
        JS_FreeValue(ctx, e);
        count += 1;
    }
    return jsInt(count);
}

@c fn qjs_form_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const name = fcArgAt(argc, argv, 0);
    if (!webidlToBoolean(ctx, name)) return jsNull();
    const els = unsafe { JS_GetPropertyStr(ctx, this_val, "elements") };
    defer JS_FreeValue(ctx, els);
    return fcCallMethod1(ctx, els, "namedItem", name);
}

@c fn qjs_form_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = fcArgAt(argc, argv, 0);
    const els = unsafe { JS_GetPropertyStr(ctx, this_val, "elements") };
    defer JS_FreeValue(ctx, els);
    return fcCallMethod1(ctx, els, "item", idx);
}

@c fn qjs_form_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "name");
}

@c fn qjs_form_set_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "name", fcArgAt(argc, argv, 0));
}

@c fn qjs_form_get_method(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = fcGetAttrVal(ctx, this_val, "method");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNewString(ctx, "get");
    const s = fcJsValToAlloc(ctx, v) ?? return jsNewString(ctx, "get");
    defer hfCFree(s);
    if (fcAsciiEqIgnoreCase(s, "post")) return jsNewString(ctx, "post");
    if (fcAsciiEqIgnoreCase(s, "dialog")) return jsNewString(ctx, "dialog");
    return jsNewString(ctx, "get");
}

@c fn qjs_form_set_method(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "method", fcArgAt(argc, argv, 0));
}

@c fn qjs_form_get_autocomplete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = fcGetAttrVal(ctx, this_val, "autocomplete");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNewString(ctx, "on");
    const s = fcJsValToAlloc(ctx, v) ?? return jsNewString(ctx, "on");
    defer hfCFree(s);
    if (fcAsciiEqIgnoreCase(s, "off")) return jsNewString(ctx, "off");
    return jsNewString(ctx, "on");
}

@c fn qjs_form_set_autocomplete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "autocomplete", fcArgAt(argc, argv, 0));
}

fn resolveFormActionUrlImpl(ctx: *JSContext, el: JSValue, attr_name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let doc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    if (!fcIsObj(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    }
    defer JS_FreeValue(ctx, doc);

    let doc_url = jsUndefined();
    if (fcIsObj(doc)) {
        doc_url = unsafe { JS_GetPropertyStr(ctx, doc, "URL") };
        if (!webidlToBoolean(ctx, doc_url)) {
            JS_FreeValue(ctx, doc_url);
            const dloc = unsafe { JS_GetPropertyStr(ctx, doc, "location") };
            if (fcIsObj(dloc)) {
                doc_url = unsafe { JS_GetPropertyStr(ctx, dloc, "href") };
            }
            JS_FreeValue(ctx, dloc);
        }
    }
    if (!webidlToBoolean(ctx, doc_url)) {
        JS_FreeValue(ctx, doc_url);
        doc_url = jsNewString(ctx, "about:blank");
    }
    defer JS_FreeValue(ctx, doc_url);

    const raw = fcGetAttrVal(ctx, el, attr_name);
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return JS_DupValue(ctx, doc_url);
    }
    const raw_s = fcJsValToAlloc(ctx, raw) ?? return raw;
    defer hfCFree(raw_s);
    const raw_trimmed = fcTrimAscii(raw_s);
    if (raw_trimmed.len == 0) {
        JS_FreeValue(ctx, raw);
        return JS_DupValue(ctx, doc_url);
    }

    let base_url = JS_DupValue(ctx, doc_url);
    if (fcIsObj(doc)) {
        const sel = jsNewString(ctx, "base[href]");
        const base_el = fcCallMethod1(ctx, doc, "querySelector", sel);
        JS_FreeValue(ctx, sel);
        if (fcIsObj(base_el)) {
            const b_href = fcGetAttrVal(ctx, base_el, "href");
            if (!jsIsNull(b_href) && !jsIsUndefined(b_href)) {
                if (bs := fcJsValToAlloc(ctx, b_href)) {
                    const bt = fcTrimAscii(bs);
                    if (bt.len > 0) {
                        const bt_v = jsNewString(ctx, bt);
                        const u = fcNewGlobal2(ctx, "URL", bt_v, doc_url);
                        JS_FreeValue(ctx, bt_v);
                        if (!jsIsException(u) && fcIsObj(u)) {
                            const href_v = unsafe { JS_GetPropertyStr(ctx, u, "href") };
                            if (!jsIsUndefined(href_v)) {
                                JS_FreeValue(ctx, base_url);
                                base_url = href_v;
                            } else {
                                JS_FreeValue(ctx, href_v);
                            }
                        }
                        JS_FreeValue(ctx, u);
                    }
                    hfCFree(bs);
                }
            }
            JS_FreeValue(ctx, b_href);
        }
        JS_FreeValue(ctx, base_el);
    }
    defer JS_FreeValue(ctx, base_url);

    const rt_v = jsNewString(ctx, raw_trimmed);
    const url_obj2 = fcNewGlobal2(ctx, "URL", rt_v, base_url);
    JS_FreeValue(ctx, rt_v);
    if (!jsIsException(url_obj2) && fcIsObj(url_obj2)) {
        const res = unsafe { JS_GetPropertyStr(ctx, url_obj2, "href") };
        JS_FreeValue(ctx, url_obj2);
        JS_FreeValue(ctx, raw);
        return res;
    }
    JS_FreeValue(ctx, url_obj2);
    return raw;
}

@c fn qjs_resolve_form_action_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const el = fcArgAt(argc, argv, 0);
    const attr_v = fcArgAt(argc, argv, 1);
    const attr_s = fcJsValToAlloc(ctx, attr_v) ?? return jsNewString(ctx, "about:blank");
    defer hfCFree(attr_s);
    const c_name = std.heap.c_allocator.allocSentinel(u8, attr_s.len, 0) catch return jsNewString(ctx, "about:blank");
    defer hfCFree(c_name);
    unsafe { @memcpy(c_name[0..attr_s.len], attr_s); }
    return resolveFormActionUrlImpl(ctx, el, c_name.ptr);
}

@c fn qjs_form_get_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return resolveFormActionUrlImpl(ctx, this_val, "action");
}

@c fn qjs_form_set_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "action", fcArgAt(argc, argv, 0));
}

@c fn qjs_form_get_enctype(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = fcGetAttrVal(ctx, this_val, "enctype");
    defer JS_FreeValue(ctx, v);
    if (!jsIsNull(v) && !jsIsUndefined(v)) {
        if (s := fcJsValToAlloc(ctx, v)) {
            defer hfCFree(s);
            if (fcAsciiEqIgnoreCase(s, "multipart/form-data")) return jsNewString(ctx, "multipart/form-data");
            if (fcAsciiEqIgnoreCase(s, "text/plain")) return jsNewString(ctx, "text/plain");
        }
    }
    return jsNewString(ctx, "application/x-www-form-urlencoded");
}

@c fn qjs_form_set_enctype(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "enctype", fcArgAt(argc, argv, 0));
}

@c fn qjs_form_get_encoding(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return unsafe { JS_GetPropertyStr(ctx, this_val, "enctype") };
}

@c fn qjs_form_set_encoding(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    fcSetProp(ctx, this_val, "enctype", JS_DupValue(ctx, fcArgAt(argc, argv, 0)));
    return jsUndefined();
}

@c fn qjs_form_get_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "target");
}
@c fn qjs_form_set_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "target", fcArgAt(argc, argv, 0));
}

@c fn qjs_form_get_accept_charset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "accept-charset");
}
@c fn qjs_form_set_accept_charset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "accept-charset", fcArgAt(argc, argv, 0));
}

@c fn qjs_form_get_no_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "novalidate");
}
@c fn qjs_form_set_no_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetBool(ctx, this_val, "novalidate", fcArgAt(argc, argv, 0));
}

@c fn qjs_form_get_rel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "rel");
}
@c fn qjs_form_set_rel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "rel", fcArgAt(argc, argv, 0));
}

@c fn qjs_form_rel_get_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const form = unsafe { func_data[0] };
    return htmlReflectGetStr(ctx, form, "rel");
}

@c fn qjs_form_rel_set_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const form = unsafe { func_data[0] };
    return htmlReflectSetStr(ctx, form, "rel", fcArgAt(argc, argv, 0));
}

@c fn qjs_form_get_rel_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormRelListBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, "_relList") };
    if (!jsIsUndefined(cached) && !jsIsNull(cached)) return cached;
    JS_FreeValue(ctx, cached);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dtl_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMTokenList") };
    defer JS_FreeValue(ctx, dtl_ctor);
    if (!JS_IsFunction(ctx, dtl_ctor)) return jsUndefined();

    let sup_set = jsNull();
    const set_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Set") };
    if (JS_IsFunction(ctx, set_ctor)) {
        const arr = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, arr, 0, jsNewString(ctx, "noopener"));
        * = JS_SetPropertyUint32(ctx, arr, 1, jsNewString(ctx, "noreferrer"));
        * = JS_SetPropertyUint32(ctx, arr, 2, jsNewString(ctx, "opener"));
        let sargs: [1]JSValue = [arr];
        sup_set = JS_CallConstructor(ctx, set_ctor, 1, unsafe { @ptrCast(&sargs[0]) });
        JS_FreeValue(ctx, arr);
        if (jsIsException(sup_set)) {
            taClearExc(ctx);
            sup_set = jsNull();
        }
    }
    JS_FreeValue(ctx, set_ctor);
    defer JS_FreeValue(ctx, sup_set);

    let fdata: [1]JSValue = [this_val];
    const get_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_form_rel_get_cb, "getRel", 0, 0, 1, @ptrCast(&fdata[0])) };
    const set_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_form_rel_set_cb, "setRel", 1, 0, 1, @ptrCast(&fdata[0])) };
    defer JS_FreeValue(ctx, get_fn);
    defer JS_FreeValue(ctx, set_fn);

    let cargs: [3]JSValue = [get_fn, set_fn, sup_set];
    const list_obj = JS_CallConstructor(ctx, dtl_ctor, 3, unsafe { @ptrCast(&cargs[0]) });
    if (jsIsException(list_obj)) return list_obj;
    * = unsafe { JS_SetPropertyStr(ctx, this_val, "_relList", JS_DupValue(ctx, list_obj)) };
    return list_obj;
}

@c fn qjs_form_set_rel_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormRelListBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "rel", fcArgAt(argc, argv, 0));
}

@c fn qjs_form_submit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    submitForm(ctx, this_val, jsNull());
    return jsUndefined();
}

@c fn qjs_form_request_submit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const submitter = fcArgAt(argc, argv, 0);
    if (!jsIsUndefined(submitter) && !jsIsNull(submitter)) {
        let tbuf: [32]u8 = [0; 32];
        const tag_n = fcGetTagLowerLen(ctx, submitter, tbuf[0..]);
        const tag = tbuf[0..tag_n];
        let type_v = unsafe { JS_GetPropertyStr(ctx, submitter, "type") };
        if (jsIsNull(type_v) || jsIsUndefined(type_v) || !webidlToBoolean(ctx, type_v)) {
            JS_FreeValue(ctx, type_v);
            type_v = fcGetAttrVal(ctx, submitter, "type");
        }
        let type_buf: [32]u8 = [0; 32];
        let type_n: usize = 0;
        if (!jsIsNull(type_v) && !jsIsUndefined(type_v)) {
            if (ts := fcJsValToAlloc(ctx, type_v)) {
                type_n = fcAsciiLowerLen(ts, type_buf[0..]);
                hfCFree(ts);
            }
        }
        const type_s = type_buf[0..type_n];
        JS_FreeValue(ctx, type_v);
        const is_button = (std.mem.eql(u8, tag, "button") && (std.mem.eql(u8, type_s, "submit") || type_s.len == 0)) ||
            (std.mem.eql(u8, tag, "input") && (std.mem.eql(u8, type_s, "submit") || std.mem.eql(u8, type_s, "image")));
        if (!is_button) {
            return webidlThrowTypeError(ctx, "requestSubmit: submitter must be a submit button");
        }
        const assoc = fcFindAssociatedForm(ctx, submitter);
        const same = fcIsSameElement(ctx, assoc, this_val);
        JS_FreeValue(ctx, assoc);
        if (!same) {
            return webidlThrowDOMException(ctx, "requestSubmit: submitter is not associated with this form", "NotFoundError");
        }
    }
    submitForm(ctx, this_val, if (fcIsObj(submitter)) submitter else jsNull());
    return jsUndefined();
}

@c fn qjs_form_reset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let is_form = false;
    if (rs := fcGetRealmState(ctx)) {
        if (fcIsObj(rs.form_ctor) && unsafe { JS_IsInstanceOf(ctx, this_val, rs.form_ctor) } > 0) {
            is_form = true;
        }
    }
    let valid_ns = true;
    let valid_tag = true;
    let valid_id = true;
    if (is_form) {
        const ns_v = unsafe { JS_GetPropertyStr(ctx, this_val, "namespaceURI") };
        if (!jsIsNull(ns_v) && !jsIsUndefined(ns_v)) {
            if (ns := fcJsValToAlloc(ctx, ns_v)) {
                if (ns.len > 0 && !std.mem.eql(u8, ns, HTML_NS)) valid_ns = false;
                hfCFree(ns);
            }
        }
        JS_FreeValue(ctx, ns_v);

        let tbuf: [32]u8 = [0; 32];
        const tag_n = fcGetTagLowerLen(ctx, this_val, tbuf[0..]);
        if (tag_n > 0 && !std.mem.eql(u8, tbuf[0..tag_n], "form")) {
            valid_tag = false;
        }

        const g = JS_GetGlobalObject(ctx);
        const get_cid = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getCanonicalId") };
        if (JS_IsFunction(ctx, get_cid)) {
            const cid = fcCall1(ctx, get_cid, g, this_val);
            const tid = unsafe { JS_GetPropertyStr(ctx, this_val, "_id") };
            if (!jsIsUndefined(cid) && !jsIsUndefined(tid)) {
                if (cid.tag != tid.tag || cid.u.uint64 != tid.u.uint64) {
                    valid_id = false;
                }
            }
            JS_FreeValue(ctx, tid);
            JS_FreeValue(ctx, cid);
        }
        JS_FreeValue(ctx, get_cid);
        JS_FreeValue(ctx, g);
    }
    if (!is_form || !valid_ns || !valid_tag || !valid_id) {
        return webidlThrowTypeError(ctx, "Failed to execute 'reset' on 'HTMLFormElement': Illegal invocation");
    }

    const ev_type = jsNewString(ctx, "reset");
    const opts = JS_NewObject(ctx);
    fcSetProp(ctx, opts, "bubbles", jsBool(true));
    fcSetProp(ctx, opts, "cancelable", jsBool(true));
    const evt = fcNewGlobal2(ctx, "Event", ev_type, opts);
    JS_FreeValue(ctx, ev_type);
    JS_FreeValue(ctx, opts);
    const allowed = if (fcIsObj(evt)) fcDispatchTrustedEvent(ctx, this_val, evt) else true;
    JS_FreeValue(ctx, evt);
    if (!allowed) return jsUndefined();

    const list = collectFormControls(ctx, this_val);
    defer JS_FreeValue(ctx, list);
    const pending_reset_cbs = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, pending_reset_cbs);
    let pending_reset_len: u32 = 0;
    const len = fcGetPropU32(ctx, list, "length");
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, list, i);
        if (fcIsObj(c)) {
            let tbuf: [32]u8 = [0; 32];
            const tag_n = fcGetTagLowerLen(ctx, c, tbuf[0..]);
            const tag = tbuf[0..tag_n];
            if (std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "textarea")) {
                if (std.mem.eql(u8, tag, "input")) {
                    const pre = unsafe { JS_GetPropertyStr(ctx, c, "_capsurfPreEnterAttr") };
                    if (!jsIsUndefined(pre)) {
                        const cur_attr = fcGetAttrVal(ctx, c, "value");
                        const pre_s = fcJsValToAlloc(ctx, pre) ?? "";
                        const has_pre_alloc = !jsIsNull(pre) && !jsIsUndefined(pre);
                        if (!jsIsNull(cur_attr) && !jsIsUndefined(cur_attr)) {
                            if (cur_s := fcJsValToAlloc(ctx, cur_attr)) {
                                if (cur_s.len == pre_s.len + 2 && std.mem.startsWith(u8, cur_s, pre_s) && cur_s[pre_s.len] == '\\' && cur_s[pre_s.len + 1] == 'r') {
                                    if (jsIsNull(pre)) {
                                        fcRemoveAttr(ctx, c, "value");
                                    } else {
                                        fcSetAttrStr(ctx, c, "value", pre_s);
                                    }
                                }
                                hfCFree(cur_s);
                            }
                        }
                        if (has_pre_alloc) hfCFree(pre_s);
                        JS_FreeValue(ctx, cur_attr);
                        fcDeleteProp(ctx, c, "_capsurfPreEnterAttr");
                    }
                    JS_FreeValue(ctx, pre);
                }

                const def_val = unsafe { JS_GetPropertyStr(ctx, c, "defaultValue") };
                if (!jsIsUndefined(def_val)) {
                    fcSetProp(ctx, c, "value", def_val);
                } else {
                    JS_FreeValue(ctx, def_val);
                    const attr_v = fcGetAttrVal(ctx, c, "value");
                    if (!jsIsNull(attr_v) && !jsIsUndefined(attr_v)) {
                        fcSetProp(ctx, c, "value", attr_v);
                    } else {
                        JS_FreeValue(ctx, attr_v);
                        fcSetProp(ctx, c, "value", jsNewString(ctx, ""));
                    }
                }
                fcSetProp(ctx, c, "_valueDirty", jsBool(false));
                if (std.mem.eql(u8, tag, "textarea")) {
                    fcSetProp(ctx, c, "_value", jsUndefined());
                }

                const def_chk = unsafe { JS_GetPropertyStr(ctx, c, "defaultChecked") };
                if (!jsIsUndefined(def_chk)) {
                    fcSetProp(ctx, c, "checked", def_chk);
                } else {
                    JS_FreeValue(ctx, def_chk);
                    fcSetProp(ctx, c, "checked", jsBool(fcHasAttr(ctx, c, "checked")));
                }
                fcSetProp(ctx, c, "_checkedDirty", jsBool(false));
            } else if (std.mem.eql(u8, tag, "select")) {
                const sst = getSelectState(ctx, c);
                fcSetProp(ctx, sst, "selectedIndex", jsUndefined());
                JS_FreeValue(ctx, sst);
                fcSetProp(ctx, c, "_selectedIndex", jsUndefined());

                const sel_opts = unsafe { JS_GetPropertyStr(ctx, c, "options") };
                if (fcIsObj(sel_opts)) {
                    const olen = fcGetPropU32(ctx, sel_opts, "length");
                    let j: u32 = 0;
                    while (j < olen) : (j += 1) {
                        const o = JS_GetPropertyUint32(ctx, sel_opts, j);
                        if (fcIsObj(o)) {
                            const has_sel = fcHasAttr(ctx, o, "selected");
                            const ost = getOptionState(ctx, o);
                            fcSetProp(ctx, ost, "selected", if (has_sel) jsBool(true) else jsUndefined());
                            fcSetProp(ctx, ost, "dirty", jsBool(false));
                            JS_FreeValue(ctx, ost);
                            fcSetProp(ctx, o, "_selected", if (has_sel) jsBool(true) else jsUndefined());
                        }
                        JS_FreeValue(ctx, o);
                    }
                }
                JS_FreeValue(ctx, sel_opts);
            } else if (std.mem.eql(u8, tag, "output")) {
                const def_val = unsafe { JS_GetPropertyStr(ctx, c, "_outputDefaultValue") };
                if (def_val.tag == JS_TAG_STRING) {
                    fcSetProp(ctx, c, "textContent", def_val);
                } else {
                    JS_FreeValue(ctx, def_val);
                }
                fcSetProp(ctx, c, "_outputValueModeDefault", jsBool(true));
            } else if (std.mem.indexOfScalar(u8, tag, '-') != null) {
                const global = JS_GetGlobalObject(ctx);
                const ctor = unsafe { JS_GetPropertyStr(ctx, c, "constructor") };
                let def = jsNull();
                if (fcIsObj(ctor)) {
                    def = fcCallMethod1(ctx, global, "__capsurf_getCustomElementByCtor", ctor);
                }
                JS_FreeValue(ctx, ctor);
                if (!fcIsObj(def)) {
                    JS_FreeValue(ctx, def);
                    const tag_js = jsNewString(ctx, tag);
                    def = fcCallMethod1(ctx, global, "__capsurf_getCustomElementDefinition", tag_js);
                    JS_FreeValue(ctx, tag_js);
                }
                if (fcIsObj(def)) {
                    const fa_v = unsafe { JS_GetPropertyStr(ctx, def, "formAssociated") };
                    const is_fa = webidlToBoolean(ctx, fa_v);
                    JS_FreeValue(ctx, fa_v);
                    if (is_fa) {
                        const lc = unsafe { JS_GetPropertyStr(ctx, def, "lifecycleCallbacks") };
                        if (fcIsObj(lc)) {
                            const cb = unsafe { JS_GetPropertyStr(ctx, lc, "formResetCallback") };
                            if (JS_IsFunction(ctx, cb)) {
                                const entry = JS_NewObject(ctx);
                                fcSetProp(ctx, entry, "el", JS_DupValue(ctx, c));
                                fcSetProp(ctx, entry, "cb", cb);
                                * = JS_SetPropertyUint32(ctx, pending_reset_cbs, pending_reset_len, entry);
                                pending_reset_len += 1;
                            } else {
                                JS_FreeValue(ctx, cb);
                            }
                        }
                        JS_FreeValue(ctx, lc);
                    }
                }
                JS_FreeValue(ctx, def);
                JS_FreeValue(ctx, global);
            }
        }
        JS_FreeValue(ctx, c);
    }
    if (pending_reset_len > 0) {
        const global = JS_GetGlobalObject(ctx);
        let k: u32 = 0;
        while (k < pending_reset_len) : (k += 1) {
            const entry = JS_GetPropertyUint32(ctx, pending_reset_cbs, k);
            if (fcIsObj(entry)) {
                const el = unsafe { JS_GetPropertyStr(ctx, entry, "el") };
                const cb = unsafe { JS_GetPropertyStr(ctx, entry, "cb") };
                if (fcIsObj(el) && JS_IsFunction(ctx, cb)) {
                    const res = fcCall0(ctx, cb, el);
                    if (jsIsException(res)) {
                        const exc = JS_GetException(ctx);
                        const rep = unsafe { JS_GetPropertyStr(ctx, global, "reportError") };
                        if (JS_IsFunction(ctx, rep)) {
                            const rr = fcCall1(ctx, rep, global, exc);
                            JS_FreeValue(ctx, rr);
                        }
                        JS_FreeValue(ctx, rep);
                        JS_FreeValue(ctx, exc);
                    }
                    JS_FreeValue(ctx, res);
                }
                JS_FreeValue(ctx, cb);
                JS_FreeValue(ctx, el);
            }
            JS_FreeValue(ctx, entry);
        }
        JS_FreeValue(ctx, global);
    }
    return jsUndefined();
}

@c fn qjs_form_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireFormBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const list = collectFormControls(ctx, this_val);
    defer JS_FreeValue(ctx, list);
    const len = fcGetPropU32(ctx, list, "length");
    let all_valid = true;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, list, i);
        if (fcIsObj(c)) {
            let handled_fi = false;
            const fi = unsafe { JS_GetPropertyStr(ctx, c, "_capsurf_form_internals") };
            if (fcIsObj(fi)) {
                const fcv = unsafe { JS_GetPropertyStr(ctx, fi, "checkValidity") };
                if (JS_IsFunction(ctx, fcv)) {
                    const res = fcCall0(ctx, fcv, fi);
                    if (!webidlToBoolean(ctx, res)) all_valid = false;
                    JS_FreeValue(ctx, res);
                    handled_fi = true;
                }
                JS_FreeValue(ctx, fcv);
            }
            JS_FreeValue(ctx, fi);
            if (!handled_fi) {
                const cv = unsafe { JS_GetPropertyStr(ctx, c, "checkValidity") };
                if (JS_IsFunction(ctx, cv)) {
                    const res = fcCall0(ctx, cv, c);
                    if (!webidlToBoolean(ctx, res)) all_valid = false;
                    JS_FreeValue(ctx, res);
                }
                JS_FreeValue(ctx, cv);
            }
        }
        JS_FreeValue(ctx, c);
    }
    return jsBool(all_valid);
}

@c fn qjs_form_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return qjs_form_check_validity(ctx, this_val, argc, argv);
}

@c fn qjs_el_fallback_submit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (fcIsTag(ctx, this_val, "form")) {
        submitForm(ctx, this_val, jsNull());
    }
    return jsUndefined();
}

@c fn qjs_el_fallback_reset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (fcIsTag(ctx, this_val, "form")) {
        return qjs_form_reset(ctx, this_val, 0, argv);
    }
    return jsUndefined();
}

@c fn qjs_el_fallback_request_submit(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (fcIsTag(ctx, this_val, "form")) {
        return qjs_form_request_submit(ctx, this_val, argc, argv);
    }
    return jsUndefined();
}

fn isFormOwnKeep(prop: []const u8): bool {
    const keep: [84][]const u8 = [
        "parentNode", "parentElement", "firstChild", "lastChild", "childNodes", "children",
        "nextSibling", "previousSibling", "nextElementSibling", "previousElementSibling",
        "ownerDocument", "nodeType", "nodeName", "tagName", "localName", "namespaceURI",
        "prefix", "isConnected", "getRootNode", "contains", "hasChildNodes",
        "appendChild", "insertBefore", "removeChild", "replaceChild", "cloneNode",
        "compareDocumentPosition", "normalize", "isEqualNode", "isSameNode",
        "getAttribute", "setAttribute", "removeAttribute", "hasAttribute",
        "getAttributeNS", "setAttributeNS", "removeAttributeNS", "hasAttributeNS",
        "getAttributeNames", "attributes",
        "addEventListener", "removeEventListener", "dispatchEvent",
        "querySelector", "querySelectorAll", "getElementsByTagName", "getElementsByClassName",
        "matches", "closest", "remove", "before", "after", "replaceWith", "append", "prepend",
        "focus", "blur", "click", "getBoundingClientRect", "getClientRects",
        "style", "classList", "className", "innerHTML", "outerHTML", "textContent", "innerText",
        "constructor", "toString", "valueOf", "hasOwnProperty", "isPrototypeOf",
        "propertyIsEnumerable", "toLocaleString", "__proto__", "shadowRoot", "attachShadow",
        "dataset", "hidden", "tabIndex", "title", "lang", "dir", "slot",
    ];
    for (k of keep) {
        if (std.mem.eql(u8, prop, k)) return true;
    }
    return false;
}

fn isCanonicalArrayIndex(s: []const u8): bool {
    if (s.len == 0) return false;
    if (s.len == 1) return s[0] >= '0' && s[0] <= '9';
    if (s[0] < '1' || s[0] > '9') return false;
    let i: usize = 1;
    while (i < s.len) : (i += 1) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

@c fn qjs_form_matches_getter_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

fn lookupFormNamedProperty(ctx: *JSContext, form: JSValue, prop: []const u8): JSValue {
    const rs = fcGetRealmState(ctx);
    if (r := rs) {
        if (r.in_form_named_lookup) return jsUndefined();
        r.in_form_named_lookup = true;
    }
    defer {
        if (r := rs) r.in_form_named_lookup = false;
    }

    const controls = collectFormControls(ctx, form);
    defer JS_FreeValue(ctx, controls);
    const matches = JS_NewArray(ctx);
    let mlen: u32 = 0;

    const clen = fcGetPropU32(ctx, controls, "length");
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, controls, i);
        if (fcIsObj(c) && fcGetPropI32(ctx, c, "nodeType", 0) == 1) {
            let matched = false;
            const n_v = fcGetAttrVal(ctx, c, "name");
            if (!jsIsNull(n_v) && !jsIsUndefined(n_v)) {
                if (ns := fcJsValToAlloc(ctx, n_v)) {
                    if (std.mem.eql(u8, ns, prop)) matched = true;
                    hfCFree(ns);
                }
            }
            JS_FreeValue(ctx, n_v);
            if (!matched) {
                const id_v = fcGetAttrVal(ctx, c, "id");
                if (!jsIsNull(id_v) && !jsIsUndefined(id_v)) {
                    if (ids := fcJsValToAlloc(ctx, id_v)) {
                        if (std.mem.eql(u8, ids, prop)) matched = true;
                        hfCFree(ids);
                    }
                }
                JS_FreeValue(ctx, id_v);
            }
            if (matched) {
                const up = fcUpgradeElement(ctx, c);
                * = JS_SetPropertyUint32(ctx, matches, mlen, up);
                mlen += 1;
            }
        }
        JS_FreeValue(ctx, c);
    }

    if (mlen == 0) {
        JS_FreeValue(ctx, matches);
        return jsUndefined();
    }
    if (mlen == 1) {
        const one = JS_GetPropertyUint32(ctx, matches, 0);
        JS_FreeValue(ctx, matches);
        return one;
    }
    let cb_data: [1]JSValue = [matches];
    const getter_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_form_matches_getter_cb, "getMatches", 0, 0, 1, @ptrCast(&cb_data[0])) };
    const col = fcMakeHtmlCollection(ctx, getter_fn, jsUndefined());
    JS_FreeValue(ctx, getter_fn);
    JS_FreeValue(ctx, matches);
    return col;
}

fn reflectGet(ctx: *JSContext, target: JSValue, prop: JSValue, receiver: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") };
    defer JS_FreeValue(ctx, refl);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, refl, "get") };
    defer JS_FreeValue(ctx, get_fn);
    return fcCall3(ctx, get_fn, refl, target, prop, receiver);
}

fn reflectSet(ctx: *JSContext, target: JSValue, prop: JSValue, val: JSValue, receiver: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") };
    defer JS_FreeValue(ctx, refl);
    const set_fn = unsafe { JS_GetPropertyStr(ctx, refl, "set") };
    defer JS_FreeValue(ctx, set_fn);
    return fcCall4(ctx, set_fn, refl, target, prop, val, receiver);
}

@c fn qjs_form_proxy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const target = fcArgAt(argc, argv, 0);
    const prop = fcArgAt(argc, argv, 1);
    const receiver = fcArgAt(argc, argv, 2);

    const rs = fcGetRealmState(ctx);
    const is_proxy_self = if (r := rs) (fcIsObj(r.form_proxy) && receiver.u.uint64 == r.form_proxy.u.uint64) else false;

    if (!fcIsObj(receiver) || receiver.u.uint64 == target.u.uint64 || is_proxy_self || prop.tag != JS_TAG_STRING) {
        return reflectGet(ctx, target, prop, receiver);
    }

    const prop_s = fcJsValToAlloc(ctx, prop) ?? return reflectGet(ctx, target, prop, receiver);
    defer hfCFree(prop_s);

    if ((prop_s.len > 0 && prop_s[0] == '_') || isFormOwnKeep(prop_s)) {
        return reflectGet(ctx, target, prop, receiver);
    }

    if (isCanonicalArrayIndex(prop_s)) {
        const idx = std.fmt.parseInt(u32, prop_s, 10) catch 0xFFFF_FFFF;
        const controls = collectFormControls(ctx, receiver);
        defer JS_FreeValue(ctx, controls);
        const len = fcGetPropU32(ctx, controls, "length");
        if (idx < len) {
            const item = JS_GetPropertyUint32(ctx, controls, idx);
            const up = fcUpgradeElement(ctx, item);
            JS_FreeValue(ctx, item);
            return up;
        }
        return jsUndefined();
    }

    const named = lookupFormNamedProperty(ctx, receiver, prop_s);
    if (!jsIsUndefined(named)) return named;
    return reflectGet(ctx, target, prop, receiver);
}

@c fn qjs_form_proxy_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const target = fcArgAt(argc, argv, 0);
    const prop = fcArgAt(argc, argv, 1);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") };
    defer JS_FreeValue(ctx, refl);
    const has_fn = unsafe { JS_GetPropertyStr(ctx, refl, "has") };
    defer JS_FreeValue(ctx, has_fn);
    return fcCall2(ctx, has_fn, refl, target, prop);
}

@c fn qjs_form_has_instance(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const inst = fcArgAt(argc, argv, 0);
    if (!fcIsObj(inst)) return jsBool(false);
    const rs = fcGetRealmState(ctx) ?? return jsBool(false);
    let p = JS_GetPrototype(ctx, inst);
    while (fcIsObj(p)) {
        if ((fcIsObj(rs.form_proto) && p.u.uint64 == rs.form_proto.u.uint64) ||
            (fcIsObj(rs.form_proxy) && p.u.uint64 == rs.form_proxy.u.uint64))
        {
            JS_FreeValue(ctx, p);
            return jsBool(true);
        }
        const nxt = JS_GetPrototype(ctx, p);
        JS_FreeValue(ctx, p);
        p = nxt;
    }
    JS_FreeValue(ctx, p);
    return jsBool(false);
}

// ============================================================================
// HTMLOptionElement & Option & HTMLOptGroupElement Implementation
// ============================================================================

fn findOwnerSelect(ctx: *JSContext, opt: JSValue): JSValue {
    let curr = unsafe { JS_GetPropertyStr(ctx, opt, "parentNode") };
    while (fcIsObj(curr)) {
        if (fcIsTag(ctx, curr, "select")) {
            const up = fcUpgradeElement(ctx, curr);
            JS_FreeValue(ctx, curr);
            return up;
        }
        const nxt = unsafe { JS_GetPropertyStr(ctx, curr, "parentNode") };
        JS_FreeValue(ctx, curr);
        curr = nxt;
    }
    JS_FreeValue(ctx, curr);
    return jsNull();
}

fn collectOptionTextRec(ctx: *JSContext, node: JSValue, out: *OwnedBytes) {
    const kids = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    defer JS_FreeValue(ctx, kids);
    if (!fcIsObj(kids)) return;
    const len = fcGetPropU32(ctx, kids, "length");
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        if (fcIsObj(k)) {
            const nt = fcGetPropI32(ctx, k, "nodeType", 0);
            if (nt == 3 || nt == 4) {
                let d = unsafe { JS_GetPropertyStr(ctx, k, "data") };
                if (jsIsUndefined(d)) {
                    JS_FreeValue(ctx, d);
                    d = unsafe { JS_GetPropertyStr(ctx, k, "textContent") };
                }
                if (!jsIsNull(d) && !jsIsUndefined(d)) {
                    if (s := fcJsValToAlloc(ctx, d)) {
                        out.appendSlice(s) catch {};
                        hfCFree(s);
                    }
                }
                JS_FreeValue(ctx, d);
            } else if (nt == 1) {
                if (!fcIsTag(ctx, k, "script")) {
                    collectOptionTextRec(ctx, k, out);
                }
            }
        }
        JS_FreeValue(ctx, k);
    }
}

fn collapseOptionWhitespace(src: []const u8): []u8 {
    let out = OwnedBytes.init(std.heap.c_allocator);
    let in_ws = false;
    let i: usize = 0;
    while (i < src.len) : (i += 1) {
        const c = src[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c') {
            if (out.items.len > 0) in_ws = true;
        } else {
            if (in_ws) {
                out.appendByte(' ') catch {};
                in_ws = false;
            }
            out.appendByte(c) catch {};
        }
    }
    return out.toOwnedSlice() catch "";
}

fn computeSelectedIndex(ctx: *JSContext, select_el: JSValue): i32 {
    const sel_state = getSelectState(ctx, select_el);
    defer JS_FreeValue(ctx, sel_state);
    const opts = unsafe { JS_GetPropertyStr(ctx, select_el, "options") };
    defer JS_FreeValue(ctx, opts);
    const len = fcGetPropU32(ctx, opts, "length");

    const cur_si = unsafe { JS_GetPropertyStr(ctx, sel_state, "selectedIndex") };
    if (!jsIsUndefined(cur_si)) {
        const cached_len = unsafe { JS_GetPropertyStr(ctx, sel_state, "_cachedLen") };
        let len_mismatch = false;
        if (!jsIsUndefined(cached_len)) {
            let cl: i32 = 0;
            if (unsafe { JS_ToInt32(ctx, &cl, cached_len) } == 0 && cl != @as(i32, @intCast(len))) {
                len_mismatch = true;
            }
        }
        JS_FreeValue(ctx, cached_len);
        if (len_mismatch) {
            fcSetProp(ctx, sel_state, "selectedIndex", jsUndefined());
            JS_FreeValue(ctx, cur_si);
        } else {
            let si: i32 = -1;
            * = unsafe { JS_ToInt32(ctx, &si, cur_si) };
            JS_FreeValue(ctx, cur_si);
            return si;
        }
    } else {
        JS_FreeValue(ctx, cur_si);
    }

    if (len == 0) return -1;
    const is_mult = fcGetPropBool(ctx, select_el, "multiple");

    if (is_mult) {
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const o = JS_GetPropertyUint32(ctx, opts, i);
            const ost = getOptionState(ctx, o);
            const osel = unsafe { JS_GetPropertyStr(ctx, ost, "selected") };
            const matched = (osel.tag != JS_TAG_OBJECT && !jsIsUndefined(osel) && webidlToBoolean(ctx, osel)) ||
                (jsIsUndefined(osel) && fcHasAttr(ctx, o, "selected"));
            JS_FreeValue(ctx, osel);
            JS_FreeValue(ctx, ost);
            JS_FreeValue(ctx, o);
            if (matched) return @as(i32, @intCast(i));
        }
        return -1;
    }

    // Single select: 1. explicit _selected === true (last wins)
    let ri: u32 = len;
    while (ri > 0) {
        ri -= 1;
        const o = JS_GetPropertyUint32(ctx, opts, ri);
        const ost = getOptionState(ctx, o);
        const osel = unsafe { JS_GetPropertyStr(ctx, ost, "selected") };
        const is_true = !jsIsUndefined(osel) && webidlToBoolean(ctx, osel);
        JS_FreeValue(ctx, osel);
        JS_FreeValue(ctx, ost);
        JS_FreeValue(ctx, o);
        if (is_true) return @as(i32, @intCast(ri));
    }

    // 2. selected attribute (last wins)
    ri = len;
    while (ri > 0) {
        ri -= 1;
        const o = JS_GetPropertyUint32(ctx, opts, ri);
        const ost = getOptionState(ctx, o);
        const osel = unsafe { JS_GetPropertyStr(ctx, ost, "selected") };
        const matched = jsIsUndefined(osel) && fcHasAttr(ctx, o, "selected");
        JS_FreeValue(ctx, osel);
        JS_FreeValue(ctx, ost);
        JS_FreeValue(ctx, o);
        if (matched) return @as(i32, @intCast(ri));
    }

    // 3. Default: first enabled option when size <= 1
    if (fcGetPropI32(ctx, select_el, "size", 0) > 1) return -1;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const o = JS_GetPropertyUint32(ctx, opts, i);
        const dis = fcGetPropBool(ctx, o, "disabled");
        JS_FreeValue(ctx, o);
        if (!dis) return @as(i32, @intCast(i));
    }
    return -1;
}

@c fn qjs_html_option_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (fcIsObj(html_el)) {
        const up_target = unsafe { JS_GetPropertyStr(ctx, html_el, "_upgradeTarget") };
        if (fcIsObj(up_target)) {
            fcSetProp(ctx, html_el, "_upgradeTarget", jsNull());
            fcSetProp(ctx, up_target, "_selected", jsUndefined());
            return up_target;
        }
        JS_FreeValue(ctx, up_target);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_option_legacy_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Option': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    }
    const text = fcArgAt(argc, argv, 0);
    const value = fcArgAt(argc, argv, 1);
    const def_sel = fcArgAt(argc, argv, 2);
    const sel = fcArgAt(argc, argv, 3);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    let opt = jsUndefined();
    if (fcIsObj(doc)) {
        const ce = unsafe { JS_GetPropertyStr(ctx, doc, "createElement") };
        if (JS_IsFunction(ctx, ce)) {
            const tag_s = jsNewString(ctx, "option");
            opt = fcCall1(ctx, ce, doc, tag_s);
            JS_FreeValue(ctx, tag_s);
        }
        JS_FreeValue(ctx, ce);
    }
    if (!fcIsObj(opt)) {
        JS_FreeValue(ctx, opt);
        if (rs := fcGetRealmState(ctx)) {
            if (fcIsObj(rs.option_proto)) {
                opt = JS_NewObject(ctx);
                * = JS_SetPrototype(ctx, opt, rs.option_proto);
            }
        }
    }
    if (!jsIsUndefined(text)) {
        if (ts := fcJsValToAlloc(ctx, text)) {
            if (ts.len > 0) fcSetProp(ctx, opt, "text", jsNewString(ctx, ts));
            hfCFree(ts);
        }
    }
    if (!jsIsUndefined(value)) {
        fcSetProp(ctx, opt, "value", JS_DupValue(ctx, value));
    }
    if (webidlToBoolean(ctx, def_sel)) {
        fcSetProp(ctx, opt, "defaultSelected", jsBool(true));
    }
    const ost = getOptionState(ctx, opt);
    fcSetProp(ctx, ost, "selected", jsBool(webidlToBoolean(ctx, sel)));
    JS_FreeValue(ctx, ost);
    return opt;
}

@c fn qjs_option_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ost = getOptionState(ctx, this_val);
    const ov = unsafe { JS_GetPropertyStr(ctx, ost, "value") };
    JS_FreeValue(ctx, ost);
    if (!jsIsUndefined(ov)) return ov;
    JS_FreeValue(ctx, ov);
    if (fcHasAttr(ctx, this_val, "value")) {
        const av = fcGetAttrVal(ctx, this_val, "value");
        if (!jsIsNull(av) && !jsIsUndefined(av)) return av;
        JS_FreeValue(ctx, av);
        return jsNewString(ctx, "");
    }
    return unsafe { JS_GetPropertyStr(ctx, this_val, "text") };
}

@c fn qjs_option_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = fcArgAt(argc, argv, 0);
    const s = fcJsValToAlloc(ctx, v) ?? return jsUndefined();
    defer hfCFree(s);
    const ost = getOptionState(ctx, this_val);
    fcSetProp(ctx, ost, "value", jsNewString(ctx, s));
    JS_FreeValue(ctx, ost);
    fcSetAttrStr(ctx, this_val, "value", s);
    return jsUndefined();
}

@c fn qjs_option_get_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let raw = OwnedBytes.init(std.heap.c_allocator);
    defer raw.deinit();
    collectOptionTextRec(ctx, this_val, &raw);
    const collapsed = collapseOptionWhitespace(raw.items);
    const res = jsNewString(ctx, collapsed);
    if (collapsed.len > 0) hfCFree(collapsed);
    return res;
}

@c fn qjs_option_set_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = fcArgAt(argc, argv, 0);
    if (s := fcJsValToAlloc(ctx, v)) {
        fcSetProp(ctx, this_val, "textContent", jsNewString(ctx, s));
        hfCFree(s);
    }
    return jsUndefined();
}

@c fn qjs_option_get_label(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (fcHasAttr(ctx, this_val, "label")) {
        const av = fcGetAttrVal(ctx, this_val, "label");
        if (!jsIsNull(av) && !jsIsUndefined(av)) return av;
        JS_FreeValue(ctx, av);
        return jsNewString(ctx, "");
    }
    return unsafe { JS_GetPropertyStr(ctx, this_val, "text") };
}

@c fn qjs_option_set_label(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "label", fcArgAt(argc, argv, 0));
}

@c fn qjs_option_get_selected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ost = getOptionState(ctx, this_val);
    defer JS_FreeValue(ctx, ost);
    const owner = findOwnerSelect(ctx, this_val);
    defer JS_FreeValue(ctx, owner);
    if (!fcIsObj(owner) || fcGetPropBool(ctx, owner, "multiple")) {
        const osel = unsafe { JS_GetPropertyStr(ctx, ost, "selected") };
        if (!jsIsUndefined(osel)) {
            const b = webidlToBoolean(ctx, osel);
            JS_FreeValue(ctx, osel);
            return jsBool(b);
        }
        JS_FreeValue(ctx, osel);
        return jsBool(fcHasAttr(ctx, this_val, "selected"));
    }
    const sel_idx = computeSelectedIndex(ctx, owner);
    if (sel_idx < 0) return jsBool(false);
    const opts = unsafe { JS_GetPropertyStr(ctx, owner, "options") };
    defer JS_FreeValue(ctx, opts);
    const opt_at = JS_GetPropertyUint32(ctx, opts, @as(u32, @intCast(sel_idx)));
    defer JS_FreeValue(ctx, opt_at);
    return jsBool(fcIsSameElement(ctx, opt_at, this_val));
}

fn fcSyncSelectedContent(ctx: *JSContext, owner: JSValue) {
    if (!fcIsObj(owner)) return;
    const sel_q = jsNewString(ctx, "selectedcontent");
    const sc = fcCallMethod1(ctx, owner, "querySelector", sel_q);
    JS_FreeValue(ctx, sel_q);
    defer JS_FreeValue(ctx, sc);
    if (!fcIsObj(sc)) return;

    let rm_guard: u32 = 0;
    while (rm_guard < 1024) : (rm_guard += 1) {
        const fc = unsafe { JS_GetPropertyStr(ctx, sc, "firstChild") };
        if (!fcIsObj(fc)) {
            JS_FreeValue(ctx, fc);
            break;
        }
        const rm_res = fcCallMethod1(ctx, sc, "removeChild", fc);
        JS_FreeValue(ctx, rm_res);
        JS_FreeValue(ctx, fc);
    }

    const sel_idx = fcGetPropI32(ctx, owner, "selectedIndex", -1);
    if (sel_idx < 0) return;
    const opts = unsafe { JS_GetPropertyStr(ctx, owner, "options") };
    defer JS_FreeValue(ctx, opts);
    const sel_opt = JS_GetPropertyUint32(ctx, opts, @as(u32, @intCast(sel_idx)));
    defer JS_FreeValue(ctx, sel_opt);
    if (!fcIsObj(sel_opt)) return;

    const child_nodes = unsafe { JS_GetPropertyStr(ctx, sel_opt, "childNodes") };
    defer JS_FreeValue(ctx, child_nodes);
    const cn_len = fcGetPropU32(ctx, child_nodes, "length");
    let k: u32 = 0;
    while (k < cn_len) : (k += 1) {
        const ch = JS_GetPropertyUint32(ctx, child_nodes, k);
        if (fcIsObj(ch)) {
            const cloned = fcCallMethod1(ctx, ch, "cloneNode", jsBool(true));
            if (fcIsObj(cloned)) {
                const app_res = fcCallMethod1(ctx, sc, "appendChild", cloned);
                JS_FreeValue(ctx, app_res);
            }
            JS_FreeValue(ctx, cloned);
        }
        JS_FreeValue(ctx, ch);
    }
}

@c fn qjs_option_set_selected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v_bool = webidlToBoolean(ctx, fcArgAt(argc, argv, 0));
    const owner = findOwnerSelect(ctx, this_val);
    defer JS_FreeValue(ctx, owner);
    const cur_idx = if (fcIsObj(owner)) fcGetPropI32(ctx, owner, "selectedIndex", -1) else -1;

    const ost = getOptionState(ctx, this_val);
    fcSetProp(ctx, ost, "selected", jsBool(v_bool));
    fcSetProp(ctx, ost, "dirty", jsBool(true));
    JS_FreeValue(ctx, ost);

    if (fcIsObj(owner)) {
        const sel_state = getSelectState(ctx, owner);
        defer JS_FreeValue(ctx, sel_state);
        if (!fcGetPropBool(ctx, owner, "multiple")) {
            const opts = unsafe { JS_GetPropertyStr(ctx, owner, "options") };
            defer JS_FreeValue(ctx, opts);
            const len = fcGetPropU32(ctx, opts, "length");
            if (v_bool) {
                let i: u32 = 0;
                while (i < len) : (i += 1) {
                    const o = JS_GetPropertyUint32(ctx, opts, i);
                    if (fcIsSameElement(ctx, o, this_val)) {
                        fcSetProp(ctx, sel_state, "selectedIndex", jsInt(@as(i32, @intCast(i))));
                        fcSetProp(ctx, sel_state, "_cachedLen", jsInt(@as(i32, @intCast(len))));
                    } else {
                        const o_st = getOptionState(ctx, o);
                        fcSetProp(ctx, o_st, "selected", jsBool(false));
                        JS_FreeValue(ctx, o_st);
                    }
                    JS_FreeValue(ctx, o);
                }
            } else {
                const is_listbox = fcGetPropI32(ctx, owner, "size", 0) > 1;
                if (cur_idx >= 0) {
                    const cur_o = JS_GetPropertyUint32(ctx, opts, @as(u32, @intCast(cur_idx)));
                    const same = fcIsSameElement(ctx, cur_o, this_val);
                    JS_FreeValue(ctx, cur_o);
                    if (same) {
                        if (is_listbox) {
                            fcSetProp(ctx, sel_state, "selectedIndex", jsInt(-1));
                        } else {
                            let fallback: i32 = -1;
                            let i: u32 = 0;
                            while (i < len) : (i += 1) {
                                const o = JS_GetPropertyUint32(ctx, opts, i);
                                const dis = fcGetPropBool(ctx, o, "disabled");
                                JS_FreeValue(ctx, o);
                                if (!dis) {
                                    fallback = @as(i32, @intCast(i));
                                    break;
                                }
                            }
                            fcSetProp(ctx, sel_state, "selectedIndex", jsInt(fallback));
                            i = 0;
                            while (i < len) : (i += 1) {
                                const o = JS_GetPropertyUint32(ctx, opts, i);
                                const o_st = getOptionState(ctx, o);
                                fcSetProp(ctx, o_st, "selected", jsBool(@as(i32, @intCast(i)) == fallback));
                                JS_FreeValue(ctx, o_st);
                                JS_FreeValue(ctx, o);
                            }
                        }
                    }
                }
            }
            fcSyncSelectedContent(ctx, owner);
        } else {
            fcSetProp(ctx, sel_state, "selectedIndex", jsUndefined());
        }
    }
    return jsUndefined();
}

fn fcSyncOptionSelectedAttr(ctx: *JSContext, this_val: JSValue, is_set: bool) {
    const ost = getOptionState(ctx, this_val);
    if (!fcGetPropBool(ctx, ost, "dirty")) {
        fcSetProp(ctx, ost, "selected", jsBool(is_set));
        const owner = findOwnerSelect(ctx, this_val);
        if (fcIsObj(owner) && !fcGetPropBool(ctx, owner, "multiple")) {
            const sst = getSelectState(ctx, owner);
            fcSetProp(ctx, sst, "selectedIndex", jsUndefined());
            JS_FreeValue(ctx, sst);
            if (is_set) {
                const opts = unsafe { JS_GetPropertyStr(ctx, owner, "options") };
                const len = fcGetPropU32(ctx, opts, "length");
                let i: u32 = 0;
                while (i < len) : (i += 1) {
                    const o = JS_GetPropertyUint32(ctx, opts, i);
                    if (!fcIsSameElement(ctx, o, this_val)) {
                        const o_st = getOptionState(ctx, o);
                        fcSetProp(ctx, o_st, "selected", jsBool(false));
                        JS_FreeValue(ctx, o_st);
                    }
                    JS_FreeValue(ctx, o);
                }
                JS_FreeValue(ctx, opts);
            }
        }
        JS_FreeValue(ctx, owner);
    }
    JS_FreeValue(ctx, ost);
}

@c fn qjs_option_get_default_selected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "selected");
}
@c fn qjs_option_set_default_selected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const arg0 = fcArgAt(argc, argv, 0);
    const res = htmlReflectSetBool(ctx, this_val, "selected", arg0);
    if (!jsIsException(res)) {
        fcSyncOptionSelectedAttr(ctx, this_val, JS_ToBool(ctx, arg0) > 0);
    }
    return res;
}

@c fn qjs_option_get_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (fcHasAttr(ctx, this_val, "disabled")) return jsBool(true);
    let p = unsafe { JS_GetPropertyStr(ctx, this_val, "parentNode") };
    while (fcIsObj(p)) {
        let tbuf: [32]u8 = [0; 32];
        const tag_n = fcGetTagLowerLen(ctx, p, tbuf[0..]);
        const tag = tbuf[0..tag_n];
        if (std.mem.eql(u8, tag, "optgroup")) {
            const p_dis = fcGetPropBool(ctx, p, "disabled");
            const res = if (p_dis) true else fcHasAttr(ctx, p, "disabled");
            JS_FreeValue(ctx, p);
            return jsBool(res);
        }
        if (std.mem.eql(u8, tag, "select")) break;
        const nxt = unsafe { JS_GetPropertyStr(ctx, p, "parentNode") };
        JS_FreeValue(ctx, p);
        p = nxt;
    }
    JS_FreeValue(ctx, p);
    return jsBool(false);
}
@c fn qjs_option_set_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetBool(ctx, this_val, "disabled", fcArgAt(argc, argv, 0));
}

@c fn qjs_option_get_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const owner = findOwnerSelect(ctx, this_val);
    defer JS_FreeValue(ctx, owner);
    if (!fcIsObj(owner)) return jsInt(0);
    const opts = unsafe { JS_GetPropertyStr(ctx, owner, "options") };
    defer JS_FreeValue(ctx, opts);
    const len = fcGetPropU32(ctx, opts, "length");
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const o = JS_GetPropertyUint32(ctx, opts, i);
        const same = fcIsSameElement(ctx, o, this_val);
        JS_FreeValue(ctx, o);
        if (same) return jsInt(@as(i32, @intCast(i)));
    }
    return jsInt(0);
}

@c fn qjs_option_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireOptionBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const owner = findOwnerSelect(ctx, this_val);
    defer JS_FreeValue(ctx, owner);
    if (fcIsObj(owner)) return unsafe { JS_GetPropertyStr(ctx, owner, "form") };
    return fcFindAssociatedForm(ctx, this_val);
}

@c fn qjs_option_set_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const name_v = fcArgAt(argc, argv, 0);
    const val_v = fcArgAt(argc, argv, 1);
    if (rs := fcGetRealmState(ctx)) {
        if (JS_IsFunction(ctx, rs.orig_opt_set_attr)) {
            const res = fcCall2(ctx, rs.orig_opt_set_attr, this_val, name_v, val_v);
            JS_FreeValue(ctx, res);
        }
    }
    if (ns := fcJsValToAlloc(ctx, name_v)) {
        defer hfCFree(ns);
        if (fcAsciiEqIgnoreCase(ns, "selected")) {
            fcSyncOptionSelectedAttr(ctx, this_val, true);
        }
    }
    return jsUndefined();
}

@c fn qjs_option_remove_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const name_v = fcArgAt(argc, argv, 0);
    if (rs := fcGetRealmState(ctx)) {
        if (JS_IsFunction(ctx, rs.orig_opt_remove_attr)) {
            const res = fcCall1(ctx, rs.orig_opt_remove_attr, this_val, name_v);
            JS_FreeValue(ctx, res);
        }
    }
    if (ns := fcJsValToAlloc(ctx, name_v)) {
        defer hfCFree(ns);
        if (fcAsciiEqIgnoreCase(ns, "selected")) {
            fcSyncOptionSelectedAttr(ctx, this_val, false);
        }
    }
    return jsUndefined();
}

@c fn qjs_html_optgroup_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_CallConstructor2(ctx, html_el, new_target, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
        if (!jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_optgroup_get_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireOptGroupBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "disabled");
}
@c fn qjs_optgroup_set_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireOptGroupBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetBool(ctx, this_val, "disabled", fcArgAt(argc, argv, 0));
}
@c fn qjs_optgroup_get_label(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!fcRequireOptGroupBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "label");
}
@c fn qjs_optgroup_set_label(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fcRequireOptGroupBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "label", fcArgAt(argc, argv, 0));
}

// ============================================================================
// HTMLSelectElement Implementation
// ============================================================================

@c fn qjs_html_select_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_CallConstructor2(ctx, html_el, new_target, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
        if (!jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
            fcSetProp(ctx, res, "_customValidityMessage", jsNewString(ctx, ""));
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn selRequireSelectBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!fcIsObj(this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        taClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        taClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        taClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        taClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != 6) return false;
    const s = unsafe { ptr.?[0..6] };
    return std.ascii.eqlIgnoreCase(s, "select");
}

@c fn qjs_select_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (fcGetPropBool(ctx, this_val, "multiple")) return jsNewString(ctx, "select-multiple");
    return jsNewString(ctx, "select-one");
}

@c fn qjs_select_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = fcGetAttrVal(ctx, this_val, "size");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsInt(0);
    const s = fcJsValToAlloc(ctx, raw) ?? return jsInt(0);
    defer hfCFree(s);
    const v = fcParseHtmlNonNegInt(s);
    if (v < 0 || v > 2147483647) return jsInt(0);
    return jsInt(@as(i32, @intCast(v)));
}

@c fn qjs_select_set_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let n: i32 = 0;
    const ret = unsafe { JS_ToInt32(ctx, &n, fcArgAt(argc, argv, 0)) };
    if (ret < 0) return jsException();
    const u: u32 = @bitCast(n);
    const out_u: u32 = if (u > 2147483647) 0 else u;
    let buf: [24]u8 = [0; 24];
    const s = std.fmt.bufPrint(buf[0..], "{d}", .{out_u}) catch "0";
    fcSetAttrStr(ctx, this_val, "size", s);
    return jsUndefined();
}

@c fn qjs_select_get_options(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getSelectOptionsCollection") };
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        return fcCall1(ctx, fn_v, g, this_val);
    }
    return JS_NewArray(ctx);
}

@c fn qjs_select_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const opts = unsafe { JS_GetPropertyStr(ctx, this_val, "options") };
    defer JS_FreeValue(ctx, opts);
    return unsafe { JS_GetPropertyStr(ctx, opts, "length") };
}

@c fn qjs_select_set_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const opts = unsafe { JS_GetPropertyStr(ctx, this_val, "options") };
    fcSetProp(ctx, opts, "length", JS_DupValue(ctx, fcArgAt(argc, argv, 0)));
    JS_FreeValue(ctx, opts);
    return jsUndefined();
}

@c fn qjs_select_get_selected_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(computeSelectedIndex(ctx, this_val));
}

@c fn qjs_select_set_selected_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let idx: i32 = -1;
    * = unsafe { JS_ToInt32(ctx, &idx, fcArgAt(argc, argv, 0)) };
    const sst = getSelectState(ctx, this_val);
    fcSetProp(ctx, sst, "selectedIndex", jsInt(idx));
    JS_FreeValue(ctx, sst);

    const opts = unsafe { JS_GetPropertyStr(ctx, this_val, "options") };
    defer JS_FreeValue(ctx, opts);
    const len = fcGetPropU32(ctx, opts, "length");
    let j: u32 = 0;
    while (j < len) : (j += 1) {
        const o = JS_GetPropertyUint32(ctx, opts, j);
        const ost = getOptionState(ctx, o);
        fcSetProp(ctx, ost, "selected", jsBool(@as(i32, @intCast(j)) == idx));
        JS_FreeValue(ctx, ost);
        JS_FreeValue(ctx, o);
    }
    fcSyncSelectedContent(ctx, this_val);
    return jsUndefined();
}

@c fn qjs_select_selected_options_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const sel = unsafe { func_data[0] };
    const list = JS_NewArray(ctx);
    const opts = unsafe { JS_GetPropertyStr(ctx, sel, "options") };
    defer JS_FreeValue(ctx, opts);
    const len = fcGetPropU32(ctx, opts, "length");
    let count: u32 = 0;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const o = JS_GetPropertyUint32(ctx, opts, i);
        if (fcGetPropBool(ctx, o, "selected")) {
            * = JS_SetPropertyUint32(ctx, list, count, o);
            count += 1;
        } else {
            JS_FreeValue(ctx, o);
        }
    }
    return list;
}

@c fn qjs_select_get_selected_options(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let cb_data: [1]JSValue = [this_val];
    const getter_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_select_selected_options_cb, "getSelectedOptions", 0, 0, 1, @ptrCast(&cb_data[0])) };
    const col = fcMakeHtmlCollection(ctx, getter_fn, jsUndefined());
    JS_FreeValue(ctx, getter_fn);
    return col;
}

@c fn qjs_select_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = fcGetPropI32(ctx, this_val, "selectedIndex", -1);
    if (idx >= 0) {
        const opts = unsafe { JS_GetPropertyStr(ctx, this_val, "options") };
        defer JS_FreeValue(ctx, opts);
        const len = fcGetPropU32(ctx, opts, "length");
        if (@as(u32, @intCast(idx)) < len) {
            const o = JS_GetPropertyUint32(ctx, opts, @as(u32, @intCast(idx)));
            const v = unsafe { JS_GetPropertyStr(ctx, o, "value") };
            JS_FreeValue(ctx, o);
            return v;
        }
    }
    return jsNewString(ctx, "");
}

@c fn qjs_select_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const s = fcJsValToAlloc(ctx, fcArgAt(argc, argv, 0)) ?? return jsUndefined();
    defer hfCFree(s);
    const opts = unsafe { JS_GetPropertyStr(ctx, this_val, "options") };
    defer JS_FreeValue(ctx, opts);
    const len = fcGetPropU32(ctx, opts, "length");
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const o = JS_GetPropertyUint32(ctx, opts, i);
        const ov = unsafe { JS_GetPropertyStr(ctx, o, "value") };
        let matched = false;
        if (!jsIsNull(ov) && !jsIsUndefined(ov)) {
            if (os := fcJsValToAlloc(ctx, ov)) {
                matched = std.mem.eql(u8, os, s);
                hfCFree(os);
            }
        }
        JS_FreeValue(ctx, ov);
        JS_FreeValue(ctx, o);
        if (matched) {
            fcSetProp(ctx, this_val, "selectedIndex", jsInt(@as(i32, @intCast(i))));
            return jsUndefined();
        }
    }
    fcSetProp(ctx, this_val, "selectedIndex", jsInt(-1));
    return jsUndefined();
}

@c fn qjs_select_get_autocomplete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "autocomplete");
}
@c fn qjs_select_set_autocomplete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "autocomplete", fcArgAt(argc, argv, 0));
}
@c fn qjs_select_get_multiple(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "multiple");
}
@c fn qjs_select_set_multiple(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetBool(ctx, this_val, "multiple", fcArgAt(argc, argv, 0));
}
@c fn qjs_select_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "name");
}
@c fn qjs_select_set_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "name", fcArgAt(argc, argv, 0));
}
@c fn qjs_select_get_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "disabled");
}
@c fn qjs_select_set_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetBool(ctx, this_val, "disabled", fcArgAt(argc, argv, 0));
}
@c fn qjs_select_get_required(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "required");
}
@c fn qjs_select_set_required(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetBool(ctx, this_val, "required", fcArgAt(argc, argv, 0));
}
@c fn qjs_select_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return fcFindAssociatedForm(ctx, this_val);
}

@c fn qjs_select_add(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const sst = getSelectState(ctx, this_val);
    fcSetProp(ctx, sst, "selectedIndex", jsUndefined());
    JS_FreeValue(ctx, sst);
    const opts = unsafe { JS_GetPropertyStr(ctx, this_val, "options") };
    defer JS_FreeValue(ctx, opts);
    return fcCallMethod2(ctx, opts, "add", fcArgAt(argc, argv, 0), fcArgAt(argc, argv, 1));
}

@c fn qjs_select_remove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const sst = getSelectState(ctx, this_val);
    fcSetProp(ctx, sst, "selectedIndex", jsUndefined());
    JS_FreeValue(ctx, sst);
    if (argc == 0) {
        let p = unsafe { JS_GetPropertyStr(ctx, this_val, "parentElement") };
        if (!fcIsObj(p)) {
            JS_FreeValue(ctx, p);
            p = unsafe { JS_GetPropertyStr(ctx, this_val, "parentNode") };
        }
        defer JS_FreeValue(ctx, p);
        if (fcIsObj(p)) {
            const res = fcCallMethod1(ctx, p, "removeChild", this_val);
            JS_FreeValue(ctx, res);
        }
        return jsUndefined();
    }
    const opts = unsafe { JS_GetPropertyStr(ctx, this_val, "options") };
    defer JS_FreeValue(ctx, opts);
    return fcCallMethod1(ctx, opts, "remove", fcArgAt(argc, argv, 0));
}

@c fn qjs_select_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'item' on 'HTMLSelectElement': 1 argument required, but only 0 present.");
    const opts = unsafe { JS_GetPropertyStr(ctx, this_val, "options") };
    defer JS_FreeValue(ctx, opts);
    return fcCallMethod1(ctx, opts, "item", fcArgAt(argc, argv, 0));
}

@c fn qjs_select_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'namedItem' on 'HTMLSelectElement': 1 argument required, but only 0 present.");
    const opts = unsafe { JS_GetPropertyStr(ctx, this_val, "options") };
    defer JS_FreeValue(ctx, opts);
    return fcCallMethod1(ctx, opts, "namedItem", fcArgAt(argc, argv, 0));
}

@c fn qjs_select_get_child_nodes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!selRequireSelectBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let base = jsNull();
    if (rs := fcGetRealmState(ctx)) {
        if (JS_IsFunction(ctx, rs.base_select_child_nodes_get)) {
            base = fcCall0(ctx, rs.base_select_child_nodes_get, this_val);
        }
    }
    if (fcGetPropBool(ctx, this_val, "_inSelectChildNodes")) {
        return base;
    }
    fcSetProp(ctx, this_val, "_inSelectChildNodes", jsBool(true));

    const arr = JS_NewArray(ctx);
    let alen: u32 = 0;
    if (fcIsObj(base)) {
        const blen = fcGetPropU32(ctx, base, "length");
        let i: u32 = 0;
        while (i < blen) : (i += 1) {
            * = JS_SetPropertyUint32(ctx, arr, alen, JS_GetPropertyUint32(ctx, base, i));
            alen += 1;
        }
    }
    JS_FreeValue(ctx, base);

    const opts = unsafe { JS_GetPropertyStr(ctx, this_val, "options") };
    if (!fcGetPropBool(ctx, this_val, "multiple") && fcIsObj(opts)) {
        const olen = fcGetPropU32(ctx, opts, "length");
        if (olen > 0) {
            const idx = fcGetPropI32(ctx, this_val, "selectedIndex", -1);
            const pick: u32 = if (idx >= 0 && @as(u32, @intCast(idx)) < olen) @as(u32, @intCast(idx)) else 0;
            const opt = JS_GetPropertyUint32(ctx, opts, pick);
            let label = unsafe { JS_GetPropertyStr(ctx, opt, "text") };
            if (jsIsUndefined(label)) {
                JS_FreeValue(ctx, label);
                label = unsafe { JS_GetPropertyStr(ctx, opt, "textContent") };
            }
            JS_FreeValue(ctx, opt);
            if (webidlToBoolean(ctx, label)) {
                const g = JS_GetGlobalObject(ctx);
                const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
                let tn = jsUndefined();
                if (fcIsObj(doc)) {
                    const ctn = unsafe { JS_GetPropertyStr(ctx, doc, "createTextNode") };
                    if (JS_IsFunction(ctx, ctn)) {
                        tn = fcCall1(ctx, ctn, doc, label);
                    }
                    JS_FreeValue(ctx, ctn);
                }
                JS_FreeValue(ctx, doc);
                JS_FreeValue(ctx, g);
                if (!fcIsObj(tn)) {
                    JS_FreeValue(ctx, tn);
                    tn = JS_NewObject(ctx);
                    fcSetProp(ctx, tn, "nodeType", jsInt(3));
                    fcSetProp(ctx, tn, "nodeName", jsNewString(ctx, "#text"));
                    fcSetProp(ctx, tn, "nodeValue", JS_DupValue(ctx, label));
                    fcSetProp(ctx, tn, "data", JS_DupValue(ctx, label));
                    fcSetProp(ctx, tn, "textContent", JS_DupValue(ctx, label));
                }
                * = JS_SetPropertyUint32(ctx, arr, alen, tn);
                alen += 1;
            }
            JS_FreeValue(ctx, label);
        }
    }
    JS_FreeValue(ctx, opts);

    fcSetProp(ctx, this_val, "_inSelectChildNodes", jsBool(false));

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let make_nl = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_makeLiveNodeList") };
    if (!JS_IsFunction(ctx, make_nl)) {
        JS_FreeValue(ctx, make_nl);
        make_nl = unsafe { JS_GetPropertyStr(ctx, g, "makeLiveNodeList") };
    }
    defer JS_FreeValue(ctx, make_nl);
    if (JS_IsFunction(ctx, make_nl)) {
        const nl = fcCall1(ctx, make_nl, g, arr);
        if (!jsIsException(nl) && fcIsObj(nl)) {
            JS_FreeValue(ctx, arr);
            return nl;
        }
        if (jsIsException(nl)) JS_FreeValue(ctx, nl);
    }
    return arr;
}

fn closeSelectDropdownImpl(ctx: *JSContext) {
    const rs = fcGetRealmState(ctx) ?? return;
    if (!fcIsObj(rs.open_select_overlay)) return;
    const overlay = rs.open_select_overlay;
    const listener = rs.open_select_listener;
    rs.open_select_overlay = jsNull();
    rs.open_select_el = jsNull();
    rs.open_select_listener = jsNull();

    const g = JS_GetGlobalObject(ctx);
    let doc = unsafe { JS_GetPropertyStr(ctx, overlay, "ownerDocument") };
    if (!fcIsObj(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    }
    if (fcIsObj(doc) && fcIsObj(listener)) {
        const rem = unsafe { JS_GetPropertyStr(ctx, doc, "removeEventListener") };
        if (JS_IsFunction(ctx, rem)) {
            const ev_s = jsNewString(ctx, "click");
            const res = fcCall3(ctx, rem, doc, ev_s, listener, jsBool(true));
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, ev_s);
        }
        JS_FreeValue(ctx, rem);
    }
    JS_FreeValue(ctx, doc);
    JS_FreeValue(ctx, g);

    const pn = unsafe { JS_GetPropertyStr(ctx, overlay, "parentNode") };
    if (fcIsObj(pn)) {
        const res = fcCallMethod1(ctx, pn, "removeChild", overlay);
        JS_FreeValue(ctx, res);
    }
    JS_FreeValue(ctx, pn);
    JS_FreeValue(ctx, overlay);
    JS_FreeValue(ctx, listener);
}

@c fn qjs_select_row_click_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const select_el = unsafe { func_data[0] };
    const ev = fcArgAt(argc, argv, 0);
    if (fcIsObj(ev)) {
        const res = fcCallMethod0(ctx, ev, "stopPropagation");
        JS_FreeValue(ctx, res);
        fcSetProp(ctx, ev, "_ksSelectHandled", jsBool(true));
    }
    if (fcGetPropI32(ctx, select_el, "selectedIndex", -1) != magic) {
        fcSetProp(ctx, select_el, "selectedIndex", jsInt(magic));
        const in_opts = JS_NewObject(ctx);
        fcSetProp(ctx, in_opts, "bubbles", jsBool(true));
        fcSetProp(ctx, in_opts, "cancelable", jsBool(false));
        fcSetProp(ctx, in_opts, "composed", jsBool(true));
        const in_s = jsNewString(ctx, "input");
        let in_ev = fcNewGlobal2(ctx, "InputEvent", in_s, in_opts);
        if (jsIsException(in_ev) || !fcIsObj(in_ev)) {
            if (jsIsException(in_ev)) JS_FreeValue(ctx, in_ev);
            in_ev = fcNewGlobal2(ctx, "Event", in_s, in_opts);
        }
        if (fcIsObj(in_ev)) {
            const r1 = fcCallMethod1(ctx, select_el, "dispatchEvent", in_ev);
            JS_FreeValue(ctx, r1);
        }
        JS_FreeValue(ctx, in_ev);
        JS_FreeValue(ctx, in_s);
        JS_FreeValue(ctx, in_opts);

        const ch_opts = JS_NewObject(ctx);
        fcSetProp(ctx, ch_opts, "bubbles", jsBool(true));
        fcSetProp(ctx, ch_opts, "cancelable", jsBool(false));
        const ch_s = jsNewString(ctx, "change");
        const ch_ev = fcNewGlobal2(ctx, "Event", ch_s, ch_opts);
        if (fcIsObj(ch_ev)) {
            const r2 = fcCallMethod1(ctx, select_el, "dispatchEvent", ch_ev);
            JS_FreeValue(ctx, r2);
        }
        JS_FreeValue(ctx, ch_ev);
        JS_FreeValue(ctx, ch_s);
        JS_FreeValue(ctx, ch_opts);
    }
    closeSelectDropdownImpl(ctx);
    return jsUndefined();
}

@c fn qjs_select_outside_click_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const overlay = unsafe { func_data[0] };
    const select_el = unsafe { func_data[1] };
    const ev = fcArgAt(argc, argv, 0);
    let n = if (fcIsObj(ev)) unsafe { JS_GetPropertyStr(ctx, ev, "target") } else jsNull();
    while (fcIsObj(n)) {
        if (fcIsSameElement(ctx, n, overlay)) {
            JS_FreeValue(ctx, n);
            return jsUndefined();
        }
        if (fcIsSameElement(ctx, n, select_el)) {
            JS_FreeValue(ctx, n);
            return jsUndefined();
        }
        const nxt = unsafe { JS_GetPropertyStr(ctx, n, "parentNode") };
        JS_FreeValue(ctx, n);
        n = nxt;
    }
    JS_FreeValue(ctx, n);
    closeSelectDropdownImpl(ctx);
    return jsUndefined();
}

fn openSelectDropdownImpl(ctx: *JSContext, select_el: JSValue) {
    closeSelectDropdownImpl(ctx);
    const rs = fcGetRealmState(ctx) ?? return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let doc = unsafe { JS_GetPropertyStr(ctx, select_el, "ownerDocument") };
    if (!fcIsObj(doc)) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    }
    defer JS_FreeValue(ctx, doc);
    if (!fcIsObj(doc)) return;
    const body = unsafe { JS_GetPropertyStr(ctx, doc, "body") };
    defer JS_FreeValue(ctx, body);
    if (!fcIsObj(body)) return;

    let left: f64 = 0.0;
    let bottom: f64 = 24.0;
    let width: f64 = 200.0;
    const rect = fcCallMethod0(ctx, select_el, "getBoundingClientRect");
    if (fcIsObj(rect)) {
        const lv = unsafe { JS_GetPropertyStr(ctx, rect, "left") };
        const bv = unsafe { JS_GetPropertyStr(ctx, rect, "bottom") };
        const wv = unsafe { JS_GetPropertyStr(ctx, rect, "width") };
        let tmp: f64 = 0.0;
        if (unsafe { JS_ToFloat64(ctx, &tmp, lv) } == 0) left = tmp;
        if (unsafe { JS_ToFloat64(ctx, &tmp, bv) } == 0 && tmp != 0.0) bottom = tmp;
        if (unsafe { JS_ToFloat64(ctx, &tmp, wv) } == 0 && tmp > 0.0) width = tmp;
        JS_FreeValue(ctx, lv);
        JS_FreeValue(ctx, bv);
        JS_FreeValue(ctx, wv);
    }
    JS_FreeValue(ctx, rect);

    const sx = fcGetPropI32(ctx, g, "scrollX", 0);
    const sy = fcGetPropI32(ctx, g, "scrollY", 0);
    const page_x = @as(i32, @intFromFloat(left)) + sx;
    const page_y = @as(i32, @intFromFloat(bottom)) + sy;
    const w_i = @as(i32, @intFromFloat(width));

    const div_tag = jsNewString(ctx, "div");
    const overlay = fcCallMethod1(ctx, doc, "createElement", div_tag);
    JS_FreeValue(ctx, div_tag);
    if (!fcIsObj(overlay)) {
        JS_FreeValue(ctx, overlay);
        return;
    }

    fcSetAttrStr(ctx, overlay, "data-kitesurf-ua", "select-dropdown");
    let st_buf: [512]u8 = [0; 512];
    const style_s = std.fmt.bufPrint(
        st_buf[0..],
        "position:absolute;left:{d}px;top:{d}px;min-width:{d}px;background:#fff;border:1px solid #999;box-shadow:0 2px 8px rgba(0,0,0,0.25);z-index:2147483647;max-height:300px;overflow-y:auto;font:13px system-ui,sans-serif;color:#000;",
        .{ page_x, page_y, w_i },
    ) catch "";
    fcSetAttrStr(ctx, overlay, "style", style_s);

    const opts = unsafe { JS_GetPropertyStr(ctx, select_el, "options") };
    const olen = fcGetPropU32(ctx, opts, "length");
    let i: u32 = 0;
    while (i < olen) : (i += 1) {
        const opt = JS_GetPropertyUint32(ctx, opts, i);
        const r_tag = jsNewString(ctx, "div");
        const row = fcCallMethod1(ctx, doc, "createElement", r_tag);
        JS_FreeValue(ctx, r_tag);
        if (fcIsObj(row)) {
            fcSetAttrStr(ctx, row, "data-kitesurf-ua", "select-option");
            const is_sel = fcGetPropBool(ctx, opt, "selected");
            let is_dis = fcGetPropBool(ctx, opt, "disabled");
            if (!is_dis) is_dis = fcHasAttr(ctx, opt, "disabled");
            if (!is_dis) {
                const pn = unsafe { JS_GetPropertyStr(ctx, opt, "parentNode") };
                if (fcIsObj(pn) && fcGetPropI32(ctx, pn, "nodeType", 0) == 1) {
                    if (fcIsTag(ctx, pn, "optgroup")) {
                        if (fcGetPropBool(ctx, pn, "disabled")) is_dis = true
                        else if (fcHasAttr(ctx, pn, "disabled")) is_dis = true;
                    }
                }
                JS_FreeValue(ctx, pn);
            }
            let r_style = OwnedBytes.init(std.heap.c_allocator);
            r_style.appendSlice("padding:3px 8px;white-space:nowrap;cursor:default;display:block;height:24px;line-height:24px;") catch {};
            if (is_sel) r_style.appendSlice("background:#1e6fd9;color:#fff;") catch {};
            if (is_dis) r_style.appendSlice("color:#999;") catch {};
            fcSetAttrStr(ctx, row, "style", r_style.items);
            r_style.deinit();

            let txt = unsafe { JS_GetPropertyStr(ctx, opt, "text") };
            if (!webidlToBoolean(ctx, txt)) {
                JS_FreeValue(ctx, txt);
                txt = unsafe { JS_GetPropertyStr(ctx, opt, "textContent") };
            }
            if (!webidlToBoolean(ctx, txt)) {
                JS_FreeValue(ctx, txt);
                txt = jsNewString(ctx, "\u{00a0}");
            }
            fcSetProp(ctx, row, "textContent", txt);

            if (!is_dis) {
                let r_data: [1]JSValue = [select_el];
                const click_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_select_row_click_cb, "onRowClick", 1, @as(i32, @intCast(i)), 1, @ptrCast(&r_data[0])) };
                const ev_s = jsNewString(ctx, "click");
                const r_add = fcCallMethod2(ctx, row, "addEventListener", ev_s, click_cb);
                JS_FreeValue(ctx, r_add);
                JS_FreeValue(ctx, ev_s);
                JS_FreeValue(ctx, click_cb);
            }
            const r_app = fcCallMethod1(ctx, overlay, "appendChild", row);
            JS_FreeValue(ctx, r_app);
        }
        JS_FreeValue(ctx, row);
        JS_FreeValue(ctx, opt);
    }
    JS_FreeValue(ctx, opts);

    const b_app = fcCallMethod1(ctx, body, "appendChild", overlay);
    JS_FreeValue(ctx, b_app);

    let o_data: [2]JSValue = [overlay, select_el];
    const out_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_select_outside_click_cb, "onOutsideClick", 1, 0, 2, @ptrCast(&o_data[0])) };
    const add_el = unsafe { JS_GetPropertyStr(ctx, doc, "addEventListener") };
    if (JS_IsFunction(ctx, add_el)) {
        const ev_s = jsNewString(ctx, "click");
        const r = fcCall3(ctx, add_el, doc, ev_s, out_cb, jsBool(true));
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, ev_s);
    }
    JS_FreeValue(ctx, add_el);

    rs.open_select_overlay = overlay;
    rs.open_select_el = JS_DupValue(ctx, select_el);
    rs.open_select_listener = out_cb;
}

@c fn qjs_toggle_select_dropdown(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const select_el = fcArgAt(argc, argv, 0);
    if (!fcIsObj(select_el)) return jsBool(false);
    const rs = fcGetRealmState(ctx) ?? return jsBool(false);
    if (!fcIsObj(rs.select_ctor) || unsafe { JS_IsInstanceOf(ctx, select_el, rs.select_ctor) } <= 0) {
        return jsBool(false);
    }
    if (fcGetPropBool(ctx, select_el, "disabled")) return jsBool(false);
    if (fcHasAttr(ctx, select_el, "disabled")) return jsBool(false);
    if (fcHasAttr(ctx, select_el, "multiple")) return jsBool(false);
    if (fcGetPropI32(ctx, select_el, "size", 0) > 1) return jsBool(false);
    if (fcIsObj(rs.open_select_el) && fcIsSameElement(ctx, rs.open_select_el, select_el)) {
        closeSelectDropdownImpl(ctx);
    } else {
        openSelectDropdownImpl(ctx, select_el);
    }
    return jsBool(true);
}

@c fn qjs_close_select_dropdown(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    closeSelectDropdownImpl(ctx);
    return jsUndefined();
}

fn isAllDigits(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

@c fn qjs_select_proxy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const target = fcArgAt(argc, argv, 0);
    const prop = fcArgAt(argc, argv, 1);
    const receiver = fcArgAt(argc, argv, 2);

    if (prop.tag == JS_TAG_STRING) {
        if (ps := fcJsValToAlloc(ctx, prop)) {
            defer hfCFree(ps);
            if (isAllDigits(ps)) {
                const idx = std.fmt.parseInt(u32, ps, 10) catch 0xFFFF_FFFF;
                const opts = if (fcIsObj(receiver)) unsafe { JS_GetPropertyStr(ctx, receiver, "options") } else jsUndefined();
                defer JS_FreeValue(ctx, opts);
                if (fcIsObj(opts)) {
                    return JS_GetPropertyUint32(ctx, opts, idx);
                }
                return jsUndefined();
            }
        }
    }
    return reflectGet(ctx, target, prop, receiver);
}

@c fn qjs_select_proxy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const target = fcArgAt(argc, argv, 0);
    const prop = fcArgAt(argc, argv, 1);
    const val = fcArgAt(argc, argv, 2);
    const receiver = fcArgAt(argc, argv, 3);

    if (prop.tag == JS_TAG_STRING && fcIsObj(receiver) && receiver.u.uint64 != target.u.uint64 && selRequireSelectBrand(ctx, receiver)) {
        if (ps := fcJsValToAlloc(ctx, prop)) {
            defer hfCFree(ps);
            if (isCanonicalArrayIndex(ps)) {
                const idx = std.fmt.parseInt(u32, ps, 10) catch 0xFFFF_FFFF;
                if (idx != 0xFFFF_FFFF) {
                    const opts = unsafe { JS_GetPropertyStr(ctx, receiver, "options") };
                    defer JS_FreeValue(ctx, opts);
                    if (fcIsObj(opts)) {
                        const sst = getSelectState(ctx, receiver);
                        fcSetProp(ctx, sst, "selectedIndex", jsUndefined());
                        JS_FreeValue(ctx, sst);
                        const rc = JS_SetPropertyUint32(ctx, opts, idx, JS_DupValue(ctx, val));
                        if (rc < 0) return jsException();
                        return jsBool(rc != 0);
                    }
                }
            }
        }
    }
    return reflectSet(ctx, target, prop, val, receiver);
}

// ============================================================================
// HTMLTextAreaElement & Selection Mixin Implementation
// ============================================================================

fn normalizeLineEndingsAlloc(src: []const u8): []u8 {
    let out = OwnedBytes.init(std.heap.c_allocator);
    let i: usize = 0;
    while (i < src.len) : (i += 1) {
        if (src[i] == '\r') {
            out.appendByte('\n') catch {};
            if (i + 1 < src.len && src[i + 1] == '\n') i += 1;
        } else {
            out.appendByte(src[i]) catch {};
        }
    }
    return out.toOwnedSlice() catch "";
}

fn getTextAreaDefaultValueJs(ctx: *JSContext, el: JSValue): JSValue {
    const kids = unsafe { JS_GetPropertyStr(ctx, el, "childNodes") };
    defer JS_FreeValue(ctx, kids);
    if (fcIsObj(kids)) {
        const len = fcGetPropU32(ctx, kids, "length");
        if (len > 0) {
            let out = OwnedBytes.init(std.heap.c_allocator);
            defer out.deinit();
            let i: u32 = 0;
            while (i < len) : (i += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, i);
                if (fcIsObj(k)) {
                    const nt = fcGetPropI32(ctx, k, "nodeType", 0);
                    if (nt == 3 || nt == 4) {
                        let d = unsafe { JS_GetPropertyStr(ctx, k, "data") };
                        if (jsIsUndefined(d)) {
                            JS_FreeValue(ctx, d);
                            d = unsafe { JS_GetPropertyStr(ctx, k, "textContent") };
                        }
                        if (!jsIsNull(d) && !jsIsUndefined(d)) {
                            if (s := fcJsValToAlloc(ctx, d)) {
                                out.appendSlice(s) catch {};
                                hfCFree(s);
                            }
                        }
                        JS_FreeValue(ctx, d);
                    }
                }
                JS_FreeValue(ctx, k);
            }
            return jsNewString(ctx, out.items);
        }
    }
    const tc = unsafe { JS_GetPropertyStr(ctx, el, "textContent") };
    if (!jsIsNull(tc) && !jsIsUndefined(tc)) return tc;
    JS_FreeValue(ctx, tc);
    return jsNewString(ctx, "");
}

@c fn qjs_html_textarea_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_CallConstructor2(ctx, html_el, new_target, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
        if (!jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
            fcSetProp(ctx, res, "_value", jsUndefined());
            fcSetProp(ctx, res, "_valueDirty", jsBool(false));
            fcSetProp(ctx, res, "_customValidityMessage", jsNewString(ctx, ""));
            fcSetProp(ctx, res, "_selectionStart", jsInt(0));
            fcSetProp(ctx, res, "_selectionEnd", jsInt(0));
            fcSetProp(ctx, res, "_selectionDirection", jsNewString(ctx, "none"));
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn taClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn taRequireTextAreaBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!fcIsObj(this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        taClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        taClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        taClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        taClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != 8) return false;
    const s = unsafe { ptr.?[0..8] };
    return std.ascii.eqlIgnoreCase(s, "textarea");
}

@c fn qjs_textarea_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, "textarea");
}

@c fn qjs_textarea_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (fcGetPropBool(ctx, this_val, "_valueDirty")) {
        const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_value") };
        if (!jsIsUndefined(v)) return v;
        JS_FreeValue(ctx, v);
    }
    const def_v = getTextAreaDefaultValueJs(ctx, this_val);
    defer JS_FreeValue(ctx, def_v);
    const def_s = fcJsValToAlloc(ctx, def_v) ?? return jsNewString(ctx, "");
    defer hfCFree(def_s);
    const norm = normalizeLineEndingsAlloc(def_s);
    const res = jsNewString(ctx, norm);
    if (norm.len > 0) hfCFree(norm);
    return res;
}

@c fn qjs_textarea_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cur_v = qjs_textarea_get_value(ctx, this_val, 0, argv);
    defer JS_FreeValue(ctx, cur_v);
    const cur_s = fcJsValToAlloc(ctx, cur_v) ?? "";
    const has_cur = !jsIsNull(cur_v) && !jsIsUndefined(cur_v);
    defer if (has_cur) hfCFree(cur_s);

    const new_raw = fcJsValToAlloc(ctx, fcArgAt(argc, argv, 0)) ?? "";
    const has_new = !jsIsNull(fcArgAt(argc, argv, 0)) && !jsIsUndefined(fcArgAt(argc, argv, 0));
    defer if (has_new) hfCFree(new_raw);

    const next_s = normalizeLineEndingsAlloc(new_raw);
    defer if (next_s.len > 0) hfCFree(next_s);

    const next_js = jsNewString(ctx, next_s);
    const next_len = fcGetPropU32(ctx, next_js, "length");
    fcSetProp(ctx, this_val, "_value", next_js);
    fcSetProp(ctx, this_val, "_valueDirty", jsBool(true));
    if (!std.mem.eql(u8, next_s, cur_s)) {
        fcSetProp(ctx, this_val, "_selectionStart", jsInt(@as(i32, @intCast(next_len))));
        fcSetProp(ctx, this_val, "_selectionEnd", jsInt(@as(i32, @intCast(next_len))));
        fcSetProp(ctx, this_val, "_selectionDirection", jsNewString(ctx, "none"));
    }
    return jsUndefined();
}

@c fn qjs_textarea_get_default_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return getTextAreaDefaultValueJs(ctx, this_val);
}

@c fn qjs_textarea_set_default_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const prev_v = getTextAreaDefaultValueJs(ctx, this_val);
    const prev_raw = fcJsValToAlloc(ctx, prev_v) ?? "";
    const has_prev = !jsIsNull(prev_v) && !jsIsUndefined(prev_v);
    const prev_norm = normalizeLineEndingsAlloc(prev_raw);
    if (has_prev) hfCFree(prev_raw);
    JS_FreeValue(ctx, prev_v);
    defer if (prev_norm.len > 0) hfCFree(prev_norm);

    const arg_s = fcJsValToAlloc(ctx, fcArgAt(argc, argv, 0)) ?? "";
    const has_arg = !jsIsNull(fcArgAt(argc, argv, 0)) && !jsIsUndefined(fcArgAt(argc, argv, 0));
    fcSetProp(ctx, this_val, "textContent", jsNewString(ctx, arg_s));
    if (has_arg) hfCFree(arg_s);

    const next_v = getTextAreaDefaultValueJs(ctx, this_val);
    const next_raw = fcJsValToAlloc(ctx, next_v) ?? "";
    const has_next = !jsIsNull(next_v) && !jsIsUndefined(next_v);
    const next_norm = normalizeLineEndingsAlloc(next_raw);
    if (has_next) hfCFree(next_raw);
    JS_FreeValue(ctx, next_v);
    defer if (next_norm.len > 0) hfCFree(next_norm);

    if (!fcGetPropBool(ctx, this_val, "_valueDirty") && !std.mem.eql(u8, next_norm, prev_norm)) {
        fcSetProp(ctx, this_val, "_selectionStart", jsInt(0));
        fcSetProp(ctx, this_val, "_selectionEnd", jsInt(0));
        fcSetProp(ctx, this_val, "_selectionDirection", jsNewString(ctx, "none"));
    }
    return jsUndefined();
}

@c fn qjs_textarea_get_text_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "value") };
    defer JS_FreeValue(ctx, v);
    return jsInt(@as(i32, @intCast(fcGetPropU32(ctx, v, "length"))));
}

fn fcParseHtmlNonNegInt(s: []const u8): i64 {
    let i: usize = 0;
    // HTML ASCII whitespace only (excludes \v / 0x0B)
    while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\x0c' || s[i] == '\r')) : (i += 1) {}
    if (i >= s.len) return -1;
    let is_neg = false;
    if (s[i] == '+') {
        i += 1;
    } else if (s[i] == '-') {
        is_neg = true;
        i += 1;
    }
    if (i >= s.len || s[i] < '0' || s[i] > '9') return -1;
    let val: i64 = 0;
    let overflow = false;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        if (!overflow) {
            val = val * 10 + @as(i64, s[i] - '0');
            if (val > 2147483647) overflow = true;
        }
    }
    if (overflow) return -1;
    if (is_neg) {
        if (val == 0) return 0;
        return -1;
    }
    return val;
}

fn fcReflectGetPosU32(ctx: *JSContext, this_val: JSValue, attr: [*:0]const u8, default_val: i32): JSValue {
    const raw = fcGetAttrVal(ctx, this_val, attr);
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsInt(default_val);
    const s = fcJsValToAlloc(ctx, raw) ?? return jsInt(default_val);
    defer hfCFree(s);
    const v = fcParseHtmlNonNegInt(s);
    if (v <= 0) return jsInt(default_val);
    return jsInt(@as(i32, @intCast(v)));
}

fn fcReflectSetPosU32(ctx: *JSContext, this_val: JSValue, attr: [*:0]const u8, val: JSValue, default_val: u32): JSValue {
    let n: i32 = 0;
    if (unsafe { JS_ToInt32(ctx, &n, val) } != 0) return jsException();
    let u: u32 = @bitCast(n);
    if (u == 0 || u > 2147483647) u = default_val;
    let buf: [24]u8 = [0; 24];
    const s = std.fmt.bufPrint(buf[0..], "{d}", .{u}) catch "0";
    fcSetAttrStr(ctx, this_val, attr, s);
    return jsUndefined();
}

@c fn qjs_textarea_get_rows(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return fcReflectGetPosU32(ctx, this_val, "rows", 2);
}
@c fn qjs_textarea_set_rows(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return fcReflectSetPosU32(ctx, this_val, "rows", fcArgAt(argc, argv, 0), 2);
}

@c fn qjs_textarea_get_cols(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return fcReflectGetPosU32(ctx, this_val, "cols", 20);
}
@c fn qjs_textarea_set_cols(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return fcReflectSetPosU32(ctx, this_val, "cols", fcArgAt(argc, argv, 0), 20);
}

@c fn qjs_textarea_get_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "wrap");
}
@c fn qjs_textarea_set_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "wrap", fcArgAt(argc, argv, 0));
}

@c fn qjs_textarea_get_autocomplete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "autocomplete");
}
@c fn qjs_textarea_set_autocomplete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "autocomplete", fcArgAt(argc, argv, 0));
}

@c fn qjs_textarea_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "name");
}
@c fn qjs_textarea_set_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "name", fcArgAt(argc, argv, 0));
}
@c fn qjs_textarea_get_dirname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "dirname");
}
@c fn qjs_textarea_set_dirname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "dirname", fcArgAt(argc, argv, 0));
}
@c fn qjs_textarea_get_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "disabled");
}
@c fn qjs_textarea_set_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetBool(ctx, this_val, "disabled", fcArgAt(argc, argv, 0));
}
@c fn qjs_textarea_get_required(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "required");
}
@c fn qjs_textarea_set_required(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetBool(ctx, this_val, "required", fcArgAt(argc, argv, 0));
}
@c fn qjs_textarea_get_read_only(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "readonly");
}
@c fn qjs_textarea_set_read_only(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetBool(ctx, this_val, "readonly", fcArgAt(argc, argv, 0));
}
@c fn qjs_textarea_get_placeholder(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "placeholder");
}
@c fn qjs_textarea_set_placeholder(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectSetStr(ctx, this_val, "placeholder", fcArgAt(argc, argv, 0));
}
@c fn qjs_textarea_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return fcFindAssociatedForm(ctx, this_val);
}

fn getLengthAttr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8): i32 {
    const v = fcGetAttrVal(ctx, el, attr);
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return -1;
    const s = fcJsValToAlloc(ctx, v) ?? return -1;
    defer hfCFree(s);
    const n = fcParseHtmlNonNegInt(s);
    if (n < 0 || n > 2147483647) return -1;
    return @as(i32, @intCast(n));
}

@c fn qjs_textarea_get_max_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(getLengthAttr(ctx, this_val, "maxlength"));
}
@c fn qjs_textarea_set_max_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let n: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &n, fcArgAt(argc, argv, 0)) };
    if (n < 0) return webidlThrowDOMException(ctx, "maxLength: negative value", "IndexSizeError");
    let buf: [24]u8 = [0; 24];
    const s = std.fmt.bufPrint(buf[0..], "{d}", .{n}) catch "0";
    fcSetAttrStr(ctx, this_val, "maxlength", s);
    return jsUndefined();
}

@c fn qjs_textarea_get_min_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(getLengthAttr(ctx, this_val, "minlength"));
}
@c fn qjs_textarea_set_min_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let n: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &n, fcArgAt(argc, argv, 0)) };
    if (n < 0) return webidlThrowDOMException(ctx, "minLength: negative value", "IndexSizeError");
    let buf: [24]u8 = [0; 24];
    const s = std.fmt.bufPrint(buf[0..], "{d}", .{n}) catch "0";
    fcSetAttrStr(ctx, this_val, "minlength", s);
    return jsUndefined();
}

// Selection Mixin for HTMLTextAreaElement
fn fcScheduleSelectEvents(ctx: *JSContext, el: JSValue, range_changed: bool) {
    if (!range_changed) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_scheduleInputSelectEvents") };
    defer JS_FreeValue(ctx, helper);
    if (JS_IsFunction(ctx, helper)) {
        const res = fcCall1(ctx, helper, g, el);
        JS_FreeValue(ctx, res);
    }
}

fn taSetSelectionRangeImpl(ctx: *JSContext, el: JSValue, start_v: JSValue, end_v: JSValue, dir_v: JSValue): JSValue {
    const cur_val = unsafe { JS_GetPropertyStr(ctx, el, "value") };
    defer JS_FreeValue(ctx, cur_val);
    const len = fcGetPropU32(ctx, cur_val, "length");

    let raw_start: u32 = 0;
    if (!jsIsNull(start_v) && !jsIsUndefined(start_v)) {
        let s_i: i32 = 0;
        * = unsafe { JS_ToInt32(ctx, &s_i, start_v) };
        raw_start = @bitCast(s_i);
    }
    let raw_end: u32 = 0;
    if (!jsIsNull(end_v) && !jsIsUndefined(end_v)) {
        let e_i: i32 = 0;
        * = unsafe { JS_ToInt32(ctx, &e_i, end_v) };
        raw_end = @bitCast(e_i);
    }
    let b: u32 = if (raw_end > len) len else raw_end;
    let a: u32 = if (raw_start > b) b else raw_start;

    let dir_str: []const u8 = "none";
    if (!jsIsUndefined(dir_v)) {
        if (ds := fcJsValToAlloc(ctx, dir_v)) {
            if (std.mem.eql(u8, ds, "forward")) dir_str = "forward"
            else if (std.mem.eql(u8, ds, "backward")) dir_str = "backward";
            hfCFree(ds);
        }
    }

    const prev_a = fcGetPropU32(ctx, el, "_selectionStart");
    const prev_b = fcGetPropU32(ctx, el, "_selectionEnd");
    const prev_dir_v = unsafe { JS_GetPropertyStr(ctx, el, "_selectionDirection") };
    let prev_dir_changed = false;
    if (pds := fcJsValToAlloc(ctx, prev_dir_v)) {
        prev_dir_changed = !std.mem.eql(u8, pds, dir_str);
        hfCFree(pds);
    } else {
        prev_dir_changed = true;
    }
    JS_FreeValue(ctx, prev_dir_v);

    fcSetProp(ctx, el, "_selectionStart", jsInt(@as(i32, @intCast(a))));
    fcSetProp(ctx, el, "_selectionEnd", jsInt(@as(i32, @intCast(b))));
    fcSetProp(ctx, el, "_selectionDirection", jsNewString(ctx, dir_str));
    {
        const g = JS_GetGlobalObject(ctx);
        const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
        JS_FreeValue(ctx, g);
        if (fcIsObj(doc)) {
            if (b > a) {
                unsafe { * = JS_SetPropertyStr(ctx, doc, "_capsurfLastSelControl", JS_DupValue(ctx, el)); }
            } else {
                const cur_last = unsafe { JS_GetPropertyStr(ctx, doc, "_capsurfLastSelControl") };
                if (fcIsSameElement(ctx, cur_last, el)) {
                    unsafe { * = JS_SetPropertyStr(ctx, doc, "_capsurfLastSelControl", jsNull()); }
                }
                JS_FreeValue(ctx, cur_last);
            }
        }
        JS_FreeValue(ctx, doc);
    }
    fcScheduleSelectEvents(ctx, el, a != prev_a || b != prev_b || prev_dir_changed);
    return jsUndefined();
}

@c fn qjs_ta_get_sel_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(fcGetPropI32(ctx, this_val, "_selectionStart", 0));
}
@c fn qjs_ta_set_sel_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let n: u32 = 0;
    let n_i: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &n_i, fcArgAt(argc, argv, 0)) };
    n = @bitCast(n_i);
    const cur_end = fcGetPropU32(ctx, this_val, "_selectionEnd");
    const end_u = if (n > cur_end) n else cur_end;
    const dir_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    defer JS_FreeValue(ctx, dir_v);
    const n_js = jsInt(@bitCast(n));
    const e_js = jsInt(@bitCast(end_u));
    return taSetSelectionRangeImpl(ctx, this_val, n_js, e_js, dir_v);
}

@c fn qjs_ta_get_sel_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(fcGetPropI32(ctx, this_val, "_selectionEnd", 0));
}
@c fn qjs_ta_set_sel_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const start_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionStart") };
    const dir_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    defer JS_FreeValue(ctx, start_v);
    defer JS_FreeValue(ctx, dir_v);
    return taSetSelectionRangeImpl(ctx, this_val, start_v, fcArgAt(argc, argv, 0), dir_v);
}

@c fn qjs_ta_get_sel_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    if (!jsIsUndefined(v) && !jsIsNull(v)) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "none");
}
@c fn qjs_ta_set_sel_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const start_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionStart") };
    const end_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionEnd") };
    defer JS_FreeValue(ctx, start_v);
    defer JS_FreeValue(ctx, end_v);
    return taSetSelectionRangeImpl(ctx, this_val, start_v, end_v, fcArgAt(argc, argv, 0));
}

@c fn qjs_ta_set_selection_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'setSelectionRange': 2 arguments required.");
    return taSetSelectionRangeImpl(ctx, this_val, fcArgAt(argc, argv, 0), fcArgAt(argc, argv, 1), fcArgAt(argc, argv, 2));
}

@c fn qjs_ta_select(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    let need_focus = true;
    if (fcIsObj(doc)) {
        const ae = unsafe { JS_GetPropertyStr(ctx, doc, "activeElement") };
        if (fcIsSameElement(ctx, ae, this_val)) need_focus = false;
        JS_FreeValue(ctx, ae);
    }
    if (need_focus) {
        const focus_opts = JS_NewObject(ctx);
        fcSetProp(ctx, focus_opts, "preventScroll", jsBool(true));
        const res = fcCallMethod1(ctx, this_val, "focus", focus_opts);
        JS_FreeValue(ctx, focus_opts);
        JS_FreeValue(ctx, res);
    }
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "value") };
    defer JS_FreeValue(ctx, v);
    const len = fcGetPropU32(ctx, v, "length");
    const prev_a = fcGetPropU32(ctx, this_val, "_selectionStart");
    const prev_b = fcGetPropU32(ctx, this_val, "_selectionEnd");
    fcSetProp(ctx, this_val, "_selectionStart", jsInt(0));
    fcSetProp(ctx, this_val, "_selectionEnd", jsInt(@as(i32, @intCast(len))));
    fcSetProp(ctx, this_val, "_selectionDirection", jsNewString(ctx, "none"));
    fcScheduleSelectEvents(ctx, this_val, prev_a != 0 || prev_b != len);
    return jsUndefined();
}

@c fn qjs_ta_set_range_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!taRequireTextAreaBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'setRangeText': 1 argument required.");
    const repl_v = fcArgAt(argc, argv, 0);
    const repl_s = fcJsValToAlloc(ctx, repl_v) ?? return jsUndefined();
    defer hfCFree(repl_s);

    const cur_v = unsafe { JS_GetPropertyStr(ctx, this_val, "value") };
    defer JS_FreeValue(ctx, cur_v);
    const cur_len = fcGetPropU32(ctx, cur_v, "length");

    const old_start = fcGetPropU32(ctx, this_val, "_selectionStart");
    const old_end = fcGetPropU32(ctx, this_val, "_selectionEnd");
    const old_dir_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    defer JS_FreeValue(ctx, old_dir_v);

    let s: u32 = old_start;
    let e: u32 = old_end;
    if (argc >= 2) {
        let s_i: i32 = 0;
        let e_i: i32 = 0;
        * = unsafe { JS_ToInt32(ctx, &s_i, fcArgAt(argc, argv, 1)) };
        s = @bitCast(s_i);
        if (argc >= 3 && !jsIsUndefined(fcArgAt(argc, argv, 2))) {
            * = unsafe { JS_ToInt32(ctx, &e_i, fcArgAt(argc, argv, 2)) };
            e = @bitCast(e_i);
        } else {
            e = s;
        }
        if (s > e) return webidlThrowDOMException(ctx, "Failed to execute 'setRangeText': start is greater than end.", "IndexSizeError");
        if (s > cur_len) s = cur_len;
        if (e > cur_len) e = cur_len;
    }

    let mode: []const u8 = "preserve";
    if (argc >= 4 && !jsIsUndefined(fcArgAt(argc, argv, 3))) {
        if (ms := fcJsValToAlloc(ctx, fcArgAt(argc, argv, 3))) {
            defer hfCFree(ms);
            if (std.mem.eql(u8, ms, "select")) mode = "select"
            else if (std.mem.eql(u8, ms, "start")) mode = "start"
            else if (std.mem.eql(u8, ms, "end")) mode = "end"
            else if (std.mem.eql(u8, ms, "preserve")) mode = "preserve"
            else {
                return webidlThrowTypeError(ctx, "Failed to execute 'setRangeText': Invalid selection mode.");
            }
        }
    }

    const s_js = jsInt(@as(i32, @intCast(s)));
    const e_js = jsInt(@as(i32, @intCast(e)));
    const z_js = jsInt(0);
    const slice_fn = unsafe { JS_GetPropertyStr(ctx, cur_v, "slice") };
    let head_v = jsUndefined();
    let tail_v = jsUndefined();
    if (JS_IsFunction(ctx, slice_fn)) {
        head_v = fcCall2(ctx, slice_fn, cur_v, z_js, s_js);
        tail_v = fcCall1(ctx, slice_fn, cur_v, e_js);
    }
    JS_FreeValue(ctx, slice_fn);
    const head_s = fcJsValToAlloc(ctx, head_v) ?? "";
    const has_h = !jsIsNull(head_v) && !jsIsUndefined(head_v);
    const tail_s = fcJsValToAlloc(ctx, tail_v) ?? "";
    const has_t = !jsIsNull(tail_v) && !jsIsUndefined(tail_v);
    JS_FreeValue(ctx, head_v);
    JS_FreeValue(ctx, tail_v);

    let next_buf = OwnedBytes.init(std.heap.c_allocator);
    next_buf.appendSlice(head_s) catch {};
    next_buf.appendSlice(repl_s) catch {};
    next_buf.appendSlice(tail_s) catch {};
    if (has_h) hfCFree(head_s);
    if (has_t) hfCFree(tail_s);

    const repl_js = jsNewString(ctx, repl_s);
    const repl_len = fcGetPropU32(ctx, repl_js, "length");
    JS_FreeValue(ctx, repl_js);

    fcSetProp(ctx, this_val, "value", jsNewString(ctx, next_buf.items));
    next_buf.deinit();

    let new_start: u32 = old_start;
    let new_end: u32 = old_end;
    if (std.mem.eql(u8, mode, "select")) {
        new_start = s;
        new_end = s + repl_len;
    } else if (std.mem.eql(u8, mode, "start")) {
        new_start = s;
        new_end = s;
    } else if (std.mem.eql(u8, mode, "end")) {
        new_start = s + repl_len;
        new_end = s + repl_len;
    } else {
        const delta: i64 = @as(i64, @intCast(repl_len)) - (@as(i64, @intCast(e)) - @as(i64, @intCast(s)));
        if (old_start > e) {
            const ns = @as(i64, @intCast(old_start)) + delta;
            new_start = if (ns < 0) 0 else @as(u32, @intCast(ns));
        } else if (old_start > s) {
            new_start = s;
        }
        if (old_end > e) {
            const ne = @as(i64, @intCast(old_end)) + delta;
            new_end = if (ne < 0) 0 else @as(u32, @intCast(ne));
        } else if (old_end > s) {
            new_end = s + repl_len;
        }
    }

    fcSetProp(ctx, this_val, "_selectionStart", jsInt(@as(i32, @intCast(new_start))));
    fcSetProp(ctx, this_val, "_selectionEnd", jsInt(@as(i32, @intCast(new_end))));
    fcSetProp(ctx, this_val, "_selectionDirection", JS_DupValue(ctx, old_dir_v));
    fcScheduleSelectEvents(ctx, this_val, new_start != old_start || new_end != old_end);
    return jsUndefined();
}

// ============================================================================
// Registration Entry Point
// ============================================================================

fn ensureClassIds(rt: *JSRuntime) {
    if (g_forms_core_realm_state_class_id == 0) {
        * = unsafe { JS_NewClassID(rt, &g_forms_core_realm_state_class_id) };
    }
    let def_state = JSClassDef{
        class_name: "FormsCoreRealmState",
        finalizer: qjs_forms_core_realm_state_finalizer,
        gc_mark: qjs_forms_core_realm_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = unsafe { JS_NewClass(rt, g_forms_core_realm_state_class_id, &def_state) };
    if (g_html_form_element_class_id == 0) {
        * = unsafe { JS_NewClassID(rt, &g_html_form_element_class_id) };
    }
    let def_form = JSClassDef{ class_name: "HTMLFormElement", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = unsafe { JS_NewClass(rt, g_html_form_element_class_id, &def_form) };
    if (g_html_option_element_class_id == 0) {
        * = unsafe { JS_NewClassID(rt, &g_html_option_element_class_id) };
    }
    let def_opt = JSClassDef{ class_name: "HTMLOptionElement", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = unsafe { JS_NewClass(rt, g_html_option_element_class_id, &def_opt) };
    if (g_html_optgroup_element_class_id == 0) {
        * = unsafe { JS_NewClassID(rt, &g_html_optgroup_element_class_id) };
    }
    let def_og = JSClassDef{ class_name: "HTMLOptGroupElement", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = unsafe { JS_NewClass(rt, g_html_optgroup_element_class_id, &def_og) };
    if (g_html_select_element_class_id == 0) {
        * = unsafe { JS_NewClassID(rt, &g_html_select_element_class_id) };
    }
    let def_sel = JSClassDef{ class_name: "HTMLSelectElement", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = unsafe { JS_NewClass(rt, g_html_select_element_class_id, &def_sel) };
    if (g_html_textarea_element_class_id == 0) {
        * = unsafe { JS_NewClassID(rt, &g_html_textarea_element_class_id) };
    }
    let def_ta = JSClassDef{ class_name: "HTMLTextAreaElement", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = unsafe { JS_NewClass(rt, g_html_textarea_element_class_id, &def_ta) };
}

fn registerHtmlFormsCoreImpl(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    ensureClassIds(rt);

    const el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Element") };
    defer JS_FreeValue(ctx, el_ctor);
    const el_proto = if (fcIsObj(el_ctor)) unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") } else jsUndefined();
    defer JS_FreeValue(ctx, el_proto);

    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el_ctor);
    let html_el_proto = if (fcIsObj(html_el_ctor)) unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "prototype") } else jsUndefined();
    if (!fcIsObj(html_el_proto)) {
        JS_FreeValue(ctx, html_el_proto);
        html_el_proto = if (fcIsObj(el_proto)) JS_DupValue(ctx, el_proto) else JS_NewObject(ctx);
    }
    defer JS_FreeValue(ctx, html_el_proto);

    // 1. HTMLFormElement
    const form_proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, form_proto);
    * = JS_SetPrototype(ctx, form_proto, html_el_proto);
    webidlDefineToStringTag(ctx, form_proto, "HTMLFormElement");
    JS_SetClassProto(ctx, g_html_form_element_class_id, JS_DupValue(ctx, form_proto));
    const form_ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_form_ctor, "HTMLFormElement", 0, JS_CFUNC_constructor, 0) };
    if (fcIsObj(html_el_ctor)) * = JS_SetPrototype(ctx, form_ctor, html_el_ctor);
    * = JS_SetConstructor(ctx, form_ctor, form_proto);

    webidlDefineGetterSetter(ctx, form_proto, "elements", qjs_form_get_elements, null);
    webidlDefineGetterSetter(ctx, form_proto, "length", qjs_form_get_length, null);
    webidlDefineMethod(ctx, form_proto, "namedItem", qjs_form_named_item, 1);
    webidlDefineMethod(ctx, form_proto, "item", qjs_form_item, 1);
    webidlDefineGetterSetter(ctx, form_proto, "name", qjs_form_get_name, qjs_form_set_name);
    webidlDefineGetterSetter(ctx, form_proto, "method", qjs_form_get_method, qjs_form_set_method);
    webidlDefineGetterSetter(ctx, form_proto, "autocomplete", qjs_form_get_autocomplete, qjs_form_set_autocomplete);
    webidlDefineGetterSetter(ctx, form_proto, "action", qjs_form_get_action, qjs_form_set_action);
    webidlDefineGetterSetter(ctx, form_proto, "enctype", qjs_form_get_enctype, qjs_form_set_enctype);
    webidlDefineGetterSetter(ctx, form_proto, "encoding", qjs_form_get_encoding, qjs_form_set_encoding);
    webidlDefineGetterSetter(ctx, form_proto, "target", qjs_form_get_target, qjs_form_set_target);
    webidlDefineGetterSetter(ctx, form_proto, "acceptCharset", qjs_form_get_accept_charset, qjs_form_set_accept_charset);
    webidlDefineGetterSetter(ctx, form_proto, "noValidate", qjs_form_get_no_validate, qjs_form_set_no_validate);
    webidlDefineGetterSetter(ctx, form_proto, "rel", qjs_form_get_rel, qjs_form_set_rel);
    const rel_list_atom = JS_NewAtom(ctx, "relList");
    const rel_list_get = unsafe { JS_NewCFunction2(ctx, qjs_form_get_rel_list, "get relList", 0, JS_CFUNC_generic, 0) };
    const rel_list_set = unsafe { JS_NewCFunction2(ctx, qjs_form_set_rel_list, "set relList", 1, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, form_proto, rel_list_atom, rel_list_get, rel_list_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, rel_list_atom);
    webidlDefineMethod(ctx, form_proto, "submit", qjs_form_submit, 0);
    webidlDefineMethod(ctx, form_proto, "requestSubmit", qjs_form_request_submit, 0);
    webidlDefineMethod(ctx, form_proto, "reset", qjs_form_reset, 0);
    webidlDefineMethod(ctx, form_proto, "checkValidity", qjs_form_check_validity, 0);
    webidlDefineMethod(ctx, form_proto, "reportValidity", qjs_form_report_validity, 0);

    if (fcIsObj(el_proto)) {
        const esub = unsafe { JS_GetPropertyStr(ctx, el_proto, "submit") };
        if (!JS_IsFunction(ctx, esub)) webidlDefineMethod(ctx, el_proto, "submit", qjs_el_fallback_submit, 0);
        JS_FreeValue(ctx, esub);
        const eres = unsafe { JS_GetPropertyStr(ctx, el_proto, "reset") };
        if (!JS_IsFunction(ctx, eres)) webidlDefineMethod(ctx, el_proto, "reset", qjs_el_fallback_reset, 0);
        JS_FreeValue(ctx, eres);
        const erqs = unsafe { JS_GetPropertyStr(ctx, el_proto, "requestSubmit") };
        if (!JS_IsFunction(ctx, erqs)) webidlDefineMethod(ctx, el_proto, "requestSubmit", qjs_el_fallback_request_submit, 0);
        JS_FreeValue(ctx, erqs);
    }

    webidlDefineMethod(ctx, global_obj, "__capsurf_resolveFormActionUrl", qjs_resolve_form_action_url, 2);

    // Form Proxy
    let form_proxy = jsUndefined();
    const proxy_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Proxy") };
    if (JS_IsFunction(ctx, proxy_ctor)) {
        const handler = JS_NewObject(ctx);
        webidlDefineMethod(ctx, handler, "get", qjs_form_proxy_get, 3);
        webidlDefineMethod(ctx, handler, "has", qjs_form_proxy_has, 2);
        let p_args: [2]JSValue = [form_proto, handler];
        form_proxy = JS_CallConstructor(ctx, proxy_ctor, 2, unsafe { @ptrCast(&p_args[0]) });
        JS_FreeValue(ctx, handler);
        if (!jsIsException(form_proxy) && fcIsObj(form_proxy)) {
            fcSetGlobalOnAll(ctx, global_obj, "__capsurf_formNamedPropsProxy", form_proxy, false);
        }
    }

    // Symbol.hasInstance on HTMLFormElement
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Symbol") };
    if (fcIsObj(sym_ctor)) {
        const has_inst_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "hasInstance") };
        if (!jsIsUndefined(has_inst_sym)) {
            const sym_atom = JS_NewAtom(ctx, "hasInstance");
            * = sym_atom;
            const hi_fn = unsafe { JS_NewCFunction2(ctx, qjs_form_has_instance, "hasInstance", 1, JS_CFUNC_generic, 0) };
            const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Object") };
            if (fcIsObj(obj_ctor)) {
                const def_desc = JS_NewObject(ctx);
                fcSetProp(ctx, def_desc, "value", hi_fn);
                fcSetProp(ctx, def_desc, "configurable", jsBool(true));
                const r = fcCallMethod3_obj_def(ctx, obj_ctor, form_ctor, has_inst_sym, def_desc);
                JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, def_desc);
            } else {
                JS_FreeValue(ctx, hi_fn);
            }
            JS_FreeValue(ctx, obj_ctor);
            JS_FreeAtom(ctx, sym_atom);
        }
        JS_FreeValue(ctx, has_inst_sym);
    }
    JS_FreeValue(ctx, sym_ctor);

    fcSetGlobalOnAll(ctx, global_obj, "HTMLFormElement", form_ctor, false);

    // 2. HTMLOptionElement & Option
    const opt_proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, opt_proto);
    * = JS_SetPrototype(ctx, opt_proto, html_el_proto);
    webidlDefineToStringTag(ctx, opt_proto, "HTMLOptionElement");
    JS_SetClassProto(ctx, g_html_option_element_class_id, JS_DupValue(ctx, opt_proto));
    const opt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_option_ctor, "HTMLOptionElement", 0, JS_CFUNC_constructor, 0) };
    if (fcIsObj(html_el_ctor)) * = JS_SetPrototype(ctx, opt_ctor, html_el_ctor);
    * = JS_SetConstructor(ctx, opt_ctor, opt_proto);

    const orig_opt_set_attr = unsafe { JS_GetPropertyStr(ctx, opt_proto, "setAttribute") };
    const orig_opt_remove_attr = unsafe { JS_GetPropertyStr(ctx, opt_proto, "removeAttribute") };

    webidlDefineGetterSetter(ctx, opt_proto, "value", qjs_option_get_value, qjs_option_set_value);
    webidlDefineGetterSetter(ctx, opt_proto, "text", qjs_option_get_text, qjs_option_set_text);
    webidlDefineGetterSetter(ctx, opt_proto, "label", qjs_option_get_label, qjs_option_set_label);
    webidlDefineGetterSetter(ctx, opt_proto, "selected", qjs_option_get_selected, qjs_option_set_selected);
    webidlDefineGetterSetter(ctx, opt_proto, "defaultSelected", qjs_option_get_default_selected, qjs_option_set_default_selected);
    webidlDefineGetterSetter(ctx, opt_proto, "disabled", qjs_option_get_disabled, qjs_option_set_disabled);
    webidlDefineGetterSetter(ctx, opt_proto, "index", qjs_option_get_index, null);
    webidlDefineGetterSetter(ctx, opt_proto, "form", qjs_option_get_form, null);
    webidlDefineMethod(ctx, opt_proto, "setAttribute", qjs_option_set_attribute, 2);
    webidlDefineMethod(ctx, opt_proto, "removeAttribute", qjs_option_remove_attribute, 1);

    fcSetGlobalOnAll(ctx, global_obj, "HTMLOptionElement", opt_ctor, true);

    const legacy_opt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_option_legacy_ctor, "Option", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, legacy_opt_ctor, opt_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, opt_proto, "constructor", JS_DupValue(ctx, opt_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
    fcSetGlobalOnAll(ctx, global_obj, "Option", legacy_opt_ctor, true);
    JS_FreeValue(ctx, legacy_opt_ctor);

    // 3. HTMLOptGroupElement
    const og_proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, og_proto);
    * = JS_SetPrototype(ctx, og_proto, html_el_proto);
    webidlDefineToStringTag(ctx, og_proto, "HTMLOptGroupElement");
    JS_SetClassProto(ctx, g_html_optgroup_element_class_id, JS_DupValue(ctx, og_proto));
    const og_ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_optgroup_ctor, "HTMLOptGroupElement", 0, JS_CFUNC_constructor, 0) };
    if (fcIsObj(html_el_ctor)) * = JS_SetPrototype(ctx, og_ctor, html_el_ctor);
    * = JS_SetConstructor(ctx, og_ctor, og_proto);
    webidlDefineGetterSetter(ctx, og_proto, "disabled", qjs_optgroup_get_disabled, qjs_optgroup_set_disabled);
    webidlDefineGetterSetter(ctx, og_proto, "label", qjs_optgroup_get_label, qjs_optgroup_set_label);
    fcSetGlobalOnAll(ctx, global_obj, "HTMLOptGroupElement", og_ctor, true);

    // 4. HTMLSelectElement
    const sel_proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, sel_proto);
    * = JS_SetPrototype(ctx, sel_proto, html_el_proto);
    webidlDefineToStringTag(ctx, sel_proto, "HTMLSelectElement");
    JS_SetClassProto(ctx, g_html_select_element_class_id, JS_DupValue(ctx, sel_proto));
    const sel_ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_select_ctor, "HTMLSelectElement", 0, JS_CFUNC_constructor, 0) };
    if (fcIsObj(html_el_ctor)) * = JS_SetPrototype(ctx, sel_ctor, html_el_ctor);
    * = JS_SetConstructor(ctx, sel_ctor, sel_proto);

    webidlDefineGetterSetter(ctx, sel_proto, "type", qjs_select_get_type, null);
    webidlDefineGetterSetter(ctx, sel_proto, "size", qjs_select_get_size, qjs_select_set_size);
    webidlDefineGetterSetter(ctx, sel_proto, "options", qjs_select_get_options, null);
    webidlDefineGetterSetter(ctx, sel_proto, "length", qjs_select_get_length, qjs_select_set_length);
    webidlDefineGetterSetter(ctx, sel_proto, "selectedIndex", qjs_select_get_selected_index, qjs_select_set_selected_index);
    webidlDefineGetterSetter(ctx, sel_proto, "selectedOptions", qjs_select_get_selected_options, null);
    webidlDefineGetterSetter(ctx, sel_proto, "value", qjs_select_get_value, qjs_select_set_value);
    webidlDefineGetterSetter(ctx, sel_proto, "autocomplete", qjs_select_get_autocomplete, qjs_select_set_autocomplete);
    webidlDefineGetterSetter(ctx, sel_proto, "multiple", qjs_select_get_multiple, qjs_select_set_multiple);
    webidlDefineGetterSetter(ctx, sel_proto, "name", qjs_select_get_name, qjs_select_set_name);
    webidlDefineGetterSetter(ctx, sel_proto, "disabled", qjs_select_get_disabled, qjs_select_set_disabled);
    webidlDefineGetterSetter(ctx, sel_proto, "required", qjs_select_get_required, qjs_select_set_required);
    webidlDefineGetterSetter(ctx, sel_proto, "form", qjs_select_get_form, null);
    fcDefineReadonlyGetter(ctx, sel_proto, "willValidate", "get willValidate", qjs_select_get_will_validate);
    fcDefineReadonlyGetter(ctx, sel_proto, "validity", "get validity", qjs_select_get_validity);
    fcDefineReadonlyGetter(ctx, sel_proto, "validationMessage", "get validationMessage", qjs_select_get_validation_message);
    fcDefineReadonlyGetter(ctx, sel_proto, "labels", "get labels", qjs_select_get_labels);
    webidlDefineMethod(ctx, sel_proto, "setCustomValidity", qjs_select_set_custom_validity, 1);
    webidlDefineMethod(ctx, sel_proto, "checkValidity", qjs_select_check_validity, 0);
    webidlDefineMethod(ctx, sel_proto, "reportValidity", qjs_select_report_validity, 0);
    webidlDefineMethod(ctx, sel_proto, "showPicker", qjs_select_show_picker, 0);
    webidlDefineMethod(ctx, sel_proto, "add", qjs_select_add, 1);
    webidlDefineMethod(ctx, sel_proto, "remove", qjs_select_remove, 0);
    webidlDefineMethod(ctx, sel_proto, "item", qjs_select_item, 1);
    webidlDefineMethod(ctx, sel_proto, "namedItem", qjs_select_named_item, 1);

    const base_cn_get = findProtoGetter(ctx, global_obj, html_el_proto, "childNodes");
    webidlDefineGetterSetter(ctx, sel_proto, "childNodes", qjs_select_get_child_nodes, null);

    fcSetGlobalOnAll(ctx, global_obj, "HTMLSelectElement", sel_ctor, true);

    if (JS_IsFunction(ctx, proxy_ctor)) {
        const shandler = JS_NewObject(ctx);
        webidlDefineMethod(ctx, shandler, "get", qjs_select_proxy_get, 3);
        webidlDefineMethod(ctx, shandler, "set", qjs_select_proxy_set, 4);
        const starget = JS_NewObject(ctx);
        * = JS_SetPrototype(ctx, starget, html_el_proto);
        let sp_args: [2]JSValue = [starget, shandler];
        const sproxy = JS_CallConstructor(ctx, proxy_ctor, 2, unsafe { @ptrCast(&sp_args[0]) });
        JS_FreeValue(ctx, starget);
        JS_FreeValue(ctx, shandler);
        if (!jsIsException(sproxy) && fcIsObj(sproxy)) {
            * = JS_SetPrototype(ctx, sel_proto, sproxy);
            fcSetProp(ctx, global_obj, "__capsurf_selectIndexedPropsProxy", sproxy);
        } else {
            JS_FreeValue(ctx, sproxy);
        }
    }
    JS_FreeValue(ctx, proxy_ctor);

    webidlDefineMethod(ctx, global_obj, "__capsurf_toggleSelectDropdown", qjs_toggle_select_dropdown, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_closeSelectDropdown", qjs_close_select_dropdown, 0);
    const gt = unsafe { JS_GetPropertyStr(ctx, global_obj, "globalThis") };
    if (fcIsObj(gt)) {
        webidlDefineMethod(ctx, gt, "__capsurf_toggleSelectDropdown", qjs_toggle_select_dropdown, 1);
        webidlDefineMethod(ctx, gt, "__capsurf_closeSelectDropdown", qjs_close_select_dropdown, 0);
    }
    JS_FreeValue(ctx, gt);

    // 5. HTMLTextAreaElement
    const ta_proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, ta_proto);
    * = JS_SetPrototype(ctx, ta_proto, html_el_proto);
    webidlDefineToStringTag(ctx, ta_proto, "HTMLTextAreaElement");
    JS_SetClassProto(ctx, g_html_textarea_element_class_id, JS_DupValue(ctx, ta_proto));
    const ta_ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_textarea_ctor, "HTMLTextAreaElement", 0, JS_CFUNC_constructor, 0) };
    if (fcIsObj(html_el_ctor)) * = JS_SetPrototype(ctx, ta_ctor, html_el_ctor);
    * = JS_SetConstructor(ctx, ta_ctor, ta_proto);

    webidlDefineGetterSetter(ctx, ta_proto, "selectionStart", qjs_ta_get_sel_start, qjs_ta_set_sel_start);
    webidlDefineGetterSetter(ctx, ta_proto, "selectionEnd", qjs_ta_get_sel_end, qjs_ta_set_sel_end);
    webidlDefineGetterSetter(ctx, ta_proto, "selectionDirection", qjs_ta_get_sel_dir, qjs_ta_set_sel_dir);
    webidlDefineMethod(ctx, ta_proto, "setSelectionRange", qjs_ta_set_selection_range, 2);
    webidlDefineMethod(ctx, ta_proto, "select", qjs_ta_select, 0);
    webidlDefineMethod(ctx, ta_proto, "setRangeText", qjs_ta_set_range_text, 1);

    webidlDefineGetterSetter(ctx, ta_proto, "type", qjs_textarea_get_type, null);
    webidlDefineGetterSetter(ctx, ta_proto, "value", qjs_textarea_get_value, qjs_textarea_set_value);
    webidlDefineGetterSetter(ctx, ta_proto, "defaultValue", qjs_textarea_get_default_value, qjs_textarea_set_default_value);
    webidlDefineGetterSetter(ctx, ta_proto, "textLength", qjs_textarea_get_text_length, null);
    webidlDefineGetterSetter(ctx, ta_proto, "rows", qjs_textarea_get_rows, qjs_textarea_set_rows);
    webidlDefineGetterSetter(ctx, ta_proto, "cols", qjs_textarea_get_cols, qjs_textarea_set_cols);
    webidlDefineGetterSetter(ctx, ta_proto, "wrap", qjs_textarea_get_wrap, qjs_textarea_set_wrap);
    webidlDefineGetterSetter(ctx, ta_proto, "autocomplete", qjs_textarea_get_autocomplete, qjs_textarea_set_autocomplete);
    webidlDefineGetterSetter(ctx, ta_proto, "name", qjs_textarea_get_name, qjs_textarea_set_name);
    webidlDefineGetterSetter(ctx, ta_proto, "dirName", qjs_textarea_get_dirname, qjs_textarea_set_dirname);
    webidlDefineGetterSetter(ctx, ta_proto, "disabled", qjs_textarea_get_disabled, qjs_textarea_set_disabled);
    webidlDefineGetterSetter(ctx, ta_proto, "required", qjs_textarea_get_required, qjs_textarea_set_required);
    webidlDefineGetterSetter(ctx, ta_proto, "readOnly", qjs_textarea_get_read_only, qjs_textarea_set_read_only);
    webidlDefineGetterSetter(ctx, ta_proto, "placeholder", qjs_textarea_get_placeholder, qjs_textarea_set_placeholder);
    webidlDefineGetterSetter(ctx, ta_proto, "form", qjs_textarea_get_form, null);
    webidlDefineGetterSetter(ctx, ta_proto, "maxLength", qjs_textarea_get_max_length, qjs_textarea_set_max_length);
    webidlDefineGetterSetter(ctx, ta_proto, "minLength", qjs_textarea_get_min_length, qjs_textarea_set_min_length);
    fcDefineReadonlyGetter(ctx, ta_proto, "willValidate", "get willValidate", qjs_textarea_get_will_validate);
    fcDefineReadonlyGetter(ctx, ta_proto, "validity", "get validity", qjs_textarea_get_validity);
    fcDefineReadonlyGetter(ctx, ta_proto, "validationMessage", "get validationMessage", qjs_textarea_get_validation_message);
    fcDefineReadonlyGetter(ctx, ta_proto, "labels", "get labels", qjs_textarea_get_labels);
    webidlDefineMethod(ctx, ta_proto, "setCustomValidity", qjs_textarea_set_custom_validity, 1);
    webidlDefineMethod(ctx, ta_proto, "checkValidity", qjs_textarea_check_validity, 0);
    webidlDefineMethod(ctx, ta_proto, "reportValidity", qjs_textarea_report_validity, 0);

    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "HTMLTextAreaElement", ta_ctor, JS_PROP_C_W_E); }

    // Store RealmState
    const rs = unsafe { std.heap.c_allocator.create(FormsCoreRealmState) } catch null;
    if (state_ptr := rs) {
        state_ptr.* = FormsCoreRealmState{
            form_elements_map: fcNewGlobal0(ctx, "WeakMap"),
            validity_cache: fcNewGlobal0(ctx, "WeakMap"),
            orig_opt_set_attr: orig_opt_set_attr,
            orig_opt_remove_attr: orig_opt_remove_attr,
            base_select_child_nodes_get: base_cn_get,
            form_ctor: JS_DupValue(ctx, form_ctor),
            form_proto: JS_DupValue(ctx, form_proto),
            form_proxy: form_proxy,
            option_ctor: JS_DupValue(ctx, opt_ctor),
            option_proto: JS_DupValue(ctx, opt_proto),
            optgroup_ctor: JS_DupValue(ctx, og_ctor),
            select_ctor: JS_DupValue(ctx, sel_ctor),
            select_proto: JS_DupValue(ctx, sel_proto),
            textarea_ctor: JS_DupValue(ctx, ta_ctor),
            open_select_overlay: jsNull(),
            open_select_el: jsNull(),
            open_select_listener: jsNull(),
            in_form_named_lookup: false,
        };
        const holder = JS_NewObjectClass(ctx, g_forms_core_realm_state_class_id);
        if (!jsIsUndefined(holder) && !jsIsException(holder)) {
            * = unsafe { JS_SetOpaque(holder, @ptrCast(state_ptr)) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_forms_core_realm_state", holder, 0); }
        } else {
            JS_FreeValue(ctx, state_ptr.form_elements_map);
            JS_FreeValue(ctx, state_ptr.validity_cache);
            JS_FreeValue(ctx, state_ptr.orig_opt_set_attr);
            JS_FreeValue(ctx, state_ptr.orig_opt_remove_attr);
            JS_FreeValue(ctx, state_ptr.base_select_child_nodes_get);
            JS_FreeValue(ctx, state_ptr.form_ctor);
            JS_FreeValue(ctx, state_ptr.form_proto);
            JS_FreeValue(ctx, state_ptr.form_proxy);
            JS_FreeValue(ctx, state_ptr.option_ctor);
            JS_FreeValue(ctx, state_ptr.option_proto);
            JS_FreeValue(ctx, state_ptr.optgroup_ctor);
            JS_FreeValue(ctx, state_ptr.select_ctor);
            JS_FreeValue(ctx, state_ptr.select_proto);
            JS_FreeValue(ctx, state_ptr.textarea_ctor);
            unsafe { std.heap.c_allocator.destroy(state_ptr); }
        }
    } else {
        JS_FreeValue(ctx, orig_opt_set_attr);
        JS_FreeValue(ctx, orig_opt_remove_attr);
        JS_FreeValue(ctx, base_cn_get);
        JS_FreeValue(ctx, form_proxy);
    }

    // Override HTMLInputElement.prototype.name to use DOMString reflection (preserving unpaired surrogates).
    const input_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLInputElement") };
    defer JS_FreeValue(ctx, input_ctor);
    if (fcIsObj(input_ctor)) {
        const input_proto = unsafe { JS_GetPropertyStr(ctx, input_ctor, "prototype") };
        defer JS_FreeValue(ctx, input_proto);
        if (fcIsObj(input_proto)) {
            webidlDefineGetterSetter(ctx, input_proto, "name", qjs_form_get_name, qjs_form_set_name);
        }
    }

    JS_FreeValue(ctx, form_ctor);
    JS_FreeValue(ctx, opt_ctor);
    JS_FreeValue(ctx, og_ctor);
    JS_FreeValue(ctx, sel_ctor);
}

fn fcCallMethod3_obj_def(ctx: *JSContext, obj_ctor: JSValue, target: JSValue, key: JSValue, desc: JSValue): JSValue {
    const def_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "defineProperty") };
    defer JS_FreeValue(ctx, def_fn);
    if (!JS_IsFunction(ctx, def_fn)) return jsUndefined();
    return fcCall3(ctx, def_fn, obj_ctor, target, key, desc);
}

fn findProtoGetter(ctx: *JSContext, global_obj: JSValue, start_proto: JSValue, prop_name: [*:0]const u8): JSValue {
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    if (!fcIsObj(obj_ctor)) return jsUndefined();
    const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    defer JS_FreeValue(ctx, gopd);
    if (!JS_IsFunction(ctx, gopd)) return jsUndefined();

    const key_s = jsNewString(ctx, std.mem.span(prop_name));
    defer JS_FreeValue(ctx, key_s);

    let cur = JS_DupValue(ctx, start_proto);
    while (fcIsObj(cur)) {
        const desc = fcCall2(ctx, gopd, obj_ctor, cur, key_s);
        if (fcIsObj(desc)) {
            const get_fn = unsafe { JS_GetPropertyStr(ctx, desc, "get") };
            JS_FreeValue(ctx, desc);
            if (JS_IsFunction(ctx, get_fn)) {
                JS_FreeValue(ctx, cur);
                return get_fn;
            }
            JS_FreeValue(ctx, get_fn);
        } else {
            JS_FreeValue(ctx, desc);
        }
        const nxt = JS_GetPrototype(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);

    const node_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Node") };
    defer JS_FreeValue(ctx, node_ctor);
    if (fcIsObj(node_ctor)) {
        const nproto = unsafe { JS_GetPropertyStr(ctx, node_ctor, "prototype") };
        defer JS_FreeValue(ctx, nproto);
        if (fcIsObj(nproto)) {
            const desc = fcCall2(ctx, gopd, obj_ctor, nproto, key_s);
            if (fcIsObj(desc)) {
                const get_fn = unsafe { JS_GetPropertyStr(ctx, desc, "get") };
                JS_FreeValue(ctx, desc);
                if (JS_IsFunction(ctx, get_fn)) return get_fn;
                JS_FreeValue(ctx, get_fn);
            } else {
                JS_FreeValue(ctx, desc);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_register_html_forms_core(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    registerHtmlFormsCoreImpl(ctx, rt, g);
    return jsBool(true);
}

@c fn qjs_submit_form_bridge(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const form = unsafe { argv[0] };
    const submitter = if (argc >= 2) unsafe { argv[1] } else jsNull();
    submitForm(ctx, form, submitter);
    return jsUndefined();
}

@c fn qjs_collect_form_controls_bridge(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return unsafe { JS_NewArray(ctx) };
    return collectFormControls(ctx, unsafe { argv[0] });
}

pub fn registerHtmlFormsCore(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_register_html_forms_core", qjs_register_html_forms_core, 0);
    webidlDefineMethod(ctx, global, "__capsurf_submitForm", qjs_submit_form_bridge, 2);
    webidlDefineMethod(ctx, global, "__capsurf_collectFormControls", qjs_collect_form_controls_bridge, 1);
}
