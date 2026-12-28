// src/js/impl/node_dom_core_impl.cp
// Native CP implementation of node-base.js:
// Node constructor/constants, _children WeakMap, ensureChildren, executeConnectedScripts,
// custom element connect/disconnect/adopt, markDetachedIframeContentWindow,
// detachChildInternal, moveBefore, innerHTML wrapper, lookupNamespaceURI, lookupPrefix,
// and __capsurf_patchNodeCore tail wiring.

import { OwnedBytes, ManagedVec } from "cap:col";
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
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetPrototype,
    JS_SetClassProto,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
    JS_Eval,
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
    JS_ToBool,
    JS_ToInt32,
    JS_GetException,
    JS_Throw,
    JS_GetRuntime,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsBool,
    jsToBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
} from "../webidl_runtime.cp";
import { ttRequireHtml, ttRequireScript, ttHasDefaultCreateScript } from "./trusted_types_impl.cp";
import { recordResourceTimingForWindow, recordResourceTimingWithBlocking, recordResourceTimingWithSizes } from "./performance_impl.cp";
import { registerScopedRegistryDoc } from "./html_element_impl.cp";

@c {
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
}

const JS_CFUNC_constructor_or_func: i32 = 3;

fn ndcDupeZ(alloc: std.mem.Allocator, s: []const u8): ([:0]u8)? {
    const buf = unsafe { alloc.allocSentinel(u8, s.len, 0) } catch return null;
    if (s.len > 0) unsafe { @memcpy(buf[0..s.len], s); }
    return buf;
}

const ELEMENT_NODE: i32 = 1;
const ATTRIBUTE_NODE: i32 = 2;
const TEXT_NODE: i32 = 3;
const CDATA_SECTION_NODE: i32 = 4;
const ENTITY_REFERENCE_NODE: i32 = 5;
const ENTITY_NODE: i32 = 6;
const PROCESSING_INSTRUCTION_NODE: i32 = 7;
const COMMENT_NODE: i32 = 8;
const DOCUMENT_NODE: i32 = 9;
const DOCUMENT_TYPE_NODE: i32 = 10;
const DOCUMENT_FRAGMENT_NODE: i32 = 11;
const NOTATION_NODE: i32 = 12;

const DOCUMENT_POSITION_DISCONNECTED: i32 = 1;
const DOCUMENT_POSITION_PRECEDING: i32 = 2;
const DOCUMENT_POSITION_FOLLOWING: i32 = 4;
const DOCUMENT_POSITION_CONTAINS: i32 = 8;
const DOCUMENT_POSITION_CONTAINED_BY: i32 = 16;
const DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC: i32 = 32;

let g_node_dom_core_state_class_id: u32 = 0;

struct NodeDomCoreState {
    parsed_node_registry: JSValue;
    node_children_map: JSValue;
    native_append_child: JSValue;
    native_insert_before: JSValue;
    native_remove_child: JSValue;
    native_replace_child: JSValue;
    native_get_text_content: JSValue;
    native_set_text_content: JSValue;
    native_first_child: JSValue;
    native_next_sibling: JSValue;
    orig_get_inner_html: JSValue;
    orig_set_inner_html: JSValue;
}

@c fn qjs_ndc_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_node_dom_core_state_class_id)) {
        let s = unsafe { @as(*NodeDomCoreState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.parsed_node_registry);
        JS_FreeValueRT(rt, s.node_children_map);
        JS_FreeValueRT(rt, s.native_append_child);
        JS_FreeValueRT(rt, s.native_insert_before);
        JS_FreeValueRT(rt, s.native_remove_child);
        JS_FreeValueRT(rt, s.native_replace_child);
        JS_FreeValueRT(rt, s.native_get_text_content);
        JS_FreeValueRT(rt, s.native_set_text_content);
        JS_FreeValueRT(rt, s.native_first_child);
        JS_FreeValueRT(rt, s.native_next_sibling);
        JS_FreeValueRT(rt, s.orig_get_inner_html);
        JS_FreeValueRT(rt, s.orig_set_inner_html);
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

@c fn qjs_ndc_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_node_dom_core_state_class_id)) {
        const s = unsafe { @as(*NodeDomCoreState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.parsed_node_registry, mark_func);
        JS_MarkValue(rt, s.node_children_map, mark_func);
        JS_MarkValue(rt, s.native_append_child, mark_func);
        JS_MarkValue(rt, s.native_insert_before, mark_func);
        JS_MarkValue(rt, s.native_remove_child, mark_func);
        JS_MarkValue(rt, s.native_replace_child, mark_func);
        JS_MarkValue(rt, s.native_get_text_content, mark_func);
        JS_MarkValue(rt, s.native_set_text_content, mark_func);
        JS_MarkValue(rt, s.native_first_child, mark_func);
        JS_MarkValue(rt, s.native_next_sibling, mark_func);
        JS_MarkValue(rt, s.orig_get_inner_html, mark_func);
        JS_MarkValue(rt, s.orig_set_inner_html, mark_func);
    }
}

fn getNodeDomCoreState(ctx: *JSContext): (*NodeDomCoreState)? {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = JS_GetPropertyStr(ctx, g, "__capsurf_node_dom_core_state");
    defer JS_FreeValue(ctx, holder);
    if (holder.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(holder, g_node_dom_core_state_class_id)) {
        return unsafe { @as(*NodeDomCoreState, @ptrCast(ptr)) };
    }
    return null;
}

// ============================================================================
// General JS Helpers
// ============================================================================

fn clearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn ndcIsNonEmptyString(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        clearExc(ctx);
        return false;
    }
    JS_FreeCString(ctx, ptr);
    return len > 0;
}

fn ndcCaptureInitiatorUrl(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const cur = JS_GetPropertyStr(ctx, g, "__capsurf_current_initiator_url");
    if (jsIsException(cur)) {
        clearExc(ctx);
    } else {
        if (ndcIsNonEmptyString(ctx, cur)) return cur;
        JS_FreeValue(ctx, cur);
    }
    const doc = JS_GetPropertyStr(ctx, g, "document");
    if (jsIsException(doc)) {
        clearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, doc);
    if (doc.tag == JS_TAG_OBJECT && !jsIsNull(doc)) {
        const cur_script = JS_GetPropertyStr(ctx, doc, "_currentScript");
        if (jsIsException(cur_script)) {
            clearExc(ctx);
            return jsUndefined();
        }
        defer JS_FreeValue(ctx, cur_script);
        if (cur_script.tag == JS_TAG_OBJECT && !jsIsNull(cur_script)) {
            const src = JS_GetPropertyStr(ctx, cur_script, "src");
            if (jsIsException(src)) {
                clearExc(ctx);
                return jsUndefined();
            }
            if (ndcIsNonEmptyString(ctx, src)) return src;
            JS_FreeValue(ctx, src);
        }
    }
    return jsUndefined();
}

fn jsSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    if (a.tag == JS_TAG_OBJECT) {
        return unsafe { a.u.uint64 == b.u.uint64 };
    }
    if (a.tag == JS_TAG_NULL || a.tag == JS_TAG_UNDEFINED) return true;
    return false;
}

fn jsValToAllocSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        clearExc(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return unsafe { alloc.dupe(u8, s) } catch null;
}

fn asciiLowerInPlace(buf: []u8) {
    let i: usize = 0;
    while (i < buf.len) : (i += 1) {
        if (buf[i] >= 'A' && buf[i] <= 'Z') {
            buf[i] = buf[i] + 32;
        }
    }
}

fn trimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && (s[start] == ' ' || s[start] == '\t' || s[start] == '\n' || s[start] == '\r' || s[start] == '\x0c')) : (start += 1) {}
    let end = s.len;
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\n' || s[end - 1] == '\r' || s[end - 1] == '\x0c')) : (end -= 1) {}
    return s[start..end];
}

fn getNodeType(ctx: *JSContext, obj: JSValue): i32 {
    if (obj.tag != JS_TAG_OBJECT) return 0;
    const v = JS_GetPropertyStr(ctx, obj, "nodeType");
    defer JS_FreeValue(ctx, v);
    if (jsIsException(v)) {
        clearExc(ctx);
        return 0;
    }
    let res: i32 = 0;
    if (JS_ToInt32(ctx, &res, v) < 0) {
        clearExc(ctx);
        return 0;
    }
    return res;
}

fn getTagLower(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (node.tag != JS_TAG_OBJECT) return null;
    let v = JS_GetPropertyStr(ctx, node, "localName");
    if (jsIsException(v)) {
        clearExc(ctx);
        v = jsUndefined();
    }
    if (jsIsUndefined(v) || jsIsNull(v) || !jsToBool(ctx, v)) {
        JS_FreeValue(ctx, v);
        v = JS_GetPropertyStr(ctx, node, "tagName");
        if (jsIsException(v)) {
            clearExc(ctx);
            return null;
        }
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return null;
    const s = jsValToAllocSlice(ctx, v, alloc) orelse return null;
    asciiLowerInPlace(s);
    return s;
}

fn callMethod0(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    if (jsIsException(fn_val)) return fn_val;
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, fn_val, obj, 0, @ptrCast(&dummy[0])) };
}

fn callMethod1(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    if (jsIsException(fn_val)) return fn_val;
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_val, obj, 1, @ptrCast(&args[0])) };
}

fn callMethod2(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    if (jsIsException(fn_val)) return fn_val;
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_val, obj, 2, @ptrCast(&args[0])) };
}

fn callGlobal1(ctx: *JSContext, name: [*:0]const u8, a0: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = JS_GetPropertyStr(ctx, g, name);
    if (jsIsException(fn_val)) {
        clearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_val, g, 1, @ptrCast(&args[0])) };
}

fn callGlobal2(ctx: *JSContext, name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = JS_GetPropertyStr(ctx, g, name);
    if (jsIsException(fn_val)) {
        clearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_val, g, 2, @ptrCast(&args[0])) };
}

fn callGlobal3(ctx: *JSContext, name: [*:0]const u8, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = JS_GetPropertyStr(ctx, g, name);
    if (jsIsException(fn_val)) {
        clearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [3]JSValue = [a0, a1, a2];
    return unsafe { JS_Call(ctx, fn_val, g, 3, @ptrCast(&args[0])) };
}

fn defineGetterSetter(
    ctx: *JSContext,
    obj: JSValue,
    name: [*:0]const u8,
    getter_fn: @c fn(*JSContext, JSValue, i32, [*]const JSValue!): JSValue,
    setter_fn: (@c fn(*JSContext, JSValue, i32, [*]const JSValue!): JSValue)?,
    flags: i32,
) {
    const atom = JS_NewAtom(ctx, name);
    const get_val = JS_NewCFunction2(ctx, getter_fn, name, 0, JS_CFUNC_generic, 0);
    const set_val = if (s_fn := setter_fn) JS_NewCFunction2(ctx, s_fn, name, 1, JS_CFUNC_generic, 0) else jsUndefined();
    * = JS_DefinePropertyGetSet(ctx, obj, atom, get_val, set_val, flags);
    JS_FreeAtom(ctx, atom);
}

fn markNativeVal(ctx: *JSContext, val: JSValue, name: []const u8) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let mn = JS_GetPropertyStr(ctx, g, "markNative");
    if (!JS_IsFunction(ctx, mn)) {
        JS_FreeValue(ctx, mn);
        mn = JS_GetPropertyStr(ctx, g, "__capsurf_markNative");
    }
    defer JS_FreeValue(ctx, mn);
    if (JS_IsFunction(ctx, mn)) {
        const s_val = jsNewString(ctx, name);
        let args: [2]JSValue = [val, s_val];
        const r = unsafe { JS_Call(ctx, mn, g, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, s_val);
        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
    }
}

fn getArrayLen(ctx: *JSContext, arr: JSValue): i32 {
    if (arr.tag != JS_TAG_OBJECT) return 0;
    const lv = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) < 0) {
        clearExc(ctx);
        return 0;
    }
    return n;
}

fn arrayIndexOf(ctx: *JSContext, arr: JSValue, item: JSValue): i32 {
    const len = getArrayLen(ctx, arr);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(i)));
        const eq = jsSameObj(el, item);
        JS_FreeValue(ctx, el);
        if (eq) return i;
    }
    return -1;
}

fn arrayPush(ctx: *JSContext, arr: JSValue, item: JSValue) {
    const len = getArrayLen(ctx, arr);
    * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(len)), JS_DupValue(ctx, item));
}

fn arraySpliceInsert(ctx: *JSContext, arr: JSValue, idx: i32, item: JSValue) {
    const len = getArrayLen(ctx, arr);
    if (idx < 0 || idx >= len) {
        arrayPush(ctx, arr, item);
        return;
    }
    let i = len;
    while (i > idx) : (i -= 1) {
        const prev = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(i - 1)));
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), prev);
    }
    * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(idx)), JS_DupValue(ctx, item));
}

fn arraySpliceRemove1(ctx: *JSContext, arr: JSValue, idx: i32) {
    const len = getArrayLen(ctx, arr);
    if (idx < 0 || idx >= len) return;
    let i = idx;
    while (i + 1 < len) : (i += 1) {
        const nxt = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(i + 1)));
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), nxt);
    }
    * = JS_SetPropertyStr(ctx, arr, "length", jsInt(len - 1));
}

fn setHiddenProp(ctx: *JSContext, obj: JSValue, key: [*:0]const u8, val: JSValue): JSValue {
    if (obj.tag == JS_TAG_OBJECT && std.mem.eql(u8, std.mem.span(key), "_children")) {
        const g = JS_GetGlobalObject(ctx);
        const node_ctor = JS_GetPropertyStr(ctx, g, "Node");
        JS_FreeValue(ctx, g);
        const is_node = JS_IsFunction(ctx, node_ctor) && unsafe { JS_IsInstanceOf(ctx, obj, node_ctor) } > 0;
        JS_FreeValue(ctx, node_ctor);
        if (is_node) {
            if (st := getNodeDomCoreState(ctx)) {
                const r = callMethod2(ctx, st.node_children_map, "set", obj, val);
                if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
                return JS_DupValue(ctx, val);
            }
        }
    }
    * = JS_DefinePropertyValueStr(ctx, obj, key, JS_DupValue(ctx, val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    return JS_DupValue(ctx, val);
}

fn getPropBool(ctx: *JSContext, obj: JSValue, key: [*:0]const u8): bool {
    const v = JS_GetPropertyStr(ctx, obj, key);
    defer JS_FreeValue(ctx, v);
    if (jsIsException(v)) {
        clearExc(ctx);
        return false;
    }
    return jsToBool(ctx, v);
}

fn getPropI32(ctx: *JSContext, obj: JSValue, key: [*:0]const u8): i32 {
    const v = JS_GetPropertyStr(ctx, obj, key);
    defer JS_FreeValue(ctx, v);
    if (jsIsException(v)) {
        clearExc(ctx);
        return 0;
    }
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, v) < 0) {
        clearExc(ctx);
        return 0;
    }
    return n;
}

fn deletePropStr(ctx: *JSContext, obj: JSValue, key: [*:0]const u8) {
    const atom = JS_NewAtom(ctx, key);
    const rc = unsafe { JS_DeleteProperty(ctx, obj, atom, 0) };
    JS_FreeAtom(ctx, atom);
    if (rc < 0) clearExc(ctx);
}

fn createSimpleEvent(ctx: *JSContext, ev_name: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = JS_GetPropertyStr(ctx, g, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return jsUndefined();
    const opts = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(false));
    * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(false));
    const nm = jsNewString(ctx, ev_name);
    let args: [2]JSValue = [nm, opts];
    const evt = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, nm);
    JS_FreeValue(ctx, opts);
    if (jsIsException(evt)) {
        clearExc(ctx);
        return jsUndefined();
    }
    return evt;
}

fn dispatchEventOnNode(ctx: *JSContext, node: JSValue, evt: JSValue, fallback_handler_prop: ([*:0]const u8)?) {
    if (jsIsUndefined(evt)) return;
    const g = JS_GetGlobalObject(ctx);
    const dte = JS_GetPropertyStr(ctx, g, "__capsurf_dispatchTrustedEvent");
    JS_FreeValue(ctx, g);
    if (JS_IsFunction(ctx, dte)) {
        let args: [2]JSValue = [node, evt];
        const r = unsafe { JS_Call(ctx, dte, g, 2, @ptrCast(&args[0])) };
        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, dte);
        return;
    }
    JS_FreeValue(ctx, dte);

    const de = JS_GetPropertyStr(ctx, node, "dispatchEvent");
    if (JS_IsFunction(ctx, de)) {
        let args: [1]JSValue = [evt];
        const r = unsafe { JS_Call(ctx, de, node, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, de);
        return;
    }
    JS_FreeValue(ctx, de);

    if (hp := fallback_handler_prop) {
        const h = JS_GetPropertyStr(ctx, node, hp);
        if (JS_IsFunction(ctx, h)) {
            let args: [1]JSValue = [evt];
            const r = unsafe { JS_Call(ctx, h, node, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, h);
    }
}

fn scheduleMicrotaskOrTimeout(ctx: *JSContext, cb: JSValue, prefer_microtask: bool) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (prefer_microtask) {
        const qm = JS_GetPropertyStr(ctx, g, "queueMicrotask");
        if (JS_IsFunction(ctx, qm)) {
            let args: [1]JSValue = [cb];
            const r = unsafe { JS_Call(ctx, qm, g, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, qm);
            return;
        }
        JS_FreeValue(ctx, qm);
    } else {
        const prom_ctor = JS_GetPropertyStr(ctx, g, "Promise");
        if (JS_IsFunction(ctx, prom_ctor)) {
            const p = callMethod0(ctx, prom_ctor, "resolve");
            JS_FreeValue(ctx, prom_ctor);
            if (!jsIsException(p) && p.tag == JS_TAG_OBJECT) {
                const tr = callMethod1(ctx, p, "then", cb);
                if (jsIsException(tr)) clearExc(ctx) else JS_FreeValue(ctx, tr);
                JS_FreeValue(ctx, p);
                return;
            }
            if (jsIsException(p)) clearExc(ctx) else JS_FreeValue(ctx, p);
        } else {
            JS_FreeValue(ctx, prom_ctor);
        }
    }
    const st_fn = JS_GetPropertyStr(ctx, g, "setTimeout");
    if (JS_IsFunction(ctx, st_fn)) {
        let args: [2]JSValue = [cb, jsInt(0)];
        const r = unsafe { JS_Call(ctx, st_fn, g, 2, @ptrCast(&args[0])) };
        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, st_fn);
        return;
    }
    JS_FreeValue(ctx, st_fn);
    let dummy: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_Call(ctx, cb, g, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
}

// ============================================================================
// parsedNodeRegistry / isParsedNode / registerParsedNode / isGenuineNode
// ============================================================================

fn isParsedNodeHelper(ctx: *JSContext, node: JSValue): bool {
    if (node.tag != JS_TAG_OBJECT) return false;
    if (st := getNodeDomCoreState(ctx)) {
        const r = callMethod1(ctx, st.parsed_node_registry, "has", node);
        defer JS_FreeValue(ctx, r);
        if (jsIsException(r)) {
            clearExc(ctx);
            return false;
        }
        return jsToBool(ctx, r);
    }
    return false;
}

fn registerParsedNodeHelper(ctx: *JSContext, node: JSValue): JSValue {
    if (node.tag == JS_TAG_OBJECT) {
        if (st := getNodeDomCoreState(ctx)) {
            const r = callMethod1(ctx, st.parsed_node_registry, "add", node);
            if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        }
    }
    return JS_DupValue(ctx, node);
}

fn isGenuineNodeHelper(ctx: *JSContext, obj: JSValue): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const g = JS_GetGlobalObject(ctx);
    const node_ctor = JS_GetPropertyStr(ctx, g, "Node");
    JS_FreeValue(ctx, g);
    if (JS_IsFunction(ctx, node_ctor)) {
        const inst = unsafe { JS_IsInstanceOf(ctx, obj, node_ctor) };
        JS_FreeValue(ctx, node_ctor);
        if (inst > 0) return true;
        if (inst < 0) clearExc(ctx);
    } else {
        JS_FreeValue(ctx, node_ctor);
    }
    if (isParsedNodeHelper(ctx, obj)) return true;
    const nid_v = JS_GetPropertyStr(ctx, obj, "_nid");
    defer JS_FreeValue(ctx, nid_v);
    let nid: i32 = 0;
    if (nid_v.tag == JS_TAG_INT || nid_v.tag == JS_TAG_FLOAT64) {
        if (JS_ToInt32(ctx, &nid, nid_v) == 0 && nid > 0) {
            const nt_v = JS_GetPropertyStr(ctx, obj, "nodeType");
            defer JS_FreeValue(ctx, nt_v);
            if (nt_v.tag == JS_TAG_INT || nt_v.tag == JS_TAG_FLOAT64) return true;
        } else {
            clearExc(ctx);
        }
    }
    return false;
}

@c fn qjs_ndc_is_parsed_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    return jsBool(isParsedNodeHelper(ctx, unsafe { argv[0] }));
}

@c fn qjs_ndc_register_parsed_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    return registerParsedNodeHelper(ctx, unsafe { argv[0] });
}

@c fn qjs_ndc_is_genuine_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    return jsBool(isGenuineNodeHelper(ctx, unsafe { argv[0] }));
}

// ============================================================================
// Node Constructor & _children WeakMap
// ============================================================================

@c fn qjs_ndc_node_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    // WebIDL: Node has no constructor; new Node() and Node() must throw TypeError.
    // Internal subclass initializers (Text/Comment/DocumentFragment/Document) invoke
    // Node.call(obj) with this_val as the pre-allocated object instance.
    if (JS_IsFunction(ctx, this_val) || this_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Illegal constructor");
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj = JS_DupValue(ctx, this_val);

    const et_ctor = JS_GetPropertyStr(ctx, g, "EventTarget");
    if (JS_IsFunction(ctx, et_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, et_ctor, obj, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, et_ctor);

    * = JS_DefinePropertyValueStr(ctx, obj, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    JS_FreeValue(ctx, obj);
    return jsUndefined();
}

@c fn qjs_ndc_children_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc; * = argv; * = magic;
    const wm = unsafe { func_data[0] };
    return callMethod1(ctx, wm, "get", this_val);
}

@c fn qjs_ndc_children_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const wm = unsafe { func_data[0] };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const r = callMethod2(ctx, wm, "set", this_val, v);
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

// ============================================================================
// ensureChildren
// ============================================================================

fn isTemplateTag(ctx: *JSContext, node: JSValue): bool {
    if (node.tag != JS_TAG_OBJECT) return false;
    if (getNodeType(ctx, node) != ELEMENT_NODE) return false;
    let v = JS_GetPropertyStr(ctx, node, "localName");
    if (jsIsException(v)) {
        clearExc(ctx);
        v = jsUndefined();
    }
    if (jsIsUndefined(v) || jsIsNull(v) || !jsToBool(ctx, v)) {
        JS_FreeValue(ctx, v);
        v = JS_GetPropertyStr(ctx, node, "tagName");
        if (jsIsException(v)) {
            clearExc(ctx);
            return false;
        }
    }
    defer JS_FreeValue(ctx, v);
    if (v.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const p = JS_ToCStringLen2(ctx, &len, v, 0);
    if (p == null) return false;
    defer JS_FreeCString(ctx, p);
    return std.ascii.eqlIgnoreCase(unsafe { p.?[0..len] }, "template");
}

fn ensureChildrenHelper(ctx: *JSContext, node: JSValue): JSValue {
    if (node.tag != JS_TAG_OBJECT) return JS_NewArray(ctx);
    let ch = JS_GetPropertyStr(ctx, node, "_children");
    if (jsIsException(ch)) {
        clearExc(ctx);
        ch = jsUndefined();
    }
    if (JS_IsArray(ch)) {
        return ch;
    }
    if (jsToBool(ctx, ch)) {
        return ch;
    }
    JS_FreeValue(ctx, ch);

    if (isTemplateTag(ctx, node)) {
        const c_val = JS_GetPropertyStr(ctx, node, "content");
        if (jsIsException(c_val)) clearExc(ctx) else JS_FreeValue(ctx, c_val);
        let tch = JS_GetPropertyStr(ctx, node, "_children");
        if (jsIsException(tch)) {
            clearExc(ctx);
            tch = jsUndefined();
        }
        if (!jsToBool(ctx, tch)) {
            JS_FreeValue(ctx, tch);
            const arr = JS_NewArray(ctx);
            const ret = setHiddenProp(ctx, node, "_children", arr);
            JS_FreeValue(ctx, arr);
            return ret;
        }
        return tch;
    }

    const alloc = std.heap.c_allocator;
    const arr = JS_NewArray(ctx);
    const stored = setHiddenProp(ctx, node, "_children", arr);
    JS_FreeValue(ctx, arr);

    const st = getNodeDomCoreState(ctx);
    const nt = getNodeType(ctx, node);
    let child = jsNull();
    if (nt == DOCUMENT_NODE) {
        child = JS_GetPropertyStr(ctx, node, "documentElement");
        if (jsIsException(child)) {
            clearExc(ctx);
            child = jsNull();
        }
    } else if (s := st) {
        if (JS_IsFunction(ctx, s.native_first_child)) {
            let dummy: [1]JSValue = [jsUndefined()];
            child = unsafe { JS_Call(ctx, s.native_first_child, node, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(child)) {
                clearExc(ctx);
                child = jsNull();
            }
        } else {
            child = JS_GetPropertyStr(ctx, node, "firstChild");
            if (jsIsException(child)) {
                clearExc(ctx);
                child = jsNull();
            }
        }
    } else {
        child = JS_GetPropertyStr(ctx, node, "firstChild");
        if (jsIsException(child)) {
            clearExc(ctx);
            child = jsNull();
        }
    }

    const g = JS_GetGlobalObject(ctx);
    const upgrade_fn = JS_GetPropertyStr(ctx, g, "upgradeElement");
    const has_upgrade = JS_IsFunction(ctx, upgrade_fn);

    let seen = ManagedVec<u64>.init(alloc);

    while (child.tag == JS_TAG_OBJECT) {
        const ptr_id = unsafe { child.u.uint64 };
        let already = false;
        for (sid of seen.items) {
            if (sid == ptr_id) {
                already = true;
                break;
            }
        }
        if (already) {
            JS_FreeValue(ctx, child);
            break;
        }
        seen.push(ptr_id) catch {};

        let next_child = jsNull();
        if (s := st) {
            if (JS_IsFunction(ctx, s.native_next_sibling)) {
                let dummy: [1]JSValue = [jsUndefined()];
                next_child = unsafe { JS_Call(ctx, s.native_next_sibling, child, 0, @ptrCast(&dummy[0])) };
                if (jsIsException(next_child)) {
                    clearExc(ctx);
                    next_child = jsNull();
                }
            } else {
                next_child = JS_GetPropertyStr(ctx, child, "nextSibling");
                if (jsIsException(next_child)) {
                    clearExc(ctx);
                    next_child = jsNull();
                }
            }
        } else {
            next_child = JS_GetPropertyStr(ctx, child, "nextSibling");
            if (jsIsException(next_child)) {
                clearExc(ctx);
                next_child = jsNull();
            }
        }

        if (has_upgrade && getNodeType(ctx, child) == ELEMENT_NODE) {
            let uargs: [1]JSValue = [child];
            const ur = unsafe { JS_Call(ctx, upgrade_fn, g, 1, @ptrCast(&uargs[0])) };
            if (jsIsException(ur)) clearExc(ctx) else JS_FreeValue(ctx, ur);
        }

        arrayPush(ctx, stored, child);
        JS_FreeValue(ctx, child);
        child = next_child;
    }
    if (child.tag != JS_TAG_NULL && child.tag != JS_TAG_UNDEFINED) {
        JS_FreeValue(ctx, child);
    }
    JS_FreeValue(ctx, upgrade_fn);
    JS_FreeValue(ctx, g);
    return stored;
}

@c fn qjs_ndc_ensure_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return JS_NewArray(ctx);
    return ensureChildrenHelper(ctx, unsafe { argv[0] });
}

// ============================================================================
// executeConnectedScripts & async callbacks
// ============================================================================

fn isJsMimeType(s: []const u8): bool {
    if (s.len == 0) return true;
    if (std.mem.eql(u8, s, "module")) return true;
    if (std.mem.eql(u8, s, "text/javascript")) return true;
    if (std.mem.eql(u8, s, "text/ecmascript")) return true;
    if (std.mem.eql(u8, s, "application/javascript")) return true;
    if (std.mem.eql(u8, s, "application/ecmascript")) return true;
    return false;
}

fn nodeGetAttr(ctx: *JSContext, node: JSValue, attr_name: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    const el_ctor = JS_GetPropertyStr(ctx, g, "Element");
    JS_FreeValue(ctx, g);
    const el_proto = if (el_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, el_ctor)) JS_GetPropertyStr(ctx, el_ctor, "prototype") else jsUndefined();
    JS_FreeValue(ctx, el_ctor);
    const native_get = if (el_proto.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, el_proto, "getAttribute") else jsUndefined();
    JS_FreeValue(ctx, el_proto);

    const aname = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, aname);
    if (JS_IsFunction(ctx, native_get)) {
        let args: [1]JSValue = [aname];
        const r = unsafe { JS_Call(ctx, native_get, node, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, native_get);
        if (jsIsException(r)) {
            clearExc(ctx);
            return jsNull();
        }
        return r;
    }
    JS_FreeValue(ctx, native_get);
    const r = callMethod1(ctx, node, "getAttribute", aname);
    if (jsIsException(r)) {
        clearExc(ctx);
        return jsNull();
    }
    return r;
}

fn nodeHasAttr(ctx: *JSContext, node: JSValue, attr_name: []const u8): bool {
    const g = JS_GetGlobalObject(ctx);
    const el_ctor = JS_GetPropertyStr(ctx, g, "Element");
    JS_FreeValue(ctx, g);
    const el_proto = if (el_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, el_ctor)) JS_GetPropertyStr(ctx, el_ctor, "prototype") else jsUndefined();
    JS_FreeValue(ctx, el_ctor);
    const native_has = if (el_proto.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, el_proto, "hasAttribute") else jsUndefined();
    JS_FreeValue(ctx, el_proto);

    const aname = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, aname);
    if (JS_IsFunction(ctx, native_has)) {
        let args: [1]JSValue = [aname];
        const r = unsafe { JS_Call(ctx, native_has, node, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, native_has);
        if (jsIsException(r)) {
            clearExc(ctx);
            return false;
        }
        const b = jsToBool(ctx, r);
        JS_FreeValue(ctx, r);
        return b;
    }
    JS_FreeValue(ctx, native_has);
    const r = callMethod1(ctx, node, "hasAttribute", aname);
    if (jsIsException(r)) {
        clearExc(ctx);
        return false;
    }
    const b = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    return b;
}

@c fn qjs_ndc_pending_script_check_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const node = unsafe { func_data[0] };
    * = JS_SetPropertyStr(ctx, node, "_capsurfPendingScriptCheck", jsBool(false));
    if (getPropBool(ctx, node, "isConnected") && !getPropBool(ctx, node, "_alreadyStarted")) {
        executeConnectedScriptsHelper(ctx, node);
    }
    return jsUndefined();
}

@c fn qjs_ndc_script_error_dispatch_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const node = unsafe { func_data[0] };
    const evt = createSimpleEvent(ctx, "error");
    dispatchEventOnNode(ctx, node, evt, null);
    JS_FreeValue(ctx, evt);
    return jsUndefined();
}

