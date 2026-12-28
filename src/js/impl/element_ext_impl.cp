// src/js/impl/element_ext_impl.cp
// Native CP implementation for Element.prototype extensions (migrated from src/js/shim/element/element.js)

import { OwnedBytes } from "cap:col";
import { replaceChildrenOnParent } from "./fragment_shadow_impl.cp";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_FLOAT64,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_NewStringLen,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetRuntime,
    JS_SetPrototype,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_GetException,
    JS_Throw,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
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
} from "../qjs_engine.cp";
import { OwnedBytes } from "cap:col";
import { replaceChildrenOnParent } from "./fragment_shadow_impl.cp";
import { webidlDefineMethod, webidlThrowTypeError, webidlThrowDOMException } from "../webidl_runtime.cp";
import { ttRequireHtml, ttSetBypassInnerHtmlCheck } from "./trusted_types_impl.cp";

@c {
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_FreeAtomRT(rt: *JSRuntime, v: u32);
}

let g_ext_state_class_id: u32 = 0;

struct ElementExtState {
    proto: JSValue;
    orig_tag_name_get: JSValue;
    internal_get_attribute: JSValue;
    orig_core_get_attribute: JSValue;
    orig_prev_sib_get: JSValue;
    node_prev_sib_get: JSValue;
    orig_next_sib_get: JSValue;
    node_next_sib_get: JSValue;
    orig_first_child_get: JSValue;
    orig_last_child_get: JSValue;
    orig_id_get: JSValue;
    orig_id_set: JSValue;
    orig_cls_get: JSValue;
    orig_cls_set: JSValue;
    orig_matches: JSValue;
    orig_get_bounding_client_rect: JSValue;
    orig_scroll_height_get: JSValue;
    orig_scroll_width_get: JSValue;
    orig_client_width_get: JSValue;
    orig_client_left_get: JSValue;
    base_dispatch_event: JSValue;

    element_attrs_wm: JSValue;
    element_attr_list_wm: JSValue;
    element_display_none_wm: JSValue;
    pointer_captures_wm: JSValue;
    style_proxy_wm: JSValue;
    active_checkable_clicks_ws: JSValue;

    wm_get: JSValue;
    wm_set: JSValue;
    ws_has: JSValue;
    ws_add: JSValue;
    ws_delete: JSValue;
    map_ctor: JSValue;
    map_get: JSValue;
    map_set: JSValue;
    map_has: JSValue;
    map_delete: JSValue;
    set_ctor: JSValue;
    set_has: JSValue;
    set_add: JSValue;
    set_delete: JSValue;

    obj_get_own_prop_desc: JSValue;
    obj_define_prop: JSValue;
    obj_get_proto_of: JSValue;
    obj_set_proto_of: JSValue;
    obj_create: JSValue;
    obj_has_own: JSValue;
    obj_freeze: JSValue;
    sym_iterator: JSValue;
    aria_elem_cache_wm: JSValue;
    array_from: JSValue;
    array_splice: JSValue;

    atom_namespace_uri: u32;
    atom_owner_document: u32;
    atom_content_type: u32;
    atom_parent_element: u32;
    atom_parent_node: u32;
    atom_qname: u32;
    atom_local_name_override: u32;
    atom_tag_name_override: u32;
    atom_prefix: u32;
    atom_tag_name: u32;
}

@c fn qjs_ext_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_ext_state_class_id)) {
        let s = unsafe { @as(*ElementExtState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.proto);
        JS_FreeValueRT(rt, s.orig_tag_name_get);
        JS_FreeValueRT(rt, s.internal_get_attribute);
        JS_FreeValueRT(rt, s.orig_core_get_attribute);
        JS_FreeValueRT(rt, s.orig_prev_sib_get);
        JS_FreeValueRT(rt, s.node_prev_sib_get);
        JS_FreeValueRT(rt, s.orig_next_sib_get);
        JS_FreeValueRT(rt, s.node_next_sib_get);
        JS_FreeValueRT(rt, s.orig_first_child_get);
        JS_FreeValueRT(rt, s.orig_last_child_get);
        JS_FreeValueRT(rt, s.orig_id_get);
        JS_FreeValueRT(rt, s.orig_id_set);
        JS_FreeValueRT(rt, s.orig_cls_get);
        JS_FreeValueRT(rt, s.orig_cls_set);
        JS_FreeValueRT(rt, s.orig_matches);
        JS_FreeValueRT(rt, s.orig_get_bounding_client_rect);
        JS_FreeValueRT(rt, s.orig_scroll_height_get);
        JS_FreeValueRT(rt, s.orig_scroll_width_get);
        JS_FreeValueRT(rt, s.orig_client_width_get);
        JS_FreeValueRT(rt, s.orig_client_left_get);
        JS_FreeValueRT(rt, s.base_dispatch_event);
        JS_FreeValueRT(rt, s.element_attrs_wm);
        JS_FreeValueRT(rt, s.element_attr_list_wm);
        JS_FreeValueRT(rt, s.element_display_none_wm);
        JS_FreeValueRT(rt, s.pointer_captures_wm);
        JS_FreeValueRT(rt, s.style_proxy_wm);
        JS_FreeValueRT(rt, s.active_checkable_clicks_ws);
        JS_FreeValueRT(rt, s.wm_get);
        JS_FreeValueRT(rt, s.wm_set);
        JS_FreeValueRT(rt, s.ws_has);
        JS_FreeValueRT(rt, s.ws_add);
        JS_FreeValueRT(rt, s.ws_delete);
        JS_FreeValueRT(rt, s.map_ctor);
        JS_FreeValueRT(rt, s.map_get);
        JS_FreeValueRT(rt, s.map_set);
        JS_FreeValueRT(rt, s.map_has);
        JS_FreeValueRT(rt, s.map_delete);
        JS_FreeValueRT(rt, s.set_ctor);
        JS_FreeValueRT(rt, s.set_has);
        JS_FreeValueRT(rt, s.set_add);
        JS_FreeValueRT(rt, s.set_delete);
        JS_FreeValueRT(rt, s.obj_get_own_prop_desc);
        JS_FreeValueRT(rt, s.obj_define_prop);
        JS_FreeValueRT(rt, s.obj_get_proto_of);
        JS_FreeValueRT(rt, s.obj_set_proto_of);
        JS_FreeValueRT(rt, s.obj_create);
        JS_FreeValueRT(rt, s.obj_has_own);
        JS_FreeValueRT(rt, s.obj_freeze);
        JS_FreeValueRT(rt, s.sym_iterator);
        JS_FreeValueRT(rt, s.aria_elem_cache_wm);
        JS_FreeValueRT(rt, s.array_from);
        JS_FreeValueRT(rt, s.array_splice);
        JS_FreeAtomRT(rt, s.atom_namespace_uri);
        JS_FreeAtomRT(rt, s.atom_owner_document);
        JS_FreeAtomRT(rt, s.atom_content_type);
        JS_FreeAtomRT(rt, s.atom_parent_element);
        JS_FreeAtomRT(rt, s.atom_parent_node);
        JS_FreeAtomRT(rt, s.atom_qname);
        JS_FreeAtomRT(rt, s.atom_local_name_override);
        JS_FreeAtomRT(rt, s.atom_tag_name_override);
        JS_FreeAtomRT(rt, s.atom_prefix);
        JS_FreeAtomRT(rt, s.atom_tag_name);
        // QuickJS opaque state freed in GC finalizer.
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

@c fn qjs_ext_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_ext_state_class_id)) {
        const s = unsafe { @as(*ElementExtState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.proto, mark_func);
        JS_MarkValue(rt, s.orig_tag_name_get, mark_func);
        JS_MarkValue(rt, s.internal_get_attribute, mark_func);
        JS_MarkValue(rt, s.orig_core_get_attribute, mark_func);
        JS_MarkValue(rt, s.orig_prev_sib_get, mark_func);
        JS_MarkValue(rt, s.node_prev_sib_get, mark_func);
        JS_MarkValue(rt, s.orig_next_sib_get, mark_func);
        JS_MarkValue(rt, s.node_next_sib_get, mark_func);
        JS_MarkValue(rt, s.orig_first_child_get, mark_func);
        JS_MarkValue(rt, s.orig_last_child_get, mark_func);
        JS_MarkValue(rt, s.orig_id_get, mark_func);
        JS_MarkValue(rt, s.orig_id_set, mark_func);
        JS_MarkValue(rt, s.orig_cls_get, mark_func);
        JS_MarkValue(rt, s.orig_cls_set, mark_func);
        JS_MarkValue(rt, s.orig_matches, mark_func);
        JS_MarkValue(rt, s.orig_get_bounding_client_rect, mark_func);
        JS_MarkValue(rt, s.orig_scroll_height_get, mark_func);
        JS_MarkValue(rt, s.orig_scroll_width_get, mark_func);
        JS_MarkValue(rt, s.orig_client_width_get, mark_func);
        JS_MarkValue(rt, s.orig_client_left_get, mark_func);
        JS_MarkValue(rt, s.base_dispatch_event, mark_func);
        JS_MarkValue(rt, s.element_attrs_wm, mark_func);
        JS_MarkValue(rt, s.element_attr_list_wm, mark_func);
        JS_MarkValue(rt, s.element_display_none_wm, mark_func);
        JS_MarkValue(rt, s.pointer_captures_wm, mark_func);
        JS_MarkValue(rt, s.style_proxy_wm, mark_func);
        JS_MarkValue(rt, s.active_checkable_clicks_ws, mark_func);
        JS_MarkValue(rt, s.wm_get, mark_func);
        JS_MarkValue(rt, s.wm_set, mark_func);
        JS_MarkValue(rt, s.ws_has, mark_func);
        JS_MarkValue(rt, s.ws_add, mark_func);
        JS_MarkValue(rt, s.ws_delete, mark_func);
        JS_MarkValue(rt, s.map_ctor, mark_func);
        JS_MarkValue(rt, s.map_get, mark_func);
        JS_MarkValue(rt, s.map_set, mark_func);
        JS_MarkValue(rt, s.map_has, mark_func);
        JS_MarkValue(rt, s.map_delete, mark_func);
        JS_MarkValue(rt, s.set_ctor, mark_func);
        JS_MarkValue(rt, s.set_has, mark_func);
        JS_MarkValue(rt, s.set_add, mark_func);
        JS_MarkValue(rt, s.set_delete, mark_func);
        JS_MarkValue(rt, s.obj_get_own_prop_desc, mark_func);
        JS_MarkValue(rt, s.obj_define_prop, mark_func);
        JS_MarkValue(rt, s.obj_get_proto_of, mark_func);
        JS_MarkValue(rt, s.obj_set_proto_of, mark_func);
        JS_MarkValue(rt, s.obj_create, mark_func);
        JS_MarkValue(rt, s.obj_has_own, mark_func);
        JS_MarkValue(rt, s.obj_freeze, mark_func);
        JS_MarkValue(rt, s.sym_iterator, mark_func);
        JS_MarkValue(rt, s.aria_elem_cache_wm, mark_func);
        JS_MarkValue(rt, s.array_from, mark_func);
        JS_MarkValue(rt, s.array_splice, mark_func);
    }
}

fn getExtState(ctx: *JSContext): (*ElementExtState)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const holder = JS_GetPropertyStr(ctx, global, "__capsurf_element_ext_state");
    defer JS_FreeValue(ctx, holder);
    if (holder.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(holder, g_ext_state_class_id)) {
        return unsafe { @as(*ElementExtState, @ptrCast(ptr)) };
    }
    return null;
}

// ============================================================================
// Low-level Helpers
// ============================================================================

fn extClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn extIsSameObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn extIsTruthy(ctx: *JSContext, val: JSValue): bool {
    return JS_ToBool(ctx, val) > 0;
}

fn extGetInt32(ctx: *JSContext, val: JSValue): i32 {
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, val);
    return n;
}

fn extGetFloat64(ctx: *JSContext, val: JSValue): f64 {
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, val) < 0) {
        extClearExc(ctx);
        return 0.0;
    }
    return f;
}

fn extIsFinite(x: f64): bool {
    return !std.math.isNan(x) && !std.math.isInf(x);
}

fn extParseFloatPrefix(s: []const u8): f64 {
    let start: usize = 0;
    while (start < s.len && (s[start] == ' ' || s[start] == '\t' || s[start] == '\n' || s[start] == '\r')) : (start += 1) {}
    if (start >= s.len) return 0.0;
    let end = start;
    if (s[end] == '+' || s[end] == '-') end += 1;
    let has_digit = false;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) {
        has_digit = true;
    }
    if (end < s.len && s[end] == '.') {
        end += 1;
        while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return 0.0;
    if (end < s.len && (s[end] == 'e' || s[end] == 'E')) {
        let exp_end = end + 1;
        if (exp_end < s.len && (s[exp_end] == '+' || s[exp_end] == '-')) exp_end += 1;
        let exp_digits = false;
        while (exp_end < s.len && s[exp_end] >= '0' && s[exp_end] <= '9') : (exp_end += 1) {
            exp_digits = true;
        }
        if (exp_digits) end = exp_end;
    }
    return std.fmt.parseFloat(f64, s[start..end]) catch 0.0;
}

fn extToStringVal(ctx: *JSContext, val: JSValue): JSValue {
    if (val.tag == JS_TAG_STRING) return JS_DupValue(ctx, val);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        extClearExc(ctx);
        return jsNewString(ctx, "");
    }
    defer JS_FreeCString(ctx, ptr);
    return jsNewString(ctx, unsafe { ptr.?[0..len] });
}

fn extGetPropStringLen(ctx: *JSContext, obj: JSValue, prop: [*c]const u8, buf: []u8): usize {
    if (obj.tag != JS_TAG_OBJECT) return 0;
    const val = JS_GetPropertyStr(ctx, obj, prop);
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val) || jsIsNull(val) || jsIsException(val)) {
        if (jsIsException(val)) extClearExc(ctx);
        return 0;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        extClearExc(ctx);
        return 0;
    }
    defer JS_FreeCString(ctx, ptr);
    const n = @min(len, buf.len);
    const src = unsafe { ptr.?[0..n] };
    std.mem.copyForwards(u8, buf[0..n], src);
    return n;
}

fn extGetPropStringAlloc(ctx: *JSContext, obj: JSValue, prop: [*c]const u8, buf: []u8): []const u8 {
    if (obj.tag != JS_TAG_OBJECT) return "";
    const val = JS_GetPropertyStr(ctx, obj, prop);
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val) || jsIsNull(val) || jsIsException(val)) {
        if (jsIsException(val)) extClearExc(ctx);
        return "";
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        extClearExc(ctx);
        return "";
    }
    defer JS_FreeCString(ctx, ptr);
    const n = @min(len, buf.len);
    const src = unsafe { ptr.?[0..n] };
    std.mem.copyForwards(u8, buf[0..n], src);
    return buf[0..n];
}

fn extCallMethod0(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const fn_val = JS_GetPropertyStr(ctx, obj, method_name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) {
        if (jsIsException(fn_val)) extClearExc(ctx);
        return jsUndefined();
    }
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, fn_val, obj, 0, @ptrCast(&dummy[0])) };
}

fn extCallMethod1(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8, a0: JSValue): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const fn_val = JS_GetPropertyStr(ctx, obj, method_name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) {
        if (jsIsException(fn_val)) extClearExc(ctx);
        return jsUndefined();
    }
    let argv: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_val, obj, 1, @ptrCast(&argv[0])) };
}

fn extCallMethod2(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8, a0: JSValue, a1: JSValue): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const fn_val = JS_GetPropertyStr(ctx, obj, method_name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) {
        if (jsIsException(fn_val)) extClearExc(ctx);
        return jsUndefined();
    }
    let argv: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_val, obj, 2, @ptrCast(&argv[0])) };
}

fn extCallGlobal1(ctx: *JSContext, fn_name: [*c]const u8, a0: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, fn_name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) {
        if (jsIsException(fn_val)) extClearExc(ctx);
        return jsUndefined();
    }
    let argv: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_val, global, 1, @ptrCast(&argv[0])) };
}

fn extCallGlobal2(ctx: *JSContext, fn_name: [*c]const u8, a0: JSValue, a1: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, fn_name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) {
        if (jsIsException(fn_val)) extClearExc(ctx);
        return jsUndefined();
    }
    let argv: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_val, global, 2, @ptrCast(&argv[0])) };
}

fn extAsciiLowerBuf(src: []const u8, dst: []u8): []const u8 {
    const n = @min(src.len, dst.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const ch = src[i];
        dst[i] = if (ch >= 'A' && ch <= 'Z') ch + 32 else ch;
    }
    return dst[0..n];
}

fn extAsciiUpperBuf(src: []const u8, dst: []u8): []const u8 {
    const n = @min(src.len, dst.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const ch = src[i];
        dst[i] = if (ch >= 'a' && ch <= 'z') ch - 32 else ch;
    }
    return dst[0..n];
}

fn extAsciiEqIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        const ca = if (a[i] >= 'A' && a[i] <= 'Z') a[i] + 32 else a[i];
        const cb = if (b[i] >= 'A' && b[i] <= 'Z') b[i] + 32 else b[i];
        if (ca != cb) return false;
    }
    return true;
}

fn extAsciiTrim(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && (s[start] == ' ' || s[start] == '\t' || s[start] == '\n' || s[start] == '\r' || s[start] == 0x0b || s[start] == 0x0c)) : (start += 1) {}
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\n' || s[end - 1] == '\r' || s[end - 1] == 0x0b || s[end - 1] == 0x0c)) : (end -= 1) {}
    return s[start..end];
}

fn extIndexOfChar(s: []const u8, ch: u8): usize? {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == ch) return i;
    }
    return null;
}

fn extContainsAsciiIgnoreCase(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    const lim = hay.len - needle.len;
    while (i <= lim) : (i += 1) {
        if (extAsciiEqIgnoreCase(hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn extFormatAccessorName(buf: *[128]u8, prefix: []const u8, prop_name: [*c]const u8): [*c]const u8 {
    const plen = std.mem.len(prop_name);
    if (prefix.len + plen >= 128) return prop_name;
    let i: usize = 0;
    while (i < prefix.len) : (i += 1) {
        buf[i] = prefix[i];
    }
    let j: usize = 0;
    unsafe {
        while (j < plen) : (j += 1) {
            buf[prefix.len + j] = prop_name[j];
        }
    }
    buf[prefix.len + plen] = 0;
    return unsafe { @ptrCast(&buf[0]) };
}

fn extDefineGetter(
    ctx: *JSContext,
    obj: JSValue,
    prop_name: [*c]const u8,
    getter_fn: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    flags: i32,
) {
    const atom = JS_NewAtom(ctx, prop_name);
    defer JS_FreeAtom(ctx, atom);
    let name_buf: [128]u8 = undefined;
    const gname = extFormatAccessorName(&name_buf, "get ", prop_name);
    const g = JS_NewCFunction2(ctx, getter_fn, gname, 0, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g, jsUndefined(), flags | JS_PROP_ENUMERABLE);
}

fn extDefineGetterSetter(
    ctx: *JSContext,
    obj: JSValue,
    prop_name: [*c]const u8,
    getter_fn: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    setter_fn: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    flags: i32,
) {
    const atom = JS_NewAtom(ctx, prop_name);
    defer JS_FreeAtom(ctx, atom);
    let gbuf: [128]u8 = undefined;
    let sbuf: [128]u8 = undefined;
    const gname = extFormatAccessorName(&gbuf, "get ", prop_name);
    const sname = extFormatAccessorName(&sbuf, "set ", prop_name);
    const g = JS_NewCFunction2(ctx, getter_fn, gname, 0, JS_CFUNC_generic, 0);
    const s = JS_NewCFunction2(ctx, setter_fn, sname, 1, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g, s, flags | JS_PROP_ENUMERABLE);
}

fn extGetPropDesc(ctx: *JSContext, st: *ElementExtState, obj: JSValue, prop_name: [*c]const u8): JSValue {
    if (!JS_IsFunction(ctx, st.obj_get_own_prop_desc) || obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const pname = JS_NewStringLen(ctx, prop_name, std.mem.len(prop_name));
    defer JS_FreeValue(ctx, pname);
    let argv: [2]JSValue = [obj, pname];
    const desc = unsafe { JS_Call(ctx, st.obj_get_own_prop_desc, jsUndefined(), 2, @ptrCast(&argv[0])) };
    if (jsIsException(desc)) {
        extClearExc(ctx);
        return jsUndefined();
    }
    return desc;
}

fn extHasOwnProp(ctx: *JSContext, st: *ElementExtState, obj: JSValue, prop_name: [*c]const u8): bool {
    if (!JS_IsFunction(ctx, st.obj_has_own) || obj.tag != JS_TAG_OBJECT) return false;
    const pname = JS_NewStringLen(ctx, prop_name, std.mem.len(prop_name));
    defer JS_FreeValue(ctx, pname);
    let argv: [2]JSValue = [obj, pname];
    const res = unsafe { JS_Call(ctx, st.obj_has_own, jsUndefined(), 2, @ptrCast(&argv[0])) };
    if (jsIsException(res)) {
        extClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn extRequireElementBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT) return false;
    const st = getExtState(ctx) orelse return false;
    if (extIsSameObj(this_val, st.proto)) return false;
    if (extHasOwnProp(ctx, st, this_val, "constructor")) return false;
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        extClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    const nt = extGetInt32(ctx, nt_v);
    JS_FreeValue(ctx, nt_v);
    return nt == 1;
}

fn extRequireParentNodeBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT) return false;
    const st = getExtState(ctx) orelse return false;
    if (extIsSameObj(this_val, st.proto)) return false;
    if (extHasOwnProp(ctx, st, this_val, "constructor")) return false;
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        extClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    const nt = extGetInt32(ctx, nt_v);
    JS_FreeValue(ctx, nt_v);
    return nt == 1 || nt == 9 || nt == 11;
}

fn extRequireChildNodeBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT) return false;
    const st = getExtState(ctx) orelse return false;
    if (extIsSameObj(this_val, st.proto)) return false;
    if (extHasOwnProp(ctx, st, this_val, "constructor")) return false;
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        extClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    const nt = extGetInt32(ctx, nt_v);
    JS_FreeValue(ctx, nt_v);
    return nt == 1 || nt == 3 || nt == 4 || nt == 7 || nt == 8 || nt == 10;
}

fn extGetDoc(ctx: *JSContext, el: JSValue): JSValue {
    const od = JS_GetPropertyStr(ctx, el, "ownerDocument");
    if (od.tag == JS_TAG_OBJECT) return od;
    JS_FreeValue(ctx, od);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    if (doc.tag == JS_TAG_OBJECT) return doc;
    JS_FreeValue(ctx, doc);
    return jsNull();
}

fn extGetElementLowerTagLen(ctx: *JSContext, el: JSValue, buf: []u8): usize {
    let raw_buf: [128]u8 = [0; 128];
    const rlen = extGetPropStringLen(ctx, el, "localName", raw_buf[0..]);
    if (rlen > 0) {
        return extAsciiLowerBuf(raw_buf[0..rlen], buf).len;
    }
    let raw_buf2: [128]u8 = [0; 128];
    const rlen2 = extGetPropStringLen(ctx, el, "tagName", raw_buf2[0..]);
    return extAsciiLowerBuf(raw_buf2[0..rlen2], buf).len;
}

fn extGetElementLowerTag(ctx: *JSContext, el: JSValue, buf: []u8): []const u8 {
    let raw_buf: [128]u8 = [0; 128];
    const raw = extGetPropStringAlloc(ctx, el, "localName", raw_buf[0..]);
    if (raw.len > 0) {
        return extAsciiLowerBuf(raw, buf);
    }
    let raw_buf2: [128]u8 = [0; 128];
    const raw2 = extGetPropStringAlloc(ctx, el, "tagName", raw_buf2[0..]);
    return extAsciiLowerBuf(raw2, buf);
}

// ============================================================================
// Core Predicate Helpers: isHtmlElement, isElementCanBeDisabled, isHtmlDocNode
// ============================================================================

fn extIsHtmlElement(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT) return true;
    const ns_prop = JS_GetPropertyStr(ctx, el, "_namespaceURI");
    if (!jsIsUndefined(ns_prop)) {
        defer JS_FreeValue(ctx, ns_prop);
        if (jsIsNull(ns_prop)) return true;
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, ns_prop, 0);
        if (ptr != null) {
            defer JS_FreeCString(ctx, ptr);
            return std.mem.eql(u8, unsafe { ptr.?[0..len] }, "http://www.w3.org/1999/xhtml");
        }
        extClearExc(ctx);
        return false;
    }
    JS_FreeValue(ctx, ns_prop);

    let curr = JS_DupValue(ctx, el);
    let depth: usize = 0;
    while (curr.tag == JS_TAG_OBJECT && depth < 512) : (depth += 1) {
        const c_ns = JS_GetPropertyStr(ctx, curr, "_namespaceURI");
        if (!jsIsUndefined(c_ns)) {
            defer JS_FreeValue(ctx, c_ns);
            JS_FreeValue(ctx, curr);
            if (jsIsNull(c_ns)) return true;
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, c_ns, 0);
            if (ptr != null) {
                defer JS_FreeCString(ctx, ptr);
                return std.mem.eql(u8, unsafe { ptr.?[0..len] }, "http://www.w3.org/1999/xhtml");
            }
            extClearExc(ctx);
            return false;
        }
        JS_FreeValue(ctx, c_ns);

        let tbuf: [64]u8 = [0; 64];
        const tag = extGetElementLowerTag(ctx, curr, tbuf[0..]);
        if (std.mem.eql(u8, tag, "svg") || std.mem.eql(u8, tag, "math")) {
            JS_FreeValue(ctx, curr);
            return false;
        }
        let next = JS_GetPropertyStr(ctx, curr, "parentElement");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, curr, "parentNode");
        }
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    return true;
}

fn extIsElementCanBeDisabled(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT) return false;
    const nt = JS_GetPropertyStr(ctx, el, "nodeType");
    const nt_val = extGetInt32(ctx, nt);
    JS_FreeValue(ctx, nt);
    if (nt_val != 1) return false;

    let tbuf: [64]u8 = [0; 64];
    const tag = extGetElementLowerTag(ctx, el, tbuf[0..]);
    if (std.mem.eql(u8, tag, "button") ||
        std.mem.eql(u8, tag, "input") ||
        std.mem.eql(u8, tag, "select") ||
        std.mem.eql(u8, tag, "textarea") ||
        std.mem.eql(u8, tag, "fieldset") ||
        std.mem.eql(u8, tag, "optgroup") ||
        std.mem.eql(u8, tag, "option")) return true;
    if (std.mem.indexOfScalar(u8, tag, '-') != null) {
        const fv = JS_GetPropertyStr(ctx, el, "_capsurf_is_face");
        const is_face = JS_ToBool(ctx, fv) > 0;
        JS_FreeValue(ctx, fv);
        if (is_face) return true;
        const fi = JS_GetPropertyStr(ctx, el, "_capsurf_form_internals");
        const has_fi = fi.tag == JS_TAG_OBJECT;
        JS_FreeValue(ctx, fi);
        return has_fi;
    }
    return false;
}

@c fn qjs_is_element_can_be_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    return jsBool(extIsElementCanBeDisabled(ctx, unsafe { argv[0] }));
}

fn extIsHtmlDocNode(ctx: *JSContext, doc: JSValue): bool {
    if (doc.tag != JS_TAG_OBJECT) return true;
    const ct2 = JS_GetPropertyStr(ctx, doc, "_contentType");
    if (!jsIsUndefined(ct2)) {
        defer JS_FreeValue(ctx, ct2);
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, ct2, 0);
        if (ptr != null) {
            defer JS_FreeCString(ctx, ptr);
            const ct_s = unsafe { ptr.?[0..len] };
            if (std.mem.eql(u8, ct_s, "application/xhtml+xml") || std.mem.eql(u8, ct_s, "application/xml") || std.mem.eql(u8, ct_s, "text/xml")) {
                return false;
            }
            if (std.mem.eql(u8, ct_s, "text/html")) {
                const is_html = JS_GetPropertyStr(ctx, doc, "_isHtml");
                if (!jsIsUndefined(is_html)) {
                    const res = extIsTruthy(ctx, is_html);
                    JS_FreeValue(ctx, is_html);
                    return res;
                }
                JS_FreeValue(ctx, is_html);
                return true;
            }
            return false;
        }
        extClearExc(ctx);
        return false;
    }
    JS_FreeValue(ctx, ct2);

    const ct = JS_GetPropertyStr(ctx, doc, "contentType");
    if (!jsIsUndefined(ct)) {
        defer JS_FreeValue(ctx, ct);
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, ct, 0);
        if (ptr != null) {
            defer JS_FreeCString(ctx, ptr);
            const ct_s = unsafe { ptr.?[0..len] };
            if (std.mem.eql(u8, ct_s, "application/xhtml+xml") || std.mem.eql(u8, ct_s, "application/xml") || std.mem.eql(u8, ct_s, "text/xml")) {
                return false;
            }
            if (std.mem.eql(u8, ct_s, "text/html")) {
                const is_html = JS_GetPropertyStr(ctx, doc, "_isHtml");
                if (!jsIsUndefined(is_html)) {
                    const res = extIsTruthy(ctx, is_html);
                    JS_FreeValue(ctx, is_html);
                    return res;
                }
                JS_FreeValue(ctx, is_html);
                return true;
            }
            return false;
        }
        extClearExc(ctx);
        return false;
    }
    JS_FreeValue(ctx, ct);

    const is_html = JS_GetPropertyStr(ctx, doc, "_isHtml");
    if (!jsIsUndefined(is_html)) {
        const res = extIsTruthy(ctx, is_html);
        JS_FreeValue(ctx, is_html);
        return res;
    }
    JS_FreeValue(ctx, is_html);
    return true;
}

// ============================================================================
// tagName, nodeName, localName, prefix, namespaceURI, data
// ============================================================================

fn extGetRawTagQname(ctx: *JSContext, st: *ElementExtState, obj: JSValue, orig_get: JSValue): JSValue {
    const qn = JS_GetProperty(ctx, obj, st.atom_qname);
    if (!jsIsUndefined(qn)) {
        const s = extToStringVal(ctx, qn);
        JS_FreeValue(ctx, qn);
        return s;
    }
    JS_FreeValue(ctx, qn);

    const lno = JS_GetProperty(ctx, obj, st.atom_local_name_override);
    if (!jsIsUndefined(lno)) {
        const lno_s = extToStringVal(ctx, lno);
        JS_FreeValue(ctx, lno);
        const pfx = JS_GetProperty(ctx, obj, st.atom_prefix);
        if (extIsTruthy(ctx, pfx)) {
            let p_len: usize = 0;
            let l_len: usize = 0;
            const p_ptr = JS_ToCStringLen2(ctx, &p_len, pfx, 0);
            const l_ptr = JS_ToCStringLen2(ctx, &l_len, lno_s, 0);
            JS_FreeValue(ctx, pfx);
            JS_FreeValue(ctx, lno_s);
            if (p_ptr != null && l_ptr != null) {
                defer JS_FreeCString(ctx, p_ptr);
                defer JS_FreeCString(ctx, l_ptr);
                let out = OwnedBytes.init(std.heap.c_allocator);
                * = out.appendSlice(unsafe { p_ptr.?[0..p_len] }) catch {};
                * = out.appendByte(':') catch {};
                * = out.appendSlice(unsafe { l_ptr.?[0..l_len] }) catch {};
                return jsNewString(ctx, out.asSlice());
            }
            if (p_ptr != null) JS_FreeCString(ctx, p_ptr);
            if (l_ptr != null) JS_FreeCString(ctx, l_ptr);
            return jsNewString(ctx, "");
        }
        JS_FreeValue(ctx, pfx);
        return lno_s;
    }
    JS_FreeValue(ctx, lno);

    const tno = JS_GetProperty(ctx, obj, st.atom_tag_name_override);
    if (!jsIsUndefined(tno)) {
        const s = extToStringVal(ctx, tno);
        JS_FreeValue(ctx, tno);
        return s;
    }
    JS_FreeValue(ctx, tno);

    if (extHasOwnProp(ctx, st, obj, "tagName")) {
        const own_tn = JS_GetProperty(ctx, obj, st.atom_tag_name);
        const s = extToStringVal(ctx, own_tn);
        JS_FreeValue(ctx, own_tn);
        return s;
    }

    if (JS_IsFunction(ctx, orig_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_Call(ctx, orig_get, obj, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) {
            extClearExc(ctx);
            return jsNewString(ctx, "");
        }
        return res;
    }
    return jsNewString(ctx, "");
}

@c fn qjs_element_get_tag_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getExtState(ctx) orelse return jsNewString(ctx, "");
    let qname_val = jsUndefined();
    const qn = JS_GetProperty(ctx, this_val, st.atom_qname);
    if (!jsIsUndefined(qn)) {
        qname_val = extToStringVal(ctx, qn);
        JS_FreeValue(ctx, qn);
    } else {
        JS_FreeValue(ctx, qn);
        const lno = JS_GetProperty(ctx, this_val, st.atom_local_name_override);
        if (!jsIsUndefined(lno)) {
            const lno_s = extToStringVal(ctx, lno);
            JS_FreeValue(ctx, lno);
            const pfx = JS_GetProperty(ctx, this_val, st.atom_prefix);
            if (extIsTruthy(ctx, pfx)) {
                let p_len: usize = 0;
                let l_len: usize = 0;
                const p_ptr = JS_ToCStringLen2(ctx, &p_len, pfx, 0);
                const l_ptr = JS_ToCStringLen2(ctx, &l_len, lno_s, 0);
                JS_FreeValue(ctx, pfx);
                JS_FreeValue(ctx, lno_s);
                if (p_ptr != null && l_ptr != null) {
                    let out = OwnedBytes.init(std.heap.c_allocator);
                    * = out.appendSlice(unsafe { p_ptr.?[0..p_len] }) catch {};
                    * = out.appendByte(':') catch {};
                    * = out.appendSlice(unsafe { l_ptr.?[0..l_len] }) catch {};
                    JS_FreeCString(ctx, p_ptr);
                    JS_FreeCString(ctx, l_ptr);
                    qname_val = jsNewString(ctx, out.asSlice());
                } else {
                    if (p_ptr != null) JS_FreeCString(ctx, p_ptr);
                    if (l_ptr != null) JS_FreeCString(ctx, l_ptr);
                    qname_val = jsNewString(ctx, "");
                }
            } else {
                JS_FreeValue(ctx, pfx);
                qname_val = lno_s;
            }
        } else {
            JS_FreeValue(ctx, lno);
            const tno = JS_GetProperty(ctx, this_val, st.atom_tag_name_override);
            if (!jsIsUndefined(tno)) {
                qname_val = extToStringVal(ctx, tno);
                JS_FreeValue(ctx, tno);
            } else {
                JS_FreeValue(ctx, tno);
                if (JS_IsFunction(ctx, st.orig_tag_name_get)) {
                    let dummy: [1]JSValue = [jsUndefined()];
                    qname_val = unsafe { JS_Call(ctx, st.orig_tag_name_get, this_val, 0, @ptrCast(&dummy[0])) };
                    if (jsIsException(qname_val)) {
                        extClearExc(ctx);
                        qname_val = jsNewString(ctx, "");
                    }
                } else {
                    qname_val = jsNewString(ctx, "");
                }
            }
        }
    }

    if (!extIsTruthy(ctx, qname_val)) {
        JS_FreeValue(ctx, qname_val);
        return jsNewString(ctx, "");
    }

    let ns = JS_GetProperty(ctx, this_val, st.atom_namespace_uri);
    if (jsIsUndefined(ns)) {
        JS_FreeValue(ctx, ns);
        ns = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
    }
    defer JS_FreeValue(ctx, ns);

    let ns_len: usize = 0;
    const ns_ptr = if (ns.tag == JS_TAG_STRING) JS_ToCStringLen2(ctx, &ns_len, ns, 0) else null;
    const is_xhtml = if (ns_ptr != null) std.mem.eql(u8, unsafe { ns_ptr.?[0..ns_len] }, "http://www.w3.org/1999/xhtml") else false;
    if (ns_ptr != null) JS_FreeCString(ctx, ns_ptr);

    if (is_xhtml) {
        let od = JS_GetPropertyStr(ctx, this_val, "_ownerDocument");
        if (od.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, od);
            od = JS_GetProperty(ctx, this_val, st.atom_owner_document);
        }
        const html_doc = extIsHtmlDocNode(ctx, od);
        JS_FreeValue(ctx, od);

        let qlen: usize = 0;
        const qptr = JS_ToCStringLen2(ctx, &qlen, qname_val, 0);
        if (qptr != null) {
            defer JS_FreeCString(ctx, qptr);
            const qslice = unsafe { qptr.?[0..qlen] };
            if (html_doc) {
                let buf: [256]u8 = [0; 256];
                if (qlen <= buf.len) {
                    JS_FreeValue(ctx, qname_val);
                    return jsNewString(ctx, extAsciiUpperBuf(qslice, buf[0..]));
                }
                let upper_owned = OwnedBytes.init(std.heap.c_allocator);
                upper_owned.reserve(qlen) catch return qname_val;
                let upper = upper_owned.buf[0..qlen];
                JS_FreeValue(ctx, qname_val);
                return jsNewString(ctx, extAsciiUpperBuf(qslice, upper));
            } else {
                const qn2 = JS_GetProperty(ctx, this_val, st.atom_qname);
                const lno2 = JS_GetProperty(ctx, this_val, st.atom_local_name_override);
                const tno2 = JS_GetProperty(ctx, this_val, st.atom_tag_name_override);
                const no_overrides = jsIsUndefined(qn2) && jsIsUndefined(lno2) && jsIsUndefined(tno2);
                JS_FreeValue(ctx, qn2);
                JS_FreeValue(ctx, lno2);
                JS_FreeValue(ctx, tno2);
                if (no_overrides) {
                    let buf: [256]u8 = [0; 256];
                    if (qlen <= buf.len) {
                        JS_FreeValue(ctx, qname_val);
                        return jsNewString(ctx, extAsciiLowerBuf(qslice, buf[0..]));
                    }
                    let lower_owned = OwnedBytes.init(std.heap.c_allocator);
                    lower_owned.reserve(qlen) catch return qname_val;
                    let lower = lower_owned.buf[0..qlen];
                    JS_FreeValue(ctx, qname_val);
                    return jsNewString(ctx, extAsciiLowerBuf(qslice, lower));
                }
            }
        }
    }
    return qname_val;
}

@c fn qjs_element_get_node_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const tn = JS_GetPropertyStr(ctx, this_val, "tagName");
    if (extIsTruthy(ctx, tn)) return tn;
    JS_FreeValue(ctx, tn);
    return jsNewString(ctx, "");
}

@c fn qjs_element_get_local_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st_opt = getExtState(ctx);
    const lno = if (st := st_opt) JS_GetProperty(ctx, this_val, st.atom_local_name_override) else JS_GetPropertyStr(ctx, this_val, "_localNameOverride");
    if (!jsIsUndefined(lno)) return lno;
    JS_FreeValue(ctx, lno);

    const tag_val = JS_GetPropertyStr(ctx, this_val, "tagName");
    defer JS_FreeValue(ctx, tag_val);
    let tlen: usize = 0;
    const tptr = if (extIsTruthy(ctx, tag_val)) JS_ToCStringLen2(ctx, &tlen, tag_val, 0) else null;
    if (tptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(ctx, tptr);
    const tslice = unsafe { tptr.?[0..tlen] };

    let ns = if (st := st_opt) JS_GetProperty(ctx, this_val, st.atom_namespace_uri) else JS_GetPropertyStr(ctx, this_val, "_namespaceURI");
    if (jsIsUndefined(ns)) {
        JS_FreeValue(ctx, ns);
        ns = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
    }
    defer JS_FreeValue(ctx, ns);
    if (extIsTruthy(ctx, ns)) {
        let nlen: usize = 0;
        const nptr = JS_ToCStringLen2(ctx, &nlen, ns, 0);
        if (nptr != null) {
            defer JS_FreeCString(ctx, nptr);
            if (!std.mem.eql(u8, unsafe { nptr.?[0..nlen] }, "http://www.w3.org/1999/xhtml")) {
                if (colon := extIndexOfChar(tslice, ':')) {
                    return jsNewString(ctx, tslice[colon + 1 ..]);
                }
                return jsNewString(ctx, tslice);
            }
        }
    }

    let buf: [256]u8 = [0; 256];
    if (tlen <= buf.len) {
        return jsNewString(ctx, extAsciiLowerBuf(tslice, buf[0..]));
    }
    let lower_owned = OwnedBytes.init(std.heap.c_allocator);
    lower_owned.reserve(tlen) catch return jsNewString(ctx, tslice);
    let lower = lower_owned.buf[0..tlen];
    return jsNewString(ctx, extAsciiLowerBuf(tslice, lower));
}

@c fn qjs_element_get_prefix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const pfx = JS_GetPropertyStr(ctx, this_val, "_prefix");
    if (!jsIsUndefined(pfx)) return pfx;
    JS_FreeValue(ctx, pfx);

    const tag_val = JS_GetPropertyStr(ctx, this_val, "tagName");
    defer JS_FreeValue(ctx, tag_val);
    let tlen: usize = 0;
    const tptr = if (extIsTruthy(ctx, tag_val)) JS_ToCStringLen2(ctx, &tlen, tag_val, 0) else null;
    if (tptr == null) return jsNull();
    defer JS_FreeCString(ctx, tptr);
    const tslice = unsafe { tptr.?[0..tlen] };
    if (colon := extIndexOfChar(tslice, ':')) {
        return jsNewString(ctx, tslice[0..colon]);
    }
    return jsNull();
}

@c fn qjs_element_get_custom_element_registry(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const has_cer = JS_GetPropertyStr(ctx, this_val, "_hasCustomElementRegistry");
    if (jsIsException(has_cer)) return has_cer;
    const has_explicit = JS_ToBool(ctx, has_cer) > 0;
    JS_FreeValue(ctx, has_cer);
    if (has_explicit) {
        const reg = JS_GetPropertyStr(ctx, this_val, "_customElementRegistry");
        if (jsIsException(reg)) return reg;
        if (jsIsUndefined(reg)) {
            JS_FreeValue(ctx, reg);
            return jsNull();
        }
        return reg;
    }
    const root = extCallMethod0(ctx, this_val, "getRootNode");
    if (jsIsException(root)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        if (root.tag == JS_TAG_OBJECT) {
            const sr_has_cer = JS_GetPropertyStr(ctx, root, "_hasCustomElementRegistry");
            if (jsIsException(sr_has_cer)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                const sr_has_explicit = JS_ToBool(ctx, sr_has_cer) > 0;
                JS_FreeValue(ctx, sr_has_cer);
                if (sr_has_explicit) {
                    const sr_reg = JS_GetPropertyStr(ctx, root, "_customElementRegistry");
                    JS_FreeValue(ctx, root);
                    if (jsIsException(sr_reg)) return sr_reg;
                    if (jsIsUndefined(sr_reg)) {
                        JS_FreeValue(ctx, sr_reg);
                        return jsNull();
                    }
                    return sr_reg;
                }
            }
        }
        JS_FreeValue(ctx, root);
    }
    const doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (jsIsException(doc)) return doc;
    if (doc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, doc);
        return jsNull();
    }
    const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
    JS_FreeValue(ctx, doc);
    if (jsIsException(dv)) return dv;
    if (dv.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, dv);
        return jsNull();
    }
    const ce = JS_GetPropertyStr(ctx, dv, "customElements");
    JS_FreeValue(ctx, dv);
    if (jsIsException(ce)) return ce;
    if (jsIsUndefined(ce) || jsIsNull(ce)) {
        JS_FreeValue(ctx, ce);
        return jsNull();
    }
    return ce;
}

@c fn qjs_element_get_namespace_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getExtState(ctx) orelse {
        const ns_fb = JS_GetPropertyStr(ctx, this_val, "_namespaceURI");
        if (!jsIsUndefined(ns_fb)) return ns_fb;
        JS_FreeValue(ctx, ns_fb);
        return jsNewString(ctx, "http://www.w3.org/1999/xhtml");
    };
    const ns_prop = JS_GetProperty(ctx, this_val, st.atom_namespace_uri);
    if (!jsIsUndefined(ns_prop)) return ns_prop;
    JS_FreeValue(ctx, ns_prop);

    let doc = JS_GetPropertyStr(ctx, this_val, "_ownerDocument");
    if (doc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, doc);
        doc = JS_GetProperty(ctx, this_val, st.atom_owner_document);
    }
    if (doc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, doc);
        const global = JS_GetGlobalObject(ctx);
        doc = JS_GetPropertyStr(ctx, global, "document");
        JS_FreeValue(ctx, global);
        if (doc.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, doc);
            doc = jsNull();
        }
    }
    defer JS_FreeValue(ctx, doc);
    let is_html_doc = true;
    if (doc.tag == JS_TAG_OBJECT) {
        let ct = JS_GetPropertyStr(ctx, doc, "_contentType");
        if (jsIsUndefined(ct)) {
            JS_FreeValue(ctx, ct);
            ct = JS_GetProperty(ctx, doc, st.atom_content_type);
        }
        if (extIsTruthy(ctx, ct)) {
            let clen: usize = 0;
            const cptr = JS_ToCStringLen2(ctx, &clen, ct, 0);
            if (cptr != null) {
                is_html_doc = std.mem.eql(u8, unsafe { cptr.?[0..clen] }, "text/html");
                JS_FreeCString(ctx, cptr);
            }
        }
        JS_FreeValue(ctx, ct);
    }

    let ga = jsUndefined();
    if (!is_html_doc) {
        if (JS_IsFunction(ctx, st.internal_get_attribute)) {
            ga = JS_DupValue(ctx, st.internal_get_attribute);
        } else {
            const p_ga = JS_GetPropertyStr(ctx, st.proto, "getAttribute");
            if (JS_IsFunction(ctx, p_ga)) {
                ga = p_ga;
            } else {
                JS_FreeValue(ctx, p_ga);
                ga = JS_GetPropertyStr(ctx, this_val, "getAttribute");
            }
        }
    }
    defer JS_FreeValue(ctx, ga);

    const self_qn_val = extGetRawTagQname(ctx, st, this_val, st.orig_tag_name_get);
    defer JS_FreeValue(ctx, self_qn_val);
    let sq_len: usize = 0;
    const sq_ptr = JS_ToCStringLen2(ctx, &sq_len, self_qn_val, 0);
    let pfx_buf: [128]u8 = [0; 128];
    let self_pfx: []const u8 = "";
    if (sq_ptr != null) {
        const sq = unsafe { sq_ptr.?[0..sq_len] };
        if (colon := extIndexOfChar(sq, ':')) {
            if (colon > 0 && colon <= pfx_buf.len) {
                std.mem.copyForwards(u8, pfx_buf[0..colon], sq[0..colon]);
                self_pfx = pfx_buf[0..colon];
            }
        }
        JS_FreeCString(ctx, sq_ptr);
    }

    let curr = JS_DupValue(ctx, this_val);
    let depth: usize = 0;
    while (curr.tag == JS_TAG_OBJECT && depth < 512) : (depth += 1) {
        if (JS_IsFunction(ctx, ga)) {
            const curr_ga = JS_GetPropertyStr(ctx, curr, "getAttribute");
            const has_ga = JS_IsFunction(ctx, curr_ga);
            JS_FreeValue(ctx, curr_ga);
            if (has_ga) {
                let attr_name_buf: [140]u8 = [0; 140];
                let attr_name: []const u8 = "xmlns";
                if (self_pfx.len > 0 && self_pfx.len + 6 <= attr_name_buf.len) {
                    std.mem.copyForwards(u8, attr_name_buf[0..6], "xmlns:");
                    std.mem.copyForwards(u8, attr_name_buf[6 .. 6 + self_pfx.len], self_pfx);
                    attr_name = attr_name_buf[0 .. 6 + self_pfx.len];
                }
                const arg_s = jsNewString(ctx, attr_name);
                let argv1: [1]JSValue = [arg_s];
                const ns_res = unsafe { JS_Call(ctx, ga, curr, 1, @ptrCast(&argv1[0])) };
                JS_FreeValue(ctx, arg_s);
                if (!jsIsException(ns_res) && !jsIsNull(ns_res) && !jsIsUndefined(ns_res)) {
                    let rlen: usize = 0;
                    const rptr = JS_ToCStringLen2(ctx, &rlen, ns_res, 0);
                    if (rptr != null) {
                        JS_FreeCString(ctx, rptr);
                        if (rlen > 0) {
                            JS_FreeValue(ctx, curr);
                            return ns_res;
                        }
                    }
                }
                if (jsIsException(ns_res)) extClearExc(ctx);
                JS_FreeValue(ctx, ns_res);
            }
        }

        const raw_curr = extGetRawTagQname(ctx, st, curr, st.orig_tag_name_get);
        let rc_len: usize = 0;
        const rc_ptr = JS_ToCStringLen2(ctx, &rc_len, raw_curr, 0);
        let tbuf: [128]u8 = [0; 128];
        let tag: []const u8 = "";
        if (rc_ptr != null) {
            tag = extAsciiLowerBuf(unsafe { rc_ptr.?[0..rc_len] }, tbuf[0..]);
            JS_FreeCString(ctx, rc_ptr);
        }
        JS_FreeValue(ctx, raw_curr);

        if (!extIsSameObj(curr, this_val) && std.mem.eql(u8, tag, "foreignobject")) {
            JS_FreeValue(ctx, curr);
            curr = jsUndefined();
            break;
        }
        if (std.mem.eql(u8, tag, "svg")) {
            JS_FreeValue(ctx, curr);
            return jsNewString(ctx, "http://www.w3.org/2000/svg");
        }
        if (std.mem.eql(u8, tag, "math")) {
            JS_FreeValue(ctx, curr);
            return jsNewString(ctx, "http://www.w3.org/1998/Math/MathML");
        }

        let next = JS_GetProperty(ctx, curr, st.atom_parent_element);
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            if (is_html_doc) {
                JS_FreeValue(ctx, curr);
                curr = jsUndefined();
                break;
            }
            next = JS_GetProperty(ctx, curr, st.atom_parent_node);
        }
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    if (curr.tag == JS_TAG_OBJECT || !jsIsUndefined(curr)) JS_FreeValue(ctx, curr);

    if (is_html_doc) {
        return jsNewString(ctx, "http://www.w3.org/1999/xhtml");
    }
    return jsNull();
}

@c fn qjs_element_set_namespace_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    * = JS_SetPropertyStr(ctx, this_val, "_namespaceURI", JS_DupValue(ctx, v));
    return jsUndefined();
}

@c fn qjs_element_get_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    const nt = extGetInt32(ctx, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt == 3 || nt == 8) {
        const dv = JS_GetPropertyStr(ctx, this_val, "_data");
        if (!jsIsUndefined(dv)) return dv;
        JS_FreeValue(ctx, dv);
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const nat = JS_GetPropertyStr(ctx, global, "nativeElementGetTextContent");
        defer JS_FreeValue(ctx, nat);
        if (JS_IsFunction(ctx, nat)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, nat, this_val, 0, @ptrCast(&dummy[0])) };
            if (!jsIsException(r)) {
                if (extIsTruthy(ctx, r)) {
                    const s = extToStringVal(ctx, r);
                    JS_FreeValue(ctx, r);
                    return s;
                }
                JS_FreeValue(ctx, r);
                return jsNewString(ctx, "");
            }
            extClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
    }
    const tc = JS_GetPropertyStr(ctx, this_val, "textContent");
    defer JS_FreeValue(ctx, tc);
    if (extIsTruthy(ctx, tc)) return extToStringVal(ctx, tc);
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const str_val = if (jsIsNull(v)) jsNewString(ctx, "") else extToStringVal(ctx, v);
    defer JS_FreeValue(ctx, str_val);

    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    const nt = extGetInt32(ctx, nt_v);
    JS_FreeValue(ctx, nt_v);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (nt == 1) {
        const tn_v = JS_GetPropertyStr(ctx, this_val, "tagName");
        let is_object_el = false;
        if (tn_v.tag == JS_TAG_STRING) {
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tn_v, 0);
            if (tptr != null) {
                is_object_el = std.ascii.eqlIgnoreCase(unsafe { tptr.?[0..tlen] }, "object");
                JS_FreeCString(ctx, tptr);
            }
        }
        JS_FreeValue(ctx, tn_v);
        if (is_object_el) {
            const sa = JS_GetPropertyStr(ctx, this_val, "setAttribute");
            if (JS_IsFunction(ctx, sa)) {
                const key_v = jsNewString(ctx, "data");
                let sargs: [2]JSValue = [key_v, str_val];
                const sr = unsafe { JS_Call(ctx, sa, this_val, 2, @ptrCast(&sargs[0])) };
                JS_FreeValue(ctx, key_v);
                JS_FreeValue(ctx, sa);
                if (jsIsException(sr)) return sr;
                JS_FreeValue(ctx, sr);
                return jsUndefined();
            }
            JS_FreeValue(ctx, sa);
        }
    }

    if (nt == 3 || nt == 8) {
        let cur_len: i32 = 0;
        const dv = JS_GetPropertyStr(ctx, this_val, "_data");
        if (!jsIsUndefined(dv)) {
            const s = extToStringVal(ctx, dv);
            const len_v = JS_GetPropertyStr(ctx, s, "length");
            cur_len = extGetInt32(ctx, len_v);
            JS_FreeValue(ctx, len_v);
            JS_FreeValue(ctx, s);
        } else {
            const nat = JS_GetPropertyStr(ctx, global, "nativeElementGetTextContent");
            let tc_r = jsUndefined();
            if (JS_IsFunction(ctx, nat)) {
                let dummy: [1]JSValue = [jsUndefined()];
                tc_r = unsafe { JS_Call(ctx, nat, this_val, 0, @ptrCast(&dummy[0])) };
            } else {
                tc_r = JS_GetPropertyStr(ctx, this_val, "textContent");
            }
            if (!jsIsException(tc_r)) {
                if (extIsTruthy(ctx, tc_r)) {
                    const s = extToStringVal(ctx, tc_r);
                    const len_v = JS_GetPropertyStr(ctx, s, "length");
                    cur_len = extGetInt32(ctx, len_v);
                    JS_FreeValue(ctx, len_v);
                    JS_FreeValue(ctx, s);
                }
            } else {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, tc_r);
            JS_FreeValue(ctx, nat);
        }
        JS_FreeValue(ctx, dv);

        const rep = JS_GetPropertyStr(ctx, global, "characterDataReplaceData");
        defer JS_FreeValue(ctx, rep);
        if (JS_IsFunction(ctx, rep)) {
            let args: [4]JSValue = [this_val, jsInt(0), jsInt(cur_len), str_val];
            const res = unsafe { JS_Call(ctx, rep, global, 4, @ptrCast(&args[0])) };
            if (jsIsException(res)) extClearExc(ctx);
            JS_FreeValue(ctx, res);
        }
        return jsUndefined();
    }

    * = JS_SetPropertyStr(ctx, this_val, "textContent", JS_DupValue(ctx, str_val));
    const nm = JS_GetPropertyStr(ctx, global, "notifyMutation");
    const mr_factory = JS_GetPropertyStr(ctx, global, "__capsurf_createMutationRecord");
    defer JS_FreeValue(ctx, nm);
    defer JS_FreeValue(ctx, mr_factory);
    if (JS_IsFunction(ctx, nm) && JS_IsFunction(ctx, mr_factory)) {
        const kind = jsNewString(ctx, "characterData");
        let cargs: [2]JSValue = [kind, this_val];
        const rec = unsafe { JS_Call(ctx, mr_factory, global, 2, @ptrCast(&cargs[0])) };
        JS_FreeValue(ctx, kind);
        if (!jsIsException(rec)) {
            let margs: [1]JSValue = [rec];
            const mres = unsafe { JS_Call(ctx, nm, global, 1, @ptrCast(&margs[0])) };
            if (jsIsException(mres)) extClearExc(ctx);
            JS_FreeValue(ctx, mres);
        } else {
            extClearExc(ctx);
        }
        JS_FreeValue(ctx, rec);
    }
    return jsUndefined();
}

// ============================================================================
// append, prepend, replaceChildren, remove
// ============================================================================

fn extMakeArgArray(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    const arr = JS_NewArray(ctx);
    let i: i32 = 0;
    while (i < argc) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), JS_DupValue(ctx, unsafe { argv[@as(usize, @intCast(i))] }));
    }
    return arr;
}

fn extIsNode(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const nt = JS_GetPropertyStr(ctx, val, "nodeType");
    defer JS_FreeValue(ctx, nt);
    return nt.tag == JS_TAG_INT || nt.tag == JS_TAG_FLOAT64;
}

fn extResolveDoc(ctx: *JSContext, owner_doc: JSValue): JSValue {
    if (owner_doc.tag == JS_TAG_OBJECT) return JS_DupValue(ctx, owner_doc);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    if (doc.tag == JS_TAG_OBJECT) return doc;
    JS_FreeValue(ctx, doc);
    return jsNull();
}

fn extCreateTextNode(ctx: *JSContext, doc: JSValue, text_val: JSValue): JSValue {
    const str_val = extToStringVal(ctx, text_val);
    defer JS_FreeValue(ctx, str_val);

    if (doc.tag == JS_TAG_OBJECT) {
        const create_fn = JS_GetPropertyStr(ctx, doc, "createTextNode");
        defer JS_FreeValue(ctx, create_fn);
        if (JS_IsFunction(ctx, create_fn)) {
            let args: [1]JSValue = [str_val];
            return unsafe { JS_Call(ctx, create_fn, doc, 1, @ptrCast(&args[0])) };
        }
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const text_ctor = JS_GetPropertyStr(ctx, global, "Text");
    defer JS_FreeValue(ctx, text_ctor);
    if (JS_IsFunction(ctx, text_ctor)) {
        let args: [1]JSValue = [str_val];
        return unsafe { JS_CallConstructor(ctx, text_ctor, 1, @ptrCast(&args[0])) };
    }
    return jsUndefined();
}

fn extCreateDocumentFragment(ctx: *JSContext, doc: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (doc.tag == JS_TAG_OBJECT) {
        const native_cdf = JS_GetPropertyStr(ctx, global, "__capsurf_native_createDocumentFragment");
        defer JS_FreeValue(ctx, native_cdf);
        if (JS_IsFunction(ctx, native_cdf)) {
            let dummy: [1]JSValue = [jsUndefined()];
            return unsafe { JS_Call(ctx, native_cdf, doc, 0, @ptrCast(&dummy[0])) };
        }
        const create_fn = JS_GetPropertyStr(ctx, doc, "createDocumentFragment");
        defer JS_FreeValue(ctx, create_fn);
        if (JS_IsFunction(ctx, create_fn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            return unsafe { JS_Call(ctx, create_fn, doc, 0, @ptrCast(&dummy[0])) };
        }
    }
    const df_ctor = JS_GetPropertyStr(ctx, global, "DocumentFragment");
    defer JS_FreeValue(ctx, df_ctor);
    if (JS_IsFunction(ctx, df_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        return unsafe { JS_CallConstructor(ctx, df_ctor, 0, @ptrCast(&dummy[0])) };
    }
    return jsUndefined();
}

fn extConvertNodesToFragment(ctx: *JSContext, argc: i32, argv: [*]const JSValue!, owner_doc: JSValue): JSValue {
    const doc = extResolveDoc(ctx, owner_doc);
    defer JS_FreeValue(ctx, doc);
    if (argc == 1) {
        const n = unsafe { argv[0] };
        if (extIsNode(ctx, n)) return JS_DupValue(ctx, n);
        return extCreateTextNode(ctx, doc, n);
    }
    const frag = extCreateDocumentFragment(ctx, doc);
    if (jsIsException(frag) || frag.tag != JS_TAG_OBJECT) return frag;
    let i: i32 = 0;
    while (i < argc) : (i += 1) {
        const n = unsafe { argv[i] };
        const node = if (extIsNode(ctx, n)) JS_DupValue(ctx, n) else extCreateTextNode(ctx, doc, n);
        if (jsIsException(node)) {
            JS_FreeValue(ctx, frag);
            return node;
        }
        const res = extCallMethod1(ctx, frag, "appendChild", node);
        JS_FreeValue(ctx, node);
        if (jsIsException(res)) {
            JS_FreeValue(ctx, frag);
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return frag;
}

@c fn qjs_element_append(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireParentNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) return jsUndefined();
    const od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, od);
    const frag = extConvertNodesToFragment(ctx, argc, argv, od);
    if (jsIsException(frag)) return frag;
    defer JS_FreeValue(ctx, frag);
    const res = extCallMethod1(ctx, this_val, "appendChild", frag);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_element_prepend(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireParentNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) return jsUndefined();
    const od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, od);
    const frag = extConvertNodesToFragment(ctx, argc, argv, od);
    if (jsIsException(frag)) return frag;
    defer JS_FreeValue(ctx, frag);
    let fc = JS_GetPropertyStr(ctx, this_val, "firstChild");
    if (!extIsTruthy(ctx, fc)) {
        JS_FreeValue(ctx, fc);
        fc = jsNull();
    }
    defer JS_FreeValue(ctx, fc);
    const res = extCallMethod2(ctx, this_val, "insertBefore", frag, fc);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_element_replace_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireParentNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return replaceChildrenOnParent(ctx, this_val, argc, argv);
}

@c fn qjs_iframe_content_window_guard(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ic = JS_GetPropertyStr(ctx, this_val, "isConnected");
    const disc = JS_GetPropertyStr(ctx, this_val, "_capsurf_disconnected");
    const is_conn = extIsTruthy(ctx, ic);
    const is_disc = extIsTruthy(ctx, disc);
    JS_FreeValue(ctx, ic);
    JS_FreeValue(ctx, disc);
    if (!is_conn || is_disc) return jsNull();
    const atom = JS_NewAtom(ctx, "contentWindow");
    defer JS_FreeAtom(ctx, atom);
    * = JS_DefinePropertyValueStr(ctx, this_val, "contentWindow", jsUndefined(), JS_PROP_CONFIGURABLE);
    return JS_GetPropertyStr(ctx, this_val, "contentWindow");
}

@c fn qjs_element_remove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireChildNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let anchor_delta: f64 = 0.0;
    let prev_scroll_y: f64 = 0.0;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (global.tag == JS_TAG_OBJECT) {
        const sy_v = JS_GetPropertyStr(ctx, global, "scrollY");
        let sy = if (extIsTruthy(ctx, sy_v)) extGetFloat64(ctx, sy_v) else 0.0;
        JS_FreeValue(ctx, sy_v);
        if (sy <= 0.0) {
            const sy_raw_v = JS_GetPropertyStr(ctx, global, "_scrollY");
            sy = if (extIsTruthy(ctx, sy_raw_v)) extGetFloat64(ctx, sy_raw_v) else 0.0;
            JS_FreeValue(ctx, sy_raw_v);
        }
        if (extIsFinite(sy) && sy > 0.0) {
            const rect = extCallMethod0(ctx, this_val, "getBoundingClientRect");
            if (jsIsException(rect)) {
                extClearExc(ctx);
            } else if (rect.tag == JS_TAG_OBJECT) {
                const h_v = JS_GetPropertyStr(ctx, rect, "height");
                const b_v = JS_GetPropertyStr(ctx, rect, "bottom");
                const h = extGetFloat64(ctx, h_v);
                const b = extGetFloat64(ctx, b_v);
                JS_FreeValue(ctx, h_v);
                JS_FreeValue(ctx, b_v);
                if (extIsFinite(h) && extIsFinite(b) && h > 0.0 && b <= 0.0) {
                    anchor_delta = h;
                    prev_scroll_y = sy;
                }
            }
            JS_FreeValue(ctx, rect);
        }
    }
    * = JS_SetPropertyStr(ctx, this_val, "_capsurf_disconnected", jsBool(true));
    let tbuf: [64]u8 = [0; 64];
    let raw_buf: [64]u8 = [0; 64];
    const raw_tag = extGetPropStringAlloc(ctx, this_val, "tagName", raw_buf[0..]);
    const t = extAsciiLowerBuf(raw_tag, tbuf[0..]);
    if (std.mem.eql(u8, t, "iframe") || std.mem.eql(u8, t, "frame")) {
        extDefineGetter(ctx, this_val, "contentWindow", qjs_iframe_content_window_guard, JS_PROP_CONFIGURABLE);
    }
    let parent = JS_GetPropertyStr(ctx, this_val, "parentElement");
    if (!extIsTruthy(ctx, parent)) {
        JS_FreeValue(ctx, parent);
        parent = JS_GetPropertyStr(ctx, this_val, "parentNode");
    }
    defer JS_FreeValue(ctx, parent);
    let removed = false;
    if (parent.tag == JS_TAG_OBJECT) {
        const res = extCallMethod1(ctx, parent, "removeChild", this_val);
        if (jsIsException(res)) return res;
        JS_FreeValue(ctx, res);
        removed = true;
    }
    if (removed && anchor_delta > 0.0 && global.tag == JS_TAG_OBJECT) {
        const new_sy = @max(0.0, prev_scroll_y - anchor_delta);
        * = JS_SetPropertyStr(ctx, global, "_scrollY", jsFloat(new_sy));
        * = JS_SetPropertyStr(ctx, global, "pageYOffset", jsFloat(new_sy));
        * = JS_SetPropertyStr(ctx, global, "scrollY", jsFloat(new_sy));
        const gt = JS_GetPropertyStr(ctx, global, "globalThis");
        if (gt.tag == JS_TAG_OBJECT && !extIsSameObj(gt, global)) {
            * = JS_SetPropertyStr(ctx, gt, "_scrollY", jsFloat(new_sy));
            * = JS_SetPropertyStr(ctx, gt, "pageYOffset", jsFloat(new_sy));
            * = JS_SetPropertyStr(ctx, gt, "scrollY", jsFloat(new_sy));
        }
        JS_FreeValue(ctx, gt);
        const win = JS_GetPropertyStr(ctx, global, "window");
        if (win.tag == JS_TAG_OBJECT && !extIsSameObj(win, global)) {
            * = JS_SetPropertyStr(ctx, win, "_scrollY", jsFloat(new_sy));
            * = JS_SetPropertyStr(ctx, win, "pageYOffset", jsFloat(new_sy));
            * = JS_SetPropertyStr(ctx, win, "scrollY", jsFloat(new_sy));
        }
        JS_FreeValue(ctx, win);
        const doc = JS_GetPropertyStr(ctx, global, "document");
        if (doc.tag == JS_TAG_OBJECT) {
            const de = JS_GetPropertyStr(ctx, doc, "documentElement");
            if (de.tag == JS_TAG_OBJECT) {
                * = JS_SetPropertyStr(ctx, de, "_scrollTop", jsFloat(new_sy));
            }
            JS_FreeValue(ctx, de);
        }
        JS_FreeValue(ctx, doc);
    }
    return jsUndefined();
}

@c fn qjs_element_pseudo(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return jsNull();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'pseudo' on 'Element': 1 argument required, but only 0 present.");
    const type_val = unsafe { argv[0] };
    let tlen: usize = 0;
    const tptr = JS_ToCStringLen2(ctx, &tlen, type_val, 0);
    if (tptr == null) return jsException();
    defer JS_FreeCString(ctx, tptr);
    const raw_type = unsafe { tptr.?[0..tlen] };
    const is_before = std.mem.eql(u8, raw_type, "::before");
    const is_after = std.mem.eql(u8, raw_type, "::after");
    const is_marker = std.mem.eql(u8, raw_type, "::marker");
    const is_backdrop = std.mem.eql(u8, raw_type, "::backdrop");
    if (!is_before && !is_after && !is_marker && !is_backdrop) {
        return jsNull();
    }
    const cache_key = if (is_before)
        "__capsurf_pseudo_before"
    else if (is_after)
        "__capsurf_pseudo_after"
    else if (is_marker)
        "__capsurf_pseudo_marker"
    else
        "__capsurf_pseudo_backdrop";
    const existing = JS_GetPropertyStr(ctx, this_val, cache_key);
    if (existing.tag == JS_TAG_OBJECT) return existing;
    JS_FreeValue(ctx, existing);
    const pseudo_obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, pseudo_obj, "element", JS_DupValue(ctx, this_val));
    * = JS_SetPropertyStr(ctx, pseudo_obj, "type", JS_DupValue(ctx, type_val));
    * = JS_SetPropertyStr(ctx, pseudo_obj, "parent", JS_DupValue(ctx, this_val));
    * = JS_DefinePropertyValueStr(ctx, this_val, cache_key, JS_DupValue(ctx, pseudo_obj), 0);
    return pseudo_obj;
}

// ============================================================================
// Children & Sibling Traversal
// ============================================================================

@c fn qjs_element_get_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return extCallGlobal1(ctx, "getElementChildrenCollection", this_val);
}

@c fn qjs_element_get_first_element_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const kids = JS_GetPropertyStr(ctx, this_val, "children");
    defer JS_FreeValue(ctx, kids);
    if (kids.tag != JS_TAG_OBJECT) return jsNull();
    const len_v = JS_GetPropertyStr(ctx, kids, "length");
    const len = extGetInt32(ctx, len_v);
    JS_FreeValue(ctx, len_v);
    if (len > 0) return JS_GetPropertyUint32(ctx, kids, 0);
    return jsNull();
}

@c fn qjs_element_get_last_element_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const kids = JS_GetPropertyStr(ctx, this_val, "children");
    defer JS_FreeValue(ctx, kids);
    if (kids.tag != JS_TAG_OBJECT) return jsNull();
    const len_v = JS_GetPropertyStr(ctx, kids, "length");
    const len = extGetInt32(ctx, len_v);
    JS_FreeValue(ctx, len_v);
    if (len > 0) return JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(len - 1)));
    return jsNull();
}

@c fn qjs_element_get_child_element_count(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const kids = JS_GetPropertyStr(ctx, this_val, "children");
    defer JS_FreeValue(ctx, kids);
    if (kids.tag != JS_TAG_OBJECT) return jsInt(0);
    const len_v = JS_GetPropertyStr(ctx, kids, "length");
    const len = extGetInt32(ctx, len_v);
    JS_FreeValue(ctx, len_v);
    return jsInt(len);
}

@c fn qjs_element_get_prev_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getExtState(ctx) orelse return jsNull();
    if (JS_IsFunction(ctx, st.orig_prev_sib_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const v = unsafe { JS_Call(ctx, st.orig_prev_sib_get, this_val, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(v)) return v;
        if (extIsTruthy(ctx, v)) return v;
        JS_FreeValue(ctx, v);
    }
    if (JS_IsFunction(ctx, st.node_prev_sib_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        return unsafe { JS_Call(ctx, st.node_prev_sib_get, this_val, 0, @ptrCast(&dummy[0])) };
    }
    return jsNull();
}

@c fn qjs_element_get_next_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getExtState(ctx) orelse return jsNull();
    if (JS_IsFunction(ctx, st.orig_next_sib_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const v = unsafe { JS_Call(ctx, st.orig_next_sib_get, this_val, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(v)) return v;
        if (extIsTruthy(ctx, v)) return v;
        JS_FreeValue(ctx, v);
    }
    if (JS_IsFunction(ctx, st.node_next_sib_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        return unsafe { JS_Call(ctx, st.node_next_sib_get, this_val, 0, @ptrCast(&dummy[0])) };
    }
    return jsNull();
}

@c fn qjs_element_get_prev_element_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let sib = JS_GetPropertyStr(ctx, this_val, "previousSibling");
    let depth: usize = 0;
    while (sib.tag == JS_TAG_OBJECT && depth < 100000) : (depth += 1) {
        const nt_v = JS_GetPropertyStr(ctx, sib, "nodeType");
        const nt = extGetInt32(ctx, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 1) return sib;
        const next_sib = JS_GetPropertyStr(ctx, sib, "previousSibling");
        JS_FreeValue(ctx, sib);
        sib = next_sib;
    }
    JS_FreeValue(ctx, sib);
    return jsNull();
}

@c fn qjs_element_get_next_element_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let sib = JS_GetPropertyStr(ctx, this_val, "nextSibling");
    let depth: usize = 0;
    while (sib.tag == JS_TAG_OBJECT && depth < 100000) : (depth += 1) {
        const nt_v = JS_GetPropertyStr(ctx, sib, "nodeType");
        const nt = extGetInt32(ctx, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 1) return sib;
        const next_sib = JS_GetPropertyStr(ctx, sib, "nextSibling");
        JS_FreeValue(ctx, sib);
        sib = next_sib;
    }
    JS_FreeValue(ctx, sib);
    return jsNull();
}

@c fn qjs_element_get_first_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getExtState(ctx) orelse return jsNull();
    let out = jsNull();
    if (JS_IsFunction(ctx, st.orig_first_child_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        out = unsafe { JS_Call(ctx, st.orig_first_child_get, this_val, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(out)) return out;
    }
    if (!extIsTruthy(ctx, out)) {
        JS_FreeValue(ctx, out);
        const kids = JS_GetPropertyStr(ctx, this_val, "_children");
        if (kids.tag == JS_TAG_OBJECT) {
            const len_v = JS_GetPropertyStr(ctx, kids, "length");
            const len = extGetInt32(ctx, len_v);
            JS_FreeValue(ctx, len_v);
            if (len > 0) {
                out = JS_GetPropertyUint32(ctx, kids, 0);
            } else {
                out = jsNull();
            }
        } else {
            out = jsNull();
        }
        JS_FreeValue(ctx, kids);
    }
    if (out.tag == JS_TAG_OBJECT) {
        const nt_v = JS_GetPropertyStr(ctx, out, "nodeType");
        const nt = extGetInt32(ctx, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 1) {
            const global = JS_GetGlobalObject(ctx);
            const up = JS_GetPropertyStr(ctx, global, "upgradeElement");
            JS_FreeValue(ctx, global);
            if (JS_IsFunction(ctx, up)) {
                let uargs: [1]JSValue = [out];
                const up_res = unsafe { JS_Call(ctx, up, jsUndefined(), 1, @ptrCast(&uargs[0])) };
                JS_FreeValue(ctx, up);
                if (!jsIsException(up_res)) {
                    JS_FreeValue(ctx, out);
                    return up_res;
                }
                extClearExc(ctx);
                JS_FreeValue(ctx, up_res);
            } else {
                JS_FreeValue(ctx, up);
            }
        }
    }
    return out;
}

@c fn qjs_element_get_last_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getExtState(ctx) orelse return jsNull();
    let res = jsNull();
    if (JS_IsFunction(ctx, st.orig_last_child_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        res = unsafe { JS_Call(ctx, st.orig_last_child_get, this_val, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
    }
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    if (kids.tag == JS_TAG_OBJECT) {
        const len_v = JS_GetPropertyStr(ctx, kids, "length");
        const len = extGetInt32(ctx, len_v);
        JS_FreeValue(ctx, len_v);
        if (len > 0) {
            // Preserve JS condition: !(res && (!this._children || this._children.length === 0))
            // Since len > 0, if res is truthy, inner is false -> !(true && false) = true.
            // If res is falsy, !(false) = true.
            JS_FreeValue(ctx, res);
            res = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(len - 1)));
        }
    }
    JS_FreeValue(ctx, kids);

    if (res.tag == JS_TAG_OBJECT) {
        const nt_v = JS_GetPropertyStr(ctx, res, "nodeType");
        const nt = extGetInt32(ctx, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 1) {
            const global = JS_GetGlobalObject(ctx);
            const up = JS_GetPropertyStr(ctx, global, "upgradeElement");
            JS_FreeValue(ctx, global);
            if (JS_IsFunction(ctx, up)) {
                let uargs: [1]JSValue = [res];
                const up_res = unsafe { JS_Call(ctx, up, jsUndefined(), 1, @ptrCast(&uargs[0])) };
                JS_FreeValue(ctx, up);
                if (!jsIsException(up_res)) {
                    JS_FreeValue(ctx, res);
                    return up_res;
                }
                extClearExc(ctx);
                JS_FreeValue(ctx, up_res);
            } else {
                JS_FreeValue(ctx, up);
            }
        }
    }
    return res;
}

// ============================================================================
// classList, part, relList
// ============================================================================

@c fn qjs_class_list_get_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    const cn = JS_GetPropertyStr(ctx, el, "className");
    defer JS_FreeValue(ctx, cn);
    if (cn.tag == JS_TAG_STRING) return JS_DupValue(ctx, cn);
    if (cn.tag == JS_TAG_OBJECT) {
        const bv = JS_GetPropertyStr(ctx, cn, "baseVal");
        if (bv.tag == JS_TAG_STRING) return bv;
        JS_FreeValue(ctx, bv);
    }
    const arg_s = jsNewString(ctx, "class");
    defer JS_FreeValue(ctx, arg_s);
    const attr_v = extCallMethod1(ctx, el, "getAttribute", arg_s);
    if (jsIsException(attr_v)) {
        extClearExc(ctx);
        return jsNewString(ctx, "");
    }
    if (extIsTruthy(ctx, attr_v)) return attr_v;
    JS_FreeValue(ctx, attr_v);
    return jsNewString(ctx, "");
}

@c fn qjs_class_list_set_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const el = unsafe { func_data[0] };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const had_box = extHasLayoutBox(ctx, global, el);
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const sa = JS_GetPropertyStr(ctx, el, "setAttribute");
    if (JS_IsFunction(ctx, sa)) {
        const cls_s = jsNewString(ctx, "class");
        const val_s = extToStringVal(ctx, val);
        let sargs: [2]JSValue = [cls_s, val_s];
        const r = unsafe { JS_Call(ctx, sa, el, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, cls_s);
        JS_FreeValue(ctx, val_s);
        JS_FreeValue(ctx, sa);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    } else {
        JS_FreeValue(ctx, sa);
        * = JS_SetPropertyStr(ctx, el, "className", JS_DupValue(ctx, val));
    }
    const res = extCallGlobal1(ctx, "__capsurf_notifyCssStyleChange", el);
    if (jsIsException(res)) extClearExc(ctx);
    JS_FreeValue(ctx, res);
    if (!had_box && extHasActiveView(ctx, el)) {
        const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
        if (JS_IsFunction(ctx, gcs)) {
            let gargs: [1]JSValue = [el];
            const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
            if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
                let dbuf: [32]u8 = [0; 32];
                const disp = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "display", dbuf[0..]));
                const el_has_box = !std.ascii.eqlIgnoreCase(disp, "none") && !std.ascii.eqlIgnoreCase(disp, "contents");
                if (el_has_box && extStyleHasMandatorySnap(ctx, cs) && extAncestorsHaveLayoutBox(ctx, global, gcs, el)) {
                    extReconcileMandatoryScrollSnapWithStyle(ctx, global, gcs, el, cs);
                }
            } else if (jsIsException(cs)) {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, cs);
        }
        JS_FreeValue(ctx, gcs);
    }
    return jsUndefined();
}

@c fn qjs_element_get_class_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cached = JS_GetPropertyStr(ctx, this_val, "_classList");
    if (extIsTruthy(ctx, cached)) return cached;
    JS_FreeValue(ctx, cached);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = JS_GetPropertyStr(ctx, global, "DOMTokenList");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();

    let fdata: [1]JSValue = [this_val];
    const get_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_class_list_get_cb, "getClass", 0, 0, 1, @ptrCast(&fdata[0])) };
    const set_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_class_list_set_cb, "setClass", 1, 0, 1, @ptrCast(&fdata[0])) };
    defer JS_FreeValue(ctx, get_fn);
    defer JS_FreeValue(ctx, set_fn);

    let cargs: [2]JSValue = [get_fn, set_fn];
    const list_obj = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&cargs[0])) };
    if (jsIsException(list_obj)) return list_obj;
    * = JS_DefinePropertyValueStr(ctx, list_obj, "_el", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, list_obj, "_attr", jsNewString(ctx, "class"), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_SetPropertyStr(ctx, this_val, "_classList", JS_DupValue(ctx, list_obj));
    return list_obj;
}

@c fn qjs_element_set_class_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const cl = JS_GetPropertyStr(ctx, this_val, "classList");
    defer JS_FreeValue(ctx, cl);
    if (cl.tag == JS_TAG_OBJECT) {
        const s = extToStringVal(ctx, val);
        * = JS_SetPropertyStr(ctx, cl, "value", s);
    }
    return jsUndefined();
}

@c fn qjs_part_get_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    const arg_s = jsNewString(ctx, "part");
    defer JS_FreeValue(ctx, arg_s);
    const v = extCallMethod1(ctx, el, "getAttribute", arg_s);
    if (jsIsException(v)) {
        extClearExc(ctx);
        return jsNewString(ctx, "");
    }
    if (extIsTruthy(ctx, v)) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_part_set_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const el = unsafe { func_data[0] };
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const sa = JS_GetPropertyStr(ctx, el, "setAttribute");
    if (JS_IsFunction(ctx, sa)) {
        const p_s = jsNewString(ctx, "part");
        const val_s = extToStringVal(ctx, val);
        let sargs: [2]JSValue = [p_s, val_s];
        const r = unsafe { JS_Call(ctx, sa, el, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, p_s);
        JS_FreeValue(ctx, val_s);
        if (jsIsException(r)) {
            JS_FreeValue(ctx, sa);
            return r;
        }
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, sa);
    const res = extCallGlobal1(ctx, "__capsurf_notifyCssStyleChange", el);
    if (jsIsException(res)) extClearExc(ctx);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

fn extCheckPartReceiver(ctx: *JSContext, this_val: JSValue): bool {
    return extRequireElementBrand(ctx, this_val);
}

@c fn qjs_element_get_part(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extCheckPartReceiver(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const cached = JS_GetPropertyStr(ctx, this_val, "_partList");
    if (extIsTruthy(ctx, cached)) return cached;
    JS_FreeValue(ctx, cached);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = JS_GetPropertyStr(ctx, global, "DOMTokenList");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();

    let fdata: [1]JSValue = [this_val];
    const get_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_part_get_cb, "getPart", 0, 0, 1, @ptrCast(&fdata[0])) };
    const set_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_part_set_cb, "setPart", 1, 0, 1, @ptrCast(&fdata[0])) };
    defer JS_FreeValue(ctx, get_fn);
    defer JS_FreeValue(ctx, set_fn);

    let cargs: [2]JSValue = [get_fn, set_fn];
    const list_obj = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&cargs[0])) };
    if (jsIsException(list_obj)) return list_obj;
    * = JS_SetPropertyStr(ctx, this_val, "_partList", JS_DupValue(ctx, list_obj));
    return list_obj;
}

@c fn qjs_element_set_part(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extCheckPartReceiver(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const s = if (jsIsNull(v) || jsIsUndefined(v)) jsNewString(ctx, "") else extToStringVal(ctx, v);
    const p = JS_GetPropertyStr(ctx, this_val, "part");
    defer JS_FreeValue(ctx, p);
    if (p.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(ctx, p, "value", s);
    } else {
        JS_FreeValue(ctx, s);
    }
    return jsUndefined();
}

@c fn qjs_rel_get_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    const arg_s = jsNewString(ctx, "rel");
    defer JS_FreeValue(ctx, arg_s);
    const v = extCallMethod1(ctx, el, "getAttribute", arg_s);
    if (jsIsException(v)) {
        extClearExc(ctx);
        return jsNewString(ctx, "");
    }
    if (extIsTruthy(ctx, v)) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_rel_set_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const el = unsafe { func_data[0] };
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const sa = JS_GetPropertyStr(ctx, el, "setAttribute");
    if (JS_IsFunction(ctx, sa)) {
        const r_s = jsNewString(ctx, "rel");
        const val_s = extToStringVal(ctx, val);
        let sargs: [2]JSValue = [r_s, val_s];
        const r = unsafe { JS_Call(ctx, sa, el, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, r_s);
        JS_FreeValue(ctx, val_s);
        JS_FreeValue(ctx, sa);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    } else {
        JS_FreeValue(ctx, sa);
    }
    return jsUndefined();
}

fn extIsRelListElement(ctx: *JSContext, el: JSValue, is_link_out: *bool): bool {
    is_link_out.* = false;
    if (el.tag != JS_TAG_OBJECT) return false;
    const st = getExtState(ctx) orelse return false;
    if (extHasOwnProp(ctx, st, el, "constructor")) return false;
    let ns_buf: [128]u8 = [0; 128];
    const ns = extGetPropStringAlloc(ctx, el, "namespaceURI", ns_buf[0..]);
    const is_xhtml = std.mem.eql(u8, ns, "http://www.w3.org/1999/xhtml");
    const is_svg_or_math = std.mem.eql(u8, ns, "http://www.w3.org/2000/svg") || std.mem.eql(u8, ns, "http://www.w3.org/1998/Math/MathML");
    if (!is_xhtml && !is_svg_or_math) return false;
    let tag_buf: [64]u8 = [0; 64];
    const local = extGetElementLowerTag(ctx, el, tag_buf[0..]);
    is_link_out.* = std.mem.eql(u8, local, "link");
    if (is_xhtml) {
        return std.mem.eql(u8, local, "a") || std.mem.eql(u8, local, "area") || std.mem.eql(u8, local, "link") || std.mem.eql(u8, local, "form");
    }
    return std.mem.eql(u8, local, "a");
}

@c fn qjs_element_get_rel_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let is_link = false;
    if (!extIsRelListElement(ctx, this_val, &is_link)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }

    const cached = JS_GetPropertyStr(ctx, this_val, "_relList");
    if (extIsTruthy(ctx, cached)) return cached;
    JS_FreeValue(ctx, cached);

    const st = getExtState(ctx) orelse return jsUndefined();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = JS_GetPropertyStr(ctx, global, "DOMTokenList");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();

    let dummy: [1]JSValue = [jsUndefined()];
    const supported = unsafe { JS_CallConstructor(ctx, st.set_ctor, 0, @ptrCast(&dummy[0])) };
    defer JS_FreeValue(ctx, supported);
    if (!jsIsException(supported) && JS_IsFunction(ctx, st.set_add)) {
        if (is_link) {
            const tokens: [11][]const u8 = [
                "stylesheet", "icon", "preload", "prefetch", "preconnect",
                "dns-prefetch", "modulepreload", "canonical", "manifest", "alternate", "pingback"
            ];
            for (tok of tokens) {
                const ts = jsNewString(ctx, tok);
                let sargs: [1]JSValue = [ts];
                const sr = unsafe { JS_Call(ctx, st.set_add, supported, 1, @ptrCast(&sargs[0])) };
                JS_FreeValue(ctx, ts);
                JS_FreeValue(ctx, sr);
            }
        } else {
            const tokens: [3][]const u8 = ["noopener", "noreferrer", "opener"];
            for (tok of tokens) {
                const ts = jsNewString(ctx, tok);
                let sargs: [1]JSValue = [ts];
                const sr = unsafe { JS_Call(ctx, st.set_add, supported, 1, @ptrCast(&sargs[0])) };
                JS_FreeValue(ctx, ts);
                JS_FreeValue(ctx, sr);
            }
        }
    }

    let fdata: [1]JSValue = [this_val];
    const get_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_rel_get_cb, "getRel", 0, 0, 1, @ptrCast(&fdata[0])) };
    const set_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_rel_set_cb, "setRel", 1, 0, 1, @ptrCast(&fdata[0])) };
    defer JS_FreeValue(ctx, get_fn);
    defer JS_FreeValue(ctx, set_fn);

    let cargs: [3]JSValue = [get_fn, set_fn, supported];
    const list_obj = unsafe { JS_CallConstructor(ctx, ctor, 3, @ptrCast(&cargs[0])) };
    if (jsIsException(list_obj)) return list_obj;
    * = JS_SetPropertyStr(ctx, this_val, "_relList", JS_DupValue(ctx, list_obj));
    return list_obj;
}

@c fn qjs_element_set_rel_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let is_link = false;
    if (!extIsRelListElement(ctx, this_val, &is_link)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const rl = JS_GetPropertyStr(ctx, this_val, "relList");
    if (jsIsException(rl)) return rl;
    const is_undef = jsIsUndefined(rl);
    JS_FreeValue(ctx, rl);
    if (is_undef) return jsUndefined();

    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const sa = JS_GetPropertyStr(ctx, this_val, "setAttribute");
    if (JS_IsFunction(ctx, sa)) {
        const r_s = jsNewString(ctx, "rel");
        const val_s = extToStringVal(ctx, v);
        let sargs: [2]JSValue = [r_s, val_s];
        const r = unsafe { JS_Call(ctx, sa, this_val, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, r_s);
        JS_FreeValue(ctx, val_s);
        JS_FreeValue(ctx, sa);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    } else {
        JS_FreeValue(ctx, sa);
    }
    return jsUndefined();
}

// ============================================================================
// WeakMap-backed _attrs, _attrList, _displayNone, style, _syncAttrs, attributes
// ============================================================================

@c fn qjs_element_wm_slot_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const st = getExtState(ctx) orelse return jsUndefined();
    const wm = unsafe { func_data[0] };
    if (!JS_IsFunction(ctx, st.wm_get)) return jsUndefined();
    let args: [1]JSValue = [this_val];
    return unsafe { JS_Call(ctx, st.wm_get, wm, 1, @ptrCast(&args[0])) };
}

@c fn qjs_element_wm_slot_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const st = getExtState(ctx) orelse return jsUndefined();
    const wm = unsafe { func_data[0] };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!JS_IsFunction(ctx, st.wm_set)) return jsUndefined();
    let args: [2]JSValue = [this_val, v];
    const r = unsafe { JS_Call(ctx, st.wm_set, wm, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_element_get_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (st := getExtState(ctx)) {
        if (this_val.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, st.wm_get)) {
            let gargs: [1]JSValue = [this_val];
            const cached = unsafe { JS_Call(ctx, st.wm_get, st.style_proxy_wm, 1, @ptrCast(&gargs[0])) };
            if (extIsTruthy(ctx, cached)) return cached;
            JS_FreeValue(ctx, cached);
        }
    }
    const sp = extCallGlobal1(ctx, "__capsurf_createStyleProxy", this_val);
    if (jsIsException(sp)) return sp;
    if (st := getExtState(ctx)) {
        if (this_val.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, st.wm_set)) {
            let sargs: [2]JSValue = [this_val, sp];
            const r = unsafe { JS_Call(ctx, st.wm_set, st.style_proxy_wm, 2, @ptrCast(&sargs[0])) };
            JS_FreeValue(ctx, r);
        }
    }
    return sp;
}

@c fn qjs_element_set_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const st_obj = JS_GetPropertyStr(ctx, this_val, "style");
    if (jsIsException(st_obj)) return jsException();
    defer JS_FreeValue(ctx, st_obj);
    if (st_obj.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to set the 'style' property on 'HTMLElement': target is not an object.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const reflect_obj = unsafe { JS_GetPropertyStr(ctx, global, "Reflect") };
    defer JS_FreeValue(ctx, reflect_obj);
    const reflect_set = unsafe { JS_GetPropertyStr(ctx, reflect_obj, "set") };
    defer JS_FreeValue(ctx, reflect_set);
    if (JS_IsFunction(ctx, reflect_set)) {
        const k_str = jsNewString(ctx, "cssText");
        let rargs: [3]JSValue = [st_obj, k_str, val];
        const r = unsafe { JS_Call(ctx, reflect_set, reflect_obj, 3, @ptrCast(&rargs[0])) };
        JS_FreeValue(ctx, k_str);
        if (jsIsException(r)) return jsException();
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    const rc = JS_SetPropertyStr(ctx, st_obj, "cssText", JS_DupValue(ctx, val));
    if (rc < 0) return jsException();
    return jsUndefined();
}

fn svgAttrCaseLookup(ascii_lower: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, ascii_lower, "attributename")) return "attributeName";
    if (std.mem.eql(u8, ascii_lower, "attributetype")) return "attributeType";
    if (std.mem.eql(u8, ascii_lower, "basefrequency")) return "baseFrequency";
    if (std.mem.eql(u8, ascii_lower, "clippathunits")) return "clipPathUnits";
    if (std.mem.eql(u8, ascii_lower, "gradienttransform")) return "gradientTransform";
    if (std.mem.eql(u8, ascii_lower, "gradientunits")) return "gradientUnits";
    if (std.mem.eql(u8, ascii_lower, "markerheight")) return "markerHeight";
    if (std.mem.eql(u8, ascii_lower, "markerunits")) return "markerUnits";
    if (std.mem.eql(u8, ascii_lower, "markerwidth")) return "markerWidth";
    if (std.mem.eql(u8, ascii_lower, "maskcontentunits")) return "maskContentUnits";
    if (std.mem.eql(u8, ascii_lower, "maskunits")) return "maskUnits";
    if (std.mem.eql(u8, ascii_lower, "patterncontentunits")) return "patternContentUnits";
    if (std.mem.eql(u8, ascii_lower, "patterntransform")) return "patternTransform";
    if (std.mem.eql(u8, ascii_lower, "patternunits")) return "patternUnits";
    if (std.mem.eql(u8, ascii_lower, "preserveaspectratio")) return "preserveAspectRatio";
    if (std.mem.eql(u8, ascii_lower, "primitiveunits")) return "primitiveUnits";
    if (std.mem.eql(u8, ascii_lower, "spreadmethod")) return "spreadMethod";
    if (std.mem.eql(u8, ascii_lower, "startoffset")) return "startOffset";
    if (std.mem.eql(u8, ascii_lower, "stddeviation")) return "stdDeviation";
    if (std.mem.eql(u8, ascii_lower, "textlength")) return "textLength";
    if (std.mem.eql(u8, ascii_lower, "viewbox")) return "viewBox";
    if (std.mem.eql(u8, ascii_lower, "xchannelselector")) return "xChannelSelector";
    if (std.mem.eql(u8, ascii_lower, "ychannelselector")) return "yChannelSelector";
    return null;
}

fn extMakeAttrEntry(
    ctx: *JSContext,
    name_val: JSValue,
    value_val: JSValue,
    ns_val: JSValue,
    local_val: JSValue,
    pfx_val: JSValue,
): JSValue {
    const entry = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, entry, "name", name_val);
    * = JS_SetPropertyStr(ctx, entry, "value", value_val);
    * = JS_SetPropertyStr(ctx, entry, "namespaceURI", ns_val);
    * = JS_SetPropertyStr(ctx, entry, "localName", local_val);
    * = JS_SetPropertyStr(ctx, entry, "prefix", pfx_val);
    return entry;
}

fn extFindXmlnsInRawAttrs(ctx: *JSContext, raw: JSValue, xmlns_key: []const u8): JSValue {
    if (!JS_IsArray(raw)) return jsNull();
    const len_v = JS_GetPropertyStr(ctx, raw, "length");
    const len = extGetInt32(ctx, len_v);
    JS_FreeValue(ctx, len_v);
    let j: i32 = 0;
    while (j < len) : (j += 1) {
        const aitem = JS_GetPropertyUint32(ctx, raw, @as(u32, @intCast(j)));
        if (aitem.tag == JS_TAG_OBJECT) {
            const aname = JS_GetPropertyStr(ctx, aitem, "name");
            if (aname.tag == JS_TAG_STRING) {
                let alen: usize = 0;
                const aptr = JS_ToCStringLen2(ctx, &alen, aname, 0);
                if (aptr != null) {
                    const matched = std.mem.eql(u8, unsafe { aptr.?[0..alen] }, xmlns_key);
                    JS_FreeCString(ctx, aptr);
                    if (matched) {
                        const av = JS_GetPropertyStr(ctx, aitem, "value");
                        let res = jsNull();
                        if (extIsTruthy(ctx, av)) {
                            res = extToStringVal(ctx, av);
                        }
                        JS_FreeValue(ctx, av);
                        JS_FreeValue(ctx, aname);
                        JS_FreeValue(ctx, aitem);
                        return res;
                    }
                }
            }
            JS_FreeValue(ctx, aname);
        }
        JS_FreeValue(ctx, aitem);
    }
    return jsNull();
}

@c fn qjs_element_sync_attrs(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const existing = JS_GetPropertyStr(ctx, this_val, "_attrs");
    if (extIsTruthy(ctx, existing)) {
        JS_FreeValue(ctx, existing);
        return jsUndefined();
    }
    JS_FreeValue(ctx, existing);

    const st = getExtState(ctx) orelse return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    const attrs_map = unsafe { JS_CallConstructor(ctx, st.map_ctor, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(attrs_map)) return attrs_map;
    const attr_list = JS_NewArray(ctx);
    * = JS_SetPropertyStr(ctx, this_val, "_attrs", JS_DupValue(ctx, attrs_map));
    * = JS_SetPropertyStr(ctx, this_val, "_attrList", JS_DupValue(ctx, attr_list));
    defer JS_FreeValue(ctx, attrs_map);
    defer JS_FreeValue(ctx, attr_list);

    const is_html = extIsHtmlElement(ctx, this_val);
    const od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    const is_html_doc = extIsHtmlDocNode(ctx, od);
    JS_FreeValue(ctx, od);
    let ns_buf: [128]u8 = [0; 128];
    const ns_str = extGetPropStringAlloc(ctx, this_val, "_namespaceURI", ns_buf[0..]);
    const is_svg = std.mem.eql(u8, ns_str, "http://www.w3.org/2000/svg");

    let list_idx: u32 = 0;

    const get_raw = JS_GetPropertyStr(ctx, this_val, "_getRawAttrs");
    if (JS_IsFunction(ctx, get_raw)) {
        const raw = unsafe { JS_Call(ctx, get_raw, this_val, 0, @ptrCast(&dummy[0])) };
        if (JS_IsArray(raw)) {
            const len_v = JS_GetPropertyStr(ctx, raw, "length");
            const len = extGetInt32(ctx, len_v);
            JS_FreeValue(ctx, len_v);
            let i: i32 = 0;
            while (i < len) : (i += 1) {
                const item = JS_GetPropertyUint32(ctx, raw, @as(u32, @intCast(i)));
                if (item.tag == JS_TAG_OBJECT) {
                    const iname = JS_GetPropertyStr(ctx, item, "name");
                    if (extIsTruthy(ctx, iname)) {
                        let nlen: usize = 0;
                        const nptr = JS_ToCStringLen2(ctx, &nlen, iname, 0);
                        if (nptr != null) {
                            const raw_name = unsafe { nptr.?[0..nlen] };
                            let lower_buf: [256]u8 = [0; 256];
                            let lower_owned = OwnedBytes.init(std.heap.c_allocator);
                            let lower_dst: []u8 = lower_buf[0..];
                            if (nlen > lower_buf.len) {
                                if ((lower_owned.reserve(nlen) catch null) != null) {
                                    lower_dst = lower_owned.buf[0..nlen];
                                }
                            }
                            const ascii_lower = extAsciiLowerBuf(raw_name, lower_dst);

                            let adj_name = raw_name;
                            if (is_html && is_html_doc) {
                                adj_name = ascii_lower;
                            } else if (is_svg) {
                                if (mapped := svgAttrCaseLookup(ascii_lower)) {
                                    adj_name = mapped;
                                }
                            }

                            let colon_opt = extIndexOfChar(adj_name, ':');
                            let pfx_val = jsNull();
                            let local_val = jsUndefined();
                            let pfx_slice: []const u8 = "";
                            if (colon := colon_opt) {
                                pfx_slice = adj_name[0..colon];
                                if (!is_html || !is_html_doc) {
                                    pfx_val = jsNewString(ctx, pfx_slice);
                                    local_val = jsNewString(ctx, adj_name[colon + 1 ..]);
                                } else {
                                    local_val = jsNewString(ctx, adj_name);
                                }
                            } else {
                                local_val = jsNewString(ctx, adj_name);
                            }

                            let ns_val = jsNull();
                            let ns_found = false;
                            const ins = JS_GetPropertyStr(ctx, item, "namespace");
                            if (ins.tag == JS_TAG_STRING) {
                                let ins_len: usize = 0;
                                const ins_ptr = JS_ToCStringLen2(ctx, &ins_len, ins, 0);
                                if (ins_ptr != null) {
                                    JS_FreeCString(ctx, ins_ptr);
                                    if (ins_len > 0) {
                                        ns_val = ins;
                                        ns_found = true;
                                    }
                                }
                            }
                            if (!ns_found) {
                                JS_FreeValue(ctx, ins);
                            }

                            if (!ns_found && (!is_html || !is_html_doc)) {
                                if (std.mem.eql(u8, pfx_slice, "xml")) {
                                    ns_val = jsNewString(ctx, "http://www.w3.org/XML/1998/namespace");
                                } else if (std.mem.eql(u8, pfx_slice, "xmlns") || std.mem.eql(u8, adj_name, "xmlns")) {
                                    ns_val = jsNewString(ctx, "http://www.w3.org/2000/xmlns/");
                                } else if (std.mem.eql(u8, pfx_slice, "xlink")) {
                                    ns_val = jsNewString(ctx, "http://www.w3.org/1999/xlink");
                                } else if (pfx_slice.len > 0) {
                                    let qbuf: [140]u8 = [0; 140];
                                    if (pfx_slice.len + 6 <= qbuf.len) {
                                        std.mem.copyForwards(u8, qbuf[0..6], "xmlns:");
                                        std.mem.copyForwards(u8, qbuf[6 .. 6 + pfx_slice.len], pfx_slice);
                                        const xmlns_key = qbuf[0 .. 6 + pfx_slice.len];
                                        const self_ns = extFindXmlnsInRawAttrs(ctx, raw, xmlns_key);
                                        if (!jsIsNull(self_ns)) {
                                            ns_val = self_ns;
                                            ns_found = true;
                                        }
                                        if (!ns_found) {
                                            let cur = JS_GetPropertyStr(ctx, this_val, "parentElement");
                                            let depth: usize = 0;
                                            while (!ns_found && cur.tag == JS_TAG_OBJECT && depth < 64) : (depth += 1) {
                                                const cur_get_raw = JS_GetPropertyStr(ctx, cur, "_getRawAttrs");
                                                if (JS_IsFunction(ctx, cur_get_raw)) {
                                                    const cur_raw = unsafe { JS_Call(ctx, cur_get_raw, cur, 0, @ptrCast(&dummy[0])) };
                                                    const anc_ns = extFindXmlnsInRawAttrs(ctx, cur_raw, xmlns_key);
                                                    JS_FreeValue(ctx, cur_raw);
                                                    if (!jsIsNull(anc_ns)) {
                                                        ns_val = anc_ns;
                                                        ns_found = true;
                                                    }
                                                }
                                                JS_FreeValue(ctx, cur_get_raw);
                                                if (!ns_found) {
                                                    const next = JS_GetPropertyStr(ctx, cur, "parentElement");
                                                    JS_FreeValue(ctx, cur);
                                                    cur = next;
                                                }
                                            }
                                            JS_FreeValue(ctx, cur);
                                        }
                                    }
                                }
                            }

                            const iv = JS_GetPropertyStr(ctx, item, "value");
                            const val_s = if (extIsTruthy(ctx, iv)) extToStringVal(ctx, iv) else jsNewString(ctx, "");
                            JS_FreeValue(ctx, iv);

                            const entry = extMakeAttrEntry(ctx, jsNewString(ctx, adj_name), val_s, ns_val, local_val, pfx_val);
                            * = JS_SetPropertyUint32(ctx, attr_list, list_idx, JS_DupValue(ctx, entry));
                            list_idx += 1;

                            const map_key = if (is_html && is_html_doc) jsNewString(ctx, ascii_lower) else jsNewString(ctx, adj_name);
                            let margs: [2]JSValue = [map_key, entry];
                            const mr = unsafe { JS_Call(ctx, st.map_set, attrs_map, 2, @ptrCast(&margs[0])) };
                            JS_FreeValue(ctx, map_key);
                            JS_FreeValue(ctx, entry);
                            JS_FreeValue(ctx, mr);
                            JS_FreeCString(ctx, nptr);
                        }
                    }
                    JS_FreeValue(ctx, iname);
                }
                JS_FreeValue(ctx, item);
            }
        }
        JS_FreeValue(ctx, raw);
    }
    JS_FreeValue(ctx, get_raw);

    // Sync id if present and not in _attrs (use getAttribute to avoid form proxy named lookup)
    const id_k = jsNewString(ctx, "id");
    const id_val = extCallMethod1(ctx, this_val, "getAttribute", id_k);
    if (extIsTruthy(ctx, id_val) && id_val.tag == JS_TAG_STRING) {
        let hargs: [1]JSValue = [id_k];
        const has_v = unsafe { JS_Call(ctx, st.map_has, attrs_map, 1, @ptrCast(&hargs[0])) };
        const has_id = extIsTruthy(ctx, has_v);
        JS_FreeValue(ctx, has_v);
        if (!has_id) {
            const entry = extMakeAttrEntry(ctx, jsNewString(ctx, "id"), JS_DupValue(ctx, id_val), jsNull(), jsNewString(ctx, "id"), jsNull());
            * = JS_SetPropertyUint32(ctx, attr_list, list_idx, JS_DupValue(ctx, entry));
            list_idx += 1;
            let sargs: [2]JSValue = [id_k, entry];
            const sr = unsafe { JS_Call(ctx, st.map_set, attrs_map, 2, @ptrCast(&sargs[0])) };
            JS_FreeValue(ctx, sr);
            JS_FreeValue(ctx, entry);
        }
    }
    JS_FreeValue(ctx, id_k);
    JS_FreeValue(ctx, id_val);

    // Sync className if string and not in _attrs
    const cls_val = JS_GetPropertyStr(ctx, this_val, "className");
    if (extIsTruthy(ctx, cls_val) && cls_val.tag == JS_TAG_STRING) {
        const k = jsNewString(ctx, "class");
        let hargs: [1]JSValue = [k];
        const has_v = unsafe { JS_Call(ctx, st.map_has, attrs_map, 1, @ptrCast(&hargs[0])) };
        const has_cls = extIsTruthy(ctx, has_v);
        JS_FreeValue(ctx, has_v);
        if (!has_cls) {
            const entry = extMakeAttrEntry(ctx, jsNewString(ctx, "class"), JS_DupValue(ctx, cls_val), jsNull(), jsNewString(ctx, "class"), jsNull());
            * = JS_SetPropertyUint32(ctx, attr_list, list_idx, JS_DupValue(ctx, entry));
            list_idx += 1;
            let sargs: [2]JSValue = [k, entry];
            const sr = unsafe { JS_Call(ctx, st.map_set, attrs_map, 2, @ptrCast(&sargs[0])) };
            JS_FreeValue(ctx, sr);
            JS_FreeValue(ctx, entry);
        }
        JS_FreeValue(ctx, k);
    }
    JS_FreeValue(ctx, cls_val);

    // Sync style if hasAttribute("style") and not in _attrs
    const style_k = jsNewString(ctx, "style");
    const has_style_attr_v = extCallMethod1(ctx, this_val, "hasAttribute", style_k);
    const has_style_attr = extIsTruthy(ctx, has_style_attr_v);
    JS_FreeValue(ctx, has_style_attr_v);
    if (has_style_attr) {
        let hargs: [1]JSValue = [style_k];
        const has_v = unsafe { JS_Call(ctx, st.map_has, attrs_map, 1, @ptrCast(&hargs[0])) };
        const has_style_map = extIsTruthy(ctx, has_v);
        JS_FreeValue(ctx, has_v);
        if (!has_style_map) {
            const ga_v = extCallMethod1(ctx, this_val, "getAttribute", style_k);
            const val_s = if (extIsTruthy(ctx, ga_v)) extToStringVal(ctx, ga_v) else jsNewString(ctx, "");
            JS_FreeValue(ctx, ga_v);
            const entry = extMakeAttrEntry(ctx, jsNewString(ctx, "style"), val_s, jsNull(), jsNewString(ctx, "style"), jsNull());
            * = JS_SetPropertyUint32(ctx, attr_list, list_idx, JS_DupValue(ctx, entry));
            let sargs: [2]JSValue = [style_k, entry];
            const sr = unsafe { JS_Call(ctx, st.map_set, attrs_map, 2, @ptrCast(&sargs[0])) };
            JS_FreeValue(ctx, sr);
            JS_FreeValue(ctx, entry);
        }
    }
    JS_FreeValue(ctx, style_k);

    return jsUndefined();
}

@c fn qjs_element_get_current_css_zoom(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ic = JS_GetPropertyStr(ctx, this_val, "isConnected");
    const is_conn = extIsTruthy(ctx, ic);
    JS_FreeValue(ctx, ic);
    if (!is_conn) return jsInt(1);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return jsInt(1);

    let total: f64 = 1.0;
    let cur = JS_DupValue(ctx, this_val);
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 512) : (depth += 1) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        const nt = extGetInt32(ctx, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt != 1) break;

        let gargs: [1]JSValue = [cur];
        const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
        if (jsIsException(cs) || cs.tag != JS_TAG_OBJECT) {
            if (jsIsException(cs)) extClearExc(ctx);
            JS_FreeValue(ctx, cs);
            JS_FreeValue(ctx, cur);
            return jsInt(1);
        }

        let dbuf: [32]u8 = [0; 32];
        const disp = extGetPropStringAlloc(ctx, cs, "display", dbuf[0..]);
        if (std.mem.eql(u8, disp, "none")) {
            JS_FreeValue(ctx, cs);
            JS_FreeValue(ctx, cur);
            return jsInt(1);
        }

        let zbuf: [64]u8 = [0; 64];
        const raw_zoom = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "zoom", zbuf[0..]));
        JS_FreeValue(ctx, cs);

        if (raw_zoom.len > 0 && !std.mem.eql(u8, raw_zoom, "normal") && !std.mem.eql(u8, raw_zoom, "1")) {
            let z = extParseFloatPrefix(raw_zoom);
            if (raw_zoom[raw_zoom.len - 1] == '%') z = z / 100.0;
            if (extIsFinite(z) && z > 0.0) total *= z;
        }

        const next = JS_GetPropertyStr(ctx, cur, "parentElement");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsFloat(total);
}

@c fn qjs_element_get_attributes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let map_obj = JS_GetPropertyStr(ctx, this_val, "_attributesMap");
    if (!extIsTruthy(ctx, map_obj)) {
        JS_FreeValue(ctx, map_obj);
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const factory = JS_GetPropertyStr(ctx, global, "__capsurf_createNamedNodeMap");
        defer JS_FreeValue(ctx, factory);
        if (!JS_IsFunction(ctx, factory)) return jsUndefined();
        let cargs: [1]JSValue = [this_val];
        map_obj = unsafe { JS_Call(ctx, factory, jsUndefined(), 1, @ptrCast(&cargs[0])) };
        if (jsIsException(map_obj)) return map_obj;
        * = JS_SetPropertyStr(ctx, this_val, "_attributesMap", JS_DupValue(ctx, map_obj));
    } else {
        const sr = extCallMethod0(ctx, map_obj, "_sync");
        if (jsIsException(sr)) extClearExc(ctx);
        JS_FreeValue(ctx, sr);
    }
    return map_obj;
}

// ============================================================================
// id, className, PointerCapture, dir
// ============================================================================

fn extSyncAttrEntry(ctx: *JSContext, st: *ElementExtState, el: JSValue, attr_name: []const u8, val_str: JSValue, delete_if_empty: bool) {
    const sr = extCallMethod0(ctx, el, "_syncAttrs");
    if (jsIsException(sr)) extClearExc(ctx);
    JS_FreeValue(ctx, sr);

    const attrs_map = JS_GetPropertyStr(ctx, el, "_attrs");
    const attr_list = JS_GetPropertyStr(ctx, el, "_attrList");
    defer JS_FreeValue(ctx, attrs_map);
    defer JS_FreeValue(ctx, attr_list);

    const key = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, key);

    let is_empty = false;
    if (delete_if_empty) {
        is_empty = !extIsTruthy(ctx, val_str);
    }

    if (!is_empty) {
        const entry = extMakeAttrEntry(ctx, jsNewString(ctx, attr_name), JS_DupValue(ctx, val_str), jsNull(), jsNewString(ctx, attr_name), jsNull());
        if (attrs_map.tag == JS_TAG_OBJECT) {
            let sargs: [2]JSValue = [key, entry];
            const r = unsafe { JS_Call(ctx, st.map_set, attrs_map, 2, @ptrCast(&sargs[0])) };
            JS_FreeValue(ctx, r);
        }
        if (attr_list.tag == JS_TAG_OBJECT) {
            const len_v = JS_GetPropertyStr(ctx, attr_list, "length");
            const len = extGetInt32(ctx, len_v);
            JS_FreeValue(ctx, len_v);
            let found = false;
            let i: i32 = 0;
            while (i < len) : (i += 1) {
                const item = JS_GetPropertyUint32(ctx, attr_list, @as(u32, @intCast(i)));
                if (item.tag == JS_TAG_OBJECT) {
                    let nb: [64]u8 = [0; 64];
                    const nlen = extGetPropStringLen(ctx, item, "name", nb[0..]);
                    if (extAsciiEqIgnoreCase(nb[0..nlen], attr_name)) {
                        * = JS_SetPropertyStr(ctx, item, "value", JS_DupValue(ctx, val_str));
                        found = true;
                        JS_FreeValue(ctx, item);
                        break;
                    }
                }
                JS_FreeValue(ctx, item);
            }
            if (!found) {
                * = JS_SetPropertyUint32(ctx, attr_list, @as(u32, @intCast(len)), JS_DupValue(ctx, entry));
            }
        }
        JS_FreeValue(ctx, entry);
    } else {
        if (attrs_map.tag == JS_TAG_OBJECT) {
            let dargs: [1]JSValue = [key];
            const r = unsafe { JS_Call(ctx, st.map_delete, attrs_map, 1, @ptrCast(&dargs[0])) };
            JS_FreeValue(ctx, r);
        }
        if (attr_list.tag == JS_TAG_OBJECT) {
            const len_v = JS_GetPropertyStr(ctx, attr_list, "length");
            const len = extGetInt32(ctx, len_v);
            JS_FreeValue(ctx, len_v);
            let i: i32 = 0;
            while (i < len) : (i += 1) {
                const item = JS_GetPropertyUint32(ctx, attr_list, @as(u32, @intCast(i)));
                if (item.tag == JS_TAG_OBJECT) {
                    let nb: [64]u8 = [0; 64];
                    const nlen = extGetPropStringLen(ctx, item, "name", nb[0..]);
                    if (extAsciiEqIgnoreCase(nb[0..nlen], attr_name)) {
                        let spargs: [2]JSValue = [jsInt(i), jsInt(1)];
                        const sr2 = unsafe { JS_Call(ctx, st.array_splice, attr_list, 2, @ptrCast(&spargs[0])) };
                        JS_FreeValue(ctx, sr2);
                        JS_FreeValue(ctx, item);
                        break;
                    }
                }
                JS_FreeValue(ctx, item);
            }
        }
    }

    const amap = JS_GetPropertyStr(ctx, el, "_attributesMap");
    if (extIsTruthy(ctx, amap)) {
        const sr3 = extCallMethod0(ctx, amap, "_sync");
        if (jsIsException(sr3)) extClearExc(ctx);
        JS_FreeValue(ctx, sr3);
    }
    JS_FreeValue(ctx, amap);
}

fn extGetOldAttrOrNull(ctx: *JSContext, el: JSValue, attr_name: []const u8): JSValue {
    const k = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, k);
    const has_v = extCallMethod1(ctx, el, "hasAttribute", k);
    const has = !jsIsException(has_v) && extIsTruthy(ctx, has_v);
    if (jsIsException(has_v)) extClearExc(ctx);
    JS_FreeValue(ctx, has_v);
    if (!has) return jsNull();
    const val = extCallMethod1(ctx, el, "getAttribute", k);
    if (jsIsException(val)) {
        extClearExc(ctx);
        JS_FreeValue(ctx, val);
        return jsNull();
    }
    return if (jsIsUndefined(val)) jsNull() else val;
}

fn extNotifyAttrMutation(ctx: *JSContext, el: JSValue, attr_name: []const u8, old_val: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const nm = JS_GetPropertyStr(ctx, global, "notifyMutation");
    const mr_factory = JS_GetPropertyStr(ctx, global, "__capsurf_createMutationRecord");
    const mr_set = JS_GetPropertyStr(ctx, global, "__capsurf_mrSetField");
    defer JS_FreeValue(ctx, nm);
    defer JS_FreeValue(ctx, mr_factory);
    defer JS_FreeValue(ctx, mr_set);
    if (!JS_IsFunction(ctx, nm) || !JS_IsFunction(ctx, mr_factory)) return;

    const kind = jsNewString(ctx, "attributes");
    let cargs: [2]JSValue = [kind, el];
    const rec = unsafe { JS_Call(ctx, mr_factory, global, 2, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, kind);
    if (jsIsException(rec)) {
        extClearExc(ctx);
        JS_FreeValue(ctx, rec);
        return;
    }
    if (JS_IsFunction(ctx, mr_set)) {
        const k_an = jsNewString(ctx, "attributeName");
        const v_an = jsNewString(ctx, attr_name);
        let a1: [3]JSValue = [rec, k_an, v_an];
        const r1 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a1[0])) };
        JS_FreeValue(ctx, k_an);
        JS_FreeValue(ctx, v_an);
        if (jsIsException(r1)) extClearExc(ctx) else JS_FreeValue(ctx, r1);
        const k_ns = jsNewString(ctx, "attributeNamespace");
        let a2: [3]JSValue = [rec, k_ns, jsNull()];
        const r2 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a2[0])) };
        JS_FreeValue(ctx, k_ns);
        if (jsIsException(r2)) extClearExc(ctx) else JS_FreeValue(ctx, r2);
        const k_ov = jsNewString(ctx, "oldValue");
        let a3: [3]JSValue = [rec, k_ov, old_val];
        const r3 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a3[0])) };
        JS_FreeValue(ctx, k_ov);
        if (jsIsException(r3)) extClearExc(ctx) else JS_FreeValue(ctx, r3);
    }
    let margs: [1]JSValue = [rec];
    const mres = unsafe { JS_Call(ctx, nm, global, 1, @ptrCast(&margs[0])) };
    if (jsIsException(mres)) extClearExc(ctx);
    JS_FreeValue(ctx, mres);
    JS_FreeValue(ctx, rec);
}

fn extNotifyCeAttrChanged(ctx: *JSContext, el: JSValue, attr_name: []const u8, old_val: JSValue, new_val: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, "notifyCustomElementAttributeChanged");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    const name_js = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, name_js);
    const ns_js = jsNull();
    let args: [5]JSValue = [el, name_js, old_val, new_val, ns_js];
    const r = unsafe { JS_Call(ctx, fn_val, global, 5, @ptrCast(&args[0])) };
    if (jsIsException(r)) extClearExc(ctx);
    JS_FreeValue(ctx, r);
}

@c fn qjs_element_get_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getExtState(ctx) orelse return jsNewString(ctx, "");
    if (JS_IsFunction(ctx, st.orig_id_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        return unsafe { JS_Call(ctx, st.orig_id_get, this_val, 0, @ptrCast(&dummy[0])) };
    }
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getExtState(ctx) orelse return jsUndefined();
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const old_val = extGetOldAttrOrNull(ctx, this_val, "id");
    defer JS_FreeValue(ctx, old_val);
    if (JS_IsFunction(ctx, st.orig_id_set)) {
        let sargs: [1]JSValue = [v];
        const r = unsafe { JS_Call(ctx, st.orig_id_set, this_val, 1, @ptrCast(&sargs[0])) };
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }
    const str_val = extToStringVal(ctx, v);
    defer JS_FreeValue(ctx, str_val);
    extSyncAttrEntry(ctx, st, this_val, "id", str_val, false);
    extNotifyAttrMutation(ctx, this_val, "id", old_val);
    extNotifyCeAttrChanged(ctx, this_val, "id", old_val, str_val);

    const ic = JS_GetPropertyStr(ctx, this_val, "isConnected");
    const is_conn = extIsTruthy(ctx, ic);
    JS_FreeValue(ctx, ic);
    if (is_conn) {
        const global = JS_GetGlobalObject(ctx);
        const sng = JS_GetPropertyStr(ctx, global, "__capsurf_syncNamedGlobals");
        if (JS_IsFunction(ctx, sng)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, sng, global, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(r)) extClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, sng);
        JS_FreeValue(ctx, global);
    }
    return jsUndefined();
}

@c fn qjs_element_set_pointer_capture(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const st = getExtState(ctx) orelse return jsUndefined();
    const pid = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const num = extGetFloat64(ctx, pid);
    let gargs: [1]JSValue = [this_val];
    let set_obj = unsafe { JS_Call(ctx, st.wm_get, st.pointer_captures_wm, 1, @ptrCast(&gargs[0])) };
    if (!extIsTruthy(ctx, set_obj)) {
        JS_FreeValue(ctx, set_obj);
        let dummy: [1]JSValue = [jsUndefined()];
        set_obj = unsafe { JS_CallConstructor(ctx, st.set_ctor, 0, @ptrCast(&dummy[0])) };
        let sargs: [2]JSValue = [this_val, set_obj];
        const sr = unsafe { JS_Call(ctx, st.wm_set, st.pointer_captures_wm, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, sr);
    }
    defer JS_FreeValue(ctx, set_obj);
    let aargs: [1]JSValue = [jsFloat(num)];
    const ar = unsafe { JS_Call(ctx, st.set_add, set_obj, 1, @ptrCast(&aargs[0])) };
    JS_FreeValue(ctx, ar);
    return jsUndefined();
}

@c fn qjs_element_release_pointer_capture(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const st = getExtState(ctx) orelse return jsUndefined();
    const pid = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const num = extGetFloat64(ctx, pid);
    let gargs: [1]JSValue = [this_val];
    const set_obj = unsafe { JS_Call(ctx, st.wm_get, st.pointer_captures_wm, 1, @ptrCast(&gargs[0])) };
    defer JS_FreeValue(ctx, set_obj);
    if (extIsTruthy(ctx, set_obj)) {
        let dargs: [1]JSValue = [jsFloat(num)];
        const dr = unsafe { JS_Call(ctx, st.set_delete, set_obj, 1, @ptrCast(&dargs[0])) };
        JS_FreeValue(ctx, dr);
    }
    return jsUndefined();
}

@c fn qjs_element_has_pointer_capture(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const st = getExtState(ctx) orelse return jsBool(false);
    const pid = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const num = extGetFloat64(ctx, pid);
    let gargs: [1]JSValue = [this_val];
    const set_obj = unsafe { JS_Call(ctx, st.wm_get, st.pointer_captures_wm, 1, @ptrCast(&gargs[0])) };
    defer JS_FreeValue(ctx, set_obj);
    if (!extIsTruthy(ctx, set_obj)) return jsBool(false);
    let hargs: [1]JSValue = [jsFloat(num)];
    const hr = unsafe { JS_Call(ctx, st.set_has, set_obj, 1, @ptrCast(&hargs[0])) };
    const b = extIsTruthy(ctx, hr);
    JS_FreeValue(ctx, hr);
    return jsBool(b);
}

@c fn qjs_element_get_class_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!extIsHtmlElement(ctx, this_val)) {
        const cached = JS_GetPropertyStr(ctx, this_val, "_svgClassName");
        if (extIsTruthy(ctx, cached)) return cached;
        JS_FreeValue(ctx, cached);

        const st = getExtState(ctx) orelse return jsUndefined();
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const svg_ctor = JS_GetPropertyStr(ctx, global, "SVGAnimatedString");
        defer JS_FreeValue(ctx, svg_ctor);
        const svg_proto = JS_GetPropertyStr(ctx, svg_ctor, "prototype");
        defer JS_FreeValue(ctx, svg_proto);
        let cargs: [1]JSValue = [svg_proto];
        const anim_str = unsafe { JS_Call(ctx, st.obj_create, jsUndefined(), 1, @ptrCast(&cargs[0])) };
        if (jsIsException(anim_str)) return anim_str;
        * = JS_SetPropertyStr(ctx, anim_str, "_element", JS_DupValue(ctx, this_val));
        * = JS_SetPropertyStr(ctx, this_val, "_svgClassName", JS_DupValue(ctx, anim_str));
        return anim_str;
    }

    const st = getExtState(ctx) orelse return jsNewString(ctx, "");
    if (JS_IsFunction(ctx, st.orig_cls_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_Call(ctx, st.orig_cls_get, this_val, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) {
            extClearExc(ctx);
        } else {
            return res;
        }
    }
    const cls_k = jsNewString(ctx, "class");
    defer JS_FreeValue(ctx, cls_k);
    const v = extCallMethod1(ctx, this_val, "getAttribute", cls_k);
    if (jsIsException(v)) {
        extClearExc(ctx);
        return jsNewString(ctx, "");
    }
    if (extIsTruthy(ctx, v)) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_class_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const snap = extCallGlobal1(ctx, "__capsurf_ensureBeforeChangeSnapshot", this_val);
    if (jsIsException(snap)) extClearExc(ctx);
    JS_FreeValue(ctx, snap);

    let v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let v_owned = false;
    if (!extIsHtmlElement(ctx, this_val) && v.tag == JS_TAG_OBJECT) {
        const bv = JS_GetPropertyStr(ctx, v, "baseVal");
        if (!jsIsUndefined(bv)) {
            v = bv;
            v_owned = true;
        } else {
            JS_FreeValue(ctx, bv);
        }
    }
    defer if (v_owned) JS_FreeValue(ctx, v);

    const st = getExtState(ctx) orelse return jsUndefined();
    const old_val = extGetOldAttrOrNull(ctx, this_val, "class");
    defer JS_FreeValue(ctx, old_val);
    if (JS_IsFunction(ctx, st.orig_cls_set)) {
        let sargs: [1]JSValue = [v];
        const r = unsafe { JS_Call(ctx, st.orig_cls_set, this_val, 1, @ptrCast(&sargs[0])) };
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }

    const global = JS_GetGlobalObject(ctx);
    const ep = JS_GetPropertyStr(ctx, global, "__capsurf_domMutationEpoch");
    const ep_n = extGetInt32(ctx, ep);
    JS_FreeValue(ctx, ep);
    * = JS_SetPropertyStr(ctx, global, "__capsurf_domMutationEpoch", jsInt(ep_n + 1));
    JS_FreeValue(ctx, global);

    const str_val = extToStringVal(ctx, v);
    defer JS_FreeValue(ctx, str_val);
    extSyncAttrEntry(ctx, st, this_val, "class", str_val, false);
    extNotifyAttrMutation(ctx, this_val, "class", old_val);
    extNotifyCeAttrChanged(ctx, this_val, "class", old_val, str_val);

    const ncs = extCallGlobal1(ctx, "__capsurf_notifyCssStyleChange", this_val);
    if (jsIsException(ncs)) extClearExc(ctx);
    JS_FreeValue(ctx, ncs);
    return jsUndefined();
}

fn extGetElementDirAttr(ctx: *JSContext, el: JSValue): []const u8 {
    if (el.tag != JS_TAG_OBJECT) return "";
    const nt_v = JS_GetPropertyStr(ctx, el, "nodeType");
    const nt = extGetInt32(ctx, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt != 1) return "";

    const arg_s = jsNewString(ctx, "dir");
    defer JS_FreeValue(ctx, arg_s);
    const raw = extCallMethod1(ctx, el, "getAttribute", arg_s);
    defer JS_FreeValue(ctx, raw);
    if (jsIsException(raw)) {
        extClearExc(ctx);
        return "";
    }
    if (!extIsTruthy(ctx, raw)) return "";

    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, raw, 0);
    if (ptr == null) return "";
    defer JS_FreeCString(ctx, ptr);
    let buf: [32]u8 = [0; 32];
    const trimmed = extAsciiTrim(unsafe { ptr.?[0..len] });
    if (trimmed.len > buf.len) return "";
    const low = extAsciiLowerBuf(trimmed, buf[0..]);
    if (std.mem.eql(u8, low, "ltr")) return "ltr";
    if (std.mem.eql(u8, low, "rtl")) return "rtl";
    if (std.mem.eql(u8, low, "auto")) return "auto";
    return "";
}

@c fn qjs_element_get_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return jsNewString(ctx, extGetElementDirAttr(ctx, this_val));
}

@c fn qjs_element_set_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const dir_s = jsNewString(ctx, "dir");
    const val_s = if (jsIsNull(v) || jsIsUndefined(v)) jsNewString(ctx, "") else extToStringVal(ctx, v);
    defer JS_FreeValue(ctx, dir_s);
    defer JS_FreeValue(ctx, val_s);
    const r = extCallMethod2(ctx, this_val, "setAttribute", dir_s, val_s);
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

// ============================================================================
// matches, webkitMatchesSelector, closest
// ============================================================================

fn extIsIdentChar(ch: u8): bool {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
}

fn extIsIdentStart(ch: u8): bool {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_' || ch == '-';
}

fn extValidateDirPseudos(s: []const u8): bool {
    let i: usize = 0;
    while (i + 5 <= s.len) : (i += 1) {
        if (extAsciiEqIgnoreCase(s[i .. i + 5], ":dir(")) {
            let j = i + 5;
            while (j < s.len && s[j] != ')') : (j += 1) {}
            if (j < s.len && s[j] == ')') {
                const inner = extAsciiTrim(s[i + 5 .. j]);
                if (inner.len == 0 || !extIsIdentStart(inner[0])) return false;
                let k: usize = 1;
                while (k < inner.len) : (k += 1) {
                    if (!extIsIdentChar(inner[k])) return false;
                }
                i = j;
            }
        }
    }
    return true;
}

fn extMatchStandaloneDir(s: []const u8): ([]const u8)? {
    if (s.len < 6) return null;
    if (!extAsciiEqIgnoreCase(s[0..5], ":dir(") || s[s.len - 1] != ')') return null;
    const inner = extAsciiTrim(s[5 .. s.len - 1]);
    if (inner.len == 0) return null;
    let k: usize = 0;
    while (k < inner.len) : (k += 1) {
        if (!extIsIdentChar(inner[k])) return null;
    }
    if (extAsciiEqIgnoreCase(inner, "ltr")) return "ltr";
    if (extAsciiEqIgnoreCase(inner, "rtl")) return "rtl";
    return "other";
}

fn extHasComplexPseudo(s: []const u8): bool {
    const names: [22][]const u8 = [
        "is", "where", "has", "not", "scope", "defined", "state", "dir",
        "valid", "invalid", "first-child", "last-child", "only-child",
        "first-of-type", "last-of-type", "only-of-type", "nth-",
        "checked", "indeterminate", "enabled", "disabled", "target",
    ];
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == ':') {
            const rest = s[i + 1 ..];
            for (nm of names) {
                if (rest.len >= nm.len && extAsciiEqIgnoreCase(rest[0..nm.len], nm)) {
                    return true;
                }
            }
        }
    }
    return false;
}

fn extHasComplexAttrEscape(s: []const u8): bool {
    let has_bracket = false;
    let has_special = false;
    for (ch of s) {
        if (ch == '[') has_bracket = true;
        if (ch == '\\' || ch == 0 || ch >= 0x80) has_special = true;
    }
    return has_bracket && has_special;
}

fn extHasSpecialChar(s: []const u8): bool {
    for (ch of s) {
        if (ch == '\\' || ch == 0 || ch >= 0x80) return true;
    }
    return false;
}

fn extHasScopePseudo(s: []const u8): bool {
    let i: usize = 0;
    while (i + 6 <= s.len) : (i += 1) {
        if (extAsciiEqIgnoreCase(s[i .. i + 6], ":scope")) {
            if (i + 6 == s.len) return true;
            const next = s[i + 6];
            if (!extIsIdentChar(next) && next < 0x80) return true;
        }
    }
    return false;
}

fn extIsSyntaxErrorExc(ctx: *JSContext): bool {
    const exc = JS_GetException(ctx);
    let is_syn = false;
    if (exc.tag == JS_TAG_OBJECT) {
        let nb: [64]u8 = [0; 64];
        const n = extGetPropStringAlloc(ctx, exc, "name", nb[0..]);
        is_syn = std.mem.eql(u8, n, "SyntaxError");
    }
    if (is_syn) {
        * = JS_Throw(ctx, exc);
    } else {
        JS_FreeValue(ctx, exc);
    }
    return is_syn;
}

fn extIsElementTarget(ctx: *JSContext, el: JSValue): bool {
    const conn_v = JS_GetPropertyStr(ctx, el, "isConnected");
    const is_conn = if (jsIsUndefined(conn_v)) true else extIsTruthy(ctx, conn_v);
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return false;

    const doc = extGetDoc(ctx, el);
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return false;

    let loc = JS_GetPropertyStr(ctx, doc, "location");
    if (loc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, loc);
        const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
        if (dv.tag == JS_TAG_OBJECT) {
            loc = JS_GetPropertyStr(ctx, dv, "location");
        } else {
            loc = jsNull();
        }
        JS_FreeValue(ctx, dv);
    }
    defer JS_FreeValue(ctx, loc);

    let hash_v = if (loc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, loc, "hash") else jsUndefined();
    defer JS_FreeValue(ctx, hash_v);
    let url_v = jsUndefined();
    defer JS_FreeValue(ctx, url_v);

    let frag: []const u8 = "";
    let hptr: ([*]const u8)? = null;
    defer {
        if (hp := hptr) JS_FreeCString(ctx, hp);
    }
    if (hash_v.tag == JS_TAG_STRING) {
        let hlen: usize = 0;
        hptr = JS_ToCStringLen2(ctx, &hlen, hash_v, 0);
        if (hp := hptr) {
            const hash_s = unsafe { hp[0..hlen] };
            if (hash_s.len > 1 && hash_s[0] == '#') {
                frag = hash_s[1..];
            }
        }
    }
    if (frag.len == 0) {
        url_v = JS_GetPropertyStr(ctx, doc, "URL");
        if (url_v.tag != JS_TAG_STRING) {
            JS_FreeValue(ctx, url_v);
            url_v = JS_GetPropertyStr(ctx, doc, "documentURI");
        }
        if (url_v.tag == JS_TAG_STRING) {
            if (hp := hptr) {
                JS_FreeCString(ctx, hp);
                hptr = null;
            }
            let ulen: usize = 0;
            hptr = JS_ToCStringLen2(ctx, &ulen, url_v, 0);
            if (hp := hptr) {
                const url_s = unsafe { hp[0..ulen] };
                if (hash_pos := extIndexOfChar(url_s, '#')) {
                    if (hash_pos + 1 < url_s.len) {
                        frag = url_s[hash_pos + 1 ..];
                    }
                }
            }
        }
    }
    if (frag.len == 0) return false;

    let id_buf: [256]u8 = [0; 256];
    const id_s = extGetPropStringAlloc(ctx, el, "id", id_buf[0..]);
    if (id_s.len > 0 && std.mem.eql(u8, id_s, frag)) return true;

    let tag_buf: [64]u8 = [0; 64];
    const ln = extGetPropStringAlloc(ctx, el, "localName", tag_buf[0..]);
    if (extAsciiEqIgnoreCase(ln, "a")) {
        let name_buf: [256]u8 = [0; 256];
        const name_s = extGetPropStringAlloc(ctx, el, "name", name_buf[0..]);
        if (name_s.len > 0 && std.mem.eql(u8, name_s, frag)) return true;
        const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
        if (JS_IsFunction(ctx, ga)) {
            const nk = jsNewString(ctx, "name");
            let nargs: [1]JSValue = [nk];
            const nv = unsafe { JS_Call(ctx, ga, el, 1, @ptrCast(&nargs[0])) };
            JS_FreeValue(ctx, nk);
            JS_FreeValue(ctx, ga);
            if (!jsIsException(nv) && nv.tag == JS_TAG_STRING) {
                let nlen: usize = 0;
                const nptr = JS_ToCStringLen2(ctx, &nlen, nv, 0);
                if (nptr != null) {
                    const eq = std.mem.eql(u8, unsafe { nptr.?[0..nlen] }, frag);
                    JS_FreeCString(ctx, nptr);
                    JS_FreeValue(ctx, nv);
                    if (eq) return true;
                } else {
                    JS_FreeValue(ctx, nv);
                }
            } else {
                if (jsIsException(nv)) extClearExc(ctx);
                JS_FreeValue(ctx, nv);
            }
        } else {
            JS_FreeValue(ctx, ga);
        }
    }
    return false;
}

@c fn qjs_element_matches(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'matches' on 'Element': 1 argument required, but only 0 present.");
    }
    const st = getExtState(ctx) orelse return jsBool(false);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let selector = extToStringVal(ctx, unsafe { argv[0] });
    const val_fn = JS_GetPropertyStr(ctx, global, "validateSelector");
    if (JS_IsFunction(ctx, val_fn)) {
        let vargs: [1]JSValue = [selector];
        const vr = unsafe { JS_Call(ctx, val_fn, global, 1, @ptrCast(&vargs[0])) };
        JS_FreeValue(ctx, selector);
        JS_FreeValue(ctx, val_fn);
        if (jsIsException(vr)) return vr;
        selector = vr;
    } else {
        JS_FreeValue(ctx, val_fn);
    }

    const strip_fn = JS_GetPropertyStr(ctx, global, "stripPseudoElementSelectors");
    if (JS_IsFunction(ctx, strip_fn)) {
        const s_arg = extToStringVal(ctx, selector);
        let sargs: [1]JSValue = [s_arg];
        const sr = unsafe { JS_Call(ctx, strip_fn, global, 1, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, s_arg);
        JS_FreeValue(ctx, strip_fn);
        if (jsIsException(sr)) {
            JS_FreeValue(ctx, selector);
            return sr;
        }
        JS_FreeValue(ctx, selector);
        selector = sr;
        if (!extIsTruthy(ctx, selector)) {
            JS_FreeValue(ctx, selector);
            return jsBool(false);
        }
    } else {
        JS_FreeValue(ctx, strip_fn);
    }
    defer JS_FreeValue(ctx, selector);

    const s_val = extToStringVal(ctx, selector);
    defer JS_FreeValue(ctx, s_val);
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, s_val, 0);
    if (sptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, sptr);
    const s = extAsciiTrim(unsafe { sptr.?[0..slen] });

    if (!extValidateDirPseudos(s)) {
        return webidlThrowDOMException(ctx, "The provided selector is invalid.", "SyntaxError");
    }

    if (dir_target := extMatchStandaloneDir(s)) {
        if (std.mem.eql(u8, dir_target, "other")) return jsBool(false);
        const actual = extCallGlobal1(ctx, "__capsurf_getNodeDirectionality", this_val);
        if (jsIsException(actual)) return actual;
        defer JS_FreeValue(ctx, actual);
        let alen: usize = 0;
        const aptr = JS_ToCStringLen2(ctx, &alen, actual, 0);
        if (aptr == null) return jsBool(false);
        defer JS_FreeCString(ctx, aptr);
        return jsBool(std.mem.eql(u8, unsafe { aptr.?[0..alen] }, dir_target));
    }

    if (extContainsAsciiIgnoreCase(s, "::slotted(") && std.mem.indexOf(u8, s, ":not(") == null) {
        return jsBool(false);
    }

    if (std.mem.eql(u8, s, ":checked")) {
        let tbuf: [32]u8 = [0; 32];
        const raw_tag = extGetPropStringAlloc(ctx, this_val, "tagName", tbuf[0..]);
        if (extAsciiEqIgnoreCase(raw_tag, "OPTION")) {
            const sel = JS_GetPropertyStr(ctx, this_val, "selected");
            const b2 = extIsTruthy(ctx, sel);
            JS_FreeValue(ctx, sel);
            return jsBool(b2);
        }
        const chk = JS_GetPropertyStr(ctx, this_val, "checked");
        const b1 = extIsTruthy(ctx, chk);
        JS_FreeValue(ctx, chk);
        return jsBool(b1);
    }

    const has_amp = extIndexOfChar(s, '&') != null;
    const has_defined_pseudo = extContainsAsciiIgnoreCase(s, ":defined");
    if (JS_IsFunction(ctx, st.orig_matches) && !has_amp && !has_defined_pseudo) {
        let margs: [1]JSValue = [selector];
        const mr = unsafe { JS_Call(ctx, st.orig_matches, this_val, 1, @ptrCast(&margs[0])) };
        if (jsIsException(mr)) {
            if (extIsSyntaxErrorExc(ctx)) return jsException();
        } else {
            const matched = extIsTruthy(ctx, mr);
            JS_FreeValue(ctx, mr);
            if (matched) return jsBool(true);
            const root_node = extCallMethod0(ctx, this_val, "getRootNode");
            let has_host = false;
            if (root_node.tag == JS_TAG_OBJECT) {
                const hv = JS_GetPropertyStr(ctx, root_node, "host");
                has_host = extIsTruthy(ctx, hv);
                JS_FreeValue(ctx, hv);
            }
            JS_FreeValue(ctx, root_node);
            if (!has_host && !extHasComplexAttrEscape(s) && !extHasComplexPseudo(s) && !extHasSpecialChar(s)) {
                return jsBool(false);
            }
        }
    }

    const matches_el_sel = JS_GetPropertyStr(ctx, global, "matchesElementSelector");
    defer JS_FreeValue(ctx, matches_el_sel);
    const has_mes = JS_IsFunction(ctx, matches_el_sel);

    if ((has_amp || extContainsAsciiIgnoreCase(s, ":target")) && has_mes) {
        const doc = extGetDoc(ctx, this_val);
        const sr = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "documentElement") else jsNull();
        JS_FreeValue(ctx, doc);
        defer JS_FreeValue(ctx, sr);
        const s_js = jsNewString(ctx, s);
        let args4: [4]JSValue = [this_val, s_js, sr, jsBool(true)];
        const res = unsafe { JS_Call(ctx, matches_el_sel, global, 4, @ptrCast(&args4[0])) };
        JS_FreeValue(ctx, s_js);
        return res;
    }

    if (std.mem.eql(u8, s, ":disabled")) {
        return extCallGlobal1(ctx, "__capsurf_isElementActuallyDisabled", this_val);
    }
    if (std.mem.eql(u8, s, ":enabled")) {
        if (!extIsElementCanBeDisabled(ctx, this_val)) return jsBool(false);
        const dis = extCallGlobal1(ctx, "__capsurf_isElementActuallyDisabled", this_val);
        if (jsIsException(dis)) return dis;
        const b = !extIsTruthy(ctx, dis);
        JS_FreeValue(ctx, dis);
        return jsBool(b);
    }
    if (std.mem.eql(u8, s, ":focus")) {
        const doc = JS_GetPropertyStr(ctx, global, "document");
        defer JS_FreeValue(ctx, doc);
        if (doc.tag != JS_TAG_OBJECT) return jsBool(false);
        const ae1 = JS_GetPropertyStr(ctx, doc, "_activeElement");
        const ae2 = JS_GetPropertyStr(ctx, doc, "activeElement");
        const ok = extIsSameObj(ae1, this_val) || extIsSameObj(ae2, this_val);
        JS_FreeValue(ctx, ae1);
        JS_FreeValue(ctx, ae2);
        return jsBool(ok);
    }
    if (s.len >= 6 && std.mem.eql(u8, s[s.len - 6 ..], ":focus")) {
        const doc = extGetDoc(ctx, this_val);
        defer JS_FreeValue(ctx, doc);
        if (doc.tag != JS_TAG_OBJECT) return jsBool(false);
        const ae1 = JS_GetPropertyStr(ctx, doc, "_activeElement");
        const ae2 = JS_GetPropertyStr(ctx, doc, "activeElement");
        const is_foc = extIsSameObj(ae1, this_val) || extIsSameObj(ae2, this_val);
        JS_FreeValue(ctx, ae1);
        JS_FreeValue(ctx, ae2);
        if (!is_foc) return jsBool(false);
        const base = extAsciiTrim(s[0 .. s.len - 6]);
        if (base.len == 0 || std.mem.eql(u8, base, "*")) return jsBool(true);
        const base_js = jsNewString(ctx, base);
        defer JS_FreeValue(ctx, base_js);
        return extCallMethod1(ctx, this_val, "matches", base_js);
    }
    if (std.mem.eql(u8, s, ":target")) {
        return jsBool(extIsElementTarget(ctx, this_val));
    }
    if (s.len >= 7 && std.mem.eql(u8, s[s.len - 7 ..], ":target")) {
        if (!extIsElementTarget(ctx, this_val)) return jsBool(false);
        const base = extAsciiTrim(s[0 .. s.len - 7]);
        if (base.len == 0 || std.mem.eql(u8, base, "*")) return jsBool(true);
        const base_js = jsNewString(ctx, base);
        defer JS_FreeValue(ctx, base_js);
        return extCallMethod1(ctx, this_val, "matches", base_js);
    }

    if (std.mem.eql(u8, s, "*")) return jsBool(true);
    if (s.len > 1 && s[0] == '#') {
        const id_k = jsNewString(ctx, "id");
        const id_v = extCallMethod1(ctx, this_val, "getAttribute", id_k);
        JS_FreeValue(ctx, id_k);
        defer JS_FreeValue(ctx, id_v);
        if (id_v.tag == JS_TAG_STRING) {
            let ilen: usize = 0;
            const iptr = JS_ToCStringLen2(ctx, &ilen, id_v, 0);
            if (iptr != null) {
                const eq = std.mem.eql(u8, unsafe { iptr.?[0..ilen] }, s[1..]);
                JS_FreeCString(ctx, iptr);
                if (eq) return jsBool(true);
            }
        }
    }
    if (s.len > 1 && s[0] == '.') {
        const cl = JS_GetPropertyStr(ctx, this_val, "classList");
        defer JS_FreeValue(ctx, cl);
        if (cl.tag == JS_TAG_OBJECT) {
            const cls_js = jsNewString(ctx, s[1..]);
            defer JS_FreeValue(ctx, cls_js);
            const has_v = extCallMethod1(ctx, cl, "contains", cls_js);
            if (jsIsException(has_v)) {
                extClearExc(ctx);
                JS_FreeValue(ctx, has_v);
            } else {
                const has_b = extIsTruthy(ctx, has_v);
                JS_FreeValue(ctx, has_v);
                if (has_b) return jsBool(true);
            }
        }
    }
    {
        let lbuf: [128]u8 = [0; 128];
        const ln = extGetPropStringAlloc(ctx, this_val, "localName", lbuf[0..]);
        if (ln.len > 0 && extAsciiEqIgnoreCase(s, ln)) return jsBool(true);
    }

    const grn = JS_GetPropertyStr(ctx, this_val, "getRootNode");
    let root = jsNull();
    if (JS_IsFunction(ctx, grn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        root = unsafe { JS_Call(ctx, grn, this_val, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(root)) {
            extClearExc(ctx);
            root = jsNull();
        }
    } else {
        root = extGetDoc(ctx, this_val);
    }
    JS_FreeValue(ctx, grn);
    defer JS_FreeValue(ctx, root);

    if (has_mes) {
        let scope_el = JS_DupValue(ctx, root);
        if (root.tag == JS_TAG_OBJECT) {
            const nt_v = JS_GetPropertyStr(ctx, root, "nodeType");
            const nt = extGetInt32(ctx, nt_v);
            JS_FreeValue(ctx, nt_v);
            if (nt == 9) {
                JS_FreeValue(ctx, scope_el);
                scope_el = JS_GetPropertyStr(ctx, root, "documentElement");
            }
        }
        defer JS_FreeValue(ctx, scope_el);
        const s_js = jsNewString(ctx, s);
        let args4: [4]JSValue = [this_val, s_js, scope_el, jsBool(true)];
        const res = unsafe { JS_Call(ctx, matches_el_sel, global, 4, @ptrCast(&args4[0])) };
        JS_FreeValue(ctx, s_js);
        if (jsIsException(res)) {
            if (extIsSyntaxErrorExc(ctx)) return jsException();
        } else {
            return res;
        }
    }

    if (root.tag == JS_TAG_OBJECT) {
        const qsa = JS_GetPropertyStr(ctx, root, "querySelectorAll");
        if (JS_IsFunction(ctx, qsa)) {
            const s_js = jsNewString(ctx, s);
            let qargs: [1]JSValue = [s_js];
            const list = unsafe { JS_Call(ctx, qsa, root, 1, @ptrCast(&qargs[0])) };
            JS_FreeValue(ctx, s_js);
            JS_FreeValue(ctx, qsa);
            if (jsIsException(list)) {
                if (extIsSyntaxErrorExc(ctx)) return jsException();
            } else {
                defer JS_FreeValue(ctx, list);
                const len_v = JS_GetPropertyStr(ctx, list, "length");
                const len = extGetInt32(ctx, len_v);
                JS_FreeValue(ctx, len_v);
                let i: i32 = 0;
                while (i < len) : (i += 1) {
                    const item = JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(i)));
                    const same = extIsSameObj(item, this_val);
                    JS_FreeValue(ctx, item);
                    if (same) return jsBool(true);
                }
            }
        } else {
            JS_FreeValue(ctx, qsa);
        }
    }

    return jsBool(false);
}

@c fn qjs_element_webkit_matches_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'webkitMatchesSelector' on 'Element': 1 argument required, but only 0 present.");
    }
    const s = extToStringVal(ctx, unsafe { argv[0] });
    defer JS_FreeValue(ctx, s);
    return extCallMethod1(ctx, this_val, "matches", s);
}

@c fn qjs_element_closest(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'closest' on 'Element': 1 argument required, but only 0 present.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let selector = JS_DupValue(ctx, unsafe { argv[0] });
    const val_fn = JS_GetPropertyStr(ctx, global, "validateSelector");
    if (JS_IsFunction(ctx, val_fn)) {
        let vargs: [1]JSValue = [selector];
        const vr = unsafe { JS_Call(ctx, val_fn, global, 1, @ptrCast(&vargs[0])) };
        JS_FreeValue(ctx, selector);
        JS_FreeValue(ctx, val_fn);
        if (jsIsException(vr)) return vr;
        selector = vr;
    } else {
        JS_FreeValue(ctx, val_fn);
    }

    const strip_fn = JS_GetPropertyStr(ctx, global, "stripPseudoElementSelectors");
    if (JS_IsFunction(ctx, strip_fn)) {
        const s_arg = extToStringVal(ctx, selector);
        let sargs: [1]JSValue = [s_arg];
        const sr = unsafe { JS_Call(ctx, strip_fn, global, 1, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, s_arg);
        JS_FreeValue(ctx, strip_fn);
        if (jsIsException(sr)) {
            JS_FreeValue(ctx, selector);
            return sr;
        }
        JS_FreeValue(ctx, selector);
        selector = sr;
        if (!extIsTruthy(ctx, selector)) {
            JS_FreeValue(ctx, selector);
            return jsNull();
        }
    } else {
        JS_FreeValue(ctx, strip_fn);
    }
    defer JS_FreeValue(ctx, selector);

    const s_val = extToStringVal(ctx, selector);
    defer JS_FreeValue(ctx, s_val);
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, s_val, 0);
    if (sptr == null) return jsNull();
    defer JS_FreeCString(ctx, sptr);
    const s = extAsciiTrim(unsafe { sptr.?[0..slen] });
    const s_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, s_js);

    const matches_el_sel = JS_GetPropertyStr(ctx, global, "matchesElementSelector");
    defer JS_FreeValue(ctx, matches_el_sel);
    const use_scope_match = JS_IsFunction(ctx, matches_el_sel) && extHasScopePseudo(s);

    let curr = JS_DupValue(ctx, this_val);
    let depth: usize = 0;
    while (curr.tag == JS_TAG_OBJECT && depth < 10000) : (depth += 1) {
        const nt_v = JS_GetPropertyStr(ctx, curr, "nodeType");
        const nt = extGetInt32(ctx, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt != 1) break;

        if (use_scope_match) {
            let args4: [4]JSValue = [curr, s_js, this_val, jsBool(true)];
            const mr = unsafe { JS_Call(ctx, matches_el_sel, global, 4, @ptrCast(&args4[0])) };
            if (jsIsException(mr)) {
                JS_FreeValue(ctx, curr);
                return mr;
            }
            const ok = extIsTruthy(ctx, mr);
            JS_FreeValue(ctx, mr);
            if (ok) return curr;
        } else {
            const mfn = JS_GetPropertyStr(ctx, curr, "matches");
            if (JS_IsFunction(ctx, mfn)) {
                let margs: [1]JSValue = [s_js];
                const mr = unsafe { JS_Call(ctx, mfn, curr, 1, @ptrCast(&margs[0])) };
                JS_FreeValue(ctx, mfn);
                if (jsIsException(mr)) {
                    JS_FreeValue(ctx, curr);
                    return mr;
                }
                const ok = extIsTruthy(ctx, mr);
                JS_FreeValue(ctx, mr);
                if (ok) return curr;
            } else {
                JS_FreeValue(ctx, mfn);
            }
        }

        const next = JS_GetPropertyStr(ctx, curr, "parentElement");
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    return jsNull();
}

// ============================================================================
// role, ARIA_STRING_PROPS, ariaActiveDescendantElement, ARIA_ELEMENTS_PROPS
// ============================================================================

@c fn qjs_element_get_role(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ga = JS_GetPropertyStr(ctx, this_val, "getAttribute");
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return jsNull();
    const arg_s = jsNewString(ctx, "role");
    defer JS_FreeValue(ctx, arg_s);
    let args: [1]JSValue = [arg_s];
    return unsafe { JS_Call(ctx, ga, this_val, 1, @ptrCast(&args[0])) };
}

@c fn qjs_element_set_role(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const arg_s = jsNewString(ctx, "role");
    defer JS_FreeValue(ctx, arg_s);
    if (jsIsNull(v) || jsIsUndefined(v)) {
        const ra = JS_GetPropertyStr(ctx, this_val, "removeAttribute");
        defer JS_FreeValue(ctx, ra);
        if (JS_IsFunction(ctx, ra)) {
            let args: [1]JSValue = [arg_s];
            const r = unsafe { JS_Call(ctx, ra, this_val, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
    } else {
        const sa = JS_GetPropertyStr(ctx, this_val, "setAttribute");
        defer JS_FreeValue(ctx, sa);
        if (JS_IsFunction(ctx, sa)) {
            const val_s = extToStringVal(ctx, v);
            let args: [2]JSValue = [arg_s, val_s];
            const r = unsafe { JS_Call(ctx, sa, this_val, 2, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, val_s);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

fn extAriaReflectEnum(ctx: *JSContext, attr_name: []const u8, raw: JSValue): JSValue {
    const is_missing = jsIsNull(raw) || jsIsUndefined(raw);
    let val_len: usize = 0;
    let val_ptr: ([*]const u8)? = null;
    if (!is_missing) {
        val_ptr = JS_ToCStringLen2(ctx, &val_len, raw, 0);
        if (val_ptr == null) {
            extClearExc(ctx);
            JS_FreeValue(ctx, raw);
            return jsNull();
        }
    }
    defer if (val_ptr != null) unsafe { JS_FreeCString(ctx, @ptrCast(val_ptr)); }
    const val: []const u8 = if (val_ptr != null) unsafe { val_ptr.?[0..val_len] } else "";

    // 20 WAI-ARIA enumerated attributes (per elements-aria-enumerated.js)
    if (std.mem.eql(u8, attr_name, "aria-atomic")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNull();
        if (std.ascii.eqlIgnoreCase(val, "true")) return jsNewString(ctx, "true");
        if (std.ascii.eqlIgnoreCase(val, "false")) return jsNewString(ctx, "false");
        return jsNewString(ctx, "false");
    }
    if (std.mem.eql(u8, attr_name, "aria-autocomplete")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNewString(ctx, "none");
        if (std.ascii.eqlIgnoreCase(val, "inline")) return jsNewString(ctx, "inline");
        if (std.ascii.eqlIgnoreCase(val, "list")) return jsNewString(ctx, "list");
        if (std.ascii.eqlIgnoreCase(val, "both")) return jsNewString(ctx, "both");
        return jsNewString(ctx, "none");
    }
    if (std.mem.eql(u8, attr_name, "aria-busy") ||
        std.mem.eql(u8, attr_name, "aria-disabled") ||
        std.mem.eql(u8, attr_name, "aria-hidden") ||
        std.mem.eql(u8, attr_name, "aria-modal") ||
        std.mem.eql(u8, attr_name, "aria-multiline") ||
        std.mem.eql(u8, attr_name, "aria-multiselectable") ||
        std.mem.eql(u8, attr_name, "aria-readonly") ||
        std.mem.eql(u8, attr_name, "aria-required")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNewString(ctx, "false");
        if (std.ascii.eqlIgnoreCase(val, "true")) return jsNewString(ctx, "true");
        return jsNewString(ctx, "false");
    }
    if (std.mem.eql(u8, attr_name, "aria-checked") ||
        std.mem.eql(u8, attr_name, "aria-pressed")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNull();
        if (std.ascii.eqlIgnoreCase(val, "true")) return jsNewString(ctx, "true");
        if (std.ascii.eqlIgnoreCase(val, "false")) return jsNewString(ctx, "false");
        if (std.ascii.eqlIgnoreCase(val, "mixed")) return jsNewString(ctx, "mixed");
        return jsNull();
    }
    if (std.mem.eql(u8, attr_name, "aria-expanded") ||
        std.mem.eql(u8, attr_name, "aria-selected")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNull();
        if (std.ascii.eqlIgnoreCase(val, "true")) return jsNewString(ctx, "true");
        if (std.ascii.eqlIgnoreCase(val, "false")) return jsNewString(ctx, "false");
        return jsNull();
    }
    if (std.mem.eql(u8, attr_name, "aria-orientation")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNull();
        if (std.ascii.eqlIgnoreCase(val, "horizontal")) return jsNewString(ctx, "horizontal");
        if (std.ascii.eqlIgnoreCase(val, "vertical")) return jsNewString(ctx, "vertical");
        return jsNull();
    }
    if (std.mem.eql(u8, attr_name, "aria-current")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNewString(ctx, "false");
        if (std.ascii.eqlIgnoreCase(val, "page")) return jsNewString(ctx, "page");
        if (std.ascii.eqlIgnoreCase(val, "step")) return jsNewString(ctx, "step");
        if (std.ascii.eqlIgnoreCase(val, "location")) return jsNewString(ctx, "location");
        if (std.ascii.eqlIgnoreCase(val, "date")) return jsNewString(ctx, "date");
        if (std.ascii.eqlIgnoreCase(val, "time")) return jsNewString(ctx, "time");
        if (std.ascii.eqlIgnoreCase(val, "false")) return jsNewString(ctx, "false");
        if (val.len == 0) return jsNewString(ctx, "false");
        return jsNewString(ctx, "true");
    }
    if (std.mem.eql(u8, attr_name, "aria-haspopup")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNull();
        if (std.ascii.eqlIgnoreCase(val, "true")) return jsNewString(ctx, "true");
        if (std.ascii.eqlIgnoreCase(val, "menu")) return jsNewString(ctx, "menu");
        if (std.ascii.eqlIgnoreCase(val, "dialog")) return jsNewString(ctx, "dialog");
        if (std.ascii.eqlIgnoreCase(val, "listbox")) return jsNewString(ctx, "listbox");
        if (std.ascii.eqlIgnoreCase(val, "tree")) return jsNewString(ctx, "tree");
        if (std.ascii.eqlIgnoreCase(val, "grid")) return jsNewString(ctx, "grid");
        return jsNewString(ctx, "false");
    }
    if (std.mem.eql(u8, attr_name, "aria-invalid")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNewString(ctx, "false");
        if (std.ascii.eqlIgnoreCase(val, "spelling")) return jsNewString(ctx, "spelling");
        if (std.ascii.eqlIgnoreCase(val, "grammar")) return jsNewString(ctx, "grammar");
        if (std.ascii.eqlIgnoreCase(val, "false")) return jsNewString(ctx, "false");
        if (val.len == 0) return jsNewString(ctx, "false");
        return jsNewString(ctx, "true");
    }
    if (std.mem.eql(u8, attr_name, "aria-live")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNewString(ctx, "off");
        if (std.ascii.eqlIgnoreCase(val, "polite")) return jsNewString(ctx, "polite");
        if (std.ascii.eqlIgnoreCase(val, "assertive")) return jsNewString(ctx, "assertive");
        return jsNewString(ctx, "off");
    }
    if (std.mem.eql(u8, attr_name, "aria-sort")) {
        JS_FreeValue(ctx, raw);
        if (is_missing) return jsNewString(ctx, "none");
        if (std.ascii.eqlIgnoreCase(val, "ascending")) return jsNewString(ctx, "ascending");
        if (std.ascii.eqlIgnoreCase(val, "descending")) return jsNewString(ctx, "descending");
        if (std.ascii.eqlIgnoreCase(val, "other")) return jsNewString(ctx, "other");
        return jsNewString(ctx, "none");
    }

    return raw;
}

@c fn qjs_aria_str_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ga = JS_GetPropertyStr(ctx, this_val, "getAttribute");
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return jsNull();
    const attr_js = unsafe { func_data[0] };
    let args: [1]JSValue = [attr_js];
    const raw = unsafe { JS_Call(ctx, ga, this_val, 1, @ptrCast(&args[0])) };
    if (jsIsException(raw)) return raw;
    let attr_len: usize = 0;
    const attr_ptr = JS_ToCStringLen2(ctx, &attr_len, attr_js, 0);
    if (attr_ptr == null) {
        extClearExc(ctx);
        return raw;
    }
    defer JS_FreeCString(ctx, attr_ptr);
    return extAriaReflectEnum(ctx, unsafe { attr_ptr.?[0..attr_len] }, raw);
}

@c fn qjs_aria_str_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const attr_js = unsafe { func_data[0] };
    if (jsIsNull(v) || jsIsUndefined(v)) {
        const ra = JS_GetPropertyStr(ctx, this_val, "removeAttribute");
        defer JS_FreeValue(ctx, ra);
        if (JS_IsFunction(ctx, ra)) {
            let args: [1]JSValue = [attr_js];
            const r = unsafe { JS_Call(ctx, ra, this_val, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
    } else {
        const sa = JS_GetPropertyStr(ctx, this_val, "setAttribute");
        defer JS_FreeValue(ctx, sa);
        if (JS_IsFunction(ctx, sa)) {
            const val_s = extToStringVal(ctx, v);
            let args: [2]JSValue = [attr_js, val_s];
            const r = unsafe { JS_Call(ctx, sa, this_val, 2, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, val_s);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

fn extFindElementByIdInSubtree(ctx: *JSContext, node: JSValue, id_key: JSValue, target_id: []const u8, depth: usize): JSValue {
    if (node.tag != JS_TAG_OBJECT || depth >= 512 || target_id.len == 0) return jsNull();

    const nt_v = JS_GetPropertyStr(ctx, node, "nodeType");
    const nt = extGetInt32(ctx, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt == 1) {
        const ga = JS_GetPropertyStr(ctx, node, "getAttribute");
        if (JS_IsFunction(ctx, ga)) {
            let args: [1]JSValue = [id_key];
            const id_val = unsafe { JS_Call(ctx, ga, node, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, ga);
            if (!jsIsException(id_val) && id_val.tag == JS_TAG_STRING) {
                let ilen: usize = 0;
                const iptr = JS_ToCStringLen2(ctx, &ilen, id_val, 0);
                if (iptr != null) {
                    const matched = std.mem.eql(u8, unsafe { iptr.?[0..ilen] }, target_id);
                    JS_FreeCString(ctx, iptr);
                    if (matched) {
                        JS_FreeValue(ctx, id_val);
                        return JS_DupValue(ctx, node);
                    }
                }
            } else if (jsIsException(id_val)) {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, id_val);
        } else {
            if (jsIsException(ga)) extClearExc(ctx);
            JS_FreeValue(ctx, ga);
        }
    }

    let child = JS_GetPropertyStr(ctx, node, "firstElementChild");
    let use_node_children = false;
    if (jsIsUndefined(child)) {
        JS_FreeValue(ctx, child);
        child = JS_GetPropertyStr(ctx, node, "firstChild");
        use_node_children = true;
    }
    while (child.tag == JS_TAG_OBJECT) {
        const found = extFindElementByIdInSubtree(ctx, child, id_key, target_id, depth + 1);
        if (found.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, child);
            return found;
        }
        JS_FreeValue(ctx, found);
        let next = jsUndefined();
        if (use_node_children) {
            next = JS_GetPropertyStr(ctx, child, "nextSibling");
        } else {
            next = JS_GetPropertyStr(ctx, child, "nextElementSibling");
        }
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
    return jsNull();
}

fn extFindElementByIdInRoot(ctx: *JSContext, root: JSValue, target_id: []const u8): JSValue {
    if (root.tag != JS_TAG_OBJECT || target_id.len == 0) return jsNull();
    const fn_val = JS_GetPropertyStr(ctx, root, "getElementById");
    if (JS_IsFunction(ctx, fn_val)) {
        const tid = jsNewString(ctx, target_id);
        let args: [1]JSValue = [tid];
        const hit = unsafe { JS_Call(ctx, fn_val, root, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, tid);
        JS_FreeValue(ctx, fn_val);
        if (jsIsException(hit)) {
            extClearExc(ctx);
            return jsNull();
        }
        if (extIsTruthy(ctx, hit)) return hit;
        JS_FreeValue(ctx, hit);
        return jsNull();
    }
    if (jsIsException(fn_val)) extClearExc(ctx);
    JS_FreeValue(ctx, fn_val);

    const id_key = jsNewString(ctx, "id");
    defer JS_FreeValue(ctx, id_key);
    return extFindElementByIdInSubtree(ctx, root, id_key, target_id, 0);
}

@c fn qjs_element_ext_get_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getExtState(ctx) orelse return jsNull();
    if (!JS_IsFunction(ctx, st.orig_core_get_attribute)) return jsNull();
    if (this_val.tag != JS_TAG_OBJECT) {
        return unsafe { JS_Call(ctx, st.orig_core_get_attribute, this_val, argc, argv) };
    }
    const prev_aria = JS_GetPropertyStr(ctx, this_val, "_settingAriaRef");
    const was_setting_aria = extIsTruthy(ctx, prev_aria);
    JS_FreeValue(ctx, prev_aria);
    if (!was_setting_aria) {
        * = JS_SetPropertyStr(ctx, this_val, "_settingAriaRef", jsBool(true));
    }
    const res = unsafe { JS_Call(ctx, st.orig_core_get_attribute, this_val, argc, argv) };
    if (!was_setting_aria) {
        * = JS_SetPropertyStr(ctx, this_val, "_settingAriaRef", jsBool(false));
    }
    return res;
}

@c fn qjs_aria_active_descendant_el_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getExtState(ctx) orelse return jsNull();
    const emap = JS_GetPropertyStr(ctx, this_val, "_ariaExplicitMap");
    defer JS_FreeValue(ctx, emap);
    if (emap.tag == JS_TAG_OBJECT) {
        const key = jsNewString(ctx, "aria-activedescendant");
        let gargs: [1]JSValue = [key];
        const exp = unsafe { JS_Call(ctx, st.map_get, emap, 1, @ptrCast(&gargs[0])) };
        JS_FreeValue(ctx, key);
        if (!jsIsUndefined(exp)) {
            if (jsIsNull(exp)) return exp;
            const r1 = extCallMethod0(ctx, this_val, "getRootNode");
            const r2 = extCallMethod0(ctx, exp, "getRootNode");
            const same = extIsShadowIncludingAncestorRoot(ctx, r1, r2);
            JS_FreeValue(ctx, r1);
            JS_FreeValue(ctx, r2);
            if (same) return exp;
            JS_FreeValue(ctx, exp);
            return jsNull();
        }
        JS_FreeValue(ctx, exp);
    }

    const ga = JS_GetPropertyStr(ctx, this_val, "getAttribute");
    if (!JS_IsFunction(ctx, ga)) {
        JS_FreeValue(ctx, ga);
        return jsNull();
    }
    const key = jsNewString(ctx, "aria-activedescendant");
    let aargs: [1]JSValue = [key];
    const id_v = unsafe { JS_Call(ctx, ga, this_val, 1, @ptrCast(&aargs[0])) };
    JS_FreeValue(ctx, key);
    JS_FreeValue(ctx, ga);
    if (!extIsTruthy(ctx, id_v)) {
        JS_FreeValue(ctx, id_v);
        return jsNull();
    }
    defer JS_FreeValue(ctx, id_v);

    let ilen: usize = 0;
    const iptr = JS_ToCStringLen2(ctx, &ilen, id_v, 0);
    if (iptr == null) return jsNull();
    defer JS_FreeCString(ctx, iptr);
    const trimmed = extAsciiTrim(unsafe { iptr.?[0..ilen] });
    if (trimmed.len == 0) return jsNull();

    let root = extCallMethod0(ctx, this_val, "getRootNode");
    if (jsIsUndefined(root)) {
        JS_FreeValue(ctx, root);
        root = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    }
    defer JS_FreeValue(ctx, root);
    return extFindElementByIdInRoot(ctx, root, trimmed);
}

@c fn qjs_aria_active_descendant_el_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getExtState(ctx) orelse return jsUndefined();
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (jsIsNull(v) || jsIsUndefined(v)) {
        const emap = JS_GetPropertyStr(ctx, this_val, "_ariaExplicitMap");
        if (emap.tag == JS_TAG_OBJECT) {
            const key = jsNewString(ctx, "aria-activedescendant");
            let dargs: [1]JSValue = [key];
            const r = unsafe { JS_Call(ctx, st.map_delete, emap, 1, @ptrCast(&dargs[0])) };
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, key);
        }
        JS_FreeValue(ctx, emap);
        const ra = JS_GetPropertyStr(ctx, this_val, "removeAttribute");
        if (JS_IsFunction(ctx, ra)) {
            * = JS_SetPropertyStr(ctx, this_val, "_settingAriaRef", jsBool(true));
            const key = jsNewString(ctx, "aria-activedescendant");
            let rargs: [1]JSValue = [key];
            const res = unsafe { JS_Call(ctx, ra, this_val, 1, @ptrCast(&rargs[0])) };
            JS_FreeValue(ctx, key);
            * = JS_SetPropertyStr(ctx, this_val, "_settingAriaRef", jsBool(false));
            if (jsIsException(res)) {
                JS_FreeValue(ctx, ra);
                return res;
            }
            JS_FreeValue(ctx, res);
        }
        JS_FreeValue(ctx, ra);
        return jsUndefined();
    }

    const global = JS_GetGlobalObject(ctx);
    const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
    JS_FreeValue(ctx, global);
    if (JS_IsFunction(ctx, el_ctor)) {
        const is_el = extIsInstanceOf(ctx, v, el_ctor);
        JS_FreeValue(ctx, el_ctor);
        if (!is_el) {
            return webidlThrowTypeError(ctx, "Failed to set 'ariaActiveDescendantElement': value is not an Element.");
        }
    } else {
        JS_FreeValue(ctx, el_ctor);
    }

    let emap = JS_GetPropertyStr(ctx, this_val, "_ariaExplicitMap");
    if (!extIsTruthy(ctx, emap)) {
        JS_FreeValue(ctx, emap);
        let dummy: [1]JSValue = [jsUndefined()];
        emap = unsafe { JS_CallConstructor(ctx, st.map_ctor, 0, @ptrCast(&dummy[0])) };
        * = JS_SetPropertyStr(ctx, this_val, "_ariaExplicitMap", JS_DupValue(ctx, emap));
    }
    defer JS_FreeValue(ctx, emap);
    const key = jsNewString(ctx, "aria-activedescendant");
    let sargs: [2]JSValue = [key, v];
    const sr = unsafe { JS_Call(ctx, st.map_set, emap, 2, @ptrCast(&sargs[0])) };
    JS_FreeValue(ctx, sr);

    const sa = JS_GetPropertyStr(ctx, this_val, "setAttribute");
    if (JS_IsFunction(ctx, sa)) {
        * = JS_SetPropertyStr(ctx, this_val, "_settingAriaRef", jsBool(true));
        const empty_s = jsNewString(ctx, "");
        let args2: [2]JSValue = [key, empty_s];
        const res = unsafe { JS_Call(ctx, sa, this_val, 2, @ptrCast(&args2[0])) };
        JS_FreeValue(ctx, empty_s);
        * = JS_SetPropertyStr(ctx, this_val, "_settingAriaRef", jsBool(false));
        JS_FreeValue(ctx, key);
        JS_FreeValue(ctx, sa);
        if (jsIsException(res)) return res;
        JS_FreeValue(ctx, res);
    } else {
        JS_FreeValue(ctx, key);
        JS_FreeValue(ctx, sa);
    }
    return jsUndefined();
}

fn extIsShadowIncludingAncestorRoot(ctx: *JSContext, self_root: JSValue, target_root: JSValue): bool {
    if (self_root.tag != JS_TAG_OBJECT || target_root.tag != JS_TAG_OBJECT) return false;
    if (extIsSameObj(self_root, target_root)) return true;
    let cur = JS_DupValue(ctx, self_root);
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 64) : (depth += 1) {
        const host = JS_GetPropertyStr(ctx, cur, "host");
        JS_FreeValue(ctx, cur);
        if (host.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, host);
            return false;
        }
        const next_root = extCallMethod0(ctx, host, "getRootNode");
        JS_FreeValue(ctx, host);
        if (next_root.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next_root);
            return false;
        }
        if (extIsSameObj(next_root, target_root)) {
            JS_FreeValue(ctx, next_root);
            return true;
        }
        cur = next_root;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn extFreezeAndCacheAriaElements(ctx: *JSContext, st: *ElementExtState, this_val: JSValue, attr_js: JSValue, out: JSValue): JSValue {
    if (this_val.tag != JS_TAG_OBJECT || st.aria_elem_cache_wm.tag != JS_TAG_OBJECT) {
        if (JS_IsFunction(ctx, st.obj_freeze)) {
            let fargs: [1]JSValue = [out];
            const fr = unsafe { JS_Call(ctx, st.obj_freeze, jsUndefined(), 1, @ptrCast(&fargs[0])) };
            if (!jsIsException(fr)) {
                JS_FreeValue(ctx, out);
                return fr;
            }
            extClearExc(ctx);
            JS_FreeValue(ctx, fr);
        }
        return out;
    }

    let gargs1: [1]JSValue = [this_val];
    let cmap = unsafe { JS_Call(ctx, st.wm_get, st.aria_elem_cache_wm, 1, @ptrCast(&gargs1[0])) };
    if (cmap.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, cmap);
        let dummy: [1]JSValue = [jsUndefined()];
        cmap = unsafe { JS_CallConstructor(ctx, st.map_ctor, 0, @ptrCast(&dummy[0])) };
        if (cmap.tag == JS_TAG_OBJECT) {
            let sargs1: [2]JSValue = [this_val, cmap];
            const sr1 = unsafe { JS_Call(ctx, st.wm_set, st.aria_elem_cache_wm, 2, @ptrCast(&sargs1[0])) };
            JS_FreeValue(ctx, sr1);
        }
    }
    defer JS_FreeValue(ctx, cmap);

    if (cmap.tag == JS_TAG_OBJECT) {
        let gargs2: [1]JSValue = [attr_js];
        const cached = unsafe { JS_Call(ctx, st.map_get, cmap, 1, @ptrCast(&gargs2[0])) };
        if (JS_IsArray(cached)) {
            const c_len_v = JS_GetPropertyStr(ctx, cached, "length");
            const c_len = extGetInt32(ctx, c_len_v);
            JS_FreeValue(ctx, c_len_v);
            const o_len_v = JS_GetPropertyStr(ctx, out, "length");
            const o_len = extGetInt32(ctx, o_len_v);
            JS_FreeValue(ctx, o_len_v);
            if (c_len == o_len) {
                let all_same = true;
                let k: i32 = 0;
                while (k < c_len) : (k += 1) {
                    const uk = @as(u32, @intCast(k));
                    const ce = JS_GetPropertyUint32(ctx, cached, uk);
                    const oe = JS_GetPropertyUint32(ctx, out, uk);
                    const same = extIsSameObj(ce, oe);
                    JS_FreeValue(ctx, ce);
                    JS_FreeValue(ctx, oe);
                    if (!same) {
                        all_same = false;
                        break;
                    }
                }
                if (all_same) {
                    JS_FreeValue(ctx, out);
                    return cached;
                }
            }
        }
        JS_FreeValue(ctx, cached);
    }

    let result = out;
    if (JS_IsFunction(ctx, st.obj_freeze)) {
        let fargs: [1]JSValue = [out];
        const fr = unsafe { JS_Call(ctx, st.obj_freeze, jsUndefined(), 1, @ptrCast(&fargs[0])) };
        if (!jsIsException(fr)) {
            JS_FreeValue(ctx, out);
            result = fr;
        } else {
            extClearExc(ctx);
            JS_FreeValue(ctx, fr);
        }
    }

    if (cmap.tag == JS_TAG_OBJECT) {
        let sargs2: [2]JSValue = [attr_js, result];
        const sr2 = unsafe { JS_Call(ctx, st.map_set, cmap, 2, @ptrCast(&sargs2[0])) };
        JS_FreeValue(ctx, sr2);
    }
    return result;
}

fn extIsInstanceOf(ctx: *JSContext, val: JSValue, ctor: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, ctor)) return false;
    const native_inst = unsafe { JS_IsInstanceOf(ctx, val, ctor) };
    if (native_inst > 0) return true;
    if (native_inst < 0) extClearExc(ctx);
    const st = getExtState(ctx) orelse return false;
    const ctor_proto = JS_GetPropertyStr(ctx, ctor, "prototype");
    defer JS_FreeValue(ctx, ctor_proto);
    if (ctor_proto.tag != JS_TAG_OBJECT) return false;
    let cur = JS_DupValue(ctx, val);
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 64) : (depth += 1) {
        let gargs: [1]JSValue = [cur];
        const next = unsafe { JS_Call(ctx, st.obj_get_proto_of, jsUndefined(), 1, @ptrCast(&gargs[0])) };
        JS_FreeValue(ctx, cur);
        if (jsIsException(next)) {
            extClearExc(ctx);
            return false;
        }
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            return false;
        }
        if (extIsSameObj(next, ctor_proto)) {
            JS_FreeValue(ctx, next);
            return true;
        }
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

@c fn qjs_aria_elements_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getExtState(ctx) orelse return jsNull();
    const attr_js = unsafe { func_data[1] };

    const emap = JS_GetPropertyStr(ctx, this_val, "_ariaExplicitMap");
    defer JS_FreeValue(ctx, emap);
    if (emap.tag == JS_TAG_OBJECT) {
        let gargs: [1]JSValue = [attr_js];
        const exp = unsafe { JS_Call(ctx, st.map_get, emap, 1, @ptrCast(&gargs[0])) };
        if (!jsIsUndefined(exp)) {
            defer JS_FreeValue(ctx, exp);
            if (jsIsNull(exp)) return jsNull();
            const self_root = extCallMethod0(ctx, this_val, "getRootNode");
            defer JS_FreeValue(ctx, self_root);
            const out = JS_NewArray(ctx);
            let out_idx: u32 = 0;
            const len_v = JS_GetPropertyStr(ctx, exp, "length");
            const len = extGetInt32(ctx, len_v);
            JS_FreeValue(ctx, len_v);
            let j: i32 = 0;
            while (j < len) : (j += 1) {
                const el = JS_GetPropertyUint32(ctx, exp, @as(u32, @intCast(j)));
                if (el.tag == JS_TAG_OBJECT) {
                    let ok = true;
                    if (self_root.tag == JS_TAG_OBJECT) {
                        const er = extCallMethod0(ctx, el, "getRootNode");
                        ok = extIsShadowIncludingAncestorRoot(ctx, self_root, er);
                        JS_FreeValue(ctx, er);
                    }
                    if (ok) {
                        * = JS_SetPropertyUint32(ctx, out, out_idx, el);
                        out_idx += 1;
                    } else {
                        JS_FreeValue(ctx, el);
                    }
                } else {
                    JS_FreeValue(ctx, el);
                }
            }
            return extFreezeAndCacheAriaElements(ctx, st, this_val, attr_js, out);
        }
        JS_FreeValue(ctx, exp);
    }

    const ga = JS_GetPropertyStr(ctx, this_val, "getAttribute");
    if (!JS_IsFunction(ctx, ga)) {
        JS_FreeValue(ctx, ga);
        return jsNull();
    }
    let aargs: [1]JSValue = [attr_js];
    const raw = unsafe { JS_Call(ctx, ga, this_val, 1, @ptrCast(&aargs[0])) };
    JS_FreeValue(ctx, ga);
    if (jsIsNull(raw) || jsIsUndefined(raw) || jsIsException(raw)) {
        if (jsIsException(raw)) extClearExc(ctx);
        JS_FreeValue(ctx, raw);
        return jsNull();
    }
    defer JS_FreeValue(ctx, raw);

    let root = extCallMethod0(ctx, this_val, "getRootNode");
    if (jsIsUndefined(root)) {
        JS_FreeValue(ctx, root);
        root = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    }
    defer JS_FreeValue(ctx, root);

    const out = JS_NewArray(ctx);
    let out_idx: u32 = 0;

    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(ctx, &rlen, raw, 0);
    if (rptr != null && root.tag == JS_TAG_OBJECT) {
        const rslice = unsafe { rptr.?[0..rlen] };
        let i: usize = 0;
        while (i < rslice.len) {
            while (i < rslice.len && (rslice[i] == ' ' || rslice[i] == '\t' || rslice[i] == '\n' || rslice[i] == '\r')) : (i += 1) {}
            if (i >= rslice.len) break;
            const start = i;
            while (i < rslice.len && rslice[i] != ' ' && rslice[i] != '\t' && rslice[i] != '\n' && rslice[i] != '\r') : (i += 1) {}
            const hit = extFindElementByIdInRoot(ctx, root, rslice[start..i]);
            if (extIsTruthy(ctx, hit)) {
                * = JS_SetPropertyUint32(ctx, out, out_idx, hit);
                out_idx += 1;
            } else {
                JS_FreeValue(ctx, hit);
            }
        }
    }
    if (rptr != null) JS_FreeCString(ctx, rptr);
    return extFreezeAndCacheAriaElements(ctx, st, this_val, attr_js, out);
}

@c fn qjs_aria_elements_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const st = getExtState(ctx) orelse return jsUndefined();
    const prop_js = unsafe { func_data[0] };
    const attr_js = unsafe { func_data[1] };
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();

    if (jsIsNull(v) || jsIsUndefined(v)) {
        const emap = JS_GetPropertyStr(ctx, this_val, "_ariaExplicitMap");
        if (emap.tag == JS_TAG_OBJECT) {
            let dargs: [1]JSValue = [attr_js];
            const r = unsafe { JS_Call(ctx, st.map_delete, emap, 1, @ptrCast(&dargs[0])) };
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, emap);
        if (this_val.tag == JS_TAG_OBJECT && st.aria_elem_cache_wm.tag == JS_TAG_OBJECT) {
            let gargs: [1]JSValue = [this_val];
            const cmap = unsafe { JS_Call(ctx, st.wm_get, st.aria_elem_cache_wm, 1, @ptrCast(&gargs[0])) };
            if (cmap.tag == JS_TAG_OBJECT) {
                let dargs2: [1]JSValue = [attr_js];
                const r2 = unsafe { JS_Call(ctx, st.map_delete, cmap, 1, @ptrCast(&dargs2[0])) };
                JS_FreeValue(ctx, r2);
            }
            JS_FreeValue(ctx, cmap);
        }
        const ra = JS_GetPropertyStr(ctx, this_val, "removeAttribute");
        if (JS_IsFunction(ctx, ra)) {
            * = JS_SetPropertyStr(ctx, this_val, "_settingAriaRef", jsBool(true));
            let rargs: [1]JSValue = [attr_js];
            const res = unsafe { JS_Call(ctx, ra, this_val, 1, @ptrCast(&rargs[0])) };
            * = JS_SetPropertyStr(ctx, this_val, "_settingAriaRef", jsBool(false));
            JS_FreeValue(ctx, ra);
            if (jsIsException(res)) return res;
            JS_FreeValue(ctx, res);
        } else {
            JS_FreeValue(ctx, ra);
        }
        return jsUndefined();
    }

    if (v.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to set ARIA elements property: value is not iterable.");
    }
    if (jsIsUndefined(st.sym_iterator) || jsIsException(st.sym_iterator)) {
        return webidlThrowTypeError(ctx, "Failed to set ARIA elements property: value is not iterable.");
    }
    const iter_atom = JS_ValueToAtom(ctx, st.sym_iterator);
    const iter_fn = JS_GetProperty(ctx, v, iter_atom);
    JS_FreeAtom(ctx, iter_atom);
    if (jsIsException(iter_fn)) return iter_fn;
    const is_iter = JS_IsFunction(ctx, iter_fn);
    JS_FreeValue(ctx, iter_fn);
    if (!is_iter) {
        return webidlThrowTypeError(ctx, "Failed to set ARIA elements property: value is not iterable.");
    }

    let fargs: [1]JSValue = [v];
    const arr = unsafe { JS_Call(ctx, st.array_from, jsUndefined(), 1, @ptrCast(&fargs[0])) };
    if (jsIsException(arr)) return arr;
    defer JS_FreeValue(ctx, arr);

    const global = JS_GetGlobalObject(ctx);
    const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
    JS_FreeValue(ctx, global);
    defer JS_FreeValue(ctx, el_ctor);

    const len_v = JS_GetPropertyStr(ctx, arr, "length");
    const len = extGetInt32(ctx, len_v);
    JS_FreeValue(ctx, len_v);
    if (JS_IsFunction(ctx, el_ctor)) {
        let j: i32 = 0;
        while (j < len) : (j += 1) {
            const item = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(j)));
            const ok = extIsInstanceOf(ctx, item, el_ctor);
            JS_FreeValue(ctx, item);
            if (!ok) {
                let pbuf: [64]u8 = [0; 64];
                let plen: usize = 0;
                const pptr = JS_ToCStringLen2(ctx, &plen, prop_js, 0);
                let msg: [128]u8 = [0; 128];
                if (pptr != null) {
                    const m = std.fmt.bufPrint(msg[0..], "Failed to set '{s}': item is not an Element.", .{unsafe { pptr.?[0..@min(plen, 48)] }}) catch "Failed to set property: item is not an Element.";
                    JS_FreeCString(ctx, pptr);
                    return webidlThrowTypeError(ctx, m);
                }
                * = pbuf;
                return webidlThrowTypeError(ctx, "Failed to set property: item is not an Element.");
            }
        }
    }

    let emap = JS_GetPropertyStr(ctx, this_val, "_ariaExplicitMap");
    if (!extIsTruthy(ctx, emap)) {
        JS_FreeValue(ctx, emap);
        let dummy: [1]JSValue = [jsUndefined()];
        emap = unsafe { JS_CallConstructor(ctx, st.map_ctor, 0, @ptrCast(&dummy[0])) };
        * = JS_SetPropertyStr(ctx, this_val, "_ariaExplicitMap", JS_DupValue(ctx, emap));
    }
    defer JS_FreeValue(ctx, emap);
    let sargs: [2]JSValue = [attr_js, arr];
    const sr = unsafe { JS_Call(ctx, st.map_set, emap, 2, @ptrCast(&sargs[0])) };
    JS_FreeValue(ctx, sr);

    const sa = JS_GetPropertyStr(ctx, this_val, "setAttribute");
    if (JS_IsFunction(ctx, sa)) {
        * = JS_SetPropertyStr(ctx, this_val, "_settingAriaRef", jsBool(true));
        const empty_s = jsNewString(ctx, "");
        let args2: [2]JSValue = [attr_js, empty_s];
        const res = unsafe { JS_Call(ctx, sa, this_val, 2, @ptrCast(&args2[0])) };
        JS_FreeValue(ctx, empty_s);
        * = JS_SetPropertyStr(ctx, this_val, "_settingAriaRef", jsBool(false));
        JS_FreeValue(ctx, sa);
        if (jsIsException(res)) return res;
        JS_FreeValue(ctx, res);
    } else {
        JS_FreeValue(ctx, sa);
    }
    return jsUndefined();
}

// ============================================================================
// Scroll & Box Geometry (scrollTop, scrollLeft, scrollHeight, scrollWidth, getBoundingClientRect)
// ============================================================================

fn extDispatchScrollEvt(ctx: *JSContext, el: JSValue, ev_name: []const u8) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev_ctor = JS_GetPropertyStr(ctx, global, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;

    const opts = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(false));
    * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(false));
    const nm = jsNewString(ctx, ev_name);
    let cargs: [2]JSValue = [nm, opts];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, nm);
    JS_FreeValue(ctx, opts);
    if (jsIsException(ev)) {
        extClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, ev);
    * = JS_SetPropertyStr(ctx, ev, "_isTrusted", jsBool(true));

    let dte = JS_GetPropertyStr(ctx, global, "dispatchTrustedEvent");
    if (!JS_IsFunction(ctx, dte)) {
        JS_FreeValue(ctx, dte);
        dte = JS_GetPropertyStr(ctx, global, "__capsurf_dispatchTrustedEvent");
    }
    if (JS_IsFunction(ctx, dte)) {
        let dargs: [2]JSValue = [el, ev];
        const r = unsafe { JS_Call(ctx, dte, global, 2, @ptrCast(&dargs[0])) };
        if (jsIsException(r)) extClearExc(ctx);
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, dte);
        return;
    }
    JS_FreeValue(ctx, dte);

    const r = extCallMethod1(ctx, el, "dispatchEvent", ev);
    if (jsIsException(r)) extClearExc(ctx);
    JS_FreeValue(ctx, r);
}

fn extIsScrollSnapSuppressed(ctx: *JSContext, el: JSValue): bool {
    const sup_v = JS_GetPropertyStr(ctx, el, "_suppressScrollSnap");
    const suppressed = extIsTruthy(ctx, sup_v);
    JS_FreeValue(ctx, sup_v);
    return suppressed;
}

fn extCancelScrollEndTimer(ctx: *JSContext, el: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const old_t = JS_GetPropertyStr(ctx, el, "_scrollendTimer");
    if (extIsTruthy(ctx, old_t)) {
        const ct = JS_GetPropertyStr(ctx, global, "clearTimeout");
        if (JS_IsFunction(ctx, ct)) {
            let cargs: [1]JSValue = [old_t];
            const r = unsafe { JS_Call(ctx, ct, global, 1, @ptrCast(&cargs[0])) };
            if (jsIsException(r)) extClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, ct);
        * = JS_SetPropertyStr(ctx, el, "_scrollendTimer", jsNull());
    }
    JS_FreeValue(ctx, old_t);
}

fn extScheduleScrollEndTimer(ctx: *JSContext, el: JSValue) {
    extCancelScrollEndTimer(ctx, el);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st_fn = JS_GetPropertyStr(ctx, global, "setTimeout");
    defer JS_FreeValue(ctx, st_fn);
    if (JS_IsFunction(ctx, st_fn)) {
        let fdata: [1]JSValue = [el];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_scrollend_timer_cb, "scrollend", 0, 0, 1, @ptrCast(&fdata[0])) };
        let sargs: [2]JSValue = [cb, jsInt(0)];
        const tid = unsafe { JS_Call(ctx, st_fn, global, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, cb);
        if (!jsIsException(tid)) {
            * = JS_SetPropertyStr(ctx, el, "_scrollendTimer", tid);
        } else {
            extClearExc(ctx);
        }
    }
}

fn extFlushPendingScrollEnd(ctx: *JSContext, el: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    if (extIsScrollSnapSuppressed(ctx, el)) return;
    const pend_v = JS_GetPropertyStr(ctx, el, "_pendingScrollEnd");
    const is_pend = extIsTruthy(ctx, pend_v);
    JS_FreeValue(ctx, pend_v);
    if (is_pend) {
        * = JS_SetPropertyStr(ctx, el, "_pendingScrollEnd", jsBool(false));
        extScheduleScrollEndTimer(ctx, el);
    }
}

@c fn qjs_scrollend_timer_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    * = JS_SetPropertyStr(ctx, el, "_scrollendTimer", jsNull());
    if (extIsScrollSnapSuppressed(ctx, el)) {
        * = JS_SetPropertyStr(ctx, el, "_pendingScrollEnd", jsBool(true));
        return jsUndefined();
    }
    * = JS_SetPropertyStr(ctx, el, "_pendingScrollEnd", jsBool(false));
    extDispatchScrollEvt(ctx, el, "scrollend");
    return jsUndefined();
}

fn extTriggerScrollEvents(ctx: *JSContext, el: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    extDispatchScrollEvt(ctx, el, "scroll");

    if (extIsScrollSnapSuppressed(ctx, el)) {
        extCancelScrollEndTimer(ctx, el);
        * = JS_SetPropertyStr(ctx, el, "_pendingScrollEnd", jsBool(true));
        return;
    }

    * = JS_SetPropertyStr(ctx, el, "_pendingScrollEnd", jsBool(false));
    extScheduleScrollEndTimer(ctx, el);
}

fn extHasActiveView(ctx: *JSContext, el: JSValue): bool {
    const conn = JS_GetPropertyStr(ctx, el, "isConnected");
    const is_conn = extIsTruthy(ctx, conn);
    JS_FreeValue(ctx, conn);
    if (!is_conn) return false;
    const od = JS_GetPropertyStr(ctx, el, "ownerDocument");
    defer JS_FreeValue(ctx, od);
    if (od.tag == JS_TAG_OBJECT) {
        const dv = JS_GetPropertyStr(ctx, od, "defaultView");
        const has_dv = extIsTruthy(ctx, dv);
        JS_FreeValue(ctx, dv);
        return has_dv;
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return false;
    const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
    const has_dv = extIsTruthy(ctx, dv);
    JS_FreeValue(ctx, dv);
    return has_dv;
}

fn extAncestorsHaveLayoutBox(ctx: *JSContext, global: JSValue, gcs: JSValue, el: JSValue): bool {
    let cur = JS_GetPropertyStr(ctx, el, "parentElement");
    if (cur.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, cur);
        cur = JS_GetPropertyStr(ctx, el, "parentNode");
    }
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 128) : (depth += 1) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 11) {
            const host = JS_GetPropertyStr(ctx, cur, "host");
            JS_FreeValue(ctx, cur);
            cur = host;
            continue;
        }
        if (nt == 1) {
            let gargs: [1]JSValue = [cur];
            const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
            if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
                let dbuf: [32]u8 = [0; 32];
                const disp = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "display", dbuf[0..]));
                if (std.ascii.eqlIgnoreCase(disp, "none")) {
                    JS_FreeValue(ctx, cs);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            } else if (jsIsException(cs)) {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, cs);
        }
        let next = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentNode");
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return true;
}

fn extStyleHasMandatorySnap(ctx: *JSContext, cs: JSValue): bool {
    if (cs.tag != JS_TAG_OBJECT) return false;
    let sst_buf: [64]u8 = [0; 64];
    let sst = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "scrollSnapType", sst_buf[0..]));
    if (sst.len == 0) sst = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "scroll-snap-type", sst_buf[0..]));
    if (sst.len == 0) return false;

    let axis_tok: []const u8 = sst;
    let rest_tok: []const u8 = "";
    if (sp := std.mem.indexOfScalar(u8, sst, ' ')) {
        axis_tok = extAsciiTrim(sst[0..sp]);
        rest_tok = extAsciiTrim(sst[sp + 1 ..]);
    }
    if (rest_tok.len == 0 || !std.ascii.eqlIgnoreCase(rest_tok, "mandatory")) return false;
    return std.ascii.eqlIgnoreCase(axis_tok, "y") ||
        std.ascii.eqlIgnoreCase(axis_tok, "block") ||
        std.ascii.eqlIgnoreCase(axis_tok, "x") ||
        std.ascii.eqlIgnoreCase(axis_tok, "inline") ||
        std.ascii.eqlIgnoreCase(axis_tok, "both");
}

fn extHasLayoutBox(ctx: *JSContext, global: JSValue, el: JSValue): bool {
    if (!extHasActiveView(ctx, el)) return false;
    const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return true;

    let cur = JS_DupValue(ctx, el);
    let is_self = true;
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 128) : (depth += 1) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 11) {
            const host = JS_GetPropertyStr(ctx, cur, "host");
            JS_FreeValue(ctx, cur);
            cur = host;
            is_self = false;
            continue;
        }
        if (nt == 1) {
            let gargs: [1]JSValue = [cur];
            const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
            if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
                let dbuf: [32]u8 = [0; 32];
                const disp = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "display", dbuf[0..]));
                if (std.ascii.eqlIgnoreCase(disp, "none") || (is_self && std.ascii.eqlIgnoreCase(disp, "contents"))) {
                    JS_FreeValue(ctx, cs);
                    JS_FreeValue(ctx, cur);
                    return false;
                }
            } else if (jsIsException(cs)) {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, cs);
        }
        let next = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentNode");
        }
        JS_FreeValue(ctx, cur);
        cur = next;
        is_self = false;
    }
    JS_FreeValue(ctx, cur);
    return true;
}

fn extRoundSubpixel4(v: f64): f64 {
    return @round(v * 10000.0) / 10000.0;
}

fn extIsNegativeScrollAxisFromStyle(ctx: *JSContext, cs: JSValue, is_vertical: bool): bool {
    if (cs.tag != JS_TAG_OBJECT) return false;

    let wm_buf: [32]u8 = [0; 32];
    let wm = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "writingMode", wm_buf[0..]));
    if (wm.len == 0) wm = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "writing-mode", wm_buf[0..]));

    let dir_buf: [16]u8 = [0; 16];
    const dir = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "direction", dir_buf[0..]));
    const is_rtl = std.ascii.eqlIgnoreCase(dir, "rtl");
    const is_vrl = std.ascii.eqlIgnoreCase(wm, "vertical-rl") || std.ascii.eqlIgnoreCase(wm, "sideways-rl");
    const is_vlr = std.ascii.eqlIgnoreCase(wm, "vertical-lr") || std.ascii.eqlIgnoreCase(wm, "sideways-lr");

    if (!is_vertical) {
        if (is_vrl) return true;
        if (!is_vlr && is_rtl) return true;
        return false;
    } else {
        if ((is_vlr || is_vrl) && is_rtl) return true;
        return false;
    }
}

fn extIsNegativeScrollAxis(ctx: *JSContext, global: JSValue, el: JSValue, is_vertical: bool): bool {
    const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return false;
    let gargs: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
    if (jsIsException(cs)) {
        extClearExc(ctx);
        JS_FreeValue(ctx, cs);
        return false;
    }
    defer JS_FreeValue(ctx, cs);
    return extIsNegativeScrollAxisFromStyle(ctx, cs, is_vertical);
}

fn extIsScrollableTextInput(ctx: *JSContext, el: JSValue): bool {
    let tag_buf: [32]u8 = [0; 32];
    const tag = extGetPropStringAlloc(ctx, el, "tagName", tag_buf[0..]);
    if (std.ascii.eqlIgnoreCase(tag, "textarea")) return true;
    if (!std.ascii.eqlIgnoreCase(tag, "input")) return false;
    let type_buf: [32]u8 = [0; 32];
    const inp_type = extAsciiTrim(extGetPropStringAlloc(ctx, el, "type", type_buf[0..]));
    if (inp_type.len == 0) return true;
    return std.ascii.eqlIgnoreCase(inp_type, "text") ||
        std.ascii.eqlIgnoreCase(inp_type, "search") ||
        std.ascii.eqlIgnoreCase(inp_type, "url") ||
        std.ascii.eqlIgnoreCase(inp_type, "tel") ||
        std.ascii.eqlIgnoreCase(inp_type, "email") ||
        std.ascii.eqlIgnoreCase(inp_type, "password") ||
        std.ascii.eqlIgnoreCase(inp_type, "number");
}

fn extTextInputMinScrollWidth(ctx: *JSContext, el: JSValue): f64 {
    if (!extIsScrollableTextInput(ctx, el)) return 0.0;
    const val_js = JS_GetPropertyStr(ctx, el, "value");
    if (jsIsException(val_js)) {
        extClearExc(ctx);
        return 0.0;
    }
    defer JS_FreeValue(ctx, val_js);
    if (val_js.tag != JS_TAG_STRING) return 0.0;
    let vlen: usize = 0;
    const vp = JS_ToCStringLen2(ctx, &vlen, val_js, 0);
    if (vp == null) return 0.0;
    JS_FreeCString(ctx, vp);
    return @as(f64, @floatFromInt(vlen)) * 8.0;
}

fn extHasScrollBoxFromStyle(ctx: *JSContext, cs: JSValue, camel_prop: [*c]const u8, kebab_prop: [*c]const u8): bool {
    if (cs.tag != JS_TAG_OBJECT) return true;
    let buf: [32]u8 = [0; 32];
    let ov = extAsciiTrim(extGetPropStringAlloc(ctx, cs, camel_prop, buf[0..]));
    if (ov.len == 0) {
        ov = extAsciiTrim(extGetPropStringAlloc(ctx, cs, kebab_prop, buf[0..]));
    }
    if (ov.len == 0) return true;
    return std.ascii.eqlIgnoreCase(ov, "hidden") ||
        std.ascii.eqlIgnoreCase(ov, "scroll") ||
        std.ascii.eqlIgnoreCase(ov, "auto");
}

fn extHasScrollBox(ctx: *JSContext, global: JSValue, el: JSValue, camel_prop: [*c]const u8, kebab_prop: [*c]const u8): bool {
    if (extIsScrollableTextInput(ctx, el)) return true;
    const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return true;

    let gargs: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
    if (jsIsException(cs)) {
        extClearExc(ctx);
        JS_FreeValue(ctx, cs);
        return true;
    }
    defer JS_FreeValue(ctx, cs);
    return extHasScrollBoxFromStyle(ctx, cs, camel_prop, kebab_prop);
}

struct ExtScrollMetrics {
    use_orig: bool;
    eff_pad_w: f64;
    eff_pad_h: f64;
    max_w: f64;
    max_h: f64;
}

fn extWalkScrollDescendants(
    ctx: *JSContext,
    st: *ElementExtState,
    global: JSValue,
    gcs: JSValue,
    parent: JSValue,
    pad_left_edge: f64,
    pad_top_edge: f64,
    pad_right_edge: f64,
    pad_bottom_edge: f64,
    content_right: f64,
    content_bottom: f64,
    pad_l: f64,
    pad_t: f64,
    pad_r: f64,
    pad_b: f64,
    is_neg_x: bool,
    is_neg_y: bool,
    depth: u32,
    max_w: *f64,
    max_h: *f64,
) {
    if (depth >= 24) return;
    let child = JS_GetPropertyStr(ctx, parent, "firstElementChild");
    let count: u32 = 0;
    while (child.tag == JS_TAG_OBJECT && count < 512) : (count += 1) {
        let skip = false;
        let is_abspos = false;
        let clips_x = false;
        let clips_y = false;
        if (JS_IsFunction(ctx, gcs)) {
            let gargs: [1]JSValue = [child];
            const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
            if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
                let dbuf: [32]u8 = [0; 32];
                const disp = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "display", dbuf[0..]));
                if (std.ascii.eqlIgnoreCase(disp, "none")) {
                    skip = true;
                } else {
                    let pbuf: [24]u8 = [0; 24];
                    const pos = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "position", pbuf[0..]));
                    if (std.ascii.eqlIgnoreCase(pos, "fixed")) skip = true;
                    if (std.ascii.eqlIgnoreCase(pos, "absolute")) is_abspos = true;

                    let oxbuf: [24]u8 = [0; 24];
                    const ox = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "overflowX", oxbuf[0..]));
                    if (ox.len > 0 && !std.ascii.eqlIgnoreCase(ox, "visible")) clips_x = true;

                    let oybuf: [24]u8 = [0; 24];
                    const oy = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "overflowY", oybuf[0..]));
                    if (oy.len > 0 && !std.ascii.eqlIgnoreCase(oy, "visible")) clips_y = true;
                }
            } else if (jsIsException(cs)) {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, cs);
        }

        if (!skip && JS_IsFunction(ctx, st.orig_get_bounding_client_rect)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const cr = unsafe { JS_Call(ctx, st.orig_get_bounding_client_rect, child, 0, @ptrCast(&dummy[0])) };
            if (!jsIsException(cr) && cr.tag == JS_TAG_OBJECT) {
                const cr_lv = JS_GetPropertyStr(ctx, cr, "left");
                const cr_tv = JS_GetPropertyStr(ctx, cr, "top");
                const cr_rv = JS_GetPropertyStr(ctx, cr, "right");
                const cr_bv = JS_GetPropertyStr(ctx, cr, "bottom");
                const cr_l = extGetFloat64(ctx, cr_lv);
                const cr_t = extGetFloat64(ctx, cr_tv);
                const cr_r = extGetFloat64(ctx, cr_rv);
                const cr_b = extGetFloat64(ctx, cr_bv);
                JS_FreeValue(ctx, cr_lv);
                JS_FreeValue(ctx, cr_tv);
                JS_FreeValue(ctx, cr_rv);
                JS_FreeValue(ctx, cr_bv);
                let c_right = extRoundSubpixel4(cr_r - pad_left_edge);
                let c_bottom = extRoundSubpixel4(cr_b - pad_top_edge);
                let use_pad_x = pad_r;
                let use_pad_y = pad_b;
                if (is_neg_x) {
                    const neg_x = extRoundSubpixel4(pad_right_edge - cr_l);
                    if (neg_x > c_right) {
                        c_right = neg_x;
                        use_pad_x = pad_l;
                    }
                }
                if (is_neg_y) {
                    const neg_y = extRoundSubpixel4(pad_bottom_edge - cr_t);
                    if (neg_y > c_bottom) {
                        c_bottom = neg_y;
                        use_pad_y = pad_t;
                    }
                }
                if (depth == 0 && !is_abspos) {
                    if (c_right > content_right + 0.01) {
                        max_w.* = @max(max_w.*, extRoundSubpixel4(c_right + use_pad_x));
                    }
                    if (c_bottom > content_bottom + 0.01) {
                        max_h.* = @max(max_h.*, extRoundSubpixel4(c_bottom + use_pad_y));
                    }
                } else {
                    if (c_right > max_w.*) max_w.* = c_right;
                    if (c_bottom > max_h.*) max_h.* = c_bottom;
                }
            } else if (jsIsException(cr)) {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, cr);

            if (!clips_x || !clips_y) {
                extWalkScrollDescendants(ctx, st, global, gcs, child, pad_left_edge, pad_top_edge, pad_right_edge, pad_bottom_edge, content_right, content_bottom, pad_l, pad_t, pad_r, pad_b, is_neg_x, is_neg_y, depth + 1, max_w, max_h);
            }
        }

        const next = JS_GetPropertyStr(ctx, child, "nextElementSibling");
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
}

fn extComputeScrollMetrics(ctx: *JSContext, st: *ElementExtState, global: JSValue, el: JSValue): ExtScrollMetrics {
    let out = ExtScrollMetrics{ use_orig: true, eff_pad_w: 0.0, eff_pad_h: 0.0, max_w: 0.0, max_h: 0.0 };
    if (!JS_IsFunction(ctx, st.orig_get_bounding_client_rect)) return out;
    {
        const owner_doc = JS_GetPropertyStr(ctx, el, "ownerDocument");
        if (jsIsException(owner_doc)) {
            extClearExc(ctx);
        } else if (owner_doc.tag == JS_TAG_OBJECT) {
            const owner_iframe = JS_GetPropertyStr(ctx, owner_doc, "_iframeElement");
            if (jsIsException(owner_iframe)) {
                extClearExc(ctx);
            } else if (extIsTruthy(ctx, owner_iframe)) {
                JS_FreeValue(ctx, owner_iframe);
                JS_FreeValue(ctx, owner_doc);
                out.use_orig = true;
                return out;
            }
            JS_FreeValue(ctx, owner_iframe);
        }
        JS_FreeValue(ctx, owner_doc);
    }
    if (!extHasLayoutBox(ctx, global, el)) {
        out.use_orig = false;
        return out;
    }

    const doc = JS_GetPropertyStr(ctx, global, "document");
    const doc_el = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "documentElement") else jsUndefined();
    const doc_body = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "body") else jsUndefined();
    const is_doc_el = extIsSameObj(el, doc_el);
    const is_body = extIsSameObj(el, doc_body);
    JS_FreeValue(ctx, doc_el);
    JS_FreeValue(ctx, doc_body);

    if (is_doc_el) {
        JS_FreeValue(ctx, doc);
        return out;
    }
    if (is_body) {
        let is_quirks_pot_scrollable = false;
        if (doc.tag == JS_TAG_OBJECT) {
            let cm_buf: [24]u8 = [0; 24];
            const cm = extGetPropStringAlloc(ctx, doc, "compatMode", cm_buf[0..]);
            if (std.mem.eql(u8, cm, "BackCompat")) {
                const se = JS_GetPropertyStr(ctx, doc, "scrollingElement");
                if (jsIsNull(se)) is_quirks_pot_scrollable = true;
                JS_FreeValue(ctx, se);
            }
        }
        JS_FreeValue(ctx, doc);
        if (!is_quirks_pot_scrollable) return out;
    } else {
        JS_FreeValue(ctx, doc);
    }

    let tag_buf: [32]u8 = [0; 32];
    let is_svg = false;
    let is_replaced = false;
    {
        const tag = extGetElementLowerTag(ctx, el, tag_buf[0..]);
        if (std.mem.eql(u8, tag, "table") || std.mem.eql(u8, tag, "caption") ||
            std.mem.eql(u8, tag, "thead") || std.mem.eql(u8, tag, "tbody") ||
            std.mem.eql(u8, tag, "tfoot") || std.mem.eql(u8, tag, "tr") ||
            std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th") ||
            std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "textarea") ||
            std.mem.eql(u8, tag, "select"))
        {
            return out;
        }
        is_svg = std.mem.eql(u8, tag, "svg");
        is_replaced = is_svg || std.mem.eql(u8, tag, "img") || std.mem.eql(u8, tag, "canvas");
    }

    const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return out;

    let gargs: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
    if (jsIsException(cs)) {
        extClearExc(ctx);
        JS_FreeValue(ctx, cs);
        return out;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return out;

    let dbuf: [32]u8 = [0; 32];
    let is_inline_non_replaced = false;
    {
        const disp = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "display", dbuf[0..]));
        if (std.ascii.eqlIgnoreCase(disp, "inline") && !is_replaced) {
            is_inline_non_replaced = true;
        }
    }
    if (is_inline_non_replaced) {
        out.use_orig = false;
        return out;
    }

    // Check if element has no element children but has direct text content -> delegate to orig for text overflow
    const first_el = JS_GetPropertyStr(ctx, el, "firstElementChild");
    const has_el_child = first_el.tag == JS_TAG_OBJECT;
    JS_FreeValue(ctx, first_el);
    if (!has_el_child && !is_svg) {
        const first_ch = JS_GetPropertyStr(ctx, el, "firstChild");
        const has_any_child = first_ch.tag == JS_TAG_OBJECT;
        JS_FreeValue(ctx, first_ch);
        if (has_any_child) return out;
    }

    // Measure scrollable overflow in un-stuck normal-flow coordinates so sticky descendants
    // reserve their in-flow space in the scroll container's overflow area.
    const prev_ign_v = JS_GetPropertyStr(ctx, global, "__capsurf_ignore_sticky");
    const prev_ign = extIsTruthy(ctx, prev_ign_v);
    JS_FreeValue(ctx, prev_ign_v);
    * = JS_SetPropertyStr(ctx, global, "__capsurf_ignore_sticky", jsBool(true));
    defer {
        * = JS_SetPropertyStr(ctx, global, "__capsurf_ignore_sticky", jsBool(prev_ign));
    }

    let dummy: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_Call(ctx, st.orig_get_bounding_client_rect, el, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(r)) {
        extClearExc(ctx);
        JS_FreeValue(ctx, r);
        return out;
    }
    defer JS_FreeValue(ctx, r);
    if (r.tag != JS_TAG_OBJECT) return out;

    const rl_v = JS_GetPropertyStr(ctx, r, "left");
    const rt_v = JS_GetPropertyStr(ctx, r, "top");
    const rw_v = JS_GetPropertyStr(ctx, r, "width");
    const rh_v = JS_GetPropertyStr(ctx, r, "height");
    const r_left = extGetFloat64(ctx, rl_v);
    const r_top = extGetFloat64(ctx, rt_v);
    const raw_r_w = extGetFloat64(ctx, rw_v);
    const raw_r_h = extGetFloat64(ctx, rh_v);
    JS_FreeValue(ctx, rl_v);
    JS_FreeValue(ctx, rt_v);
    JS_FreeValue(ctx, rw_v);
    JS_FreeValue(ctx, rh_v);

    const bdr_l = extGetCssPxProp(ctx, cs, "borderLeftWidth");
    const bdr_r = extGetCssPxProp(ctx, cs, "borderRightWidth");
    const bdr_t = extGetCssPxProp(ctx, cs, "borderTopWidth");
    const bdr_b = extGetCssPxProp(ctx, cs, "borderBottomWidth");
    const pad_l = extGetCssPxProp(ctx, cs, "paddingLeft");
    const pad_t = extGetCssPxProp(ctx, cs, "paddingTop");
    const pad_r = extGetCssPxProp(ctx, cs, "paddingRight");
    const pad_b = extGetCssPxProp(ctx, cs, "paddingBottom");
    const r_w = extTryUnquantizeSubpixelSize(ctx, el, cs, "width", raw_r_w, pad_l + pad_r, bdr_l + bdr_r);
    const r_h = extTryUnquantizeSubpixelSize(ctx, el, cs, "height", raw_r_h, pad_t + pad_b, bdr_t + bdr_b);

    const cw_v = JS_GetPropertyStr(ctx, el, "clientWidth");
    const ch_v = JS_GetPropertyStr(ctx, el, "clientHeight");
    const cw = extGetFloat64(ctx, cw_v);
    const ch = extGetFloat64(ctx, ch_v);
    JS_FreeValue(ctx, cw_v);
    JS_FreeValue(ctx, ch_v);

    const raw_pad_w = @max(0.0, extRoundSubpixel4(r_w - bdr_l - bdr_r));
    const raw_pad_h = @max(0.0, extRoundSubpixel4(r_h - bdr_t - bdr_b));
    const sb_w = if (@round(raw_pad_w) - cw >= 1.0) (@round(raw_pad_w) - cw) else 0.0;
    const sb_h = if (@round(raw_pad_h) - ch >= 1.0) (@round(raw_pad_h) - ch) else 0.0;
    const eff_pad_w = @max(0.0, extRoundSubpixel4(raw_pad_w - sb_w));
    let eff_pad_h = @max(0.0, extRoundSubpixel4(raw_pad_h - sb_h));

    let max_w = eff_pad_w;
    let max_h = eff_pad_h;

    if (eff_pad_h > 0.0) {
        const hp_k = jsNewString(ctx, "part");
        const hp_v = extCallMethod1(ctx, el, "hasAttribute", hp_k);
        JS_FreeValue(ctx, hp_k);
        const is_part = extIsTruthy(ctx, hp_v);
        JS_FreeValue(ctx, hp_v);
        if (is_part) {
            const cs_h = extGetCssPxProp(ctx, cs, "height");
            if (cs_h > 0.0) {
                let bs_buf: [24]u8 = [0; 24];
                const bs = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "boxSizing", bs_buf[0..]));
                const box_pad_h = if (std.ascii.eqlIgnoreCase(bs, "border-box")) @max(0.0, cs_h - bdr_t - bdr_b) else (cs_h + pad_t + pad_b);
                if (box_pad_h < eff_pad_h) {
                    max_h = @max(max_h, eff_pad_h);
                    eff_pad_h = box_pad_h;
                }
            }
        }
    }

    if (has_el_child && !is_svg) {
        const pad_left_edge = r_left + bdr_l;
        const pad_top_edge = r_top + bdr_t;
        const pad_right_edge = pad_left_edge + eff_pad_w;
        const pad_bottom_edge = pad_top_edge + eff_pad_h;
        const content_right = @max(0.0, extRoundSubpixel4(eff_pad_w - pad_r));
        const content_bottom = @max(0.0, extRoundSubpixel4(eff_pad_h - pad_b));
        const is_neg_x = extIsNegativeScrollAxis(ctx, global, el, false);
        const is_neg_y = extIsNegativeScrollAxis(ctx, global, el, true);
        extWalkScrollDescendants(ctx, st, global, gcs, el, pad_left_edge, pad_top_edge, pad_right_edge, pad_bottom_edge, content_right, content_bottom, pad_l, pad_t, pad_r, pad_b, is_neg_x, is_neg_y, 0, &max_w, &max_h);
    }

    out.use_orig = false;
    out.eff_pad_w = eff_pad_w;
    out.eff_pad_h = eff_pad_h;
    out.max_w = max_w;
    out.max_h = max_h;
    return out;
}

fn extWalkScrollSnapCandidates(
    ctx: *JSContext,
    st: *ElementExtState,
    global: JSValue,
    gcs: JSValue,
    parent: JSValue,
    snap_origin: f64,
    snap_view_size: f64,
    target: f64,
    max_scroll: f64,
    is_vertical: bool,
    is_neg: bool,
    depth: u32,
    best_dist: *f64,
    best_pos: *f64,
    found: *bool,
) {
    if (depth >= 16) return;
    let child = JS_GetPropertyStr(ctx, parent, "firstElementChild");
    let count: u32 = 0;
    while (child.tag == JS_TAG_OBJECT && count < 256) : (count += 1) {
        let skip = false;
        let is_nested_scroller = false;
        let align_mode: u8 = 0; // 0=none, 1=start, 2=end, 3=center
        let gargs: [1]JSValue = [child];
        const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
        if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
            let dbuf: [32]u8 = [0; 32];
            const disp = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "display", dbuf[0..]));
            if (std.ascii.eqlIgnoreCase(disp, "none")) {
                skip = true;
            } else {
                let ssa_buf: [64]u8 = [0; 64];
                let ssa = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "scrollSnapAlign", ssa_buf[0..]));
                if (ssa.len == 0) ssa = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "scroll-snap-align", ssa_buf[0..]));
                if (ssa.len > 0 && !std.ascii.eqlIgnoreCase(ssa, "none")) {
                    // CSS Scroll Snap 1: scroll-snap-align: <block> [<inline>]
                    let tok1: []const u8 = ssa;
                    let tok2: []const u8 = ssa;
                    if (sp := std.mem.indexOfScalar(u8, ssa, ' ')) {
                        tok1 = extAsciiTrim(ssa[0..sp]);
                        tok2 = extAsciiTrim(ssa[sp + 1 ..]);
                        if (tok2.len == 0) tok2 = tok1;
                    }
                    const chosen = if (is_vertical) tok1 else tok2;
                    if (std.ascii.eqlIgnoreCase(chosen, "start")) {
                        align_mode = 1;
                    } else if (std.ascii.eqlIgnoreCase(chosen, "end")) {
                        align_mode = 2;
                    } else if (std.ascii.eqlIgnoreCase(chosen, "center")) {
                        align_mode = 3;
                    }
                }
                let ov_buf: [24]u8 = [0; 24];
                const ov = extAsciiTrim(extGetPropStringAlloc(ctx, cs, if (is_vertical) "overflowY" else "overflowX", ov_buf[0..]));
                if (std.ascii.eqlIgnoreCase(ov, "auto") || std.ascii.eqlIgnoreCase(ov, "scroll") || std.ascii.eqlIgnoreCase(ov, "hidden")) {
                    is_nested_scroller = true;
                }
            }
        } else if (jsIsException(cs)) {
            extClearExc(ctx);
        }
        JS_FreeValue(ctx, cs);

        if (!skip) {
            if (align_mode != 0 && JS_IsFunction(ctx, st.orig_get_bounding_client_rect)) {
                let dummy: [1]JSValue = [jsUndefined()];
                const cr = unsafe { JS_Call(ctx, st.orig_get_bounding_client_rect, child, 0, @ptrCast(&dummy[0])) };
                if (!jsIsException(cr) && cr.tag == JS_TAG_OBJECT) {
                    const pos_v = JS_GetPropertyStr(ctx, cr, if (is_vertical) "top" else "left");
                    const size_v = JS_GetPropertyStr(ctx, cr, if (is_vertical) "height" else "width");
                    const c_pos = extGetFloat64(ctx, pos_v);
                    const c_size = extGetFloat64(ctx, size_v);
                    JS_FreeValue(ctx, pos_v);
                    JS_FreeValue(ctx, size_v);
                    let cand: f64 = 0.0;
                    if (align_mode == 1) {
                        cand = c_pos - snap_origin;
                    } else if (align_mode == 2) {
                        cand = (c_pos + c_size) - (snap_origin + snap_view_size);
                    } else {
                        cand = (c_pos + c_size * 0.5) - (snap_origin + snap_view_size * 0.5);
                    }
                    cand = if (is_neg) @max(-max_scroll, @min(0.0, cand)) else @max(0.0, @min(max_scroll, cand));
                    const dist = @abs(cand - target);
                    if (!found.* || dist < best_dist.*) {
                        best_dist.* = dist;
                        best_pos.* = cand;
                        found.* = true;
                    }
                } else if (jsIsException(cr)) {
                    extClearExc(ctx);
                }
                JS_FreeValue(ctx, cr);
            }
            if (!is_nested_scroller) {
                extWalkScrollSnapCandidates(ctx, st, global, gcs, child, snap_origin, snap_view_size, target, max_scroll, is_vertical, is_neg, depth + 1, best_dist, best_pos, found);
            }
        }

        const next = JS_GetPropertyStr(ctx, child, "nextElementSibling");
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
}

fn extApplyScrollSnap(ctx: *JSContext, global: JSValue, el: JSValue, target: f64, max_scroll: f64, is_vertical: bool, is_neg: bool): f64 {
    const sup_v = JS_GetPropertyStr(ctx, el, "_suppressScrollSnap");
    const suppressed = extIsTruthy(ctx, sup_v);
    JS_FreeValue(ctx, sup_v);
    if (suppressed) return target;
    const st = getExtState(ctx) orelse return target;
    if (!JS_IsFunction(ctx, st.orig_get_bounding_client_rect)) return target;
    const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return target;

    let gargs: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
    if (jsIsException(cs)) {
        extClearExc(ctx);
        JS_FreeValue(ctx, cs);
        return target;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return target;

    let sst_buf: [64]u8 = [0; 64];
    let sst = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "scrollSnapType", sst_buf[0..]));
    if (sst.len == 0) sst = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "scroll-snap-type", sst_buf[0..]));
    if (sst.len == 0 || std.ascii.eqlIgnoreCase(sst, "none")) return target;

    let axis_tok: []const u8 = sst;
    let strict_tok: []const u8 = "proximity";
    if (sp := std.mem.indexOfScalar(u8, sst, ' ')) {
        axis_tok = extAsciiTrim(sst[0..sp]);
        const rest = extAsciiTrim(sst[sp + 1 ..]);
        if (rest.len > 0) strict_tok = rest;
    }
    const matches_axis = if (is_vertical)
        (std.ascii.eqlIgnoreCase(axis_tok, "y") || std.ascii.eqlIgnoreCase(axis_tok, "block") || std.ascii.eqlIgnoreCase(axis_tok, "both"))
    else
        (std.ascii.eqlIgnoreCase(axis_tok, "x") || std.ascii.eqlIgnoreCase(axis_tok, "inline") || std.ascii.eqlIgnoreCase(axis_tok, "both"));
    if (!matches_axis) return target;

    const is_mandatory = std.ascii.eqlIgnoreCase(strict_tok, "mandatory");

    let dummy: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_Call(ctx, st.orig_get_bounding_client_rect, el, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(r)) {
        extClearExc(ctx);
        JS_FreeValue(ctx, r);
        return target;
    }
    defer JS_FreeValue(ctx, r);
    if (r.tag != JS_TAG_OBJECT) return target;

    const orig_v = JS_GetPropertyStr(ctx, r, if (is_vertical) "top" else "left");
    const r_orig = extGetFloat64(ctx, orig_v);
    JS_FreeValue(ctx, orig_v);

    const bdr_start = extGetCssPxProp(ctx, cs, if (is_vertical) "borderTopWidth" else "borderLeftWidth");
    const sp_start = extGetCssPxProp(ctx, cs, if (is_vertical) "scrollPaddingTop" else "scrollPaddingLeft");
    const sp_end = extGetCssPxProp(ctx, cs, if (is_vertical) "scrollPaddingBottom" else "scrollPaddingRight");

    const cv = JS_GetPropertyStr(ctx, el, if (is_vertical) "clientHeight" else "clientWidth");
    const client_sz = extGetFloat64(ctx, cv);
    JS_FreeValue(ctx, cv);

    const snap_origin = r_orig + bdr_start + sp_start;
    const snap_view_size = @max(0.0, client_sz - sp_start - sp_end);

    let best_dist: f64 = 0.0;
    let best_pos: f64 = target;
    let found = false;
    extWalkScrollSnapCandidates(ctx, st, global, gcs, el, snap_origin, snap_view_size, target, max_scroll, is_vertical, is_neg, 0, &best_dist, &best_pos, &found);
    if (!found) return target;
    if (is_mandatory) return best_pos;
    if (best_dist <= @max(snap_view_size * 0.3, 100.0)) return best_pos;
    return target;
}

fn extHasAutoOrScrollOverflow(ctx: *JSContext, cs: JSValue, camel_prop: [*c]const u8, kebab_prop: [*c]const u8): bool {
    let buf: [32]u8 = [0; 32];
    let ov = extAsciiTrim(extGetPropStringAlloc(ctx, cs, camel_prop, buf[0..]));
    if (ov.len == 0) {
        ov = extAsciiTrim(extGetPropStringAlloc(ctx, cs, kebab_prop, buf[0..]));
    }
    if (ov.len == 0) {
        ov = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "overflow", buf[0..]));
    }
    return std.ascii.eqlIgnoreCase(ov, "auto") || std.ascii.eqlIgnoreCase(ov, "scroll");
}

fn extParseSnapAlignMode(chosen: []const u8): u8 {
    if (std.ascii.eqlIgnoreCase(chosen, "start")) return 1;
    if (std.ascii.eqlIgnoreCase(chosen, "end")) return 2;
    if (std.ascii.eqlIgnoreCase(chosen, "center")) return 3;
    return 0;
}

fn extWalkReconcileSnapDescendants(
    ctx: *JSContext,
    st: *ElementExtState,
    global: JSValue,
    gcs: JSValue,
    parent: JSValue,
    pad_left_edge: f64,
    pad_top_edge: f64,
    pad_right_edge: f64,
    pad_bottom_edge: f64,
    content_right: f64,
    content_bottom: f64,
    pad_l: f64,
    pad_t: f64,
    pad_r: f64,
    pad_b: f64,
    is_neg_x: bool,
    is_neg_y: bool,
    snap_origin_y: f64,
    snap_view_y: f64,
    snap_origin_x: f64,
    snap_view_x: f64,
    collect_scroll: bool,
    collect_snap_y: bool,
    collect_snap_x: bool,
    depth: u32,
    max_w: *f64,
    max_h: *f64,
    cands_y: [*]f64!,
    cand_count_y: *u32,
    cands_y_overflow: *bool,
    cands_x: [*]f64!,
    cand_count_x: *u32,
    cands_x_overflow: *bool,
) {
    if (depth >= 24) return;
    let child = JS_GetPropertyStr(ctx, parent, "firstElementChild");
    let count: u32 = 0;
    while (child.tag == JS_TAG_OBJECT && count < 512) : (count += 1) {
        let skip = false;
        let is_abspos = false;
        let clips_x = false;
        let clips_y = false;
        let is_nested_y = false;
        let is_nested_x = false;
        let align_y: u8 = 0;
        let align_x: u8 = 0;
        let gargs: [1]JSValue = [child];
        const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
        if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
            let dbuf: [32]u8 = [0; 32];
            const disp = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "display", dbuf[0..]));
            if (std.ascii.eqlIgnoreCase(disp, "none")) {
                skip = true;
            } else {
                if (collect_scroll) {
                    let pbuf: [24]u8 = [0; 24];
                    const pos = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "position", pbuf[0..]));
                    if (std.ascii.eqlIgnoreCase(pos, "fixed")) skip = true;
                    if (std.ascii.eqlIgnoreCase(pos, "absolute")) is_abspos = true;
                }
                if (!skip && (collect_scroll || collect_snap_x)) {
                    let oxbuf: [24]u8 = [0; 24];
                    const ox = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "overflowX", oxbuf[0..]));
                    if (ox.len > 0 && !std.ascii.eqlIgnoreCase(ox, "visible")) clips_x = true;
                    if (std.ascii.eqlIgnoreCase(ox, "auto") || std.ascii.eqlIgnoreCase(ox, "scroll") || std.ascii.eqlIgnoreCase(ox, "hidden")) {
                        is_nested_x = true;
                    }
                }
                if (!skip && (collect_scroll || collect_snap_y)) {
                    let oybuf: [24]u8 = [0; 24];
                    const oy = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "overflowY", oybuf[0..]));
                    if (oy.len > 0 && !std.ascii.eqlIgnoreCase(oy, "visible")) clips_y = true;
                    if (std.ascii.eqlIgnoreCase(oy, "auto") || std.ascii.eqlIgnoreCase(oy, "scroll") || std.ascii.eqlIgnoreCase(oy, "hidden")) {
                        is_nested_y = true;
                    }
                }
                if (!skip && depth < 16 && (collect_snap_y || collect_snap_x)) {
                    let ssa_buf: [64]u8 = [0; 64];
                    let ssa = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "scrollSnapAlign", ssa_buf[0..]));
                    if (ssa.len == 0) ssa = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "scroll-snap-align", ssa_buf[0..]));
                    if (ssa.len > 0 && !std.ascii.eqlIgnoreCase(ssa, "none")) {
                        let tok1: []const u8 = ssa;
                        let tok2: []const u8 = ssa;
                        if (sp := std.mem.indexOfScalar(u8, ssa, ' ')) {
                            tok1 = extAsciiTrim(ssa[0..sp]);
                            tok2 = extAsciiTrim(ssa[sp + 1 ..]);
                            if (tok2.len == 0) tok2 = tok1;
                        }
                        if (collect_snap_y) align_y = extParseSnapAlignMode(tok1);
                        if (collect_snap_x) align_x = extParseSnapAlignMode(tok2);
                    }
                }
            }
        } else if (jsIsException(cs)) {
            extClearExc(ctx);
        }
        JS_FreeValue(ctx, cs);

        if (!skip) {
            if (collect_scroll || align_y != 0 || align_x != 0) {
                let dummy: [1]JSValue = [jsUndefined()];
                const cr = unsafe { JS_Call(ctx, st.orig_get_bounding_client_rect, child, 0, @ptrCast(&dummy[0])) };
                if (!jsIsException(cr) && cr.tag == JS_TAG_OBJECT) {
                    const cr_lv = JS_GetPropertyStr(ctx, cr, "left");
                    const cr_tv = JS_GetPropertyStr(ctx, cr, "top");
                    const cr_rv = JS_GetPropertyStr(ctx, cr, "right");
                    const cr_bv = JS_GetPropertyStr(ctx, cr, "bottom");
                    const cr_l = extGetFloat64(ctx, cr_lv);
                    const cr_t = extGetFloat64(ctx, cr_tv);
                    const cr_r = extGetFloat64(ctx, cr_rv);
                    const cr_b = extGetFloat64(ctx, cr_bv);
                    JS_FreeValue(ctx, cr_lv);
                    JS_FreeValue(ctx, cr_tv);
                    JS_FreeValue(ctx, cr_rv);
                    JS_FreeValue(ctx, cr_bv);

                    if (collect_scroll) {
                        let c_right = extRoundSubpixel4(cr_r - pad_left_edge);
                        let c_bottom = extRoundSubpixel4(cr_b - pad_top_edge);
                        let use_pad_x = pad_r;
                        let use_pad_y = pad_b;
                        if (is_neg_x) {
                            const neg_x = extRoundSubpixel4(pad_right_edge - cr_l);
                            if (neg_x > c_right) {
                                c_right = neg_x;
                                use_pad_x = pad_l;
                            }
                        }
                        if (is_neg_y) {
                            const neg_y = extRoundSubpixel4(pad_bottom_edge - cr_t);
                            if (neg_y > c_bottom) {
                                c_bottom = neg_y;
                                use_pad_y = pad_t;
                            }
                        }
                        if (depth == 0 && !is_abspos) {
                            if (c_right > content_right + 0.01) {
                                max_w.* = @max(max_w.*, extRoundSubpixel4(c_right + use_pad_x));
                            }
                            if (c_bottom > content_bottom + 0.01) {
                                max_h.* = @max(max_h.*, extRoundSubpixel4(c_bottom + use_pad_y));
                            }
                        } else {
                            if (c_right > max_w.*) max_w.* = c_right;
                            if (c_bottom > max_h.*) max_h.* = c_bottom;
                        }
                    }

                    if (align_y != 0) {
                        const c_h = cr_b - cr_t;
                        let cand_y: f64 = 0.0;
                        if (align_y == 1) {
                            cand_y = cr_t - snap_origin_y;
                        } else if (align_y == 2) {
                            cand_y = (cr_t + c_h) - (snap_origin_y + snap_view_y);
                        } else {
                            cand_y = (cr_t + c_h * 0.5) - (snap_origin_y + snap_view_y * 0.5);
                        }
                        if (cand_count_y.* < 64) {
                            unsafe { cands_y[cand_count_y.*] = cand_y; }
                            cand_count_y.* += 1;
                        } else {
                            cands_y_overflow.* = true;
                        }
                    }

                    if (align_x != 0) {
                        const c_w = cr_r - cr_l;
                        let cand_x: f64 = 0.0;
                        if (align_x == 1) {
                            cand_x = cr_l - snap_origin_x;
                        } else if (align_x == 2) {
                            cand_x = (cr_l + c_w) - (snap_origin_x + snap_view_x);
                        } else {
                            cand_x = (cr_l + c_w * 0.5) - (snap_origin_x + snap_view_x * 0.5);
                        }
                        if (cand_count_x.* < 64) {
                            unsafe { cands_x[cand_count_x.*] = cand_x; }
                            cand_count_x.* += 1;
                        } else {
                            cands_x_overflow.* = true;
                        }
                    }
                } else if (jsIsException(cr)) {
                    extClearExc(ctx);
                }
                JS_FreeValue(ctx, cr);
            }

            const next_scroll = collect_scroll && (!clips_x || !clips_y);
            const next_snap_y = collect_snap_y && !is_nested_y && (depth + 1 < 16);
            const next_snap_x = collect_snap_x && !is_nested_x && (depth + 1 < 16);
            if (next_scroll || next_snap_y || next_snap_x) {
                extWalkReconcileSnapDescendants(
                    ctx, st, global, gcs, child,
                    pad_left_edge, pad_top_edge, pad_right_edge, pad_bottom_edge,
                    content_right, content_bottom,
                    pad_l, pad_t, pad_r, pad_b,
                    is_neg_x, is_neg_y,
                    snap_origin_y, snap_view_y,
                    snap_origin_x, snap_view_x,
                    next_scroll, next_snap_y, next_snap_x,
                    depth + 1,
                    max_w, max_h,
                    cands_y, cand_count_y, cands_y_overflow,
                    cands_x, cand_count_x, cands_x_overflow,
                );
            }
        }

        const next = JS_GetPropertyStr(ctx, child, "nextElementSibling");
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
}

fn extPickBestSnapPos(cands: [*]const f64!, count: u32, target: f64, max_scroll: f64, is_neg: bool): f64 {
    if (count == 0) return target;
    let best_dist: f64 = 0.0;
    let best_pos: f64 = target;
    let found = false;
    let i: u32 = 0;
    while (i < count) : (i += 1) {
        const raw = unsafe { cands[i] };
        const cand = if (is_neg) @max(-max_scroll, @min(0.0, raw)) else @max(0.0, @min(max_scroll, raw));
        const dist = @abs(cand - target);
        if (!found || dist < best_dist) {
            best_dist = dist;
            best_pos = cand;
            found = true;
        }
    }
    return best_pos;
}

fn extReconcileMandatoryScrollSnap(ctx: *JSContext, global: JSValue, el: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    if (extIsDocElementForOwner(ctx, global, el)) return;
    const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return;

    let gargs: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
    if (jsIsException(cs)) {
        extClearExc(ctx);
        JS_FreeValue(ctx, cs);
        return;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return;
    extReconcileMandatoryScrollSnapWithStyle(ctx, global, gcs, el, cs);
}

fn extReconcileMandatoryScrollSnapWithStyle(ctx: *JSContext, global: JSValue, gcs: JSValue, el: JSValue, cs: JSValue) {
    if (el.tag != JS_TAG_OBJECT || cs.tag != JS_TAG_OBJECT) return;
    if (extIsDocElementForOwner(ctx, global, el)) return;

    let sst_buf: [64]u8 = [0; 64];
    let sst = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "scrollSnapType", sst_buf[0..]));
    if (sst.len == 0) sst = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "scroll-snap-type", sst_buf[0..]));
    if (sst.len == 0) return;

    let axis_tok: []const u8 = sst;
    let rest_tok: []const u8 = "";
    if (sp := std.mem.indexOfScalar(u8, sst, ' ')) {
        axis_tok = extAsciiTrim(sst[0..sp]);
        rest_tok = extAsciiTrim(sst[sp + 1 ..]);
    }
    if (rest_tok.len == 0 || !std.ascii.eqlIgnoreCase(rest_tok, "mandatory")) return;
    const snap_y = std.ascii.eqlIgnoreCase(axis_tok, "y") || std.ascii.eqlIgnoreCase(axis_tok, "block") || std.ascii.eqlIgnoreCase(axis_tok, "both");
    const snap_x = std.ascii.eqlIgnoreCase(axis_tok, "x") || std.ascii.eqlIgnoreCase(axis_tok, "inline") || std.ascii.eqlIgnoreCase(axis_tok, "both");
    if (!snap_y && !snap_x) return;

    const do_y = snap_y && extHasScrollBoxFromStyle(ctx, cs, "overflowY", "overflow-y");
    const do_x = snap_x && extHasScrollBoxFromStyle(ctx, cs, "overflowX", "overflow-x");
    if (!do_y && !do_x) return;

    const sup_v = JS_GetPropertyStr(ctx, el, "_suppressScrollSnap");
    const suppressed = extIsTruthy(ctx, sup_v);
    JS_FreeValue(ctx, sup_v);

    // Fast single-pass path: reuse cs, rect(el), and one descendant walk for both
    // scrollHeight/scrollWidth bounds and mandatory snap candidates.
    const st = getExtState(ctx);
    let used_fast_path = false;
    let changed = false;
    let has_mandatory_snap_box = false;

    if (s := st) {
        if (JS_IsFunction(ctx, s.orig_get_bounding_client_rect)) {
            let tag_buf: [32]u8 = [0; 32];
            const tag = extGetElementLowerTag(ctx, el, tag_buf[0..]);
            const is_special = std.mem.eql(u8, tag, "body") ||
                std.mem.eql(u8, tag, "table") || std.mem.eql(u8, tag, "caption") ||
                std.mem.eql(u8, tag, "thead") || std.mem.eql(u8, tag, "tbody") ||
                std.mem.eql(u8, tag, "tfoot") || std.mem.eql(u8, tag, "tr") ||
                std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th") ||
                std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "textarea") ||
                std.mem.eql(u8, tag, "select") || std.mem.eql(u8, tag, "svg");
            if (!is_special) {
                let dbuf: [32]u8 = [0; 32];
                const disp = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "display", dbuf[0..]));
                const is_inline = std.ascii.eqlIgnoreCase(disp, "inline");
                const first_el = JS_GetPropertyStr(ctx, el, "firstElementChild");
                const has_el_child = first_el.tag == JS_TAG_OBJECT;
                JS_FreeValue(ctx, first_el);
                if (!is_inline && has_el_child) {
                    const hp_k = jsNewString(ctx, "part");
                    const hp_v = extCallMethod1(ctx, el, "hasAttribute", hp_k);
                    JS_FreeValue(ctx, hp_k);
                    const is_part = extIsTruthy(ctx, hp_v);
                    JS_FreeValue(ctx, hp_v);
                    if (!is_part) {
                        used_fast_path = true;
                        const prev_ign_v = JS_GetPropertyStr(ctx, global, "__capsurf_ignore_sticky");
                        const prev_ign = extIsTruthy(ctx, prev_ign_v);
                        JS_FreeValue(ctx, prev_ign_v);
                        * = JS_SetPropertyStr(ctx, global, "__capsurf_ignore_sticky", jsBool(true));
                        defer {
                            * = JS_SetPropertyStr(ctx, global, "__capsurf_ignore_sticky", jsBool(prev_ign));
                        }

                        let dummy: [1]JSValue = [jsUndefined()];
                        const r = unsafe { JS_Call(ctx, s.orig_get_bounding_client_rect, el, 0, @ptrCast(&dummy[0])) };
                        if (!jsIsException(r) && r.tag == JS_TAG_OBJECT) {
                            const rl_v = JS_GetPropertyStr(ctx, r, "left");
                            const rt_v = JS_GetPropertyStr(ctx, r, "top");
                            const rw_v = JS_GetPropertyStr(ctx, r, "width");
                            const rh_v = JS_GetPropertyStr(ctx, r, "height");
                            const r_left = extGetFloat64(ctx, rl_v);
                            const r_top = extGetFloat64(ctx, rt_v);
                            const raw_r_w = extGetFloat64(ctx, rw_v);
                            const raw_r_h = extGetFloat64(ctx, rh_v);
                            JS_FreeValue(ctx, rl_v);
                            JS_FreeValue(ctx, rt_v);
                            JS_FreeValue(ctx, rw_v);
                            JS_FreeValue(ctx, rh_v);

                            const bdr_l = extGetCssPxProp(ctx, cs, "borderLeftWidth");
                            const bdr_r = extGetCssPxProp(ctx, cs, "borderRightWidth");
                            const bdr_t = extGetCssPxProp(ctx, cs, "borderTopWidth");
                            const bdr_b = extGetCssPxProp(ctx, cs, "borderBottomWidth");
                            const pad_l = extGetCssPxProp(ctx, cs, "paddingLeft");
                            const pad_t = extGetCssPxProp(ctx, cs, "paddingTop");
                            const pad_r = extGetCssPxProp(ctx, cs, "paddingRight");
                            const pad_b = extGetCssPxProp(ctx, cs, "paddingBottom");
                            const r_w = extTryUnquantizeSubpixelSize(ctx, el, cs, "width", raw_r_w, pad_l + pad_r, bdr_l + bdr_r);
                            const r_h = extTryUnquantizeSubpixelSize(ctx, el, cs, "height", raw_r_h, pad_t + pad_b, bdr_t + bdr_b);

                            const cw_v = JS_GetPropertyStr(ctx, el, "clientWidth");
                            const ch_v = JS_GetPropertyStr(ctx, el, "clientHeight");
                            const cw = extGetFloat64(ctx, cw_v);
                            const ch = extGetFloat64(ctx, ch_v);
                            JS_FreeValue(ctx, cw_v);
                            JS_FreeValue(ctx, ch_v);

                            const raw_pad_w = @max(0.0, extRoundSubpixel4(r_w - bdr_l - bdr_r));
                            const raw_pad_h = @max(0.0, extRoundSubpixel4(r_h - bdr_t - bdr_b));
                            const sb_w = if (@round(raw_pad_w) - cw >= 1.0) (@round(raw_pad_w) - cw) else 0.0;
                            const sb_h = if (@round(raw_pad_h) - ch >= 1.0) (@round(raw_pad_h) - ch) else 0.0;
                            const eff_pad_w = @max(0.0, extRoundSubpixel4(raw_pad_w - sb_w));
                            const eff_pad_h = @max(0.0, extRoundSubpixel4(raw_pad_h - sb_h));

                            let max_w = eff_pad_w;
                            let max_h = eff_pad_h;
                            const pad_left_edge = r_left + bdr_l;
                            const pad_top_edge = r_top + bdr_t;
                            const pad_right_edge = pad_left_edge + eff_pad_w;
                            const pad_bottom_edge = pad_top_edge + eff_pad_h;
                            const content_right = @max(0.0, extRoundSubpixel4(eff_pad_w - pad_r));
                            const content_bottom = @max(0.0, extRoundSubpixel4(eff_pad_h - pad_b));
                            const is_neg_x = extIsNegativeScrollAxisFromStyle(ctx, cs, false);
                            const is_neg_y = extIsNegativeScrollAxisFromStyle(ctx, cs, true);

                            const sp_t = if (do_y && !suppressed) extGetCssPxProp(ctx, cs, "scrollPaddingTop") else 0.0;
                            const sp_b = if (do_y && !suppressed) extGetCssPxProp(ctx, cs, "scrollPaddingBottom") else 0.0;
                            const sp_l = if (do_x && !suppressed) extGetCssPxProp(ctx, cs, "scrollPaddingLeft") else 0.0;
                            const sp_r = if (do_x && !suppressed) extGetCssPxProp(ctx, cs, "scrollPaddingRight") else 0.0;

                            let cands_y: [64]f64 = [0.0; 64];
                            let cand_count_y: u32 = 0;
                            let cands_y_overflow = false;
                            let cands_x: [64]f64 = [0.0; 64];
                            let cand_count_x: u32 = 0;
                            let cands_x_overflow = false;

                            const prev_fast_v = JS_GetPropertyStr(ctx, global, "__capsurf_reconcile_snap_fast");
                            const prev_fast = extIsTruthy(ctx, prev_fast_v);
                            JS_FreeValue(ctx, prev_fast_v);
                            * = JS_SetPropertyStr(ctx, global, "__capsurf_reconcile_snap_fast", jsBool(true));
                            extWalkReconcileSnapDescendants(
                                ctx, s, global, gcs, el,
                                pad_left_edge, pad_top_edge, pad_right_edge, pad_bottom_edge,
                                content_right, content_bottom,
                                pad_l, pad_t, pad_r, pad_b,
                                is_neg_x, is_neg_y,
                                r_top + bdr_t + sp_t, @max(0.0, ch - sp_t - sp_b),
                                r_left + bdr_l + sp_l, @max(0.0, cw - sp_l - sp_r),
                                true, do_y && !suppressed, do_x && !suppressed,
                                0,
                                &max_w, &max_h,
                                unsafe { @ptrCast(&cands_y[0]) }, &cand_count_y, &cands_y_overflow,
                                unsafe { @ptrCast(&cands_x[0]) }, &cand_count_x, &cands_x_overflow,
                            );
                            * = JS_SetPropertyStr(ctx, global, "__capsurf_reconcile_snap_fast", jsBool(prev_fast));

                            if (do_y) {
                                const max_y = @max(0.0, @round(max_h) - ch);
                                if (max_y > 0.0) {
                                    has_mandatory_snap_box = true;
                                    const prev_v = JS_GetPropertyStr(ctx, el, "_scrollTop");
                                    const cur_y = if (extIsTruthy(ctx, prev_v)) extGetFloat64(ctx, prev_v) else 0.0;
                                    JS_FreeValue(ctx, prev_v);
                                    if (!suppressed) {
                                        const snapped_y = if (cands_y_overflow)
                                            extApplyScrollSnap(ctx, global, el, cur_y, max_y, true, is_neg_y)
                                        else
                                            extPickBestSnapPos(unsafe { @ptrCast(&cands_y[0]) }, cand_count_y, cur_y, max_y, is_neg_y);
                                        if (snapped_y != cur_y) {
                                            * = JS_SetPropertyStr(ctx, el, "_scrollTop", jsFloat(snapped_y));
                                            changed = true;
                                        }
                                    }
                                } else if (extHasAutoOrScrollOverflow(ctx, cs, "overflowY", "overflow-y")) {
                                    has_mandatory_snap_box = true;
                                }
                            }
                            if (do_x) {
                                const max_x = @max(0.0, @round(max_w) - cw);
                                if (max_x > 0.0) {
                                    has_mandatory_snap_box = true;
                                    const prev_v = JS_GetPropertyStr(ctx, el, "_scrollLeft");
                                    const cur_x = if (extIsTruthy(ctx, prev_v)) extGetFloat64(ctx, prev_v) else 0.0;
                                    JS_FreeValue(ctx, prev_v);
                                    if (!suppressed) {
                                        const snapped_x = if (cands_x_overflow)
                                            extApplyScrollSnap(ctx, global, el, cur_x, max_x, false, is_neg_x)
                                        else
                                            extPickBestSnapPos(unsafe { @ptrCast(&cands_x[0]) }, cand_count_x, cur_x, max_x, is_neg_x);
                                        if (snapped_x != cur_x) {
                                            * = JS_SetPropertyStr(ctx, el, "_scrollLeft", jsFloat(snapped_x));
                                            changed = true;
                                        }
                                    }
                                } else if (extHasAutoOrScrollOverflow(ctx, cs, "overflowX", "overflow-x")) {
                                    has_mandatory_snap_box = true;
                                }
                            }
                        } else if (jsIsException(r)) {
                            extClearExc(ctx);
                        }
                        JS_FreeValue(ctx, r);
                    }
                }
            }
        }
    }

    if (!used_fast_path) {
        if (do_y) {
            const sh_v = JS_GetPropertyStr(ctx, el, "scrollHeight");
            const ch_v = JS_GetPropertyStr(ctx, el, "clientHeight");
            const max_y = @max(0.0, extGetFloat64(ctx, sh_v) - extGetFloat64(ctx, ch_v));
            JS_FreeValue(ctx, sh_v);
            JS_FreeValue(ctx, ch_v);
            if (max_y > 0.0) {
                has_mandatory_snap_box = true;
                const prev_v = JS_GetPropertyStr(ctx, el, "_scrollTop");
                const cur_y = if (extIsTruthy(ctx, prev_v)) extGetFloat64(ctx, prev_v) else 0.0;
                JS_FreeValue(ctx, prev_v);
                const is_neg_y = extIsNegativeScrollAxisFromStyle(ctx, cs, true);
                const snapped_y = extApplyScrollSnap(ctx, global, el, cur_y, max_y, true, is_neg_y);
                if (snapped_y != cur_y) {
                    * = JS_SetPropertyStr(ctx, el, "_scrollTop", jsFloat(snapped_y));
                    changed = true;
                }
            } else if (extHasAutoOrScrollOverflow(ctx, cs, "overflowY", "overflow-y")) {
                has_mandatory_snap_box = true;
            }
        }
        if (do_x) {
            const sw_v = JS_GetPropertyStr(ctx, el, "scrollWidth");
            const cw_v = JS_GetPropertyStr(ctx, el, "clientWidth");
            const max_x = @max(0.0, extGetFloat64(ctx, sw_v) - extGetFloat64(ctx, cw_v));
            JS_FreeValue(ctx, sw_v);
            JS_FreeValue(ctx, cw_v);
            if (max_x > 0.0) {
                has_mandatory_snap_box = true;
                const prev_v = JS_GetPropertyStr(ctx, el, "_scrollLeft");
                const cur_x = if (extIsTruthy(ctx, prev_v)) extGetFloat64(ctx, prev_v) else 0.0;
                JS_FreeValue(ctx, prev_v);
                const is_neg_x = extIsNegativeScrollAxisFromStyle(ctx, cs, false);
                const snapped_x = extApplyScrollSnap(ctx, global, el, cur_x, max_x, false, is_neg_x);
                if (snapped_x != cur_x) {
                    * = JS_SetPropertyStr(ctx, el, "_scrollLeft", jsFloat(snapped_x));
                    changed = true;
                }
            } else if (extHasAutoOrScrollOverflow(ctx, cs, "overflowX", "overflow-x")) {
                has_mandatory_snap_box = true;
            }
        }
    }

    if (changed) {
        extTriggerScrollEvents(ctx, el);
    } else if (has_mandatory_snap_box) {
        extScheduleScrollEndTimer(ctx, el);
    }
}

fn extIsDocElementForOwner(ctx: *JSContext, global: JSValue, el: JSValue): bool {
    const od = JS_GetPropertyStr(ctx, el, "ownerDocument");
    if (od.tag == JS_TAG_OBJECT) {
        const ode = JS_GetPropertyStr(ctx, od, "documentElement");
        const is_match = extIsSameObj(el, ode);
        JS_FreeValue(ctx, ode);
        JS_FreeValue(ctx, od);
        if (is_match) return true;
    } else {
        JS_FreeValue(ctx, od);
    }
    const doc = JS_GetPropertyStr(ctx, global, "document");
    const doc_el = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "documentElement") else jsUndefined();
    const is_doc_el = extIsSameObj(el, doc_el);
    JS_FreeValue(ctx, doc_el);
    JS_FreeValue(ctx, doc);
    return is_doc_el;
}

fn extGetOwnerView(ctx: *JSContext, global: JSValue, el: JSValue): JSValue {
    const od = JS_GetPropertyStr(ctx, el, "ownerDocument");
    if (od.tag == JS_TAG_OBJECT) {
        const dv = JS_GetPropertyStr(ctx, od, "defaultView");
        JS_FreeValue(ctx, od);
        if (dv.tag == JS_TAG_OBJECT) return dv;
        JS_FreeValue(ctx, dv);
    } else {
        JS_FreeValue(ctx, od);
    }
    return JS_GetPropertyStr(ctx, global, "window");
}

@c fn qjs_element_get_scroll_top(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!extHasLayoutBox(ctx, global, this_val)) return jsInt(0);

    const is_doc_el = extIsDocElementForOwner(ctx, global, this_val);

    if (is_doc_el) {
        const win = extGetOwnerView(ctx, global, this_val);
        if (win.tag == JS_TAG_OBJECT) {
            const sy = JS_GetPropertyStr(ctx, win, "scrollY");
            if (sy.tag == JS_TAG_INT || sy.tag == JS_TAG_FLOAT64) {
                JS_FreeValue(ctx, win);
                return sy;
            }
            JS_FreeValue(ctx, sy);
            const py = JS_GetPropertyStr(ctx, win, "pageYOffset");
            if (py.tag == JS_TAG_INT || py.tag == JS_TAG_FLOAT64) {
                JS_FreeValue(ctx, win);
                return py;
            }
            JS_FreeValue(ctx, py);
        }
        JS_FreeValue(ctx, win);
    }

    const st_v = JS_GetPropertyStr(ctx, this_val, "_scrollTop");
    if (!is_doc_el && !extHasScrollBox(ctx, global, this_val, "overflowY", "overflow-y")) {
        JS_FreeValue(ctx, st_v);
        return jsInt(0);
    }
    if (extIsTruthy(ctx, st_v)) return st_v;
    JS_FreeValue(ctx, st_v);
    return jsInt(0);
}

@c fn qjs_element_set_scroll_top(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!extHasLayoutBox(ctx, global, this_val)) return jsUndefined();

    const v = if (argc >= 1) unsafe { argv[0] } else jsInt(0);
    let num = extGetFloat64(ctx, v);
    if (std.math.isNan(num)) num = 0.0;

    const is_doc_el = extIsDocElementForOwner(ctx, global, this_val);

    let max_scroll: f64 = 0.0;
    let have_max = false;
    if (!is_doc_el) {
        if (st := getExtState(ctx)) {
            const m = extComputeScrollMetrics(ctx, st, global, this_val);
            if (!m.use_orig) {
                max_scroll = @max(0.0, extRoundSubpixel4(m.max_h - m.eff_pad_h));
                have_max = true;
            }
        }
    }
    if (!have_max) {
        const sh_v = JS_GetPropertyStr(ctx, this_val, "scrollHeight");
        const ch_v = JS_GetPropertyStr(ctx, this_val, "clientHeight");
        const sh = extGetFloat64(ctx, sh_v);
        const ch = extGetFloat64(ctx, ch_v);
        JS_FreeValue(ctx, sh_v);
        JS_FreeValue(ctx, ch_v);
        max_scroll = @max(0.0, sh - ch);
    }

    const is_neg = !is_doc_el && extIsNegativeScrollAxis(ctx, global, this_val, true);
    let target = if (is_neg) @max(-max_scroll, @min(0.0, num)) else @max(0.0, @min(max_scroll, num));

    if (!is_doc_el && !extHasScrollBox(ctx, global, this_val, "overflowY", "overflow-y")) {
        target = 0.0;
    } else if (!is_doc_el && max_scroll > 0.0) {
        target = extApplyScrollSnap(ctx, global, this_val, target, max_scroll, true, is_neg);
    }

    const prev_v = JS_GetPropertyStr(ctx, this_val, "_scrollTop");
    const prev = if (extIsTruthy(ctx, prev_v)) extGetFloat64(ctx, prev_v) else 0.0;
    JS_FreeValue(ctx, prev_v);

    * = JS_SetPropertyStr(ctx, this_val, "_scrollTop", jsFloat(target));

    if (is_doc_el) {
        const win = extGetOwnerView(ctx, global, this_val);
        if (win.tag == JS_TAG_OBJECT) {
            const sto = JS_GetPropertyStr(ctx, win, "scrollTo");
            if (JS_IsFunction(ctx, sto)) {
                const sx_v = JS_GetPropertyStr(ctx, win, "scrollX");
                const sx = if (extIsTruthy(ctx, sx_v)) extGetFloat64(ctx, sx_v) else 0.0;
                JS_FreeValue(ctx, sx_v);
                let sargs: [2]JSValue = [jsFloat(sx), jsFloat(target)];
                const r = unsafe { JS_Call(ctx, sto, win, 2, @ptrCast(&sargs[0])) };
                if (jsIsException(r)) extClearExc(ctx);
                JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, sto);
                JS_FreeValue(ctx, win);
                return jsUndefined();
            }
            JS_FreeValue(ctx, sto);
        }
        JS_FreeValue(ctx, win);
    }

    if (prev != target) {
        extTriggerScrollEvents(ctx, this_val);
    } else {
        extFlushPendingScrollEnd(ctx, this_val);
    }
    return jsUndefined();
}

@c fn qjs_element_get_scroll_left(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!extHasLayoutBox(ctx, global, this_val)) return jsInt(0);

    const is_doc_el = extIsDocElementForOwner(ctx, global, this_val);

    if (is_doc_el) {
        const win = extGetOwnerView(ctx, global, this_val);
        if (win.tag == JS_TAG_OBJECT) {
            const sx = JS_GetPropertyStr(ctx, win, "scrollX");
            if (sx.tag == JS_TAG_INT || sx.tag == JS_TAG_FLOAT64) {
                JS_FreeValue(ctx, win);
                return sx;
            }
            JS_FreeValue(ctx, sx);
            const px = JS_GetPropertyStr(ctx, win, "pageXOffset");
            if (px.tag == JS_TAG_INT || px.tag == JS_TAG_FLOAT64) {
                JS_FreeValue(ctx, win);
                return px;
            }
            JS_FreeValue(ctx, px);
        }
        JS_FreeValue(ctx, win);
    }

    const sl_v = JS_GetPropertyStr(ctx, this_val, "_scrollLeft");
    if (!is_doc_el && !extHasScrollBox(ctx, global, this_val, "overflowX", "overflow-x")) {
        JS_FreeValue(ctx, sl_v);
        return jsInt(0);
    }
    if (extIsTruthy(ctx, sl_v)) return sl_v;
    JS_FreeValue(ctx, sl_v);
    return jsInt(0);
}

@c fn qjs_element_set_scroll_left(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!extHasLayoutBox(ctx, global, this_val)) return jsUndefined();

    const v = if (argc >= 1) unsafe { argv[0] } else jsInt(0);
    let num = extGetFloat64(ctx, v);
    if (std.math.isNan(num)) num = 0.0;

    const is_doc_el = extIsDocElementForOwner(ctx, global, this_val);

    let max_scroll: f64 = 0.0;
    let have_max = false;
    if (!is_doc_el) {
        if (st := getExtState(ctx)) {
            const m = extComputeScrollMetrics(ctx, st, global, this_val);
            if (!m.use_orig) {
                max_scroll = @max(0.0, extRoundSubpixel4(m.max_w - m.eff_pad_w));
                have_max = true;
            }
        }
    }
    if (!have_max) {
        const sw_v = JS_GetPropertyStr(ctx, this_val, "scrollWidth");
        const cw_v = JS_GetPropertyStr(ctx, this_val, "clientWidth");
        const sw = extGetFloat64(ctx, sw_v);
        const cw = extGetFloat64(ctx, cw_v);
        JS_FreeValue(ctx, sw_v);
        JS_FreeValue(ctx, cw_v);
        max_scroll = @max(0.0, sw - cw);
    }

    const is_neg = !is_doc_el && extIsNegativeScrollAxis(ctx, global, this_val, false);
    let target = if (is_neg) @max(-max_scroll, @min(0.0, num)) else @max(0.0, @min(max_scroll, num));

    if (!is_doc_el && !extHasScrollBox(ctx, global, this_val, "overflowX", "overflow-x")) {
        target = 0.0;
    } else if (!is_doc_el && max_scroll > 0.0) {
        target = extApplyScrollSnap(ctx, global, this_val, target, max_scroll, false, is_neg);
    }

    const prev_v = JS_GetPropertyStr(ctx, this_val, "_scrollLeft");
    const prev = if (extIsTruthy(ctx, prev_v)) extGetFloat64(ctx, prev_v) else 0.0;
    JS_FreeValue(ctx, prev_v);

    * = JS_SetPropertyStr(ctx, this_val, "_scrollLeft", jsFloat(target));

    if (is_doc_el) {
        const win = extGetOwnerView(ctx, global, this_val);
        if (win.tag == JS_TAG_OBJECT) {
            const sto = JS_GetPropertyStr(ctx, win, "scrollTo");
            if (JS_IsFunction(ctx, sto)) {
                const sy_v = JS_GetPropertyStr(ctx, win, "scrollY");
                const sy = if (extIsTruthy(ctx, sy_v)) extGetFloat64(ctx, sy_v) else 0.0;
                JS_FreeValue(ctx, sy_v);
                let sargs: [2]JSValue = [jsFloat(target), jsFloat(sy)];
                const r = unsafe { JS_Call(ctx, sto, win, 2, @ptrCast(&sargs[0])) };
                if (jsIsException(r)) extClearExc(ctx);
                JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, sto);
                JS_FreeValue(ctx, win);
                return jsUndefined();
            }
            JS_FreeValue(ctx, sto);
        }
        JS_FreeValue(ctx, win);
    }

    if (prev != target) {
        extTriggerScrollEvents(ctx, this_val);
    } else {
        extFlushPendingScrollEnd(ctx, this_val);
    }
    return jsUndefined();
}

@c fn qjs_domrect_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const o = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, o, "x", JS_GetPropertyStr(ctx, this_val, "x"));
    * = JS_SetPropertyStr(ctx, o, "y", JS_GetPropertyStr(ctx, this_val, "y"));
    * = JS_SetPropertyStr(ctx, o, "width", JS_GetPropertyStr(ctx, this_val, "width"));
    * = JS_SetPropertyStr(ctx, o, "height", JS_GetPropertyStr(ctx, this_val, "height"));
    * = JS_SetPropertyStr(ctx, o, "top", JS_GetPropertyStr(ctx, this_val, "top"));
    * = JS_SetPropertyStr(ctx, o, "right", JS_GetPropertyStr(ctx, this_val, "right"));
    * = JS_SetPropertyStr(ctx, o, "bottom", JS_GetPropertyStr(ctx, this_val, "bottom"));
    * = JS_SetPropertyStr(ctx, o, "left", JS_GetPropertyStr(ctx, this_val, "left"));
    return o;
}

fn extMakeDomRect(ctx: *JSContext, x: f64, y: f64, w: f64, h: f64): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = JS_GetPropertyStr(ctx, global, "DOMRect");
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        let cargs: [4]JSValue = [jsFloat(x), jsFloat(y), jsFloat(w), jsFloat(h)];
        const r = unsafe { JS_CallConstructor(ctx, ctor, 4, @ptrCast(&cargs[0])) };
        if (!jsIsException(r)) return r;
        extClearExc(ctx);
    }
    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(x));
    * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(y));
    * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(w));
    * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(h));
    * = JS_SetPropertyStr(ctx, obj, "top", jsFloat(y));
    * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(x + w));
    * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(y + h));
    * = JS_SetPropertyStr(ctx, obj, "left", jsFloat(x));
    webidlDefineMethod(ctx, obj, "toJSON", qjs_domrect_to_json, 0);
    return obj;
}

fn extGetPositiveAttrPx(ctx: *JSContext, el: JSValue, attr: []const u8): f64 {
    const k = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, k);
    const val = extCallMethod1(ctx, el, "getAttribute", k);
    if (jsIsException(val)) {
        extClearExc(ctx);
        return 0.0;
    }
    defer JS_FreeValue(ctx, val);
    if (!extIsTruthy(ctx, val)) return 0.0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        extClearExc(ctx);
        return 0.0;
    }
    defer JS_FreeCString(ctx, ptr);
    const v = extParseFloatPrefix(unsafe { ptr.?[0..len] });
    if (extIsFinite(v) && v > 0.0) return v;
    return 0.0;
}

fn extParseAngleRad(s: []const u8): f64 {
    const t = extAsciiTrim(s);
    const v = extParseFloatPrefix(t);
    if (!extIsFinite(v)) return 0.0;
    if (std.mem.endsWith(u8, t, "turn")) return v * 2.0 * std.math.pi;
    if (std.mem.endsWith(u8, t, "grad")) return v * std.math.pi / 200.0;
    if (std.mem.endsWith(u8, t, "rad")) return v;
    return v * std.math.pi / 180.0;
}

fn extTransformIsNativeTranslate(s: []const u8): bool {
    const trimmed = extAsciiTrim(s);
    if (trimmed.len == 0 || std.ascii.eqlIgnoreCase(trimmed, "none")) return false;
    const open_idx = std.mem.indexOfScalar(u8, trimmed, '(') orelse return false;
    const close_idx = std.mem.indexOfScalarPos(u8, trimmed, open_idx + 1, ')') orelse return false;
    // Only single translate*() function is handled by cascade.cp / moli_adapter.cp
    if (extAsciiTrim(trimmed[close_idx + 1 ..]).len != 0) return false;
    const fn_name = extAsciiTrim(trimmed[0..open_idx]);
    return std.ascii.eqlIgnoreCase(fn_name, "translate") ||
        std.ascii.eqlIgnoreCase(fn_name, "translateX") ||
        std.ascii.eqlIgnoreCase(fn_name, "translateY") ||
        std.ascii.eqlIgnoreCase(fn_name, "translate3d");
}

fn extParseTransformScale(s: []const u8, skip_translate: bool, out_sx: *f64, out_sy: *f64, out_tx: *f64, out_ty: *f64) {
    const trimmed = extAsciiTrim(s);
    if (trimmed.len == 0 || std.mem.eql(u8, trimmed, "none")) return;
    let pos: usize = 0;
    let active_persp: f64 = 0.0;
    while (pos < trimmed.len) {
        const paren_opt = std.mem.indexOfScalarPos(u8, trimmed, pos, '(');
        const paren_idx = paren_opt orelse break;
        const close_opt = std.mem.indexOfScalarPos(u8, trimmed, paren_idx + 1, ')');
        const close_idx = close_opt orelse break;
        const fn_name = extAsciiTrim(trimmed[pos..paren_idx]);
        const inner = trimmed[paren_idx + 1 .. close_idx];
        if (std.mem.eql(u8, fn_name, "scale")) {
            let it = std.mem.tokenizeAny(u8, inner, " ,\t\n\r\x0c");
            if (t0 := it.next()) {
                const sx_v = extParseFloatPrefix(t0);
                if (extIsFinite(sx_v)) {
                    if (t1 := it.next()) {
                        const sy_v = extParseFloatPrefix(t1);
                        if (extIsFinite(sy_v)) {
                            out_sx.* *= sx_v;
                            out_sy.* *= sy_v;
                        }
                    } else {
                        out_sx.* *= sx_v;
                        out_sy.* *= sx_v;
                    }
                }
            }
        } else if (std.mem.eql(u8, fn_name, "scaleX")) {
            const v = extParseFloatPrefix(extAsciiTrim(inner));
            if (extIsFinite(v)) out_sx.* *= v;
        } else if (std.mem.eql(u8, fn_name, "scaleY")) {
            const v = extParseFloatPrefix(extAsciiTrim(inner));
            if (extIsFinite(v)) out_sy.* *= v;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "rotateX")) {
            const rad = extParseAngleRad(inner);
            out_sy.* *= @abs(@cos(rad));
        } else if (std.ascii.eqlIgnoreCase(fn_name, "rotateY")) {
            const rad = extParseAngleRad(inner);
            out_sx.* *= @abs(@cos(rad));
        } else if (std.ascii.eqlIgnoreCase(fn_name, "perspective")) {
            const pv = extParseFloatPrefix(extAsciiTrim(inner));
            if (extIsFinite(pv) && pv > 0.0) active_persp = pv;
        } else if (std.ascii.eqlIgnoreCase(fn_name, "translateZ")) {
            const tz = extParseFloatPrefix(extAsciiTrim(inner));
            if (active_persp > 0.0 && extIsFinite(tz) && active_persp > tz) {
                const ps = active_persp / (active_persp - tz);
                out_sx.* *= ps;
                out_sy.* *= ps;
            }
        } else if (std.mem.eql(u8, fn_name, "matrix")) {
            let it = std.mem.tokenizeAny(u8, inner, " ,\t\n\r\x0c");
            let vals: [6]f64 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
            let count: usize = 0;
            while (count < 6) {
                const tok = it.next() orelse break;
                vals[count] = extParseFloatPrefix(tok);
                count += 1;
            }
            if (count == 6) {
                const a = vals[0];
                const b = vals[1];
                const c = vals[2];
                const d = vals[3];
                const tx = vals[4];
                const ty = vals[5];
                if (b == 0.0 && c == 0.0) {
                    out_sx.* *= a;
                    out_sy.* *= d;
                } else {
                    out_sx.* *= @sqrt(a * a + b * b);
                    out_sy.* *= @sqrt(c * c + d * d);
                }
                if (!skip_translate) {
                    if (extIsFinite(tx)) out_tx.* += tx;
                    if (extIsFinite(ty)) out_ty.* += ty;
                }
            }
        } else if (std.mem.eql(u8, fn_name, "matrix3d")) {
            let it = std.mem.tokenizeAny(u8, inner, " ,\t\n\r\x0c");
            let vals: [16]f64 = [0.0; 16];
            let count: usize = 0;
            while (count < 16) {
                const tok = it.next() orelse break;
                vals[count] = extParseFloatPrefix(tok);
                count += 1;
            }
            if (count == 16) {
                const m15 = vals[15];
                const w_div = if (extIsFinite(m15) && @abs(m15) > 1.0e-6) m15 else 1.0;
                const sx_v = @sqrt(vals[0] * vals[0] + vals[1] * vals[1]) / @abs(w_div);
                const sy_v = @sqrt(vals[4] * vals[4] + vals[5] * vals[5]) / @abs(w_div);
                if (extIsFinite(sx_v)) out_sx.* *= sx_v;
                if (extIsFinite(sy_v)) out_sy.* *= sy_v;
                if (!skip_translate) {
                    const tx = vals[12] / w_div;
                    const ty = vals[13] / w_div;
                    if (extIsFinite(tx)) out_tx.* += tx;
                    if (extIsFinite(ty)) out_ty.* += ty;
                }
            }
        }
        pos = close_idx + 1;
    }
}

fn extGetElementTransformScale(ctx: *JSContext, cur: JSValue, gcs: JSValue, win: JSValue, out_sx: *f64, out_sy: *f64, out_tx: *f64, out_ty: *f64) {
    let inline_buf: [256]u8 = [0; 256];
    let inline_str: []const u8 = "";
    const st_obj = JS_GetPropertyStr(ctx, cur, "style");
    if (st_obj.tag == JS_TAG_OBJECT) {
        const ilen = extGetPropStringLen(ctx, st_obj, "transform", inline_buf[0..]);
        inline_str = extAsciiTrim(inline_buf[0..ilen]);
    }
    JS_FreeValue(ctx, st_obj);
    let skip_translate = extTransformIsNativeTranslate(inline_str);
    if (!skip_translate && inline_str.len == 0) {
        const nt_chk = extCallGlobal1(ctx, "__capsurf_has_native_transform_translate", cur);
        skip_translate = extIsTruthy(ctx, nt_chk);
        JS_FreeValue(ctx, nt_chk);
    }

    let applied = false;
    // Prefer exact inline perspective() transform over 6-decimal rounded computed matrix3d()
    if (inline_str.len > 0 && !std.ascii.eqlIgnoreCase(inline_str, "none") &&
        std.mem.indexOf(u8, inline_str, "perspective(") != null)
    {
        extParseTransformScale(inline_str, skip_translate, out_sx, out_sy, out_tx, out_ty);
        applied = true;
    }
    if (!applied && JS_IsFunction(ctx, gcs)) {
        let args: [1]JSValue = [cur];
        const cs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&args[0])) };
        if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
            let tbuf: [256]u8 = [0; 256];
            const tlen = extGetPropStringLen(ctx, cs, "transform", tbuf[0..]);
            const tstr = extAsciiTrim(tbuf[0..tlen]);
            if (tstr.len > 0 && !std.ascii.eqlIgnoreCase(tstr, "none")) {
                if (!(std.mem.eql(u8, tstr, "matrix(1, 0, 0, 1, 0, 0)") &&
                    inline_str.len > 0 && !std.ascii.eqlIgnoreCase(inline_str, "none")))
                {
                    extParseTransformScale(tstr, skip_translate, out_sx, out_sy, out_tx, out_ty);
                    applied = true;
                }
            }
        } else if (jsIsException(cs)) {
            extClearExc(ctx);
        }
        JS_FreeValue(ctx, cs);
    }
    if (!applied && inline_str.len > 0 && !std.ascii.eqlIgnoreCase(inline_str, "none")) {
        extParseTransformScale(inline_str, skip_translate, out_sx, out_sy, out_tx, out_ty);
    }
}

fn extGetTransformOriginPx(ctx: *JSContext, el: JSValue, gcs: JSValue, win: JSValue, w: f64, h: f64, out_ox: *f64, out_oy: *f64) {
    out_ox.* = w * 0.5;
    out_oy.* = h * 0.5;
    if (!JS_IsFunction(ctx, gcs)) return;
    let args: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&args[0])) };
    if (jsIsException(cs)) {
        extClearExc(ctx);
        JS_FreeValue(ctx, cs);
        return;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return;
    let obuf: [64]u8 = [0; 64];
    const olen = extGetPropStringLen(ctx, cs, "transformOrigin", obuf[0..]);
    const ostr = extAsciiTrim(obuf[0..olen]);
    if (ostr.len == 0) return;
    let it = std.mem.tokenizeAny(u8, ostr, " \t\n\r\x0c");
    if (t0 := it.next()) {
        if (std.mem.endsWith(u8, t0, "px")) {
            const v0 = extParseFloatPrefix(t0);
            if (extIsFinite(v0)) out_ox.* = v0;
        } else if (std.mem.endsWith(u8, t0, "%")) {
            const v0 = extParseFloatPrefix(t0);
            if (extIsFinite(v0)) out_ox.* = w * v0 / 100.0;
        } else if (std.ascii.eqlIgnoreCase(t0, "left")) {
            out_ox.* = 0.0;
        } else if (std.ascii.eqlIgnoreCase(t0, "right")) {
            out_ox.* = w;
        }
    }
    if (t1 := it.next()) {
        if (std.mem.endsWith(u8, t1, "px")) {
            const v1 = extParseFloatPrefix(t1);
            if (extIsFinite(v1)) out_oy.* = v1;
        } else if (std.mem.endsWith(u8, t1, "%")) {
            const v1 = extParseFloatPrefix(t1);
            if (extIsFinite(v1)) out_oy.* = h * v1 / 100.0;
        } else if (std.ascii.eqlIgnoreCase(t1, "top")) {
            out_oy.* = 0.0;
        } else if (std.ascii.eqlIgnoreCase(t1, "bottom")) {
            out_oy.* = h;
        }
    }
}

fn extGetAncestorTransformScale(ctx: *JSContext, el: JSValue, gcs: JSValue, win: JSValue, out_sx: *f64, out_sy: *f64, out_tx: *f64, out_ty: *f64) {
    out_sx.* = 1.0;
    out_sy.* = 1.0;
    out_tx.* = 0.0;
    out_ty.* = 0.0;
    if (el.tag != JS_TAG_OBJECT) return;
    let cur = JS_DupValue(ctx, el);
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 256) : (depth += 1) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        const nt = extGetInt32(ctx, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt != 1) break;
        extGetElementTransformScale(ctx, cur, gcs, win, out_sx, out_sy, out_tx, out_ty);
        let next = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentNode");
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
}

fn extApplyScaleAroundOrigin(rx: *f64, ry: *f64, rw: *f64, rh: *f64, sx: f64, sy: f64, tx: f64, ty: f64, ox: f64, oy: f64, box_x: f64, box_y: f64) {
    if (sx != 1.0 || sy != 1.0) {
        const px = box_x + ox;
        const py = box_y + oy;
        if (sx >= 0.0) {
            rx.* = px + (rx.* - px) * sx;
            rw.* = rw.* * sx;
        } else {
            rx.* = px + (rx.* + rw.* - px) * sx;
            rw.* = -rw.* * sx;
        }
        if (sy >= 0.0) {
            ry.* = py + (ry.* - py) * sy;
            rh.* = rh.* * sy;
        } else {
            ry.* = py + (ry.* + rh.* - py) * sy;
            rh.* = -rh.* * sy;
        }
    }
    rx.* += tx;
    ry.* += ty;
}

fn extMakeScaledDomRect(ctx: *JSContext, el: JSValue, gcs: JSValue, win: JSValue, x: f64, y: f64, w: f64, h: f64): JSValue {
    let rx = x;
    let ry = y;
    let rw = w;
    let rh = h;
    if (el.tag != JS_TAG_OBJECT) {
        return extMakeDomRect(ctx, rx, ry, rw, rh);
    }

    let self_sx: f64 = 1.0;
    let self_sy: f64 = 1.0;
    let self_tx: f64 = 0.0;
    let self_ty: f64 = 0.0;
    extGetElementTransformScale(ctx, el, gcs, win, &self_sx, &self_sy, &self_tx, &self_ty);
    if (self_sx != 1.0 || self_sy != 1.0 || self_tx != 0.0 || self_ty != 0.0) {
        let ox: f64 = w * 0.5;
        let oy: f64 = h * 0.5;
        if (self_sx != 1.0 || self_sy != 1.0) {
            extGetTransformOriginPx(ctx, el, gcs, win, w, h, &ox, &oy);
        }
        extApplyScaleAroundOrigin(&rx, &ry, &rw, &rh, self_sx, self_sy, self_tx, self_ty, ox, oy, x, y);
    }

    const st_opt = getExtState(ctx);
    let win_scroll_loaded = false;
    let win_x: f64 = 0.0;
    let win_y: f64 = 0.0;

    let cur = JS_GetPropertyStr(ctx, el, "parentElement");
    if (cur.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, cur);
        cur = JS_GetPropertyStr(ctx, el, "parentNode");
    }
    let depth: usize = 1;
    while (cur.tag == JS_TAG_OBJECT && depth < 256) : (depth += 1) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        const nt = extGetInt32(ctx, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt != 1) break;

        let anc_sx: f64 = 1.0;
        let anc_sy: f64 = 1.0;
        let anc_tx: f64 = 0.0;
        let anc_ty: f64 = 0.0;
        extGetElementTransformScale(ctx, cur, gcs, win, &anc_sx, &anc_sy, &anc_tx, &anc_ty);
        if (anc_sx != 1.0 || anc_sy != 1.0 || anc_tx != 0.0 || anc_ty != 0.0) {
            let ax: f64 = 0.0;
            let ay: f64 = 0.0;
            let aox: f64 = 0.0;
            let aoy: f64 = 0.0;
            if (anc_sx != 1.0 || anc_sy != 1.0) {
                let aw: f64 = 0.0;
                let ah: f64 = 0.0;
                if (st := st_opt) {
                    if (JS_IsFunction(ctx, st.orig_get_bounding_client_rect)) {
                        const nid_v = JS_GetPropertyStr(ctx, cur, "_nid");
                        const has_nid = (nid_v.tag == JS_TAG_INT || nid_v.tag == JS_TAG_FLOAT64) && extGetFloat64(ctx, nid_v) > 0.0;
                        JS_FreeValue(ctx, nid_v);
                        if (has_nid) {
                            let dummy: [1]JSValue = [jsUndefined()];
                            const raw_ar = unsafe { JS_Call(ctx, st.orig_get_bounding_client_rect, cur, 0, @ptrCast(&dummy[0])) };
                            if (jsIsException(raw_ar)) {
                                extClearExc(ctx);
                            } else if (raw_ar.tag == JS_TAG_OBJECT) {
                                if (!win_scroll_loaded) {
                                    win_x = extGetWinScroll(ctx, win, "scrollX", "pageXOffset");
                                    win_y = extGetWinScroll(ctx, win, "scrollY", "pageYOffset");
                                    win_scroll_loaded = true;
                                }
                                ax = extGetCssPxProp(ctx, raw_ar, "x") - win_x;
                                ay = extGetCssPxProp(ctx, raw_ar, "y") - win_y;
                                aw = extGetCssPxProp(ctx, raw_ar, "width");
                                ah = extGetCssPxProp(ctx, raw_ar, "height");
                            }
                            JS_FreeValue(ctx, raw_ar);
                        }
                    }
                }
                extGetTransformOriginPx(ctx, cur, gcs, win, aw, ah, &aox, &aoy);
            }
            extApplyScaleAroundOrigin(&rx, &ry, &rw, &rh, anc_sx, anc_sy, anc_tx, anc_ty, aox, aoy, ax, ay);
        }

        let next = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentNode");
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return extMakeDomRect(ctx, rx, ry, rw, rh);
}

fn extGetShadowEffectiveTextLen(ctx: *JSContext, el: JSValue): usize {
    if (el.tag != JS_TAG_OBJECT) return 0;
    const tc = JS_GetPropertyStr(ctx, el, "textContent");
    if (extIsTruthy(ctx, tc)) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, tc, 0);
        JS_FreeValue(ctx, tc);
        if (ptr != null) {
            const trimmed = extAsciiTrim(unsafe { ptr.?[0..len] });
            const tlen = trimmed.len;
            JS_FreeCString(ctx, ptr);
            if (tlen > 0) return tlen;
        }
    } else {
        JS_FreeValue(ctx, tc);
    }

    let tbuf: [32]u8 = [0; 32];
    const tag_len = extGetElementLowerTagLen(ctx, el, tbuf[0..]);
    const tag = tbuf[0..tag_len];
    if (std.mem.eql(u8, tag, "slot")) {
        return extCollectSlotTextLen(ctx, el);
    }
    const qsa = JS_GetPropertyStr(ctx, el, "querySelectorAll");
    if (JS_IsFunction(ctx, qsa)) {
        const sl_s = jsNewString(ctx, "slot");
        let args: [1]JSValue = [sl_s];
        const slots = unsafe { JS_Call(ctx, qsa, el, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, sl_s);
        JS_FreeValue(ctx, qsa);
        if (!jsIsException(slots) && slots.tag == JS_TAG_OBJECT) {
            defer JS_FreeValue(ctx, slots);
            const len_v = JS_GetPropertyStr(ctx, slots, "length");
            const len = extGetInt32(ctx, len_v);
            JS_FreeValue(ctx, len_v);
            let i: i32 = 0;
            while (i < len) : (i += 1) {
                const sl = JS_GetPropertyUint32(ctx, slots, @as(u32, @intCast(i)));
                const slen = extCollectSlotTextLen(ctx, sl);
                JS_FreeValue(ctx, sl);
                if (slen > 0) return slen;
            }
        } else {
            if (jsIsException(slots)) extClearExc(ctx);
            JS_FreeValue(ctx, slots);
        }
    } else {
        JS_FreeValue(ctx, qsa);
    }
    return 0;
}

fn extCollectSlotTextLen(ctx: *JSContext, sl: JSValue): usize {
    if (sl.tag != JS_TAG_OBJECT) return 0;
    const an = JS_GetPropertyStr(ctx, sl, "assignedNodes");
    if (!JS_IsFunction(ctx, an)) {
        JS_FreeValue(ctx, an);
        return 0;
    }
    const opts = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, opts, "flatten", jsBool(true));
    let args: [1]JSValue = [opts];
    const nodes = unsafe { JS_Call(ctx, an, sl, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, opts);
    JS_FreeValue(ctx, an);
    if (jsIsException(nodes) || nodes.tag != JS_TAG_OBJECT) {
        if (jsIsException(nodes)) extClearExc(ctx);
        JS_FreeValue(ctx, nodes);
        return 0;
    }
    defer JS_FreeValue(ctx, nodes);
    const len_v = JS_GetPropertyStr(ctx, nodes, "length");
    const len = extGetInt32(ctx, len_v);
    JS_FreeValue(ctx, len_v);
    let total: usize = 0;
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const nd = JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(i)));
        if (nd.tag == JS_TAG_OBJECT) {
            const tc = JS_GetPropertyStr(ctx, nd, "textContent");
            if (extIsTruthy(ctx, tc)) {
                let l: usize = 0;
                const p = JS_ToCStringLen2(ctx, &l, tc, 0);
                if (p != null) {
                    total += extAsciiTrim(unsafe { p.?[0..l] }).len;
                    JS_FreeCString(ctx, p);
                }
            }
            JS_FreeValue(ctx, tc);
        }
        JS_FreeValue(ctx, nd);
    }
    return total;
}

fn extGetCssPxProp(ctx: *JSContext, obj: JSValue, prop: [*c]const u8): f64 {
    if (obj.tag != JS_TAG_OBJECT) return 0.0;
    const v = JS_GetPropertyStr(ctx, obj, prop);
    defer JS_FreeValue(ctx, v);
    if (!extIsTruthy(ctx, v)) return 0.0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return 0.0;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (std.mem.eql(u8, s, "auto")) return 0.0;
    return extParseFloatPrefix(s);
}

@tls let g_in_len_vp_lookup: bool = false;

fn extGetCssLenPxForElement(ctx: *JSContext, obj: JSValue, prop: [*c]const u8, el: JSValue, win: JSValue): f64 {
    if (obj.tag != JS_TAG_OBJECT) return 0.0;
    const v = JS_GetPropertyStr(ctx, obj, prop);
    defer JS_FreeValue(ctx, v);
    if (!extIsTruthy(ctx, v)) return 0.0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return 0.0;
    defer JS_FreeCString(ctx, ptr);
    const s = extAsciiTrim(unsafe { ptr.?[0..len] });
    if (s.len == 0 || std.mem.eql(u8, s, "auto")) return 0.0;

    let end: usize = 0;
    if (s[end] == '+' || s[end] == '-') end += 1;
    let has_digit = false;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) {
        has_digit = true;
    }
    if (end < s.len && s[end] == '.') {
        end += 1;
        while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return 0.0;
    if (end < s.len && (s[end] == 'e' || s[end] == 'E')) {
        let exp_end = end + 1;
        if (exp_end < s.len && (s[exp_end] == '+' || s[exp_end] == '-')) exp_end += 1;
        let exp_digits = false;
        while (exp_end < s.len && s[exp_end] >= '0' && s[exp_end] <= '9') : (exp_end += 1) {
            exp_digits = true;
        }
        if (exp_digits) end = exp_end;
    }
    const num = std.fmt.parseFloat(f64, s[0..end]) catch 0.0;
    const unit = extAsciiTrim(s[end..]);
    if (unit.len == 0) return num;

    const is_vw = std.ascii.eqlIgnoreCase(unit, "vw") ||
        std.ascii.eqlIgnoreCase(unit, "svw") ||
        std.ascii.eqlIgnoreCase(unit, "lvw") ||
        std.ascii.eqlIgnoreCase(unit, "dvw");
    const is_vh = std.ascii.eqlIgnoreCase(unit, "vh") ||
        std.ascii.eqlIgnoreCase(unit, "svh") ||
        std.ascii.eqlIgnoreCase(unit, "lvh") ||
        std.ascii.eqlIgnoreCase(unit, "dvh");
    const is_vmin = std.ascii.eqlIgnoreCase(unit, "vmin");
    const is_vmax = std.ascii.eqlIgnoreCase(unit, "vmax");
    if (!is_vw && !is_vh && !is_vmin && !is_vmax) {
        return num;
    }

    if (g_in_len_vp_lookup) {
        let vw: f64 = 300.0;
        let vh: f64 = 150.0;
        if (win.tag == JS_TAG_OBJECT) {
            const iw_v = JS_GetPropertyStr(ctx, win, "innerWidth");
            const ih_v = JS_GetPropertyStr(ctx, win, "innerHeight");
            const iw = extGetFloat64(ctx, iw_v);
            const ih = extGetFloat64(ctx, ih_v);
            JS_FreeValue(ctx, iw_v);
            JS_FreeValue(ctx, ih_v);
            if (iw > 0.0) vw = iw;
            if (ih > 0.0) vh = ih;
        }
        if (is_vw) return num * vw * 0.01;
        if (is_vh) return num * vh * 0.01;
        if (is_vmin) return num * @min(vw, vh) * 0.01;
        return num * @max(vw, vh) * 0.01;
    }
    g_in_len_vp_lookup = true;
    defer g_in_len_vp_lookup = false;

    let vw: f64 = 0.0;
    let vh: f64 = 0.0;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let od = if (el.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, el, "ownerDocument") else jsNull();
    if (el.tag == JS_TAG_OBJECT && od.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, od);
        od = JS_GetPropertyStr(ctx, el, "_ownerDocument");
    }
    defer JS_FreeValue(ctx, od);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    const diff_doc = (od.tag != JS_TAG_OBJECT) || !extIsSameObj(od, doc);
    JS_FreeValue(ctx, doc);
    let owner_iframe = if (od.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, od, "_iframeElement") else jsNull();
    if (od.tag == JS_TAG_OBJECT && !extIsTruthy(ctx, owner_iframe)) {
        JS_FreeValue(ctx, owner_iframe);
        const od_dv = JS_GetPropertyStr(ctx, od, "defaultView");
        if (od_dv.tag == JS_TAG_OBJECT) {
            owner_iframe = JS_GetPropertyStr(ctx, od_dv, "frameElement");
        } else {
            owner_iframe = jsNull();
        }
        JS_FreeValue(ctx, od_dv);
    }
    defer JS_FreeValue(ctx, owner_iframe);

    if (extIsTruthy(ctx, owner_iframe) || diff_doc) {
        vw = 300.0;
        vh = 150.0;
        if (owner_iframe.tag == JS_TAG_OBJECT && !extIsSameObj(owner_iframe, el)) {
            let fw: f64 = 0.0;
            let fh: f64 = 0.0;
            const st = JS_GetPropertyStr(ctx, owner_iframe, "style");
            if (st.tag == JS_TAG_OBJECT) {
                fw = extGetCssPxProp(ctx, st, "width");
                fh = extGetCssPxProp(ctx, st, "height");
            }
            JS_FreeValue(ctx, st);
            if (fw <= 0.0) fw = extGetCssPxProp(ctx, owner_iframe, "width");
            if (fh <= 0.0) fh = extGetCssPxProp(ctx, owner_iframe, "height");
            if (fw <= 0.0) {
                const w_k = jsNewString(ctx, "width");
                const w_attr = extCallMethod1(ctx, owner_iframe, "getAttribute", w_k);
                JS_FreeValue(ctx, w_k);
                if (!jsIsException(w_attr) && w_attr.tag == JS_TAG_STRING) {
                    let alen: usize = 0;
                    const aptr = JS_ToCStringLen2(ctx, &alen, w_attr, 0);
                    if (aptr != null) {
                        const aval = extParseFloatPrefix(unsafe { aptr.?[0..alen] });
                        JS_FreeCString(ctx, aptr);
                        if (aval > 0.0) fw = aval;
                    }
                } else if (jsIsException(w_attr)) {
                    extClearExc(ctx);
                }
                JS_FreeValue(ctx, w_attr);
            }
            if (fh <= 0.0) {
                const h_k = jsNewString(ctx, "height");
                const h_attr = extCallMethod1(ctx, owner_iframe, "getAttribute", h_k);
                JS_FreeValue(ctx, h_k);
                if (!jsIsException(h_attr) && h_attr.tag == JS_TAG_STRING) {
                    let alen: usize = 0;
                    const aptr = JS_ToCStringLen2(ctx, &alen, h_attr, 0);
                    if (aptr != null) {
                        const aval = extParseFloatPrefix(unsafe { aptr.?[0..alen] });
                        JS_FreeCString(ctx, aptr);
                        if (aval > 0.0) fh = aval;
                    }
                } else if (jsIsException(h_attr)) {
                    extClearExc(ctx);
                }
                JS_FreeValue(ctx, h_attr);
            }
            if (fw <= 0.0 || fh <= 0.0) {
                const ifr_rect = extCallMethod0(ctx, owner_iframe, "getBoundingClientRect");
                if (!jsIsException(ifr_rect) && ifr_rect.tag == JS_TAG_OBJECT) {
                    if (fw <= 0.0) {
                        const rw_ifr = extGetCssPxProp(ctx, ifr_rect, "width");
                        if (rw_ifr > 0.0) fw = rw_ifr;
                    }
                    if (fh <= 0.0) {
                        const rh_ifr = extGetCssPxProp(ctx, ifr_rect, "height");
                        if (rh_ifr > 0.0) fh = rh_ifr;
                    }
                } else if (jsIsException(ifr_rect)) {
                    extClearExc(ctx);
                }
                JS_FreeValue(ctx, ifr_rect);
            }
            if (fw > 0.0) vw = fw;
            if (fh > 0.0) vh = fh;
        }
    } else if (win.tag == JS_TAG_OBJECT) {
        const iw_v = JS_GetPropertyStr(ctx, win, "innerWidth");
        const ih_v = JS_GetPropertyStr(ctx, win, "innerHeight");
        const iw = extGetFloat64(ctx, iw_v);
        const ih = extGetFloat64(ctx, ih_v);
        JS_FreeValue(ctx, iw_v);
        JS_FreeValue(ctx, ih_v);
        if (iw > 0.0) vw = iw;
        if (ih > 0.0) vh = ih;
    }

    if (is_vw) return num * vw * 0.01;
    if (is_vh) return num * vh * 0.01;
    if (is_vmin) return num * @min(vw, vh) * 0.01;
    return num * @max(vw, vh) * 0.01;
}

fn extGetCssPxPropExact(ctx: *JSContext, obj: JSValue, prop: [*c]const u8): f64? {
    if (obj.tag != JS_TAG_OBJECT) return null;
    const v = JS_GetPropertyStr(ctx, obj, prop);
    defer JS_FreeValue(ctx, v);
    if (v.tag != JS_TAG_STRING) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = extAsciiTrim(unsafe { ptr.?[0..len] });
    if (s.len < 3) return null;
    if (!std.ascii.eqlIgnoreCase(s[(s.len - 2)..s.len], "px")) return null;
    const num_s = extAsciiTrim(s[0..(s.len - 2)]);
    if (num_s.len == 0) return null;
    const val = std.fmt.parseFloat(f64, num_s) catch return null;
    if (!extIsFinite(val) || val < 0.0) return null;
    return val;
}

fn extTryUnquantizeSubpixelSize(ctx: *JSContext, el: JSValue, cs: JSValue, prop: [*c]const u8, layout_size: f64, pad_sum: f64, bdr_sum: f64): f64 {
    if (layout_size <= 0.0) return layout_size;
    let bs_buf: [24]u8 = [0; 24];
    let is_border_box = false;
    {
        let bs = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "boxSizing", bs_buf[0..]));
        if (bs.len == 0) bs = extAsciiTrim(extGetPropStringAlloc(ctx, cs, "box-sizing", bs_buf[0..]));
        is_border_box = std.ascii.eqlIgnoreCase(bs, "border-box");
    }
    const style_obj = JS_GetPropertyStr(ctx, el, "style");
    defer JS_FreeValue(ctx, style_obj);
    if (css_v := extGetCssPxPropExact(ctx, style_obj, prop)) {
        const expected = if (is_border_box) css_v else (css_v + pad_sum + bdr_sum);
        if (@abs(layout_size - expected) <= 0.016) return expected;
    }
    if (cs_v := extGetCssPxPropExact(ctx, cs, prop)) {
        const expected = if (is_border_box) cs_v else (cs_v + pad_sum + bdr_sum);
        if (@abs(layout_size - expected) <= 0.016) return expected;
    }
    return layout_size;
}

fn extGetBorderWidthPx(ctx: *JSContext, el: JSValue, side: []const u8): f64 {
    const side_s = jsNewString(ctx, side);
    defer JS_FreeValue(ctx, side_s);
    const r = extCallGlobal2(ctx, "__capsurf_getBorderWidthPx", el, side_s);
    if (jsIsException(r)) {
        extClearExc(ctx);
        return 0.0;
    }
    defer JS_FreeValue(ctx, r);
    return extGetFloat64(ctx, r);
}

fn extGetWinScroll(ctx: *JSContext, win: JSValue, prop1: [*c]const u8, prop2: [*c]const u8): f64 {
    if (win.tag != JS_TAG_OBJECT) return 0.0;
    const v1 = JS_GetPropertyStr(ctx, win, prop1);
    if (extIsTruthy(ctx, v1)) {
        const f = extGetFloat64(ctx, v1);
        JS_FreeValue(ctx, v1);
        return f;
    }
    JS_FreeValue(ctx, v1);
    const v2 = JS_GetPropertyStr(ctx, win, prop2);
    if (extIsTruthy(ctx, v2)) {
        const f = extGetFloat64(ctx, v2);
        JS_FreeValue(ctx, v2);
        return f;
    }
    JS_FreeValue(ctx, v2);
    return 0.0;
}

let g_in_sibling_offset_calc: bool = false;

struct SvgPt {
    tx: f64,
    ty: f64,
}

struct SvgBBox {
    valid: bool,
    x1: f64,
    y1: f64,
    x2: f64,
    y2: f64,
}

fn extSvgGetAttrAlloc(ctx: *JSContext, el: JSValue, name: []const u8): ([]u8)? {
    const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return null;
    const ns = unsafe { JS_NewStringLen(ctx, name.ptr, name.len) };
    defer JS_FreeValue(ctx, ns);
    let args: [1]JSValue = [ns];
    const rv = unsafe { JS_Call(ctx, ga, el, 1, @ptrCast(&args[0])) };
    if (jsIsException(rv)) {
        extClearExc(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, rv);
    if (jsIsNull(rv) || jsIsUndefined(rv)) return null;
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, rv, 0);
    if (cstr == null) return null;
    defer JS_FreeCString(ctx, cstr);
    // Returned to callers within this file and freed explicitly.
    const out = unsafe { std.heap.c_allocator.alloc(u8, len) } catch return null;
    if (len > 0) @memcpy(out, unsafe { cstr.?[0..len] });
    return out;
}

fn extSvgGetNumAttr(ctx: *JSContext, el: JSValue, name: []const u8, fallback: f64): f64 {
    const s = extSvgGetAttrAlloc(ctx, el, name) orelse return fallback;
    defer unsafe { std.heap.c_allocator.free(s); }
    const t = std.mem.trim(u8, s, " \t\n\r\x0c");
    if (t.len == 0) return fallback;
    return extParseFloatPrefix(t);
}

fn extSvgParseTranslate(ctx: *JSContext, el: JSValue): SvgPt {
    const s = extSvgGetAttrAlloc(ctx, el, "transform") orelse return SvgPt{ tx: 0.0, ty: 0.0 };
    defer unsafe { std.heap.c_allocator.free(s); }
    let tx: f64 = 0.0;
    let ty: f64 = 0.0;
    let pos: usize = 0;
    while (pos < s.len) {
        const idx_opt = std.mem.indexOfPos(u8, s, pos, "translate(");
        const idx = idx_opt orelse break;
        const start = idx + "translate(".len;
        const end_opt = std.mem.indexOfScalarPos(u8, s, start, ')');
        const end_i = end_opt orelse break;
        const inner = s[start..end_i];
        let it = std.mem.tokenizeAny(u8, inner, " ,\t\n\r\x0c");
        if (t0 := it.next()) {
            tx += extParseFloatPrefix(t0);
            if (t1 := it.next()) {
                ty += extParseFloatPrefix(t1);
            }
        }
        pos = end_i + 1;
    }
    return SvgPt{ tx: tx, ty: ty };
}

fn extIsSvgShapeTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "rect") ||
        std.mem.eql(u8, tag, "circle") ||
        std.mem.eql(u8, tag, "ellipse") ||
        std.mem.eql(u8, tag, "line") ||
        std.mem.eql(u8, tag, "polygon") ||
        std.mem.eql(u8, tag, "polyline") ||
        std.mem.eql(u8, tag, "path") ||
        std.mem.eql(u8, tag, "text") ||
        std.mem.eql(u8, tag, "use") ||
        std.mem.eql(u8, tag, "g") ||
        std.mem.eql(u8, tag, "a");
}

fn extSvgPointsBBox(s: []const u8): SvgBBox {
    let has_any = false;
    let min_x: f64 = 0.0;
    let min_y: f64 = 0.0;
    let max_x: f64 = 0.0;
    let max_y: f64 = 0.0;
    let it = std.mem.tokenizeAny(u8, s, " ,\t\n\r\x0c");
    while (tx := it.next()) {
        const ty = it.next() orelse break;
        const x = extParseFloatPrefix(tx);
        const y = extParseFloatPrefix(ty);
        if (!has_any) {
            has_any = true;
            min_x = x;
            min_y = y;
            max_x = x;
            max_y = y;
        } else {
            if (x < min_x) min_x = x;
            if (y < min_y) min_y = y;
            if (x > max_x) max_x = x;
            if (y > max_y) max_y = y;
        }
    }
    return SvgBBox{ valid: has_any, x1: min_x, y1: min_y, x2: max_x, y2: max_y };
}

fn extSvgPathNextNum(s: []const u8, pos: *usize): f64? {
    let i = pos.*;
    while (i < s.len && (s[i] == ' ' || s[i] == ',' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r' || s[i] == 0x0c)) : (i += 1) {}
    if (i >= s.len) {
        pos.* = i;
        return null;
    }
    const start = i;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digit = false;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        has_digit = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) {
        pos.* = start;
        return null;
    }
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        let ei = i + 1;
        if (ei < s.len && (s[ei] == '+' || s[ei] == '-')) ei += 1;
        let exp_d = false;
        while (ei < s.len && s[ei] >= '0' && s[ei] <= '9') : (ei += 1) {
            exp_d = true;
        }
        if (exp_d) i = ei;
    }
    pos.* = i;
    return std.fmt.parseFloat(f64, s[start..i]) catch null;
}

fn extSvgPathIncludePt(has_any: *bool, min_x: *f64, min_y: *f64, max_x: *f64, max_y: *f64, x: f64, y: f64) {
    if (!has_any.*) {
        has_any.* = true;
        min_x.* = x;
        min_y.* = y;
        max_x.* = x;
        max_y.* = y;
    } else {
        if (x < min_x.*) min_x.* = x;
        if (y < min_y.*) min_y.* = y;
        if (x > max_x.*) max_x.* = x;
        if (y > max_y.*) max_y.* = y;
    }
}

fn extSvgPathBBox(s: []const u8): SvgBBox {
    let has_any = false;
    let min_x: f64 = 0.0;
    let min_y: f64 = 0.0;
    let max_x: f64 = 0.0;
    let max_y: f64 = 0.0;
    let cx: f64 = 0.0;
    let cy: f64 = 0.0;
    let sx: f64 = 0.0;
    let sy: f64 = 0.0;
    let cmd: u8 = 0;
    let pos: usize = 0;

    while (pos < s.len) {
        while (pos < s.len && (s[pos] == ' ' || s[pos] == ',' || s[pos] == '\t' || s[pos] == '\n' || s[pos] == '\r' || s[pos] == 0x0c)) : (pos += 1) {}
        if (pos >= s.len) break;
        const ch = s[pos];
        if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
            cmd = ch;
            pos += 1;
            if (cmd == 'Z' || cmd == 'z') {
                cx = sx;
                cy = sy;
                continue;
            }
        } else if (cmd == 0) {
            break;
        }

        if (cmd == 'M' || cmd == 'm' || cmd == 'L' || cmd == 'l' || cmd == 'T' || cmd == 't') {
            const x = extSvgPathNextNum(s, &pos) orelse break;
            const y = extSvgPathNextNum(s, &pos) orelse break;
            const nx = if (cmd == 'm' || cmd == 'l' || cmd == 't') cx + x else x;
            const ny = if (cmd == 'm' || cmd == 'l' || cmd == 't') cy + y else y;
            cx = nx;
            cy = ny;
            if (cmd == 'M' || cmd == 'm') {
                sx = cx;
                sy = cy;
                cmd = if (cmd == 'm') 'l' else 'L';
            }
            extSvgPathIncludePt(&has_any, &min_x, &min_y, &max_x, &max_y, cx, cy);
        } else if (cmd == 'H' || cmd == 'h') {
            const x = extSvgPathNextNum(s, &pos) orelse break;
            cx = if (cmd == 'h') cx + x else x;
            extSvgPathIncludePt(&has_any, &min_x, &min_y, &max_x, &max_y, cx, cy);
        } else if (cmd == 'V' || cmd == 'v') {
            const y = extSvgPathNextNum(s, &pos) orelse break;
            cy = if (cmd == 'v') cy + y else y;
            extSvgPathIncludePt(&has_any, &min_x, &min_y, &max_x, &max_y, cx, cy);
        } else if (cmd == 'C' || cmd == 'c') {
            const x1 = extSvgPathNextNum(s, &pos) orelse break;
            const y1 = extSvgPathNextNum(s, &pos) orelse break;
            const x2 = extSvgPathNextNum(s, &pos) orelse break;
            const y2 = extSvgPathNextNum(s, &pos) orelse break;
            const x = extSvgPathNextNum(s, &pos) orelse break;
            const y = extSvgPathNextNum(s, &pos) orelse break;
            const is_rel = (cmd == 'c');
            extSvgPathIncludePt(&has_any, &min_x, &min_y, &max_x, &max_y, if (is_rel) cx + x1 else x1, if (is_rel) cy + y1 else y1);
            extSvgPathIncludePt(&has_any, &min_x, &min_y, &max_x, &max_y, if (is_rel) cx + x2 else x2, if (is_rel) cy + y2 else y2);
            cx = if (is_rel) cx + x else x;
            cy = if (is_rel) cy + y else y;
            extSvgPathIncludePt(&has_any, &min_x, &min_y, &max_x, &max_y, cx, cy);
        } else if (cmd == 'S' || cmd == 's' || cmd == 'Q' || cmd == 'q') {
            const x1 = extSvgPathNextNum(s, &pos) orelse break;
            const y1 = extSvgPathNextNum(s, &pos) orelse break;
            const x = extSvgPathNextNum(s, &pos) orelse break;
            const y = extSvgPathNextNum(s, &pos) orelse break;
            const is_rel = (cmd == 's' || cmd == 'q');
            extSvgPathIncludePt(&has_any, &min_x, &min_y, &max_x, &max_y, if (is_rel) cx + x1 else x1, if (is_rel) cy + y1 else y1);
            cx = if (is_rel) cx + x else x;
            cy = if (is_rel) cy + y else y;
            extSvgPathIncludePt(&has_any, &min_x, &min_y, &max_x, &max_y, cx, cy);
        } else if (cmd == 'A' || cmd == 'a') {
            * = extSvgPathNextNum(s, &pos) orelse break;
            * = extSvgPathNextNum(s, &pos) orelse break;
            * = extSvgPathNextNum(s, &pos) orelse break;
            * = extSvgPathNextNum(s, &pos) orelse break;
            * = extSvgPathNextNum(s, &pos) orelse break;
            const x = extSvgPathNextNum(s, &pos) orelse break;
            const y = extSvgPathNextNum(s, &pos) orelse break;
            cx = if (cmd == 'a') cx + x else x;
            cy = if (cmd == 'a') cy + y else y;
            extSvgPathIncludePt(&has_any, &min_x, &min_y, &max_x, &max_y, cx, cy);
        } else {
            break;
        }
    }
    return SvgBBox{ valid: has_any, x1: min_x, y1: min_y, x2: max_x, y2: max_y };
}

fn extSvgLocalBBox(ctx: *JSContext, el: JSValue, depth: u32): SvgBBox {
    if (depth > 32 || el.tag != JS_TAG_OBJECT) return SvgBBox{ valid: false, x1: 0.0, y1: 0.0, x2: 0.0, y2: 0.0 };
    let tbuf: [32]u8 = [0; 32];
    const tag_len = extGetElementLowerTagLen(ctx, el, tbuf[0..]);
    const tag = tbuf[0..tag_len];
    if (std.mem.eql(u8, tag, "rect")) {
        const x = extSvgGetNumAttr(ctx, el, "x", 0.0);
        const y = extSvgGetNumAttr(ctx, el, "y", 0.0);
        const w = extSvgGetNumAttr(ctx, el, "width", 0.0);
        const h = extSvgGetNumAttr(ctx, el, "height", 0.0);
        return SvgBBox{ valid: true, x1: x, y1: y, x2: x + w, y2: y + h };
    }
    if (std.mem.eql(u8, tag, "circle")) {
        const cx = extSvgGetNumAttr(ctx, el, "cx", 0.0);
        const cy = extSvgGetNumAttr(ctx, el, "cy", 0.0);
        const r = extSvgGetNumAttr(ctx, el, "r", 0.0);
        return SvgBBox{ valid: true, x1: cx - r, y1: cy - r, x2: cx + r, y2: cy + r };
    }
    if (std.mem.eql(u8, tag, "ellipse")) {
        const cx = extSvgGetNumAttr(ctx, el, "cx", 0.0);
        const cy = extSvgGetNumAttr(ctx, el, "cy", 0.0);
        const rx = extSvgGetNumAttr(ctx, el, "rx", 0.0);
        const ry = extSvgGetNumAttr(ctx, el, "ry", 0.0);
        return SvgBBox{ valid: true, x1: cx - rx, y1: cy - ry, x2: cx + rx, y2: cy + ry };
    }
    if (std.mem.eql(u8, tag, "line")) {
        const x1 = extSvgGetNumAttr(ctx, el, "x1", 0.0);
        const y1 = extSvgGetNumAttr(ctx, el, "y1", 0.0);
        const x2 = extSvgGetNumAttr(ctx, el, "x2", 0.0);
        const y2 = extSvgGetNumAttr(ctx, el, "y2", 0.0);
        return SvgBBox{
            valid: true,
            x1: if (x1 < x2) x1 else x2,
            y1: if (y1 < y2) y1 else y2,
            x2: if (x1 > x2) x1 else x2,
            y2: if (y1 > y2) y1 else y2,
        };
    }
    if (std.mem.eql(u8, tag, "polygon") || std.mem.eql(u8, tag, "polyline")) {
        const pts = extSvgGetAttrAlloc(ctx, el, "points") orelse return SvgBBox{ valid: false, x1: 0.0, y1: 0.0, x2: 0.0, y2: 0.0 };
        defer unsafe { std.heap.c_allocator.free(pts); }
        return extSvgPointsBBox(pts);
    }
    if (std.mem.eql(u8, tag, "path")) {
        const d_attr = extSvgGetAttrAlloc(ctx, el, "d") orelse return SvgBBox{ valid: false, x1: 0.0, y1: 0.0, x2: 0.0, y2: 0.0 };
        defer unsafe { std.heap.c_allocator.free(d_attr); }
        return extSvgPathBBox(d_attr);
    }
    if (std.mem.eql(u8, tag, "g") || std.mem.eql(u8, tag, "a")) {
        let has_any = false;
        let min_x: f64 = 0.0;
        let min_y: f64 = 0.0;
        let max_x: f64 = 0.0;
        let max_y: f64 = 0.0;
        let ch = JS_GetPropertyStr(ctx, el, "firstElementChild");
        while (ch.tag == JS_TAG_OBJECT) {
            const cb = extSvgLocalBBox(ctx, ch, depth + 1);
            if (cb.valid) {
                const tr = extSvgParseTranslate(ctx, ch);
                const cx1 = cb.x1 + tr.tx;
                const cy1 = cb.y1 + tr.ty;
                const cx2 = cb.x2 + tr.tx;
                const cy2 = cb.y2 + tr.ty;
                if (!has_any) {
                    has_any = true;
                    min_x = cx1; min_y = cy1; max_x = cx2; max_y = cy2;
                } else {
                    if (cx1 < min_x) min_x = cx1;
                    if (cy1 < min_y) min_y = cy1;
                    if (cx2 > max_x) max_x = cx2;
                    if (cy2 > max_y) max_y = cy2;
                }
            }
            const nxt = JS_GetPropertyStr(ctx, ch, "nextElementSibling");
            JS_FreeValue(ctx, ch);
            ch = nxt;
        }
        JS_FreeValue(ctx, ch);
        return SvgBBox{ valid: has_any, x1: min_x, y1: min_y, x2: max_x, y2: max_y };
    }
    return SvgBBox{ valid: false, x1: 0.0, y1: 0.0, x2: 0.0, y2: 0.0 };
}

fn extTrySvgShapeBoundingRect(ctx: *JSContext, el: JSValue): JSValue? {
    let tbuf: [32]u8 = [0; 32];
    const tag_len = extGetElementLowerTagLen(ctx, el, tbuf[0..]);
    const tag = tbuf[0..tag_len];
    if (!extIsSvgShapeTag(tag)) return null;

    let svg_root = jsUndefined();
    let acc_tx: f64 = 0.0;
    let acc_ty: f64 = 0.0;
    let cur = JS_DupValue(ctx, el);
    while (cur.tag == JS_TAG_OBJECT) {
        let cbuf: [32]u8 = [0; 32];
        const ctag_len = extGetElementLowerTagLen(ctx, cur, cbuf[0..]);
        const ctag = cbuf[0..ctag_len];
        if (std.mem.eql(u8, ctag, "svg")) {
            svg_root = cur;
            break;
        }
        const tr = extSvgParseTranslate(ctx, cur);
        acc_tx += tr.tx;
        acc_ty += tr.ty;
        const p = JS_GetPropertyStr(ctx, cur, "parentElement");
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    if (svg_root.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, cur);
        return null;
    }
    defer JS_FreeValue(ctx, svg_root);

    const bbox = extSvgLocalBBox(ctx, el, 0);
    if (!bbox.valid) return null;

    const gbr = JS_GetPropertyStr(ctx, svg_root, "getBoundingClientRect");
    defer JS_FreeValue(ctx, gbr);
    if (!JS_IsFunction(ctx, gbr)) return null;
    let dummy: [1]JSValue = [jsUndefined()];
    const sr = unsafe { JS_Call(ctx, gbr, svg_root, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(sr)) {
        extClearExc(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, sr);
    const sx = extGetCssPxProp(ctx, sr, "x");
    const sy = extGetCssPxProp(ctx, sr, "y");
    return extMakeDomRect(ctx, sx + acc_tx + bbox.x1, sy + acc_ty + bbox.y1, bbox.x2 - bbox.x1, bbox.y2 - bbox.y1);
}

@c fn qjs_svg_get_bbox(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const bbox = extSvgLocalBBox(ctx, this_val, 0);
    if (!bbox.valid) return extMakeDomRect(ctx, 0.0, 0.0, 0.0, 0.0);
    return extMakeDomRect(ctx, bbox.x1, bbox.y1, bbox.x2 - bbox.x1, bbox.y2 - bbox.y1);
}

@c fn qjs_element_get_bounding_client_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getExtState(ctx) orelse return extMakeDomRect(ctx, 0.0, 0.0, 0.0, 0.0);
    const nid_v = JS_GetPropertyStr(ctx, this_val, "_nid");
    const has_nid = (nid_v.tag == JS_TAG_INT || nid_v.tag == JS_TAG_FLOAT64) && extGetFloat64(ctx, nid_v) > 0.0;
    const has_num_nid = (nid_v.tag == JS_TAG_INT || nid_v.tag == JS_TAG_FLOAT64);
    JS_FreeValue(ctx, nid_v);

    const disp_none_chk = extCallGlobal1(ctx, "__capsurf_isElementDisplayNone", this_val);
    const is_disp_none = extIsTruthy(ctx, disp_none_chk);
    JS_FreeValue(ctx, disp_none_chk);
    if (is_disp_none) return extMakeDomRect(ctx, 0.0, 0.0, 0.0, 0.0);

    if (svg_rect := extTrySvgShapeBoundingRect(ctx, this_val)) {
        return svg_rect;
    }

    const fast_chk = if (has_nid && JS_IsFunction(ctx, st.orig_get_bounding_client_rect))
        extCallGlobal1(ctx, "__capsurf_isElementInlineOrJsDisplayNone", this_val)
    else
        extCallGlobal1(ctx, "__capsurf_isElementDisplayNone", this_val);
    const is_none = extIsTruthy(ctx, fast_chk);
    JS_FreeValue(ctx, fast_chk);
    if (is_none) return extMakeDomRect(ctx, 0.0, 0.0, 0.0, 0.0);

    let raw_r = jsUndefined();
    if (has_nid && JS_IsFunction(ctx, st.orig_get_bounding_client_rect)) {
        let dummy: [1]JSValue = [jsUndefined()];
        raw_r = unsafe { JS_Call(ctx, st.orig_get_bounding_client_rect, this_val, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(raw_r)) {
            extClearExc(ctx);
            raw_r = jsUndefined();
        }
    }
    defer JS_FreeValue(ctx, raw_r);

    let rx: f64 = 0.0;
    let ry: f64 = 0.0;
    let rw: f64 = 0.0;
    let rh: f64 = 0.0;
    if (raw_r.tag == JS_TAG_OBJECT) {
        rx = extGetCssPxProp(ctx, raw_r, "x");
        ry = extGetCssPxProp(ctx, raw_r, "y");
        rw = extGetCssPxProp(ctx, raw_r, "width");
        rh = extGetCssPxProp(ctx, raw_r, "height");
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const win = JS_GetPropertyStr(ctx, global, "window");
    defer JS_FreeValue(ctx, win);
    const gcs = if (win.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, win, "getComputedStyle") else jsUndefined();
    defer JS_FreeValue(ctx, gcs);

    const sr = JS_GetPropertyStr(ctx, this_val, "_shadowRoot");
    if (extIsTruthy(ctx, sr)) {
        defer JS_FreeValue(ctx, sr);
        const in_sr = JS_GetPropertyStr(ctx, this_val, "_inShadowRect");
        const is_in_sr = extIsTruthy(ctx, in_sr);
        JS_FreeValue(ctx, in_sr);
        if (is_in_sr) {
            return extMakeDomRect(ctx, rx, ry, if (rw != 0.0) rw else 800.0, 0.0);
        }

        let explicit_h: f64 = 0.0;
        const style_obj = JS_GetPropertyStr(ctx, this_val, "style");
        explicit_h = extGetCssPxProp(ctx, style_obj, "height");
        JS_FreeValue(ctx, style_obj);
        if (explicit_h == 0.0 && JS_IsFunction(ctx, gcs)) {
            let args: [1]JSValue = [this_val];
            const hcs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&args[0])) };
            if (!jsIsException(hcs) && hcs.tag == JS_TAG_OBJECT) {
                explicit_h = extGetCssPxProp(ctx, hcs, "height");
            } else if (jsIsException(hcs)) {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, hcs);
        }
        if (explicit_h == 0.0) {
            * = JS_SetPropertyStr(ctx, this_val, "_inShadowRect", jsBool(true));
            let shadow_h: f64 = 0.0;
            let raw_kids = JS_GetPropertyStr(ctx, sr, "childNodes");
            if (!extIsTruthy(ctx, raw_kids)) {
                JS_FreeValue(ctx, raw_kids);
                raw_kids = JS_GetPropertyStr(ctx, sr, "_children");
            }
            if (raw_kids.tag == JS_TAG_OBJECT) {
                let fargs: [1]JSValue = [raw_kids];
                const skids = unsafe { JS_Call(ctx, st.array_from, jsUndefined(), 1, @ptrCast(&fargs[0])) };
                if (!jsIsException(skids) && skids.tag == JS_TAG_OBJECT) {
                    const klen_v = JS_GetPropertyStr(ctx, skids, "length");
                    const klen = extGetInt32(ctx, klen_v);
                    JS_FreeValue(ctx, klen_v);
                    let i: i32 = 0;
                    while (i < klen) : (i += 1) {
                        const sk = JS_GetPropertyUint32(ctx, skids, @as(u32, @intCast(i)));
                        if (sk.tag == JS_TAG_OBJECT) {
                            const nt_v = JS_GetPropertyStr(ctx, sk, "nodeType");
                            const nt = extGetInt32(ctx, nt_v);
                            JS_FreeValue(ctx, nt_v);
                            if (nt == 1) {
                                let tbuf: [32]u8 = [0; 32];
                                const stag = extGetElementLowerTag(ctx, sk, tbuf[0..]);
                                if (!std.mem.eql(u8, stag, "style") && !std.mem.eql(u8, stag, "script")) {
                                    const srect = extCallMethod0(ctx, sk, "getBoundingClientRect");
                                    if (!jsIsException(srect) && srect.tag == JS_TAG_OBJECT) {
                                        const sh = extGetCssPxProp(ctx, srect, "height");
                                        if (sh > 0.0) {
                                            shadow_h += sh;
                                        } else if (extGetShadowEffectiveTextLen(ctx, sk) > 0) {
                                            shadow_h += 16.0;
                                        }
                                    } else {
                                        if (jsIsException(srect)) extClearExc(ctx);
                                        if (extGetShadowEffectiveTextLen(ctx, sk) > 0) shadow_h += 16.0;
                                    }
                                    JS_FreeValue(ctx, srect);
                                }
                            } else if (nt == 3) {
                                const tc = JS_GetPropertyStr(ctx, sk, "textContent");
                                if (extIsTruthy(ctx, tc)) {
                                    let tl: usize = 0;
                                    const tp = JS_ToCStringLen2(ctx, &tl, tc, 0);
                                    if (tp != null) {
                                        if (extAsciiTrim(unsafe { tp.?[0..tl] }).len > 0) shadow_h += 16.0;
                                        JS_FreeCString(ctx, tp);
                                    }
                                }
                                JS_FreeValue(ctx, tc);
                            }
                        }
                        JS_FreeValue(ctx, sk);
                    }
                } else if (jsIsException(skids)) {
                    extClearExc(ctx);
                }
                JS_FreeValue(ctx, skids);
            }
            JS_FreeValue(ctx, raw_kids);
            * = JS_SetPropertyStr(ctx, this_val, "_inShadowRect", jsBool(false));
            return extMakeScaledDomRect(ctx, this_val, gcs, win, rx, ry, if (rw != 0.0) rw else 800.0, shadow_h);
        }
    } else {
        JS_FreeValue(ctx, sr);
    }

    if (rw == 0.0 && rh == 0.0 && rx == 0.0 && ry == 0.0) {
        let tbuf: [32]u8 = [0; 32];
        const tag_len = extGetElementLowerTagLen(ctx, this_val, tbuf[0..]);
        const tag = tbuf[0..tag_len];
        if (std.mem.eql(u8, tag, "img")) {
            const nw_v = JS_GetPropertyStr(ctx, this_val, "naturalWidth");
            const nh_v = JS_GetPropertyStr(ctx, this_val, "naturalHeight");
            const nw = extGetFloat64(ctx, nw_v);
            const nh = extGetFloat64(ctx, nh_v);
            JS_FreeValue(ctx, nw_v);
            JS_FreeValue(ctx, nh_v);
            if (nw > 0.0 || nh > 0.0) {
                return extMakeScaledDomRect(ctx, this_val, gcs, win, 0.0, 0.0, nw, nh);
            }
        }

        let child_w: f64 = 0.0;
        let child_h: f64 = 0.0;
        const style_obj = JS_GetPropertyStr(ctx, this_val, "style");
        defer JS_FreeValue(ctx, style_obj);
        if (style_obj.tag == JS_TAG_OBJECT) {
            child_w = extGetCssLenPxForElement(ctx, style_obj, "width", this_val, win);
            child_h = extGetCssLenPxForElement(ctx, style_obj, "height", this_val, win);
        }

        let self_cs = jsNull();
        defer JS_FreeValue(ctx, self_cs);
        const dhcs = extCallGlobal1(ctx, "docHasCssSheets", jsUndefined());
        const has_sheets = extIsTruthy(ctx, dhcs);
        JS_FreeValue(ctx, dhcs);
        const style_k = jsNewString(ctx, "style");
        const style_attr = extCallMethod1(ctx, this_val, "getAttribute", style_k);
        const has_style_attr = extIsTruthy(ctx, style_attr);
        JS_FreeValue(ctx, style_k);
        JS_FreeValue(ctx, style_attr);

        if ((has_sheets || has_style_attr) && JS_IsFunction(ctx, gcs)) {
            let args: [1]JSValue = [this_val];
            const cs_r = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&args[0])) };
            if (!jsIsException(cs_r) && cs_r.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, self_cs);
                self_cs = cs_r;
                if (child_w == 0.0) child_w = extGetCssLenPxForElement(ctx, self_cs, "width", this_val, win);
                if (child_h == 0.0) child_h = extGetCssLenPxForElement(ctx, self_cs, "height", this_val, win);
            } else {
                if (jsIsException(cs_r)) extClearExc(ctx);
                JS_FreeValue(ctx, cs_r);
            }
        }

        if (self_cs.tag == JS_TAG_OBJECT) {
            let bsb: [32]u8 = [0; 32];
            const bslen = extGetPropStringLen(ctx, self_cs, "boxSizing", bsb[0..]);
            const bs = bsb[0..bslen];
            if (!std.mem.eql(u8, bs, "border-box")) {
                const pad_l = extGetCssPxProp(ctx, self_cs, "paddingLeft");
                const pad_r = extGetCssPxProp(ctx, self_cs, "paddingRight");
                const pad_t = extGetCssPxProp(ctx, self_cs, "paddingTop");
                const pad_b = extGetCssPxProp(ctx, self_cs, "paddingBottom");
                const bdr_l = extGetBorderWidthPx(ctx, this_val, "left");
                const bdr_r = extGetBorderWidthPx(ctx, this_val, "right");
                const bdr_t = extGetBorderWidthPx(ctx, this_val, "top");
                const bdr_b = extGetBorderWidthPx(ctx, this_val, "bottom");
                if (child_w > 0.0) child_w += pad_l + pad_r + bdr_l + bdr_r;
                if (child_h > 0.0) child_h += pad_t + pad_b + bdr_t + bdr_b;
            }
        }

        const parent = extCallGlobal1(ctx, "__capsurf_getScrollParent", this_val);
        defer JS_FreeValue(ctx, parent);
        const parent_nt = if (parent.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, parent, "nodeType") else jsInt(0);
        const is_parent_el = extGetInt32(ctx, parent_nt) == 1;
        JS_FreeValue(ctx, parent_nt);

        if (child_w == 0.0 && child_h == 0.0 && is_parent_el) {
            const rn = extCallMethod0(ctx, this_val, "getRootNode");
            const has_host = if (rn.tag == JS_TAG_OBJECT) extIsTruthy(ctx, JS_GetPropertyStr(ctx, rn, "host")) else false;
            JS_FreeValue(ctx, rn);
            if (has_host) {
                const txt_len = extGetShadowEffectiveTextLen(ctx, this_val);
                if (txt_len > 0 || std.mem.eql(u8, tag, "button") || std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "select") || std.mem.eql(u8, tag, "textarea")) {
                    child_w = @max(20.0, @as(f64, @floatFromInt(txt_len)) * 8.0 + 16.0);
                    child_h = 24.0;
                }
            }
        }

        if (std.mem.eql(u8, tag, "iframe") || std.mem.eql(u8, tag, "frame")) {
            if (child_w == 0.0) {
                const aw = extGetPositiveAttrPx(ctx, this_val, "width");
                child_w = if (aw > 0.0) aw else 300.0;
            }
            if (child_h == 0.0) {
                const ah = extGetPositiveAttrPx(ctx, this_val, "height");
                child_h = if (ah > 0.0) ah else 150.0;
            }
        } else if (child_w == 0.0 && child_h == 0.0 && (std.mem.eql(u8, tag, "video") || std.mem.eql(u8, tag, "svg"))) {
            const w_k = jsNewString(ctx, "width");
            const h_k = jsNewString(ctx, "height");
            const haw = extCallMethod1(ctx, this_val, "hasAttribute", w_k);
            const hah = extCallMethod1(ctx, this_val, "hasAttribute", h_k);
            const has_aw = extIsTruthy(ctx, haw);
            const has_ah = extIsTruthy(ctx, hah);
            JS_FreeValue(ctx, w_k);
            JS_FreeValue(ctx, h_k);
            JS_FreeValue(ctx, haw);
            JS_FreeValue(ctx, hah);
            if (!has_aw && !has_ah) {
                child_w = 300.0;
                child_h = 150.0;
            }
        }

        if (child_w == 0.0 && child_h == 0.0 && (!has_num_nid || (rw == 0.0 && rh == 0.0))) {
            let od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
            if (od.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, od);
                od = JS_GetPropertyStr(ctx, this_val, "_ownerDocument");
            }
            defer JS_FreeValue(ctx, od);
            const doc = JS_GetPropertyStr(ctx, global, "document");
            const diff_doc = (od.tag != JS_TAG_OBJECT) || !extIsSameObj(od, doc);
            JS_FreeValue(ctx, doc);
            let owner_iframe = if (od.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, od, "_iframeElement") else jsNull();
            if (od.tag == JS_TAG_OBJECT && !extIsTruthy(ctx, owner_iframe)) {
                JS_FreeValue(ctx, owner_iframe);
                const od_dv = JS_GetPropertyStr(ctx, od, "defaultView");
                if (od_dv.tag == JS_TAG_OBJECT) {
                    owner_iframe = JS_GetPropertyStr(ctx, od_dv, "frameElement");
                } else {
                    owner_iframe = jsNull();
                }
                JS_FreeValue(ctx, od_dv);
            }
            defer JS_FreeValue(ctx, owner_iframe);

            if (extIsTruthy(ctx, owner_iframe) || diff_doc) {
                if (std.mem.eql(u8, tag, "html") || std.mem.eql(u8, tag, "body") || std.mem.eql(u8, tag, "frameset")) {
                    let cw: f64 = 300.0;
                    let ch: f64 = 150.0;
                    if (owner_iframe.tag == JS_TAG_OBJECT) {
                        const fr = extCallMethod0(ctx, owner_iframe, "getBoundingClientRect");
                        if (!jsIsException(fr) && fr.tag == JS_TAG_OBJECT) {
                            const fw = extGetCssPxProp(ctx, fr, "width");
                            const fh = extGetCssPxProp(ctx, fr, "height");
                            if (fw > 0.0) cw = fw;
                            if (fh > 0.0) ch = fh;
                        }
                        JS_FreeValue(ctx, fr);
                    }
                    return extMakeScaledDomRect(ctx, this_val, gcs, win, 0.0, 0.0, cw, ch);
                } else if (std.mem.eql(u8, tag, "iframe") || std.mem.eql(u8, tag, "frame")) {
                    const aw = extGetPositiveAttrPx(ctx, this_val, "width");
                    const ah = extGetPositiveAttrPx(ctx, this_val, "height");
                    child_w = if (aw > 0.0) aw else 300.0;
                    child_h = if (ah > 0.0) ah else 150.0;
                } else {
                    const txt_len = extGetShadowEffectiveTextLen(ctx, this_val);
                    if (txt_len > 0 || std.mem.eql(u8, tag, "button") || std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "select") || std.mem.eql(u8, tag, "textarea")) {
                        child_w = @max(20.0, @as(f64, @floatFromInt(txt_len)) * 8.0 + 16.0);
                        child_h = 24.0;
                    }
                }
            }
        }

        let eff_parent = JS_DupValue(ctx, parent);
        defer JS_FreeValue(ctx, eff_parent);
        let eff_is_parent_el = is_parent_el;
        if (!eff_is_parent_el && (child_w > 0.0 || child_h > 0.0)) {
            const pn = JS_GetPropertyStr(ctx, this_val, "parentNode");
            const pnt_v = if (pn.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, pn, "nodeType") else jsInt(0);
            if (extGetInt32(ctx, pnt_v) == 1) {
                JS_FreeValue(ctx, eff_parent);
                eff_parent = pn;
                eff_is_parent_el = true;
            } else {
                JS_FreeValue(ctx, pn);
            }
            JS_FreeValue(ctx, pnt_v);
        }

        if (eff_is_parent_el && (child_w > 0.0 || child_h > 0.0)) {
            const win_x = extGetWinScroll(ctx, win, "scrollX", "pageXOffset");
            const win_y = extGetWinScroll(ctx, win, "scrollY", "pageYOffset");
            const pos_v = extCallGlobal1(ctx, "__capsurf_getComputedPosition", this_val);
            let pbuf: [32]u8 = [0; 32];
            let pos: []const u8 = "static";
            if (!jsIsException(pos_v)) {
                let plen: usize = 0;
                const pptr = JS_ToCStringLen2(ctx, &plen, pos_v, 0);
                if (pptr != null && plen <= pbuf.len) {
                    std.mem.copyForwards(u8, pbuf[0..plen], unsafe { pptr.?[0..plen] });
                    pos = pbuf[0..plen];
                    JS_FreeCString(ctx, pptr);
                } else if (pptr != null) {
                    JS_FreeCString(ctx, pptr);
                }
            } else {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, pos_v);

            if (std.mem.eql(u8, pos, "absolute") || std.mem.eql(u8, pos, "fixed")) {
                let abs_l = extGetCssPxProp(ctx, style_obj, "left");
                let abs_t = extGetCssPxProp(ctx, style_obj, "top");
                if (JS_IsFunction(ctx, gcs)) {
                    let args: [1]JSValue = [this_val];
                    const cs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&args[0])) };
                    if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
                        const sl_v = if (style_obj.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, style_obj, "left") else jsUndefined();
                        if (!extIsTruthy(ctx, sl_v)) abs_l = extGetCssPxProp(ctx, cs, "left");
                        JS_FreeValue(ctx, sl_v);
                        const st_v = if (style_obj.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, style_obj, "top") else jsUndefined();
                        if (!extIsTruthy(ctx, st_v)) abs_t = extGetCssPxProp(ctx, cs, "top");
                        JS_FreeValue(ctx, st_v);
                    } else if (jsIsException(cs)) {
                        extClearExc(ctx);
                    }
                    JS_FreeValue(ctx, cs);
                }
                if (std.mem.eql(u8, pos, "fixed")) {
                    return extMakeScaledDomRect(ctx, this_val, gcs, win, abs_l, abs_t, child_w, child_h);
                }
                return extMakeScaledDomRect(ctx, this_val, gcs, win, abs_l - win_x, abs_t - win_y, child_w, child_h);
            }

            const p_sr = JS_GetPropertyStr(ctx, parent, "_shadowRoot");
            const p_in_sr = JS_GetPropertyStr(ctx, parent, "_inShadowRect");
            const toggle_sr = extIsTruthy(ctx, p_sr) && !extIsTruthy(ctx, p_in_sr);
            JS_FreeValue(ctx, p_sr);
            JS_FreeValue(ctx, p_in_sr);
            if (toggle_sr) * = JS_SetPropertyStr(ctx, parent, "_inShadowRect", jsBool(true));
            const pr = extCallMethod0(ctx, parent, "getBoundingClientRect");
            if (toggle_sr) * = JS_SetPropertyStr(ctx, parent, "_inShadowRect", jsBool(false));
            defer JS_FreeValue(ctx, pr);

            if (child_w == 0.0 && pr.tag == JS_TAG_OBJECT) {
                let sw_buf: [32]u8 = [0; 32];
                const sw_len = extGetPropStringLen(ctx, style_obj, "width", sw_buf[0..]);
                const sw_str = sw_buf[0..sw_len];
                if (!std.mem.eql(u8, sw_str, "0") && !std.mem.eql(u8, sw_str, "0px")) {
                    child_w = extGetCssPxProp(ctx, pr, "width");
                }
            }

            let offset_top: f64 = 0.0;
            if (!g_in_sibling_offset_calc) {
                const pn = JS_GetPropertyStr(ctx, this_val, "parentNode");
                let siblings = jsUndefined();
                if (pn.tag == JS_TAG_OBJECT) {
                    siblings = JS_GetPropertyStr(ctx, pn, "children");
                    if (!extIsTruthy(ctx, siblings)) {
                        JS_FreeValue(ctx, siblings);
                        siblings = JS_GetPropertyStr(ctx, pn, "_children");
                    }
                    if (!extIsTruthy(ctx, siblings)) {
                        JS_FreeValue(ctx, siblings);
                        siblings = JS_GetPropertyStr(ctx, pn, "childNodes");
                    }
                }
                JS_FreeValue(ctx, pn);
                if (!extIsTruthy(ctx, siblings)) {
                    JS_FreeValue(ctx, siblings);
                    siblings = JS_GetPropertyStr(ctx, parent, "children");
                    if (!extIsTruthy(ctx, siblings)) {
                        JS_FreeValue(ctx, siblings);
                        siblings = JS_GetPropertyStr(ctx, parent, "_children");
                    }
                }
                if (siblings.tag == JS_TAG_OBJECT) {
                    g_in_sibling_offset_calc = true;
                    const slen_v = JS_GetPropertyStr(ctx, siblings, "length");
                    const slen = extGetInt32(ctx, slen_v);
                    JS_FreeValue(ctx, slen_v);
                    let i: i32 = 0;
                    while (i < slen) : (i += 1) {
                        const sib = JS_GetPropertyUint32(ctx, siblings, @as(u32, @intCast(i)));
                        if (extIsSameObj(sib, this_val)) {
                            JS_FreeValue(ctx, sib);
                            break;
                        }
                        if (sib.tag == JS_TAG_OBJECT) {
                            const snt = JS_GetPropertyStr(ctx, sib, "nodeType");
                            if (extGetInt32(ctx, snt) == 1) {
                                const sr2 = extCallMethod0(ctx, sib, "getBoundingClientRect");
                                let sh = if (!jsIsException(sr2) && sr2.tag == JS_TAG_OBJECT) extGetCssPxProp(ctx, sr2, "height") else 0.0;
                                if (jsIsException(sr2)) extClearExc(ctx);
                                JS_FreeValue(ctx, sr2);
                                if (sh == 0.0) {
                                    const s_st = JS_GetPropertyStr(ctx, sib, "style");
                                    sh = extGetCssPxProp(ctx, s_st, "height");
                                    JS_FreeValue(ctx, s_st);
                                }
                                offset_top += sh;
                            }
                            JS_FreeValue(ctx, snt);
                        }
                        JS_FreeValue(ctx, sib);
                    }
                    g_in_sibling_offset_calc = false;
                }
                JS_FreeValue(ctx, siblings);
            }

            const margin_l = if (self_cs.tag == JS_TAG_OBJECT) extGetCssPxProp(ctx, self_cs, "marginLeft") else 0.0;
            const margin_t = if (self_cs.tag == JS_TAG_OBJECT) extGetCssPxProp(ctx, self_cs, "marginTop") else 0.0;
            let p_pad_l: f64 = 0.0;
            let p_pad_t: f64 = 0.0;
            if (JS_IsFunction(ctx, gcs)) {
                let args: [1]JSValue = [parent];
                const pcs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&args[0])) };
                if (!jsIsException(pcs) && pcs.tag == JS_TAG_OBJECT) {
                    p_pad_l = extGetCssPxProp(ctx, pcs, "paddingLeft");
                    p_pad_t = extGetCssPxProp(ctx, pcs, "paddingTop");
                } else if (jsIsException(pcs)) {
                    extClearExc(ctx);
                }
                JS_FreeValue(ctx, pcs);
            }
            const p_bdr_l = extGetBorderWidthPx(ctx, parent, "left");
            const p_bdr_t = extGetBorderWidthPx(ctx, parent, "top");
            const p_st_v = JS_GetPropertyStr(ctx, parent, "_scrollTop");
            const p_st = if (extIsTruthy(ctx, p_st_v)) extGetFloat64(ctx, p_st_v) else 0.0;
            JS_FreeValue(ctx, p_st_v);
            const pr_l = if (pr.tag == JS_TAG_OBJECT) extGetCssPxProp(ctx, pr, "left") else 0.0;
            const pr_t = if (pr.tag == JS_TAG_OBJECT) extGetCssPxProp(ctx, pr, "top") else 0.0;

            let sx: f64 = 1.0;
            let sy: f64 = 1.0;
            let tx: f64 = 0.0;
            let ty: f64 = 0.0;
            extGetAncestorTransformScale(ctx, this_val, gcs, win, &sx, &sy, &tx, &ty);
            return extMakeDomRect(
                ctx,
                pr_l + (p_pad_l + p_bdr_l + margin_l) * sx + tx,
                pr_t + (p_pad_t + p_bdr_t + margin_t - p_st) * sy + offset_top + ty,
                child_w * sx,
                child_h * sy,
            );
        }
        return extMakeDomRect(ctx, 0.0, 0.0, 0.0, 0.0);
    }

    let win_x = extGetWinScroll(ctx, win, "scrollX", "pageXOffset");
    let win_y = extGetWinScroll(ctx, win, "scrollY", "pageYOffset");
    let scroll_off_x: f64 = 0.0;
    let scroll_off_y: f64 = 0.0;

    const doc = JS_GetPropertyStr(ctx, global, "document");
    const doc_body = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "body") else jsUndefined();
    const doc_el = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "documentElement") else jsUndefined();
    defer JS_FreeValue(ctx, doc);
    defer JS_FreeValue(ctx, doc_body);
    defer JS_FreeValue(ctx, doc_el);

    let self_pos_fixed = false;
    let self_pos_abs = false;
    if (JS_IsFunction(ctx, gcs)) {
        let sargs: [1]JSValue = [this_val];
        const scs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&sargs[0])) };
        if (!jsIsException(scs) && scs.tag == JS_TAG_OBJECT) {
            let pbuf: [24]u8 = [0; 24];
            const pos = extAsciiTrim(extGetPropStringAlloc(ctx, scs, "position", pbuf[0..]));
            if (std.ascii.eqlIgnoreCase(pos, "fixed")) {
                self_pos_fixed = true;
            } else if (std.ascii.eqlIgnoreCase(pos, "absolute")) {
                self_pos_abs = true;
            }
        } else if (jsIsException(scs)) {
            extClearExc(ctx);
        }
        JS_FreeValue(ctx, scs);
    }

    let cur = jsUndefined();
    if (self_pos_fixed || self_pos_abs) {
        let p = JS_GetPropertyStr(ctx, this_val, "parentElement");
        let found_cb = jsUndefined();
        let cb_depth: usize = 0;
        while (p.tag == JS_TAG_OBJECT && !extIsSameObj(p, doc_el) && !extIsSameObj(p, doc) && cb_depth < 256) : (cb_depth += 1) {
            let is_cb = false;
            if (JS_IsFunction(ctx, gcs)) {
                let pargs: [1]JSValue = [p];
                const pcs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&pargs[0])) };
                if (!jsIsException(pcs) && pcs.tag == JS_TAG_OBJECT) {
                    let tr_buf: [64]u8 = [0; 64];
                    const tr = extAsciiTrim(extGetPropStringAlloc(ctx, pcs, "transform", tr_buf[0..]));
                    let wc_buf: [64]u8 = [0; 64];
                    const wc = extAsciiTrim(extGetPropStringAlloc(ctx, pcs, "willChange", wc_buf[0..]));
                    let fl_buf: [32]u8 = [0; 32];
                    const fl = extAsciiTrim(extGetPropStringAlloc(ctx, pcs, "filter", fl_buf[0..]));
                    let ct_buf: [32]u8 = [0; 32];
                    const ct = extAsciiTrim(extGetPropStringAlloc(ctx, pcs, "contain", ct_buf[0..]));
                    const is_fixed_cb = (tr.len > 0 && !std.ascii.eqlIgnoreCase(tr, "none")) ||
                        (std.mem.indexOf(u8, wc, "transform") != null || std.mem.indexOf(u8, wc, "perspective") != null || std.mem.indexOf(u8, wc, "filter") != null) ||
                        (fl.len > 0 && !std.ascii.eqlIgnoreCase(fl, "none")) ||
                        (std.mem.indexOf(u8, ct, "paint") != null || std.mem.indexOf(u8, ct, "layout") != null || std.mem.indexOf(u8, ct, "strict") != null || std.mem.indexOf(u8, ct, "content") != null);
                    if (is_fixed_cb) {
                        is_cb = true;
                    } else if (self_pos_abs) {
                        let pp_buf: [24]u8 = [0; 24];
                        const pp = extAsciiTrim(extGetPropStringAlloc(ctx, pcs, "position", pp_buf[0..]));
                        if (pp.len > 0 && !std.ascii.eqlIgnoreCase(pp, "static")) is_cb = true;
                    }
                } else if (jsIsException(pcs)) {
                    extClearExc(ctx);
                }
                JS_FreeValue(ctx, pcs);
            }
            if (is_cb) {
                found_cb = p;
                break;
            }
            const next_p = JS_GetPropertyStr(ctx, p, "parentElement");
            JS_FreeValue(ctx, p);
            p = next_p;
        }
        if (found_cb.tag == JS_TAG_OBJECT) {
            cur = found_cb;
        } else {
            JS_FreeValue(ctx, p);
            if (self_pos_fixed) {
                win_x = 0.0;
                win_y = 0.0;
            }
        }
    } else {
        cur = extCallGlobal1(ctx, "__capsurf_getScrollParent", this_val);
    }

    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && !extIsSameObj(cur, doc_body) && !extIsSameObj(cur, doc_el) && !extIsSameObj(cur, doc) && depth < 512) : (depth += 1) {
        const st_v = JS_GetPropertyStr(ctx, cur, "_scrollTop");
        if (extIsTruthy(ctx, st_v)) scroll_off_y += extGetFloat64(ctx, st_v);
        JS_FreeValue(ctx, st_v);
        const sl_v = JS_GetPropertyStr(ctx, cur, "_scrollLeft");
        if (extIsTruthy(ctx, sl_v)) scroll_off_x += extGetFloat64(ctx, sl_v);
        JS_FreeValue(ctx, sl_v);
        const next = extCallGlobal1(ctx, "__capsurf_getScrollParent", cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);

    return extMakeScaledDomRect(ctx, this_val, gcs, win, rx - win_x - scroll_off_x, ry - win_y - scroll_off_y, rw, rh);
}

@c fn qjs_element_get_scroll_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getExtState(ctx) orelse return jsInt(0);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const m = extComputeScrollMetrics(ctx, st, global, this_val);
    if (!m.use_orig) {
        return jsFloat(@round(m.max_h));
    }

    if (JS_IsFunction(ctx, st.orig_scroll_height_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const orig_h = unsafe { JS_Call(ctx, st.orig_scroll_height_get, this_val, 0, @ptrCast(&dummy[0])) };
        if (!jsIsException(orig_h) && extIsDocElementForOwner(ctx, global, this_val) && JS_IsFunction(ctx, st.orig_get_bounding_client_rect)) {
            const oh = extGetFloat64(ctx, orig_h);
            const rc = unsafe { JS_Call(ctx, st.orig_get_bounding_client_rect, this_val, 0, @ptrCast(&dummy[0])) };
            if (!jsIsException(rc) && rc.tag == JS_TAG_OBJECT) {
                const rh_v = JS_GetPropertyStr(ctx, rc, "height");
                const rh = extGetFloat64(ctx, rh_v);
                JS_FreeValue(ctx, rh_v);
                JS_FreeValue(ctx, rc);
                if (rh > oh) {
                    JS_FreeValue(ctx, orig_h);
                    return jsFloat(@round(rh));
                }
            } else {
                if (jsIsException(rc)) extClearExc(ctx);
                JS_FreeValue(ctx, rc);
            }
        }
        return orig_h;
    }

    const doc = JS_GetPropertyStr(ctx, global, "document");
    const doc_el = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "documentElement") else jsUndefined();
    const doc_body = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "body") else jsUndefined();
    const is_doc_el = extIsSameObj(this_val, doc_el);
    const is_body = extIsSameObj(this_val, doc_body);
    JS_FreeValue(ctx, doc_el);
    JS_FreeValue(ctx, doc_body);
    JS_FreeValue(ctx, doc);

    if (is_doc_el || is_body) {
        const fn_val = JS_GetPropertyStr(ctx, global, "__capsurf_collectRootScrollExtents");
        defer JS_FreeValue(ctx, fn_val);
        if (JS_IsFunction(ctx, fn_val)) {
            let args: [3]JSValue = [this_val, jsBool(is_doc_el), st.orig_get_bounding_client_rect];
            const res = unsafe { JS_Call(ctx, fn_val, global, 3, @ptrCast(&args[0])) };
            if (jsIsException(res)) return res;
            const h = JS_GetPropertyStr(ctx, res, "height");
            JS_FreeValue(ctx, res);
            return h;
        }
    }
    const res = extCallGlobal1(ctx, "__capsurf_computeElementScrollExtents", this_val);
    if (jsIsException(res)) return res;
    const h = JS_GetPropertyStr(ctx, res, "height");
    JS_FreeValue(ctx, res);
    return h;
}

@c fn qjs_element_get_scroll_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getExtState(ctx) orelse return jsInt(0);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const min_w = extTextInputMinScrollWidth(ctx, this_val);
    const m = extComputeScrollMetrics(ctx, st, global, this_val);
    if (!m.use_orig) {
        return jsFloat(@round(@max(m.max_w, min_w)));
    }

    if (JS_IsFunction(ctx, st.orig_scroll_width_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const orig_w = unsafe { JS_Call(ctx, st.orig_scroll_width_get, this_val, 0, @ptrCast(&dummy[0])) };
        if (!jsIsException(orig_w)) {
            let ow = extGetFloat64(ctx, orig_w);
            let updated = false;
            if (min_w > ow) {
                ow = min_w;
                updated = true;
            }
            if (extIsDocElementForOwner(ctx, global, this_val) && JS_IsFunction(ctx, st.orig_get_bounding_client_rect)) {
                const rc = unsafe { JS_Call(ctx, st.orig_get_bounding_client_rect, this_val, 0, @ptrCast(&dummy[0])) };
                if (!jsIsException(rc) && rc.tag == JS_TAG_OBJECT) {
                    const rw_v = JS_GetPropertyStr(ctx, rc, "width");
                    const rw = extGetFloat64(ctx, rw_v);
                    JS_FreeValue(ctx, rw_v);
                    JS_FreeValue(ctx, rc);
                    if (rw > ow) {
                        ow = rw;
                        updated = true;
                    }
                } else {
                    if (jsIsException(rc)) extClearExc(ctx);
                    JS_FreeValue(ctx, rc);
                }
            }
            if (updated) {
                JS_FreeValue(ctx, orig_w);
                return jsFloat(@round(ow));
            }
        }
        return orig_w;
    }

    const doc = JS_GetPropertyStr(ctx, global, "document");
    const doc_el = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "documentElement") else jsUndefined();
    const doc_body = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "body") else jsUndefined();
    const is_doc_el = extIsSameObj(this_val, doc_el);
    const is_body = extIsSameObj(this_val, doc_body);
    JS_FreeValue(ctx, doc_el);
    JS_FreeValue(ctx, doc_body);
    JS_FreeValue(ctx, doc);

    if (is_doc_el || is_body) {
        const fn_val = JS_GetPropertyStr(ctx, global, "__capsurf_collectRootScrollExtents");
        defer JS_FreeValue(ctx, fn_val);
        if (JS_IsFunction(ctx, fn_val)) {
            let args: [3]JSValue = [this_val, jsBool(is_doc_el), st.orig_get_bounding_client_rect];
            const res = unsafe { JS_Call(ctx, fn_val, global, 3, @ptrCast(&args[0])) };
            if (jsIsException(res)) return res;
            const w = JS_GetPropertyStr(ctx, res, "width");
            JS_FreeValue(ctx, res);
            return w;
        }
    }
    const res = extCallGlobal1(ctx, "__capsurf_computeElementScrollExtents", this_val);
    if (jsIsException(res)) return res;
    const w = JS_GetPropertyStr(ctx, res, "width");
    JS_FreeValue(ctx, res);
    if (min_w > 0.0 && !jsIsException(w)) {
        const ow = extGetFloat64(ctx, w);
        JS_FreeValue(ctx, w);
        return jsFloat(@round(@max(ow, min_w)));
    }
    return w;
}

@c fn qjs_element_get_client_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getExtState(ctx) orelse return jsInt(0);
    if (!JS_IsFunction(ctx, st.orig_client_width_get)) return jsInt(0);
    let dummy: [1]JSValue = [jsUndefined()];
    const raw = unsafe { JS_Call(ctx, st.orig_client_width_get, this_val, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(raw)) return raw;

    let tag_buf: [16]u8 = [0; 16];
    const tag = extGetElementLowerTag(ctx, this_val, tag_buf[0..]);
    if (std.mem.eql(u8, tag, "input")) {
        const cw = extGetFloat64(ctx, raw);
        JS_FreeValue(ctx, raw);
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
        defer JS_FreeValue(ctx, gcs);
        if (JS_IsFunction(ctx, gcs)) {
            let gargs: [1]JSValue = [this_val];
            const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
            if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
                const pl = extGetCssPxProp(ctx, cs, "paddingLeft");
                const pr = extGetCssPxProp(ctx, cs, "paddingRight");
                JS_FreeValue(ctx, cs);
                return jsFloat(@max(0.0, cw - @round(pl + pr)));
            } else if (jsIsException(cs)) {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, cs);
        }
        return jsFloat(cw);
    }
    return raw;
}

@c fn qjs_element_get_client_left(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getExtState(ctx) orelse return jsInt(0);
    if (!JS_IsFunction(ctx, st.orig_client_left_get)) return jsInt(0);
    let dummy: [1]JSValue = [jsUndefined()];
    const raw = unsafe { JS_Call(ctx, st.orig_client_left_get, this_val, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(raw)) return raw;

    let tag_buf: [16]u8 = [0; 16];
    const tag = extGetElementLowerTag(ctx, this_val, tag_buf[0..]);
    if (std.mem.eql(u8, tag, "input")) {
        const cl = extGetFloat64(ctx, raw);
        JS_FreeValue(ctx, raw);
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const gcs = JS_GetPropertyStr(ctx, global, "getComputedStyle");
        defer JS_FreeValue(ctx, gcs);
        if (JS_IsFunction(ctx, gcs)) {
            let gargs: [1]JSValue = [this_val];
            const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&gargs[0])) };
            if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
                const pl = extGetCssPxProp(ctx, cs, "paddingLeft");
                JS_FreeValue(ctx, cs);
                return jsFloat(cl + @round(pl));
            } else if (jsIsException(cs)) {
                extClearExc(ctx);
            }
            JS_FreeValue(ctx, cs);
        }
        return jsFloat(cl);
    }
    return raw;
}

// ============================================================================
// getHTML, setHTMLUnsafe, slot
// ============================================================================

@c fn qjs_element_get_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt != 1) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const html_impl = JS_GetPropertyStr(ctx, global, "__capsurf_getHTMLImpl");
    if (JS_IsFunction(ctx, html_impl)) {
        const opts = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        let args: [2]JSValue = [this_val, opts];
        const r = unsafe { JS_Call(ctx, html_impl, global, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, html_impl);
        return r;
    }
    JS_FreeValue(ctx, html_impl);
    const ih = JS_GetPropertyStr(ctx, this_val, "innerHTML");
    if (extIsTruthy(ctx, ih)) return ih;
    JS_FreeValue(ctx, ih);
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_html_unsafe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt != 1) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setHTMLUnsafe' on 'Element': 1 argument required, but only 0 present.");
    }
    const checked_v = ttRequireHtml(ctx, unsafe { argv[0] }, "Element setHTMLUnsafe");
    if (jsIsException(checked_v)) return jsException();
    defer JS_FreeValue(ctx, checked_v);
    const s = extToStringVal(ctx, checked_v);
    defer JS_FreeValue(ctx, s);
    const prev_bypass = ttSetBypassInnerHtmlCheck(true);
    const set_ret = JS_SetPropertyStr(ctx, this_val, "innerHTML", JS_DupValue(ctx, s));
    * = ttSetBypassInnerHtmlCheck(prev_bypass);
    if (set_ret < 0) return jsException();
    const r = extCallGlobal1(ctx, "__capsurf_processSubtreeTemplates", this_val);
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_element_get_slot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const k = jsNewString(ctx, "slot");
    defer JS_FreeValue(ctx, k);
    const v = extCallMethod1(ctx, this_val, "getAttribute", k);
    if (jsIsException(v)) return v;
    if (extIsTruthy(ctx, v)) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_slot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const k = jsNewString(ctx, "slot");
    const s = extToStringVal(ctx, v);
    defer JS_FreeValue(ctx, k);
    defer JS_FreeValue(ctx, s);
    const r = extCallMethod2(ctx, this_val, "setAttribute", k, s);
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

// ============================================================================
// Form & Control Properties (name, type, value, defaultValue, checked, selected, disabled, placeholder, options, selectedIndex, validity, willValidate, checkValidity, reportValidity, setCustomValidity)
// ============================================================================

fn extElementHasName(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "button") || std.mem.eql(u8, tag, "embed") ||
        std.mem.eql(u8, tag, "fieldset") || std.mem.eql(u8, tag, "form") || std.mem.eql(u8, tag, "frame") ||
        std.mem.eql(u8, tag, "iframe") || std.mem.eql(u8, tag, "img") ||
        std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "map") || std.mem.eql(u8, tag, "meta") ||
        std.mem.eql(u8, tag, "object") || std.mem.eql(u8, tag, "output") || std.mem.eql(u8, tag, "param") ||
        std.mem.eql(u8, tag, "select") || std.mem.eql(u8, tag, "slot") || std.mem.eql(u8, tag, "textarea");
}

@c fn qjs_element_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let tbuf: [32]u8 = [0; 32];
    const tag = extGetElementLowerTag(ctx, this_val, tbuf[0..]);
    if (!extElementHasName(tag)) return jsUndefined();
    const k = jsNewString(ctx, "name");
    defer JS_FreeValue(ctx, k);
    const v = extCallMethod1(ctx, this_val, "getAttribute", k);
    if (jsIsException(v)) return v;
    if (extIsTruthy(ctx, v)) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let tbuf: [32]u8 = [0; 32];
    const tag = extGetElementLowerTag(ctx, this_val, tbuf[0..]);
    if (!extElementHasName(tag)) {
        const atom = JS_NewAtom(ctx, "name");
        defer JS_FreeAtom(ctx, atom);
        * = JS_DefinePropertyValueStr(ctx, this_val, "name", JS_DupValue(ctx, v), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE | JS_PROP_ENUMERABLE);
        return jsUndefined();
    }
    const k = jsNewString(ctx, "name");
    const s = extToStringVal(ctx, v);
    defer JS_FreeValue(ctx, k);
    defer JS_FreeValue(ctx, s);
    const r = extCallMethod2(ctx, this_val, "setAttribute", k, s);
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_element_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let raw_buf: [64]u8 = [0; 64];
    let tbuf: [64]u8 = [0; 64];
    const tag = extAsciiLowerBuf(extGetPropStringAlloc(ctx, this_val, "tagName", raw_buf[0..]), tbuf[0..]);
    const k = jsNewString(ctx, "type");
    defer JS_FreeValue(ctx, k);
    const tv = extCallMethod1(ctx, this_val, "getAttribute", k);
    if (extIsTruthy(ctx, tv)) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
        JS_FreeValue(ctx, tv);
        if (ptr != null) {
            let lbuf: [128]u8 = [0; 128];
            const sl = unsafe { ptr.?[0..len] };
            const res = if (len <= lbuf.len) jsNewString(ctx, extAsciiLowerBuf(sl, lbuf[0..])) else jsNewString(ctx, sl);
            JS_FreeCString(ctx, ptr);
            return res;
        }
    } else {
        JS_FreeValue(ctx, tv);
    }
    if (std.mem.eql(u8, tag, "button")) return jsNewString(ctx, "submit");
    if (std.mem.eql(u8, tag, "select")) {
        const mult = JS_GetPropertyStr(ctx, this_val, "multiple");
        const is_m = extIsTruthy(ctx, mult);
        JS_FreeValue(ctx, mult);
        return jsNewString(ctx, if (is_m) "select-multiple" else "select-one");
    }
    if (std.mem.eql(u8, tag, "textarea")) return jsNewString(ctx, "textarea");
    if (std.mem.eql(u8, tag, "input")) return jsNewString(ctx, "text");
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const k = jsNewString(ctx, "type");
    const s = extToStringVal(ctx, v);
    defer JS_FreeValue(ctx, k);
    defer JS_FreeValue(ctx, s);
    const r = extCallMethod2(ctx, this_val, "setAttribute", k, s);
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_element_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let raw_buf: [64]u8 = [0; 64];
    let tbuf: [64]u8 = [0; 64];
    const tag = extAsciiLowerBuf(extGetPropStringAlloc(ctx, this_val, "tagName", raw_buf[0..]), tbuf[0..]);
    if (std.mem.eql(u8, tag, "select")) {
        const idx_v = JS_GetPropertyStr(ctx, this_val, "selectedIndex");
        const idx = extGetInt32(ctx, idx_v);
        JS_FreeValue(ctx, idx_v);
        const opts = JS_GetPropertyStr(ctx, this_val, "options");
        defer JS_FreeValue(ctx, opts);
        if (opts.tag == JS_TAG_OBJECT) {
            const len_v = JS_GetPropertyStr(ctx, opts, "length");
            const len = extGetInt32(ctx, len_v);
            JS_FreeValue(ctx, len_v);
            if (idx >= 0 && idx < len) {
                const opt = JS_GetPropertyUint32(ctx, opts, @as(u32, @intCast(idx)));
                const ov = JS_GetPropertyStr(ctx, opt, "value");
                JS_FreeValue(ctx, opt);
                return ov;
            }
        }
        return jsNewString(ctx, "");
    }
    const pv = JS_GetPropertyStr(ctx, this_val, "_value");
    if (!jsIsUndefined(pv)) return pv;
    JS_FreeValue(ctx, pv);

    const k = jsNewString(ctx, "value");
    defer JS_FreeValue(ctx, k);
    if (std.mem.eql(u8, tag, "checkbox") || std.mem.eql(u8, tag, "radio")) {
        const av = extCallMethod1(ctx, this_val, "getAttribute", k);
        if (!jsIsNull(av) && !jsIsUndefined(av)) return av;
        JS_FreeValue(ctx, av);
        return jsNewString(ctx, "on");
    }
    const ha_v = extCallMethod1(ctx, this_val, "hasAttribute", k);
    const has_a = extIsTruthy(ctx, ha_v);
    JS_FreeValue(ctx, ha_v);
    if (has_a) return extCallMethod1(ctx, this_val, "getAttribute", k);
    if (std.mem.eql(u8, tag, "textarea") || std.mem.eql(u8, tag, "option")) {
        const tc = JS_GetPropertyStr(ctx, this_val, "textContent");
        if (extIsTruthy(ctx, tc)) return tc;
        JS_FreeValue(ctx, tc);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let raw_buf: [64]u8 = [0; 64];
    let tbuf: [64]u8 = [0; 64];
    const tag = extAsciiLowerBuf(extGetPropStringAlloc(ctx, this_val, "tagName", raw_buf[0..]), tbuf[0..]);
    const str_val = extToStringVal(ctx, v);
    defer JS_FreeValue(ctx, str_val);

    if (std.mem.eql(u8, tag, "select")) {
        let slen: usize = 0;
        const sptr = JS_ToCStringLen2(ctx, &slen, str_val, 0);
        const sslice = if (sptr != null) unsafe { sptr.?[0..slen] } else "";
        defer if (sptr != null) JS_FreeCString(ctx, sptr);

        const opts = JS_GetPropertyStr(ctx, this_val, "options");
        defer JS_FreeValue(ctx, opts);
        if (opts.tag == JS_TAG_OBJECT) {
            const len_v = JS_GetPropertyStr(ctx, opts, "length");
            const len = extGetInt32(ctx, len_v);
            JS_FreeValue(ctx, len_v);
            let i: i32 = 0;
            while (i < len) : (i += 1) {
                const opt = JS_GetPropertyUint32(ctx, opts, @as(u32, @intCast(i)));
                let obuf: [256]u8 = [0; 256];
                const ovlen = extGetPropStringLen(ctx, opt, "value", obuf[0..]);
                const ov = obuf[0..ovlen];
                JS_FreeValue(ctx, opt);
                if (std.mem.eql(u8, ov, sslice)) {
                    * = JS_SetPropertyStr(ctx, this_val, "selectedIndex", jsInt(i));
                    return jsUndefined();
                }
            }
        }
        * = JS_SetPropertyStr(ctx, this_val, "selectedIndex", jsInt(-1));
        return jsUndefined();
    }

    * = JS_SetPropertyStr(ctx, this_val, "_value", JS_DupValue(ctx, str_val));
    const sa = JS_GetPropertyStr(ctx, this_val, "setAttribute");
    if (JS_IsFunction(ctx, sa)) {
        const k = jsNewString(ctx, "value");
        let sargs: [2]JSValue = [k, str_val];
        const r = unsafe { JS_Call(ctx, sa, this_val, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, k);
        JS_FreeValue(ctx, sa);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    } else {
        JS_FreeValue(ctx, sa);
    }
    return jsUndefined();
}

@c fn qjs_element_get_default_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const k = jsNewString(ctx, "value");
    defer JS_FreeValue(ctx, k);
    const v = extCallMethod1(ctx, this_val, "getAttribute", k);
    if (extIsTruthy(ctx, v)) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_default_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const k = jsNewString(ctx, "value");
    const s = extToStringVal(ctx, v);
    defer JS_FreeValue(ctx, k);
    defer JS_FreeValue(ctx, s);
    const r = extCallMethod2(ctx, this_val, "setAttribute", k, s);
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_element_get_checked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const dirty = JS_GetPropertyStr(ctx, this_val, "_checkedDirty");
    const is_dirty = extIsTruthy(ctx, dirty);
    JS_FreeValue(ctx, dirty);
    if (is_dirty) return JS_GetPropertyStr(ctx, this_val, "_checked");
    const k = jsNewString(ctx, "checked");
    defer JS_FreeValue(ctx, k);
    return extCallMethod1(ctx, this_val, "hasAttribute", k);
}

@c fn qjs_element_set_checked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsBool(false);
    const bv = extIsTruthy(ctx, v);
    * = JS_SetPropertyStr(ctx, this_val, "_checkedDirty", jsBool(true));
    * = JS_SetPropertyStr(ctx, this_val, "_checked", jsBool(bv));

    if (bv) {
        const tk = jsNewString(ctx, "type");
        const tv = extCallMethod1(ctx, this_val, "getAttribute", tk);
        JS_FreeValue(ctx, tk);
        let is_radio = false;
        if (extIsTruthy(ctx, tv)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
            if (ptr != null) {
                is_radio = extAsciiEqIgnoreCase(unsafe { ptr.?[0..len] }, "radio");
                JS_FreeCString(ctx, ptr);
            }
        }
        JS_FreeValue(ctx, tv);

        if (is_radio) {
            let nbuf: [128]u8 = [0; 128];
            const nmlen = extGetPropStringLen(ctx, this_val, "name", nbuf[0..]);
            const nm = nbuf[0..nmlen];
            if (nm.len > 0) {
                const root = extGetDoc(ctx, this_val);
                defer JS_FreeValue(ctx, root);
                if (root.tag == JS_TAG_OBJECT) {
                    const qsa = JS_GetPropertyStr(ctx, root, "querySelectorAll");
                    if (JS_IsFunction(ctx, qsa)) {
                        let qbuf: [256]u8 = [0; 256];
                        const sel_str = std.fmt.bufPrint(qbuf[0..], "input[type=\"radio\"][name=\"{s}\"]", .{nm}) catch "";
                        const sel_js = jsNewString(ctx, sel_str);
                        let qargs: [1]JSValue = [sel_js];
                        const radios = unsafe { JS_Call(ctx, qsa, root, 1, @ptrCast(&qargs[0])) };
                        JS_FreeValue(ctx, sel_js);
                        if (!jsIsException(radios) && radios.tag == JS_TAG_OBJECT) {
                            const rlen_v = JS_GetPropertyStr(ctx, radios, "length");
                            const rlen = extGetInt32(ctx, rlen_v);
                            JS_FreeValue(ctx, rlen_v);
                            const ck = jsNewString(ctx, "checked");
                            let i: i32 = 0;
                            while (i < rlen) : (i += 1) {
                                const r = JS_GetPropertyUint32(ctx, radios, @as(u32, @intCast(i)));
                                if (r.tag == JS_TAG_OBJECT && !extIsSameObj(r, this_val)) {
                                    * = JS_SetPropertyStr(ctx, r, "_checkedDirty", jsBool(true));
                                    * = JS_SetPropertyStr(ctx, r, "_checked", jsBool(false));
                                    const res = extCallMethod1(ctx, r, "removeAttribute", ck);
                                    if (jsIsException(res)) extClearExc(ctx);
                                    JS_FreeValue(ctx, res);
                                }
                                JS_FreeValue(ctx, r);
                            }
                            JS_FreeValue(ctx, ck);
                        } else if (jsIsException(radios)) {
                            extClearExc(ctx);
                        }
                        JS_FreeValue(ctx, radios);
                    }
                    JS_FreeValue(ctx, qsa);
                }
            }
        }
    }

    const ck = jsNewString(ctx, "checked");
    defer JS_FreeValue(ctx, ck);
    if (bv) {
        const empty_s = jsNewString(ctx, "");
        const r = extCallMethod2(ctx, this_val, "setAttribute", ck, empty_s);
        JS_FreeValue(ctx, empty_s);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    } else {
        const r = extCallMethod1(ctx, this_val, "removeAttribute", ck);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_element_get_selected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let raw_buf: [64]u8 = [0; 64];
    let tbuf: [64]u8 = [0; 64];
    const tag = extAsciiLowerBuf(extGetPropStringAlloc(ctx, this_val, "tagName", raw_buf[0..]), tbuf[0..]);
    if (std.mem.eql(u8, tag, "option")) {
        const st = getExtState(ctx);
        const global = JS_GetGlobalObject(ctx);
        const opt_ctor = JS_GetPropertyStr(ctx, global, "HTMLOptionElement");
        JS_FreeValue(ctx, global);
        if (st != null && JS_IsFunction(ctx, opt_ctor)) {
            const opt_proto = JS_GetPropertyStr(ctx, opt_ctor, "prototype");
            const desc = extGetPropDesc(ctx, st.?, opt_proto, "selected");
            JS_FreeValue(ctx, opt_proto);
            if (desc.tag == JS_TAG_OBJECT) {
                const g = JS_GetPropertyStr(ctx, desc, "get");
                if (JS_IsFunction(ctx, g)) {
                    let dummy: [1]JSValue = [jsUndefined()];
                    const r = unsafe { JS_Call(ctx, g, this_val, 0, @ptrCast(&dummy[0])) };
                    JS_FreeValue(ctx, g);
                    JS_FreeValue(ctx, desc);
                    JS_FreeValue(ctx, opt_ctor);
                    return r;
                }
                JS_FreeValue(ctx, g);
            }
            JS_FreeValue(ctx, desc);
        }
        JS_FreeValue(ctx, opt_ctor);
    }
    const sv = JS_GetPropertyStr(ctx, this_val, "_selected");
    if (!jsIsUndefined(sv)) return sv;
    JS_FreeValue(ctx, sv);
    const k = jsNewString(ctx, "selected");
    defer JS_FreeValue(ctx, k);
    return extCallMethod1(ctx, this_val, "hasAttribute", k);
}

@c fn qjs_element_set_selected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsBool(false);
    let raw_buf: [64]u8 = [0; 64];
    let tbuf: [64]u8 = [0; 64];
    const tag = extAsciiLowerBuf(extGetPropStringAlloc(ctx, this_val, "tagName", raw_buf[0..]), tbuf[0..]);
    if (std.mem.eql(u8, tag, "option")) {
        const st = getExtState(ctx);
        const global = JS_GetGlobalObject(ctx);
        const opt_ctor = JS_GetPropertyStr(ctx, global, "HTMLOptionElement");
        JS_FreeValue(ctx, global);
        if (st != null && JS_IsFunction(ctx, opt_ctor)) {
            const opt_proto = JS_GetPropertyStr(ctx, opt_ctor, "prototype");
            const desc = extGetPropDesc(ctx, st.?, opt_proto, "selected");
            JS_FreeValue(ctx, opt_proto);
            if (desc.tag == JS_TAG_OBJECT) {
                const s = JS_GetPropertyStr(ctx, desc, "set");
                if (JS_IsFunction(ctx, s)) {
                    let sargs: [1]JSValue = [v];
                    const r = unsafe { JS_Call(ctx, s, this_val, 1, @ptrCast(&sargs[0])) };
                    JS_FreeValue(ctx, s);
                    JS_FreeValue(ctx, desc);
                    JS_FreeValue(ctx, opt_ctor);
                    return r;
                }
                JS_FreeValue(ctx, s);
            }
            JS_FreeValue(ctx, desc);
        }
        JS_FreeValue(ctx, opt_ctor);
    }
    const bv = extIsTruthy(ctx, v);
    * = JS_SetPropertyStr(ctx, this_val, "_selected", jsBool(bv));
    const k = jsNewString(ctx, "selected");
    defer JS_FreeValue(ctx, k);
    if (bv) {
        const empty_s = jsNewString(ctx, "");
        const r = extCallMethod2(ctx, this_val, "setAttribute", k, empty_s);
        JS_FreeValue(ctx, empty_s);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    } else {
        const r = extCallMethod1(ctx, this_val, "removeAttribute", k);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_element_get_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!extIsElementCanBeDisabled(ctx, this_val)) return jsUndefined();
    const k = jsNewString(ctx, "disabled");
    defer JS_FreeValue(ctx, k);
    return extCallMethod1(ctx, this_val, "hasAttribute", k);
}

@c fn qjs_element_set_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!extIsElementCanBeDisabled(ctx, this_val)) return jsUndefined();
    const v = if (argc >= 1) unsafe { argv[0] } else jsBool(false);
    const k = jsNewString(ctx, "disabled");
    defer JS_FreeValue(ctx, k);
    if (extIsTruthy(ctx, v)) {
        const empty_s = jsNewString(ctx, "");
        const r = extCallMethod2(ctx, this_val, "setAttribute", k, empty_s);
        JS_FreeValue(ctx, empty_s);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    } else {
        const r = extCallMethod1(ctx, this_val, "removeAttribute", k);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_element_get_placeholder(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const k = jsNewString(ctx, "placeholder");
    defer JS_FreeValue(ctx, k);
    const v = extCallMethod1(ctx, this_val, "getAttribute", k);
    if (extIsTruthy(ctx, v)) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_placeholder(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const k = jsNewString(ctx, "placeholder");
    const s = extToStringVal(ctx, v);
    defer JS_FreeValue(ctx, k);
    defer JS_FreeValue(ctx, s);
    const r = extCallMethod2(ctx, this_val, "setAttribute", k, s);
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_element_get_options(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let raw_buf: [64]u8 = [0; 64];
    let tbuf: [64]u8 = [0; 64];
    const tag = extAsciiLowerBuf(extGetPropStringAlloc(ctx, this_val, "tagName", raw_buf[0..]), tbuf[0..]);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (std.mem.eql(u8, tag, "select")) {
        const gsoc = JS_GetPropertyStr(ctx, global, "getSelectOptionsCollection");
        if (JS_IsFunction(ctx, gsoc)) {
            let args: [1]JSValue = [this_val];
            const r = unsafe { JS_Call(ctx, gsoc, global, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, gsoc);
            return r;
        }
        JS_FreeValue(ctx, gsoc);
    }

    const opts = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    const up = JS_GetPropertyStr(ctx, global, "upgradeElement");
    defer JS_FreeValue(ctx, up);
    const has_up = JS_IsFunction(ctx, up);

    let child = JS_GetPropertyStr(ctx, this_val, "firstChild");
    let depth: usize = 0;
    while (child.tag == JS_TAG_OBJECT && depth < 100000) : (depth += 1) {
        let cb1: [64]u8 = [0; 64];
        let cb2: [64]u8 = [0; 64];
        const ctag = extAsciiLowerBuf(extGetPropStringAlloc(ctx, child, "tagName", cb1[0..]), cb2[0..]);
        if (std.mem.eql(u8, ctag, "option")) {
            if (has_up) {
                let uargs: [1]JSValue = [child];
                const ur = unsafe { JS_Call(ctx, up, global, 1, @ptrCast(&uargs[0])) };
                if (jsIsException(ur)) extClearExc(ctx);
                JS_FreeValue(ctx, ur);
            }
            * = JS_SetPropertyUint32(ctx, opts, out_idx, JS_DupValue(ctx, child));
            out_idx += 1;
        }
        const next = JS_GetPropertyStr(ctx, child, "nextSibling");
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);

    const make_hc = JS_GetPropertyStr(ctx, global, "__capsurf_makeHtmlCollection");
    defer JS_FreeValue(ctx, make_hc);
    if (JS_IsFunction(ctx, make_hc)) {
        let cargs: [1]JSValue = [opts];
        const col = unsafe { JS_Call(ctx, make_hc, global, 1, @ptrCast(&cargs[0])) };
        JS_FreeValue(ctx, opts);
        return col;
    }
    return opts;
}

@c fn qjs_element_get_selected_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let raw_buf: [64]u8 = [0; 64];
    let tbuf: [64]u8 = [0; 64];
    const tag = extAsciiLowerBuf(extGetPropStringAlloc(ctx, this_val, "tagName", raw_buf[0..]), tbuf[0..]);
    if (std.mem.eql(u8, tag, "select")) {
        const st = getExtState(ctx);
        const global = JS_GetGlobalObject(ctx);
        const sel_ctor = JS_GetPropertyStr(ctx, global, "HTMLSelectElement");
        JS_FreeValue(ctx, global);
        if (st != null && JS_IsFunction(ctx, sel_ctor)) {
            const sel_proto = JS_GetPropertyStr(ctx, sel_ctor, "prototype");
            const desc = extGetPropDesc(ctx, st.?, sel_proto, "selectedIndex");
            JS_FreeValue(ctx, sel_proto);
            if (desc.tag == JS_TAG_OBJECT) {
                const g = JS_GetPropertyStr(ctx, desc, "get");
                if (JS_IsFunction(ctx, g)) {
                    let dummy: [1]JSValue = [jsUndefined()];
                    const r = unsafe { JS_Call(ctx, g, this_val, 0, @ptrCast(&dummy[0])) };
                    JS_FreeValue(ctx, g);
                    JS_FreeValue(ctx, desc);
                    JS_FreeValue(ctx, sel_ctor);
                    return r;
                }
                JS_FreeValue(ctx, g);
            }
            JS_FreeValue(ctx, desc);
        }
        JS_FreeValue(ctx, sel_ctor);
    }

    const opts = JS_GetPropertyStr(ctx, this_val, "options");
    defer JS_FreeValue(ctx, opts);
    if (opts.tag != JS_TAG_OBJECT) return jsInt(-1);
    const len_v = JS_GetPropertyStr(ctx, opts, "length");
    const len = extGetInt32(ctx, len_v);
    JS_FreeValue(ctx, len_v);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const opt = JS_GetPropertyUint32(ctx, opts, @as(u32, @intCast(i)));
        const sel = JS_GetPropertyStr(ctx, opt, "selected");
        const is_sel = extIsTruthy(ctx, sel);
        JS_FreeValue(ctx, sel);
        JS_FreeValue(ctx, opt);
        if (is_sel) return jsInt(i);
    }
    const mult = JS_GetPropertyStr(ctx, this_val, "multiple");
    const is_m = extIsTruthy(ctx, mult);
    JS_FreeValue(ctx, mult);
    return jsInt(if (len > 0 && !is_m) 0 else -1);
}

@c fn qjs_element_set_selected_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const idx_v = if (argc >= 1) unsafe { argv[0] } else jsInt(-1);
    let raw_buf: [64]u8 = [0; 64];
    let tbuf: [64]u8 = [0; 64];
    const tag = extAsciiLowerBuf(extGetPropStringAlloc(ctx, this_val, "tagName", raw_buf[0..]), tbuf[0..]);
    if (std.mem.eql(u8, tag, "select")) {
        const st = getExtState(ctx);
        const global = JS_GetGlobalObject(ctx);
        const sel_ctor = JS_GetPropertyStr(ctx, global, "HTMLSelectElement");
        JS_FreeValue(ctx, global);
        if (st != null && JS_IsFunction(ctx, sel_ctor)) {
            const sel_proto = JS_GetPropertyStr(ctx, sel_ctor, "prototype");
            const desc = extGetPropDesc(ctx, st.?, sel_proto, "selectedIndex");
            JS_FreeValue(ctx, sel_proto);
            if (desc.tag == JS_TAG_OBJECT) {
                const s = JS_GetPropertyStr(ctx, desc, "set");
                if (JS_IsFunction(ctx, s)) {
                    let sargs: [1]JSValue = [idx_v];
                    const r = unsafe { JS_Call(ctx, s, this_val, 1, @ptrCast(&sargs[0])) };
                    JS_FreeValue(ctx, s);
                    JS_FreeValue(ctx, desc);
                    JS_FreeValue(ctx, sel_ctor);
                    return r;
                }
                JS_FreeValue(ctx, s);
            }
            JS_FreeValue(ctx, desc);
        }
        JS_FreeValue(ctx, sel_ctor);
    }

    const target_idx = extGetInt32(ctx, idx_v);
    const opts = JS_GetPropertyStr(ctx, this_val, "options");
    defer JS_FreeValue(ctx, opts);
    if (opts.tag == JS_TAG_OBJECT) {
        const len_v = JS_GetPropertyStr(ctx, opts, "length");
        const len = extGetInt32(ctx, len_v);
        JS_FreeValue(ctx, len_v);
        let j: i32 = 0;
        while (j < len) : (j += 1) {
            const opt = JS_GetPropertyUint32(ctx, opts, @as(u32, @intCast(j)));
            if (opt.tag == JS_TAG_OBJECT) {
                * = JS_SetPropertyStr(ctx, opt, "selected", jsBool(j == target_idx));
            }
            JS_FreeValue(ctx, opt);
        }
    }
    return jsUndefined();
}

@c fn qjs_element_get_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return extCallGlobal1(ctx, "makeValidityState", this_val);
}

@c fn qjs_element_get_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return extCallGlobal1(ctx, "computeWillValidate", this_val);
}

@c fn qjs_element_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const wv = JS_GetPropertyStr(ctx, this_val, "willValidate");
    const is_wv = extIsTruthy(ctx, wv);
    JS_FreeValue(ctx, wv);
    if (!is_wv) return jsBool(true);

    const val_obj = JS_GetPropertyStr(ctx, this_val, "validity");
    defer JS_FreeValue(ctx, val_obj);
    if (val_obj.tag == JS_TAG_OBJECT) {
        const valid_v = JS_GetPropertyStr(ctx, val_obj, "valid");
        const is_valid = extIsTruthy(ctx, valid_v);
        JS_FreeValue(ctx, valid_v);
        if (!is_valid) {
            const global = JS_GetGlobalObject(ctx);
            const ev_ctor = JS_GetPropertyStr(ctx, global, "Event");
            JS_FreeValue(ctx, global);
            defer JS_FreeValue(ctx, ev_ctor);
            if (JS_IsFunction(ctx, ev_ctor)) {
                const opts = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(false));
                * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(true));
                const nm = jsNewString(ctx, "invalid");
                let cargs: [2]JSValue = [nm, opts];
                const evt = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&cargs[0])) };
                JS_FreeValue(ctx, nm);
                JS_FreeValue(ctx, opts);
                if (!jsIsException(evt)) {
                    * = JS_SetPropertyStr(ctx, evt, "_isTrusted", jsBool(true));
                    const dr = extCallMethod1(ctx, this_val, "dispatchEvent", evt);
                    if (jsIsException(dr)) extClearExc(ctx);
                    JS_FreeValue(ctx, dr);
                } else {
                    extClearExc(ctx);
                }
                JS_FreeValue(ctx, evt);
            }
            return jsBool(false);
        }
    }
    return jsBool(true);
}

@c fn qjs_element_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return extCallMethod0(ctx, this_val, "checkValidity");
}

@c fn qjs_element_set_custom_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const msg = if (argc >= 1 && extIsTruthy(ctx, unsafe { argv[0] })) extToStringVal(ctx, unsafe { argv[0] }) else jsNewString(ctx, "");
    * = JS_SetPropertyStr(ctx, this_val, "_customValidityMessage", msg);
    return jsUndefined();
}

// ============================================================================
// Checkable Click Activation & dispatchEvent wrapper
// ============================================================================

fn extSetCheckedRawOn(ctx: *JSContext, st: *ElementExtState, el: JSValue, val: bool) {
    let gargs: [1]JSValue = [el];
    let cur = unsafe { JS_Call(ctx, st.obj_get_proto_of, jsUndefined(), 1, @ptrCast(&gargs[0])) };
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 64) : (depth += 1) {
        const desc = extGetPropDesc(ctx, st, cur, "checked");
        if (desc.tag == JS_TAG_OBJECT) {
            const s = JS_GetPropertyStr(ctx, desc, "set");
            if (JS_IsFunction(ctx, s)) {
                let sargs: [1]JSValue = [jsBool(val)];
                const r = unsafe { JS_Call(ctx, s, el, 1, @ptrCast(&sargs[0])) };
                if (jsIsException(r)) extClearExc(ctx);
                JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, s);
                JS_FreeValue(ctx, desc);
                JS_FreeValue(ctx, cur);
                return;
            }
            JS_FreeValue(ctx, s);
        }
        JS_FreeValue(ctx, desc);
        let nargs: [1]JSValue = [cur];
        const next = unsafe { JS_Call(ctx, st.obj_get_proto_of, jsUndefined(), 1, @ptrCast(&nargs[0])) };
        JS_FreeValue(ctx, cur);
        if (jsIsException(next)) {
            extClearExc(ctx);
            return;
        }
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    * = JS_SetPropertyStr(ctx, el, "checked", jsBool(val));
}

fn extFindCheckedRadioPeer(ctx: *JSContext, el: JSValue): JSValue {
    const nk = jsNewString(ctx, "name");
    const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
    let name_val = jsUndefined();
    if (JS_IsFunction(ctx, ga)) {
        let aargs: [1]JSValue = [nk];
        name_val = unsafe { JS_Call(ctx, ga, el, 1, @ptrCast(&aargs[0])) };
    } else {
        name_val = JS_GetPropertyStr(ctx, el, "name");
    }
    JS_FreeValue(ctx, ga);
    if (!extIsTruthy(ctx, name_val)) {
        JS_FreeValue(ctx, name_val);
        JS_FreeValue(ctx, nk);
        return jsNull();
    }
    defer JS_FreeValue(ctx, name_val);
    defer JS_FreeValue(ctx, nk);

    let nm_len: usize = 0;
    const nm_ptr = JS_ToCStringLen2(ctx, &nm_len, name_val, 0);
    if (nm_ptr == null) return jsNull();
    const nm_slice = unsafe { nm_ptr.?[0..nm_len] };
    defer JS_FreeCString(ctx, nm_ptr);

    let root = extCallMethod0(ctx, el, "getRootNode");
    if (jsIsUndefined(root)) {
        JS_FreeValue(ctx, root);
        root = extGetDoc(ctx, el);
    }
    defer JS_FreeValue(ctx, root);
    if (root.tag != JS_TAG_OBJECT) return jsNull();

    const qsa = JS_GetPropertyStr(ctx, root, "querySelectorAll");
    if (!JS_IsFunction(ctx, qsa)) {
        JS_FreeValue(ctx, qsa);
        return jsNull();
    }
    const sel_s = jsNewString(ctx, "input[type=\"radio\"]");
    let qargs: [1]JSValue = [sel_s];
    const cands = unsafe { JS_Call(ctx, qsa, root, 1, @ptrCast(&qargs[0])) };
    JS_FreeValue(ctx, sel_s);
    JS_FreeValue(ctx, qsa);
    if (jsIsException(cands) || cands.tag != JS_TAG_OBJECT) {
        if (jsIsException(cands)) extClearExc(ctx);
        JS_FreeValue(ctx, cands);
        return jsNull();
    }
    defer JS_FreeValue(ctx, cands);

    let owner_form = JS_GetPropertyStr(ctx, el, "form");
    if (jsIsUndefined(owner_form)) {
        JS_FreeValue(ctx, owner_form);
        owner_form = jsNull();
    }
    defer JS_FreeValue(ctx, owner_form);

    const len_v = JS_GetPropertyStr(ctx, cands, "length");
    const len = extGetInt32(ctx, len_v);
    JS_FreeValue(ctx, len_v);

    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const node = JS_GetPropertyUint32(ctx, cands, @as(u32, @intCast(i)));
        if (node.tag == JS_TAG_OBJECT && !extIsSameObj(node, el)) {
            const chk = JS_GetPropertyStr(ctx, node, "checked");
            const is_chk = chk.tag == JS_TAG_BOOL && extIsTruthy(ctx, chk);
            JS_FreeValue(ctx, chk);
            if (is_chk) {
                const nga = JS_GetPropertyStr(ctx, node, "getAttribute");
                let nn = jsUndefined();
                if (JS_IsFunction(ctx, nga)) {
                    let aargs: [1]JSValue = [nk];
                    nn = unsafe { JS_Call(ctx, nga, node, 1, @ptrCast(&aargs[0])) };
                } else {
                    nn = JS_GetPropertyStr(ctx, node, "name");
                }
                JS_FreeValue(ctx, nga);
                let nn_len: usize = 0;
                const nn_ptr = if (extIsTruthy(ctx, nn)) JS_ToCStringLen2(ctx, &nn_len, nn, 0) else null;
                const name_eq = if (nn_ptr != null) std.mem.eql(u8, unsafe { nn_ptr.?[0..nn_len] }, nm_slice) else false;
                if (nn_ptr != null) JS_FreeCString(ctx, nn_ptr);
                JS_FreeValue(ctx, nn);

                if (name_eq) {
                    let nf = JS_GetPropertyStr(ctx, node, "form");
                    if (jsIsUndefined(nf)) {
                        JS_FreeValue(ctx, nf);
                        nf = jsNull();
                    }
                    const form_eq = extIsSameObj(nf, owner_form);
                    JS_FreeValue(ctx, nf);
                    if (form_eq) return node;
                }
            }
        }
        JS_FreeValue(ctx, node);
    }
    return jsNull();
}

@c fn qjs_set_checked_raw_on(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const st = getExtState(ctx) orelse return jsUndefined();
    extSetCheckedRawOn(ctx, st, unsafe { argv[0] }, extIsTruthy(ctx, unsafe { argv[1] }));
    return jsUndefined();
}

@c fn qjs_find_checked_radio_peer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    return extFindCheckedRadioPeer(ctx, unsafe { argv[0] });
}

fn extRunCheckableClickActivation(ctx: *JSContext, st: *ElementExtState, el: JSValue, ev: JSValue, dispatch_fn: JSValue, dispatch_this: JSValue): JSValue {
    * = st;
    * = el;
    * = ev;
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, dispatch_fn, dispatch_this, 0, @ptrCast(&dummy[0])) };
}

@c fn qjs_run_checkable_click_activation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const st = getExtState(ctx) orelse return jsUndefined();
    return extRunCheckableClickActivation(ctx, st, unsafe { argv[0] }, unsafe { argv[1] }, unsafe { argv[2] }, jsUndefined());
}

@c fn qjs_element_dispatch_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const st = getExtState(ctx) orelse return jsBool(true);
    const ev = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let args: [1]JSValue = [ev];
    return unsafe { JS_Call(ctx, st.base_dispatch_event, this_val, 1, @ptrCast(&args[0])) };
}

// ============================================================================
// Installer: __capsurf_register_element_ext(proto)
// ============================================================================

fn extGetDescAccessor(ctx: *JSContext, st: *ElementExtState, obj: JSValue, prop_name: [*c]const u8, acc_name: [*c]const u8): JSValue {
    const desc = extGetPropDesc(ctx, st, obj, prop_name);
    if (desc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, desc);
        return jsUndefined();
    }
    const acc = JS_GetPropertyStr(ctx, desc, acc_name);
    JS_FreeValue(ctx, desc);
    if (JS_IsFunction(ctx, acc)) return acc;
    JS_FreeValue(ctx, acc);
    return jsUndefined();
}

fn extIsPropInObj(ctx: *JSContext, obj: JSValue, prop_name: [*c]const u8): bool {
    const v = JS_GetPropertyStr(ctx, obj, prop_name);
    const present = !jsIsUndefined(v);
    JS_FreeValue(ctx, v);
    if (present) return true;
    const st = getExtState(ctx) orelse return false;
    let cur = JS_DupValue(ctx, obj);
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 32) : (depth += 1) {
        const desc = extGetPropDesc(ctx, st, cur, prop_name);
        if (desc.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, desc);
            JS_FreeValue(ctx, cur);
            return true;
        }
        JS_FreeValue(ctx, desc);
        let gargs: [1]JSValue = [cur];
        const next = unsafe { JS_Call(ctx, st.obj_get_proto_of, jsUndefined(), 1, @ptrCast(&gargs[0])) };
        JS_FreeValue(ctx, cur);
        if (jsIsException(next)) {
            extClearExc(ctx);
            return false;
        }
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

@c fn qjs_element_brand_wrap_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, data: [*]JSValue!): JSValue {
    * = magic;
    if (!extRequireElementBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const orig_fn = unsafe { data[0] };
    if (!JS_IsFunction(ctx, orig_fn)) return jsUndefined();
    return unsafe { JS_Call(ctx, orig_fn, this_val, argc, argv) };
}

fn extWrapMethodWithBrand(ctx: *JSContext, proto: JSValue, name: [*:0]const u8, length: i32) {
    const orig_fn = JS_GetPropertyStr(ctx, proto, name);
    if (!JS_IsFunction(ctx, orig_fn)) {
        JS_FreeValue(ctx, orig_fn);
        return;
    }
    let fdata: [1]JSValue = [orig_fn];
    const wrapped = unsafe { JS_NewCFunctionData2(ctx, qjs_element_brand_wrap_cb, name, length, 0, 1, @ptrCast(&fdata[0])) };
    JS_FreeValue(ctx, orig_fn);
    * = JS_DefinePropertyValueStr(ctx, proto, name, wrapped, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE | JS_PROP_ENUMERABLE);
}

@c fn qjs_install_element_extensions(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let proto = if (argc >= 1 && unsafe { argv[0].tag } == JS_TAG_OBJECT) JS_DupValue(ctx, unsafe { argv[0] }) else jsUndefined();
    if (proto.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, proto);
        const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
        proto = if (el_ctor.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, el_ctor, "prototype") else jsUndefined();
        JS_FreeValue(ctx, el_ctor);
    }
    if (proto.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, proto);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, proto);

    const st = getExtState(ctx) orelse return jsUndefined();
    JS_FreeValue(ctx, st.proto);
    st.proto = JS_DupValue(ctx, proto);

    // Node.prototype inheritance & methods
    const node_ctor = JS_GetPropertyStr(ctx, global, "Node");
    const node_proto = if (node_ctor.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, node_ctor, "prototype") else jsUndefined();
    JS_FreeValue(ctx, node_ctor);
    defer JS_FreeValue(ctx, node_proto);

    if (node_proto.tag == JS_TAG_OBJECT) {
        let sargs: [2]JSValue = [proto, node_proto];
        const sr = unsafe { JS_Call(ctx, st.obj_set_proto_of, jsUndefined(), 2, @ptrCast(&sargs[0])) };
        if (jsIsException(sr)) extClearExc(ctx);
        JS_FreeValue(ctx, sr);

        * = JS_SetPropertyStr(ctx, proto, "appendChild", JS_GetPropertyStr(ctx, node_proto, "appendChild"));
        * = JS_SetPropertyStr(ctx, proto, "insertBefore", JS_GetPropertyStr(ctx, node_proto, "insertBefore"));
        * = JS_SetPropertyStr(ctx, proto, "removeChild", JS_GetPropertyStr(ctx, node_proto, "removeChild"));
        * = JS_SetPropertyStr(ctx, proto, "isSameNode", JS_GetPropertyStr(ctx, node_proto, "isSameNode"));
    }

    const nt_v = JS_GetPropertyStr(ctx, proto, "nodeType");
    if (jsIsException(nt_v)) {
        extClearExc(ctx);
    } else if (jsIsUndefined(nt_v)) {
        * = JS_DefinePropertyValueStr(ctx, proto, "nodeType", jsInt(1), JS_PROP_CONFIGURABLE);
    }
    JS_FreeValue(ctx, nt_v);

    // __capsurf_isElementDisabled & __capsurf_isElementCanBeDisabled
    const is_dis_fn = JS_GetPropertyStr(ctx, global, "__capsurf_isElementActuallyDisabled");
    if (!jsIsUndefined(is_dis_fn)) {
        * = JS_SetPropertyStr(ctx, global, "__capsurf_isElementDisabled", is_dis_fn);
    } else {
        JS_FreeValue(ctx, is_dis_fn);
    }
    webidlDefineMethod(ctx, global, "__capsurf_isElementCanBeDisabled", qjs_is_element_can_be_disabled, 1);

    // Save original descriptors before overriding
    JS_FreeValue(ctx, st.orig_tag_name_get);
    st.orig_tag_name_get = extGetDescAccessor(ctx, st, proto, "tagName", "get");
    JS_FreeValue(ctx, st.internal_get_attribute);
    st.internal_get_attribute = JS_GetPropertyStr(ctx, proto, "getAttribute");

    extDefineGetter(ctx, proto, "tagName", qjs_element_get_tag_name, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "nodeName", qjs_element_get_node_name, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "localName", qjs_element_get_local_name, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "prefix", qjs_element_get_prefix, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "namespaceURI", qjs_element_get_namespace_uri, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "customElementRegistry", qjs_element_get_custom_element_registry, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    extDefineGetterSetter(ctx, proto, "data", qjs_element_get_data, qjs_element_set_data, JS_PROP_CONFIGURABLE);

    if (node_proto.tag == JS_TAG_OBJECT) {
        const lnu = JS_GetPropertyStr(ctx, proto, "lookupNamespaceURI");
        if (!extIsTruthy(ctx, lnu)) {
            * = JS_SetPropertyStr(ctx, proto, "lookupNamespaceURI", JS_GetPropertyStr(ctx, node_proto, "lookupNamespaceURI"));
        }
        JS_FreeValue(ctx, lnu);
    }

    const app_v = JS_GetPropertyStr(ctx, proto, "append");
    if (!extIsTruthy(ctx, app_v)) webidlDefineMethod(ctx, proto, "append", qjs_element_append, 0);
    JS_FreeValue(ctx, app_v);

    const prep_v = JS_GetPropertyStr(ctx, proto, "prepend");
    if (!extIsTruthy(ctx, prep_v)) webidlDefineMethod(ctx, proto, "prepend", qjs_element_prepend, 0);
    JS_FreeValue(ctx, prep_v);

    const rep_v = JS_GetPropertyStr(ctx, proto, "replaceChildren");
    if (!extIsTruthy(ctx, rep_v)) webidlDefineMethod(ctx, proto, "replaceChildren", qjs_element_replace_children, 0);
    JS_FreeValue(ctx, rep_v);

    webidlDefineMethod(ctx, proto, "remove", qjs_element_remove, 0);
    const pseudo_v = JS_GetPropertyStr(ctx, proto, "pseudo");
    if (!extIsTruthy(ctx, pseudo_v)) webidlDefineMethod(ctx, proto, "pseudo", qjs_element_pseudo, 1);
    JS_FreeValue(ctx, pseudo_v);

    extDefineGetter(ctx, proto, "children", qjs_element_get_children, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "firstElementChild", qjs_element_get_first_element_child, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "lastElementChild", qjs_element_get_last_element_child, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "childElementCount", qjs_element_get_child_element_count, JS_PROP_CONFIGURABLE);

    JS_FreeValue(ctx, st.orig_prev_sib_get);
    st.orig_prev_sib_get = extGetDescAccessor(ctx, st, proto, "previousSibling", "get");
    JS_FreeValue(ctx, st.node_prev_sib_get);
    st.node_prev_sib_get = if (node_proto.tag == JS_TAG_OBJECT) extGetDescAccessor(ctx, st, node_proto, "previousSibling", "get") else jsUndefined();
    if (JS_IsFunction(ctx, st.node_prev_sib_get)) {
        extDefineGetter(ctx, proto, "previousSibling", qjs_element_get_prev_sibling, JS_PROP_CONFIGURABLE);
    }

    JS_FreeValue(ctx, st.orig_next_sib_get);
    st.orig_next_sib_get = extGetDescAccessor(ctx, st, proto, "nextSibling", "get");
    JS_FreeValue(ctx, st.node_next_sib_get);
    st.node_next_sib_get = if (node_proto.tag == JS_TAG_OBJECT) extGetDescAccessor(ctx, st, node_proto, "nextSibling", "get") else jsUndefined();
    if (JS_IsFunction(ctx, st.node_next_sib_get)) {
        extDefineGetter(ctx, proto, "nextSibling", qjs_element_get_next_sibling, JS_PROP_CONFIGURABLE);
    }

    extDefineGetter(ctx, proto, "previousElementSibling", qjs_element_get_prev_element_sibling, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "nextElementSibling", qjs_element_get_next_element_sibling, JS_PROP_CONFIGURABLE);

    extDefineGetterSetter(ctx, proto, "classList", qjs_element_get_class_list, qjs_element_set_class_list, JS_PROP_CONFIGURABLE);
    extDefineGetterSetter(ctx, proto, "part", qjs_element_get_part, qjs_element_set_part, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    extDefineGetterSetter(ctx, proto, "relList", qjs_element_get_rel_list, qjs_element_set_rel_list, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);

    // WeakMap-backed _attrs, _attrList, _displayNone
    {
        const props: [3][]const u8 = [
            "_attrs",
            "_attrList",
            "_displayNone",
        ];
        const wms: [3]JSValue = [st.element_attrs_wm, st.element_attr_list_wm, st.element_display_none_wm];
        let idx: usize = 0;
        while (idx < 3) : (idx += 1) {
            let fdata: [1]JSValue = [wms[idx]];
            const atom = JS_NewAtom(ctx, props[idx].ptr);
            const g = unsafe { JS_NewCFunctionData2(ctx, qjs_element_wm_slot_get, props[idx].ptr, 0, 0, 1, @ptrCast(&fdata[0])) };
            const s = unsafe { JS_NewCFunctionData2(ctx, qjs_element_wm_slot_set, props[idx].ptr, 1, 0, 1, @ptrCast(&fdata[0])) };
            * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE);
            JS_FreeAtom(ctx, atom);
        }
    }

    extDefineGetterSetter(ctx, proto, "style", qjs_element_get_style, qjs_element_set_style, JS_PROP_CONFIGURABLE);
    * = JS_SetPropertyStr(ctx, proto, "_syncAttrs", JS_NewCFunction2(ctx, qjs_element_sync_attrs, "_syncAttrs", 0, JS_CFUNC_generic, 0));

    const zoom_desc = extGetPropDesc(ctx, st, proto, "currentCSSZoom");
    if (jsIsUndefined(zoom_desc)) {
        extDefineGetter(ctx, proto, "currentCSSZoom", qjs_element_get_current_css_zoom, JS_PROP_CONFIGURABLE);
    }
    JS_FreeValue(ctx, zoom_desc);

    extDefineGetter(ctx, proto, "attributes", qjs_element_get_attributes, JS_PROP_CONFIGURABLE);

    // Call __capsurf_patchElementCore(proto)
    const pec = JS_GetPropertyStr(ctx, global, "__capsurf_patchElementCore");
    if (JS_IsFunction(ctx, pec)) {
        let pargs: [1]JSValue = [proto];
        const pr = unsafe { JS_Call(ctx, pec, global, 1, @ptrCast(&pargs[0])) };
        if (jsIsException(pr)) extClearExc(ctx);
        JS_FreeValue(ctx, pr);
    }
    JS_FreeValue(ctx, pec);

    // Wrap element_core getAttribute so reading getAttribute("aria-*") does not clear _ariaExplicitMap.
    JS_FreeValue(ctx, st.orig_core_get_attribute);
    st.orig_core_get_attribute = JS_GetPropertyStr(ctx, proto, "getAttribute");
    if (JS_IsFunction(ctx, st.orig_core_get_attribute)) {
        webidlDefineMethod(ctx, proto, "getAttribute", qjs_element_ext_get_attribute, 1);
    }

    // Wrap id
    JS_FreeValue(ctx, st.orig_id_get);
    JS_FreeValue(ctx, st.orig_id_set);
    st.orig_id_get = extGetDescAccessor(ctx, st, proto, "id", "get");
    st.orig_id_set = extGetDescAccessor(ctx, st, proto, "id", "set");
    if (JS_IsFunction(ctx, st.orig_id_set)) {
        extDefineGetterSetter(ctx, proto, "id", qjs_element_get_id, qjs_element_set_id, JS_PROP_CONFIGURABLE);
    }

    // Pointer capture methods
    const spc = JS_GetPropertyStr(ctx, proto, "setPointerCapture");
    if (!extIsTruthy(ctx, spc)) webidlDefineMethod(ctx, proto, "setPointerCapture", qjs_element_set_pointer_capture, 1);
    JS_FreeValue(ctx, spc);

    const rpc = JS_GetPropertyStr(ctx, proto, "releasePointerCapture");
    if (!extIsTruthy(ctx, rpc)) webidlDefineMethod(ctx, proto, "releasePointerCapture", qjs_element_release_pointer_capture, 1);
    JS_FreeValue(ctx, rpc);

    const hpc = JS_GetPropertyStr(ctx, proto, "hasPointerCapture");
    if (!extIsTruthy(ctx, hpc)) webidlDefineMethod(ctx, proto, "hasPointerCapture", qjs_element_has_pointer_capture, 1);
    JS_FreeValue(ctx, hpc);

    // Wrap className
    JS_FreeValue(ctx, st.orig_cls_get);
    JS_FreeValue(ctx, st.orig_cls_set);
    st.orig_cls_get = extGetDescAccessor(ctx, st, proto, "className", "get");
    st.orig_cls_set = extGetDescAccessor(ctx, st, proto, "className", "set");
    extDefineGetterSetter(ctx, proto, "className", qjs_element_get_class_name, qjs_element_set_class_name, JS_PROP_CONFIGURABLE);

    const dir_desc = extGetPropDesc(ctx, st, proto, "dir");
    if (jsIsUndefined(dir_desc)) {
        extDefineGetterSetter(ctx, proto, "dir", qjs_element_get_dir, qjs_element_set_dir, JS_PROP_CONFIGURABLE);
    }
    JS_FreeValue(ctx, dir_desc);

    // Wrap firstChild / lastChild
    JS_FreeValue(ctx, st.orig_first_child_get);
    st.orig_first_child_get = extGetDescAccessor(ctx, st, proto, "firstChild", "get");
    if (!JS_IsFunction(ctx, st.orig_first_child_get) && node_proto.tag == JS_TAG_OBJECT) {
        st.orig_first_child_get = extGetDescAccessor(ctx, st, node_proto, "firstChild", "get");
    }
    if (JS_IsFunction(ctx, st.orig_first_child_get)) {
        extDefineGetter(ctx, proto, "firstChild", qjs_element_get_first_child, JS_PROP_CONFIGURABLE);
    }

    JS_FreeValue(ctx, st.orig_last_child_get);
    st.orig_last_child_get = extGetDescAccessor(ctx, st, proto, "lastChild", "get");
    if (!JS_IsFunction(ctx, st.orig_last_child_get) && node_proto.tag == JS_TAG_OBJECT) {
        st.orig_last_child_get = extGetDescAccessor(ctx, st, node_proto, "lastChild", "get");
    }
    if (JS_IsFunction(ctx, st.orig_last_child_get)) {
        extDefineGetter(ctx, proto, "lastChild", qjs_element_get_last_child, JS_PROP_CONFIGURABLE);
    }

    // matches, webkitMatchesSelector, closest
    JS_FreeValue(ctx, st.orig_matches);
    st.orig_matches = JS_GetPropertyStr(ctx, proto, "matches");
    webidlDefineMethod(ctx, proto, "matches", qjs_element_matches, 1);
    webidlDefineMethod(ctx, proto, "webkitMatchesSelector", qjs_element_webkit_matches_selector, 1);
    webidlDefineMethod(ctx, proto, "closest", qjs_element_closest, 1);

    // role
    if (!extIsPropInObj(ctx, proto, "role")) {
        extDefineGetterSetter(ctx, proto, "role", qjs_element_get_role, qjs_element_set_role, JS_PROP_CONFIGURABLE);
    }

    // ARIA_STRING_PROPS
    {
        const aria_props: [44][2][]const u8 = [
            ["ariaActiveDescendant", "aria-activedescendant"],
            ["ariaAtomic", "aria-atomic"],
            ["ariaAutoComplete", "aria-autocomplete"],
            ["ariaBrailleLabel", "aria-braillelabel"],
            ["ariaBrailleRoleDescription", "aria-brailleroledescription"],
            ["ariaBusy", "aria-busy"],
            ["ariaChecked", "aria-checked"],
            ["ariaColCount", "aria-colcount"],
            ["ariaColIndex", "aria-colindex"],
            ["ariaColIndexText", "aria-colindextext"],
            ["ariaColSpan", "aria-colspan"],
            ["ariaCurrent", "aria-current"],
            ["ariaDescription", "aria-description"],
            ["ariaDisabled", "aria-disabled"],
            ["ariaExpanded", "aria-expanded"],
            ["ariaHasPopup", "aria-haspopup"],
            ["ariaHidden", "aria-hidden"],
            ["ariaInvalid", "aria-invalid"],
            ["ariaKeyShortcuts", "aria-keyshortcuts"],
            ["ariaLabel", "aria-label"],
            ["ariaLevel", "aria-level"],
            ["ariaLive", "aria-live"],
            ["ariaModal", "aria-modal"],
            ["ariaMultiLine", "aria-multiline"],
            ["ariaMultiSelectable", "aria-multiselectable"],
            ["ariaOrientation", "aria-orientation"],
            ["ariaPlaceholder", "aria-placeholder"],
            ["ariaPosInSet", "aria-posinset"],
            ["ariaPressed", "aria-pressed"],
            ["ariaReadOnly", "aria-readonly"],
            ["ariaRelevant", "aria-relevant"],
            ["ariaRequired", "aria-required"],
            ["ariaRoleDescription", "aria-roledescription"],
            ["ariaRowCount", "aria-rowcount"],
            ["ariaRowIndex", "aria-rowindex"],
            ["ariaRowIndexText", "aria-rowindextext"],
            ["ariaRowSpan", "aria-rowspan"],
            ["ariaSelected", "aria-selected"],
            ["ariaSetSize", "aria-setsize"],
            ["ariaSort", "aria-sort"],
            ["ariaValueMax", "aria-valuemax"],
            ["ariaValueMin", "aria-valuemin"],
            ["ariaValueNow", "aria-valuenow"],
            ["ariaValueText", "aria-valuetext"],
        ];
        for (pair of aria_props) {
            if (!extIsPropInObj(ctx, proto, pair[0].ptr)) {
                const attr_js = jsNewString(ctx, pair[1]);
                let fdata: [1]JSValue = [attr_js];
                const atom = JS_NewAtom(ctx, pair[0].ptr);
                const g = unsafe { JS_NewCFunctionData2(ctx, qjs_aria_str_get, pair[0].ptr, 0, 0, 1, @ptrCast(&fdata[0])) };
                const s = unsafe { JS_NewCFunctionData2(ctx, qjs_aria_str_set, pair[0].ptr, 1, 0, 1, @ptrCast(&fdata[0])) };
                * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE);
                JS_FreeAtom(ctx, atom);
                JS_FreeValue(ctx, attr_js);
            }
        }
    }

    if (!extIsPropInObj(ctx, proto, "ariaActiveDescendantElement")) {
        extDefineGetterSetter(ctx, proto, "ariaActiveDescendantElement", qjs_aria_active_descendant_el_get, qjs_aria_active_descendant_el_set, JS_PROP_CONFIGURABLE);
    }

    // ARIA_ELEMENTS_PROPS
    {
        const aria_el_props: [7][2][]const u8 = [
            ["ariaControlsElements", "aria-controls"],
            ["ariaDescribedByElements", "aria-describedby"],
            ["ariaDetailsElements", "aria-details"],
            ["ariaErrorMessageElements", "aria-errormessage"],
            ["ariaFlowToElements", "aria-flowto"],
            ["ariaLabelledByElements", "aria-labelledby"],
            ["ariaOwnsElements", "aria-owns"],
        ];
        for (pair of aria_el_props) {
            if (!extIsPropInObj(ctx, proto, pair[0].ptr)) {
                const prop_js = jsNewString(ctx, pair[0]);
                const attr_js = jsNewString(ctx, pair[1]);
                let fdata: [2]JSValue = [prop_js, attr_js];
                const atom = JS_NewAtom(ctx, pair[0].ptr);
                const g = unsafe { JS_NewCFunctionData2(ctx, qjs_aria_elements_get, pair[0].ptr, 0, 0, 2, @ptrCast(&fdata[0])) };
                const s = unsafe { JS_NewCFunctionData2(ctx, qjs_aria_elements_set, pair[0].ptr, 1, 0, 2, @ptrCast(&fdata[0])) };
                * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE);
                JS_FreeAtom(ctx, atom);
                JS_FreeValue(ctx, prop_js);
                JS_FreeValue(ctx, attr_js);
            }
        }
    }

    // Scroll & Box Geometry
    extDefineGetterSetter(ctx, proto, "scrollTop", qjs_element_get_scroll_top, qjs_element_set_scroll_top, JS_PROP_CONFIGURABLE);
    extDefineGetterSetter(ctx, proto, "scrollLeft", qjs_element_get_scroll_left, qjs_element_set_scroll_left, JS_PROP_CONFIGURABLE);

    JS_FreeValue(ctx, st.orig_get_bounding_client_rect);
    st.orig_get_bounding_client_rect = JS_GetPropertyStr(ctx, proto, "getBoundingClientRect");
    webidlDefineMethod(ctx, proto, "getBoundingClientRect", qjs_element_get_bounding_client_rect, 0);
    // If observer_impl exported __capsurf_obs_gbr_fn, wrap qjs_element_get_bounding_client_rect
    // as the outermost Layer 3 (SVG viewBox/transform, sub-doc layout & fixed scroll compensation).
    const obs_gbr_fn = JS_GetPropertyStr(ctx, global, "__capsurf_obs_gbr_fn");
    if (!jsIsException(obs_gbr_fn) && JS_IsFunction(ctx, obs_gbr_fn)) {
        const ext_gbr_fn = JS_GetPropertyStr(ctx, proto, "getBoundingClientRect");
        if (!jsIsException(ext_gbr_fn) && JS_IsFunction(ctx, ext_gbr_fn)) {
            * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_orig_el_gbr", ext_gbr_fn, 0);
            * = JS_DefinePropertyValueStr(ctx, proto, "getBoundingClientRect", obs_gbr_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE | JS_PROP_ENUMERABLE);
        } else {
            if (jsIsException(ext_gbr_fn)) extClearExc(ctx) else JS_FreeValue(ctx, ext_gbr_fn);
            JS_FreeValue(ctx, obs_gbr_fn);
        }
    } else {
        if (jsIsException(obs_gbr_fn)) extClearExc(ctx) else JS_FreeValue(ctx, obs_gbr_fn);
    }

    JS_FreeValue(ctx, st.orig_scroll_height_get);
    st.orig_scroll_height_get = extGetDescAccessor(ctx, st, proto, "scrollHeight", "get");
    extDefineGetter(ctx, proto, "scrollHeight", qjs_element_get_scroll_height, JS_PROP_CONFIGURABLE);

    JS_FreeValue(ctx, st.orig_scroll_width_get);
    st.orig_scroll_width_get = extGetDescAccessor(ctx, st, proto, "scrollWidth", "get");
    extDefineGetter(ctx, proto, "scrollWidth", qjs_element_get_scroll_width, JS_PROP_CONFIGURABLE);

    JS_FreeValue(ctx, st.orig_client_width_get);
    st.orig_client_width_get = extGetDescAccessor(ctx, st, proto, "clientWidth", "get");
    if (JS_IsFunction(ctx, st.orig_client_width_get)) {
        extDefineGetter(ctx, proto, "clientWidth", qjs_element_get_client_width, JS_PROP_CONFIGURABLE);
    }

    JS_FreeValue(ctx, st.orig_client_left_get);
    st.orig_client_left_get = extGetDescAccessor(ctx, st, proto, "clientLeft", "get");
    if (JS_IsFunction(ctx, st.orig_client_left_get)) {
        extDefineGetter(ctx, proto, "clientLeft", qjs_element_get_client_left, JS_PROP_CONFIGURABLE);
    }

    const gh_v = JS_GetPropertyStr(ctx, proto, "getHTML");
    if (!extIsTruthy(ctx, gh_v)) webidlDefineMethod(ctx, proto, "getHTML", qjs_element_get_html, 0);
    JS_FreeValue(ctx, gh_v);

    const shu_v = JS_GetPropertyStr(ctx, proto, "setHTMLUnsafe");
    if (!extIsTruthy(ctx, shu_v)) webidlDefineMethod(ctx, proto, "setHTMLUnsafe", qjs_element_set_html_unsafe, 1);
    JS_FreeValue(ctx, shu_v);

    extDefineGetterSetter(ctx, proto, "slot", qjs_element_get_slot, qjs_element_set_slot, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    extDefineGetterSetter(ctx, proto, "name", qjs_element_get_name, qjs_element_set_name, JS_PROP_CONFIGURABLE);
    extDefineGetterSetter(ctx, proto, "type", qjs_element_get_type, qjs_element_set_type, JS_PROP_CONFIGURABLE);
    extDefineGetterSetter(ctx, proto, "defaultValue", qjs_element_get_default_value, qjs_element_set_default_value, JS_PROP_CONFIGURABLE);
    extDefineGetterSetter(ctx, proto, "checked", qjs_element_get_checked, qjs_element_set_checked, JS_PROP_CONFIGURABLE);
    extDefineGetterSetter(ctx, proto, "selected", qjs_element_get_selected, qjs_element_set_selected, JS_PROP_CONFIGURABLE);
    extDefineGetterSetter(ctx, proto, "disabled", qjs_element_get_disabled, qjs_element_set_disabled, JS_PROP_CONFIGURABLE);
    extDefineGetterSetter(ctx, proto, "placeholder", qjs_element_get_placeholder, qjs_element_set_placeholder, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "options", qjs_element_get_options, JS_PROP_CONFIGURABLE);
    extDefineGetterSetter(ctx, proto, "selectedIndex", qjs_element_get_selected_index, qjs_element_set_selected_index, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "validity", qjs_element_get_validity, JS_PROP_CONFIGURABLE);
    extDefineGetter(ctx, proto, "willValidate", qjs_element_get_will_validate, JS_PROP_CONFIGURABLE);

    webidlDefineMethod(ctx, proto, "checkValidity", qjs_element_check_validity, 0);
    webidlDefineMethod(ctx, proto, "reportValidity", qjs_element_report_validity, 0);
    webidlDefineMethod(ctx, proto, "setCustomValidity", qjs_element_set_custom_validity, 1);

    // Checkable click activation helpers & dispatchEvent wrapper
    webidlDefineMethod(ctx, global, "__capsurf_setCheckedRawOn", qjs_set_checked_raw_on, 2);
    webidlDefineMethod(ctx, global, "__capsurf_findCheckedRadioPeer", qjs_find_checked_radio_peer, 1);
    webidlDefineMethod(ctx, global, "__capsurf_runCheckableClickActivation", qjs_run_checkable_click_activation, 3);

    const et_ctor = JS_GetPropertyStr(ctx, global, "EventTarget");
    const et_proto = if (et_ctor.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, et_ctor, "prototype") else jsUndefined();
    JS_FreeValue(ctx, et_ctor);
    const base_de = if (et_proto.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, et_proto, "dispatchEvent") else jsUndefined();
    JS_FreeValue(ctx, et_proto);
    if (JS_IsFunction(ctx, base_de)) {
        JS_FreeValue(ctx, st.base_dispatch_event);
        st.base_dispatch_event = base_de;
        webidlDefineMethod(ctx, proto, "dispatchEvent", qjs_element_dispatch_event, 1);
    } else {
        JS_FreeValue(ctx, base_de);
    }

    const svg_gfx_ctor = JS_GetPropertyStr(ctx, global, "SVGGraphicsElement");
    if (JS_IsFunction(ctx, svg_gfx_ctor) || svg_gfx_ctor.tag == JS_TAG_OBJECT) {
        const svg_gfx_proto = JS_GetPropertyStr(ctx, svg_gfx_ctor, "prototype");
        if (svg_gfx_proto.tag == JS_TAG_OBJECT) {
            webidlDefineMethod(ctx, svg_gfx_proto, "getBBox", qjs_svg_get_bbox, 0);
        }
        JS_FreeValue(ctx, svg_gfx_proto);
    }
    JS_FreeValue(ctx, svg_gfx_ctor);

    extWrapMethodWithBrand(ctx, proto, "hasAttributes", 0);
    extWrapMethodWithBrand(ctx, proto, "getAttributeNames", 0);
    extWrapMethodWithBrand(ctx, proto, "getAttributeNS", 2);
    extWrapMethodWithBrand(ctx, proto, "setAttribute", 2);
    extWrapMethodWithBrand(ctx, proto, "setAttributeNS", 3);
    extWrapMethodWithBrand(ctx, proto, "removeAttribute", 1);
    extWrapMethodWithBrand(ctx, proto, "removeAttributeNS", 2);
    extWrapMethodWithBrand(ctx, proto, "toggleAttribute", 1);
    extWrapMethodWithBrand(ctx, proto, "hasAttribute", 1);
    extWrapMethodWithBrand(ctx, proto, "hasAttributeNS", 2);
    extWrapMethodWithBrand(ctx, proto, "getAttributeNode", 1);
    extWrapMethodWithBrand(ctx, proto, "getAttributeNodeNS", 2);
    extWrapMethodWithBrand(ctx, proto, "setAttributeNode", 1);
    extWrapMethodWithBrand(ctx, proto, "setAttributeNodeNS", 1);
    extWrapMethodWithBrand(ctx, proto, "removeAttributeNode", 1);
    extWrapMethodWithBrand(ctx, proto, "attachShadow", 1);
    extWrapMethodWithBrand(ctx, proto, "insertAdjacentElement", 2);
    extWrapMethodWithBrand(ctx, proto, "insertAdjacentText", 2);
    extWrapMethodWithBrand(ctx, proto, "insertAdjacentHTML", 2);
    extWrapMethodWithBrand(ctx, proto, "getElementsByTagName", 1);
    extWrapMethodWithBrand(ctx, proto, "getElementsByTagNameNS", 2);
    extWrapMethodWithBrand(ctx, proto, "getElementsByClassName", 1);
    extWrapMethodWithBrand(ctx, proto, "querySelector", 1);
    extWrapMethodWithBrand(ctx, proto, "querySelectorAll", 1);
    extWrapMethodWithBrand(ctx, proto, "scroll", 0);
    extWrapMethodWithBrand(ctx, proto, "scrollTo", 0);
    extWrapMethodWithBrand(ctx, proto, "scrollBy", 0);
    extWrapMethodWithBrand(ctx, proto, "scrollIntoView", 0);
    extWrapMethodWithBrand(ctx, proto, "getBoundingClientRect", 0);
    extWrapMethodWithBrand(ctx, proto, "getClientRects", 0);
    extWrapMethodWithBrand(ctx, proto, "checkVisibility", 0);
    extWrapMethodWithBrand(ctx, proto, "getAnimations", 0);
    extWrapMethodWithBrand(ctx, proto, "animate", 1);

    // Element.prototype[Symbol.unscopables] (ChildNode + ParentNode + Slottable mixins)
    {
        const sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
        const unsc_sym = JS_GetPropertyStr(ctx, sym_ctor, "unscopables");
        if (!jsIsUndefined(unsc_sym) && !jsIsNull(unsc_sym)) {
            const unsc_atom = JS_ValueToAtom(ctx, unsc_sym);
            const unsc_obj = JS_NewObject(ctx);
            * = JS_SetPrototype(ctx, unsc_obj, jsNull());
            * = JS_SetPropertyStr(ctx, unsc_obj, "before", jsBool(true));
            * = JS_SetPropertyStr(ctx, unsc_obj, "after", jsBool(true));
            * = JS_SetPropertyStr(ctx, unsc_obj, "replaceWith", jsBool(true));
            * = JS_SetPropertyStr(ctx, unsc_obj, "remove", jsBool(true));
            * = JS_SetPropertyStr(ctx, unsc_obj, "prepend", jsBool(true));
            * = JS_SetPropertyStr(ctx, unsc_obj, "append", jsBool(true));
            * = JS_SetPropertyStr(ctx, unsc_obj, "replaceChildren", jsBool(true));
            * = JS_SetPropertyStr(ctx, unsc_obj, "slot", jsBool(true));
            * = JS_DefinePropertyValue(ctx, proto, unsc_atom, unsc_obj, JS_PROP_CONFIGURABLE);
            JS_FreeAtom(ctx, unsc_atom);
        }
        JS_FreeValue(ctx, unsc_sym);
        JS_FreeValue(ctx, sym_ctor);
    }

    return jsUndefined();
}

// ============================================================================
// Registration
// ============================================================================

pub fn registerElementExt(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    if (g_ext_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_ext_state_class_id);
    }
    const def = JSClassDef{
        class_name: "__CapsurfElementExtState",
        finalizer: qjs_ext_state_finalizer,
        gc_mark: qjs_ext_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_ext_state_class_id, &def);

    const wm_ctor = JS_GetPropertyStr(ctx, global, "WeakMap");
    const wm_proto = JS_GetPropertyStr(ctx, wm_ctor, "prototype");
    const ws_ctor = JS_GetPropertyStr(ctx, global, "WeakSet");
    const ws_proto = JS_GetPropertyStr(ctx, ws_ctor, "prototype");
    const map_ctor = JS_GetPropertyStr(ctx, global, "Map");
    const map_proto = JS_GetPropertyStr(ctx, map_ctor, "prototype");
    const set_ctor = JS_GetPropertyStr(ctx, global, "Set");
    const set_proto = JS_GetPropertyStr(ctx, set_ctor, "prototype");
    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    const sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
    const arr_ctor = JS_GetPropertyStr(ctx, global, "Array");
    const arr_proto = JS_GetPropertyStr(ctx, arr_ctor, "prototype");

    let dummy: [1]JSValue = [jsUndefined()];
    const alloc = std.heap.c_allocator;
    // QuickJS opaque state freed in qjs_ext_state_finalizer.
    if (st := unsafe { alloc.create(ElementExtState) } catch null) {
        st.* = ElementExtState{
            proto: jsUndefined(),
            orig_tag_name_get: jsUndefined(),
            internal_get_attribute: jsUndefined(),
            orig_core_get_attribute: jsUndefined(),
            orig_prev_sib_get: jsUndefined(),
            node_prev_sib_get: jsUndefined(),
            orig_next_sib_get: jsUndefined(),
            node_next_sib_get: jsUndefined(),
            orig_first_child_get: jsUndefined(),
            orig_last_child_get: jsUndefined(),
            orig_id_get: jsUndefined(),
            orig_id_set: jsUndefined(),
            orig_cls_get: jsUndefined(),
            orig_cls_set: jsUndefined(),
            orig_matches: jsUndefined(),
            orig_get_bounding_client_rect: jsUndefined(),
            orig_scroll_height_get: jsUndefined(),
            orig_scroll_width_get: jsUndefined(),
            orig_client_width_get: jsUndefined(),
            orig_client_left_get: jsUndefined(),
            base_dispatch_event: jsUndefined(),

            element_attrs_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            element_attr_list_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            element_display_none_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            pointer_captures_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            style_proxy_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            active_checkable_clicks_ws: if (JS_IsFunction(ctx, ws_ctor)) unsafe { JS_CallConstructor(ctx, ws_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),

            wm_get: JS_GetPropertyStr(ctx, wm_proto, "get"),
            wm_set: JS_GetPropertyStr(ctx, wm_proto, "set"),
            ws_has: JS_GetPropertyStr(ctx, ws_proto, "has"),
            ws_add: JS_GetPropertyStr(ctx, ws_proto, "add"),
            ws_delete: JS_GetPropertyStr(ctx, ws_proto, "delete"),
            map_ctor: JS_DupValue(ctx, map_ctor),
            map_get: JS_GetPropertyStr(ctx, map_proto, "get"),
            map_set: JS_GetPropertyStr(ctx, map_proto, "set"),
            map_has: JS_GetPropertyStr(ctx, map_proto, "has"),
            map_delete: JS_GetPropertyStr(ctx, map_proto, "delete"),
            set_ctor: JS_DupValue(ctx, set_ctor),
            set_has: JS_GetPropertyStr(ctx, set_proto, "has"),
            set_add: JS_GetPropertyStr(ctx, set_proto, "add"),
            set_delete: JS_GetPropertyStr(ctx, set_proto, "delete"),

            obj_get_own_prop_desc: JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor"),
            obj_define_prop: JS_GetPropertyStr(ctx, obj_ctor, "defineProperty"),
            obj_get_proto_of: JS_GetPropertyStr(ctx, obj_ctor, "getPrototypeOf"),
            obj_set_proto_of: JS_GetPropertyStr(ctx, obj_ctor, "setPrototypeOf"),
            obj_create: JS_GetPropertyStr(ctx, obj_ctor, "create"),
            obj_has_own: JS_GetPropertyStr(ctx, obj_ctor, "hasOwn"),
            obj_freeze: JS_GetPropertyStr(ctx, obj_ctor, "freeze"),
            sym_iterator: JS_GetPropertyStr(ctx, sym_ctor, "iterator"),
            aria_elem_cache_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            array_from: JS_GetPropertyStr(ctx, arr_ctor, "from"),
            array_splice: JS_GetPropertyStr(ctx, arr_proto, "splice"),

            atom_namespace_uri: JS_NewAtom(ctx, "_namespaceURI"),
            atom_owner_document: JS_NewAtom(ctx, "ownerDocument"),
            atom_content_type: JS_NewAtom(ctx, "contentType"),
            atom_parent_element: JS_NewAtom(ctx, "parentElement"),
            atom_parent_node: JS_NewAtom(ctx, "parentNode"),
            atom_qname: JS_NewAtom(ctx, "_qname"),
            atom_local_name_override: JS_NewAtom(ctx, "_localNameOverride"),
            atom_tag_name_override: JS_NewAtom(ctx, "_tagNameOverride"),
            atom_prefix: JS_NewAtom(ctx, "_prefix"),
            atom_tag_name: JS_NewAtom(ctx, "tagName"),
        };
        const holder = JS_NewObjectClass(ctx, g_ext_state_class_id);
        * = unsafe { JS_SetOpaque(holder, @ptrCast(st)) };
        * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_element_ext_state", holder, JS_PROP_CONFIGURABLE);
    }

    JS_FreeValue(ctx, arr_proto);
    JS_FreeValue(ctx, arr_ctor);
    JS_FreeValue(ctx, sym_ctor);
    JS_FreeValue(ctx, obj_ctor);
    JS_FreeValue(ctx, set_proto);
    JS_FreeValue(ctx, set_ctor);
    JS_FreeValue(ctx, map_proto);
    JS_FreeValue(ctx, map_ctor);
    JS_FreeValue(ctx, ws_proto);
    JS_FreeValue(ctx, ws_ctor);
    JS_FreeValue(ctx, wm_proto);
    JS_FreeValue(ctx, wm_ctor);

    webidlDefineMethod(ctx, global, "__capsurf_register_element_ext", qjs_install_element_extensions, 1);
}