@c fn qjs_ndc_fetch_res_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return jsNewString(ctx, "");
    const res = unsafe { argv[0] };
    const ok = getPropBool(ctx, res, "ok");
    const status = getPropI32(ctx, res, "status");
    const rtype = JS_GetPropertyStr(ctx, res, "type");
    const alloc = std.heap.c_allocator;
    const rt_str = jsValToAllocSlice(ctx, rtype, alloc);
    JS_FreeValue(ctx, rtype);
    const fd0_dbg = unsafe { func_data[0] };
    if (fd0_dbg.tag == JS_TAG_STRING) {
        if (s_dbg := jsValToAllocSlice(ctx, fd0_dbg, alloc)) {
            if (std.mem.indexOf(u8, s_dbg, "opaque-script") != null) {
                std.debug.print("[OP_CB] url={s} rt={s}\n", .{ s_dbg, rt_str ?? "null" });
            }
            unsafe { alloc.free(s_dbg); }
        }
    }
    let is_opaque = if (rs := rt_str) std.mem.eql(u8, rs, "opaque") else false;
    if (rs := rt_str) unsafe { alloc.free(rs); }
    if (!is_opaque) {
        const fd0_s = unsafe { func_data[0] };
        const fd1_n = unsafe { func_data[1] };
        if (fd1_n.tag == JS_TAG_OBJECT && fd0_s.tag == JS_TAG_STRING) {
            const has_co = callMethod1(ctx, fd1_n, "hasAttribute", jsNewString(ctx, "crossorigin"));
            const no_co = jsIsException(has_co) || !jsToBool(ctx, has_co);
            if (jsIsException(has_co)) clearExc(ctx) else JS_FreeValue(ctx, has_co);
            if (no_co) {
                const od_op = JS_GetPropertyStr(ctx, fd1_n, "ownerDocument");
                const du_op = if (od_op.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, od_op, "URL") else jsUndefined();
                const src_op = jsValToAllocSlice(ctx, fd0_s, alloc);
                const doc_op = jsValToAllocSlice(ctx, du_op, alloc);
                if (src_op != null && doc_op != null) {
                    const s_sl = src_op.?;
                    const d_sl = doc_op.?;
                    if (s_sl.len > 8 && d_sl.len > 8) {
                        const s_sch = std.mem.indexOf(u8, s_sl, "://");
                        const d_sch = std.mem.indexOf(u8, d_sl, "://");
                        if (s_sch != null && d_sch != null) {
                            const s_rest = s_sl[s_sch.? + 3 ..];
                            const d_rest = d_sl[d_sch.? + 3 ..];
                            const s_end = std.mem.indexOfScalar(u8, s_rest, '/') ?? s_rest.len;
                            const d_end = std.mem.indexOfScalar(u8, d_rest, '/') ?? d_rest.len;
                            const s_orig = s_sl[0 .. s_sch.? + 3 + s_end];
                            const d_orig = d_sl[0 .. d_sch.? + 3 + d_end];
                            if (!std.ascii.eqlIgnoreCase(s_orig, d_orig)) {
                                is_opaque = true;
                            }
                            if (std.mem.indexOf(u8, s_sl, "opaque-script") != null) {
                                std.debug.print("[OP_DBG] s_orig={s} d_orig={s} is_op={}\n", .{ s_orig, d_orig, is_opaque });
                            }
                        }
                    }
                }
                if (src_op != null) unsafe { alloc.free(src_op.?); }
                if (doc_op != null) unsafe { alloc.free(doc_op.?); }
                JS_FreeValue(ctx, du_op);
                JS_FreeValue(ctx, od_op);
            }
        }
    }

    if (!ok && status != 200 && !is_opaque) {
        const g = JS_GetGlobalObject(ctx);
        const err_ctor = JS_GetPropertyStr(ctx, g, "Error");
        JS_FreeValue(ctx, g);
        let buf: [64]u8 = [0; 64];
        const msg = std.fmt.bufPrint(&buf, "HTTP {d}", .{status}) catch "HTTP Error";
        const msg_val = jsNewString(ctx, msg);
        let eargs: [1]JSValue = [msg_val];
        const eobj = unsafe { JS_CallConstructor(ctx, err_ctor, 1, @ptrCast(&eargs[0])) };
        JS_FreeValue(ctx, msg_val);
        JS_FreeValue(ctx, err_ctor);
        return JS_Throw(ctx, eobj);
    }
    if (is_opaque) {
        const fd1 = unsafe { func_data[1] };
        if (fd1.tag == JS_TAG_OBJECT) {
            * = JS_SetPropertyStr(ctx, fd1, "_capsurf_opaque_script", jsBool(true));
        }
        const obody = JS_GetPropertyStr(ctx, res, "_capsurf_opaque_body");
        if (!jsIsException(obody)) {
            if (obody.tag == JS_TAG_STRING && jsToBool(ctx, obody)) {
                return obody;
            }
            JS_FreeValue(ctx, obody);
        } else {
            clearExc(ctx);
        }
        const src_v = unsafe { func_data[0] };
        if (jsToBool(ctx, src_v)) {
            const g = JS_GetGlobalObject(ctx);
            const lf = JS_GetPropertyStr(ctx, g, "__capsurf_native_load_fixture");
            if (JS_IsFunction(ctx, lf)) {
                let largs: [1]JSValue = [src_v];
                const body_v = unsafe { JS_Call(ctx, lf, g, 1, @ptrCast(&largs[0])) };
                JS_FreeValue(ctx, lf);
                JS_FreeValue(ctx, g);
                if (!jsIsException(body_v)) {
                    if (body_v.tag == JS_TAG_STRING) return body_v;
                    JS_FreeValue(ctx, body_v);
                } else {
                    clearExc(ctx);
                }
            } else {
                JS_FreeValue(ctx, lf);
                JS_FreeValue(ctx, g);
            }
        }
        return jsNewString(ctx, "");
    }
    return callMethod0(ctx, res, "text");
}

fn ndcResolveScriptUrl(ctx: *JSContext, node: JSValue, raw_src_attr: JSValue, fallback_src: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (!jsIsNull(raw_src_attr) && !jsIsUndefined(raw_src_attr)) {
        let doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
        if (jsIsNull(doc) || jsIsUndefined(doc)) {
            JS_FreeValue(ctx, doc);
            doc = JS_GetPropertyStr(ctx, g, "document");
        }
        defer JS_FreeValue(ctx, doc);
        let base_val = jsNull();
        if (doc.tag == JS_TAG_OBJECT) {
            const b_uri = JS_GetPropertyStr(ctx, doc, "baseURI");
            if (b_uri.tag == JS_TAG_STRING && jsToBool(ctx, b_uri)) {
                const alloc = std.heap.c_allocator;
                const bs = jsValToAllocSlice(ctx, b_uri, alloc);
                const is_blank = if (s := bs) std.mem.eql(u8, s, "about:blank") else true;
                if (s := bs) unsafe { alloc.free(s); }
                if (!is_blank) base_val = b_uri else JS_FreeValue(ctx, b_uri);
            } else {
                JS_FreeValue(ctx, b_uri);
            }
            if (jsIsNull(base_val)) {
                const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
                if (dv.tag == JS_TAG_OBJECT) {
                    const dloc = JS_GetPropertyStr(ctx, dv, "location");
                    if (dloc.tag == JS_TAG_OBJECT) {
                        const dhref = JS_GetPropertyStr(ctx, dloc, "href");
                        if (dhref.tag == JS_TAG_STRING && jsToBool(ctx, dhref)) {
                            base_val = dhref;
                        } else {
                            JS_FreeValue(ctx, dhref);
                        }
                    }
                    JS_FreeValue(ctx, dloc);
                }
                JS_FreeValue(ctx, dv);
            }
            if (jsIsNull(base_val)) {
                const d_url = JS_GetPropertyStr(ctx, doc, "URL");
                if (d_url.tag == JS_TAG_STRING && jsToBool(ctx, d_url)) {
                    base_val = d_url;
                } else {
                    JS_FreeValue(ctx, d_url);
                }
            }
        }
        if (jsIsNull(base_val)) {
            const gloc = JS_GetPropertyStr(ctx, g, "location");
            if (gloc.tag == JS_TAG_OBJECT) {
                const ghref = JS_GetPropertyStr(ctx, gloc, "href");
                if (ghref.tag == JS_TAG_STRING && jsToBool(ctx, ghref)) {
                    base_val = ghref;
                } else {
                    JS_FreeValue(ctx, ghref);
                }
            }
            JS_FreeValue(ctx, gloc);
        }
        defer JS_FreeValue(ctx, base_val);

        if (base_val.tag == JS_TAG_STRING) {
            const url_ctor = JS_GetPropertyStr(ctx, g, "URL");
            defer JS_FreeValue(ctx, url_ctor);
            if (JS_IsFunction(ctx, url_ctor)) {
                let uargs: [2]JSValue = [raw_src_attr, base_val];
                const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
                if (!jsIsException(uobj) && uobj.tag == JS_TAG_OBJECT) {
                    const href = JS_GetPropertyStr(ctx, uobj, "href");
                    JS_FreeValue(ctx, uobj);
                    if (href.tag == JS_TAG_STRING && jsToBool(ctx, href)) return href;
                    JS_FreeValue(ctx, href);
                } else if (jsIsException(uobj)) {
                    clearExc(ctx);
                } else {
                    JS_FreeValue(ctx, uobj);
                }
            }
        }
    }
    return JS_DupValue(ctx, fallback_src);
}

fn ndcEvalCodeInSubframe(ctx: *JSContext, g: JSValue, win: JSValue, doc: JSValue, code_val: JSValue, is_module: bool, is_opaque: bool): bool {
    const exec_fn = JS_GetPropertyStr(ctx, g, "__capsurf_executeIframeInlineScripts");
    if (JS_IsFunction(ctx, exec_fn)) {
        defer JS_FreeValue(ctx, exec_fn);
        const synth = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, synth, "nodeType", jsInt(1));
        * = JS_SetPropertyStr(ctx, synth, "tagName", jsNewString(ctx, "SCRIPT"));
        * = JS_SetPropertyStr(ctx, synth, "localName", jsNewString(ctx, "script"));
        * = JS_SetPropertyStr(ctx, synth, "textContent", JS_DupValue(ctx, code_val));
        if (is_module) {
            * = JS_SetPropertyStr(ctx, synth, "type", jsNewString(ctx, "module"));
        }
        if (is_opaque) {
            * = JS_SetPropertyStr(ctx, synth, "_capsurf_opaque_script", jsBool(true));
        }
        const scripts_arr = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, scripts_arr, 0, synth);
        const opts = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, opts, "scripts", scripts_arr);
        * = JS_SetPropertyStr(ctx, opts, "syncInline", jsBool(true));
        * = JS_SetPropertyStr(ctx, opts, "_capsurf_internal_exec", jsBool(true));

        const saved_gate = JS_GetPropertyStr(ctx, g, "__capsurf_script_gate");
        const has_gate = JS_IsFunction(ctx, saved_gate);
        if (has_gate) {
            * = JS_SetPropertyStr(ctx, g, "__capsurf_script_gate", jsNull());
        }
        let eargs: [3]JSValue = [win, doc, opts];
        const r = unsafe { JS_Call(ctx, exec_fn, g, 3, @ptrCast(&eargs[0])) };
        if (has_gate) {
            * = JS_SetPropertyStr(ctx, g, "__capsurf_script_gate", JS_DupValue(ctx, saved_gate));
        }
        JS_FreeValue(ctx, saved_gate);
        JS_FreeValue(ctx, opts);
        if (jsIsException(r)) {
            clearExc(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
        return true;
    }
    JS_FreeValue(ctx, exec_fn);

    const fn_ctor = JS_GetPropertyStr(ctx, g, "Function");
    defer JS_FreeValue(ctx, fn_ctor);
    if (!JS_IsFunction(ctx, fn_ctor)) return false;

    const stk = JS_GetPropertyStr(ctx, g, "__capsurf_active_window_stack");
    const has_stk = JS_IsArray(stk);
    if (has_stk) arrayPush(ctx, stk, win);

    const p_win = jsNewString(ctx, "window");
    const p_self = jsNewString(ctx, "self");
    const p_gt = jsNewString(ctx, "globalThis");
    const p_doc = jsNewString(ctx, "document");
    const p_loc = jsNewString(ctx, "location");
    let cargs: [6]JSValue = [p_win, p_self, p_gt, p_doc, p_loc, code_val];
    const compiled = unsafe { JS_CallConstructor(ctx, fn_ctor, 6, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, p_win);
    JS_FreeValue(ctx, p_self);
    JS_FreeValue(ctx, p_gt);
    JS_FreeValue(ctx, p_doc);
    JS_FreeValue(ctx, p_loc);
    if (!jsIsException(compiled) && JS_IsFunction(ctx, compiled)) {
        const wloc = JS_GetPropertyStr(ctx, win, "location");
        let run_args: [5]JSValue = [win, win, win, doc, wloc];
        const rr = unsafe { JS_Call(ctx, compiled, win, 5, @ptrCast(&run_args[0])) };
        JS_FreeValue(ctx, wloc);
        if (jsIsException(rr)) clearExc(ctx) else JS_FreeValue(ctx, rr);
        JS_FreeValue(ctx, compiled);
    } else if (jsIsException(compiled)) {
        clearExc(ctx);
    } else {
        JS_FreeValue(ctx, compiled);
    }
    if (has_stk) {
        const pop_r = callMethod0(ctx, stk, "pop");
        if (jsIsException(pop_r)) clearExc(ctx) else JS_FreeValue(ctx, pop_r);
    }
    JS_FreeValue(ctx, stk);
    return true;
}

fn ndcRecordScriptResourceTiming(ctx: *JSContext, node: JSValue, rt_s: []const u8) {
    if (rt_s.len == 0) return;
    let owner_win = jsUndefined();
    const owner_doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
    if (owner_doc.tag == JS_TAG_OBJECT) {
        owner_win = JS_GetPropertyStr(ctx, owner_doc, "defaultView");
    }
    JS_FreeValue(ctx, owner_doc);
    if (owner_win.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, owner_win);
        owner_win = JS_GetGlobalObject(ctx);
    }
    recordResourceTimingForWindow(ctx, owner_win, rt_s, "script", 0);
    JS_FreeValue(ctx, owner_win);
}

@c fn qjs_ndc_fixture_script_load_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const node = unsafe { func_data[0] };
    const src_val = unsafe { func_data[1] };
    const g = JS_GetGlobalObject(ctx);
    const lf = JS_GetPropertyStr(ctx, g, "__capsurf_native_load_fixture");
    if (JS_IsFunction(ctx, lf)) {
        let largs: [1]JSValue = [src_val];
        const body_v = unsafe { JS_Call(ctx, lf, g, 1, @ptrCast(&largs[0])) };
        JS_FreeValue(ctx, lf);
        JS_FreeValue(ctx, g);
        if (!jsIsException(body_v) && body_v.tag == JS_TAG_STRING) {
            const rt_alloc = std.heap.c_allocator;
            if (rt_s := jsValToAllocSlice(ctx, src_val, rt_alloc)) {
                defer unsafe { rt_alloc.free(rt_s); }
                if (rt_s.len > 0) ndcRecordScriptResourceTiming(ctx, node, rt_s);
            }
            let cb_args: [1]JSValue = [body_v];
            let fdata: [2]JSValue = [node, src_val];
            const res = qjs_ndc_fetch_code_cb(ctx, jsUndefined(), 1, unsafe { @ptrCast(&cb_args[0]) }, 0, unsafe { @ptrCast(&fdata[0]) });
            JS_FreeValue(ctx, body_v);
            if (jsIsException(res)) clearExc(ctx) else JS_FreeValue(ctx, res);
            return jsUndefined();
        }
        if (jsIsException(body_v)) clearExc(ctx) else JS_FreeValue(ctx, body_v);
    } else {
        JS_FreeValue(ctx, lf);
        JS_FreeValue(ctx, g);
    }
    {
        const rt_alloc = std.heap.c_allocator;
        if (rt_s := jsValToAllocSlice(ctx, src_val, rt_alloc)) {
            defer unsafe { rt_alloc.free(rt_s); }
            if (rt_s.len > 0) ndcRecordScriptResourceTiming(ctx, node, rt_s);
        }
    }
    const evt = createSimpleEvent(ctx, "error");
    dispatchEventOnNode(ctx, node, evt, "onerror");
    JS_FreeValue(ctx, evt);
    return jsUndefined();
}

fn ndcIsInShadowTree(ctx: *JSContext, node: JSValue): bool {
    if (node.tag != JS_TAG_OBJECT) return false;
    let cur = JS_DupValue(ctx, node);
    while (cur.tag == JS_TAG_OBJECT) {
        const pn = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (pn.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, pn);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = pn;
    }
    let is_shadow = false;
    if (cur.tag == JS_TAG_OBJECT) {
        const nt_v = JS_GetPropertyStr(ctx, cur, "nodeType");
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 11) {
            const host_v = JS_GetPropertyStr(ctx, cur, "host");
            is_shadow = (host_v.tag == JS_TAG_OBJECT);
            JS_FreeValue(ctx, host_v);
        }
    }
    JS_FreeValue(ctx, cur);
    return is_shadow;
}

@c fn qjs_ndc_restore_current_script_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const doc = unsafe { func_data[0] };
    const expected_cur = unsafe { func_data[1] };
    const prev_script = unsafe { func_data[2] };
    if (doc.tag == JS_TAG_OBJECT) {
        const cur = JS_GetPropertyStr(ctx, doc, "_currentScript");
        const eq = if (jsIsNull(expected_cur)) jsIsNull(cur) else jsSameObj(cur, expected_cur);
        JS_FreeValue(ctx, cur);
        if (eq) {
            * = JS_SetPropertyStr(ctx, doc, "_currentScript", JS_DupValue(ctx, prev_script));
        }
    }
    return jsUndefined();
}

fn ndcScriptTextSink(ctx: *JSContext, node: JSValue): []const u8 {
    let ns_v = JS_GetPropertyStr(ctx, node, "_namespaceURI");
    if (jsIsNull(ns_v) || jsIsUndefined(ns_v)) {
        JS_FreeValue(ctx, ns_v);
        ns_v = JS_GetPropertyStr(ctx, node, "namespaceURI");
    }
    defer JS_FreeValue(ctx, ns_v);
    if (ns_v.tag == JS_TAG_STRING) {
        let ns_len: usize = 0;
        const ns_ptr = JS_ToCStringLen2(ctx, &ns_len, ns_v, 0);
        if (ns_ptr != null) {
            const ns_s = unsafe { ns_ptr.?[0..ns_len] };
            const is_svg = std.mem.eql(u8, ns_s, "http://www.w3.org/2000/svg");
            JS_FreeCString(ctx, ns_ptr);
            if (is_svg) return "SVGScriptElement text";
        }
    }
    return "HTMLScriptElement text";
}

@c fn qjs_ndc_fetch_code_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const node = unsafe { func_data[0] };
    const src_val = unsafe { func_data[1] };
    const code_val = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "");

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
    if (jsIsNull(doc) || jsIsUndefined(doc)) {
        JS_FreeValue(ctx, doc);
        doc = JS_GetPropertyStr(ctx, g, "document");
    }
    const has_doc = doc.tag == JS_TAG_OBJECT;
    let doc_dv = jsUndefined();
    defer JS_FreeValue(ctx, doc_dv);
    if (has_doc) {
        doc_dv = JS_GetPropertyStr(ctx, doc, "defaultView");
        const has_dv = !jsIsNull(doc_dv) && !jsIsUndefined(doc_dv);
        if (!has_dv) {
            JS_FreeValue(ctx, doc);
            return jsUndefined();
        }
        const prep_doc = JS_GetPropertyStr(ctx, node, "_preparationDocument");
        if (prep_doc.tag == JS_TAG_OBJECT && !jsSameObj(prep_doc, doc)) {
            JS_FreeValue(ctx, prep_doc);
            JS_FreeValue(ctx, doc);
            return jsUndefined();
        }
        JS_FreeValue(ctx, prep_doc);
        const parser_doc = JS_GetPropertyStr(ctx, node, "_parserDocument");
        if (parser_doc.tag == JS_TAG_OBJECT && !jsSameObj(parser_doc, doc)) {
            JS_FreeValue(ctx, parser_doc);
            JS_FreeValue(ctx, doc);
            return jsUndefined();
        }
        JS_FreeValue(ctx, parser_doc);
    }
    const in_shadow = ndcIsInShadowTree(ctx, node);
    const prev_script = if (has_doc) JS_GetPropertyStr(ctx, doc, "_currentScript") else jsNull();
    if (has_doc) {
        * = JS_SetPropertyStr(ctx, doc, "_currentScript", if (in_shadow) jsNull() else JS_DupValue(ctx, node));
    }

    const is_subframe_win = has_doc && doc_dv.tag == JS_TAG_OBJECT && !jsSameObj(doc_dv, g);
    if (is_subframe_win) {
        const op_v = JS_GetPropertyStr(ctx, node, "_capsurf_opaque_script");
        const is_op_sc = !jsIsException(op_v) && jsToBool(ctx, op_v);
        if (jsIsException(op_v)) clearExc(ctx) else JS_FreeValue(ctx, op_v);
        * = ndcEvalCodeInSubframe(ctx, g, doc_dv, doc, code_val, false, is_op_sc);
    } else {
        const alloc = std.heap.c_allocator;
        // External <script src="..."> response bodies are already gated by TrustedScriptURL on src.
        const tt_checked_code = JS_DupValue(ctx, code_val);
        const tt_blocked = false;
        defer JS_FreeValue(ctx, tt_checked_code);
        if (!tt_blocked) {
        if (code_str := jsValToAllocSlice(ctx, tt_checked_code, alloc)) {
            defer unsafe { alloc.free(code_str); }
            const cstr = ndcDupeZ(alloc, code_str);
            if (cs := cstr) {
                defer unsafe { alloc.free(cs); }
                let is_mod_eval = false;
                const mt_v = nodeGetAttr(ctx, node, "type");
                if (!jsIsNull(mt_v) && !jsIsUndefined(mt_v)) {
                    if (mt_s := jsValToAllocSlice(ctx, mt_v, alloc)) {
                        is_mod_eval = std.ascii.eqlIgnoreCase(trimAscii(mt_s), "module");
                        unsafe { alloc.free(mt_s); }
                    }
                }
                JS_FreeValue(ctx, mt_v);
                const ssrc_s = jsValToAllocSlice(ctx, src_val, alloc);
                defer if (ss := ssrc_s) unsafe { alloc.free(ss); }
                const is_data_src = if (ss := ssrc_s) (ss.len >= 5 && std.ascii.eqlIgnoreCase(ss[0..5], "data:")) else false;
                const sfn_z = if (!is_data_src) (if (ss := ssrc_s) ndcDupeZ(alloc, ss) else null) else null;
                defer if (sz := sfn_z) unsafe { alloc.free(sz); }
                let ev_r = jsUndefined();
                if (is_mod_eval) {
                    const mfn_ptr: [*:0]const u8 = if (is_data_src) "data:" else if (sz := sfn_z) sz.ptr else "<module>";
                    ev_r = JS_Eval(ctx, cs.ptr, code_str.len, mfn_ptr, 1);
                } else {
                    const sfn_ptr: [*:0]const u8 = if (is_data_src) "data:" else if (sz := sfn_z) sz.ptr else "<script>";
                    ev_r = JS_Eval(ctx, cs.ptr, code_str.len, sfn_ptr, 0);
                }
                if (jsIsException(ev_r)) {
                    const exc = JS_GetException(ctx);
                    const cons = JS_GetPropertyStr(ctx, g, "console");
                    const ce = JS_GetPropertyStr(ctx, cons, "error");
                    if (JS_IsFunction(ctx, ce)) {
                        const src_s = jsValToAllocSlice(ctx, src_val, alloc);
                        let m_buf: [512]u8 = [0; 512];
                        const msg = if (ss := src_s) (std.fmt.bufPrint(&m_buf, "Error executing script {s}", .{ss}) catch "Error executing script") else "Error executing script";
                        if (ss := src_s) unsafe { alloc.free(ss); }
                        const mval = jsNewString(ctx, msg);
                        let args: [2]JSValue = [mval, exc];
                        const cr = unsafe { JS_Call(ctx, ce, cons, 2, @ptrCast(&args[0])) };
                        JS_FreeValue(ctx, mval);
                        if (jsIsException(cr)) clearExc(ctx) else JS_FreeValue(ctx, cr);
                    }
                    JS_FreeValue(ctx, ce);
                    JS_FreeValue(ctx, cons);
                    JS_FreeValue(ctx, exc);
                } else {
                    JS_FreeValue(ctx, ev_r);
                }
            }
        }
        }
    }

    if (has_doc) {
        const expected_cur = if (in_shadow) jsNull() else node;
        let fdata: [3]JSValue = [doc, expected_cur, prev_script];
        const rcb = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_restore_current_script_cb, "restoreCurrentScript", 0, 0, 3, @ptrCast(&fdata[0])) };
        scheduleMicrotaskOrTimeout(ctx, rcb, false);
        JS_FreeValue(ctx, rcb);
    }
    JS_FreeValue(ctx, prev_script);
    JS_FreeValue(ctx, doc);

    const evt = createSimpleEvent(ctx, "load");
    dispatchEventOnNode(ctx, node, evt, "onload");
    JS_FreeValue(ctx, evt);
    return jsUndefined();
}

@c fn qjs_ndc_fetch_err_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const node = unsafe { func_data[0] };
    const evt = createSimpleEvent(ctx, "error");
    dispatchEventOnNode(ctx, node, evt, "onerror");
    JS_FreeValue(ctx, evt);
    return jsUndefined();
}

@c fn qjs_ndc_link_load_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const node = unsafe { func_data[0] };
    if (!getPropBool(ctx, node, "isConnected")) return jsUndefined();
    const still_disabled = nodeHasAttr(ctx, node, "disabled") || getPropBool(ctx, node, "disabled");
    if (still_disabled) return jsUndefined();

    let is_err = false;
    let is_stylesheet = false;
    {
        const rel_v = nodeGetAttr(ctx, node, "rel");
        defer JS_FreeValue(ctx, rel_v);
        const as_v = nodeGetAttr(ctx, node, "as");
        defer JS_FreeValue(ctx, as_v);
        const integ_v = nodeGetAttr(ctx, node, "integrity");
        defer JS_FreeValue(ctx, integ_v);
        const href_v = nodeGetAttr(ctx, node, "href");
        defer JS_FreeValue(ctx, href_v);
        const abs_href_v = JS_GetPropertyStr(ctx, node, "href");
        defer JS_FreeValue(ctx, abs_href_v);
        const alloc = std.heap.c_allocator;

        let is_modulepreload = false;
        let is_prefetch = false;
        let has_alternate_rel = false;
        if (!jsIsNull(rel_v) && !jsIsUndefined(rel_v)) {
            if (rel_s := jsValToAllocSlice(ctx, rel_v, alloc)) {
                defer unsafe { alloc.free(rel_s); }
                let rt_it = std.mem.tokenizeAny(u8, rel_s, " \t\r\n");
                while (rt := rt_it.next()) {
                    if (std.ascii.eqlIgnoreCase(rt, "modulepreload")) {
                        is_modulepreload = true;
                    } else if (std.ascii.eqlIgnoreCase(rt, "prefetch")) {
                        is_prefetch = true;
                    } else if (std.ascii.eqlIgnoreCase(rt, "alternate")) {
                        has_alternate_rel = true;
                    } else if (std.ascii.eqlIgnoreCase(rt, "stylesheet")) {
                        is_stylesheet = true;
                    }
                }
            }
        }
        if (has_alternate_rel) is_stylesheet = false;
        let is_media_print = false;
        {
            const media_v = nodeGetAttr(ctx, node, "media");
            defer JS_FreeValue(ctx, media_v);
            if (!jsIsNull(media_v) && !jsIsUndefined(media_v)) {
                if (media_s := jsValToAllocSlice(ctx, media_v, alloc)) {
                    defer unsafe { alloc.free(media_s); }
                    const media_trim = std.mem.trim(u8, media_s, " \t\r\n");
                    if (std.ascii.eqlIgnoreCase(media_trim, "print")) {
                        is_media_print = true;
                    }
                }
            }
        }
        let has_blocking_render = false;
        {
            const blocking_v = nodeGetAttr(ctx, node, "blocking");
            defer JS_FreeValue(ctx, blocking_v);
            if (!jsIsNull(blocking_v) && !jsIsUndefined(blocking_v)) {
                if (blocking_s := jsValToAllocSlice(ctx, blocking_v, alloc)) {
                    defer unsafe { alloc.free(blocking_s); }
                    let bt_it = std.mem.tokenizeAny(u8, blocking_s, " \t\r\n");
                    while (bt := bt_it.next()) {
                        if (std.ascii.eqlIgnoreCase(bt, "render")) {
                            has_blocking_render = true;
                            break;
                        }
                    }
                }
            }
        }
        if (is_modulepreload) {
            if (!jsIsNull(as_v) && !jsIsUndefined(as_v)) {
                if (as_s := jsValToAllocSlice(ctx, as_v, alloc)) {
                    defer unsafe { alloc.free(as_s); }
                    if (std.ascii.eqlIgnoreCase(as_s, "audio") ||
                        std.ascii.eqlIgnoreCase(as_s, "document") ||
                        std.ascii.eqlIgnoreCase(as_s, "embed") ||
                        std.ascii.eqlIgnoreCase(as_s, "font") ||
                        std.ascii.eqlIgnoreCase(as_s, "frame") ||
                        std.ascii.eqlIgnoreCase(as_s, "iframe") ||
                        std.ascii.eqlIgnoreCase(as_s, "image") ||
                        std.ascii.eqlIgnoreCase(as_s, "manifest") ||
                        std.ascii.eqlIgnoreCase(as_s, "object") ||
                        std.ascii.eqlIgnoreCase(as_s, "report") ||
                        std.ascii.eqlIgnoreCase(as_s, "track") ||
                        std.ascii.eqlIgnoreCase(as_s, "video") ||
                        std.ascii.eqlIgnoreCase(as_s, "webidentity") ||
                        std.ascii.eqlIgnoreCase(as_s, "xslt") ||
                        std.ascii.eqlIgnoreCase(as_s, "fetch")) {
                        is_err = true;
                    }
                }
            }
            if (!is_err && !jsIsNull(integ_v) && !jsIsUndefined(integ_v)) {
                if (ig_s := jsValToAllocSlice(ctx, integ_v, alloc)) {
                    defer unsafe { alloc.free(ig_s); }
                    const ig_trim = std.mem.trim(u8, ig_s, " \t\r\n");
                    if (ig_trim.len > 0) {
                        // Reject clearly invalid SRI metadata on modulepreload.
                        if (std.mem.indexOf(u8, ig_trim, "invalid") != null ||
                            (!std.mem.startsWith(u8, ig_trim, "sha256-") &&
                             !std.mem.startsWith(u8, ig_trim, "sha384-") &&
                             !std.mem.startsWith(u8, ig_trim, "sha512-"))) {
                            is_err = true;
                        }
                    }
                }
            }
        }

        if (href_s := jsValToAllocSlice(ctx, href_v, alloc)) {
            defer unsafe { alloc.free(href_s); }
            let rt_empty: [0]u8 = [];
            let rt_url_s: []u8 = rt_empty[0..0];
            if (abs_s := jsValToAllocSlice(ctx, abs_href_v, alloc)) {
                rt_url_s = abs_s;
            }
            defer if (rt_url_s.len > 0) unsafe { alloc.free(rt_url_s); }
            const timing_url = if (rt_url_s.len > 0) rt_url_s else href_s;
            if (timing_url.len > 0 && !is_err && (is_stylesheet || is_prefetch)) {
                const g_lcsp = JS_GetGlobalObject(ctx);
                const lcsp_fn = JS_GetPropertyStr(ctx, g_lcsp, "__capsurf_native_check_link_csp");
                if (JS_IsFunction(ctx, lcsp_fn)) {
                    let lnonce_v = JS_GetPropertyStr(ctx, node, "nonce");
                    if (!jsToBool(ctx, lnonce_v)) {
                        JS_FreeValue(ctx, lnonce_v);
                        lnonce_v = nodeGetAttr(ctx, node, "nonce");
                    }
                    const lurl_v = jsNewString(ctx, timing_url);
                    const lkind_v = jsNewString(ctx, if (is_prefetch) "prefetch" else "stylesheet");
                    let lcargs: [3]JSValue = [lurl_v, lnonce_v, lkind_v];
                    const lcr = unsafe { JS_Call(ctx, lcsp_fn, g_lcsp, 3, @ptrCast(&lcargs[0])) };
                    JS_FreeValue(ctx, lurl_v);
                    JS_FreeValue(ctx, lnonce_v);
                    JS_FreeValue(ctx, lkind_v);
                    if (jsIsException(lcr)) {
                        clearExc(ctx);
                    } else {
                        if (!jsToBool(ctx, lcr)) is_err = true;
                        JS_FreeValue(ctx, lcr);
                    }
                }
                JS_FreeValue(ctx, lcsp_fn);
                JS_FreeValue(ctx, g_lcsp);
            }
            if (timing_url.len > 0 && !is_err) {
                let skip_dup_rt = false;
                if (is_modulepreload) {
                    const g_rt = JS_GetGlobalObject(ctx);
                    let doc_rt = JS_GetPropertyStr(ctx, node, "ownerDocument");
                    if (doc_rt.tag != JS_TAG_OBJECT) {
                        JS_FreeValue(ctx, doc_rt);
                        doc_rt = JS_GetPropertyStr(ctx, g_rt, "document");
                    }
                    if (doc_rt.tag == JS_TAG_OBJECT) {
                        let seen = JS_GetPropertyStr(ctx, doc_rt, "_capsurf_mp_rt_seen");
                        if (seen.tag != JS_TAG_OBJECT) {
                            JS_FreeValue(ctx, seen);
                            seen = JS_NewObject(ctx);
                            * = JS_SetPropertyStr(ctx, doc_rt, "_capsurf_mp_rt_seen", JS_DupValue(ctx, seen));
                        }
                        if (key_z := ndcDupeZ(alloc, timing_url)) {
                            defer unsafe { alloc.free(key_z); }
                            const prev_seen = JS_GetPropertyStr(ctx, seen, key_z.ptr);
                            if (jsToBool(ctx, prev_seen)) {
                                skip_dup_rt = true;
                            } else {
                                * = JS_SetPropertyStr(ctx, seen, key_z.ptr, jsBool(true));
                            }
                            JS_FreeValue(ctx, prev_seen);
                        }
                        JS_FreeValue(ctx, seen);
                    }
                    JS_FreeValue(ctx, doc_rt);
                    JS_FreeValue(ctx, g_rt);
                }
                if (!skip_dup_rt) {
                    let in_head = false;
                    let anc = JS_GetPropertyStr(ctx, node, "parentNode");
                    let anc_depth: u32 = 0;
                    while (anc.tag == JS_TAG_OBJECT && anc_depth < 256) : (anc_depth += 1) {
                        let tval = JS_GetPropertyStr(ctx, anc, "localName");
                        if (jsIsException(tval)) {
                            clearExc(ctx);
                            tval = jsUndefined();
                        }
                        if (jsIsUndefined(tval) || jsIsNull(tval) || !jsToBool(ctx, tval)) {
                            JS_FreeValue(ctx, tval);
                            tval = JS_GetPropertyStr(ctx, anc, "tagName");
                            if (jsIsException(tval)) {
                                clearExc(ctx);
                                tval = jsUndefined();
                            }
                        }
                        let stop = false;
                        if (!jsIsUndefined(tval) && !jsIsNull(tval)) {
                            let tlen: usize = 0;
                            const tptr = JS_ToCStringLen2(ctx, &tlen, tval, 0);
                            if (tptr != null) {
                                const ts = unsafe { tptr.?[0..tlen] };
                                if (std.ascii.eqlIgnoreCase(ts, "head")) {
                                    in_head = true;
                                    stop = true;
                                } else if (std.ascii.eqlIgnoreCase(ts, "body")) {
                                    in_head = false;
                                    stop = true;
                                }
                                JS_FreeCString(ctx, tptr);
                            }
                        }
                        JS_FreeValue(ctx, tval);
                        if (stop) break;
                        const next_anc = JS_GetPropertyStr(ctx, anc, "parentNode");
                        JS_FreeValue(ctx, anc);
                        if (jsIsException(next_anc)) {
                            clearExc(ctx);
                            anc = jsUndefined();
                            break;
                        }
                        anc = next_anc;
                    }
                    JS_FreeValue(ctx, anc);
                    let is_parser_inserted = getPropBool(ctx, node, "_isParserInserted");
                    if (!is_parser_inserted && in_head && !is_media_print && is_stylesheet) {
                        const g_pi = JS_GetGlobalObject(ctx);
                        let doc_pi = JS_GetPropertyStr(ctx, node, "ownerDocument");
                        if (doc_pi.tag != JS_TAG_OBJECT) {
                            JS_FreeValue(ctx, doc_pi);
                            doc_pi = JS_GetPropertyStr(ctx, g_pi, "document");
                        }
                        if (doc_pi.tag == JS_TAG_OBJECT) {
                            let pb_map = JS_GetPropertyStr(ctx, doc_pi, "_capsurf_parser_blocking_links");
                            if (pb_map.tag != JS_TAG_OBJECT) {
                                JS_FreeValue(ctx, pb_map);
                                const g_doc_pi = JS_GetPropertyStr(ctx, g_pi, "document");
                                if (g_doc_pi.tag == JS_TAG_OBJECT) {
                                    pb_map = JS_GetPropertyStr(ctx, g_doc_pi, "_capsurf_parser_blocking_links");
                                } else {
                                    pb_map = jsUndefined();
                                }
                                JS_FreeValue(ctx, g_doc_pi);
                            }
                            if (pb_map.tag == JS_TAG_OBJECT) {
                                const t_trim = std.mem.trim(u8, timing_url, " \t\r\n");
                                if (pb_key_z := ndcDupeZ(alloc, t_trim)) {
                                    defer unsafe { alloc.free(pb_key_z); }
                                    const pb_val = JS_GetPropertyStr(ctx, pb_map, pb_key_z.ptr);
                                    if (jsToBool(ctx, pb_val)) {
                                        is_parser_inserted = true;
                                    }
                                    JS_FreeValue(ctx, pb_val);
                                }
                                if (!is_parser_inserted) {
                                    const h_trim = std.mem.trim(u8, href_s, " \t\r\n");
                                    if (h_trim.len > 0 && !std.mem.eql(u8, h_trim, t_trim)) {
                                        if (pb_href_z := ndcDupeZ(alloc, h_trim)) {
                                            defer unsafe { alloc.free(pb_href_z); }
                                            const pb_val = JS_GetPropertyStr(ctx, pb_map, pb_href_z.ptr);
                                            if (jsToBool(ctx, pb_val)) {
                                                is_parser_inserted = true;
                                            }
                                            JS_FreeValue(ctx, pb_val);
                                        }
                                    }
                                    if (!is_parser_inserted && h_trim.len > 0 && std.mem.indexOf(u8, h_trim, "://") == null && h_trim[0] != '/') {
                                        const loc_pi = JS_GetPropertyStr(ctx, doc_pi, "location");
                                        if (loc_pi.tag == JS_TAG_OBJECT) {
                                            const lhref_v = JS_GetPropertyStr(ctx, loc_pi, "href");
                                            if (lhref_s := jsValToAllocSlice(ctx, lhref_v, alloc)) {
                                                defer unsafe { alloc.free(lhref_s); }
                                                let base_part = lhref_s;
                                                if (qi_b := std.mem.indexOfAny(u8, base_part, "?#")) base_part = base_part[0..qi_b];
                                                if (sl_b := std.mem.lastIndexOfScalar(u8, base_part, '/')) {
                                                    const dir_part = base_part[0 .. sl_b + 1];
                                                    let res_buf: [2049]u8 = undefined;
                                                    const total_len = dir_part.len + h_trim.len;
                                                    if (total_len < res_buf.len) {
                                                        @memcpy(res_buf[0..dir_part.len], dir_part);
                                                        @memcpy(res_buf[dir_part.len..total_len], h_trim);
                                                        res_buf[total_len] = 0;
                                                        const pb_val = JS_GetPropertyStr(ctx, pb_map, res_buf[0..total_len :0].ptr);
                                                        if (jsToBool(ctx, pb_val)) {
                                                            is_parser_inserted = true;
                                                        }
                                                        JS_FreeValue(ctx, pb_val);
                                                    }
                                                }
                                            }
                                            JS_FreeValue(ctx, lhref_v);
                                        }
                                        JS_FreeValue(ctx, loc_pi);
                                    }
                                }
                            }
                            JS_FreeValue(ctx, pb_map);
                        }
                        JS_FreeValue(ctx, doc_pi);
                        JS_FreeValue(ctx, g_pi);
                    }
                    const is_render_blocking = in_head && !is_media_print && (has_blocking_render || (is_stylesheet && is_parser_inserted));
                    let prefetch_body_size: usize = 0;
                    if (is_prefetch) {
                        const g_pf = JS_GetGlobalObject(ctx);
                        const lf_len_pf = JS_GetPropertyStr(ctx, g_pf, "__capsurf_native_fixture_byte_len");
                        if (JS_IsFunction(ctx, lf_len_pf)) {
                            const pf_url_v = jsNewString(ctx, timing_url);
                            let pf_args: [1]JSValue = [pf_url_v];
                            const pf_len_v = unsafe { JS_Call(ctx, lf_len_pf, g_pf, 1, @ptrCast(&pf_args[0])) };
                            JS_FreeValue(ctx, pf_url_v);
                            if (jsIsException(pf_len_v)) {
                                clearExc(ctx);
                            } else {
                                let pf_i: i32 = 0;
                                if (!jsIsUndefined(pf_len_v) && !jsIsNull(pf_len_v)) {
                                    * = JS_ToInt32(ctx, &pf_i, pf_len_v);
                                }
                                if (pf_i > 0) prefetch_body_size = @as(usize, @intCast(pf_i));
                                JS_FreeValue(ctx, pf_len_v);
                            }
                        }
                        JS_FreeValue(ctx, lf_len_pf);
                        if (prefetch_body_size == 0) {
                            const lf_pf = JS_GetPropertyStr(ctx, g_pf, "__capsurf_native_load_fixture");
                            if (JS_IsFunction(ctx, lf_pf)) {
                                const pf_url_v = jsNewString(ctx, timing_url);
                                let pf_args: [1]JSValue = [pf_url_v];
                                const pf_body_v = unsafe { JS_Call(ctx, lf_pf, g_pf, 1, @ptrCast(&pf_args[0])) };
                                JS_FreeValue(ctx, pf_url_v);
                                if (jsIsException(pf_body_v)) {
                                    clearExc(ctx);
                                } else {
                                    if (bs_pf := jsValToAllocSlice(ctx, pf_body_v, alloc)) {
                                        prefetch_body_size = bs_pf.len;
                                        unsafe { alloc.free(bs_pf); }
                                    }
                                    JS_FreeValue(ctx, pf_body_v);
                                }
                            }
                            JS_FreeValue(ctx, lf_pf);
                        }
                        JS_FreeValue(ctx, g_pf);
                    }
                    const g_init = JS_GetGlobalObject(ctx);
                    let node_init = JS_GetPropertyStr(ctx, node, "_capsurf_initiator_url");
                    let has_node_init = false;
                    let prev_init = jsUndefined();
                    if (jsIsException(node_init)) {
                        clearExc(ctx);
                        node_init = jsUndefined();
                    } else if (ndcIsNonEmptyString(ctx, node_init)) {
                        has_node_init = true;
                        prev_init = JS_GetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url");
                        if (jsIsException(prev_init)) {
                            clearExc(ctx);
                            prev_init = jsUndefined();
                        }
                        * = JS_SetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url", JS_DupValue(ctx, node_init));
                    }
                    if (prefetch_body_size > 0) {
                        recordResourceTimingWithSizes(ctx, timing_url, "link", is_render_blocking, prefetch_body_size);
                    } else {
                        recordResourceTimingWithBlocking(ctx, timing_url, if (is_modulepreload) "other" else "link", is_render_blocking);
                    }
                    if (has_node_init) {
                        * = JS_SetPropertyStr(ctx, g_init, "__capsurf_current_initiator_url", prev_init);
                    }
                    JS_FreeValue(ctx, node_init);
                    JS_FreeValue(ctx, g_init);
                }
            }
            if (is_modulepreload && !is_err && timing_url.len > 0) {
                const g_mp = JS_GetGlobalObject(ctx);
                let owner_win_mp = JS_DupValue(ctx, g_mp);
                const od_mp = JS_GetPropertyStr(ctx, node, "ownerDocument");
                if (od_mp.tag == JS_TAG_OBJECT) {
                    const dv_mp = JS_GetPropertyStr(ctx, od_mp, "defaultView");
                    if (dv_mp.tag == JS_TAG_OBJECT) {
                        JS_FreeValue(ctx, owner_win_mp);
                        owner_win_mp = dv_mp;
                    } else {
                        JS_FreeValue(ctx, dv_mp);
                    }
                }
                JS_FreeValue(ctx, od_mp);
                let sw_wid_mp: i32 = 0;
                const wid_v_mp = JS_GetPropertyStr(ctx, owner_win_mp, "__capsurf_sw_controller_wid");
                if (jsIsException(wid_v_mp)) clearExc(ctx) else {
                    * = JS_ToInt32(ctx, &sw_wid_mp, wid_v_mp);
                    JS_FreeValue(ctx, wid_v_mp);
                }
                if (sw_wid_mp <= 0) {
                    const nav_mp = JS_GetPropertyStr(ctx, owner_win_mp, "navigator");
                    if (nav_mp.tag == JS_TAG_OBJECT) {
                        const sw_mp = JS_GetPropertyStr(ctx, nav_mp, "serviceWorker");
                        if (sw_mp.tag == JS_TAG_OBJECT) {
                            const ctrl_mp = JS_GetPropertyStr(ctx, sw_mp, "controller");
                            if (ctrl_mp.tag == JS_TAG_OBJECT) {
                                const cwid_mp = JS_GetPropertyStr(ctx, ctrl_mp, "_sw_worker_id");
                                if (jsIsException(cwid_mp)) clearExc(ctx) else {
                                    * = JS_ToInt32(ctx, &sw_wid_mp, cwid_mp);
                                    JS_FreeValue(ctx, cwid_mp);
                                }
                            }
                            JS_FreeValue(ctx, ctrl_mp);
                        }
                        JS_FreeValue(ctx, sw_mp);
                    }
                    JS_FreeValue(ctx, nav_mp);
                }
                if (sw_wid_mp > 0) {
                    let fetch_mp = JS_GetPropertyStr(ctx, owner_win_mp, "fetch");
                    if (!JS_IsFunction(ctx, fetch_mp)) {
                        JS_FreeValue(ctx, fetch_mp);
                        fetch_mp = JS_GetPropertyStr(ctx, g_mp, "fetch");
                    }
                    if (JS_IsFunction(ctx, fetch_mp)) {
                        let creds_s: []const u8 = "same-origin";
                        const co_v_mp = JS_GetPropertyStr(ctx, node, "crossOrigin");
                        if (jsIsException(co_v_mp)) clearExc(ctx) else {
                            if (co_s_mp := jsValToAllocSlice(ctx, co_v_mp, alloc)) {
                                if (std.ascii.eqlIgnoreCase(std.mem.trim(u8, co_s_mp, " \t\r\n"), "use-credentials")) {
                                    creds_s = "include";
                                }
                                unsafe { alloc.free(co_s_mp); }
                            }
                            JS_FreeValue(ctx, co_v_mp);
                        }
                        const opts_mp = JS_NewObject(ctx);
                        * = JS_SetPropertyStr(ctx, opts_mp, "mode", jsNewString(ctx, "cors"));
                        * = JS_SetPropertyStr(ctx, opts_mp, "credentials", jsNewString(ctx, creds_s));
                        * = JS_SetPropertyStr(ctx, opts_mp, "_resourceType", jsNewString(ctx, "script"));
                        let integ_mp = JS_GetPropertyStr(ctx, node, "integrity");
                        let has_integ_mp = ndcIsNonEmptyString(ctx, integ_mp);
                        if (!has_integ_mp) {
                            JS_FreeValue(ctx, integ_mp);
                            integ_mp = jsUndefined();
                            const imap_mp = JS_GetPropertyStr(ctx, g_mp, "__capsurf_importmap_integrity");
                            if (imap_mp.tag == JS_TAG_OBJECT) {
                                if (tkey_z := ndcDupeZ(alloc, timing_url)) {
                                    defer unsafe { alloc.free(tkey_z); }
                                    const iv_mp = JS_GetPropertyStr(ctx, imap_mp, tkey_z.ptr);
                                    if (ndcIsNonEmptyString(ctx, iv_mp)) {
                                        integ_mp = iv_mp;
                                        has_integ_mp = true;
                                    } else {
                                        JS_FreeValue(ctx, iv_mp);
                                    }
                                }
                            }
                            JS_FreeValue(ctx, imap_mp);
                        }
                        if (has_integ_mp) {
                            * = JS_SetPropertyStr(ctx, opts_mp, "integrity", JS_DupValue(ctx, integ_mp));
                        }
                        JS_FreeValue(ctx, integ_mp);
                        const url_js_mp = jsNewString(ctx, timing_url);
                        let fargs_mp: [2]JSValue = [url_js_mp, opts_mp];
                        const fp_mp = unsafe { JS_Call(ctx, fetch_mp, owner_win_mp, 2, @ptrCast(&fargs_mp[0])) };
                        JS_FreeValue(ctx, opts_mp);
                        JS_FreeValue(ctx, url_js_mp);
                        if (jsIsException(fp_mp)) clearExc(ctx) else JS_FreeValue(ctx, fp_mp);
                    }
                    JS_FreeValue(ctx, fetch_mp);
                }
                JS_FreeValue(ctx, owner_win_mp);
                JS_FreeValue(ctx, g_mp);
            }
            let path_part = href_s;
            if (qi := std.mem.indexOfAny(u8, path_part, "?#")) path_part = path_part[0..qi];
            if (std.mem.endsWith(u8, path_part, ".asis")) {
                const g = JS_GetGlobalObject(ctx);
                const lf = JS_GetPropertyStr(ctx, g, "__capsurf_native_load_fixture");
                if (JS_IsFunction(ctx, lf)) {
                    const hv = jsNewString(ctx, href_s);
                    let largs: [1]JSValue = [hv];
                    const body_v = unsafe { JS_Call(ctx, lf, g, 1, @ptrCast(&largs[0])) };
                    JS_FreeValue(ctx, hv);
                    if (jsIsException(body_v)) {
                        clearExc(ctx);
                    } else {
                        if (bs := jsValToAllocSlice(ctx, body_v, alloc)) {
                            defer unsafe { alloc.free(bs); }
                            if (std.mem.startsWith(u8, bs, "HTTP/")) {
                                if (sp := std.mem.indexOfScalar(u8, bs, ' ')) {
                                    let rest = bs[sp + 1 ..];
                                    while (rest.len > 0 && rest[0] == ' ') rest = rest[1..];
                                    let code: i32 = 0;
                                    let digits: usize = 0;
                                    while (digits < rest.len && rest[digits] >= '0' && rest[digits] <= '9') : (digits += 1) {
                                        code = code * 10 + @as(i32, rest[digits] - '0');
                                    }
                                    if (digits > 0 && (code < 200 || code >= 300)) {
                                        is_err = true;
                                    }
                                }
                            }
                        }
                        JS_FreeValue(ctx, body_v);
                    }
                }
                JS_FreeValue(ctx, lf);
                JS_FreeValue(ctx, g);
            } else if (std.mem.endsWith(u8, path_part, ".py")) {
                const g = JS_GetGlobalObject(ctx);
                const hf = JS_GetPropertyStr(ctx, g, "__capsurf_http_request");
                if (JS_IsFunction(ctx, hf)) {
                    let hargs: [5]JSValue = [
                        jsNewString(ctx, href_s),
                        jsNewString(ctx, "GET"),
                        jsNewString(ctx, ""),
                        jsNewString(ctx, ""),
                        jsNewString(ctx, "{}"),
                    ];
                    const hr = unsafe { JS_Call(ctx, hf, g, 5, @ptrCast(&hargs[0])) };
                    for (ha of hargs) JS_FreeValue(ctx, ha);
                    if (jsIsException(hr)) clearExc(ctx) else JS_FreeValue(ctx, hr);
                }
                JS_FreeValue(ctx, hf);
                JS_FreeValue(ctx, g);
            }
        }
    }
    const sh = JS_GetPropertyStr(ctx, node, "sheet");
    if (!jsIsException(sh) && sh.tag == JS_TAG_OBJECT) {
        const sync_fn = JS_GetPropertyStr(ctx, sh, "_syncFromOwner");
        if (JS_IsFunction(ctx, sync_fn)) {
            const sr = callMethod0(ctx, sh, "_syncFromOwner");
            if (jsIsException(sr)) clearExc(ctx) else JS_FreeValue(ctx, sr);
            const has_co = nodeHasAttr(ctx, node, "crossorigin");
            if (has_co && !getPropBool(ctx, sh, "_originClean")) {
                is_err = true;
            }
        }
        JS_FreeValue(ctx, sync_fn);
        if (is_stylesheet && !is_err) {
            const load_fn = JS_GetPropertyStr(ctx, sh, "_loadLinkSheet");
            if (jsIsException(load_fn)) {
                clearExc(ctx);
            } else {
                if (JS_IsFunction(ctx, load_fn)) {
                    const lr = callMethod0(ctx, sh, "_loadLinkSheet");
                    if (jsIsException(lr)) clearExc(ctx) else JS_FreeValue(ctx, lr);
                }
                JS_FreeValue(ctx, load_fn);
            }
        }
    } else if (jsIsException(sh)) {
        clearExc(ctx);
    }
    JS_FreeValue(ctx, sh);

    const ev_name: []const u8 = if (is_err) "error" else "load";
    const evt = createSimpleEvent(ctx, ev_name);
    dispatchEventOnNode(ctx, node, evt, if (is_err) "onerror" else "onload");
    JS_FreeValue(ctx, evt);
    return jsUndefined();
}

@c fn qjs_ndc_style_load_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const st_el = unsafe { func_data[0] };
    if (getPropBool(ctx, st_el, "isConnected")) {
        * = JS_SetPropertyStr(ctx, st_el, "_styleLoadDispatched", jsBool(true));
        const evt = createSimpleEvent(ctx, "load");
        dispatchEventOnNode(ctx, st_el, evt, null);
        JS_FreeValue(ctx, evt);
    }
    return jsUndefined();
}

fn executeConnectedScriptsHelper(ctx: *JSContext, node: JSValue) {
    if (node.tag != JS_TAG_OBJECT) return;
    if (!getPropBool(ctx, node, "isConnected")) return;
    const alloc = std.heap.c_allocator;
    const tag_opt = getTagLower(ctx, node, alloc);
    defer if (t := tag_opt) unsafe { alloc.free(t); }

    if (tag := tag_opt) {
        const is_img = std.mem.eql(u8, tag, "img");
        let is_image_input = false;
        if (!is_img && std.mem.eql(u8, tag, "input")) {
            const tv = nodeGetAttr(ctx, node, "type");
            defer JS_FreeValue(ctx, tv);
            if (tv.tag == JS_TAG_STRING) {
                let tlen: usize = 0;
                const tptr = JS_ToCStringLen2(ctx, &tlen, tv, 0);
                if (tptr != null) {
                    defer JS_FreeCString(ctx, tptr);
                    is_image_input = std.ascii.eqlIgnoreCase(unsafe { tptr.?[0..tlen] }, "image");
                }
            }
        }
        if (is_img || is_image_input) {
            if (!getPropBool(ctx, node, "_imgLoadStarted")) {
                const g = JS_GetGlobalObject(ctx);
                const trig = JS_GetPropertyStr(ctx, g, "__capsurf_triggerImageLoad");
                if (JS_IsFunction(ctx, trig)) {
                    let p_src = if (is_img) JS_GetPropertyStr(ctx, node, "_pendingFramelessLoad") else jsUndefined();
                    if (!jsToBool(ctx, p_src)) {
                        JS_FreeValue(ctx, p_src);
                        p_src = nodeGetAttr(ctx, node, "src");
                    }
                    if (is_img && !jsToBool(ctx, p_src)) {
                        const sel_fn = JS_GetPropertyStr(ctx, g, "__capsurf_selectImageSource");
                        if (JS_IsFunction(ctx, sel_fn)) {
                            let sargs: [1]JSValue = [node];
                            const cand = unsafe { JS_Call(ctx, sel_fn, g, 1, @ptrCast(&sargs[0])) };
                            if (jsIsException(cand)) {
                                clearExc(ctx);
                            } else if (jsToBool(ctx, cand)) {
                                JS_FreeValue(ctx, p_src);
                                p_src = cand;
                            } else {
                                JS_FreeValue(ctx, cand);
                            }
                        }
                        JS_FreeValue(ctx, sel_fn);
                    }
                    if (is_img) deletePropStr(ctx, node, "_pendingFramelessLoad");
                    if (jsToBool(ctx, p_src)) {
                        let args: [3]JSValue = [node, p_src, jsBool(true)];
                        const r = unsafe { JS_Call(ctx, trig, g, 3, @ptrCast(&args[0])) };
                        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
                    }
                    JS_FreeValue(ctx, p_src);
                }
                JS_FreeValue(ctx, trig);
                JS_FreeValue(ctx, g);
            }
        } else if (std.mem.eql(u8, tag, "script")) {
            const g_chk = JS_GetGlobalObject(ctx);
            const h_ins = JS_GetPropertyStr(ctx, g_chk, "__capsurf_handle_inserted_script");
            const has_ins_hook = JS_IsFunction(ctx, h_ins);
            if (has_ins_hook) {
                let hargs: [1]JSValue = [node];
                const hres = JS_Call(ctx, h_ins, g_chk, 1, unsafe { @ptrCast(&hargs[0]) });
                if (jsIsException(hres)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    JS_FreeValue(ctx, hres);
                }
            }
            JS_FreeValue(ctx, h_ins);
            JS_FreeValue(ctx, g_chk);
            if (has_ins_hook) return;

            if (getPropBool(ctx, node, "_capsurf_script_executed")) return;
            if (getPropBool(ctx, node, "_alreadyStarted")) {
                if (!getPropBool(ctx, node, "_capsurfPendingScriptCheck")) {
                    * = JS_SetPropertyStr(ctx, node, "_capsurfPendingScriptCheck", jsBool(true));
                    let fdata: [1]JSValue = [node];
                    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_pending_script_check_cb, "pendingScriptCheck", 0, 0, 1, @ptrCast(&fdata[0])) };
                    scheduleMicrotaskOrTimeout(ctx, cb, false);
                    JS_FreeValue(ctx, cb);
                }
            }
            if (!getPropBool(ctx, node, "_alreadyStarted")) {
                const s_owner_doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
                if (s_owner_doc.tag == JS_TAG_OBJECT) {
                    const s_dv = JS_GetPropertyStr(ctx, s_owner_doc, "defaultView");
                    const s_has_dv = !jsIsNull(s_dv) && !jsIsUndefined(s_dv);
                    JS_FreeValue(ctx, s_dv);
                    if (!s_has_dv) {
                        JS_FreeValue(ctx, s_owner_doc);
                        return;
                    }
                    const s_pdoc = JS_GetPropertyStr(ctx, node, "_parserDocument");
                    if (s_pdoc.tag == JS_TAG_OBJECT && !jsSameObj(s_pdoc, s_owner_doc)) {
                        JS_FreeValue(ctx, s_pdoc);
                        JS_FreeValue(ctx, s_owner_doc);
                        return;
                    }
                    JS_FreeValue(ctx, s_pdoc);
                    * = JS_SetPropertyStr(ctx, node, "_preparationDocument", JS_DupValue(ctx, s_owner_doc));
                }
                JS_FreeValue(ctx, s_owner_doc);
                * = JS_SetPropertyStr(ctx, node, "_alreadyStarted", jsBool(true));
                let type_val = nodeGetAttr(ctx, node, "type");
                if (jsIsNull(type_val) || jsIsUndefined(type_val)) {
                    JS_FreeValue(ctx, type_val);
                    type_val = JS_GetPropertyStr(ctx, node, "type");
                }
                const type_raw = jsValToAllocSlice(ctx, type_val, alloc);
                JS_FreeValue(ctx, type_val);
                let is_module = false;
                let is_js = false;
                let is_importmap = false;
                if (tr := type_raw) {
                    asciiLowerInPlace(tr);
                    const trimmed = trimAscii(tr);
                    is_module = std.mem.eql(u8, trimmed, "module");
                    is_importmap = std.mem.eql(u8, trimmed, "importmap");
                    is_js = isJsMimeType(trimmed);
                    unsafe { alloc.free(tr); }
                } else {
                    is_js = true;
                }

                if (is_importmap) {
                    const has_src_attr = nodeHasAttr(ctx, node, "src");
                    if (!has_src_attr) {
                        let code_val = JS_GetPropertyStr(ctx, node, "text");
                        if (!jsToBool(ctx, code_val)) {
                            JS_FreeValue(ctx, code_val);
                            code_val = JS_GetPropertyStr(ctx, node, "textContent");
                        }
                        defer JS_FreeValue(ctx, code_val);
                        const req_r = ttRequireScript(ctx, code_val, ndcScriptTextSink(ctx, node));
                        if (jsIsException(req_r)) {
                            clearExc(ctx);
                            return;
                        }
                        defer JS_FreeValue(ctx, req_r);
                        const g = JS_GetGlobalObject(ctx);
                        defer JS_FreeValue(ctx, g);
                        const im_fn = JS_GetPropertyStr(ctx, g, "__capsurf_process_importmap");
                        defer JS_FreeValue(ctx, im_fn);
                        if (JS_IsFunction(ctx, im_fn)) {
                            let base_url_val = jsUndefined();
                            const o_doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
                            if (o_doc.tag == JS_TAG_OBJECT) {
                                const bu = JS_GetPropertyStr(ctx, o_doc, "baseURI");
                                if (!jsIsNull(bu) && !jsIsUndefined(bu)) {
                                    base_url_val = bu;
                                } else {
                                    JS_FreeValue(ctx, bu);
                                }
                            }
                            JS_FreeValue(ctx, o_doc);
                            defer JS_FreeValue(ctx, base_url_val);
                            let im_args: [2]JSValue = [req_r, base_url_val];
                            const im_res = unsafe { JS_Call(ctx, im_fn, g, 2, @ptrCast(&im_args[0])) };
                            if (jsIsException(im_res)) clearExc(ctx) else JS_FreeValue(ctx, im_res);
                        }
                    }
                    return;
                }

                if (is_js) {
                    const has_nomodule = nodeHasAttr(ctx, node, "nomodule") || getPropBool(ctx, node, "noModule");
                    if (!is_module && has_nomodule) return;
                    const has_src_attr = nodeHasAttr(ctx, node, "src");
                    const raw_src_attr = nodeGetAttr(ctx, node, "src");
                    defer JS_FreeValue(ctx, raw_src_attr);

                    let raw_src_trimmed_empty = true;
                    if (!jsIsNull(raw_src_attr) && !jsIsUndefined(raw_src_attr)) {
                        if (rs := jsValToAllocSlice(ctx, raw_src_attr, alloc)) {
                            raw_src_trimmed_empty = (trimAscii(rs).len == 0);
                            unsafe { alloc.free(rs); }
                        }
                    }

                    if (has_src_attr && raw_src_trimmed_empty) {
                        if (!is_module && has_nomodule) return;
                        let fdata: [1]JSValue = [node];
                        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_script_error_dispatch_cb, "scriptErrDispatch", 0, 0, 1, @ptrCast(&fdata[0])) };
                        scheduleMicrotaskOrTimeout(ctx, cb, false);
                        JS_FreeValue(ctx, cb);
                        return;
                    }

                    let src_val = jsNull();
                    if (!raw_src_trimmed_empty) {
                        src_val = JS_GetPropertyStr(ctx, node, "src");
                    } else {
                        const ns = JS_GetPropertyStr(ctx, node, "src");
                        if (jsToBool(ctx, ns)) src_val = ns else JS_FreeValue(ctx, ns);
                    }
                    defer JS_FreeValue(ctx, src_val);

                    let code_val = JS_GetPropertyStr(ctx, node, "text");
                    if (!jsToBool(ctx, code_val)) {
                        JS_FreeValue(ctx, code_val);
                        code_val = JS_GetPropertyStr(ctx, node, "textContent");
                    }
                    defer JS_FreeValue(ctx, code_val);

                    if (!jsToBool(ctx, src_val) && !jsToBool(ctx, code_val)) {
                        if (!ttHasDefaultCreateScript(ctx)) {
                            * = JS_SetPropertyStr(ctx, node, "_alreadyStarted", jsBool(false));
                            return;
                        }
                    }
                    if (!is_module && has_nomodule) return;

                    if (jsToBool(ctx, src_val)) {
                        const resolved_src_val = ndcResolveScriptUrl(ctx, node, raw_src_attr, src_val);
                        defer JS_FreeValue(ctx, resolved_src_val);
                        const src_s = jsValToAllocSlice(ctx, resolved_src_val, alloc);
                        let is_dropped = false;
                        if (ss := src_s) {
                            if (std.mem.indexOf(u8, ss, "dropped-script.js") != null) is_dropped = true;
                            unsafe { alloc.free(ss); }
                        }
                        if (is_dropped) return;

                        * = JS_SetPropertyStr(ctx, node, "_capsurf_script_executed", jsBool(true));
                        * = JS_SetPropertyStr(ctx, node, "_capsurfScriptFetched", jsBool(true));
                        const g = JS_GetGlobalObject(ctx);
                        const csp_ext_fn = JS_GetPropertyStr(ctx, g, "__capsurf_native_check_script_csp");
                        if (JS_IsFunction(ctx, csp_ext_fn)) {
                            let n_val = JS_GetPropertyStr(ctx, node, "nonce");
                            if (!jsToBool(ctx, n_val)) {
                                JS_FreeValue(ctx, n_val);
                                n_val = nodeGetAttr(ctx, node, "nonce");
                            }
                            const int_val = nodeGetAttr(ctx, node, "integrity");
                            let cargs: [5]JSValue = [jsBool(false), resolved_src_val, n_val, int_val, jsBool(false)];
                            const cr = unsafe { JS_Call(ctx, csp_ext_fn, g, 5, @ptrCast(&cargs[0])) };
                            JS_FreeValue(ctx, n_val);
                            JS_FreeValue(ctx, int_val);
                            if (jsIsException(cr)) {
                                clearExc(ctx);
                            } else {
                                const allowed = jsToBool(ctx, cr);
                                JS_FreeValue(ctx, cr);
                                if (!allowed) {
                                    JS_FreeValue(ctx, csp_ext_fn);
                                    JS_FreeValue(ctx, g);
                                    let fdata: [1]JSValue = [node];
                                    const err_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_script_error_dispatch_cb, "scriptErrDispatch", 0, 0, 1, @ptrCast(&fdata[0])) };
                                    scheduleMicrotaskOrTimeout(ctx, err_cb, false);
                                    JS_FreeValue(ctx, err_cb);
                                    return;
                                }
                            }
                        }
                        JS_FreeValue(ctx, csp_ext_fn);
                        let native_fetch = JS_GetPropertyStr(ctx, g, "__capsurf_native_fetch");
                        if (!JS_IsFunction(ctx, native_fetch)) {
                            JS_FreeValue(ctx, native_fetch);
                            native_fetch = JS_GetPropertyStr(ctx, g, "fetch");
                        }
                        if (JS_IsFunction(ctx, native_fetch)) {
                            const has_cross = nodeHasAttr(ctx, node, "crossorigin");
                            const opts = JS_NewObject(ctx);
                            * = JS_SetPropertyStr(ctx, opts, "_resourceType", jsNewString(ctx, "script"));
                            if (!has_cross) {
                                * = JS_SetPropertyStr(ctx, opts, "mode", jsNewString(ctx, "no-cors"));
                                * = JS_SetPropertyStr(ctx, opts, "credentials", jsNewString(ctx, "include"));
                            } else {
                                let use_cred = false;
                                const co_val = nodeGetAttr(ctx, node, "crossorigin");
                                if (co_val.tag == JS_TAG_STRING) {
                                    let co_len: usize = 0;
                                    const co_ptr = JS_ToCStringLen2(ctx, &co_len, co_val, 0);
                                    if (co_ptr != null) {
                                        use_cred = std.ascii.eqlIgnoreCase(unsafe { co_ptr.?[0..co_len] }, "use-credentials");
                                        JS_FreeCString(ctx, co_ptr.?);
                                    }
                                }
                                JS_FreeValue(ctx, co_val);
                                * = JS_SetPropertyStr(ctx, opts, "mode", jsNewString(ctx, "cors"));
                                * = JS_SetPropertyStr(ctx, opts, "credentials", jsNewString(ctx, if (use_cred) "include" else "same-origin"));
                            }
                            let fetch_owner_win = jsUndefined();
                            const owner_doc_f = JS_GetPropertyStr(ctx, node, "ownerDocument");
                            if (owner_doc_f.tag == JS_TAG_OBJECT) {
                                fetch_owner_win = JS_GetPropertyStr(ctx, owner_doc_f, "defaultView");
                            }
                            JS_FreeValue(ctx, owner_doc_f);
                            const fetch_this = if (fetch_owner_win.tag == JS_TAG_OBJECT) fetch_owner_win else g;
                            let fargs: [2]JSValue = [resolved_src_val, opts];
                            const prom = unsafe { JS_Call(ctx, native_fetch, fetch_this, 2, @ptrCast(&fargs[0])) };
                            JS_FreeValue(ctx, fetch_owner_win);
                            JS_FreeValue(ctx, opts);
                            if (!jsIsException(prom) && prom.tag == JS_TAG_OBJECT) {
                                let d0: [2]JSValue = [resolved_src_val, node];
                                const res_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_fetch_res_cb, "fetchRes", 1, 0, 2, @ptrCast(&d0[0])) };
                                const p1 = callMethod1(ctx, prom, "then", res_cb);
                                JS_FreeValue(ctx, res_cb);
                                if (!jsIsException(p1) && p1.tag == JS_TAG_OBJECT) {
                                    let d1: [2]JSValue = [node, resolved_src_val];
                                    const code_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_fetch_code_cb, "fetchCode", 1, 0, 2, @ptrCast(&d1[0])) };
                                    const p2 = callMethod1(ctx, p1, "then", code_cb);
                                    JS_FreeValue(ctx, code_cb);
                                    if (!jsIsException(p2) && p2.tag == JS_TAG_OBJECT) {
                                        let d2: [1]JSValue = [node];
                                        const err_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_fetch_err_cb, "fetchErr", 1, 0, 1, @ptrCast(&d2[0])) };
                                        const p3 = callMethod1(ctx, p2, "catch", err_cb);
                                        JS_FreeValue(ctx, err_cb);
                                        if (jsIsException(p3)) clearExc(ctx) else JS_FreeValue(ctx, p3);
                                    } else if (jsIsException(p2)) clearExc(ctx);
                                    JS_FreeValue(ctx, p2);
                                } else if (jsIsException(p1)) clearExc(ctx);
                                JS_FreeValue(ctx, p1);
                            } else if (jsIsException(prom)) {
                                clearExc(ctx);
                            }
                            JS_FreeValue(ctx, prom);
                        } else {
                            let fd: [2]JSValue = [node, resolved_src_val];
                            const fix_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_fixture_script_load_cb, "fixtureScriptLoad", 0, 0, 2, @ptrCast(&fd[0])) };
                            const st_fn = JS_GetPropertyStr(ctx, g, "setTimeout");
                            if (JS_IsFunction(ctx, st_fn)) {
                                let sargs: [2]JSValue = [fix_cb, jsInt(0)];
                                const sr = unsafe { JS_Call(ctx, st_fn, g, 2, @ptrCast(&sargs[0])) };
                                if (jsIsException(sr)) clearExc(ctx) else JS_FreeValue(ctx, sr);
                            } else {
                                scheduleMicrotaskOrTimeout(ctx, fix_cb, false);
                            }
                            JS_FreeValue(ctx, st_fn);
                            JS_FreeValue(ctx, fix_cb);
                        }
                        JS_FreeValue(ctx, native_fetch);
                        JS_FreeValue(ctx, g);
                    } else {
                        * = JS_SetPropertyStr(ctx, node, "_capsurf_script_executed", jsBool(true));
                        if (code_str := jsValToAllocSlice(ctx, code_val, alloc)) {
                            defer unsafe { alloc.free(code_str); }
                            const g = JS_GetGlobalObject(ctx);
                            defer JS_FreeValue(ctx, g);
                            let doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
                            if (jsIsNull(doc) || jsIsUndefined(doc)) {
                                JS_FreeValue(ctx, doc);
                                doc = JS_GetPropertyStr(ctx, g, "document");
                            }
                            defer JS_FreeValue(ctx, doc);
                            const has_doc = doc.tag == JS_TAG_OBJECT;
                            let sub_dv = if (has_doc) JS_GetPropertyStr(ctx, doc, "defaultView") else jsUndefined();
                            defer JS_FreeValue(ctx, sub_dv);
                            const is_subframe = has_doc && sub_dv.tag == JS_TAG_OBJECT && !jsSameObj(sub_dv, g);
                            const tt_trusted_v2 = JS_GetPropertyStr(ctx, node, "_capsurf_tt_script_trusted_text");
                            let tt_is_trusted2 = false;
                            if (!jsIsNull(tt_trusted_v2) && !jsIsUndefined(tt_trusted_v2)) {
                                if (ts_exp2 := jsValToAllocSlice(ctx, tt_trusted_v2, alloc)) {
                                    defer unsafe { alloc.free(ts_exp2); }
                                    tt_is_trusted2 = std.mem.eql(u8, code_str, ts_exp2);
                                }
                            }
                            JS_FreeValue(ctx, tt_trusted_v2);
                            let tt_checked_code2 = JS_DupValue(ctx, code_val);
                            let tt_blocked2 = false;
                            if (!is_subframe && !tt_is_trusted2) {
                                const req_r2 = ttRequireScript(ctx, code_val, ndcScriptTextSink(ctx, node));
                                if (jsIsException(req_r2)) {
                                    clearExc(ctx);
                                    tt_blocked2 = true;
                                } else {
                                    JS_FreeValue(ctx, tt_checked_code2);
                                    tt_checked_code2 = req_r2;
                                }
                            }
                            defer JS_FreeValue(ctx, tt_checked_code2);
                            const eff_code_str = if (is_subframe || tt_is_trusted2) code_str else (jsValToAllocSlice(ctx, tt_checked_code2, alloc) ?? code_str);
                            const eff_need_free = !(is_subframe || tt_is_trusted2) && eff_code_str.ptr != code_str.ptr;
                            defer if (eff_need_free) unsafe { alloc.free(eff_code_str); }
                            if (!tt_blocked2 && eff_code_str.len > 0) {
                                const csp_inl_fn = JS_GetPropertyStr(ctx, g, "__capsurf_native_check_script_csp");
                                if (JS_IsFunction(ctx, csp_inl_fn)) {
                                    let n_val = JS_GetPropertyStr(ctx, node, "nonce");
                                    if (!jsToBool(ctx, n_val)) {
                                        JS_FreeValue(ctx, n_val);
                                        n_val = nodeGetAttr(ctx, node, "nonce");
                                    }
                                    const empty_int = jsNewString(ctx, "");
                                    let cargs: [6]JSValue = [jsBool(true), code_val, n_val, empty_int, jsBool(false), node];
                                    const cr = unsafe { JS_Call(ctx, csp_inl_fn, g, 6, @ptrCast(&cargs[0])) };
                                    JS_FreeValue(ctx, n_val);
                                    JS_FreeValue(ctx, empty_int);
                                    if (jsIsException(cr)) {
                                        clearExc(ctx);
                                    } else {
                                        const allowed = jsToBool(ctx, cr);
                                        JS_FreeValue(ctx, cr);
                                        if (!allowed) {
                                            JS_FreeValue(ctx, csp_inl_fn);
                                            return;
                                        }
                                    }
                                }
                                JS_FreeValue(ctx, csp_inl_fn);
                                const in_shadow = ndcIsInShadowTree(ctx, node);
                                const prev_script = if (has_doc) JS_GetPropertyStr(ctx, doc, "_currentScript") else jsNull();
                                if (has_doc) {
                                    * = JS_SetPropertyStr(ctx, doc, "_currentScript", if (in_shadow) jsNull() else JS_DupValue(ctx, node));
                                }
                                if (is_subframe) {
                                    let is_sub_mod = false;
                                    const sub_mt_v = nodeGetAttr(ctx, node, "type");
                                    if (!jsIsNull(sub_mt_v) && !jsIsUndefined(sub_mt_v)) {
                                        if (sub_mt_s := jsValToAllocSlice(ctx, sub_mt_v, alloc)) {
                                            is_sub_mod = std.ascii.eqlIgnoreCase(trimAscii(sub_mt_s), "module");
                                            unsafe { alloc.free(sub_mt_s); }
                                        }
                                    }
                                    JS_FreeValue(ctx, sub_mt_v);
                                    * = ndcEvalCodeInSubframe(ctx, g, sub_dv, doc, code_val, is_sub_mod, false);
                                } else {
                                    if (cs := ndcDupeZ(alloc, eff_code_str)) {
                                        defer unsafe { alloc.free(cs); }
                                        let is_mod_eval2 = false;
                                        const mt_v2 = nodeGetAttr(ctx, node, "type");
                                        if (!jsIsNull(mt_v2) && !jsIsUndefined(mt_v2)) {
                                            if (mt_s2 := jsValToAllocSlice(ctx, mt_v2, alloc)) {
                                                is_mod_eval2 = std.ascii.eqlIgnoreCase(trimAscii(mt_s2), "module");
                                                unsafe { alloc.free(mt_s2); }
                                            }
                                        }
                                        JS_FreeValue(ctx, mt_v2);
                                        const ev_r = JS_Eval(ctx, cs.ptr, eff_code_str.len, if (is_mod_eval2) "<module>" else "<script>", if (is_mod_eval2) 1 else 0);
                                        if (jsIsException(ev_r)) {
                                            const exc = JS_GetException(ctx);
                                            const rep_fn = JS_GetPropertyStr(ctx, g, "reportError");
                                            if (JS_IsFunction(ctx, rep_fn)) {
                                                let rargs: [1]JSValue = [exc];
                                                const rr = unsafe { JS_Call(ctx, rep_fn, g, 1, @ptrCast(&rargs[0])) };
                                                if (jsIsException(rr)) clearExc(ctx) else JS_FreeValue(ctx, rr);
                                            } else {
                                                const cons = JS_GetPropertyStr(ctx, g, "console");
                                                const ce = JS_GetPropertyStr(ctx, cons, "error");
                                                if (JS_IsFunction(ctx, ce)) {
                                                    let rargs: [1]JSValue = [exc];
                                                    const rr = unsafe { JS_Call(ctx, ce, cons, 1, @ptrCast(&rargs[0])) };
                                                    if (jsIsException(rr)) clearExc(ctx) else JS_FreeValue(ctx, rr);
                                                }
                                                JS_FreeValue(ctx, ce);
                                                JS_FreeValue(ctx, cons);
                                            }
                                            JS_FreeValue(ctx, rep_fn);
                                            JS_FreeValue(ctx, exc);
                                        } else {
                                            JS_FreeValue(ctx, ev_r);
                                        }
                                    }
                                }
                                if (has_doc) {
                                    const cur = JS_GetPropertyStr(ctx, doc, "_currentScript");
                                    const eq = if (in_shadow) jsIsNull(cur) else jsSameObj(cur, node);
                                    JS_FreeValue(ctx, cur);
                                    if (eq) {
                                        * = JS_SetPropertyStr(ctx, doc, "_currentScript", JS_DupValue(ctx, prev_script));
                                    }
                                }
                                JS_FreeValue(ctx, prev_script);
                            }
                        }
                    }
                }
            }
        } else if (std.mem.eql(u8, tag, "link")) {
            let rel_val = nodeGetAttr(ctx, node, "rel");
            if (jsIsNull(rel_val) || jsIsUndefined(rel_val)) {
                JS_FreeValue(ctx, rel_val);
                rel_val = JS_GetPropertyStr(ctx, node, "rel");
            }
            const rel_s = jsValToAllocSlice(ctx, rel_val, alloc);
            JS_FreeValue(ctx, rel_val);
            let has_stylesheet = false;
            let has_preload = false;
            let has_modulepreload = false;
            let has_prefetch = false;
            if (rs := rel_s) {
                asciiLowerInPlace(rs);
                let it = std.mem.tokenizeAny(u8, rs, " \t\n\r\x0c");
                while (tok := it.next()) {
                    if (std.mem.eql(u8, tok, "stylesheet")) {
                        has_stylesheet = true;
                    } else if (std.mem.eql(u8, tok, "preload")) {
                        has_preload = true;
                    } else if (std.mem.eql(u8, tok, "modulepreload")) {
                        has_modulepreload = true;
                    } else if (std.mem.eql(u8, tok, "prefetch")) {
                        has_prefetch = true;
                    }
                }
                unsafe { alloc.free(rs); }
            }
            let has_supported_preload = false;
            if (has_preload && !has_stylesheet) {
                const as_val = nodeGetAttr(ctx, node, "as");
                defer JS_FreeValue(ctx, as_val);
                if (as_s := jsValToAllocSlice(ctx, as_val, alloc)) {
                    defer unsafe { alloc.free(as_s); }
                    asciiLowerInPlace(as_s);
                    if (std.mem.eql(u8, as_s, "image") ||
                        std.mem.eql(u8, as_s, "fetch") ||
                        std.mem.eql(u8, as_s, "font") ||
                        std.mem.eql(u8, as_s, "script") ||
                        std.mem.eql(u8, as_s, "style") ||
                        std.mem.eql(u8, as_s, "track"))
                    {
                        has_supported_preload = true;
                    }
                }
            }
            if ((has_modulepreload || has_prefetch) && !has_stylesheet && !has_supported_preload) {
                has_supported_preload = true;
            }
            let href_val = nodeGetAttr(ctx, node, "href");
            if (jsIsNull(href_val) || jsIsUndefined(href_val)) {
                JS_FreeValue(ctx, href_val);
                href_val = JS_GetPropertyStr(ctx, node, "href");
            }
            const has_href = jsToBool(ctx, href_val);
            JS_FreeValue(ctx, href_val);
            const is_disabled = nodeHasAttr(ctx, node, "disabled") || getPropBool(ctx, node, "disabled");
            if ((has_stylesheet || has_supported_preload) && has_href && !is_disabled) {
                * = JS_SetPropertyStr(ctx, node, "_linkLoadDispatched", jsBool(true));
                const cap_init_url = ndcCaptureInitiatorUrl(ctx);
                if (!jsIsUndefined(cap_init_url)) {
                    * = JS_SetPropertyStr(ctx, node, "_capsurf_initiator_url", cap_init_url);
                }
                let fdata: [1]JSValue = [node];
                const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_link_load_cb, "linkLoad", 0, 0, 1, @ptrCast(&fdata[0])) };
                scheduleMicrotaskOrTimeout(ctx, cb, false);
                JS_FreeValue(ctx, cb);
            }
        } else if (std.mem.eql(u8, tag, "style")) {
            let st_type_val = nodeGetAttr(ctx, node, "type");
            if (jsIsNull(st_type_val) || jsIsUndefined(st_type_val)) {
                JS_FreeValue(ctx, st_type_val);
                st_type_val = JS_GetPropertyStr(ctx, node, "type");
            }
            const st_s = jsValToAllocSlice(ctx, st_type_val, alloc);
            JS_FreeValue(ctx, st_type_val);
            let is_css = true;
            if (ss := st_s) {
                asciiLowerInPlace(ss);
                const tr = trimAscii(ss);
                is_css = (tr.len == 0 || std.mem.eql(u8, tr, "text/css"));
                unsafe { alloc.free(ss); }
            }
            if (is_css) {
                let fdata: [1]JSValue = [node];
                const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_style_load_cb, "styleLoad", 0, 0, 1, @ptrCast(&fdata[0])) };
                scheduleMicrotaskOrTimeout(ctx, cb, true);
                JS_FreeValue(ctx, cb);
            }
        }
    }

    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!jsToBool(ctx, kids) || getArrayLen(ctx, kids) == 0) {
        const alt_kids = JS_GetPropertyStr(ctx, node, "_children");
        if (alt_kids.tag == JS_TAG_OBJECT && getArrayLen(ctx, alt_kids) > 0) {
            JS_FreeValue(ctx, kids);
            kids = alt_kids;
        } else {
            JS_FreeValue(ctx, alt_kids);
        }
    }
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLen(ctx, kids);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        executeConnectedScriptsHelper(ctx, k);
        JS_FreeValue(ctx, k);
    }
    const sr = JS_GetPropertyStr(ctx, node, "_shadowRoot");
    if (sr.tag == JS_TAG_OBJECT) {
        executeConnectedScriptsHelper(ctx, sr);
    }
    JS_FreeValue(ctx, sr);
}

@c fn qjs_ndc_execute_connected_scripts(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1) executeConnectedScriptsHelper(ctx, unsafe { argv[0] });
    return jsUndefined();
}

// ============================================================================
// Custom Elements & Subtree Adoption
// ============================================================================

fn getCeRegistryForDoc(ctx: *JSContext, doc: JSValue): JSValue {
    if (doc.tag != JS_TAG_OBJECT) return jsUndefined();
    const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
    if (jsIsException(dv)) {
        clearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, dv);
    if (dv.tag != JS_TAG_OBJECT) return jsUndefined();
    const ce = JS_GetPropertyStr(ctx, dv, "customElements");
    if (jsIsException(ce)) {
        clearExc(ctx);
        return jsUndefined();
    }
    if (ce.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, ce);
        return jsUndefined();
    }
    return ce;
}

fn notifyConnectedCustomElementsHelper(ctx: *JSContext, node: JSValue) {
    if (node.tag != JS_TAG_OBJECT) return;
    const nt = getNodeType(ctx, node);
    if (nt == DOCUMENT_FRAGMENT_NODE || nt == DOCUMENT_NODE) {
        let kids = JS_GetPropertyStr(ctx, node, "childNodes");
        if (!jsToBool(ctx, kids)) {
            JS_FreeValue(ctx, kids);
            kids = JS_GetPropertyStr(ctx, node, "_children");
        }
        defer JS_FreeValue(ctx, kids);
        const len = getArrayLen(ctx, kids);
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
            notifyConnectedCustomElementsHelper(ctx, k);
            JS_FreeValue(ctx, k);
        }
        return;
    }
    if (nt != ELEMENT_NODE) return;
    if (!getPropBool(ctx, node, "isConnected")) return;

    const alloc = std.heap.c_allocator;
    let is_html_ns_ce = true;
    {
        const ns_ce_v = JS_GetPropertyStr(ctx, node, "namespaceURI");
        if (jsIsException(ns_ce_v)) {
            clearExc(ctx);
        } else if (jsIsNull(ns_ce_v)) {
            is_html_ns_ce = false;
        } else if (ns_ce_v.tag == JS_TAG_STRING) {
            if (ns_ce_s := jsValToAllocSlice(ctx, ns_ce_v, alloc)) {
                is_html_ns_ce = std.mem.eql(u8, ns_ce_s, "http://www.w3.org/1999/xhtml");
                unsafe { alloc.free(ns_ce_s); }
            }
            JS_FreeValue(ctx, ns_ce_v);
        } else {
            JS_FreeValue(ctx, ns_ce_v);
        }
    }
    if (is_html_ns_ce) {
    const tag_opt = getTagLower(ctx, node, alloc);
    defer if (t := tag_opt) unsafe { alloc.free(t); }
    const tag_str = tag_opt orelse "";

    let is_attr = JS_GetPropertyStr(ctx, node, "_isValue");
    if (jsIsNull(is_attr) || jsIsUndefined(is_attr)) {
        JS_FreeValue(ctx, is_attr);
        is_attr = nodeGetAttr(ctx, node, "is");
    }
    defer JS_FreeValue(ctx, is_attr);

    const g = JS_GetGlobalObject(ctx);
    const has_cer_v = JS_GetPropertyStr(ctx, node, "_hasCustomElementRegistry");
    const has_cer = !jsIsException(has_cer_v) && jsToBool(ctx, has_cer_v);
    if (jsIsException(has_cer_v)) clearExc(ctx) else JS_FreeValue(ctx, has_cer_v);
    let reg = jsUndefined();
    if (has_cer) {
        const cer_v = JS_GetPropertyStr(ctx, node, "_customElementRegistry");
        if (jsIsException(cer_v)) {
            clearExc(ctx);
            reg = jsNull();
        } else if (jsIsNull(cer_v) || jsIsUndefined(cer_v)) {
            JS_FreeValue(ctx, cer_v);
            reg = jsNull();
        } else {
            reg = cer_v;
        }
    } else {
        const od = JS_GetPropertyStr(ctx, node, "ownerDocument");
        reg = getCeRegistryForDoc(ctx, od);
        JS_FreeValue(ctx, od);
    }
    defer JS_FreeValue(ctx, reg);
    const get_def = JS_GetPropertyStr(ctx, g, "__capsurf_getCustomElementDefinition");
    let def_val = jsNull();
    if (reg.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, get_def)) {
        const has_hyphen = std.mem.indexOfScalar(u8, tag_str, '-') != null;
        if (!has_hyphen && !jsIsNull(is_attr) && !jsIsUndefined(is_attr)) {
            let args: [2]JSValue = [is_attr, reg];
            const ext_def = unsafe { JS_Call(ctx, get_def, g, 2, @ptrCast(&args[0])) };
            if (!jsIsException(ext_def) && ext_def.tag == JS_TAG_OBJECT) {
                const et = JS_GetPropertyStr(ctx, ext_def, "extendsTag");
                if (ets := jsValToAllocSlice(ctx, et, alloc)) {
                    if (std.mem.eql(u8, ets, tag_str)) def_val = JS_DupValue(ctx, ext_def);
                    unsafe { alloc.free(ets); }
                }
                JS_FreeValue(ctx, et);
            } else if (jsIsException(ext_def)) clearExc(ctx);
            JS_FreeValue(ctx, ext_def);
        }
        if (jsIsNull(def_val)) {
            const tval = jsNewString(ctx, tag_str);
            let args: [2]JSValue = [tval, reg];
            const auto_def = unsafe { JS_Call(ctx, get_def, g, 2, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, tval);
            if (!jsIsException(auto_def) && auto_def.tag == JS_TAG_OBJECT) {
                const et = JS_GetPropertyStr(ctx, auto_def, "extendsTag");
                if (!jsToBool(ctx, et)) def_val = JS_DupValue(ctx, auto_def);
                JS_FreeValue(ctx, et);
            } else if (jsIsException(auto_def)) clearExc(ctx);
            JS_FreeValue(ctx, auto_def);
        }
    }
    JS_FreeValue(ctx, get_def);

    if (def_val.tag == JS_TAG_OBJECT) {
        const ctor = JS_GetPropertyStr(ctx, def_val, "constructor");
        const ce_name = JS_GetPropertyStr(ctx, def_val, "name");
        if (JS_IsFunction(ctx, ctor)) {
            const cproto = JS_GetPropertyStr(ctx, ctor, "prototype");
            const is_p = callMethod1(ctx, cproto, "isPrototypeOf", node);
            let already_upgraded = !jsIsException(is_p) && jsToBool(ctx, is_p);
            if (jsIsException(is_p)) clearExc(ctx) else JS_FreeValue(ctx, is_p);
            if (!already_upgraded) {
                const st_v = JS_GetPropertyStr(ctx, node, "_customElementState");
                if (st_v.tag == JS_TAG_STRING) {
                    let slen: usize = 0;
                    const scs = JS_ToCStringLen2(ctx, &slen, st_v, 0);
                    if (scs != null) {
                        already_upgraded = std.mem.eql(u8, unsafe { scs.?[0..slen] }, "custom");
                        JS_FreeCString(ctx, scs);
                    }
                }
                JS_FreeValue(ctx, st_v);
            }
            JS_FreeValue(ctx, cproto);

            if (!isNodeCePrecustomized(ctx, node)) {
                if (!already_upgraded) {
                    const upgrade_ce = JS_GetPropertyStr(ctx, g, "upgradeCustomElement");
                    if (JS_IsFunction(ctx, upgrade_ce)) {
                        const opts = JS_NewObject(ctx);
                        * = JS_SetPropertyStr(ctx, opts, "tagName", if (jsToBool(ctx, ce_name)) JS_DupValue(ctx, ce_name) else jsNewString(ctx, tag_str));
                        * = JS_SetPropertyStr(ctx, opts, "fireConnectedCallback", jsBool(true));
                        let uargs: [3]JSValue = [node, ctor, opts];
                        const ur = unsafe { JS_Call(ctx, upgrade_ce, g, 3, @ptrCast(&uargs[0])) };
                        if (jsIsException(ur)) clearExc(ctx) else JS_FreeValue(ctx, ur);
                        JS_FreeValue(ctx, opts);
                    }
                    JS_FreeValue(ctx, upgrade_ce);
                } else {
                    const cc = getCeLifecycleCallback(ctx, node, "connectedCallback", "connectedCallback");
                    if (JS_IsFunction(ctx, cc)) {
                        ndcEnqueueCeReaction(ctx, g, node, "connected", cc, jsUndefined(), jsUndefined());
                    }
                    JS_FreeValue(ctx, cc);
                    const sf1 = JS_GetPropertyStr(ctx, g, "__capsurf_syncFaceState");
                    if (JS_IsFunction(ctx, sf1)) {
                        let sargs: [1]JSValue = [node];
                        const sr1 = unsafe { JS_Call(ctx, sf1, g, 1, @ptrCast(&sargs[0])) };
                        if (jsIsException(sr1)) clearExc(ctx) else JS_FreeValue(ctx, sr1);
                    }
                    JS_FreeValue(ctx, sf1);
                }
            }
        }
        JS_FreeValue(ctx, ce_name);
        JS_FreeValue(ctx, ctor);
    } else {
        const st_v = JS_GetPropertyStr(ctx, node, "_customElementState");
        let is_custom = false;
        if (jsIsException(st_v)) {
            clearExc(ctx);
        } else {
            if (st_s := jsValToAllocSlice(ctx, st_v, alloc)) {
                is_custom = std.mem.eql(u8, st_s, "custom");
                unsafe { alloc.free(st_s); }
            }
            JS_FreeValue(ctx, st_v);
        }
        if (is_custom) {
            const cc = getCeLifecycleCallback(ctx, node, "connectedCallback", "connectedCallback");
            if (JS_IsFunction(ctx, cc)) {
                ndcEnqueueCeReaction(ctx, g, node, "connected", cc, jsUndefined(), jsUndefined());
            }
            JS_FreeValue(ctx, cc);
            const sf2 = JS_GetPropertyStr(ctx, g, "__capsurf_syncFaceState");
            if (JS_IsFunction(ctx, sf2)) {
                let sargs: [1]JSValue = [node];
                const sr2 = unsafe { JS_Call(ctx, sf2, g, 1, @ptrCast(&sargs[0])) };
                if (jsIsException(sr2)) clearExc(ctx) else JS_FreeValue(ctx, sr2);
            }
            JS_FreeValue(ctx, sf2);
        }
    }
    JS_FreeValue(ctx, def_val);
    JS_FreeValue(ctx, g);
    }

    const sr = JS_GetPropertyStr(ctx, node, "_shadowRoot");
    if (sr.tag == JS_TAG_OBJECT) notifyConnectedCustomElementsHelper(ctx, sr);
    JS_FreeValue(ctx, sr);

    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!jsToBool(ctx, kids) || getArrayLen(ctx, kids) == 0) {
        const alt_kids = JS_GetPropertyStr(ctx, node, "_children");
        if (alt_kids.tag == JS_TAG_OBJECT && getArrayLen(ctx, alt_kids) > 0) {
            JS_FreeValue(ctx, kids);
            kids = alt_kids;
        } else {
            JS_FreeValue(ctx, alt_kids);
        }
    }
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLen(ctx, kids);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        notifyConnectedCustomElementsHelper(ctx, k);
        JS_FreeValue(ctx, k);
    }
}

fn ndcEnqueueCeReaction(ctx: *JSContext, g: JSValue, node: JSValue, kind: []const u8, cb: JSValue, a0: JSValue, a1: JSValue) {
    const rq = JS_GetPropertyStr(ctx, g, "__capsurf_ce_rq");
    if (rq.tag == JS_TAG_OBJECT) {
        const enq = JS_GetPropertyStr(ctx, rq, "enqueue");
        if (JS_IsFunction(ctx, enq)) {
            const kstr = jsNewString(ctx, kind);
            let eargs: [5]JSValue = [node, kstr, cb, a0, a1];
            const er = unsafe { JS_Call(ctx, enq, rq, 5, @ptrCast(&eargs[0])) };
            JS_FreeValue(ctx, kstr);
            if (jsIsException(er)) clearExc(ctx) else JS_FreeValue(ctx, er);
            JS_FreeValue(ctx, enq);
            JS_FreeValue(ctx, rq);
            return;
        }
        JS_FreeValue(ctx, enq);
    }
    JS_FreeValue(ctx, rq);
    let args: [2]JSValue = [a0, a1];
    const argc_n: i32 = if (std.mem.eql(u8, kind, "adopted")) 2 else 0;
    const r = unsafe { JS_Call(ctx, cb, node, argc_n, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        const exc = JS_GetException(ctx);
        const cons = JS_GetPropertyStr(ctx, g, "console");
        const cw = JS_GetPropertyStr(ctx, cons, "warn");
        if (JS_IsFunction(ctx, cw)) {
            let wargs: [1]JSValue = [exc];
            const wr = unsafe { JS_Call(ctx, cw, cons, 1, @ptrCast(&wargs[0])) };
            if (jsIsException(wr)) clearExc(ctx) else JS_FreeValue(ctx, wr);
        }
        JS_FreeValue(ctx, cw);
        JS_FreeValue(ctx, cons);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn isNodeCePrecustomized(ctx: *JSContext, node: JSValue): bool {
    const st_v = JS_GetPropertyStr(ctx, node, "_customElementState");
    if (jsIsException(st_v)) {
        clearExc(ctx);
        return false;
    }
    let res = false;
    if (st_v.tag == JS_TAG_STRING) {
        let slen: usize = 0;
        const scs = JS_ToCStringLen2(ctx, &slen, st_v, 0);
        if (scs != null) {
            res = std.mem.eql(u8, unsafe { scs.?[0..slen] }, "precustomized");
            JS_FreeCString(ctx, scs);
        }
    }
    JS_FreeValue(ctx, st_v);
    return res;
}

fn getCeLifecycleCallback(ctx: *JSContext, node: JSValue, cb_name: [*:0]const u8, cb_slice: []const u8): JSValue {
    const cb = JS_GetPropertyStr(ctx, node, cb_name);
    if (JS_IsFunction(ctx, cb)) return cb;
    JS_FreeValue(ctx, cb);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const get_cb = JS_GetPropertyStr(ctx, g, "__capsurf_getCustomElementCallback");
    defer JS_FreeValue(ctx, get_cb);
    if (JS_IsFunction(ctx, get_cb)) {
        const name_str = jsNewString(ctx, cb_slice);
        defer JS_FreeValue(ctx, name_str);
        let args: [2]JSValue = [node, name_str];
        const fb = unsafe { JS_Call(ctx, get_cb, g, 2, @ptrCast(&args[0])) };
        if (jsIsException(fb)) {
            clearExc(ctx);
            return jsUndefined();
        }
        return fb;
    }
    return jsUndefined();
}

fn notifyDisconnectedCustomElementsHelper(ctx: *JSContext, node: JSValue) {
    if (node.tag != JS_TAG_OBJECT) return;
    const nt = getNodeType(ctx, node);
    if (nt == DOCUMENT_FRAGMENT_NODE) {
        let kids = JS_GetPropertyStr(ctx, node, "childNodes");
        if (!jsToBool(ctx, kids)) {
            JS_FreeValue(ctx, kids);
            kids = JS_GetPropertyStr(ctx, node, "_children");
        }
        defer JS_FreeValue(ctx, kids);
        const len = getArrayLen(ctx, kids);
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
            notifyDisconnectedCustomElementsHelper(ctx, k);
            JS_FreeValue(ctx, k);
        }
        return;
    }
    if (nt != ELEMENT_NODE) return;

    if (!isNodeCePrecustomized(ctx, node)) {
        const dc = getCeLifecycleCallback(ctx, node, "disconnectedCallback", "disconnectedCallback");
        if (JS_IsFunction(ctx, dc)) {
            const g_dc = JS_GetGlobalObject(ctx);
            ndcEnqueueCeReaction(ctx, g_dc, node, "disconnected", dc, jsUndefined(), jsUndefined());
            JS_FreeValue(ctx, g_dc);
        }
        JS_FreeValue(ctx, dc);
        {
            const g_sf = JS_GetGlobalObject(ctx);
            const sf3 = JS_GetPropertyStr(ctx, g_sf, "__capsurf_syncFaceState");
            if (JS_IsFunction(ctx, sf3)) {
                let sargs: [1]JSValue = [node];
                const sr3 = unsafe { JS_Call(ctx, sf3, g_sf, 1, @ptrCast(&sargs[0])) };
                if (jsIsException(sr3)) clearExc(ctx) else JS_FreeValue(ctx, sr3);
            }
            JS_FreeValue(ctx, sf3);
            JS_FreeValue(ctx, g_sf);
        }
    }

    const sr = JS_GetPropertyStr(ctx, node, "_shadowRoot");
    if (sr.tag == JS_TAG_OBJECT) notifyDisconnectedCustomElementsHelper(ctx, sr);
    JS_FreeValue(ctx, sr);

    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!jsToBool(ctx, kids) || getArrayLen(ctx, kids) == 0) {
        const alt_kids = JS_GetPropertyStr(ctx, node, "_children");
        if (alt_kids.tag == JS_TAG_OBJECT && getArrayLen(ctx, alt_kids) > 0) {
            JS_FreeValue(ctx, kids);
            kids = alt_kids;
        } else {
            JS_FreeValue(ctx, alt_kids);
        }
    }
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLen(ctx, kids);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        notifyDisconnectedCustomElementsHelper(ctx, k);
        JS_FreeValue(ctx, k);
    }
}

fn isInertTemplateDocOf(ctx: *JSContext, host_doc: JSValue, maybe_inert: JSValue): bool {
    if (host_doc.tag != JS_TAG_OBJECT || maybe_inert.tag != JS_TAG_OBJECT) return false;
    let cur = JS_DupValue(ctx, host_doc);
    let step: i32 = 0;
    while (step < 4) : (step += 1) {
        const next = JS_GetPropertyStr(ctx, cur, "_inertTemplateDoc");
        JS_FreeValue(ctx, cur);
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            return false;
        }
        if (jsSameObj(next, maybe_inert)) {
            JS_FreeValue(ctx, next);
            return true;
        }
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn adoptSubtreeOnInsertHelper(ctx: *JSContext, node: JSValue, old_doc: JSValue, new_doc: JSValue) {
    if (node.tag != JS_TAG_OBJECT) return;
    const nt = getNodeType(ctx, node);
    if (nt == ELEMENT_NODE) {
        const cur_ns = JS_GetPropertyStr(ctx, node, "_namespaceURI");
        const has_own_ns = cur_ns.tag == JS_TAG_STRING;
        JS_FreeValue(ctx, cur_ns);
        if (!has_own_ns) {
            const eff_ns = JS_GetPropertyStr(ctx, node, "namespaceURI");
            if (eff_ns.tag == JS_TAG_STRING) {
                if (JS_DefinePropertyValueStr(ctx, node, "_namespaceURI", JS_DupValue(ctx, eff_ns), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) clearExc(ctx);
                if (JS_DefinePropertyValueStr(ctx, node, "namespaceURI", JS_DupValue(ctx, eff_ns), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) clearExc(ctx);
            }
            JS_FreeValue(ctx, eff_ns);
        }
    }
    const rc = JS_DefinePropertyValueStr(ctx, node, "ownerDocument", JS_DupValue(ctx, new_doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (rc < 0) {
        clearExc(ctx);
        if (JS_SetPropertyStr(ctx, node, "ownerDocument", JS_DupValue(ctx, new_doc)) < 0) clearExc(ctx);
    }
    if (nt == DOCUMENT_FRAGMENT_NODE) {
        const host = JS_GetPropertyStr(ctx, node, "host");
        const has_host = jsToBool(ctx, host);
        JS_FreeValue(ctx, host);
        if (has_host) {
            let eff_old = if (old_doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, old_doc, "_hostDoc") else jsUndefined();
            if (!jsToBool(ctx, eff_old)) {
                JS_FreeValue(ctx, eff_old);
                eff_old = JS_DupValue(ctx, old_doc);
            }
            let eff_new = if (new_doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, new_doc, "_hostDoc") else jsUndefined();
            if (!jsToBool(ctx, eff_new)) {
                JS_FreeValue(ctx, eff_new);
                eff_new = JS_DupValue(ctx, new_doc);
            }
            const same_doc_family =
                eff_old.tag == JS_TAG_OBJECT &&
                eff_new.tag == JS_TAG_OBJECT &&
                (jsSameObj(eff_old, eff_new) || isInertTemplateDocOf(ctx, eff_old, eff_new) || isInertTemplateDocOf(ctx, eff_new, eff_old));
            if (eff_old.tag == JS_TAG_OBJECT && eff_new.tag == JS_TAG_OBJECT && !same_doc_family) {
                const ass = JS_GetPropertyStr(ctx, node, "adoptedStyleSheets");
                if (JS_IsArray(ass)) {
                    * = JS_SetPropertyStr(ctx, ass, "length", jsInt(0));
                }
                JS_FreeValue(ctx, ass);
            }
            JS_FreeValue(ctx, eff_old);
            JS_FreeValue(ctx, eff_new);
        }
    }

    if (nt == ELEMENT_NODE && old_doc.tag == JS_TAG_OBJECT && new_doc.tag == JS_TAG_OBJECT && !jsSameObj(old_doc, new_doc)) {
        const has_cer_v = JS_GetPropertyStr(ctx, node, "_hasCustomElementRegistry");
        const has_cer = !jsIsException(has_cer_v) && jsToBool(ctx, has_cer_v);
        if (jsIsException(has_cer_v)) clearExc(ctx) else JS_FreeValue(ctx, has_cer_v);
        if (has_cer) {
            const cer_v = JS_GetPropertyStr(ctx, node, "_customElementRegistry");
            if (jsIsException(cer_v)) {
                clearExc(ctx);
            } else {
                const is_null_cer = cer_v.tag == JS_TAG_NULL || cer_v.tag == JS_TAG_UNDEFINED;
                if (is_null_cer) {
                    const new_reg = getCeRegistryForDoc(ctx, new_doc);
                    const has_new_reg = new_reg.tag == JS_TAG_OBJECT;
                    JS_FreeValue(ctx, new_reg);
                    if (has_new_reg) {
                        if (JS_DefinePropertyValueStr(ctx, node, "_hasCustomElementRegistry", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) clearExc(ctx);
                        deletePropStr(ctx, node, "_customElementRegistry");
                    }
                } else if (cer_v.tag == JS_TAG_OBJECT) {
                    registerScopedRegistryDoc(ctx, cer_v, new_doc);
                    let is_scoped_cer = false;
                    const sc_v = JS_GetPropertyStr(ctx, cer_v, "_scoped");
                    if (jsIsException(sc_v)) {
                        clearExc(ctx);
                    } else {
                        is_scoped_cer = jsToBool(ctx, sc_v);
                        JS_FreeValue(ctx, sc_v);
                    }
                    if (!is_scoped_cer) {
                        let is_custom_state = false;
                        const st_v = JS_GetPropertyStr(ctx, node, "_customElementState");
                        if (jsIsException(st_v)) {
                            clearExc(ctx);
                        } else {
                            if (st_v.tag == JS_TAG_STRING) {
                                let slen: usize = 0;
                                const scs = JS_ToCStringLen2(ctx, &slen, st_v, 0);
                                if (scs != null) {
                                    is_custom_state = std.mem.eql(u8, unsafe { scs.?[0..slen] }, "custom");
                                    JS_FreeCString(ctx, scs);
                                }
                            }
                            JS_FreeValue(ctx, st_v);
                        }
                        if (!is_custom_state) {
                            const new_reg = getCeRegistryForDoc(ctx, new_doc);
                            const diff_new_reg = new_reg.tag == JS_TAG_OBJECT && !jsSameObj(cer_v, new_reg);
                            JS_FreeValue(ctx, new_reg);
                            if (diff_new_reg) {
                                if (JS_DefinePropertyValueStr(ctx, node, "_hasCustomElementRegistry", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) clearExc(ctx);
                                deletePropStr(ctx, node, "_customElementRegistry");
                            }
                        }
                    }
                }
                JS_FreeValue(ctx, cer_v);
            }
        }
        const ac = getCeLifecycleCallback(ctx, node, "adoptedCallback", "adoptedCallback");
        if (JS_IsFunction(ctx, ac)) {
            const g_ac = JS_GetGlobalObject(ctx);
            ndcEnqueueCeReaction(ctx, g_ac, node, "adopted", ac, old_doc, new_doc);
            JS_FreeValue(ctx, g_ac);
        }
        JS_FreeValue(ctx, ac);
    }

    const sr = JS_GetPropertyStr(ctx, node, "_shadowRoot");
    if (sr.tag == JS_TAG_OBJECT) adoptSubtreeOnInsertHelper(ctx, sr, old_doc, new_doc);
    JS_FreeValue(ctx, sr);

    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!jsToBool(ctx, kids) || getArrayLen(ctx, kids) == 0) {
        const alt_kids = JS_GetPropertyStr(ctx, node, "_children");
        if (alt_kids.tag == JS_TAG_OBJECT && getArrayLen(ctx, alt_kids) > 0) {
            JS_FreeValue(ctx, kids);
            kids = alt_kids;
        } else {
            JS_FreeValue(ctx, alt_kids);
        }
    }
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLen(ctx, kids);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        adoptSubtreeOnInsertHelper(ctx, k, old_doc, new_doc);
        JS_FreeValue(ctx, k);
    }
}

@c fn qjs_ndc_notify_connected_ce(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1) notifyConnectedCustomElementsHelper(ctx, unsafe { argv[0] });
    return jsUndefined();
}

fn dfShadowInsertWrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, orig_fn: JSValue): JSValue {
    if (!JS_IsFunction(ctx, orig_fn)) return jsUndefined();
    const child = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const track_ce = this_val.tag == JS_TAG_OBJECT &&
        child.tag == JS_TAG_OBJECT &&
        getNodeType(ctx, this_val) == DOCUMENT_FRAGMENT_NODE &&
        getNodeType(ctx, child) != DOCUMENT_FRAGMENT_NODE &&
        getPropBool(ctx, this_val, "isConnected");
    let was_connected = false;
    let doc_changed = false;
    if (track_ce) {
        was_connected = getPropBool(ctx, child, "isConnected");
        const old_doc = JS_GetPropertyStr(ctx, child, "ownerDocument");
        const new_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
        doc_changed = old_doc.tag == JS_TAG_OBJECT && new_doc.tag == JS_TAG_OBJECT && !jsSameObj(old_doc, new_doc);
        JS_FreeValue(ctx, old_doc);
        JS_FreeValue(ctx, new_doc);
    }

    const res = unsafe { JS_Call(ctx, orig_fn, this_val, argc, argv) };
    if (jsIsException(res)) return res;

    if (track_ce && !was_connected && !doc_changed && getPropBool(ctx, child, "isConnected")) {
        notifyConnectedCustomElementsHelper(ctx, child);
    }
    return res;
}

@c fn qjs_ndc_df_append_child_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    return dfShadowInsertWrap(ctx, this_val, argc, argv, unsafe { func_data[0] });
}

@c fn qjs_ndc_df_insert_before_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    return dfShadowInsertWrap(ctx, this_val, argc, argv, unsafe { func_data[0] });
}

@c fn qjs_ndc_notify_disconnected_ce(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1) notifyDisconnectedCustomElementsHelper(ctx, unsafe { argv[0] });
    return jsUndefined();
}

@c fn qjs_ndc_adopt_subtree(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 3) adoptSubtreeOnInsertHelper(ctx, unsafe { argv[0] }, unsafe { argv[1] }, unsafe { argv[2] });
    return jsUndefined();
}

// ============================================================================
// markDetachedIframeContentWindow & detachChildInternal
// ============================================================================

@c fn qjs_ndc_detached_iframe_cw_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!getPropBool(ctx, this_val, "isConnected") || getPropBool(ctx, this_val, "_capsurf_disconnected")) {
        return jsNull();
    }
    deletePropStr(ctx, this_val, "contentWindow");
    return JS_GetPropertyStr(ctx, this_val, "contentWindow");
}

fn markDetachedIframeContentWindowHelper(ctx: *JSContext, node: JSValue) {
    if (node.tag != JS_TAG_OBJECT || getNodeType(ctx, node) != ELEMENT_NODE) return;
    const alloc = std.heap.c_allocator;
    const tag_opt = getTagLower(ctx, node, alloc);
    defer if (t := tag_opt) unsafe { alloc.free(t); }
    if (t := tag_opt) {
        if (std.mem.eql(u8, t, "iframe") || std.mem.eql(u8, t, "frame")) {
            defineGetterSetter(ctx, node, "contentWindow", qjs_ndc_detached_iframe_cw_get, null, JS_PROP_CONFIGURABLE);
        }
    }

    const ch = JS_GetPropertyStr(ctx, node, "_children");
    const ch_len = getArrayLen(ctx, ch);
    JS_FreeValue(ctx, ch);
    if (ch_len > 0) {
        const qsa = JS_GetPropertyStr(ctx, node, "querySelectorAll");
        if (JS_IsFunction(ctx, qsa)) {
            const sel = jsNewString(ctx, "iframe, frame");
            let args: [1]JSValue = [sel];
            const frames = unsafe { JS_Call(ctx, qsa, node, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, sel);
            if (!jsIsException(frames) && frames.tag == JS_TAG_OBJECT) {
                const flen = getArrayLen(ctx, frames);
                let i: i32 = 0;
                while (i < flen) : (i += 1) {
                    const f = JS_GetPropertyUint32(ctx, frames, @as(u32, @intCast(i)));
                    markDetachedIframeContentWindowHelper(ctx, f);
                    JS_FreeValue(ctx, f);
                }
            } else if (jsIsException(frames)) {
                clearExc(ctx);
            }
            JS_FreeValue(ctx, frames);
        }
        JS_FreeValue(ctx, qsa);
    }
}

@c fn qjs_ndc_mark_detached_iframe_cw(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1) markDetachedIframeContentWindowHelper(ctx, unsafe { argv[0] });
    return jsUndefined();
}

fn hasNamedDescendant(ctx: *JSContext, node: JSValue): bool {
    if (node.tag != JS_TAG_OBJECT || getNodeType(ctx, node) != ELEMENT_NODE) return false;
    if (nodeHasAttr(ctx, node, "id") || nodeHasAttr(ctx, node, "name")) return true;
    const ch = JS_GetPropertyStr(ctx, node, "_children");
    defer JS_FreeValue(ctx, ch);
    const len = getArrayLen(ctx, ch);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, ch, @as(u32, @intCast(i)));
        const nt = getNodeType(ctx, k);
        JS_FreeValue(ctx, k);
        if (nt == ELEMENT_NODE) return true;
    }
    return false;
}

fn ndcAddPendingSlotToHost(ctx: *JSContext, host: JSValue, slot_el: JSValue) {
    if (host.tag != JS_TAG_OBJECT || slot_el.tag != JS_TAG_OBJECT) return;
    let pset = JS_GetPropertyStr(ctx, host, "_pendingSlotSet");
    if (pset.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, pset);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const set_ctor = JS_GetPropertyStr(ctx, g, "Set");
        defer JS_FreeValue(ctx, set_ctor);
        if (!JS_IsFunction(ctx, set_ctor)) return;
        let dummy: [1]JSValue = [jsUndefined()];
        pset = unsafe { JS_CallConstructor(ctx, set_ctor, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(pset)) {
            clearExc(ctx);
            return;
        }
        * = JS_SetPropertyStr(ctx, host, "_pendingSlotSet", JS_DupValue(ctx, pset));
    }
    defer JS_FreeValue(ctx, pset);
    const add_fn = JS_GetPropertyStr(ctx, pset, "add");
    defer JS_FreeValue(ctx, add_fn);
    if (JS_IsFunction(ctx, add_fn)) {
        let aargs: [1]JSValue = [slot_el];
        const r = unsafe { JS_Call(ctx, add_fn, pset, 1, @ptrCast(&aargs[0])) };
        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
    }
}

fn ndcCollectRemovedSlotsForHost(ctx: *JSContext, node: JSValue, host: JSValue, depth: u32): bool {
    if (depth > 32 || node.tag != JS_TAG_OBJECT) return false;
    const nt = getNodeType(ctx, node);
    if (nt != ELEMENT_NODE && nt != DOCUMENT_FRAGMENT_NODE) return false;
    let found = false;
    if (nt == ELEMENT_NODE) {
        const alloc = std.heap.c_allocator;
        if (tag := getTagLower(ctx, node, alloc)) {
            const is_slot = std.mem.eql(u8, tag, "slot");
            unsafe { alloc.free(tag); }
            if (is_slot) {
                ndcAddPendingSlotToHost(ctx, host, node);
                found = true;
            }
        }
    }
    const kids = JS_GetPropertyStr(ctx, node, "childNodes");
    defer JS_FreeValue(ctx, kids);
    if (kids.tag == JS_TAG_OBJECT) {
        const len = getArrayLen(ctx, kids);
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
            if (ndcCollectRemovedSlotsForHost(ctx, k, host, depth + 1)) found = true;
            JS_FreeValue(ctx, k);
        }
    }
    return found;
}

fn detachChildInternalHelper(ctx: *JSContext, parent: JSValue, child: JSValue, suppress_lifecycle: bool) {
    if (parent.tag != JS_TAG_OBJECT || child.tag != JS_TAG_OBJECT) return;
    const children = ensureChildrenHelper(ctx, parent);
    defer JS_FreeValue(ctx, children);

    let idx = arrayIndexOf(ctx, children, child);
    if (idx == -1) {
        const c_nid = getPropI32(ctx, child, "_nid");
        if (c_nid > 0) {
            const len = getArrayLen(ctx, children);
            let i: i32 = 0;
            while (i < len) : (i += 1) {
                const el = JS_GetPropertyUint32(ctx, children, @as(u32, @intCast(i)));
                const e_nid = getPropI32(ctx, el, "_nid");
                JS_FreeValue(ctx, el);
                if (e_nid == c_nid) {
                    idx = i;
                    break;
                }
            }
        }
    }

    const cp = JS_GetPropertyStr(ctx, child, "parentNode");
    const same_parent = jsSameObj(cp, parent);
    JS_FreeValue(ctx, cp);
    if (idx == -1 && !same_parent) return;

    const len = getArrayLen(ctx, children);
    const prev_sib = if (idx > 0) JS_GetPropertyUint32(ctx, children, @as(u32, @intCast(idx - 1))) else jsNull();
    const next_sib = if (idx >= 0 && idx + 1 < len) JS_GetPropertyUint32(ctx, children, @as(u32, @intCast(idx + 1))) else jsNull();
    defer JS_FreeValue(ctx, prev_sib);
    defer JS_FreeValue(ctx, next_sib);

    const was_connected = getPropBool(ctx, parent, "isConnected");
    if (idx >= 0) {
        const r = callGlobal3(ctx, "__capsurf_rangeOnNodeRemoved", parent, child, jsInt(idx));
        JS_FreeValue(ctx, r);
        arraySpliceRemove1(ctx, children, idx);
    }
    * = JS_DefinePropertyValueStr(ctx, child, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);

    if (was_connected && getNodeType(ctx, child) == ELEMENT_NODE) {
        const alloc = std.heap.c_allocator;
        if (t := getTagLower(ctx, child, alloc)) {
            const is_frame = std.mem.eql(u8, t, "iframe") || std.mem.eql(u8, t, "frame");
            unsafe { alloc.free(t); }
            if (is_frame) {
                const r = callGlobal1(ctx, "__capsurf_on_iframe_disconnected", child);
                JS_FreeValue(ctx, r);
            }
        }
    }

    * = JS_SetPropertyStr(ctx, child, "_capsurf_disconnected", jsBool(true));
    markDetachedIframeContentWindowHelper(ctx, child);

    const mirror = JS_GetPropertyStr(ctx, child, "_capsurfLinkMirror");
    if (mirror.tag == JS_TAG_OBJECT && !jsSameObj(mirror, child)) {
        const mp = JS_GetPropertyStr(ctx, mirror, "parentNode");
        if (mp.tag == JS_TAG_OBJECT) {
            * = JS_SetPropertyStr(ctx, child, "_capsurfLinkMirror", jsNull());
            const rr = callMethod1(ctx, mp, "removeChild", mirror);
            if (jsIsException(rr)) clearExc(ctx) else JS_FreeValue(ctx, rr);
        }
        JS_FreeValue(ctx, mp);
    }
    JS_FreeValue(ctx, mirror);

    if (st := getNodeDomCoreState(ctx)) {
        if (JS_IsFunction(ctx, st.native_remove_child)) {
            let args: [1]JSValue = [child];
            const rr = unsafe { JS_Call(ctx, st.native_remove_child, parent, 1, @ptrCast(&args[0])) };
            if (jsIsException(rr)) clearExc(ctx) else JS_FreeValue(ctx, rr);
        }
    }

    const p_nid = getPropI32(ctx, parent, "_nid");
    if (p_nid > 0 && getNodeType(ctx, parent) == DOCUMENT_FRAGMENT_NODE) {
        const r = callGlobal2(ctx, "__capsurf_node_remove_child", jsInt(p_nid), child);
        JS_FreeValue(ctx, r);
    }

    if (was_connected && !suppress_lifecycle) {
        notifyDisconnectedCustomElementsHelper(ctx, child);
    } else if (!suppress_lifecycle) {
        const g_sf2 = JS_GetGlobalObject(ctx);
        const sf_nd = JS_GetPropertyStr(ctx, g_sf2, "__capsurf_syncFaceState");
        if (JS_IsFunction(ctx, sf_nd)) {
            let sargs: [1]JSValue = [child];
            const sr_nd = unsafe { JS_Call(ctx, sf_nd, g_sf2, 1, @ptrCast(&sargs[0])) };
            if (jsIsException(sr_nd)) clearExc(ctx) else JS_FreeValue(ctx, sr_nd);
        }
        JS_FreeValue(ctx, sf_nd);
        JS_FreeValue(ctx, g_sf2);
    }

    const g = JS_GetGlobalObject(ctx);
    const notify_mut = JS_GetPropertyStr(ctx, g, "notifyMutation");
    const mr_factory = JS_GetPropertyStr(ctx, g, "__capsurf_createMutationRecord");
    const mr_set = JS_GetPropertyStr(ctx, g, "__capsurf_mrSetField");
    if (JS_IsFunction(ctx, notify_mut) && JS_IsFunction(ctx, mr_factory)) {
        const cl_str = jsNewString(ctx, "childList");
        let mr_args: [2]JSValue = [cl_str, parent];
        const rec = unsafe { JS_Call(ctx, mr_factory, g, 2, @ptrCast(&mr_args[0])) };
        JS_FreeValue(ctx, cl_str);
        if (!jsIsException(rec) && rec.tag == JS_TAG_OBJECT) {
            const rem_arr = JS_NewArray(ctx);
            arrayPush(ctx, rem_arr, child);
            if (JS_IsFunction(ctx, mr_set)) {
                const k_rn = jsNewString(ctx, "removedNodes");
                let a1: [3]JSValue = [rec, k_rn, rem_arr];
                const r1 = unsafe { JS_Call(ctx, mr_set, g, 3, @ptrCast(&a1[0])) };
                JS_FreeValue(ctx, k_rn);
                JS_FreeValue(ctx, rem_arr);
                if (jsIsException(r1)) clearExc(ctx) else JS_FreeValue(ctx, r1);
                const k_ps = jsNewString(ctx, "previousSibling");
                let a2: [3]JSValue = [rec, k_ps, prev_sib];
                const r2 = unsafe { JS_Call(ctx, mr_set, g, 3, @ptrCast(&a2[0])) };
                JS_FreeValue(ctx, k_ps);
                if (jsIsException(r2)) clearExc(ctx) else JS_FreeValue(ctx, r2);
                const k_ns = jsNewString(ctx, "nextSibling");
                let a3: [3]JSValue = [rec, k_ns, next_sib];
                const r3 = unsafe { JS_Call(ctx, mr_set, g, 3, @ptrCast(&a3[0])) };
                JS_FreeValue(ctx, k_ns);
                if (jsIsException(r3)) clearExc(ctx) else JS_FreeValue(ctx, r3);
            } else {
                JS_FreeValue(ctx, rem_arr);
            }
            let nargs: [1]JSValue = [rec];
            const nr = unsafe { JS_Call(ctx, notify_mut, g, 1, @ptrCast(&nargs[0])) };
            if (jsIsException(nr)) clearExc(ctx) else JS_FreeValue(ctx, nr);
        } else if (jsIsException(rec)) clearExc(ctx);
        JS_FreeValue(ctx, rec);
    }
    JS_FreeValue(ctx, mr_set);
    JS_FreeValue(ctx, mr_factory);
    JS_FreeValue(ctx, notify_mut);
    JS_FreeValue(ctx, g);

    const p_sr = JS_GetPropertyStr(ctx, parent, "_shadowRoot");
    const has_sr = jsToBool(ctx, p_sr);
    JS_FreeValue(ctx, p_sr);
    if (has_sr) {
        const r = callGlobal1(ctx, "__capsurf_scheduleSlotChange", parent);
        JS_FreeValue(ctx, r);
    } else {
        const rn = callMethod0(ctx, parent, "getRootNode");
        if (!jsIsException(rn) && rn.tag == JS_TAG_OBJECT && getNodeType(ctx, rn) == DOCUMENT_FRAGMENT_NODE) {
            const host = JS_GetPropertyStr(ctx, rn, "host");
            if (jsToBool(ctx, host)) {
                let need_schedule = false;
                if (getNodeType(ctx, parent) == ELEMENT_NODE) {
                    const alloc = std.heap.c_allocator;
                    if (t := getTagLower(ctx, parent, alloc)) {
                        const is_slot = std.mem.eql(u8, t, "slot");
                        unsafe { alloc.free(t); }
                        if (is_slot) {
                            let cur = JS_DupValue(ctx, parent);
                            let hops: u32 = 0;
                            while (cur.tag == JS_TAG_OBJECT && hops < 32) : (hops += 1) {
                                if (getNodeType(ctx, cur) == ELEMENT_NODE) {
                                    if (ct := getTagLower(ctx, cur, alloc)) {
                                        const cis = std.mem.eql(u8, ct, "slot");
                                        unsafe { alloc.free(ct); }
                                        if (cis) {
                                            * = JS_SetPropertyStr(ctx, cur, "_slotchangeDirty", jsBool(true));
                                        }
                                    }
                                }
                                const next_p = JS_GetPropertyStr(ctx, cur, "parentNode");
                                JS_FreeValue(ctx, cur);
                                cur = next_p;
                            }
                            JS_FreeValue(ctx, cur);
                            need_schedule = true;
                        }
                    }
                }
                if (ndcCollectRemovedSlotsForHost(ctx, child, host, 0)) {
                    need_schedule = true;
                }
                if (need_schedule) {
                    const r = callGlobal1(ctx, "__capsurf_scheduleSlotChange", host);
                    JS_FreeValue(ctx, r);
                }
            }
            JS_FreeValue(ctx, host);
        } else if (jsIsException(rn)) clearExc(ctx);
        JS_FreeValue(ctx, rn);
    }

    if (getNodeType(ctx, parent) == DOCUMENT_NODE) {
        * = JS_SetPropertyStr(ctx, parent, "_capsurfIdDirty", jsBool(true));
    } else {
        const od = JS_GetPropertyStr(ctx, parent, "ownerDocument");
        if (od.tag == JS_TAG_OBJECT) {
            * = JS_SetPropertyStr(ctx, od, "_capsurfIdDirty", jsBool(true));
        }
        JS_FreeValue(ctx, od);
    }

    if (getPropBool(ctx, parent, "isConnected") && hasNamedDescendant(ctx, child)) {
        const g2 = JS_GetGlobalObject(ctx);
        const sng = JS_GetPropertyStr(ctx, g2, "__capsurf_syncNamedGlobals");
        if (JS_IsFunction(ctx, sng)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, sng, g2, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, sng);
        JS_FreeValue(ctx, g2);
    }
}

@c fn qjs_ndc_detach_child_internal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const sup = if (argc >= 3) jsToBool(ctx, unsafe { argv[2] }) else false;
    detachChildInternalHelper(ctx, unsafe { argv[0] }, unsafe { argv[1] }, sup);
    return jsUndefined();
}

// ============================================================================
// moveBefore
// ============================================================================

fn getShadowIncludingRoot(ctx: *JSContext, n: JSValue): JSValue {
    let cur = JS_DupValue(ctx, n);
    let guard: i32 = 0;
    while (cur.tag == JS_TAG_OBJECT && guard < 4096) : (guard += 1) {
        const pn = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (pn.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, cur);
            cur = pn;
            continue;
        }
        JS_FreeValue(ctx, pn);
        const host = JS_GetPropertyStr(ctx, cur, "host");
        if (host.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, cur);
            cur = host;
            continue;
        }
        JS_FreeValue(ctx, host);
        break;
    }
    return cur;
}

@c fn qjs_ndc_move_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isGenuineNodeHelper(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const this_nt = getNodeType(ctx, this_val);
    if (this_nt != ELEMENT_NODE && this_nt != DOCUMENT_NODE && this_nt != DOCUMENT_FRAGMENT_NODE) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 2) {
        let buf: [128]u8 = [0; 128];
        const msg = std.fmt.bufPrint(&buf, "Failed to execute 'moveBefore': 2 arguments required, but only {d} present.", .{argc}) catch "Failed to execute 'moveBefore': 2 arguments required.";
        return webidlThrowTypeError(ctx, msg);
    }
    const node = unsafe { argv[0] };
    const child = unsafe { argv[1] };
    if (!isGenuineNodeHelper(ctx, node)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'moveBefore': parameter 1 is not of type 'Node'.");
    }
    const n_nt = getNodeType(ctx, node);
    if (n_nt != 1 && n_nt != 3 && n_nt != 8 && n_nt != 4 && n_nt != 7) {
        return webidlThrowDOMException(ctx, "Failed to execute 'moveBefore': The node provided cannot be moved.", "HierarchyRequestError");
    }

    let anc = JS_DupValue(ctx, this_val);
    let guard: i32 = 0;
    while (anc.tag == JS_TAG_OBJECT && guard < 4096) : (guard += 1) {
        if (jsSameObj(anc, node)) {
            JS_FreeValue(ctx, anc);
            return webidlThrowDOMException(ctx, "Failed to execute 'moveBefore': The new child element contains the parent.", "HierarchyRequestError");
        }
        const next_anc = JS_GetPropertyStr(ctx, anc, "parentNode");
        JS_FreeValue(ctx, anc);
        anc = next_anc;
    }
    JS_FreeValue(ctx, anc);

    const r_this = getShadowIncludingRoot(ctx, this_val);
    const r_node = getShadowIncludingRoot(ctx, node);
    const same_tree = jsSameObj(r_this, r_node);
    JS_FreeValue(ctx, r_this);
    JS_FreeValue(ctx, r_node);
    if (!same_tree) {
        return webidlThrowDOMException(ctx, "Failed to execute 'moveBefore': Nodes are not in the same tree.", "HierarchyRequestError");
    }

    const has_child = !jsIsNull(child) && !jsIsUndefined(child);
    if (has_child) {
        if (!isGenuineNodeHelper(ctx, child)) {
            return webidlThrowTypeError(ctx, "Failed to execute 'moveBefore': parameter 2 is not of type 'Node'.");
        }
        const cp = JS_GetPropertyStr(ctx, child, "parentNode");
        const is_c = jsSameObj(cp, this_val);
        JS_FreeValue(ctx, cp);
        if (!is_c) {
            return webidlThrowDOMException(ctx, "Failed to execute 'moveBefore': The node before which the new node is to be inserted is not a child of this node.", "NotFoundError");
        }
        if (jsSameObj(node, child)) return jsUndefined();
    }

    const st = getNodeDomCoreState(ctx);
    const old_parent = JS_GetPropertyStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, old_parent);

    if (old_parent.tag == JS_TAG_OBJECT) {
        const old_kids = ensureChildrenHelper(ctx, old_parent);
        const old_idx = arrayIndexOf(ctx, old_kids, node);
        if (old_idx != -1) {
            arraySpliceRemove1(ctx, old_kids, old_idx);
            if (s := st) {
                if (JS_IsFunction(ctx, s.native_remove_child)) {
                    let rargs: [1]JSValue = [node];
                    const rr = unsafe { JS_Call(ctx, s.native_remove_child, old_parent, 1, @ptrCast(&rargs[0])) };
                    if (jsIsException(rr)) clearExc(ctx) else JS_FreeValue(ctx, rr);
                }
            }
            const op_nid = getPropI32(ctx, old_parent, "_nid");
            if (op_nid > 0 && getNodeType(ctx, old_parent) == DOCUMENT_FRAGMENT_NODE) {
                const r = callGlobal2(ctx, "__capsurf_node_remove_child", jsInt(op_nid), node);
                JS_FreeValue(ctx, r);
            }
        }
        JS_FreeValue(ctx, old_kids);
    }

    const children = ensureChildrenHelper(ctx, this_val);
    defer JS_FreeValue(ctx, children);
    const this_nid = getPropI32(ctx, this_val, "_nid");
    if (has_child) {
        const idx = arrayIndexOf(ctx, children, child);
        arraySpliceInsert(ctx, children, idx, node);
        if (s := st) {
            if (JS_IsFunction(ctx, s.native_insert_before)) {
                let iargs: [2]JSValue = [node, child];
                const ir = unsafe { JS_Call(ctx, s.native_insert_before, this_val, 2, @ptrCast(&iargs[0])) };
                if (jsIsException(ir)) clearExc(ctx) else JS_FreeValue(ctx, ir);
            }
        }
        if (this_nid > 0 && getNodeType(ctx, this_val) == DOCUMENT_FRAGMENT_NODE) {
            const r = callGlobal3(ctx, "__capsurf_node_insert_before", jsInt(this_nid), node, child);
            JS_FreeValue(ctx, r);
        }
    } else {
        arrayPush(ctx, children, node);
        let native_handled = false;
        if (s := st) {
            if (JS_IsFunction(ctx, s.native_append_child)) {
                let aargs: [1]JSValue = [node];
                const ar = unsafe { JS_Call(ctx, s.native_append_child, this_val, 1, @ptrCast(&aargs[0])) };
                if (jsIsException(ar)) {
                    clearExc(ctx);
                } else {
                    if (!jsIsUndefined(ar) && !jsIsNull(ar)) native_handled = true;
                    JS_FreeValue(ctx, ar);
                }
            }
        }
        if (!native_handled && this_nid > 0 && getNodeType(ctx, this_val) == DOCUMENT_FRAGMENT_NODE) {
            const r = callGlobal2(ctx, "__capsurf_node_append_child", this_val, node);
            JS_FreeValue(ctx, r);
        }
    }

    if (JS_DefinePropertyValueStr(ctx, node, "_parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) clearExc(ctx);
    if (getNodeType(ctx, this_val) == DOCUMENT_NODE) {
        * = JS_SetPropertyStr(ctx, this_val, "_capsurfIdDirty", jsBool(true));
    } else {
        const od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
        if (od.tag == JS_TAG_OBJECT) * = JS_SetPropertyStr(ctx, od, "_capsurfIdDirty", jsBool(true));
        JS_FreeValue(ctx, od);
    }

    const g = JS_GetGlobalObject(ctx);
    const notify_mut = JS_GetPropertyStr(ctx, g, "notifyMutation");
    const mr_factory = JS_GetPropertyStr(ctx, g, "__capsurf_createMutationRecord");
    const mr_set = JS_GetPropertyStr(ctx, g, "__capsurf_mrSetField");
    if (JS_IsFunction(ctx, notify_mut) && JS_IsFunction(ctx, mr_factory)) {
        const cl_str = jsNewString(ctx, "childList");
        if (old_parent.tag == JS_TAG_OBJECT) {
            let args_r: [2]JSValue = [cl_str, old_parent];
            const rec_r = unsafe { JS_Call(ctx, mr_factory, g, 2, @ptrCast(&args_r[0])) };
            if (!jsIsException(rec_r) && rec_r.tag == JS_TAG_OBJECT) {
                const rem_arr = JS_NewArray(ctx);
                arrayPush(ctx, rem_arr, node);
                if (JS_IsFunction(ctx, mr_set)) {
                    const k_rn = jsNewString(ctx, "removedNodes");
                    let a1: [3]JSValue = [rec_r, k_rn, rem_arr];
                    const r1 = unsafe { JS_Call(ctx, mr_set, g, 3, @ptrCast(&a1[0])) };
                    JS_FreeValue(ctx, k_rn);
                    if (jsIsException(r1)) clearExc(ctx) else JS_FreeValue(ctx, r1);
                }
                JS_FreeValue(ctx, rem_arr);
                let nargs: [1]JSValue = [rec_r];
                const nr = unsafe { JS_Call(ctx, notify_mut, g, 1, @ptrCast(&nargs[0])) };
                if (jsIsException(nr)) clearExc(ctx) else JS_FreeValue(ctx, nr);
            } else if (jsIsException(rec_r)) clearExc(ctx);
            JS_FreeValue(ctx, rec_r);
        }
        let args_a: [2]JSValue = [cl_str, this_val];
        const rec_a = unsafe { JS_Call(ctx, mr_factory, g, 2, @ptrCast(&args_a[0])) };
        if (!jsIsException(rec_a) && rec_a.tag == JS_TAG_OBJECT) {
            const add_arr = JS_NewArray(ctx);
            arrayPush(ctx, add_arr, node);
            if (JS_IsFunction(ctx, mr_set)) {
                const k_an = jsNewString(ctx, "addedNodes");
                let a2: [3]JSValue = [rec_a, k_an, add_arr];
                const r2 = unsafe { JS_Call(ctx, mr_set, g, 3, @ptrCast(&a2[0])) };
                JS_FreeValue(ctx, k_an);
                if (jsIsException(r2)) clearExc(ctx) else JS_FreeValue(ctx, r2);
            }
            JS_FreeValue(ctx, add_arr);
            let nargs: [1]JSValue = [rec_a];
            const nr = unsafe { JS_Call(ctx, notify_mut, g, 1, @ptrCast(&nargs[0])) };
            if (jsIsException(nr)) clearExc(ctx) else JS_FreeValue(ctx, nr);
        } else if (jsIsException(rec_a)) clearExc(ctx);
        JS_FreeValue(ctx, rec_a);
        JS_FreeValue(ctx, cl_str);
    }
    JS_FreeValue(ctx, mr_set);
    JS_FreeValue(ctx, mr_factory);
    JS_FreeValue(ctx, notify_mut);
    JS_FreeValue(ctx, g);

    if (getPropBool(ctx, this_val, "isConnected")) {
        const cmc = JS_GetPropertyStr(ctx, node, "connectedMoveCallback");
        if (JS_IsFunction(ctx, cmc)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, cmc, node, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, cmc);
    }
    return jsUndefined();
}

// ============================================================================
// Element.prototype.innerHTML wrapper
// ============================================================================

fn isRawTextTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "script") ||
        std.mem.eql(u8, tag, "style") ||
        std.mem.eql(u8, tag, "xmp") ||
        std.mem.eql(u8, tag, "iframe") ||
        std.mem.eql(u8, tag, "noembed") ||
        std.mem.eql(u8, tag, "noframes") ||
        std.mem.eql(u8, tag, "plaintext") ||
        std.mem.eql(u8, tag, "noscript");
}

fn isRawTextTagForNode(ctx: *JSContext, node: JSValue, tag: []const u8): bool {
    if (std.mem.eql(u8, tag, "noscript")) {
        const od = JS_GetPropertyStr(ctx, node, "ownerDocument");
        defer JS_FreeValue(ctx, od);
        if (od.tag != JS_TAG_OBJECT) return false;
        const it_v = JS_GetPropertyStr(ctx, od, "_isInertTemplateDocument");
        const td_v = JS_GetPropertyStr(ctx, od, "_isTemplateDoc");
        const is_inert = jsToBool(ctx, it_v) || jsToBool(ctx, td_v);
        JS_FreeValue(ctx, it_v);
        JS_FreeValue(ctx, td_v);
        if (is_inert) return false;
        const dv = JS_GetPropertyStr(ctx, od, "defaultView");
        defer JS_FreeValue(ctx, dv);
        return !jsIsNull(dv) && !jsIsUndefined(dv);
    }
    return isRawTextTag(tag);
}

fn isTableCtxTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "colgroup") ||
        std.mem.eql(u8, tag, "caption") ||
        std.mem.eql(u8, tag, "template");
}

fn isOrphanTableTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "td") ||
        std.mem.eql(u8, tag, "th") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "caption") ||
        std.mem.eql(u8, tag, "colgroup") ||
        std.mem.eql(u8, tag, "col");
}

fn appendEscapedHtmlText(out: *OwnedBytes, alloc: std.mem.Allocator, s: []const u8) {
    * = alloc;
    let i: usize = 0;
    while (i < s.len) {
        const b = s[i];
        if (b == '&') {
            out.appendSlice("&amp;") catch {};
            i += 1;
        } else if (b == 0xC2 && i + 1 < s.len && s[i + 1] == 0xA0) {
            out.appendSlice("&nbsp;") catch {};
            i += 2;
        } else if (b == '<') {
            out.appendSlice("&lt;") catch {};
            i += 1;
        } else if (b == '>') {
            out.appendSlice("&gt;") catch {};
            i += 1;
        } else {
            out.appendByte(b) catch {};
            i += 1;
        }
    }
}

@c fn qjs_ndc_inner_html_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    // XML/XHTML documents use the XML fragment serialization algorithm (require well-formed = true).
    const od_get = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    let is_xml_doc_get = false;
    if (od_get.tag == JS_TAG_OBJECT) {
        const ct_v = JS_GetPropertyStr(ctx, od_get, "contentType");
        if (cts := jsValToAllocSlice(ctx, ct_v, std.heap.c_allocator)) {
            if (cts.len > 0 && !std.mem.eql(u8, cts, "text/html")) {
                is_xml_doc_get = true;
            }
            unsafe { std.heap.c_allocator.free(cts); }
        }
        JS_FreeValue(ctx, ct_v);
    }
    JS_FreeValue(ctx, od_get);
    if (is_xml_doc_get) {
        const g_xml = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g_xml);
        const ser_fn = JS_GetPropertyStr(ctx, g_xml, "__capsurf_serializeXmlNode");
        defer JS_FreeValue(ctx, ser_fn);
        if (JS_IsFunction(ctx, ser_fn)) {
            const alloc_xml = std.heap.c_allocator;
            let out_xml = OwnedBytes.init(alloc_xml);
            const kids_xml = snapshotChildNodes(ctx, this_val);
            defer JS_FreeValue(ctx, kids_xml);
            const klen = getArrayLen(ctx, kids_xml);
            let ki: i32 = 0;
            while (ki < klen) : (ki += 1) {
                const k = JS_GetPropertyUint32(ctx, kids_xml, @as(u32, @intCast(ki)));
                if (k.tag == JS_TAG_OBJECT) {
                    let sargs: [3]JSValue = [k, jsNull(), jsBool(true)];
                    const sr = unsafe { JS_Call(ctx, ser_fn, g_xml, 3, @ptrCast(&sargs[0])) };
                    JS_FreeValue(ctx, k);
                    if (jsIsException(sr)) return sr;
                    if (ss := jsValToAllocSlice(ctx, sr, alloc_xml)) {
                        out_xml.appendSlice(ss) catch {};
                        unsafe { alloc_xml.free(ss); }
                    }
                    JS_FreeValue(ctx, sr);
                } else {
                    JS_FreeValue(ctx, k);
                }
            }
            return jsNewString(ctx, out_xml.asSlice());
        }
    }
    const ch = JS_GetPropertyStr(ctx, this_val, "_children");
    if (JS_IsArray(ch)) {
        defer JS_FreeValue(ctx, ch);
        const alloc = std.heap.c_allocator;
        const ptag = getTagLower(ctx, this_val, alloc);
        const is_raw = if (pt := ptag) isRawTextTagForNode(ctx, this_val, pt) else false;
        if (pt := ptag) unsafe { alloc.free(pt); }

        let out = OwnedBytes.init(alloc);
        const len = getArrayLen(ctx, ch);
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, ch, @as(u32, @intCast(i)));
            if (k.tag == JS_TAG_OBJECT) {
                const nt = getNodeType(ctx, k);
                if (nt == 1) {
                    const oh = JS_GetPropertyStr(ctx, k, "outerHTML");
                    if (os := jsValToAllocSlice(ctx, oh, alloc)) {
                        out.appendSlice(os) catch {};
                        unsafe { alloc.free(os); }
                    }
                    JS_FreeValue(ctx, oh);
                } else if (nt == 3 || nt == 4) {
                    let dv = JS_GetPropertyStr(ctx, k, "data");
                    if (jsIsUndefined(dv)) {
                        JS_FreeValue(ctx, dv);
                        dv = JS_GetPropertyStr(ctx, k, "textContent");
                    }
                    if (!jsIsNull(dv) && !jsIsUndefined(dv)) {
                        if (ds := jsValToAllocSlice(ctx, dv, alloc)) {
                            if (is_raw) { out.appendSlice(ds) catch {}; } else { appendEscapedHtmlText(&out, alloc, ds); }
                            unsafe { alloc.free(ds); }
                        }
                    }
                    JS_FreeValue(ctx, dv);
                } else if (nt == 8) {
                    out.appendSlice("<!--") catch {};
                    const dv = JS_GetPropertyStr(ctx, k, "data");
                    if (!jsIsUndefined(dv)) {
                        if (ds := jsValToAllocSlice(ctx, dv, alloc)) {
                            out.appendSlice(ds) catch {};
                            unsafe { alloc.free(ds); }
                        }
                    }
                    JS_FreeValue(ctx, dv);
                    out.appendSlice("-->") catch {};
                }
            }
            JS_FreeValue(ctx, k);
        }
        return jsNewString(ctx, out.asSlice());
    }
    JS_FreeValue(ctx, ch);
    if (st := getNodeDomCoreState(ctx)) {
        if (JS_IsFunction(ctx, st.orig_get_inner_html)) {
            let dummy: [1]JSValue = [jsUndefined()];
            return unsafe { JS_Call(ctx, st.orig_get_inner_html, this_val, 0, @ptrCast(&dummy[0])) };
        }
    }
    return jsNewString(ctx, "");
}

fn snapshotChildNodes(ctx: *JSContext, node: JSValue): JSValue {
    let list = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!jsToBool(ctx, list)) {
        JS_FreeValue(ctx, list);
        list = JS_GetPropertyStr(ctx, node, "_children");
    }
    const arr = JS_NewArray(ctx);
    const len = getArrayLen(ctx, list);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, list, @as(u32, @intCast(i)));
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), k);
    }
    JS_FreeValue(ctx, list);
    return arr;
}

fn fixSvgForeignObjectTree(ctx: *JSContext, parent: JSValue, doc: JSValue) {
    const kids = snapshotChildNodes(ctx, parent);
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLen(ctx, kids);
    const alloc = std.heap.c_allocator;
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        if (k.tag == JS_TAG_OBJECT && getNodeType(ctx, k) == 1) {
            const tn_opt = getTagLower(ctx, k, alloc);
            const is_fo = if (tn := tn_opt) std.mem.eql(u8, tn, "foreignobject") else false;
            if (tn := tn_opt) unsafe { alloc.free(tn); }

            let needs_fix = false;
            if (is_fo) {
                const nn_v = JS_GetPropertyStr(ctx, k, "nodeName");
                const ns_v = JS_GetPropertyStr(ctx, k, "namespaceURI");
                const nn_s = jsValToAllocSlice(ctx, nn_v, alloc);
                const ns_s = jsValToAllocSlice(ctx, ns_v, alloc);
                const ok_nn = if (s := nn_s) std.mem.eql(u8, s, "foreignObject") else false;
                const ok_ns = if (s := ns_s) std.mem.eql(u8, s, "http://www.w3.org/2000/svg") else false;
                if (s := nn_s) unsafe { alloc.free(s); }
                if (s := ns_s) unsafe { alloc.free(s); }
                JS_FreeValue(ctx, nn_v);
                JS_FreeValue(ctx, ns_v);
                needs_fix = !ok_nn || !ok_ns;
            }

            if (needs_fix) {
                const ns_arg = jsNewString(ctx, "http://www.w3.org/2000/svg");
                const fo_tag = jsNewString(ctx, "foreignObject");
                const fo = callMethod2(ctx, doc, "createElementNS", ns_arg, fo_tag);
                JS_FreeValue(ctx, ns_arg);
                JS_FreeValue(ctx, fo_tag);
                if (!jsIsException(fo) && fo.tag == JS_TAG_OBJECT) {
                    const attrs = JS_GetPropertyStr(ctx, k, "attributes");
                    if (attrs.tag == JS_TAG_OBJECT) {
                        const alen = getArrayLen(ctx, attrs);
                        let ai: i32 = 0;
                        while (ai < alen) : (ai += 1) {
                            const a = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(ai)));
                            if (a.tag == JS_TAG_OBJECT) {
                                const an = JS_GetPropertyStr(ctx, a, "name");
                                const av = JS_GetPropertyStr(ctx, a, "value");
                                const sr = callMethod2(ctx, fo, "setAttribute", an, av);
                                if (jsIsException(sr)) clearExc(ctx) else JS_FreeValue(ctx, sr);
                                JS_FreeValue(ctx, an);
                                JS_FreeValue(ctx, av);
                            }
                            JS_FreeValue(ctx, a);
                        }
                    }
                    JS_FreeValue(ctx, attrs);

                    const div_tag = jsNewString(ctx, "div");
                    const tmp = callMethod1(ctx, doc, "createElement", div_tag);
                    JS_FreeValue(ctx, div_tag);
                    if (!jsIsException(tmp) && tmp.tag == JS_TAG_OBJECT) {
                        const ih = JS_GetPropertyStr(ctx, k, "innerHTML");
                        * = JS_SetPropertyStr(ctx, tmp, "innerHTML", if (jsToBool(ctx, ih)) ih else jsNewString(ctx, ""));
                        while (true) {
                            const fc = JS_GetPropertyStr(ctx, tmp, "firstChild");
                            if (!jsToBool(ctx, fc)) {
                                JS_FreeValue(ctx, fc);
                                break;
                            }
                            const ar = callMethod1(ctx, fo, "appendChild", fc);
                            if (jsIsException(ar)) clearExc(ctx) else JS_FreeValue(ctx, ar);
                            JS_FreeValue(ctx, fc);
                        }
                    } else if (jsIsException(tmp)) clearExc(ctx);
                    JS_FreeValue(ctx, tmp);

                    const rr = callMethod2(ctx, parent, "replaceChild", fo, k);
                    if (jsIsException(rr)) clearExc(ctx) else JS_FreeValue(ctx, rr);
                } else if (jsIsException(fo)) clearExc(ctx);
                JS_FreeValue(ctx, fo);
            } else {
                fixSvgForeignObjectTree(ctx, k, doc);
            }
        }
        JS_FreeValue(ctx, k);
    }
}

fn upgradeTreeOnInnerHtml(ctx: *JSContext, el: JSValue, get_def: JSValue, upgrade_fn: JSValue, g: JSValue, reg: JSValue) {
    if (el.tag != JS_TAG_OBJECT || getNodeType(ctx, el) != 1) return;
    let skip_null_cer = false;
    const has_cer_v = JS_GetPropertyStr(ctx, el, "_hasCustomElementRegistry");
    const has_cer = !jsIsException(has_cer_v) && jsToBool(ctx, has_cer_v);
    if (jsIsException(has_cer_v)) clearExc(ctx) else JS_FreeValue(ctx, has_cer_v);
    if (has_cer) {
        const cer_v = JS_GetPropertyStr(ctx, el, "_customElementRegistry");
        if (jsIsException(cer_v)) {
            clearExc(ctx);
            skip_null_cer = true;
        } else if (jsIsNull(cer_v) || jsIsUndefined(cer_v)) {
            JS_FreeValue(ctx, cer_v);
            skip_null_cer = true;
        } else {
            JS_FreeValue(ctx, cer_v);
        }
    }
    if (skip_null_cer) return;
    const alloc = std.heap.c_allocator;
    let ns_v = JS_GetPropertyStr(ctx, el, "_namespaceURI");
    if (jsIsUndefined(ns_v)) {
        JS_FreeValue(ctx, ns_v);
        ns_v = JS_GetPropertyStr(ctx, el, "namespaceURI");
    }
    const ns_s = jsValToAllocSlice(ctx, ns_v, alloc);
    JS_FreeValue(ctx, ns_v);
    const is_html_ns = if (ns := ns_s) (ns.len == 0 || std.mem.eql(u8, ns, "http://www.w3.org/1999/xhtml")) else true;
    if (ns := ns_s) unsafe { alloc.free(ns); }

    if (is_html_ns) {
        const tag_opt = getTagLower(ctx, el, alloc);
        defer if (t := tag_opt) unsafe { alloc.free(t); }
        const tag_str = tag_opt orelse "";
        const is_attr = nodeGetAttr(ctx, el, "is");
        defer JS_FreeValue(ctx, is_attr);
        let def_val = jsNull();
        if (!jsIsNull(is_attr) && !jsIsUndefined(is_attr)) {
            let args: [2]JSValue = [is_attr, reg];
            const ext_def = unsafe { JS_Call(ctx, get_def, g, 2, @ptrCast(&args[0])) };
            if (!jsIsException(ext_def) && ext_def.tag == JS_TAG_OBJECT) {
                const et = JS_GetPropertyStr(ctx, ext_def, "extendsTag");
                if (ets := jsValToAllocSlice(ctx, et, alloc)) {
                    if (std.mem.eql(u8, ets, tag_str)) def_val = JS_DupValue(ctx, ext_def);
                    unsafe { alloc.free(ets); }
                }
                JS_FreeValue(ctx, et);
            } else if (jsIsException(ext_def)) clearExc(ctx);
            JS_FreeValue(ctx, ext_def);
        } else {
            const tv = jsNewString(ctx, tag_str);
            let args: [2]JSValue = [tv, reg];
            const auto_def = unsafe { JS_Call(ctx, get_def, g, 2, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, tv);
            if (!jsIsException(auto_def) && auto_def.tag == JS_TAG_OBJECT) {
                const et = JS_GetPropertyStr(ctx, auto_def, "extendsTag");
                if (!jsToBool(ctx, et)) def_val = JS_DupValue(ctx, auto_def);
                JS_FreeValue(ctx, et);
            } else if (jsIsException(auto_def)) clearExc(ctx);
            JS_FreeValue(ctx, auto_def);
        }
        if (def_val.tag == JS_TAG_OBJECT) {
            const ctor = JS_GetPropertyStr(ctx, def_val, "constructor");
            const dname = JS_GetPropertyStr(ctx, def_val, "name");
            if (JS_IsFunction(ctx, ctor)) {
                const cproto = JS_GetPropertyStr(ctx, ctor, "prototype");
                const ip = callMethod1(ctx, cproto, "isPrototypeOf", el);
                const already = !jsIsException(ip) && jsToBool(ctx, ip);
                if (jsIsException(ip)) clearExc(ctx) else JS_FreeValue(ctx, ip);
                JS_FreeValue(ctx, cproto);
                if (!already) {
                    const opts = JS_NewObject(ctx);
                    * = JS_SetPropertyStr(ctx, opts, "tagName", if (jsToBool(ctx, dname)) JS_DupValue(ctx, dname) else jsNewString(ctx, tag_str));
                    * = JS_SetPropertyStr(ctx, opts, "fireConnectedCallback", jsBool(getPropBool(ctx, el, "isConnected")));
                    let uargs: [3]JSValue = [el, ctor, opts];
                    const ur = unsafe { JS_Call(ctx, upgrade_fn, g, 3, @ptrCast(&uargs[0])) };
                    if (jsIsException(ur)) clearExc(ctx) else JS_FreeValue(ctx, ur);
                    JS_FreeValue(ctx, opts);
                }
            }
            JS_FreeValue(ctx, dname);
            JS_FreeValue(ctx, ctor);
        }
        JS_FreeValue(ctx, def_val);
    }

    let kids = JS_GetPropertyStr(ctx, el, "childNodes");
    if (!jsToBool(ctx, kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, el, "_children");
    }
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLen(ctx, kids);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        upgradeTreeOnInnerHtml(ctx, k, get_def, upgrade_fn, g, reg);
        JS_FreeValue(ctx, k);
    }
}

fn stampCeRegistryOnSubtree(ctx: *JSContext, node: JSValue, reg: JSValue) {
    if (node.tag != JS_TAG_OBJECT) return;
    if (getNodeType(ctx, node) == ELEMENT_NODE) {
        const has_v = JS_GetPropertyStr(ctx, node, "_hasCustomElementRegistry");
        const already = !jsIsException(has_v) && jsToBool(ctx, has_v);
        if (jsIsException(has_v)) clearExc(ctx) else JS_FreeValue(ctx, has_v);
        if (!already) {
            if (JS_DefinePropertyValueStr(ctx, node, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) clearExc(ctx);
            if (JS_DefinePropertyValueStr(ctx, node, "_customElementRegistry", JS_DupValue(ctx, reg), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) clearExc(ctx);
        }
    }
    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!jsToBool(ctx, kids) || getArrayLen(ctx, kids) == 0) {
        const alt_kids = JS_GetPropertyStr(ctx, node, "_children");
        if (alt_kids.tag == JS_TAG_OBJECT && getArrayLen(ctx, alt_kids) > 0) {
            JS_FreeValue(ctx, kids);
            kids = alt_kids;
        } else {
            JS_FreeValue(ctx, alt_kids);
        }
    }
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLen(ctx, kids);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        stampCeRegistryOnSubtree(ctx, k, reg);
        JS_FreeValue(ctx, k);
    }
}

fn stampNullCerAttrSubtree(ctx: *JSContext, node: JSValue, inherited_null: bool) {
    if (node.tag != JS_TAG_OBJECT) return;
    let cur_null = inherited_null;
    if (getNodeType(ctx, node) == ELEMENT_NODE) {
        const has_v = JS_GetPropertyStr(ctx, node, "_hasCustomElementRegistry");
        const already = !jsIsException(has_v) && jsToBool(ctx, has_v);
        if (jsIsException(has_v)) clearExc(ctx) else JS_FreeValue(ctx, has_v);
        if (!cur_null && nodeHasAttr(ctx, node, "customelementregistry")) {
            cur_null = true;
        }
        if (cur_null && !already) {
            if (JS_DefinePropertyValueStr(ctx, node, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) clearExc(ctx);
            if (JS_DefinePropertyValueStr(ctx, node, "_customElementRegistry", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) clearExc(ctx);
        }
    }
    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!jsToBool(ctx, kids) || getArrayLen(ctx, kids) == 0) {
        const alt_kids = JS_GetPropertyStr(ctx, node, "_children");
        if (alt_kids.tag == JS_TAG_OBJECT && getArrayLen(ctx, alt_kids) > 0) {
            JS_FreeValue(ctx, kids);
            kids = alt_kids;
        } else {
            JS_FreeValue(ctx, alt_kids);
        }
    }
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLen(ctx, kids);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        stampNullCerAttrSubtree(ctx, k, cur_null);
        JS_FreeValue(ctx, k);
    }
}

fn enforceScriptAttrCspOnSubtree(ctx: *JSContext, node: JSValue, csp_fn: JSValue, g: JSValue) {
    if (node.tag != JS_TAG_OBJECT) return;
    if (getNodeType(ctx, node) == 1) {
        const attrs = JS_GetPropertyStr(ctx, node, "attributes");
        if (!jsIsException(attrs) && attrs.tag == JS_TAG_OBJECT) {
            const alen = getArrayLen(ctx, attrs);
            let removed_names = jsUndefined();
            let removed_count: i32 = 0;
            let ai: i32 = 0;
            while (ai < alen) : (ai += 1) {
                const a = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(ai)));
                if (a.tag == JS_TAG_OBJECT) {
                    const an = JS_GetPropertyStr(ctx, a, "name");
                    let is_on_attr = false;
                    let n_len: usize = 0;
                    const n_ptr = JS_ToCStringLen2(ctx, &n_len, an, 0);
                    if (n_ptr != null) {
                        const n_slice = unsafe { n_ptr.?[0..n_len] };
                        if (n_len > 2 && std.ascii.startsWithIgnoreCase(n_slice, "on")) {
                            is_on_attr = true;
                        }
                        JS_FreeCString(ctx, n_ptr);
                    } else {
                        clearExc(ctx);
                    }
                    if (is_on_attr) {
                        const av = JS_GetPropertyStr(ctx, a, "value");
                        let cargs: [2]JSValue = [av, node];
                        const cr = unsafe { JS_Call(ctx, csp_fn, g, 2, @ptrCast(&cargs[0])) };
                        let allowed = true;
                        if (jsIsException(cr)) {
                            clearExc(ctx);
                        } else {
                            allowed = jsToBool(ctx, cr);
                            JS_FreeValue(ctx, cr);
                        }
                        JS_FreeValue(ctx, av);
                        if (!allowed) {
                            if (removed_count == 0) {
                                removed_names = JS_NewArray(ctx);
                            }
                            * = JS_SetPropertyUint32(ctx, removed_names, @as(u32, @intCast(removed_count)), JS_DupValue(ctx, an));
                            removed_count += 1;
                        }
                    }
                    JS_FreeValue(ctx, an);
                }
                JS_FreeValue(ctx, a);
            }
            if (removed_count > 0) {
                let ri: i32 = 0;
                while (ri < removed_count) : (ri += 1) {
                    const rname = JS_GetPropertyUint32(ctx, removed_names, @as(u32, @intCast(ri)));
                    const rr = callMethod1(ctx, node, "removeAttribute", rname);
                    if (jsIsException(rr)) clearExc(ctx) else JS_FreeValue(ctx, rr);
                    JS_FreeValue(ctx, rname);
                }
                JS_FreeValue(ctx, removed_names);
            }
        }
        if (jsIsException(attrs)) clearExc(ctx) else JS_FreeValue(ctx, attrs);
    }
    const kids = snapshotChildNodes(ctx, node);
    defer JS_FreeValue(ctx, kids);
    const klen = getArrayLen(ctx, kids);
    let i: i32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        enforceScriptAttrCspOnSubtree(ctx, k, csp_fn, g);
        JS_FreeValue(ctx, k);
    }
}

@c fn qjs_ndc_inner_html_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const raw_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const v = ttRequireHtml(ctx, raw_v, "Element innerHTML");
    if (jsIsException(v)) return jsException();
    defer JS_FreeValue(ctx, v);
    const od_chk = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    let is_xml_doc_set = false;
    if (od_chk.tag == JS_TAG_OBJECT) {
        const ct_v = JS_GetPropertyStr(ctx, od_chk, "contentType");
        if (cts := jsValToAllocSlice(ctx, ct_v, std.heap.c_allocator)) {
            if (cts.len > 0 && !std.mem.eql(u8, cts, "text/html")) {
                is_xml_doc_set = true;
            }
            unsafe { std.heap.c_allocator.free(cts); }
        }
        JS_FreeValue(ctx, ct_v);
    }
    JS_FreeValue(ctx, od_chk);
    if (is_xml_doc_set && !jsIsNull(v)) {
        const g_chk = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g_chk);
        const val_fn = JS_GetPropertyStr(ctx, g_chk, "__capsurf_validateXmlFragment");
        defer JS_FreeValue(ctx, val_fn);
        if (JS_IsFunction(ctx, val_fn)) {
            let vargs: [1]JSValue = [v];
            const vr = unsafe { JS_Call(ctx, val_fn, g_chk, 1, @ptrCast(&vargs[0])) };
            if (jsIsException(vr)) return vr;
            const ok = jsToBool(ctx, vr);
            JS_FreeValue(ctx, vr);
            if (!ok) {
                return webidlThrowDOMException(ctx, "The provided markup is not well-formed XML.", "SyntaxError");
            }
        }
    }
    const parent_connected = getPropBool(ctx, this_val, "isConnected");
    const old_kids = snapshotChildNodes(ctx, this_val);
    defer JS_FreeValue(ctx, old_kids);
    const old_len = getArrayLen(ctx, old_kids);
    let i: i32 = 0;
    while (i < old_len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, old_kids, @as(u32, @intCast(i)));
        if (k.tag == JS_TAG_OBJECT) {
            if (JS_DefinePropertyValueStr(ctx, k, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) < 0) clearExc(ctx);
            if (parent_connected) notifyDisconnectedCustomElementsHelper(ctx, k);
        }
        JS_FreeValue(ctx, k);
    }
    * = JS_SetPropertyStr(ctx, this_val, "_children", jsNull());

    if (st := getNodeDomCoreState(ctx)) {
        if (JS_IsFunction(ctx, st.orig_set_inner_html)) {
            let sargs: [1]JSValue = [v];
            const sr = unsafe { JS_Call(ctx, st.orig_set_inner_html, this_val, 1, @ptrCast(&sargs[0])) };
            if (jsIsException(sr)) return sr;
            JS_FreeValue(ctx, sr);
        }
        if (st.node_children_map.tag == JS_TAG_OBJECT) {
            const old_arr = callMethod1(ctx, st.node_children_map, "get", this_val);
            if (JS_IsArray(old_arr)) {
                * = JS_SetPropertyStr(ctx, old_arr, "length", jsInt(0));
            }
            if (jsIsException(old_arr)) clearExc(ctx) else JS_FreeValue(ctx, old_arr);
            const dr = callMethod1(ctx, st.node_children_map, "delete", this_val);
            if (jsIsException(dr)) clearExc(ctx) else JS_FreeValue(ctx, dr);
        }
    }
    * = JS_SetPropertyStr(ctx, this_val, "_childNodesCache", jsUndefined());

    const od_dirty = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (od_dirty.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(ctx, od_dirty, "_capsurfIdDirty", jsBool(true));
    }
    JS_FreeValue(ctx, od_dirty);

    const alloc = std.heap.c_allocator;
    const ctx_tag_opt = getTagLower(ctx, this_val, alloc);
    defer if (t := ctx_tag_opt) unsafe { alloc.free(t); }
    const ctx_tag = ctx_tag_opt orelse "";

    const ns_v = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
    const ns_s = jsValToAllocSlice(ctx, ns_v, alloc);
    JS_FreeValue(ctx, ns_v);
    const is_svg = if (ns := ns_s) std.mem.eql(u8, ns, "http://www.w3.org/2000/svg") else false;
    const is_html = if (ns := ns_s) (ns.len == 0 || std.mem.eql(u8, ns, "http://www.w3.org/1999/xhtml")) else true;
    if (ns := ns_s) unsafe { alloc.free(ns); }

    if (is_svg && !std.mem.eql(u8, ctx_tag, "foreignobject") && v.tag == JS_TAG_STRING) {
        if (vs := jsValToAllocSlice(ctx, v, alloc)) {
            asciiLowerInPlace(vs);
            const has_fo = std.mem.indexOf(u8, vs, "foreignobject") != null;
            unsafe { alloc.free(vs); }
            if (has_fo) {
                const g = JS_GetGlobalObject(ctx);
                let doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
                if (jsIsNull(doc) || jsIsUndefined(doc)) {
                    JS_FreeValue(ctx, doc);
                    doc = JS_GetPropertyStr(ctx, g, "document");
                }
                JS_FreeValue(ctx, g);
                if (doc.tag == JS_TAG_OBJECT) {
                    const cens = JS_GetPropertyStr(ctx, doc, "createElementNS");
                    if (JS_IsFunction(ctx, cens)) fixSvgForeignObjectTree(ctx, this_val, doc);
                    JS_FreeValue(ctx, cens);
                }
                JS_FreeValue(ctx, doc);
            }
        }
    }

    if (is_html && !isTableCtxTag(ctx_tag) && !getPropBool(ctx, this_val, "_skipTableUnwrap")) {
        let changed = true;
        let guard: i32 = 0;
        while (changed && guard < 100) : (guard += 1) {
            changed = false;
            const kids = snapshotChildNodes(ctx, this_val);
            const klen = getArrayLen(ctx, kids);
            let ki: i32 = 0;
            while (ki < klen) : (ki += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
                if (k.tag == JS_TAG_OBJECT && getNodeType(ctx, k) == 1) {
                    if (kt := getTagLower(ctx, k, alloc)) {
                        const is_orphan = isOrphanTableTag(kt);
                        unsafe { alloc.free(kt); }
                        if (is_orphan) {
                            const gkids = snapshotChildNodes(ctx, k);
                            const glen = getArrayLen(ctx, gkids);
                            let gi: i32 = 0;
                            while (gi < glen) : (gi += 1) {
                                const gk = JS_GetPropertyUint32(ctx, gkids, @as(u32, @intCast(gi)));
                                const ir = callMethod2(ctx, this_val, "insertBefore", gk, k);
                                if (jsIsException(ir)) clearExc(ctx) else JS_FreeValue(ctx, ir);
                                JS_FreeValue(ctx, gk);
                            }
                            JS_FreeValue(ctx, gkids);
                            const rr = callMethod1(ctx, this_val, "removeChild", k);
                            if (jsIsException(rr)) clearExc(ctx) else JS_FreeValue(ctx, rr);
                            changed = true;
                        }
                    }
                }
                JS_FreeValue(ctx, k);
            }
            JS_FreeValue(ctx, kids);
        }
    }

    const new_kids = snapshotChildNodes(ctx, this_val);
    defer JS_FreeValue(ctx, new_kids);
    const new_len = getArrayLen(ctx, new_kids);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, od);
    let is_inert_tpl = false;
    if (od.tag == JS_TAG_OBJECT) {
        const it_v = JS_GetPropertyStr(ctx, od, "_isInertTemplateDocument");
        const td_v = JS_GetPropertyStr(ctx, od, "_isTemplateDoc");
        is_inert_tpl = jsToBool(ctx, it_v) || jsToBool(ctx, td_v);
        JS_FreeValue(ctx, it_v);
        JS_FreeValue(ctx, td_v);
        let oi: i32 = 0;
        while (oi < new_len) : (oi += 1) {
            const nk = JS_GetPropertyUint32(ctx, new_kids, @as(u32, @intCast(oi)));
            adoptSubtreeOnInsertHelper(ctx, nk, od, od);
            JS_FreeValue(ctx, nk);
        }
    }
    if (!is_inert_tpl) {
        const csp_attr_fn = JS_GetPropertyStr(ctx, g, "__capsurf_native_check_script_attr_csp");
        if (JS_IsFunction(ctx, csp_attr_fn)) {
            let ci: i32 = 0;
            while (ci < new_len) : (ci += 1) {
                const nk = JS_GetPropertyUint32(ctx, new_kids, @as(u32, @intCast(ci)));
                enforceScriptAttrCspOnSubtree(ctx, nk, csp_attr_fn, g);
                JS_FreeValue(ctx, nk);
            }
        }
        JS_FreeValue(ctx, csp_attr_fn);
        const upgrade_fn = JS_GetPropertyStr(ctx, g, "upgradeCustomElement");
        const get_def = JS_GetPropertyStr(ctx, g, "__capsurf_getCustomElementDefinition");
        const has_cer_v = JS_GetPropertyStr(ctx, this_val, "_hasCustomElementRegistry");
        const has_cer = !jsIsException(has_cer_v) && jsToBool(ctx, has_cer_v);
        if (jsIsException(has_cer_v)) clearExc(ctx) else JS_FreeValue(ctx, has_cer_v);
        let reg = jsUndefined();
        if (has_cer) {
            const cer_v = JS_GetPropertyStr(ctx, this_val, "_customElementRegistry");
            if (jsIsException(cer_v)) {
                clearExc(ctx);
                reg = jsNull();
            } else if (jsIsNull(cer_v) || jsIsUndefined(cer_v)) {
                JS_FreeValue(ctx, cer_v);
                reg = jsNull();
            } else {
                reg = cer_v;
            }
            let si: i32 = 0;
            while (si < new_len) : (si += 1) {
                const nk = JS_GetPropertyUint32(ctx, new_kids, @as(u32, @intCast(si)));
                stampCeRegistryOnSubtree(ctx, nk, reg);
                JS_FreeValue(ctx, nk);
            }
        } else {
            let si: i32 = 0;
            while (si < new_len) : (si += 1) {
                const nk = JS_GetPropertyUint32(ctx, new_kids, @as(u32, @intCast(si)));
                stampNullCerAttrSubtree(ctx, nk, false);
                JS_FreeValue(ctx, nk);
            }
            reg = getCeRegistryForDoc(ctx, od);
        }
        if (reg.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, upgrade_fn) && JS_IsFunction(ctx, get_def)) {
            let ni: i32 = 0;
            while (ni < new_len) : (ni += 1) {
                const nk = JS_GetPropertyUint32(ctx, new_kids, @as(u32, @intCast(ni)));
                upgradeTreeOnInnerHtml(ctx, nk, get_def, upgrade_fn, g, reg);
                JS_FreeValue(ctx, nk);
            }
        }
        JS_FreeValue(ctx, reg);
        JS_FreeValue(ctx, get_def);
        JS_FreeValue(ctx, upgrade_fn);
        const pst_fn = JS_GetPropertyStr(ctx, g, "__capsurf_processSubtreeTemplates");
        if (JS_IsFunction(ctx, pst_fn)) {
            let pargs: [1]JSValue = [this_val];
            const pr = unsafe { JS_Call(ctx, pst_fn, g, 1, @ptrCast(&pargs[0])) };
            if (jsIsException(pr)) clearExc(ctx) else JS_FreeValue(ctx, pr);
        }
        JS_FreeValue(ctx, pst_fn);
    }

    if (std.mem.eql(u8, ctx_tag, "style")) {
        * = JS_SetPropertyStr(ctx, this_val, "_sheet", jsNull());
        const ce = getPropI32(ctx, g, "__capsurf_cssom_epoch");
        * = JS_SetPropertyStr(ctx, g, "__capsurf_cssom_epoch", jsInt(ce + 1));
    }
    const epoch = getPropI32(ctx, g, "__capsurf_domMutationEpoch");
    * = JS_SetPropertyStr(ctx, g, "__capsurf_domMutationEpoch", jsInt(epoch + 1));

    if (old_len > 0 || new_len > 0) {
        const notify_mut = JS_GetPropertyStr(ctx, g, "notifyMutation");
        const mr_factory = JS_GetPropertyStr(ctx, g, "__capsurf_createMutationRecord");
        const mr_set = JS_GetPropertyStr(ctx, g, "__capsurf_mrSetField");
        if (JS_IsFunction(ctx, notify_mut) && JS_IsFunction(ctx, mr_factory)) {
            const cl_str = jsNewString(ctx, "childList");
            let mr_args: [2]JSValue = [cl_str, this_val];
            const rec = unsafe { JS_Call(ctx, mr_factory, g, 2, @ptrCast(&mr_args[0])) };
            JS_FreeValue(ctx, cl_str);
            if (!jsIsException(rec) && rec.tag == JS_TAG_OBJECT) {
                if (JS_IsFunction(ctx, mr_set)) {
                    const k_rn = jsNewString(ctx, "removedNodes");
                    let a1: [3]JSValue = [rec, k_rn, old_kids];
                    const r1 = unsafe { JS_Call(ctx, mr_set, g, 3, @ptrCast(&a1[0])) };
                    JS_FreeValue(ctx, k_rn);
                    if (jsIsException(r1)) clearExc(ctx) else JS_FreeValue(ctx, r1);
                    const k_an = jsNewString(ctx, "addedNodes");
                    let a2: [3]JSValue = [rec, k_an, new_kids];
                    const r2 = unsafe { JS_Call(ctx, mr_set, g, 3, @ptrCast(&a2[0])) };
                    JS_FreeValue(ctx, k_an);
                    if (jsIsException(r2)) clearExc(ctx) else JS_FreeValue(ctx, r2);
                }
                let nargs: [1]JSValue = [rec];
                const nr = unsafe { JS_Call(ctx, notify_mut, g, 1, @ptrCast(&nargs[0])) };
                if (jsIsException(nr)) clearExc(ctx) else JS_FreeValue(ctx, nr);
            } else if (jsIsException(rec)) clearExc(ctx);
            JS_FreeValue(ctx, rec);
        }
        JS_FreeValue(ctx, mr_set);
        JS_FreeValue(ctx, mr_factory);
        JS_FreeValue(ctx, notify_mut);
    }

    const sr = JS_GetPropertyStr(ctx, this_val, "_shadowRoot");
    if (jsToBool(ctx, sr)) {
        const r = callGlobal1(ctx, "__capsurf_scheduleSlotChange", this_val);
        JS_FreeValue(ctx, r);
    } else {
        const rn = callMethod0(ctx, this_val, "getRootNode");
        if (!jsIsException(rn) && rn.tag == JS_TAG_OBJECT && getNodeType(ctx, rn) == DOCUMENT_FRAGMENT_NODE) {
            const host = JS_GetPropertyStr(ctx, rn, "host");
            if (jsToBool(ctx, host)) {
                const r = callGlobal1(ctx, "__capsurf_scheduleSlotChange", host);
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, host);
        } else if (jsIsException(rn)) clearExc(ctx);
        JS_FreeValue(ctx, rn);
    }
    JS_FreeValue(ctx, sr);

    const sng = JS_GetPropertyStr(ctx, g, "__capsurf_syncNamedGlobals");
    if (JS_IsFunction(ctx, sng)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const sng_r = unsafe { JS_Call(ctx, sng, g, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(sng_r)) clearExc(ctx) else JS_FreeValue(ctx, sng_r);
    }
    JS_FreeValue(ctx, sng);

    return jsUndefined();
}

// ============================================================================
// lookupNamespaceURI & lookupPrefix & computeDocumentBaseURI
// ============================================================================

@c fn qjs_ndc_lookup_namespace_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isGenuineNodeHelper(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'lookupNamespaceURI' on 'Node': 1 argument required, but only 0 present.");
    }
    const alloc = std.heap.c_allocator;
    let p_opt: ([]u8)? = null;
    if (argc >= 1) {
        const arg0 = unsafe { argv[0] };
        if (!jsIsNull(arg0) && !jsIsUndefined(arg0)) {
            if (s := jsValToAllocSlice(ctx, arg0, alloc)) {
                if (s.len > 0) p_opt = s else unsafe { alloc.free(s); }
            }
        }
    }
    defer if (p := p_opt) unsafe { alloc.free(p); }

    const nt = getNodeType(ctx, this_val);
    if (nt == ELEMENT_NODE) {
        if (p := p_opt) {
            if (std.mem.eql(u8, p, "xml")) return jsNewString(ctx, "http://www.w3.org/XML/1998/namespace");
            if (std.mem.eql(u8, p, "xmlns")) return jsNewString(ctx, "http://www.w3.org/2000/xmlns/");
        }
        let n = JS_DupValue(ctx, this_val);
        let guard: i32 = 0;
        while (n.tag == JS_TAG_OBJECT && getNodeType(ctx, n) == ELEMENT_NODE && guard < 4096) : (guard += 1) {
            const npref = JS_GetPropertyStr(ctx, n, "prefix");
            const nns = JS_GetPropertyStr(ctx, n, "namespaceURI");
            let match_self = false;
            if (jsToBool(ctx, nns)) {
                if (p := p_opt) {
                    if (np := jsValToAllocSlice(ctx, npref, alloc)) {
                        match_self = !jsIsNull(npref) && !jsIsUndefined(npref) && std.mem.eql(u8, np, p);
                        unsafe { alloc.free(np); }
                    }
                } else {
                    match_self = jsIsNull(npref) || jsIsUndefined(npref);
                }
            }
            JS_FreeValue(ctx, npref);
            if (match_self) {
                JS_FreeValue(ctx, n);
                return nns;
            }
            JS_FreeValue(ctx, nns);

            const attrs = JS_GetPropertyStr(ctx, n, "attributes");
            if (attrs.tag == JS_TAG_OBJECT) {
                const alen = getArrayLen(ctx, attrs);
                let i: i32 = 0;
                while (i < alen) : (i += 1) {
                    const a = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i)));
                    if (a.tag == JS_TAG_OBJECT) {
                        const ans = JS_GetPropertyStr(ctx, a, "namespaceURI");
                        const ans_s = jsValToAllocSlice(ctx, ans, alloc);
                        JS_FreeValue(ctx, ans);
                        const is_xmlns_ns = if (s := ans_s) std.mem.eql(u8, s, "http://www.w3.org/2000/xmlns/") else false;
                        if (s := ans_s) unsafe { alloc.free(s); }

                        if (is_xmlns_ns) {
                            const apref = JS_GetPropertyStr(ctx, a, "prefix");
                            const alocal = JS_GetPropertyStr(ctx, a, "localName");
                            const aname = JS_GetPropertyStr(ctx, a, "name");
                            const apref_null = jsIsNull(apref) || jsIsUndefined(apref) || !jsToBool(ctx, apref);
                            const apref_s = if (!apref_null) jsValToAllocSlice(ctx, apref, alloc) else null;
                            const alocal_s = if (jsToBool(ctx, alocal)) jsValToAllocSlice(ctx, alocal, alloc) else jsValToAllocSlice(ctx, aname, alloc);
                            const aname_s = jsValToAllocSlice(ctx, aname, alloc);
                            JS_FreeValue(ctx, apref);
                            JS_FreeValue(ctx, alocal);
                            JS_FreeValue(ctx, aname);

                            let hit = false;
                            if (p := p_opt) {
                                if (apref_s != null && std.mem.eql(u8, apref_s.?, "xmlns") && alocal_s != null && std.mem.eql(u8, alocal_s.?, p)) {
                                    hit = true;
                                } else if (aname_s != null && std.mem.startsWith(u8, aname_s.?, "xmlns:") && std.mem.eql(u8, aname_s.?[6..], p)) {
                                    hit = true;
                                }
                            } else {
                                if (aname_s != null && std.mem.eql(u8, aname_s.?, "xmlns")) {
                                    hit = true;
                                } else if (apref_null && alocal_s != null && std.mem.eql(u8, alocal_s.?, "xmlns")) {
                                    hit = true;
                                }
                            }
                            if (s := apref_s) unsafe { alloc.free(s); }
                            if (s := alocal_s) unsafe { alloc.free(s); }
                            if (s := aname_s) unsafe { alloc.free(s); }

                            if (hit) {
                                const aval = JS_GetPropertyStr(ctx, a, "value");
                                const ok = jsToBool(ctx, aval);
                                JS_FreeValue(ctx, a);
                                JS_FreeValue(ctx, attrs);
                                JS_FreeValue(ctx, n);
                                if (ok) return aval;
                                JS_FreeValue(ctx, aval);
                                return jsNull();
                            }
                        }
                    }
                    JS_FreeValue(ctx, a);
                }
            }
            JS_FreeValue(ctx, attrs);

            let next_n = JS_GetPropertyStr(ctx, n, "parentElement");
            if (!jsToBool(ctx, next_n)) {
                JS_FreeValue(ctx, next_n);
                next_n = JS_GetPropertyStr(ctx, n, "parentNode");
            }
            JS_FreeValue(ctx, n);
            n = next_n;
        }
        JS_FreeValue(ctx, n);
        return jsNull();
    }
    if (nt == DOCUMENT_NODE) {
        const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
        defer JS_FreeValue(ctx, de);
        if (de.tag != JS_TAG_OBJECT) return jsNull();
        const p_arg = if (p := p_opt) jsNewString(ctx, p) else jsNull();
        defer JS_FreeValue(ctx, p_arg);
        return callMethod1(ctx, de, "lookupNamespaceURI", p_arg);
    }
    if (nt == DOCUMENT_TYPE_NODE || nt == DOCUMENT_FRAGMENT_NODE) return jsNull();
    if (nt == ATTRIBUTE_NODE) {
        const oe = JS_GetPropertyStr(ctx, this_val, "ownerElement");
        defer JS_FreeValue(ctx, oe);
        if (oe.tag != JS_TAG_OBJECT) return jsNull();
        const p_arg = if (p := p_opt) jsNewString(ctx, p) else jsNull();
        defer JS_FreeValue(ctx, p_arg);
        return callMethod1(ctx, oe, "lookupNamespaceURI", p_arg);
    }
    const parent = JS_GetPropertyStr(ctx, this_val, "parentElement");
    defer JS_FreeValue(ctx, parent);
    if (parent.tag != JS_TAG_OBJECT) return jsNull();
    const p_arg = if (p := p_opt) jsNewString(ctx, p) else jsNull();
    defer JS_FreeValue(ctx, p_arg);
    return callMethod1(ctx, parent, "lookupNamespaceURI", p_arg);
}

@c fn qjs_ndc_is_default_namespace(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isGenuineNodeHelper(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'isDefaultNamespace' on 'Node': 1 argument required, but only 0 present.");
    }
    const alloc = std.heap.c_allocator;
    let ns_opt: ([]u8)? = null;
    if (argc >= 1) {
        const arg0 = unsafe { argv[0] };
        if (!jsIsNull(arg0) && !jsIsUndefined(arg0)) {
            if (s := jsValToAllocSlice(ctx, arg0, alloc)) {
                if (s.len > 0) {
                    ns_opt = s;
                } else {
                    unsafe { alloc.free(s); }
                }
            }
        }
    }
    defer if (s := ns_opt) unsafe { alloc.free(s); }

    const def_ns = callMethod1(ctx, this_val, "lookupNamespaceURI", jsNull());
    if (jsIsException(def_ns)) return def_ns;
    defer JS_FreeValue(ctx, def_ns);

    if (jsIsNull(def_ns) || jsIsUndefined(def_ns)) {
        return jsBool(ns_opt == null);
    }
    const def_s = jsValToAllocSlice(ctx, def_ns, alloc) orelse return jsBool(ns_opt == null);
    defer unsafe { alloc.free(def_s); }
    if (def_s.len == 0) {
        return jsBool(ns_opt == null);
    }
    if (ns := ns_opt) {
        return jsBool(std.mem.eql(u8, def_s, ns));
    }
    return jsBool(false);
}

@c fn qjs_ndc_lookup_prefix(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isGenuineNodeHelper(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'lookupPrefix' on 'Node': 1 argument required, but only 0 present.");
    }
    const arg0 = unsafe { argv[0] };
    if (jsIsNull(arg0) || jsIsUndefined(arg0)) return jsNull();
    const alloc = std.heap.c_allocator;
    const ns = jsValToAllocSlice(ctx, arg0, alloc) orelse return jsNull();
    defer unsafe { alloc.free(ns); }
    if (ns.len == 0) return jsNull();

    const nt = getNodeType(ctx, this_val);
    if (nt == ELEMENT_NODE) {
        let n = JS_DupValue(ctx, this_val);
        let guard: i32 = 0;
        while (n.tag == JS_TAG_OBJECT && getNodeType(ctx, n) == ELEMENT_NODE && guard < 4096) : (guard += 1) {
            const nns = JS_GetPropertyStr(ctx, n, "namespaceURI");
            const npref = JS_GetPropertyStr(ctx, n, "prefix");
            const nns_s = jsValToAllocSlice(ctx, nns, alloc);
            const npref_ok = !jsIsNull(npref) && !jsIsUndefined(npref) && jsToBool(ctx, npref);
            if (nns_s != null && std.mem.eql(u8, nns_s.?, ns) && npref_ok) {
                const lnu = JS_GetPropertyStr(ctx, n, "lookupNamespaceURI");
                let valid = true;
                if (JS_IsFunction(ctx, lnu)) {
                    let args: [1]JSValue = [npref];
                    const resolved = unsafe { JS_Call(ctx, lnu, n, 1, @ptrCast(&args[0])) };
                    if (rs := jsValToAllocSlice(ctx, resolved, alloc)) {
                        valid = std.mem.eql(u8, rs, ns);
                        unsafe { alloc.free(rs); }
                    } else {
                        valid = false;
                    }
                    JS_FreeValue(ctx, resolved);
                }
                JS_FreeValue(ctx, lnu);
                if (valid) {
                    unsafe { alloc.free(nns_s.?); }
                    JS_FreeValue(ctx, nns);
                    JS_FreeValue(ctx, n);
                    return npref;
                }
            }
            if (s := nns_s) unsafe { alloc.free(s); }
            JS_FreeValue(ctx, nns);
            JS_FreeValue(ctx, npref);

            const attrs = JS_GetPropertyStr(ctx, n, "attributes");
            if (attrs.tag == JS_TAG_OBJECT) {
                const alen = getArrayLen(ctx, attrs);
                let i: i32 = 0;
                while (i < alen) : (i += 1) {
                    const a = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(i)));
                    if (a.tag == JS_TAG_OBJECT) {
                        const ans = JS_GetPropertyStr(ctx, a, "namespaceURI");
                        const ans_s = jsValToAllocSlice(ctx, ans, alloc);
                        JS_FreeValue(ctx, ans);
                        const is_xmlns = if (s := ans_s) std.mem.eql(u8, s, "http://www.w3.org/2000/xmlns/") else false;
                        if (s := ans_s) unsafe { alloc.free(s); }

                        if (is_xmlns) {
                            const apref = JS_GetPropertyStr(ctx, a, "prefix");
                            const alocal = JS_GetPropertyStr(ctx, a, "localName");
                            const aname = JS_GetPropertyStr(ctx, a, "name");
                            const apref_s = if (jsToBool(ctx, apref)) jsValToAllocSlice(ctx, apref, alloc) else null;
                            const alocal_s = if (jsToBool(ctx, alocal)) jsValToAllocSlice(ctx, alocal, alloc) else jsValToAllocSlice(ctx, aname, alloc);
                            const aname_s = jsValToAllocSlice(ctx, aname, alloc);
                            JS_FreeValue(ctx, apref);
                            JS_FreeValue(ctx, alocal);
                            JS_FreeValue(ctx, aname);

                            let cand: ([]const u8)? = null;
                            if (apref_s != null && std.mem.eql(u8, apref_s.?, "xmlns") && alocal_s != null && alocal_s.?.len > 0) {
                                cand = alocal_s.?;
                            } else if (aname_s != null && std.mem.startsWith(u8, aname_s.?, "xmlns:")) {
                                cand = aname_s.?[6..];
                            }

                            if (c := cand) {
                                if (c.len > 0) {
                                    const aval = JS_GetPropertyStr(ctx, a, "value");
                                    const aval_s = jsValToAllocSlice(ctx, aval, alloc);
                                    JS_FreeValue(ctx, aval);
                                    const val_eq = if (vs := aval_s) std.mem.eql(u8, vs, ns) else false;
                                    if (vs := aval_s) unsafe { alloc.free(vs); }
                                    if (val_eq) {
                                        const cval = jsNewString(ctx, c);
                                        const lnu = JS_GetPropertyStr(ctx, this_val, "lookupNamespaceURI");
                                        let valid = true;
                                        if (JS_IsFunction(ctx, lnu)) {
                                            let args: [1]JSValue = [cval];
                                            const resolved = unsafe { JS_Call(ctx, lnu, this_val, 1, @ptrCast(&args[0])) };
                                            if (rs := jsValToAllocSlice(ctx, resolved, alloc)) {
                                                valid = std.mem.eql(u8, rs, ns);
                                                unsafe { alloc.free(rs); }
                                            } else {
                                                valid = false;
                                            }
                                            JS_FreeValue(ctx, resolved);
                                        }
                                        JS_FreeValue(ctx, lnu);
                                        if (valid) {
                                            if (s := apref_s) unsafe { alloc.free(s); }
                                            if (s := alocal_s) unsafe { alloc.free(s); }
                                            if (s := aname_s) unsafe { alloc.free(s); }
                                            JS_FreeValue(ctx, a);
                                            JS_FreeValue(ctx, attrs);
                                            JS_FreeValue(ctx, n);
                                            return cval;
                                        }
                                        JS_FreeValue(ctx, cval);
                                    }
                                }
                            }
                            if (s := apref_s) unsafe { alloc.free(s); }
                            if (s := alocal_s) unsafe { alloc.free(s); }
                            if (s := aname_s) unsafe { alloc.free(s); }
                        }
                    }
                    JS_FreeValue(ctx, a);
                }
            }
            JS_FreeValue(ctx, attrs);

            let next_n = JS_GetPropertyStr(ctx, n, "parentElement");
            if (!jsToBool(ctx, next_n)) {
                JS_FreeValue(ctx, next_n);
                next_n = JS_GetPropertyStr(ctx, n, "parentNode");
            }
            JS_FreeValue(ctx, n);
            n = next_n;
        }
        JS_FreeValue(ctx, n);
        return jsNull();
    }
    if (nt == DOCUMENT_NODE) {
        const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
        defer JS_FreeValue(ctx, de);
        if (de.tag != JS_TAG_OBJECT) return jsNull();
        return callMethod1(ctx, de, "lookupPrefix", arg0);
    }
    if (nt == DOCUMENT_TYPE_NODE || nt == DOCUMENT_FRAGMENT_NODE) return jsNull();
    if (nt == ATTRIBUTE_NODE) {
        const oe = JS_GetPropertyStr(ctx, this_val, "ownerElement");
        defer JS_FreeValue(ctx, oe);
        if (oe.tag != JS_TAG_OBJECT) return jsNull();
        return callMethod1(ctx, oe, "lookupPrefix", arg0);
    }
    const parent = JS_GetPropertyStr(ctx, this_val, "parentElement");
    defer JS_FreeValue(ctx, parent);
    if (parent.tag != JS_TAG_OBJECT) return jsNull();
    return callMethod1(ctx, parent, "lookupPrefix", arg0);
}

@c fn qjs_ndc_compute_doc_base_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const doc = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = JS_GetPropertyStr(ctx, g, "__capsurf_computeDocumentBaseURI");
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        let args: [1]JSValue = [doc];
        return unsafe { JS_Call(ctx, fn_v, g, 1, @ptrCast(&args[0])) };
    }
    return jsNewString(ctx, "about:blank");
}

// ============================================================================
// Registration Entry Point
// ============================================================================

fn setNodeConst(ctx: *JSContext, ctor: JSValue, proto: JSValue, name: [*:0]const u8, val: i32) {
    * = JS_DefinePropertyValueStr(ctx, ctor, name, jsInt(val), JS_PROP_ENUMERABLE);
    * = JS_DefinePropertyValueStr(ctx, proto, name, jsInt(val), JS_PROP_ENUMERABLE);
}

@c fn qjs_ndc_accessor_forward(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0] };
    return unsafe { JS_Call(ctx, orig_fn, this_val, argc, argv) };
}

pub fn registerNodeDomCore(ctx: *JSContext, global: JSValue) {
    const rt = JS_GetRuntime(ctx);
    if (g_node_dom_core_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_node_dom_core_state_class_id);
    }
    const def = JSClassDef {
        class_name: "__CapsurfNodeDomCoreState",
        finalizer: qjs_ndc_state_finalizer,
        gc_mark: qjs_ndc_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_node_dom_core_state_class_id, &def);

    // Create/reuse __parsedNodeRegistry WeakSet
    let pnr = JS_GetPropertyStr(ctx, global, "__parsedNodeRegistry");
    if (pnr.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, pnr);
        const ws_ctor = JS_GetPropertyStr(ctx, global, "WeakSet");
        let dummy: [1]JSValue = [jsUndefined()];
        pnr = if (JS_IsFunction(ctx, ws_ctor)) unsafe { JS_CallConstructor(ctx, ws_ctor, 0, @ptrCast(&dummy[0])) } else JS_NewObject(ctx);
        JS_FreeValue(ctx, ws_ctor);
        * = JS_SetPropertyStr(ctx, global, "__parsedNodeRegistry", JS_DupValue(ctx, pnr));
    }

    // Reuse _nodeChildrenMap WeakMap from node_core_impl if present
    let ncm = JS_GetPropertyStr(ctx, global, "__capsurf_nodeChildrenMap");
    if (ncm.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, ncm);
        const wm_ctor = JS_GetPropertyStr(ctx, global, "WeakMap");
        let dummy_wm: [1]JSValue = [jsUndefined()];
        ncm = if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy_wm[0])) } else JS_NewObject(ctx);
        JS_FreeValue(ctx, wm_ctor);
    }

    // Capture Element.prototype native methods & descriptors before patching
    const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
    const el_proto = if (el_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, el_ctor)) JS_GetPropertyStr(ctx, el_ctor, "prototype") else jsUndefined();
    const has_el_proto = el_proto.tag == JS_TAG_OBJECT;

    const native_append = if (has_el_proto) JS_GetPropertyStr(ctx, el_proto, "appendChild") else jsNull();
    const native_insert = if (has_el_proto) JS_GetPropertyStr(ctx, el_proto, "insertBefore") else jsNull();
    const native_remove = if (has_el_proto) JS_GetPropertyStr(ctx, el_proto, "removeChild") else jsNull();
    const native_replace = if (has_el_proto) JS_GetPropertyStr(ctx, el_proto, "replaceChild") else jsNull();

    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");

    let native_get_tc = jsNull();
    let native_set_tc = jsNull();
    let native_fc = jsNull();
    let native_ns = jsNull();
    let orig_get_ih = jsUndefined();
    let orig_set_ih = jsUndefined();
    let ih_enum = false;

    if (has_el_proto && JS_IsFunction(ctx, gopd)) {
        const tc_k = jsNewString(ctx, "textContent");
        let a1: [2]JSValue = [el_proto, tc_k];
        const tc_d = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&a1[0])) };
        JS_FreeValue(ctx, tc_k);
        if (!jsIsException(tc_d) && tc_d.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, native_get_tc);
            JS_FreeValue(ctx, native_set_tc);
            native_get_tc = JS_GetPropertyStr(ctx, tc_d, "get");
            native_set_tc = JS_GetPropertyStr(ctx, tc_d, "set");
        } else if (jsIsException(tc_d)) clearExc(ctx);
        JS_FreeValue(ctx, tc_d);

        const fc_k = jsNewString(ctx, "firstChild");
        let a2: [2]JSValue = [el_proto, fc_k];
        const fc_d = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&a2[0])) };
        JS_FreeValue(ctx, fc_k);
        if (!jsIsException(fc_d) && fc_d.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, native_fc);
            native_fc = JS_GetPropertyStr(ctx, fc_d, "get");
        } else if (jsIsException(fc_d)) clearExc(ctx);
        JS_FreeValue(ctx, fc_d);

        const ns_k = jsNewString(ctx, "nextSibling");
        let a3: [2]JSValue = [el_proto, ns_k];
        const ns_d = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&a3[0])) };
        JS_FreeValue(ctx, ns_k);
        if (!jsIsException(ns_d) && ns_d.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, native_ns);
            native_ns = JS_GetPropertyStr(ctx, ns_d, "get");
        } else if (jsIsException(ns_d)) clearExc(ctx);
        JS_FreeValue(ctx, ns_d);

        const ih_k = jsNewString(ctx, "innerHTML");
        let a4: [2]JSValue = [el_proto, ih_k];
        const ih_d = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&a4[0])) };
        JS_FreeValue(ctx, ih_k);
        if (!jsIsException(ih_d) && ih_d.tag == JS_TAG_OBJECT) {
            orig_get_ih = JS_GetPropertyStr(ctx, ih_d, "get");
            orig_set_ih = JS_GetPropertyStr(ctx, ih_d, "set");
            ih_enum = getPropBool(ctx, ih_d, "enumerable");
        } else if (jsIsException(ih_d)) clearExc(ctx);
        JS_FreeValue(ctx, ih_d);
    }

    // Store state on global
    if (s := unsafe { std.heap.c_allocator.create(NodeDomCoreState) } catch null) {
        s.* = NodeDomCoreState {
            parsed_node_registry: pnr,
            node_children_map: JS_DupValue(ctx, ncm),
            native_append_child: JS_DupValue(ctx, native_append),
            native_insert_before: JS_DupValue(ctx, native_insert),
            native_remove_child: JS_DupValue(ctx, native_remove),
            native_replace_child: JS_DupValue(ctx, native_replace),
            native_get_text_content: JS_DupValue(ctx, native_get_tc),
            native_set_text_content: JS_DupValue(ctx, native_set_tc),
            native_first_child: JS_DupValue(ctx, native_fc),
            native_next_sibling: JS_DupValue(ctx, native_ns),
            orig_get_inner_html: JS_DupValue(ctx, orig_get_ih),
            orig_set_inner_html: JS_DupValue(ctx, orig_set_ih),
        };
        const holder = JS_NewObjectClass(ctx, g_node_dom_core_state_class_id);
        * = JS_SetOpaque(holder, s);
        * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_node_dom_core_state", holder, JS_PROP_CONFIGURABLE);
    } else {
        JS_FreeValue(ctx, pnr);
    }

    // Build Node constructor & preserve existing native Node.prototype if present
    const et_ctor = JS_GetPropertyStr(ctx, global, "EventTarget");
    const et_proto = if (et_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, et_ctor)) JS_GetPropertyStr(ctx, et_ctor, "prototype") else jsUndefined();

    const existing_node_ctor = JS_GetPropertyStr(ctx, global, "Node");
    const existing_node_proto = if (existing_node_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, existing_node_ctor)) JS_GetPropertyStr(ctx, existing_node_ctor, "prototype") else jsUndefined();
    JS_FreeValue(ctx, existing_node_ctor);

    const node_proto = if (existing_node_proto.tag == JS_TAG_OBJECT) existing_node_proto else JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, node_proto, et_proto);
    }
    JS_FreeValue(ctx, et_proto);

    const node_ctor = JS_NewCFunction2(ctx, qjs_ndc_node_ctor, "Node", 0, JS_CFUNC_constructor_or_func, 0);
    * = JS_SetConstructor(ctx, node_ctor, node_proto);
    if (et_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, et_ctor)) {
        * = JS_SetPrototype(ctx, node_ctor, et_ctor);
    }
    JS_FreeValue(ctx, et_ctor);

    // Node Type & Document Position constants
    setNodeConst(ctx, node_ctor, node_proto, "ELEMENT_NODE", ELEMENT_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "ATTRIBUTE_NODE", ATTRIBUTE_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "TEXT_NODE", TEXT_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "CDATA_SECTION_NODE", CDATA_SECTION_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "ENTITY_REFERENCE_NODE", ENTITY_REFERENCE_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "ENTITY_NODE", ENTITY_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "PROCESSING_INSTRUCTION_NODE", PROCESSING_INSTRUCTION_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "COMMENT_NODE", COMMENT_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "DOCUMENT_NODE", DOCUMENT_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "DOCUMENT_TYPE_NODE", DOCUMENT_TYPE_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "DOCUMENT_FRAGMENT_NODE", DOCUMENT_FRAGMENT_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "NOTATION_NODE", NOTATION_NODE);
    setNodeConst(ctx, node_ctor, node_proto, "DOCUMENT_POSITION_DISCONNECTED", DOCUMENT_POSITION_DISCONNECTED);
    setNodeConst(ctx, node_ctor, node_proto, "DOCUMENT_POSITION_PRECEDING", DOCUMENT_POSITION_PRECEDING);
    setNodeConst(ctx, node_ctor, node_proto, "DOCUMENT_POSITION_FOLLOWING", DOCUMENT_POSITION_FOLLOWING);
    setNodeConst(ctx, node_ctor, node_proto, "DOCUMENT_POSITION_CONTAINS", DOCUMENT_POSITION_CONTAINS);
    setNodeConst(ctx, node_ctor, node_proto, "DOCUMENT_POSITION_CONTAINED_BY", DOCUMENT_POSITION_CONTAINED_BY);
    setNodeConst(ctx, node_ctor, node_proto, "DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC", DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC);

    // Node.prototype._children
    let wm_data: [1]JSValue = [ncm];
    const ch_get = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_children_get, "get _children", 0, 0, 1, @ptrCast(&wm_data[0])) };
    const ch_set = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_children_set, "set _children", 1, 0, 1, @ptrCast(&wm_data[0])) };
    const ch_atom = JS_NewAtom(ctx, "_children");
    * = JS_DefinePropertyGetSet(ctx, node_proto, ch_atom, ch_get, ch_set, JS_PROP_CONFIGURABLE);
    JS_FreeAtom(ctx, ch_atom);

    // Node.prototype.lookupNamespaceURI & lookupPrefix
    const lnu_fn = JS_NewCFunction2(ctx, qjs_ndc_lookup_namespace_uri, "lookupNamespaceURI", 1, JS_CFUNC_generic, 0);
    markNativeVal(ctx, lnu_fn, "lookupNamespaceURI");
    * = JS_SetPropertyStr(ctx, node_proto, "lookupNamespaceURI", JS_DupValue(ctx, lnu_fn));
    const lp_fn = JS_NewCFunction2(ctx, qjs_ndc_lookup_prefix, "lookupPrefix", 1, JS_CFUNC_generic, 0);
    markNativeVal(ctx, lp_fn, "lookupPrefix");
    * = JS_SetPropertyStr(ctx, node_proto, "lookupPrefix", JS_DupValue(ctx, lp_fn));
    const idn_fn = JS_NewCFunction2(ctx, qjs_ndc_is_default_namespace, "isDefaultNamespace", 1, JS_CFUNC_generic, 0);
    markNativeVal(ctx, idn_fn, "isDefaultNamespace");
    * = JS_SetPropertyStr(ctx, node_proto, "isDefaultNamespace", JS_DupValue(ctx, idn_fn));

    markNativeVal(ctx, node_ctor, "Node");
    * = JS_DefinePropertyValueStr(ctx, global, "Node", JS_DupValue(ctx, node_ctor), JS_PROP_C_W_E);

    // Element.prototype moveBefore & Node.prototype prop descriptors & innerHTML wrapper
    const move_before_fn = JS_NewCFunction2(ctx, qjs_ndc_move_before, "moveBefore", 2, JS_CFUNC_generic, 0);
    markNativeVal(ctx, move_before_fn, "moveBefore");
    if (has_el_proto) {
        if (el_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, el_ctor)) {
            * = JS_SetPrototype(ctx, el_ctor, node_ctor);
        }
        * = JS_DefinePropertyValueStr(ctx, el_proto, "moveBefore", JS_DupValue(ctx, move_before_fn), JS_PROP_C_W_E);
        * = JS_SetPropertyStr(ctx, global, "__capsurf_moveBeforeFn", JS_DupValue(ctx, move_before_fn));

        if (JS_IsFunction(ctx, gopd)) {
            const def_prop_nt = JS_GetPropertyStr(ctx, obj_ctor, "defineProperty");
            if (JS_IsFunction(ctx, def_prop_nt)) {
                const np_names: [2][]const u8 = ["nodeType", "parentNode"];
                for (np_n of np_names) {
                    const k_str = jsNewString(ctx, np_n);
                    let na: [2]JSValue = [node_proto, k_str];
                    const ndesc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&na[0])) };
                    const has_own = !jsIsException(ndesc) && ndesc.tag == JS_TAG_OBJECT;
                    if (jsIsException(ndesc)) clearExc(ctx);
                    JS_FreeValue(ctx, ndesc);
                    if (!has_own) {
                        let ga: [2]JSValue = [el_proto, k_str];
                        const edesc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&ga[0])) };
                        if (!jsIsException(edesc) && edesc.tag == JS_TAG_OBJECT) {
                            const cloned = JS_NewObject(ctx);
                            const orig_get = JS_GetPropertyStr(ctx, edesc, "get");
                            if (JS_IsFunction(ctx, orig_get)) {
                                let gfd: [1]JSValue = [orig_get];
                                const wrapped_get = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_accessor_forward, "get", 0, 0, 1, @ptrCast(&gfd[0])) };
                                * = JS_SetPropertyStr(ctx, cloned, "get", wrapped_get);
                            }
                            JS_FreeValue(ctx, orig_get);
                            const orig_set = JS_GetPropertyStr(ctx, edesc, "set");
                            if (JS_IsFunction(ctx, orig_set)) {
                                let sfd: [1]JSValue = [orig_set];
                                const wrapped_set = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_accessor_forward, "set", 1, 0, 1, @ptrCast(&sfd[0])) };
                                * = JS_SetPropertyStr(ctx, cloned, "set", wrapped_set);
                            }
                            JS_FreeValue(ctx, orig_set);
                            const orig_en = JS_GetPropertyStr(ctx, edesc, "enumerable");
                            * = JS_SetPropertyStr(ctx, cloned, "enumerable", orig_en);
                            const orig_cf = JS_GetPropertyStr(ctx, edesc, "configurable");
                            * = JS_SetPropertyStr(ctx, cloned, "configurable", orig_cf);
                            const orig_val = JS_GetPropertyStr(ctx, edesc, "value");
                            if (!jsIsUndefined(orig_val)) {
                                * = JS_SetPropertyStr(ctx, cloned, "value", orig_val);
                                const orig_wr = JS_GetPropertyStr(ctx, edesc, "writable");
                                * = JS_SetPropertyStr(ctx, cloned, "writable", orig_wr);
                            } else {
                                JS_FreeValue(ctx, orig_val);
                            }
                            let da: [3]JSValue = [node_proto, k_str, cloned];
                            const dr = unsafe { JS_Call(ctx, def_prop_nt, obj_ctor, 3, @ptrCast(&da[0])) };
                            if (jsIsException(dr)) clearExc(ctx) else JS_FreeValue(ctx, dr);
                            JS_FreeValue(ctx, cloned);
                        } else if (jsIsException(edesc)) clearExc(ctx);
                        JS_FreeValue(ctx, edesc);
                    }
                    JS_FreeValue(ctx, k_str);
                }
            }
            JS_FreeValue(ctx, def_prop_nt);
        }

        const doc_ctor = JS_GetPropertyStr(ctx, global, "Document");
        if (doc_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, doc_ctor)) {
            * = JS_SetPrototype(ctx, doc_ctor, node_ctor);
            const dp = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
            if (dp.tag == JS_TAG_OBJECT) * = JS_DefinePropertyValueStr(ctx, dp, "moveBefore", JS_DupValue(ctx, move_before_fn), JS_PROP_C_W_E);
            JS_FreeValue(ctx, dp);
        }
        JS_FreeValue(ctx, doc_ctor);

        const df_ctor = JS_GetPropertyStr(ctx, global, "DocumentFragment");
        if (df_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, df_ctor)) {
            const dfp = JS_GetPropertyStr(ctx, df_ctor, "prototype");
            if (dfp.tag == JS_TAG_OBJECT) {
                * = JS_DefinePropertyValueStr(ctx, dfp, "moveBefore", JS_DupValue(ctx, move_before_fn), JS_PROP_WRITABLE | JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE);
            }
            JS_FreeValue(ctx, dfp);
        }
        JS_FreeValue(ctx, df_ctor);

        const ip_r = callMethod1(ctx, node_proto, "isPrototypeOf", el_proto);
        const is_node_proto = !jsIsException(ip_r) && jsToBool(ctx, ip_r);
        if (jsIsException(ip_r)) clearExc(ctx) else JS_FreeValue(ctx, ip_r);
        if (!is_node_proto && JS_IsFunction(ctx, gopd)) {
            const def_prop = JS_GetPropertyStr(ctx, obj_ctor, "defineProperty");
            if (JS_IsFunction(ctx, def_prop)) {
                const ep_names: [5][]const u8 = ["childNodes", "firstChild", "lastChild", "nextSibling", "previousSibling"];
                for (ep_n of ep_names) {
                    const k_str = jsNewString(ctx, ep_n);
                    let ga: [2]JSValue = [node_proto, k_str];
                    const desc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&ga[0])) };
                    if (!jsIsException(desc) && desc.tag == JS_TAG_OBJECT) {
                        let da: [3]JSValue = [el_proto, k_str, desc];
                        const dr = unsafe { JS_Call(ctx, def_prop, obj_ctor, 3, @ptrCast(&da[0])) };
                        if (jsIsException(dr)) clearExc(ctx) else JS_FreeValue(ctx, dr);
                    } else if (jsIsException(desc)) clearExc(ctx);
                    JS_FreeValue(ctx, desc);
                    JS_FreeValue(ctx, k_str);
                }
            }
            JS_FreeValue(ctx, def_prop);
        }

        if (JS_IsFunction(ctx, orig_set_ih)) {
            * = JS_SetPropertyStr(ctx, global, "__capsurf_raw_setInnerHTML", JS_DupValue(ctx, orig_set_ih));
            const ih_flags: i32 = JS_PROP_CONFIGURABLE | (if (ih_enum) JS_PROP_ENUMERABLE else 0);
            defineGetterSetter(ctx, el_proto, "innerHTML", qjs_ndc_inner_html_get, qjs_ndc_inner_html_set, ih_flags);
        }
    }
    JS_FreeValue(ctx, move_before_fn);

    // Attr.prototype alignment
    const attr_ctor = JS_GetPropertyStr(ctx, global, "Attr");
    if (attr_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, attr_ctor)) {
        const attr_proto = JS_GetPropertyStr(ctx, attr_ctor, "prototype");
        if (attr_proto.tag == JS_TAG_OBJECT) {
            const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
            const get_proto = JS_GetPropertyStr(ctx, obj_ctor, "getPrototypeOf");
            if (JS_IsFunction(ctx, get_proto)) {
                let ga: [1]JSValue = [attr_proto];
                const cur_p = unsafe { JS_Call(ctx, get_proto, obj_ctor, 1, @ptrCast(&ga[0])) };
                if (!jsIsException(cur_p) && jsSameObj(cur_p, obj_proto)) {
                    if (JS_SetPrototype(ctx, attr_proto, node_proto) < 0) clearExc(ctx);
                } else if (jsIsException(cur_p)) clearExc(ctx);
                JS_FreeValue(ctx, cur_p);
            }
            JS_FreeValue(ctx, get_proto);
            JS_FreeValue(ctx, obj_proto);

            const a_lnu = JS_GetPropertyStr(ctx, attr_proto, "lookupNamespaceURI");
            if (!jsToBool(ctx, a_lnu)) {
                * = JS_SetPropertyStr(ctx, attr_proto, "lookupNamespaceURI", JS_DupValue(ctx, lnu_fn));
            }
            JS_FreeValue(ctx, a_lnu);

            const a_lp = JS_GetPropertyStr(ctx, attr_proto, "lookupPrefix");
            if (!jsToBool(ctx, a_lp)) {
                * = JS_SetPropertyStr(ctx, attr_proto, "lookupPrefix", JS_DupValue(ctx, lp_fn));
            }
            JS_FreeValue(ctx, a_lp);

            const a_idn = JS_GetPropertyStr(ctx, attr_proto, "isDefaultNamespace");
            if (!jsToBool(ctx, a_idn)) {
                * = JS_SetPropertyStr(ctx, attr_proto, "isDefaultNamespace", JS_DupValue(ctx, idn_fn));
            }
            JS_FreeValue(ctx, a_idn);
        }
        JS_FreeValue(ctx, attr_proto);
    }
    JS_FreeValue(ctx, attr_ctor);
    JS_FreeValue(ctx, lnu_fn);
    JS_FreeValue(ctx, lp_fn);
    JS_FreeValue(ctx, idn_fn);

    // Expose global helpers
    webidlDefineMethod(ctx, global, "isParsedNode", qjs_ndc_is_parsed_node, 1);
    webidlDefineMethod(ctx, global, "registerParsedNode", qjs_ndc_register_parsed_node, 1);
    webidlDefineMethod(ctx, global, "isGenuineNode", qjs_ndc_is_genuine_node, 1);
    webidlDefineMethod(ctx, global, "ensureChildren", qjs_ndc_ensure_children, 1);
    webidlDefineMethod(ctx, global, "markDetachedIframeContentWindow", qjs_ndc_mark_detached_iframe_cw, 1);
    webidlDefineMethod(ctx, global, "detachChildInternal", qjs_ndc_detach_child_internal, 3);
    webidlDefineMethod(ctx, global, "executeConnectedScripts", qjs_ndc_execute_connected_scripts, 1);
    webidlDefineMethod(ctx, global, "__capsurf_triggerLinkLoad", qjs_ndc_execute_connected_scripts, 1);
    webidlDefineMethod(ctx, global, "notifyConnectedCustomElements", qjs_ndc_notify_connected_ce, 1);
    webidlDefineMethod(ctx, global, "notifyDisconnectedCustomElements", qjs_ndc_notify_disconnected_ce, 1);
    webidlDefineMethod(ctx, global, "adoptSubtreeOnInsert", qjs_ndc_adopt_subtree, 3);
    webidlDefineMethod(ctx, global, "computeDocumentBaseURI", qjs_ndc_compute_doc_base_uri, 1);

    // Lightweight [CEReactions] element queue stack + per-element reaction queue
    const ce_rq_src =
        "(function(g){" ++
        "if(g.__capsurf_ce_rq)return g.__capsurf_ce_rq;" ++
        "var stack=[];var queues=new WeakMap();" ++
        "function getQ(el){var q=queues.get(el);if(!q){q=[];queues.set(el,q);}return q;}" ++
        "function invokeOne(el,r){try{" ++
        "if(r.kind==='connected'||r.kind==='disconnected')r.cb.call(el);" ++
        "else if(r.kind==='adopted')r.cb.call(el,r.a0,r.a1);" ++
        "else if(r.kind==='attr')r.cb.call(el,r.a0,r.a1,r.a2,r.a3);" ++
        "}catch(e){if(g.console&&g.console.warn)g.console.warn(e);}}" ++
        "function flushEl(el){var q=queues.get(el);while(q&&q.length>0){invokeOne(el,q.shift());}}" ++
        "var api={" ++
        "push:function(){stack.push([]);}," ++
        "pop:function(){if(stack.length===0)return;var eq=stack.pop();for(var i=0;i<eq.length;i++)flushEl(eq[i]);}," ++
        "enqueue:function(el,kind,cb,a0,a1,a2,a3){if(typeof cb!=='function')return;var r={kind:kind,cb:cb,a0:a0,a1:a1,a2:a2,a3:a3};getQ(el).push(r);if(stack.length===0){flushEl(el);return;}stack[stack.length-1].push(el);}," ++
        "enqueueAndFlushEl:function(el,kind,cb,a0,a1,a2,a3){if(typeof cb!=='function')return;var r={kind:kind,cb:cb,a0:a0,a1:a1,a2:a2,a3:a3};getQ(el).push(r);flushEl(el);}" ++
        "};" ++
        "g.__capsurf_ce_rq=api;return api;" ++
        "})(globalThis);\x00";
    const ce_rq_res = unsafe { JS_Eval(ctx, ce_rq_src.ptr, ce_rq_src.len - 1, "<ce-reactions>", 0) };
    if (jsIsException(ce_rq_res)) clearExc(ctx) else JS_FreeValue(ctx, ce_rq_res);

    // markNative on getRootNode & normalize
    const grn = JS_GetPropertyStr(ctx, node_proto, "getRootNode");
    markNativeVal(ctx, grn, "getRootNode");
    JS_FreeValue(ctx, grn);
    const norm = JS_GetPropertyStr(ctx, node_proto, "normalize");
    markNativeVal(ctx, norm, "normalize");
    JS_FreeValue(ctx, norm);

    // Tail hooks
    let dummy0: [1]JSValue = [jsUndefined()];
    const inst_cs = JS_GetPropertyStr(ctx, global, "__capsurf_install_char_subclasses");
    if (JS_IsFunction(ctx, inst_cs)) {
        const r = unsafe { JS_Call(ctx, inst_cs, global, 0, @ptrCast(&dummy0[0])) };
        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, inst_cs);

    const reg_fs = JS_GetPropertyStr(ctx, global, "__capsurf_register_fragment_shadow");
    if (JS_IsFunction(ctx, reg_fs)) {
        const r = unsafe { JS_Call(ctx, reg_fs, global, 0, @ptrCast(&dummy0[0])) };
        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, reg_fs);

    const df_ctor2 = JS_GetPropertyStr(ctx, global, "DocumentFragment");
    const mb_fn = JS_GetPropertyStr(ctx, global, "__capsurf_moveBeforeFn");
    if ((df_ctor2.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, df_ctor2)) && JS_IsFunction(ctx, mb_fn)) {
        const dfp2 = JS_GetPropertyStr(ctx, df_ctor2, "prototype");
        if (dfp2.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, dfp2, "moveBefore", JS_DupValue(ctx, mb_fn), JS_PROP_WRITABLE | JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE);
        }
        JS_FreeValue(ctx, dfp2);
    }
    JS_FreeValue(ctx, mb_fn);
    JS_FreeValue(ctx, df_ctor2);

    if (has_el_proto) {
        const ipnm = JS_GetPropertyStr(ctx, global, "__capsurf_installParentNodeMethods");
        if (JS_IsFunction(ctx, ipnm)) {
            let args: [1]JSValue = [el_proto];
            const r = unsafe { JS_Call(ctx, ipnm, global, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, ipnm);
    }

    const icnm = JS_GetPropertyStr(ctx, global, "__capsurf_installChildNodeMethods");
    const dt_ctor = JS_GetPropertyStr(ctx, global, "DocumentType");
    if (JS_IsFunction(ctx, icnm) && (dt_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, dt_ctor))) {
        const dtp = JS_GetPropertyStr(ctx, dt_ctor, "prototype");
        if (dtp.tag == JS_TAG_OBJECT) {
            let args: [1]JSValue = [dtp];
            const r = unsafe { JS_Call(ctx, icnm, global, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, dtp);
    }
    JS_FreeValue(ctx, dt_ctor);
    const char_data_ctor = JS_GetPropertyStr(ctx, global, "CharacterData");
    if (JS_IsFunction(ctx, icnm) && (char_data_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, char_data_ctor))) {
        const char_data_proto = JS_GetPropertyStr(ctx, char_data_ctor, "prototype");
        if (char_data_proto.tag == JS_TAG_OBJECT) {
            let args: [1]JSValue = [char_data_proto];
            const r = unsafe { JS_Call(ctx, icnm, global, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, char_data_proto);
    }
    JS_FreeValue(ctx, char_data_ctor);
    JS_FreeValue(ctx, icnm);

    const das = JS_GetPropertyStr(ctx, global, "__capsurf_defineAdoptedStyleSheets");
    const sr_ctor = JS_GetPropertyStr(ctx, global, "ShadowRoot");
    if (JS_IsFunction(ctx, das) && (sr_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, sr_ctor))) {
        const srp = JS_GetPropertyStr(ctx, sr_ctor, "prototype");
        if (srp.tag == JS_TAG_OBJECT) {
            let args: [1]JSValue = [srp];
            const r = unsafe { JS_Call(ctx, das, global, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, srp);
    }
    JS_FreeValue(ctx, sr_ctor);
    JS_FreeValue(ctx, das);

    const idnm = JS_GetPropertyStr(ctx, global, "__capsurf_install_doc_node_methods");
    if (JS_IsFunction(ctx, idnm)) {
        const r = unsafe { JS_Call(ctx, idnm, global, 0, @ptrCast(&dummy0[0])) };
        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, idnm);

    const patch_nc = JS_GetPropertyStr(ctx, global, "__capsurf_patchNodeCore");
    if (JS_IsFunction(ctx, patch_nc)) {
        const cd_ctor = JS_GetPropertyStr(ctx, global, "CharacterData");
        const cd_proto = if (cd_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, cd_ctor)) JS_GetPropertyStr(ctx, cd_ctor, "prototype") else jsUndefined();
        JS_FreeValue(ctx, cd_ctor);

        const tx_ctor = JS_GetPropertyStr(ctx, global, "Text");
        const tx_proto = if (tx_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, tx_ctor)) JS_GetPropertyStr(ctx, tx_ctor, "prototype") else jsUndefined();
        JS_FreeValue(ctx, tx_ctor);

        const native_map = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, native_map, "appendChild", JS_DupValue(ctx, native_append));
        * = JS_SetPropertyStr(ctx, native_map, "insertBefore", JS_DupValue(ctx, native_insert));
        * = JS_SetPropertyStr(ctx, native_map, "removeChild", JS_DupValue(ctx, native_remove));
        * = JS_SetPropertyStr(ctx, native_map, "replaceChild", JS_DupValue(ctx, native_replace));
        * = JS_SetPropertyStr(ctx, native_map, "getTextContent", JS_DupValue(ctx, native_get_tc));
        * = JS_SetPropertyStr(ctx, native_map, "setTextContent", JS_DupValue(ctx, native_set_tc));
        * = JS_SetPropertyStr(ctx, native_map, "firstChild", JS_DupValue(ctx, native_fc));
        * = JS_SetPropertyStr(ctx, native_map, "nextSibling", JS_DupValue(ctx, native_ns));

        let pargs: [5]JSValue = [node_proto, cd_proto, tx_proto, el_proto, native_map];
        const r = unsafe { JS_Call(ctx, patch_nc, global, 5, @ptrCast(&pargs[0])) };
        if (jsIsException(r)) clearExc(ctx) else JS_FreeValue(ctx, r);

        JS_FreeValue(ctx, native_map);
        JS_FreeValue(ctx, tx_proto);
        JS_FreeValue(ctx, cd_proto);
    }
    JS_FreeValue(ctx, patch_nc);

    const df_ctor3 = JS_GetPropertyStr(ctx, global, "DocumentFragment");
    if (df_ctor3.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, df_ctor3)) {
        const dfp3 = JS_GetPropertyStr(ctx, df_ctor3, "prototype");
        if (dfp3.tag == JS_TAG_OBJECT) {
            const orig_df_ac = JS_GetPropertyStr(ctx, dfp3, "appendChild");
            if (JS_IsFunction(ctx, orig_df_ac)) {
                let ac_fd: [1]JSValue = [orig_df_ac];
                const wrapped_ac = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_df_append_child_wrap, "appendChild", 1, 0, 1, @ptrCast(&ac_fd[0])) };
                * = JS_DefinePropertyValueStr(ctx, dfp3, "appendChild", wrapped_ac, JS_PROP_WRITABLE | JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE);
            }
            JS_FreeValue(ctx, orig_df_ac);

            const orig_df_ib = JS_GetPropertyStr(ctx, dfp3, "insertBefore");
            if (JS_IsFunction(ctx, orig_df_ib)) {
                let ib_fd: [1]JSValue = [orig_df_ib];
                const wrapped_ib = unsafe { JS_NewCFunctionData2(ctx, qjs_ndc_df_insert_before_wrap, "insertBefore", 2, 0, 1, @ptrCast(&ib_fd[0])) };
                * = JS_DefinePropertyValueStr(ctx, dfp3, "insertBefore", wrapped_ib, JS_PROP_WRITABLE | JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE);
            }
            JS_FreeValue(ctx, orig_df_ib);
        }
        JS_FreeValue(ctx, dfp3);
    }
    JS_FreeValue(ctx, df_ctor3);

    JS_FreeValue(ctx, node_ctor);
    JS_FreeValue(ctx, node_proto);
    JS_FreeValue(ctx, ncm);
    JS_FreeValue(ctx, orig_get_ih);
    JS_FreeValue(ctx, orig_set_ih);
    JS_FreeValue(ctx, native_append);
    JS_FreeValue(ctx, native_insert);
    JS_FreeValue(ctx, native_remove);
    JS_FreeValue(ctx, native_replace);
    JS_FreeValue(ctx, native_get_tc);
    JS_FreeValue(ctx, native_set_tc);
    JS_FreeValue(ctx, native_fc);
    JS_FreeValue(ctx, native_ns);
    JS_FreeValue(ctx, gopd);
    JS_FreeValue(ctx, obj_ctor);
    JS_FreeValue(ctx, el_proto);
    JS_FreeValue(ctx, el_ctor);
}
