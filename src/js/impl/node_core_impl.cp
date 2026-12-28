// src/js/impl/node_core_impl.cp
// Native CP implementation for Node, CharacterData, Text, Comment, DocumentFragment,
// ShadowRoot, MutationObserver, and MutationRecord.

import { OwnedBytes, ManagedVec } from "cap:col";
import { webidlBindReceiverRealmProto } from "./realm_proto_impl.cp";
import { ecSetRawAttrNoNonce } from "./element_core_impl.cp";
import { registerScopedRegistryDoc } from "./html_element_impl.cp";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSPropertyDescriptor,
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
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_ValueToAtom,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToCStringLenUTF16,
    JS_FreeCStringUTF16,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_GetException,
    JS_Throw,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsToBool,
    jsNewString,
    jsNewStringUTF16,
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

@c {
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_GetPrototype(ctx: *JSContext, val: JSValue): JSValue;
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
}

const ELEMENT_NODE: i32 = 1;
const ATTRIBUTE_NODE: i32 = 2;
const TEXT_NODE: i32 = 3;
const CDATA_SECTION_NODE: i32 = 4;
const PROCESSING_INSTRUCTION_NODE: i32 = 7;
const COMMENT_NODE: i32 = 8;
const DOCUMENT_NODE: i32 = 9;
const DOCUMENT_TYPE_NODE: i32 = 10;
const DOCUMENT_FRAGMENT_NODE: i32 = 11;

const DOCUMENT_POSITION_DISCONNECTED: i32 = 1;
const DOCUMENT_POSITION_PRECEDING: i32 = 2;
const DOCUMENT_POSITION_FOLLOWING: i32 = 4;
const DOCUMENT_POSITION_CONTAINS: i32 = 8;
const DOCUMENT_POSITION_CONTAINED_BY: i32 = 16;
const DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC: i32 = 32;

let g_node_core_state_class_id: u32 = 0;
let g_mutation_record_class_id: u32 = 0;
let g_mutation_observer_class_id: u32 = 0;
@tls let g_suppress_range_insert_depth: i32 = 0;

struct MutationTargetSub {
    target: JSValue;
    options: JSValue;
}

struct MutationRecordData {
    mut_type: JSValue;
    target: JSValue;
    added_nodes: JSValue;
    removed_nodes: JSValue;
    previous_sibling: JSValue;
    next_sibling: JSValue;
    attribute_name: JSValue;
    attribute_namespace: JSValue;
    old_value: JSValue;
}

struct MutationObserverData {
    callback: JSValue;
    records: ManagedVec<JSValue>;
    targets: ManagedVec<MutationTargetSub>;
    transient_targets: ManagedVec<MutationTargetSub>;
}

struct NodeCoreState {
    children_wm: JSValue;
    suppressed_wm: JSValue;
    root_order_wm: JSValue;
    wm_get: JSValue;
    wm_set: JSValue;
    wm_has: JSValue;
    wm_delete: JSValue;
    parsed_ws: JSValue;
    ws_has: JSValue;
    native_el_append_child: JSValue;
    native_el_insert_before: JSValue;
    native_el_remove_child: JSValue;
    native_el_replace_child: JSValue;
    native_el_get_text_content: JSValue;
    native_el_set_text_content: JSValue;
    native_el_first_child: JSValue;
    native_el_next_sibling: JSValue;
    native_el_parent_node: JSValue;
    native_el_parent_node_set: JSValue;
    active_observers: ManagedVec<JSValue>;
    mutation_scheduled: bool;
    root_order_seq: i32;
    clone_depth: i32;
}

// ============================================================================
// GC Finalizers & Mark Hooks
// ============================================================================

@c fn qjs_node_core_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_node_core_state_class_id)) {
        let s = unsafe { @as(*NodeCoreState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.children_wm);
        JS_FreeValueRT(rt, s.suppressed_wm);
        JS_FreeValueRT(rt, s.root_order_wm);
        JS_FreeValueRT(rt, s.wm_get);
        JS_FreeValueRT(rt, s.wm_set);
        JS_FreeValueRT(rt, s.wm_has);
        JS_FreeValueRT(rt, s.wm_delete);
        JS_FreeValueRT(rt, s.parsed_ws);
        JS_FreeValueRT(rt, s.ws_has);
        JS_FreeValueRT(rt, s.native_el_append_child);
        JS_FreeValueRT(rt, s.native_el_insert_before);
        JS_FreeValueRT(rt, s.native_el_remove_child);
        JS_FreeValueRT(rt, s.native_el_replace_child);
        JS_FreeValueRT(rt, s.native_el_get_text_content);
        JS_FreeValueRT(rt, s.native_el_set_text_content);
        JS_FreeValueRT(rt, s.native_el_first_child);
        JS_FreeValueRT(rt, s.native_el_next_sibling);
        JS_FreeValueRT(rt, s.native_el_parent_node);
        JS_FreeValueRT(rt, s.native_el_parent_node_set);
        for (obs of s.active_observers.items) {
            JS_FreeValueRT(rt, obs);
        }
        s.active_observers.deinit();
        // QuickJS opaque NodeCoreState is heap-allocated and released in GC finalizer
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

@c fn qjs_node_core_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_node_core_state_class_id)) {
        const s = unsafe { @as(*NodeCoreState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.children_wm, mark_func);
        JS_MarkValue(rt, s.suppressed_wm, mark_func);
        JS_MarkValue(rt, s.root_order_wm, mark_func);
        JS_MarkValue(rt, s.wm_get, mark_func);
        JS_MarkValue(rt, s.wm_set, mark_func);
        JS_MarkValue(rt, s.wm_has, mark_func);
        JS_MarkValue(rt, s.wm_delete, mark_func);
        JS_MarkValue(rt, s.parsed_ws, mark_func);
        JS_MarkValue(rt, s.ws_has, mark_func);
        JS_MarkValue(rt, s.native_el_append_child, mark_func);
        JS_MarkValue(rt, s.native_el_insert_before, mark_func);
        JS_MarkValue(rt, s.native_el_remove_child, mark_func);
        JS_MarkValue(rt, s.native_el_replace_child, mark_func);
        JS_MarkValue(rt, s.native_el_get_text_content, mark_func);
        JS_MarkValue(rt, s.native_el_set_text_content, mark_func);
        JS_MarkValue(rt, s.native_el_first_child, mark_func);
        JS_MarkValue(rt, s.native_el_next_sibling, mark_func);
        JS_MarkValue(rt, s.native_el_parent_node, mark_func);
        JS_MarkValue(rt, s.native_el_parent_node_set, mark_func);
        for (obs of s.active_observers.items) {
            JS_MarkValue(rt, obs, mark_func);
        }
    }
}

@c fn qjs_mutation_record_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_mutation_record_class_id)) {
        let r = unsafe { @as(*MutationRecordData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, r.mut_type);
        JS_FreeValueRT(rt, r.target);
        JS_FreeValueRT(rt, r.added_nodes);
        JS_FreeValueRT(rt, r.removed_nodes);
        JS_FreeValueRT(rt, r.previous_sibling);
        JS_FreeValueRT(rt, r.next_sibling);
        JS_FreeValueRT(rt, r.attribute_name);
        JS_FreeValueRT(rt, r.attribute_namespace);
        JS_FreeValueRT(rt, r.old_value);
        // QuickJS opaque MutationRecordData is heap-allocated and released in GC finalizer
        unsafe { std.heap.c_allocator.destroy(r); }
    }
}

@c fn qjs_mutation_record_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_mutation_record_class_id)) {
        const r = unsafe { @as(*MutationRecordData, @ptrCast(ptr)) };
        JS_MarkValue(rt, r.mut_type, mark_func);
        JS_MarkValue(rt, r.target, mark_func);
        JS_MarkValue(rt, r.added_nodes, mark_func);
        JS_MarkValue(rt, r.removed_nodes, mark_func);
        JS_MarkValue(rt, r.previous_sibling, mark_func);
        JS_MarkValue(rt, r.next_sibling, mark_func);
        JS_MarkValue(rt, r.attribute_name, mark_func);
        JS_MarkValue(rt, r.attribute_namespace, mark_func);
        JS_MarkValue(rt, r.old_value, mark_func);
    }
}

@c fn qjs_mutation_observer_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_mutation_observer_class_id)) {
        let mo = unsafe { @as(*MutationObserverData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, mo.callback);
        for (rec of mo.records.items) {
            JS_FreeValueRT(rt, rec);
        }
        mo.records.deinit();
        for (sub of mo.targets.items) {
            JS_FreeValueRT(rt, sub.target);
            JS_FreeValueRT(rt, sub.options);
        }
        mo.targets.deinit();
        for (tsub of mo.transient_targets.items) {
            JS_FreeValueRT(rt, tsub.target);
            JS_FreeValueRT(rt, tsub.options);
        }
        mo.transient_targets.deinit();
        // QuickJS opaque MutationObserverData is heap-allocated and released in GC finalizer
        unsafe { std.heap.c_allocator.destroy(mo); }
    }
}

@c fn qjs_mutation_observer_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_mutation_observer_class_id)) {
        const mo = unsafe { @as(*MutationObserverData, @ptrCast(ptr)) };
        JS_MarkValue(rt, mo.callback, mark_func);
        for (rec of mo.records.items) {
            JS_MarkValue(rt, rec, mark_func);
        }
        for (sub of mo.targets.items) {
            JS_MarkValue(rt, sub.target, mark_func);
            JS_MarkValue(rt, sub.options, mark_func);
        }
        for (tsub of mo.transient_targets.items) {
            JS_MarkValue(rt, tsub.target, mark_func);
            JS_MarkValue(rt, tsub.options, mark_func);
        }
    }
}

fn registerCoreClass(
    rt: *JSRuntime,
    cid_ptr: *u32,
    name: [*:0]const u8,
    finalizer: (@c fn(*JSRuntime, JSValue))?,
    gc_mark: (@c fn(*JSRuntime, JSValue, (@c fn(*JSRuntime, *JSGCObjectHeader))?))?,
) {
    if (cid_ptr.* == 0) {
        * = JS_NewClassID(rt, cid_ptr);
    }
    const def = JSClassDef{
        class_name: name,
        finalizer: finalizer,
        gc_mark: gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, cid_ptr.*, &def);
}

// ============================================================================
// Core State & Utility Helpers
// ============================================================================

fn getNodeCoreState(ctx: *JSContext): (*NodeCoreState)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const holder = JS_GetPropertyStr(ctx, global, "__capsurf_node_core_state");
    defer JS_FreeValue(ctx, holder);
    if (holder.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(holder, g_node_core_state_class_id)) {
        return unsafe { @as(*NodeCoreState, @ptrCast(ptr)) };
    }
    return null;
}

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn jsSameObject(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    if (a.tag == JS_TAG_OBJECT) {
        return unsafe { a.u.uint64 == b.u.uint64 && a.tag == b.tag };
    }
    if (a.tag == JS_TAG_NULL || a.tag == JS_TAG_UNDEFINED) return true;
    return false;
}

fn jsValToAllocSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): OwnedBytes? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return OwnedBytes.fromSlice(alloc, s) catch null;
}

fn jsStringOrEmpty(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): OwnedBytes {
    if (jsIsNull(val) || jsIsUndefined(val)) return OwnedBytes.init(alloc);
    if (s_ob := jsValToAllocSlice(ctx, val, alloc)) {
        return move s_ob;
    }
    clearPendingException(ctx);
    return OwnedBytes.init(alloc);
}

fn asciiLowerAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    let out = OwnedBytes.fromSlice(alloc, s) catch return null;
    let ms = out.asMutSlice();
    let i: usize = 0;
    while (i < ms.len) : (i += 1) {
        ms[i] = std.ascii.toLower(ms[i]);
    }
    return out.toOwnedSlice() catch null;
}

fn throwDomErrorWithCode(ctx: *JSContext, msg: []const u8, dom_name: []const u8, code: i32): JSValue {
    const res = webidlThrowDOMException(ctx, msg, dom_name);
    if (code > 0) {
        const exc = JS_GetException(ctx);
        if (exc.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, exc, "code", jsInt(code), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        return JS_Throw(ctx, exc);
    }
    return res;
}

fn callMethod0(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, fn_val, obj, 0, @ptrCast(&dummy[0])) };
}

fn callMethod1(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_val, obj, 1, @ptrCast(&args[0])) };
}

fn callMethod2(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_val, obj, 2, @ptrCast(&args[0])) };
}

fn callMethod3(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [3]JSValue = [a0, a1, a2];
    return unsafe { JS_Call(ctx, fn_val, obj, 3, @ptrCast(&args[0])) };
}

fn callGlobal0(ctx: *JSContext, name: [*:0]const u8) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    let dummy: [1]JSValue = [jsUndefined()];
    const res = unsafe { JS_Call(ctx, fn_val, global, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(res)) clearPendingException(ctx);
    JS_FreeValue(ctx, res);
}

fn callGlobal1(ctx: *JSContext, name: [*:0]const u8, a0: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    let args: [1]JSValue = [a0];
    const res = unsafe { JS_Call(ctx, fn_val, global, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) clearPendingException(ctx);
    JS_FreeValue(ctx, res);
}

fn callGlobal2(ctx: *JSContext, name: [*:0]const u8, a0: JSValue, a1: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    let args: [2]JSValue = [a0, a1];
    const res = unsafe { JS_Call(ctx, fn_val, global, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) clearPendingException(ctx);
    JS_FreeValue(ctx, res);
}

fn callGlobal3(ctx: *JSContext, name: [*:0]const u8, a0: JSValue, a1: JSValue, a2: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    let args: [3]JSValue = [a0, a1, a2];
    const res = unsafe { JS_Call(ctx, fn_val, global, 3, @ptrCast(&args[0])) };
    if (jsIsException(res)) clearPendingException(ctx);
    JS_FreeValue(ctx, res);
}

fn callGlobal4(ctx: *JSContext, name: [*:0]const u8, a0: JSValue, a1: JSValue, a2: JSValue, a3: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    let args: [4]JSValue = [a0, a1, a2, a3];
    const res = unsafe { JS_Call(ctx, fn_val, global, 4, @ptrCast(&args[0])) };
    if (jsIsException(res)) clearPendingException(ctx);
    JS_FreeValue(ctx, res);
}

fn bumpGlobalEpoch(ctx: *JSContext, name: [*:0]const u8) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const cur = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, cur);
    let n: i32 = 0;
    if (cur.tag == JS_TAG_INT || cur.tag == JS_TAG_FLOAT64) {
        * = JS_ToInt32(ctx, &n, cur);
    }
    * = JS_SetPropertyStr(ctx, global, name, jsInt(n +% 1));
}

fn getGlobalInt(ctx: *JSContext, name: [*:0]const u8): i32 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const cur = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, cur);
    let n: i32 = 0;
    if (cur.tag == JS_TAG_INT || cur.tag == JS_TAG_FLOAT64) {
        * = JS_ToInt32(ctx, &n, cur);
    }
    return n;
}

fn setGlobalInt(ctx: *JSContext, name: [*:0]const u8, val: i32) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    * = JS_SetPropertyStr(ctx, global, name, jsInt(val));
}

fn getNodeType(ctx: *JSContext, node: JSValue): i32 {
    if (node.tag != JS_TAG_OBJECT) return 0;
    if (unsafe { node.u.uint64 == 0 }) return 0;
    const nt = JS_GetPropertyStr(ctx, node, "nodeType");
    defer JS_FreeValue(ctx, nt);
    if (nt.tag == JS_TAG_INT || nt.tag == JS_TAG_FLOAT64) {
        let v: i32 = 0;
        if (JS_ToInt32(ctx, &v, nt) == 0) return v;
    }
    return 0;
}

fn getNodeId(ctx: *JSContext, node: JSValue): i32 {
    if (node.tag != JS_TAG_OBJECT) return 0;
    const nid = JS_GetPropertyStr(ctx, node, "_nid");
    defer JS_FreeValue(ctx, nid);
    if (nid.tag == JS_TAG_INT || nid.tag == JS_TAG_FLOAT64) {
        let v: i32 = 0;
        if (JS_ToInt32(ctx, &v, nid) == 0) return v;
    }
    return 0;
}

fn getArrayLength(ctx: *JSContext, arr: JSValue): i32 {
    if (arr.tag != JS_TAG_OBJECT) return 0;
    const len_val = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, len_val);
    let len: i32 = 0;
    if (len_val.tag == JS_TAG_INT || len_val.tag == JS_TAG_FLOAT64) {
        * = JS_ToInt32(ctx, &len, len_val);
    }
    return if (len < 0) 0 else len;
}

fn arrayPush(ctx: *JSContext, arr: JSValue, item: JSValue) {
    const len = getArrayLength(ctx, arr);
    * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(len)), JS_DupValue(ctx, item));
}

fn arrayIndexOf(ctx: *JSContext, arr: JSValue, item: JSValue): i32 {
    const len = getArrayLength(ctx, arr);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(i)));
        const eq = jsSameObject(el, item);
        JS_FreeValue(ctx, el);
        if (eq) return i;
    }
    return -1;
}

fn arrayRemoveAt(ctx: *JSContext, arr: JSValue, idx: i32) {
    const len = getArrayLength(ctx, arr);
    if (idx < 0 || idx >= len) return;
    let i: i32 = idx;
    while (i + 1 < len) : (i += 1) {
        const next_el = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(i + 1)));
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), next_el);
    }
    * = JS_SetPropertyStr(ctx, arr, "length", jsInt(len - 1));
}

fn arrayInsertAt(ctx: *JSContext, arr: JSValue, idx: i32, item: JSValue) {
    const len = getArrayLength(ctx, arr);
    const pos = if (idx < 0) 0 else if (idx > len) len else idx;
    let i: i32 = len;
    while (i > pos) : (i -= 1) {
        const prev_el = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(i - 1)));
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), prev_el);
    }
    * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(pos)), JS_DupValue(ctx, item));
}

fn wmGet(ctx: *JSContext, s: *NodeCoreState, wm: JSValue, key: JSValue): JSValue {
    if (wm.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, s.wm_get)) return jsUndefined();
    let args: [1]JSValue = [key];
    return unsafe { JS_Call(ctx, s.wm_get, wm, 1, @ptrCast(&args[0])) };
}

fn wmSet(ctx: *JSContext, s: *NodeCoreState, wm: JSValue, key: JSValue, val: JSValue) {
    if (wm.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, s.wm_set)) return;
    let args: [2]JSValue = [key, val];
    const r = unsafe { JS_Call(ctx, s.wm_set, wm, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) clearPendingException(ctx);
    JS_FreeValue(ctx, r);
}

fn wmHas(ctx: *JSContext, s: *NodeCoreState, wm: JSValue, key: JSValue): bool {
    if (wm.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, s.wm_has)) return false;
    let args: [1]JSValue = [key];
    const r = unsafe { JS_Call(ctx, s.wm_has, wm, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        clearPendingException(ctx);
        JS_FreeValue(ctx, r);
        return false;
    }
    const b = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    return b;
}

fn wmDelete(ctx: *JSContext, s: *NodeCoreState, wm: JSValue, key: JSValue) {
    if (wm.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, s.wm_delete)) return;
    let args: [1]JSValue = [key];
    const r = unsafe { JS_Call(ctx, s.wm_delete, wm, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) clearPendingException(ctx);
    JS_FreeValue(ctx, r);
}

fn isParsedNode(ctx: *JSContext, node: JSValue): bool {
    if (node.tag != JS_TAG_OBJECT) return false;
    if (s := getNodeCoreState(ctx)) {
        if (s.parsed_ws.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, s.ws_has)) {
            let args: [1]JSValue = [node];
            const r = unsafe { JS_Call(ctx, s.ws_has, s.parsed_ws, 1, @ptrCast(&args[0])) };
            if (!jsIsException(r)) {
                const b = jsToBool(ctx, r);
                JS_FreeValue(ctx, r);
                if (b) return true;
            } else {
                clearPendingException(ctx);
                JS_FreeValue(ctx, r);
            }
        }
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, "isParsedNode");
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        let args: [1]JSValue = [node];
        const r = unsafe { JS_Call(ctx, fn_val, global, 1, @ptrCast(&args[0])) };
        if (!jsIsException(r)) {
            const b = jsToBool(ctx, r);
            JS_FreeValue(ctx, r);
            return b;
        }
        clearPendingException(ctx);
        JS_FreeValue(ctx, r);
    }
    return false;
}

fn isGenuineNode(ctx: *JSContext, obj: JSValue): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const node_ctor = JS_GetPropertyStr(ctx, global, "Node");
    defer JS_FreeValue(ctx, node_ctor);
    if (JS_IsFunction(ctx, node_ctor)) {
        const proto = JS_GetPropertyStr(ctx, node_ctor, "prototype");
        defer JS_FreeValue(ctx, proto);
        if (proto.tag == JS_TAG_OBJECT) {
            const is_p = callMethod1(ctx, proto, "isPrototypeOf", obj);
            const b = jsToBool(ctx, is_p);
            JS_FreeValue(ctx, is_p);
            if (b) return true;

            const fp_map = JS_GetPropertyStr(ctx, global, "__capsurf_frameProtoToTop");
            if (fp_map.tag == JS_TAG_OBJECT) {
                const obj_proto = JS_GetPrototype(ctx, obj);
                if (obj_proto.tag == JS_TAG_OBJECT) {
                    const top_proto = callMethod1(ctx, fp_map, "get", obj_proto);
                    if (top_proto.tag == JS_TAG_OBJECT) {
                        let is_node_proto = jsSameObject(top_proto, proto);
                        if (!is_node_proto) {
                            const is_p2 = callMethod1(ctx, proto, "isPrototypeOf", top_proto);
                            is_node_proto = jsToBool(ctx, is_p2);
                            JS_FreeValue(ctx, is_p2);
                        }
                        JS_FreeValue(ctx, top_proto);
                        JS_FreeValue(ctx, obj_proto);
                        JS_FreeValue(ctx, fp_map);
                        if (is_node_proto) return true;
                    } else {
                        JS_FreeValue(ctx, top_proto);
                        JS_FreeValue(ctx, obj_proto);
                        JS_FreeValue(ctx, fp_map);
                    }
                } else {
                    JS_FreeValue(ctx, obj_proto);
                    JS_FreeValue(ctx, fp_map);
                }
            } else {
                JS_FreeValue(ctx, fp_map);
            }
        }
    }
    if (isParsedNode(ctx, obj)) return true;
    const nid = getNodeId(ctx, obj);
    const nt = getNodeType(ctx, obj);
    return nid > 0 && nt > 0;
}

fn isSameTarget(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (jsSameObject(a, b)) return true;
    if (a.tag != JS_TAG_OBJECT || b.tag != JS_TAG_OBJECT) return false;
    const nt_a = getNodeType(ctx, a);
    const nt_b = getNodeType(ctx, b);
    if (nt_a == 9 || nt_b == 9) return false;
    const nid_a = getNodeId(ctx, a);
    const nid_b = getNodeId(ctx, b);
    if (nid_a > 0 && nid_b > 0 && nid_a == nid_b) {
        const doc_a = JS_GetPropertyStr(ctx, a, "ownerDocument");
        const doc_b = JS_GetPropertyStr(ctx, b, "ownerDocument");
        const same_doc = jsSameObject(doc_a, doc_b);
        JS_FreeValue(ctx, doc_a);
        JS_FreeValue(ctx, doc_b);
        return same_doc;
    }
    return false;
}

fn getLowerTagName(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    const ln = JS_GetPropertyStr(ctx, node, "localName");
    defer JS_FreeValue(ctx, ln);
    if (ln.tag == JS_TAG_STRING) {
        if (s_ob := jsValToAllocSlice(ctx, ln, alloc)) {
            const s = s_ob.asSlice();
            return asciiLowerAlloc(alloc, s);
        }
    }
    const tn = JS_GetPropertyStr(ctx, node, "tagName");
    defer JS_FreeValue(ctx, tn);
    if (tn.tag == JS_TAG_STRING) {
        if (s_ob := jsValToAllocSlice(ctx, tn, alloc)) {
            const s = s_ob.asSlice();
            return asciiLowerAlloc(alloc, s);
        }
    }
    return null;
}

fn isTemplateElement(ctx: *JSContext, node: JSValue): bool {
    if (getNodeType(ctx, node) != ELEMENT_NODE) return false;
    const ln = JS_GetPropertyStr(ctx, node, "localName");
    defer JS_FreeValue(ctx, ln);
    if (ln.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const p = JS_ToCStringLen2(ctx, &len, ln, 0);
        if (p != null) {
            defer JS_FreeCString(ctx, p);
            return std.ascii.eqlIgnoreCase(unsafe { p.?[0..len] }, "template");
        }
        return false;
    }
    const tn = JS_GetPropertyStr(ctx, node, "tagName");
    defer JS_FreeValue(ctx, tn);
    if (tn.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const p = JS_ToCStringLen2(ctx, &len, tn, 0);
        if (p != null) {
            defer JS_FreeCString(ctx, p);
            return std.ascii.eqlIgnoreCase(unsafe { p.?[0..len] }, "template");
        }
    }
    return false;
}

fn ensureChildren(ctx: *JSContext, node: JSValue): JSValue {
    if (node.tag != JS_TAG_OBJECT) return JS_NewArray(ctx);
    let s = getNodeCoreState(ctx);
    if (s != null && s.?.children_wm.tag == JS_TAG_OBJECT) {
        const wk = wmGet(ctx, s.?, s.?.children_wm, node);
        if (JS_IsArray(wk)) {
            return wk;
        }
        JS_FreeValue(ctx, wk);
    }
    let kids = JS_GetPropertyStr(ctx, node, "_children");
    if (JS_IsArray(kids)) {
        return kids;
    }
    JS_FreeValue(ctx, kids);

    if (isTemplateElement(ctx, node)) {
        const content = JS_GetPropertyStr(ctx, node, "content");
        JS_FreeValue(ctx, content);
        if (s != null && s.?.children_wm.tag == JS_TAG_OBJECT) {
            const wk2 = wmGet(ctx, s.?, s.?.children_wm, node);
            if (JS_IsArray(wk2)) {
                return wk2;
            }
            JS_FreeValue(ctx, wk2);
        }
        kids = JS_GetPropertyStr(ctx, node, "_children");
        if (JS_IsArray(kids)) {
            return kids;
        }
        JS_FreeValue(ctx, kids);
    }

    kids = JS_NewArray(ctx);
    if (s != null && s.?.children_wm.tag == JS_TAG_OBJECT) {
        wmSet(ctx, s.?, s.?.children_wm, node, kids);
    } else {
        * = JS_DefinePropertyValueStr(ctx, node, "_children", JS_DupValue(ctx, kids), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }

    const nt = getNodeType(ctx, node);
    let child = jsNull();
    if (nt == DOCUMENT_NODE) {
        const doctype = JS_GetPropertyStr(ctx, node, "doctype");
        if (doctype.tag == JS_TAG_OBJECT && getNodeType(ctx, doctype) == DOCUMENT_TYPE_NODE) {
            const dpn = JS_GetPropertyStr(ctx, doctype, "_parentNode");
            if (jsIsUndefined(dpn)) {
                * = JS_DefinePropertyValueStr(ctx, doctype, "_parentNode", JS_DupValue(ctx, node), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            JS_FreeValue(ctx, dpn);
            arrayPush(ctx, kids, doctype);
        }
        JS_FreeValue(ctx, doctype);
        child = JS_GetPropertyStr(ctx, node, "documentElement");
        if (child.tag == JS_TAG_OBJECT) {
            const cpn = JS_GetPropertyStr(ctx, child, "_parentNode");
            if (jsIsUndefined(cpn)) {
                * = JS_DefinePropertyValueStr(ctx, child, "_parentNode", JS_DupValue(ctx, node), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            JS_FreeValue(ctx, cpn);
        }
    } else if (s != null && JS_IsFunction(ctx, s.?.native_el_first_child)) {
        let dummy: [1]JSValue = [jsUndefined()];
        child = unsafe { JS_Call(ctx, s.?.native_el_first_child, node, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(child)) {
            clearPendingException(ctx);
            JS_FreeValue(ctx, child);
            child = jsNull();
        }
    } else {
        child = JS_GetPropertyStr(ctx, node, "firstChild");
    }

    const g_up = JS_GetGlobalObject(ctx);
    const up_fn = JS_GetPropertyStr(ctx, g_up, "upgradeElement");
    const has_up_fn = JS_IsFunction(ctx, up_fn);
    defer JS_FreeValue(ctx, g_up);
    defer JS_FreeValue(ctx, up_fn);

    let guard: i32 = 0;
    while (child.tag == JS_TAG_OBJECT && guard < 100000) : (guard += 1) {
        if (arrayIndexOf(ctx, kids, child) != -1) {
            break;
        }
        let next_child = jsNull();
        if (s != null && JS_IsFunction(ctx, s.?.native_el_next_sibling)) {
            let dummy: [1]JSValue = [jsUndefined()];
            next_child = unsafe { JS_Call(ctx, s.?.native_el_next_sibling, child, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(next_child)) {
                clearPendingException(ctx);
                JS_FreeValue(ctx, next_child);
                next_child = jsNull();
            }
        } else {
            next_child = JS_GetPropertyStr(ctx, child, "nextSibling");
        }
        if (has_up_fn && getNodeType(ctx, child) == ELEMENT_NODE) {
            let up_args: [1]JSValue = [child];
            const up_res = unsafe { JS_Call(ctx, up_fn, g_up, 1, @ptrCast(&up_args[0])) };
            if (jsIsException(up_res)) clearPendingException(ctx);
            JS_FreeValue(ctx, up_res);
        }
        arrayPush(ctx, kids, child);
        JS_FreeValue(ctx, child);
        child = next_child;
    }
    JS_FreeValue(ctx, child);
    * = JS_DefinePropertyValueStr(ctx, node, "_capsurfChildrenInited", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    return kids;
}

fn isSuppressed(ctx: *JSContext, target: JSValue): bool {
    if (target.tag != JS_TAG_OBJECT) return false;
    if (s := getNodeCoreState(ctx)) {
        return wmHas(ctx, s, s.suppressed_wm, target);
    }
    return false;
}

fn pushSuppressTarget(ctx: *JSContext, target: JSValue): i32 {
    if (target.tag != JS_TAG_OBJECT) return 0;
    if (s := getNodeCoreState(ctx)) {
        const cur = wmGet(ctx, s, s.suppressed_wm, target);
        defer JS_FreeValue(ctx, cur);
        let prev: i32 = 0;
        if (cur.tag == JS_TAG_INT) {
            * = JS_ToInt32(ctx, &prev, cur);
        }
        wmSet(ctx, s, s.suppressed_wm, target, jsInt(prev + 1));
        return prev;
    }
    return 0;
}

fn popSuppressTarget(ctx: *JSContext, target: JSValue, prev: i32) {
    if (target.tag != JS_TAG_OBJECT) return;
    if (s := getNodeCoreState(ctx)) {
        if (prev == 0) {
            wmDelete(ctx, s, s.suppressed_wm, target);
        } else {
            wmSet(ctx, s, s.suppressed_wm, target, jsInt(prev));
        }
    }
}

// ============================================================================
// MutationRecord & MutationObserver
// ============================================================================

fn createMutationRecord(ctx: *JSContext, mut_type: [*:0]const u8, target: JSValue): JSValue {
    const obj = JS_NewObjectClass(ctx, g_mutation_record_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    if (r := unsafe { alloc.create(MutationRecordData) } catch null) {
        r.* = MutationRecordData{
            mut_type: jsNewString(ctx, std.mem.span(mut_type)),
            target: JS_DupValue(ctx, target),
            added_nodes: JS_NewArray(ctx),
            removed_nodes: JS_NewArray(ctx),
            previous_sibling: jsNull(),
            next_sibling: jsNull(),
            attribute_name: jsNull(),
            attribute_namespace: jsNull(),
            old_value: jsNull(),
        };
        * = unsafe { JS_SetOpaque(obj, @ptrCast(r)) };
    }
    return obj;
}

fn getMutationRecordData(ctx: *JSContext, val: JSValue): (*MutationRecordData)? {
    if (val.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(val, g_mutation_record_class_id)) {
        return unsafe { @as(*MutationRecordData, @ptrCast(ptr)) };
    }
    return null;
}

fn getMutationObserverData(ctx: *JSContext, val: JSValue): (*MutationObserverData)? {
    if (val.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(val, g_mutation_observer_class_id)) {
        return unsafe { @as(*MutationObserverData, @ptrCast(ptr)) };
    }
    return null;
}

@c fn qjs_mutation_record_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_create_mutation_record_global(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return webidlThrowTypeError(ctx, "Type required");
    const obj = JS_NewObjectClass(ctx, g_mutation_record_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    if (r := unsafe { alloc.create(MutationRecordData) } catch null) {
        const arg0 = unsafe { argv[0] };
        const arg1 = if (argc >= 2) unsafe { argv[1] } else jsNull();
        r.* = MutationRecordData{
            mut_type: JS_DupValue(ctx, arg0),
            target: JS_DupValue(ctx, arg1),
            added_nodes: JS_NewArray(ctx),
            removed_nodes: JS_NewArray(ctx),
            previous_sibling: jsNull(),
            next_sibling: jsNull(),
            attribute_name: jsNull(),
            attribute_namespace: jsNull(),
            old_value: jsNull(),
        };
        * = unsafe { JS_SetOpaque(obj, @ptrCast(r)) };
    }
    return obj;
}

@c fn qjs_mr_set_field_global(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const rec = unsafe { argv[0] };
    const name_val = unsafe { argv[1] };
    const val = unsafe { argv[2] };
    let slen: usize = 0;
    const cptr = JS_ToCStringLen2(ctx, &slen, name_val, 0);
    if (cptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, cptr);
    const name = unsafe { cptr.?[0..slen] };
    let field_idx: i32 = -1;
    if (std.mem.eql(u8, name, "type")) field_idx = 0
    else if (std.mem.eql(u8, name, "target")) field_idx = 1
    else if (std.mem.eql(u8, name, "addedNodes")) field_idx = 2
    else if (std.mem.eql(u8, name, "removedNodes")) field_idx = 3
    else if (std.mem.eql(u8, name, "previousSibling")) field_idx = 4
    else if (std.mem.eql(u8, name, "nextSibling")) field_idx = 5
    else if (std.mem.eql(u8, name, "attributeName")) field_idx = 6
    else if (std.mem.eql(u8, name, "attributeNamespace")) field_idx = 7
    else if (std.mem.eql(u8, name, "oldValue")) field_idx = 8;
    if (field_idx >= 0) {
        return mrSetField(ctx, rec, val, field_idx);
    }
    return jsUndefined();
}

fn mrGetField(ctx: *JSContext, this_val: JSValue, field_idx: i32): JSValue {
    if (r := getMutationRecordData(ctx, this_val)) {
        return switch (field_idx) {
            0 => JS_DupValue(ctx, r.mut_type),
            1 => JS_DupValue(ctx, r.target),
            2 => JS_DupValue(ctx, r.added_nodes),
            3 => JS_DupValue(ctx, r.removed_nodes),
            4 => JS_DupValue(ctx, r.previous_sibling),
            5 => JS_DupValue(ctx, r.next_sibling),
            6 => JS_DupValue(ctx, r.attribute_name),
            7 => JS_DupValue(ctx, r.attribute_namespace),
            8 => JS_DupValue(ctx, r.old_value),
            else => jsUndefined(),
        };
    }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

fn mrSetField(ctx: *JSContext, this_val: JSValue, val: JSValue, field_idx: i32): JSValue {
    if (r := getMutationRecordData(ctx, this_val)) {
        const dup = JS_DupValue(ctx, val);
        switch (field_idx) {
            0 => { JS_FreeValue(ctx, r.mut_type); r.mut_type = dup; },
            1 => { JS_FreeValue(ctx, r.target); r.target = dup; },
            2 => { JS_FreeValue(ctx, r.added_nodes); r.added_nodes = dup; },
            3 => { JS_FreeValue(ctx, r.removed_nodes); r.removed_nodes = dup; },
            4 => { JS_FreeValue(ctx, r.previous_sibling); r.previous_sibling = dup; },
            5 => { JS_FreeValue(ctx, r.next_sibling); r.next_sibling = dup; },
            6 => { JS_FreeValue(ctx, r.attribute_name); r.attribute_name = dup; },
            7 => { JS_FreeValue(ctx, r.attribute_namespace); r.attribute_namespace = dup; },
            8 => { JS_FreeValue(ctx, r.old_value); r.old_value = dup; },
            else => { JS_FreeValue(ctx, dup); },
        }
    }
    return jsUndefined();
}

@c fn qjs_mr_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return mrGetField(ctx, this_val, 0); }
@c fn qjs_mr_set_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return mrSetField(ctx, this_val, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), 0); }
@c fn qjs_mr_get_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return mrGetField(ctx, this_val, 1); }
@c fn qjs_mr_set_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return mrSetField(ctx, this_val, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), 1); }
@c fn qjs_mr_get_added(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return mrGetField(ctx, this_val, 2); }
@c fn qjs_mr_set_added(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return mrSetField(ctx, this_val, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), 2); }
@c fn qjs_mr_get_removed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return mrGetField(ctx, this_val, 3); }
@c fn qjs_mr_set_removed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return mrSetField(ctx, this_val, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), 3); }
@c fn qjs_mr_get_prev(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return mrGetField(ctx, this_val, 4); }
@c fn qjs_mr_set_prev(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return mrSetField(ctx, this_val, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), 4); }
@c fn qjs_mr_get_next(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return mrGetField(ctx, this_val, 5); }
@c fn qjs_mr_set_next(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return mrSetField(ctx, this_val, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), 5); }
@c fn qjs_mr_get_attr_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return mrGetField(ctx, this_val, 6); }
@c fn qjs_mr_set_attr_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return mrSetField(ctx, this_val, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), 6); }
@c fn qjs_mr_get_attr_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return mrGetField(ctx, this_val, 7); }
@c fn qjs_mr_set_attr_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return mrSetField(ctx, this_val, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), 7); }
@c fn qjs_mr_get_old_val(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return mrGetField(ctx, this_val, 8); }
@c fn qjs_mr_set_old_val(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return mrSetField(ctx, this_val, if (argc >= 1) unsafe { argv[0] } else jsUndefined(), 8); }

fn ncDefineToStringTag(ctx: *JSContext, global_obj: JSValue, proto: JSValue, tag: [*:0]const u8) {
    const sym_ctor = JS_GetPropertyStr(ctx, global_obj, "Symbol");
    defer JS_FreeValue(ctx, sym_ctor);
    if (sym_ctor.tag != JS_TAG_OBJECT && !JS_IsFunction(ctx, sym_ctor)) return;
    const tag_sym = JS_GetPropertyStr(ctx, sym_ctor, "toStringTag");
    defer JS_FreeValue(ctx, tag_sym);
    if (jsIsUndefined(tag_sym)) return;
    const atom = JS_ValueToAtom(ctx, tag_sym);
    * = JS_DefinePropertyValue(ctx, proto, atom, jsNewString(ctx, std.mem.span(tag)), JS_PROP_CONFIGURABLE);
    JS_FreeAtom(ctx, atom);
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

fn matchesObserverRecord(ctx: *JSContext, options: JSValue, rec: JSValue): bool {
    const rec_type = JS_GetPropertyStr(ctx, rec, "type");
    defer JS_FreeValue(ctx, rec_type);
    const alloc = std.heap.c_allocator;
    const t_str_ob = jsValToAllocSlice(ctx, rec_type, alloc) orelse return false;
    const t_str = t_str_ob.asSlice();
    if (std.mem.eql(u8, t_str, "attributes")) {
        const opt_attr = JS_GetPropertyStr(ctx, options, "attributes");
        const b = jsToBool(ctx, opt_attr);
        JS_FreeValue(ctx, opt_attr);
        if (!b) return false;
        const filter = JS_GetPropertyStr(ctx, options, "attributeFilter");
        defer JS_FreeValue(ctx, filter);
        if (jsIsUndefined(filter) || jsIsNull(filter) || !JS_IsArray(filter)) return true;
        const attr_name = JS_GetPropertyStr(ctx, rec, "attributeName");
        defer JS_FreeValue(ctx, attr_name);
        const a_str = jsValToAllocSlice(ctx, attr_name, alloc) orelse return false;
        const flen = getArrayLength(ctx, filter);
        let i: i32 = 0;
        while (i < flen) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, filter, @as(u32, @intCast(i)));
            const item_s_ob = jsValToAllocSlice(ctx, item, alloc);
            JS_FreeValue(ctx, item);
            if (is_ob := item_s_ob) {
                const eq = std.mem.eql(u8, is_ob.asSlice(), a_str.asSlice());
                if (eq) return true;
            }
        }
        return false;
    }
    if (std.mem.eql(u8, t_str, "childList")) {
        const opt_cl = JS_GetPropertyStr(ctx, options, "childList");
        const b = jsToBool(ctx, opt_cl);
        JS_FreeValue(ctx, opt_cl);
        return b;
    }
    if (std.mem.eql(u8, t_str, "characterData")) {
        const opt_cd = JS_GetPropertyStr(ctx, options, "characterData");
        const b = jsToBool(ctx, opt_cd);
        JS_FreeValue(ctx, opt_cd);
        return b;
    }
    return false;
}

fn cloneMutationRecordForObserver(ctx: *JSContext, record: JSValue, options: JSValue): JSValue {
    const rec_type = JS_GetPropertyStr(ctx, record, "type");
    defer JS_FreeValue(ctx, rec_type);
    const rec_target = JS_GetPropertyStr(ctx, record, "target");
    defer JS_FreeValue(ctx, rec_target);

    const obj = JS_NewObjectClass(ctx, g_mutation_record_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    if (r := unsafe { alloc.create(MutationRecordData) } catch null) {
        const t_str_ob = jsValToAllocSlice(ctx, rec_type, alloc);
        const t_str = if (t_ob := t_str_ob) t_ob.asSlice() else null;
        let keep_old = false;
        if (s := t_str) {
            if (std.mem.eql(u8, s, "attributes")) {
                const ov = JS_GetPropertyStr(ctx, options, "attributeOldValue");
                keep_old = jsToBool(ctx, ov);
                JS_FreeValue(ctx, ov);
            } else if (std.mem.eql(u8, s, "characterData")) {
                const ov = JS_GetPropertyStr(ctx, options, "characterDataOldValue");
                keep_old = jsToBool(ctx, ov);
                JS_FreeValue(ctx, ov);
            }
        }
        r.* = MutationRecordData{
            mut_type: JS_DupValue(ctx, rec_type),
            target: JS_DupValue(ctx, rec_target),
            added_nodes: JS_GetPropertyStr(ctx, record, "addedNodes"),
            removed_nodes: JS_GetPropertyStr(ctx, record, "removedNodes"),
            previous_sibling: JS_GetPropertyStr(ctx, record, "previousSibling"),
            next_sibling: JS_GetPropertyStr(ctx, record, "nextSibling"),
            attribute_name: JS_GetPropertyStr(ctx, record, "attributeName"),
            attribute_namespace: JS_GetPropertyStr(ctx, record, "attributeNamespace"),
            old_value: if (keep_old) JS_GetPropertyStr(ctx, record, "oldValue") else jsNull(),
        };
        * = unsafe { JS_SetOpaque(obj, @ptrCast(r)) };
    }
    return obj;
}

@c fn qjs_deliver_mutations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const s = getNodeCoreState(ctx) orelse return jsUndefined();
    s.mutation_scheduled = false;

    const alloc = std.heap.c_allocator;
    // Snapshot only observers that currently have pending records (and clear transient targets).
    let snapshot = ManagedVec<JSValue>.init(alloc);
    defer {
        for (o of snapshot.items) {
            JS_FreeValue(ctx, o);
        }
        snapshot.deinit();
    }
    for (obs of s.active_observers.items) {
        if (mo := getMutationObserverData(ctx, obs)) {
            if (mo.records.items.len > 0) {
                snapshot.push(JS_DupValue(ctx, obs)) catch {};
            } else if (mo.transient_targets.items.len > 0) {
                for (tsub of mo.transient_targets.items) {
                    JS_FreeValue(ctx, tsub.target);
                    JS_FreeValue(ctx, tsub.options);
                }
                mo.transient_targets.clearRetainingCapacity();
            }
        }
    }

    // Per WHATWG DOM spec (notify mutation observers):
    // Snapshot and empty signal slots BEFORE invoking mutation observer callbacks.
    const g_sig = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_sig);
    let signal_slots_snap = jsUndefined();
    defer JS_FreeValue(ctx, signal_slots_snap);
    const take_fn = JS_GetPropertyStr(ctx, g_sig, "__capsurf_takeSignalSlots");
    if (JS_IsFunction(ctx, take_fn)) {
        let tdummy: [1]JSValue = [jsUndefined()];
        const tr = unsafe { JS_Call(ctx, take_fn, g_sig, 0, @ptrCast(&tdummy[0])) };
        if (jsIsException(tr)) {
            clearPendingException(ctx);
        } else {
            signal_slots_snap = tr;
        }
    }
    JS_FreeValue(ctx, take_fn);

    for (obs of snapshot.items) {
        if (mo := getMutationObserverData(ctx, obs)) {
            for (tsub of mo.transient_targets.items) {
                JS_FreeValue(ctx, tsub.target);
                JS_FreeValue(ctx, tsub.options);
            }
            mo.transient_targets.clearRetainingCapacity();

            if (mo.records.items.len > 0) {
                const batch = JS_NewArray(ctx);
                let idx: u32 = 0;
                for (rec of mo.records.items) {
                    * = JS_SetPropertyUint32(ctx, batch, idx, rec);
                    idx += 1;
                }
                mo.records.clearRetainingCapacity();

                let args: [2]JSValue = [batch, obs];
                const res = unsafe { JS_Call(ctx, mo.callback, obs, 2, @ptrCast(&args[0])) };
                if (jsIsException(res)) {
                    const exc = JS_GetException(ctx);
                    const global = JS_GetGlobalObject(ctx);
                    const rep = JS_GetPropertyStr(ctx, global, "reportError");
                    if (JS_IsFunction(ctx, rep)) {
                        let rargs: [1]JSValue = [exc];
                        const rr = unsafe { JS_Call(ctx, rep, global, 1, @ptrCast(&rargs[0])) };
                        if (jsIsException(rr)) clearPendingException(ctx);
                        JS_FreeValue(ctx, rr);
                    }
                    JS_FreeValue(ctx, rep);
                    JS_FreeValue(ctx, global);
                    JS_FreeValue(ctx, exc);
                }
                JS_FreeValue(ctx, res);
                JS_FreeValue(ctx, batch);
            }
        }
    }

    // Dispatch snapshotted signal slots AFTER mutation observer callbacks.
    if (signal_slots_snap.tag == JS_TAG_OBJECT) {
        const disp_fn = JS_GetPropertyStr(ctx, g_sig, "__capsurf_dispatchSignalSlots");
        if (JS_IsFunction(ctx, disp_fn)) {
            let dargs: [1]JSValue = [signal_slots_snap];
            const dr = unsafe { JS_Call(ctx, disp_fn, g_sig, 1, @ptrCast(&dargs[0])) };
            if (jsIsException(dr)) clearPendingException(ctx);
            JS_FreeValue(ctx, dr);
        }
        JS_FreeValue(ctx, disp_fn);
    }
    return jsUndefined();
}

@c fn qjs_schedule_mutation_delivery(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    scheduleMutationDelivery(ctx);
    return jsUndefined();
}

fn scheduleMutationDelivery(ctx: *JSContext) {
    const s = getNodeCoreState(ctx) orelse return;
    if (s.mutation_scheduled) return;
    s.mutation_scheduled = true;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const promise_ctor = JS_GetPropertyStr(ctx, global, "Promise");
    defer JS_FreeValue(ctx, promise_ctor);
    if (!JS_IsFunction(ctx, promise_ctor)) {
        s.mutation_scheduled = false;
        return;
    }
    const resolve_fn = JS_GetPropertyStr(ctx, promise_ctor, "resolve");
    defer JS_FreeValue(ctx, resolve_fn);
    if (!JS_IsFunction(ctx, resolve_fn)) {
        s.mutation_scheduled = false;
        return;
    }
    let dummy: [1]JSValue = [jsUndefined()];
    const p = unsafe { JS_Call(ctx, resolve_fn, promise_ctor, 0, @ptrCast(&dummy[0])) };
    defer JS_FreeValue(ctx, p);
    if (jsIsException(p)) {
        clearPendingException(ctx);
        s.mutation_scheduled = false;
        return;
    }
    const cb = JS_NewCFunction2(ctx, qjs_deliver_mutations, "deliverMutations", 0, JS_CFUNC_generic, 0);
    defer JS_FreeValue(ctx, cb);
    const r = callMethod1(ctx, p, "then", cb);
    if (jsIsException(r)) clearPendingException(ctx);
    JS_FreeValue(ctx, r);
}

fn nodeContains(ctx: *JSContext, container: JSValue, other: JSValue): bool {
    if (container.tag != JS_TAG_OBJECT || other.tag != JS_TAG_OBJECT) return false;
    const container_nt = getNodeType(ctx, container);
    const container_nid = getNodeId(ctx, container);
    let curr = JS_DupValue(ctx, other);
    let guard: i32 = 0;
    while (curr.tag == JS_TAG_OBJECT && guard < 100000) : (guard += 1) {
        if (jsSameObject(curr, container)) {
            JS_FreeValue(ctx, curr);
            return true;
        }
        if (container_nt != 9 && container_nid > 0) {
            const curr_nt = getNodeType(ctx, curr);
            const curr_nid = getNodeId(ctx, curr);
            if (curr_nt != 9 && curr_nid == container_nid) {
                const d1 = JS_GetPropertyStr(ctx, container, "ownerDocument");
                const d2 = JS_GetPropertyStr(ctx, curr, "ownerDocument");
                const same_d = jsSameObject(d1, d2);
                JS_FreeValue(ctx, d1);
                JS_FreeValue(ctx, d2);
                if (same_d) {
                    JS_FreeValue(ctx, curr);
                    return true;
                }
            }
        }
        let next = JS_GetPropertyStr(ctx, curr, "parentNode");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, curr, "parentElement");
        }
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    return false;
}

fn notifyMutation(ctx: *JSContext, record: JSValue) {
    bumpGlobalEpoch(ctx, "__treeSeq");
    const s = getNodeCoreState(ctx) orelse return;

    const rec_type = JS_GetPropertyStr(ctx, record, "type");
    defer JS_FreeValue(ctx, rec_type);
    const rec_target = JS_GetPropertyStr(ctx, record, "target");
    defer JS_FreeValue(ctx, rec_target);
    const removed = JS_GetPropertyStr(ctx, record, "removedNodes");
    defer JS_FreeValue(ctx, removed);

    const alloc = std.heap.c_allocator;
    const t_str_ob = jsValToAllocSlice(ctx, rec_type, alloc);
    const t_str = if (t_ob := t_str_ob) t_ob.asSlice() else null;
    const is_child_list = if (ts := t_str) std.mem.eql(u8, ts, "childList") else false;
    const is_attributes = if (ts := t_str) std.mem.eql(u8, ts, "attributes") else false;
    const rem_len = if (is_child_list && JS_IsArray(removed)) getArrayLength(ctx, removed) else 0;

    // Changing `name` attribute on a <slot> element inside a shadow tree triggers slot assignment recalculation.
    if (is_attributes && rec_target.tag == JS_TAG_OBJECT && getNodeType(ctx, rec_target) == ELEMENT_NODE) {
        const attr_name_v = JS_GetPropertyStr(ctx, record, "attributeName");
        defer JS_FreeValue(ctx, attr_name_v);
        if (aname_ob := jsValToAllocSlice(ctx, attr_name_v, alloc)) {
            const aname = aname_ob.asSlice();
            const is_name_attr = std.mem.eql(u8, aname, "name");
            if (is_name_attr) {
                if (tag := getLowerTagName(ctx, rec_target, alloc)) {
                    const is_slot = std.mem.eql(u8, tag, "slot");
                    if (is_slot) {
                        const rn = callMethod0(ctx, rec_target, "getRootNode");
                        defer JS_FreeValue(ctx, rn);
                        if (rn.tag == JS_TAG_OBJECT && getNodeType(ctx, rn) == DOCUMENT_FRAGMENT_NODE) {
                            const host = JS_GetPropertyStr(ctx, rn, "host");
                            defer JS_FreeValue(ctx, host);
                            if (host.tag == JS_TAG_OBJECT) {
                                callGlobal1(ctx, "__capsurf_scheduleSlotChange", host);
                            }
                        }
                    }
                }
            }
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const iter_hook = JS_GetPropertyStr(ctx, global, "__capsurf_onNodeRemovedForIterators");
    defer JS_FreeValue(ctx, iter_hook);
    const has_iter_hook = JS_IsFunction(ctx, iter_hook);

    if (s.active_observers.items.len == 0 && !(is_child_list && rem_len > 0 && has_iter_hook)) {
        return;
    }

    if (is_child_list && rem_len > 0 && has_iter_hook) {
        const prev_sib = JS_GetPropertyStr(ctx, record, "previousSibling");
        defer JS_FreeValue(ctx, prev_sib);
        const next_sib = JS_GetPropertyStr(ctx, record, "nextSibling");
        defer JS_FreeValue(ctx, next_sib);
        let ri: i32 = 0;
        while (ri < rem_len) : (ri += 1) {
            const rn = JS_GetPropertyUint32(ctx, removed, @as(u32, @intCast(ri)));
            const ns = if (ri + 1 < rem_len) JS_GetPropertyUint32(ctx, removed, @as(u32, @intCast(ri + 1))) else JS_DupValue(ctx, next_sib);
            let hargs: [4]JSValue = [rec_target, rn, prev_sib, ns];
            const hr = unsafe { JS_Call(ctx, iter_hook, global, 4, @ptrCast(&hargs[0])) };
            if (jsIsException(hr)) clearPendingException(ctx);
            JS_FreeValue(ctx, hr);
            JS_FreeValue(ctx, ns);
            JS_FreeValue(ctx, rn);
        }
    }

    if (is_child_list && isSuppressed(ctx, rec_target)) {
        return;
    }

    for (obs of s.active_observers.items) {
        if (mo := getMutationObserverData(ctx, obs)) {
            let matched = false;
            for (sub of mo.targets.items) {
                const opt_sub = JS_GetPropertyStr(ctx, sub.options, "subtree");
                const is_subtree = jsToBool(ctx, opt_sub);
                JS_FreeValue(ctx, opt_sub);

                if (isSameTarget(ctx, sub.target, rec_target) || (is_subtree && nodeContains(ctx, sub.target, rec_target))) {
                    if (is_child_list && is_subtree && rem_len > 0) {
                        let ri: i32 = 0;
                        while (ri < rem_len) : (ri += 1) {
                            const rn = JS_GetPropertyUint32(ctx, removed, @as(u32, @intCast(ri)));
                            if (rn.tag == JS_TAG_OBJECT) {
                                mo.transient_targets.push(MutationTargetSub{
                                    target: rn,
                                    options: JS_DupValue(ctx, sub.options),
                                }) catch {
                                    JS_FreeValue(ctx, rn);
                                };
                            } else {
                                JS_FreeValue(ctx, rn);
                            }
                        }
                        scheduleMutationDelivery(ctx);
                    }
                    if (!matched && matchesObserverRecord(ctx, sub.options, record)) {
                        const cloned = cloneMutationRecordForObserver(ctx, record, sub.options);
                        mo.records.push(cloned) catch {
                            JS_FreeValue(ctx, cloned);
                        };
                        scheduleMutationDelivery(ctx);
                        matched = true;
                    }
                }
            }
            if (!matched && mo.transient_targets.items.len > 0) {
                for (tsub of mo.transient_targets.items) {
                    const opt_sub = JS_GetPropertyStr(ctx, tsub.options, "subtree");
                    const is_subtree = jsToBool(ctx, opt_sub);
                    JS_FreeValue(ctx, opt_sub);

                    if (isSameTarget(ctx, tsub.target, rec_target) || (is_subtree && nodeContains(ctx, tsub.target, rec_target))) {
                        if (matchesObserverRecord(ctx, tsub.options, record)) {
                            const cloned = cloneMutationRecordForObserver(ctx, record, tsub.options);
                            mo.records.push(cloned) catch {
                                JS_FreeValue(ctx, cloned);
                            };
                            scheduleMutationDelivery(ctx);
                            break;
                        }
                    }
                }
            }
        }
    }
}

@c fn qjs_notify_mutation_global(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1) {
        notifyMutation(ctx, unsafe { argv[0] });
    }
    return jsUndefined();
}

@c fn qjs_has_active_mutation_observers(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const s = getNodeCoreState(ctx) orelse return jsBool(false);
    return jsBool(s.active_observers.items.len > 0);
}

@c fn qjs_suppress_child_list_mutations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const target = unsafe { argv[0] };
    const fn_val = unsafe { argv[1] };
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const prev = pushSuppressTarget(ctx, target);
    let dummy: [1]JSValue = [jsUndefined()];
    const res = unsafe { JS_Call(ctx, fn_val, jsUndefined(), 0, @ptrCast(&dummy[0])) };
    popSuppressTarget(ctx, target, prev);
    return res;
}

@c fn qjs_mutation_observer_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc < 1 || !JS_IsFunction(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Callback required");
    }
    const obj = JS_NewObjectClass(ctx, g_mutation_observer_class_id);
    if (jsIsException(obj)) return obj;
    const alloc = std.heap.c_allocator;
    if (mo := unsafe { alloc.create(MutationObserverData) } catch null) {
        mo.* = MutationObserverData{
            callback: JS_DupValue(ctx, unsafe { argv[0] }),
            records: ManagedVec<JSValue>.init(alloc),
            targets: ManagedVec<MutationTargetSub>.init(alloc),
            transient_targets: ManagedVec<MutationTargetSub>.init(alloc),
        };
        * = unsafe { JS_SetOpaque(obj, @ptrCast(mo)) };
    }
    return obj;
}

@c fn qjs_mutation_observer_observe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const mo = getMutationObserverData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1 || !jsToBool(ctx, unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Target required");
    }
    const target = unsafe { argv[0] };
    if (target.tag != JS_TAG_OBJECT || getNodeType(ctx, target) <= 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'MutationObserver': parameter 1 is not of type 'Node'.");
    }
    const opts = if (argc >= 2 && unsafe { argv[1].tag == JS_TAG_OBJECT }) JS_DupValue(ctx, unsafe { argv[1] }) else JS_NewObject(ctx);
    defer JS_FreeValue(ctx, opts);

    const cl_v = JS_GetPropertyStr(ctx, opts, "childList");
    const has_cl = jsToBool(ctx, cl_v);
    JS_FreeValue(ctx, cl_v);

    const attr_v = JS_GetPropertyStr(ctx, opts, "attributes");
    const attr_defined = !jsIsUndefined(attr_v);
    let has_attr = jsToBool(ctx, attr_v);
    JS_FreeValue(ctx, attr_v);

    const cd_v = JS_GetPropertyStr(ctx, opts, "characterData");
    const cd_defined = !jsIsUndefined(cd_v);
    let has_cd = jsToBool(ctx, cd_v);
    JS_FreeValue(ctx, cd_v);

    const aov_v = JS_GetPropertyStr(ctx, opts, "attributeOldValue");
    const aov_defined = !jsIsUndefined(aov_v);
    const aov_true = jsToBool(ctx, aov_v);
    JS_FreeValue(ctx, aov_v);

    const af_v = JS_GetPropertyStr(ctx, opts, "attributeFilter");
    const af_defined = !jsIsUndefined(af_v);

    const cdov_v = JS_GetPropertyStr(ctx, opts, "characterDataOldValue");
    const cdov_defined = !jsIsUndefined(cdov_v);
    const cdov_true = jsToBool(ctx, cdov_v);
    JS_FreeValue(ctx, cdov_v);

    const sub_v = JS_GetPropertyStr(ctx, opts, "subtree");
    const has_sub = jsToBool(ctx, sub_v);
    JS_FreeValue(ctx, sub_v);

    if ((aov_defined || af_defined) && !attr_defined) {
        has_attr = true;
    }
    if (cdov_defined && !cd_defined) {
        has_cd = true;
    }

    if (!has_cl && !has_attr && !has_cd) {
        JS_FreeValue(ctx, af_v);
        return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'MutationObserver': The options object must set at least one of 'attributes', 'characterData', or 'childList' to true.");
    }
    if ((aov_defined || af_defined) && !has_attr) {
        JS_FreeValue(ctx, af_v);
        return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'MutationObserver': The options object may only set 'attributeOldValue' or 'attributeFilter' when 'attributes' is true or omitted.");
    }
    if (cdov_defined && !has_cd) {
        JS_FreeValue(ctx, af_v);
        return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'MutationObserver': The options object may only set 'characterDataOldValue' when 'characterData' is true or omitted.");
    }

    const norm_opts = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, norm_opts, "childList", jsBool(has_cl));
    * = JS_SetPropertyStr(ctx, norm_opts, "attributes", jsBool(has_attr));
    * = JS_SetPropertyStr(ctx, norm_opts, "characterData", jsBool(has_cd));
    * = JS_SetPropertyStr(ctx, norm_opts, "subtree", jsBool(has_sub));
    * = JS_SetPropertyStr(ctx, norm_opts, "attributeOldValue", jsBool(aov_true));
    * = JS_SetPropertyStr(ctx, norm_opts, "characterDataOldValue", jsBool(cdov_true));
    if (af_defined) {
        * = JS_SetPropertyStr(ctx, norm_opts, "attributeFilter", af_v);
    } else {
        JS_FreeValue(ctx, af_v);
    }
    defer JS_FreeValue(ctx, norm_opts);

    const alloc = std.heap.c_allocator;

    let updated = false;
    for (*sub of mo.targets.items) {
        if (isSameTarget(ctx, sub.target, target)) {
            JS_FreeValue(ctx, sub.options);
            sub.options = JS_DupValue(ctx, norm_opts);
            updated = true;
            break;
        }
    }
    if (!updated) {
        mo.targets.push(MutationTargetSub{
            target: JS_DupValue(ctx, target),
            options: JS_DupValue(ctx, norm_opts),
        }) catch {};
    }

    if (s := getNodeCoreState(ctx)) {
        let found = false;
        for (o of s.active_observers.items) {
            if (jsSameObject(o, this_val)) {
                found = true;
                break;
            }
        }
        if (!found) {
            s.active_observers.push(JS_DupValue(ctx, this_val)) catch {};
        }
    }
    return jsUndefined();
}

@c fn qjs_mutation_observer_disconnect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const mo = getMutationObserverData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    for (rec of mo.records.items) JS_FreeValue(ctx, rec);
    mo.records.clearRetainingCapacity();
    for (sub of mo.targets.items) {
        JS_FreeValue(ctx, sub.target);
        JS_FreeValue(ctx, sub.options);
    }
    mo.targets.clearRetainingCapacity();
    for (tsub of mo.transient_targets.items) {
        JS_FreeValue(ctx, tsub.target);
        JS_FreeValue(ctx, tsub.options);
    }
    mo.transient_targets.clearRetainingCapacity();

    if (s := getNodeCoreState(ctx)) {
        let i: usize = 0;
        while (i < s.active_observers.items.len) {
            if (jsSameObject(s.active_observers.items[i], this_val)) {
                if (removed := s.active_observers.orderedRemove(i)) {
                    JS_FreeValue(ctx, removed);
                }
            } else {
                i += 1;
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_mutation_observer_take_records(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const mo = getMutationObserverData(ctx, this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const arr = JS_NewArray(ctx);
    let idx: u32 = 0;
    for (rec of mo.records.items) {
        * = JS_SetPropertyUint32(ctx, arr, idx, rec);
        idx += 1;
    }
    mo.records.clearRetainingCapacity();
    return arr;
}

// ============================================================================
// Tree Lifecycle & Adoption Helpers
// ============================================================================

pub type NativeElIsConnectedFn = *const fn (obj: JSValue): i32;
let g_native_el_is_connected: NativeElIsConnectedFn? = null;

pub fn setNativeElIsConnectedFn(f: NativeElIsConnectedFn) {
    g_native_el_is_connected = f;
}

fn nodeIsConnected(ctx: *JSContext, node: JSValue): bool {
    let curr = JS_DupValue(ctx, node);
    let guard: i32 = 0;
    while (curr.tag == JS_TAG_OBJECT && guard < 100000) : (guard += 1) {
        const nt = getNodeType(ctx, curr);
        if (nt == DOCUMENT_NODE) {
            JS_FreeValue(ctx, curr);
            return true;
        }
        if (nt == DOCUMENT_FRAGMENT_NODE) {
            const host = JS_GetPropertyStr(ctx, curr, "host");
            if (host.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, curr);
                curr = host;
                continue;
            }
            JS_FreeValue(ctx, host);
            JS_FreeValue(ctx, curr);
            return false;
        }
        const cp = JS_GetPropertyStr(ctx, curr, "_parentNode");
        if (!jsIsUndefined(cp)) {
            if (cp.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, curr);
                curr = cp;
                continue;
            }
            JS_FreeValue(ctx, cp);
            const frag = JS_GetPropertyStr(ctx, curr, "_ownerFragment");
            if (frag.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, curr);
                curr = frag;
                continue;
            }
            JS_FreeValue(ctx, frag);
            JS_FreeValue(ctx, curr);
            return false;
        }
        JS_FreeValue(ctx, cp);
        if (nc_fn := g_native_el_is_connected) {
            const rc = nc_fn(curr);
            if (rc == 1) {
                JS_FreeValue(ctx, curr);
                return true;
            }
            if (rc == 0) {
                JS_FreeValue(ctx, curr);
                return false;
            }
        }
        let next = JS_GetPropertyStr(ctx, curr, "parentNode");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, curr, "parentElement");
        }
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    return false;
}

fn getOwnerDocOrNull(ctx: *JSContext, node: JSValue): JSValue {
    const doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
    if (doc.tag == JS_TAG_OBJECT) return doc;
    JS_FreeValue(ctx, doc);
    return jsNull();
}

fn getEffectiveNewDoc(ctx: *JSContext, parent: JSValue): JSValue {
    if (getNodeType(ctx, parent) == DOCUMENT_NODE) {
        return JS_DupValue(ctx, parent);
    }
    return getOwnerDocOrNull(ctx, parent);
}

fn markDocumentIdDirty(ctx: *JSContext, node: JSValue) {
    let id_doc = jsNull();
    if (getNodeType(ctx, node) == DOCUMENT_NODE) {
        id_doc = JS_DupValue(ctx, node);
    } else {
        id_doc = getOwnerDocOrNull(ctx, node);
        if (id_doc.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, id_doc);
            const global = JS_GetGlobalObject(ctx);
            id_doc = JS_GetPropertyStr(ctx, global, "document");
            JS_FreeValue(ctx, global);
        }
    }
    if (id_doc.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(ctx, id_doc, "_capsurfIdDirty", jsBool(true));
    }
    const global = JS_GetGlobalObject(ctx);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    if (doc.tag == JS_TAG_OBJECT && !jsSameObject(doc, id_doc)) {
        * = JS_SetPropertyStr(ctx, doc, "_capsurfIdDirty", jsBool(true));
    }
    JS_FreeValue(ctx, doc);
    JS_FreeValue(ctx, global);
    JS_FreeValue(ctx, id_doc);
}

fn syncSelectIndexedProps(ctx: *JSContext, sel: JSValue) {
    const prev_len_v = JS_GetPropertyStr(ctx, sel, "_capsurfSelectIdxLen");
    let prev_len: u32 = 0;
    if (!jsIsException(prev_len_v) && !jsIsUndefined(prev_len_v) && !jsIsNull(prev_len_v)) {
        let tmp: i32 = 0;
        if (JS_ToInt32(ctx, &tmp, prev_len_v) == 0 && tmp > 0) prev_len = @as(u32, @intCast(tmp));
    }
    if (jsIsException(prev_len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, prev_len_v);

    const opts = JS_GetPropertyStr(ctx, sel, "options");
    let new_len: u32 = 0;
    if (!jsIsException(opts) && opts.tag == JS_TAG_OBJECT) {
        const len_v = JS_GetPropertyStr(ctx, opts, "length");
        if (!jsIsException(len_v)) {
            let tmp: i32 = 0;
            if (JS_ToInt32(ctx, &tmp, len_v) == 0 && tmp > 0) new_len = @as(u32, @intCast(tmp));
        }
        if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);

        let i: u32 = 0;
        while (i < new_len) : (i += 1) {
            const opt = JS_GetPropertyUint32(ctx, opts, i);
            if (!jsIsException(opt) && !jsIsUndefined(opt)) {
                let kbuf: [16]u8 = [0; 16];
                const ks = std.fmt.bufPrint(kbuf[0..15], "{d}", .{i}) catch continue;
                kbuf[ks.len] = 0;
                * = JS_DefinePropertyValueStr(ctx, sel, unsafe { @ptrCast(&kbuf[0]) }, opt, JS_PROP_C_W_E);
            } else {
                if (jsIsException(opt)) clearPendingException(ctx) else JS_FreeValue(ctx, opt);
            }
        }
    }
    if (jsIsException(opts)) clearPendingException(ctx) else JS_FreeValue(ctx, opts);

    let j: u32 = new_len;
    while (j < prev_len) : (j += 1) {
        let kbuf: [16]u8 = [0; 16];
        const ks = std.fmt.bufPrint(kbuf[0..15], "{d}", .{j}) catch continue;
        kbuf[ks.len] = 0;
        const atom = JS_NewAtom(ctx, unsafe { @ptrCast(&kbuf[0]) });
        * = JS_DeleteProperty(ctx, sel, atom, 0);
        JS_FreeAtom(ctx, atom);
    }
    * = JS_DefinePropertyValueStr(ctx, sel, "_capsurfSelectIdxLen", jsInt(@as(i32, @intCast(new_len))), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
}

fn ncIsStyleOrLinkElement(ctx: *JSContext, node: JSValue): bool {
    const ln = JS_GetPropertyStr(ctx, node, "localName");
    defer JS_FreeValue(ctx, ln);
    if (ln.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const p = JS_ToCStringLen2(ctx, &len, ln, 0);
        if (p != null) {
            defer JS_FreeCString(ctx, p);
            const s = unsafe { p.?[0..len] };
            return std.ascii.eqlIgnoreCase(s, "style") || std.ascii.eqlIgnoreCase(s, "link");
        }
        return false;
    }
    const tn = JS_GetPropertyStr(ctx, node, "tagName");
    defer JS_FreeValue(ctx, tn);
    if (tn.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const p = JS_ToCStringLen2(ctx, &len, tn, 0);
        if (p != null) {
            defer JS_FreeCString(ctx, p);
            const s = unsafe { p.?[0..len] };
            return std.ascii.eqlIgnoreCase(s, "style") || std.ascii.eqlIgnoreCase(s, "link");
        }
    }
    return false;
}

fn ncInvalidateStyleSubtree(ctx: *JSContext, node: JSValue, depth: u32): bool {
    if (depth > 64 || node.tag != JS_TAG_OBJECT) return false;
    const nt = getNodeType(ctx, node);
    if (nt != ELEMENT_NODE && nt != DOCUMENT_FRAGMENT_NODE) return false;
    let found = false;
    if (nt == ELEMENT_NODE && ncIsStyleOrLinkElement(ctx, node)) {
        * = JS_SetPropertyStr(ctx, node, "_sheet", jsNull());
        found = true;
    }
    const kids = ensureChildren(ctx, node);
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLength(ctx, kids);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        if (ncInvalidateStyleSubtree(ctx, k, depth + 1)) found = true;
        JS_FreeValue(ctx, k);
    }
    return found;
}

fn ncIsNullNamespace(ctx: *JSContext, ns_v: JSValue): bool {
    if (jsIsNull(ns_v) || jsIsUndefined(ns_v)) return true;
    if (ns_v.tag != JS_TAG_STRING) return false;
    const alloc = std.heap.c_allocator;
    const ob = jsStringOrEmpty(ctx, ns_v, alloc);
    return ob.asSlice().len == 0;
}

fn ncNotifyCeAttrChanged(ctx: *JSContext, el: JSValue, name_js: JSValue, old_val_js: JSValue, new_val_js: JSValue, ns_js: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, "notifyCustomElementAttributeChanged");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    let args: [5]JSValue = [el, name_js, old_val_js, new_val_js, ns_js];
    const r = unsafe { JS_Call(ctx, fn_val, global, 5, @ptrCast(&args[0])) };
    if (jsIsException(r)) clearPendingException(ctx);
    JS_FreeValue(ctx, r);
}

fn ncHideNonceOnElement(ctx: *JSContext, el: JSValue) {
    const alloc = std.heap.c_allocator;
    const nonce_key_js = jsNewString(ctx, "nonce");
    defer JS_FreeValue(ctx, nonce_key_js);
    const empty_js = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, empty_js);

    let old_val = jsNull();
    let found = false;

    const attr_list = JS_GetPropertyStr(ctx, el, "_attrList");
    if (JS_IsArray(attr_list)) {
        const len = getArrayLength(ctx, attr_list);
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, attr_list, @as(u32, @intCast(i)));
            const item_name_v = JS_GetPropertyStr(ctx, item, "name");
            const item_ns_v = JS_GetPropertyStr(ctx, item, "namespaceURI");
            const name_ob = jsStringOrEmpty(ctx, item_name_v, alloc);
            const name_s = name_ob.asSlice();
            if (std.mem.eql(u8, name_s, "nonce") && ncIsNullNamespace(ctx, item_ns_v)) {
                const cur_v = JS_GetPropertyStr(ctx, item, "value");
                const cur_ob = jsStringOrEmpty(ctx, cur_v, alloc);
                if (cur_ob.asSlice().len > 0) {
                    if (!found) {
                        old_val = JS_DupValue(ctx, cur_v);
                        found = true;
                    }
                    * = JS_SetPropertyStr(ctx, item, "value", JS_DupValue(ctx, empty_js));
                }
                JS_FreeValue(ctx, cur_v);
            }
            JS_FreeValue(ctx, item_ns_v);
            JS_FreeValue(ctx, item_name_v);
            JS_FreeValue(ctx, item);
        }
    }
    JS_FreeValue(ctx, attr_list);

    const attrs = JS_GetPropertyStr(ctx, el, "_attrs");
    if (attrs.tag == JS_TAG_OBJECT) {
        const map_entry = callMethod1(ctx, attrs, "get", nonce_key_js);
        if (map_entry.tag == JS_TAG_OBJECT) {
            const entry_ns_v = JS_GetPropertyStr(ctx, map_entry, "namespaceURI");
            if (ncIsNullNamespace(ctx, entry_ns_v)) {
                const cur_v = JS_GetPropertyStr(ctx, map_entry, "value");
                const cur_ob = jsStringOrEmpty(ctx, cur_v, alloc);
                if (cur_ob.asSlice().len > 0) {
                    if (!found) {
                        old_val = JS_DupValue(ctx, cur_v);
                        found = true;
                    }
                    * = JS_SetPropertyStr(ctx, map_entry, "value", JS_DupValue(ctx, empty_js));
                }
                JS_FreeValue(ctx, cur_v);
            }
            JS_FreeValue(ctx, entry_ns_v);
        } else if (jsIsException(map_entry)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, map_entry);
    }
    JS_FreeValue(ctx, attrs);

    if (!found) {
        JS_FreeValue(ctx, old_val);
        return;
    }

    let desc = JSPropertyDescriptor{ flags: 0, value: jsUndefined(), getter: jsUndefined(), setter: jsUndefined() };
    const cn_atom = JS_NewAtom(ctx, "_cryptographicNonce");
    const has_cn = unsafe { JS_GetOwnProperty(ctx, &desc, el, cn_atom) };
    JS_FreeAtom(ctx, cn_atom);
    let need_set_cn = true;
    if (has_cn > 0) {
        if (desc.value.tag == JS_TAG_STRING) {
            const cn_ob = jsStringOrEmpty(ctx, desc.value, alloc);
            if (cn_ob.asSlice().len > 0) {
                need_set_cn = false;
            }
        }
        JS_FreeValue(ctx, desc.value);
        JS_FreeValue(ctx, desc.getter);
        JS_FreeValue(ctx, desc.setter);
    } else if (has_cn < 0) {
        clearPendingException(ctx);
    }
    if (need_set_cn) {
        * = JS_DefinePropertyValueStr(ctx, el, "_cryptographicNonce", JS_DupValue(ctx, old_val), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
    }

    ecSetRawAttrNoNonce(ctx, el, nonce_key_js, empty_js);
    bumpGlobalEpoch(ctx, "__capsurf_domMutationEpoch");
    bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
    ncNotifyCeAttrChanged(ctx, el, nonce_key_js, old_val, empty_js, jsNull());
    JS_FreeValue(ctx, old_val);
}

fn ncHideNoncesInSubtree(ctx: *JSContext, node: JSValue, depth: u32) {
    if (depth > 256 || node.tag != JS_TAG_OBJECT) return;
    const nt = getNodeType(ctx, node);
    if (nt != ELEMENT_NODE && nt != DOCUMENT_FRAGMENT_NODE) return;
    if (nt == ELEMENT_NODE) {
        ncHideNonceOnElement(ctx, node);
    }
    const kids = ensureChildren(ctx, node);
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLength(ctx, kids);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        ncHideNoncesInSubtree(ctx, k, depth + 1);
        JS_FreeValue(ctx, k);
    }
}

fn ncUpgradeScopedInSubtree(ctx: *JSContext, node: JSValue, depth: i32) {
    if (depth > 64 || node.tag != JS_TAG_OBJECT || jsIsNull(node)) return;
    const nt = getNodeType(ctx, node);
    if (nt == ELEMENT_NODE) {
        const has_cer_v = JS_GetPropertyStr(ctx, node, "_hasCustomElementRegistry");
        let has_explicit = false;
        if (jsIsException(has_cer_v)) {
            clearPendingException(ctx);
        } else {
            has_explicit = jsToBool(ctx, has_cer_v);
            JS_FreeValue(ctx, has_cer_v);
        }
        if (has_explicit) {
            const reg = JS_GetPropertyStr(ctx, node, "_customElementRegistry");
            if (jsIsException(reg)) {
                clearPendingException(ctx);
            } else if (reg.tag == JS_TAG_OBJECT && !jsIsNull(reg)) {
                const g = JS_GetGlobalObject(ctx);
                const gce = JS_GetPropertyStr(ctx, g, "customElements");
                const is_global = jsSameObject(reg, gce);
                JS_FreeValue(ctx, gce);
                JS_FreeValue(ctx, g);
                if (!is_global) {
                    const up_fn = JS_GetPropertyStr(ctx, reg, "upgrade");
                    if (JS_IsFunction(ctx, up_fn)) {
                        let uargs: [1]JSValue = [node];
                        const ur = unsafe { JS_Call(ctx, up_fn, reg, 1, @ptrCast(&uargs[0])) };
                        if (jsIsException(ur)) clearPendingException(ctx) else JS_FreeValue(ctx, ur);
                    }
                    JS_FreeValue(ctx, up_fn);
                }
            }
            JS_FreeValue(ctx, reg);
        }
    }
    const sr = JS_GetPropertyStr(ctx, node, "_shadowRoot");
    if (sr.tag == JS_TAG_OBJECT && !jsIsNull(sr)) {
        ncUpgradeScopedInSubtree(ctx, sr, depth + 1);
    }
    JS_FreeValue(ctx, sr);
    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (kids.tag != JS_TAG_OBJECT || getArrayLength(ctx, kids) == 0) {
        const alt = JS_GetPropertyStr(ctx, node, "_children");
        if (alt.tag == JS_TAG_OBJECT && getArrayLength(ctx, alt) > 0) {
            JS_FreeValue(ctx, kids);
            kids = alt;
        } else {
            JS_FreeValue(ctx, alt);
        }
    }
    if (kids.tag == JS_TAG_OBJECT) {
        const klen = getArrayLength(ctx, kids);
        let i: i32 = 0;
        while (i < klen) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
            ncUpgradeScopedInSubtree(ctx, k, depth + 1);
            JS_FreeValue(ctx, k);
        }
    }
    JS_FreeValue(ctx, kids);
}

fn postInsertHooks(ctx: *JSContext, parent: JSValue, child: JSValue, was_connected: bool, will_be_connected: bool, doc_changed: bool) {
    const nt = getNodeType(ctx, child);
    const alloc = std.heap.c_allocator;

    bumpGlobalEpoch(ctx, "__capsurf_domMutationEpoch");
    if (ncInvalidateStyleSubtree(ctx, child, 0)) {
        bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
    }
    if (getNodeType(ctx, parent) == ELEMENT_NODE) {
        if (ptag := getLowerTagName(ctx, parent, alloc)) {
            if (std.mem.eql(u8, ptag, "style")) {
                * = JS_SetPropertyStr(ctx, parent, "_sheet", jsNull());
                bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
            } else if (std.mem.eql(u8, ptag, "select")) {
                syncSelectIndexedProps(ctx, parent);
            }
        }
    }

    const defer_depth = getGlobalInt(ctx, "__capsurf_deferPostInsertionDepth");
    if (defer_depth <= 0) {
        callGlobal1(ctx, "executeConnectedScripts", child);
        if (will_be_connected && (!was_connected || doc_changed)) {
            callGlobal1(ctx, "notifyConnectedCustomElements", child);
            ncUpgradeScopedInSubtree(ctx, child, 0);
        } else {
            callGlobal1(ctx, "__capsurf_syncFaceState", child);
        }
        if (will_be_connected || nodeIsConnected(ctx, child)) {
            ncHideNoncesInSubtree(ctx, child, 0);
        }
        if (nt == ELEMENT_NODE && nodeIsConnected(ctx, child)) {
            if (tag := getLowerTagName(ctx, child, alloc)) {
                if (std.mem.eql(u8, tag, "iframe") || std.mem.eql(u8, tag, "frame") ||
                    std.mem.eql(u8, tag, "embed") || std.mem.eql(u8, tag, "object")) {
                    callGlobal1(ctx, "__capsurf_on_iframe_connected", child);
                }
            }
        }
    }

    const sr = JS_GetPropertyStr(ctx, parent, "_shadowRoot");
    if (jsToBool(ctx, sr)) {
        callGlobal1(ctx, "__capsurf_scheduleSlotChange", parent);
    } else {
        ncNotifySlotTreeMutation(ctx, parent, child);
    }
    JS_FreeValue(ctx, sr);

    markDocumentIdDirty(ctx, parent);

    if (nodeIsConnected(ctx, parent) && nt == ELEMENT_NODE) {
        callGlobal0(ctx, "__capsurf_syncNamedGlobals");
    }
}

fn ncAddPendingSlotToHost(ctx: *JSContext, host: JSValue, slot_el: JSValue) {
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
            clearPendingException(ctx);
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
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    }
}

fn ncCollectSlotsInSubtreeForHost(ctx: *JSContext, node: JSValue, host: JSValue, depth: u32): bool {
    if (depth > 32 || node.tag != JS_TAG_OBJECT) return false;
    const nt = getNodeType(ctx, node);
    if (nt != ELEMENT_NODE && nt != DOCUMENT_FRAGMENT_NODE) return false;
    let found = false;
    if (nt == ELEMENT_NODE) {
        const alloc = std.heap.c_allocator;
        if (tag := getLowerTagName(ctx, node, alloc)) {
            const is_slot = std.mem.eql(u8, tag, "slot");
            if (is_slot) {
                ncAddPendingSlotToHost(ctx, host, node);
                found = true;
            }
        }
    }
    const kids = JS_GetPropertyStr(ctx, node, "childNodes");
    defer JS_FreeValue(ctx, kids);
    if (kids.tag == JS_TAG_OBJECT) {
        const lv = JS_GetPropertyStr(ctx, kids, "length");
        let len: i32 = 0;
        * = unsafe { JS_ToInt32(ctx, &len, lv) };
        JS_FreeValue(ctx, lv);
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
            if (ncCollectSlotsInSubtreeForHost(ctx, k, host, depth + 1)) found = true;
            JS_FreeValue(ctx, k);
        }
    }
    return found;
}

fn ncNotifySlotTreeMutation(ctx: *JSContext, parent: JSValue, child: JSValue) {
    const rn = callMethod0(ctx, parent, "getRootNode");
    defer JS_FreeValue(ctx, rn);
    if (rn.tag != JS_TAG_OBJECT || getNodeType(ctx, rn) != DOCUMENT_FRAGMENT_NODE) return;
    const host = JS_GetPropertyStr(ctx, rn, "host");
    defer JS_FreeValue(ctx, host);
    if (host.tag != JS_TAG_OBJECT) return;

    let need_schedule = false;
    if (getNodeType(ctx, parent) == ELEMENT_NODE) {
        const alloc = std.heap.c_allocator;
        if (ptag := getLowerTagName(ctx, parent, alloc)) {
            const is_slot = std.mem.eql(u8, ptag, "slot");
            if (is_slot) {
                // Fallback content added/removed on a <slot>: mark this slot and any enclosing ancestor <slot>s dirty.
                let cur = JS_DupValue(ctx, parent);
                let hops: u32 = 0;
                while (cur.tag == JS_TAG_OBJECT && hops < 32) : (hops += 1) {
                    if (getNodeType(ctx, cur) == ELEMENT_NODE) {
                        if (ctag := getLowerTagName(ctx, cur, alloc)) {
                            const cur_is_slot = std.mem.eql(u8, ctag, "slot");
                            if (cur_is_slot) {
                                * = JS_SetPropertyStr(ctx, cur, "_slotchangeDirty", jsBool(true));
                                need_schedule = true;
                            }
                        }
                    }
                    const next_p = JS_GetPropertyStr(ctx, cur, "parentNode");
                    JS_FreeValue(ctx, cur);
                    cur = next_p;
                }
                JS_FreeValue(ctx, cur);
            }
        }
    }
    if (ncCollectSlotsInSubtreeForHost(ctx, child, host, 0)) {
        need_schedule = true;
    }
    if (need_schedule) {
        callGlobal1(ctx, "__capsurf_scheduleSlotChange", host);
    }
}

fn detachChildInternal(ctx: *JSContext, parent: JSValue, child: JSValue, suppress_lifecycle: bool): JSValue {
    let s = getNodeCoreState(ctx);
    const was_connected = nodeIsConnected(ctx, child);
    const children = ensureChildren(ctx, parent);
    defer JS_FreeValue(ctx, children);

    const idx = arrayIndexOf(ctx, children, child);
    if (idx == -1) {
        return throwDomErrorWithCode(ctx, "Failed to execute 'removeChild' on 'Node': The node to be removed is not a child of this node.", "NotFoundError", 8);
    }

    const prev_sib = if (idx > 0) JS_GetPropertyUint32(ctx, children, @as(u32, @intCast(idx - 1))) else jsNull();
    defer JS_FreeValue(ctx, prev_sib);
    const next_sib = if (idx + 1 < getArrayLength(ctx, children)) JS_GetPropertyUint32(ctx, children, @as(u32, @intCast(idx + 1))) else jsNull();
    defer JS_FreeValue(ctx, next_sib);

    callGlobal3(ctx, "__capsurf_rangeOnNodeRemoved", parent, child, jsInt(idx));
    arrayRemoveAt(ctx, children, idx);
    * = JS_DefinePropertyValueStr(ctx, child, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (getNodeType(ctx, child) == DOCUMENT_TYPE_NODE) {
        * = JS_SetPropertyStr(ctx, child, "_capsurfDtNormalized", jsBool(true));
        if (getNodeType(ctx, parent) == DOCUMENT_NODE) {
            const cur_dt = JS_GetPropertyStr(ctx, parent, "_doctype");
            if (jsSameObject(cur_dt, child)) {
                * = JS_SetPropertyStr(ctx, parent, "_doctype", jsNull());
            }
            JS_FreeValue(ctx, cur_dt);
        }
    }

    if (s != null && JS_IsFunction(ctx, s.?.native_el_remove_child)) {
        let args: [1]JSValue = [child];
        const r = unsafe { JS_Call(ctx, s.?.native_el_remove_child, parent, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) clearPendingException(ctx);
        JS_FreeValue(ctx, r);
    }

    if (getNodeType(ctx, parent) == ELEMENT_NODE) {
        const p_tag_v = JS_GetPropertyStr(ctx, parent, "tagName");
        if (!jsIsUndefined(p_tag_v) && !jsIsNull(p_tag_v)) {
            let p_len: usize = 0;
            const p_ptr = unsafe { JS_ToCStringLen2(ctx, &p_len, p_tag_v, 0) };
            if (p_ptr != null) {
                const is_ta = (p_len == 8 && std.ascii.eqlIgnoreCase(unsafe { p_ptr.?[0..p_len] }, "textarea"));
                JS_FreeCString(ctx, p_ptr);
                if (is_ta) {
                    const kids_len = getArrayLength(ctx, children);
                    if (kids_len == 0 && s != null && JS_IsFunction(ctx, s.?.native_el_set_text_content)) {
                        const sup_prev = pushSuppressTarget(ctx, parent);
                        const empty_js = jsNewString(ctx, "");
                        let targs: [1]JSValue = [empty_js];
                        const r = unsafe { JS_Call(ctx, s.?.native_el_set_text_content, parent, 1, @ptrCast(&targs[0])) };
                        if (jsIsException(r)) clearPendingException(ctx);
                        JS_FreeValue(ctx, r);
                        JS_FreeValue(ctx, empty_js);
                        popSuppressTarget(ctx, parent, sup_prev);
                    }
                    const dirty_v = JS_GetPropertyStr(ctx, parent, "_valueDirty");
                    const is_dirty = jsToBool(ctx, dirty_v);
                    JS_FreeValue(ctx, dirty_v);
                    if (!is_dirty) {
                        const val_v = JS_GetPropertyStr(ctx, parent, "value");
                        const len_v = JS_GetPropertyStr(ctx, val_v, "length");
                        let new_len: i32 = 0;
                        * = unsafe { JS_ToInt32(ctx, &new_len, len_v) };
                        JS_FreeValue(ctx, len_v);
                        JS_FreeValue(ctx, val_v);
                        if (kids_len == 0 || new_len < 0) new_len = 0;
                        const ss_v = JS_GetPropertyStr(ctx, parent, "_selectionStart");
                        const se_v = JS_GetPropertyStr(ctx, parent, "_selectionEnd");
                        let cur_ss: i32 = 0;
                        let cur_se: i32 = 0;
                        * = unsafe { JS_ToInt32(ctx, &cur_ss, ss_v) };
                        * = unsafe { JS_ToInt32(ctx, &cur_se, se_v) };
                        JS_FreeValue(ctx, ss_v);
                        JS_FreeValue(ctx, se_v);
                        if (new_len == 0 || cur_ss > new_len) {
                            * = JS_SetPropertyStr(ctx, parent, "_selectionStart", jsInt(new_len));
                        }
                        if (new_len == 0 || cur_se > new_len) {
                            * = JS_SetPropertyStr(ctx, parent, "_selectionEnd", jsInt(new_len));
                        }
                    }
                }
            }
        }
        JS_FreeValue(ctx, p_tag_v);
    }

    if (!suppress_lifecycle) {
        if (was_connected && getNodeType(ctx, child) == ELEMENT_NODE) {
            const c_tag_v = JS_GetPropertyStr(ctx, child, "tagName");
            if (!jsIsUndefined(c_tag_v) && !jsIsNull(c_tag_v)) {
                let c_len: usize = 0;
                const c_ptr = unsafe { JS_ToCStringLen2(ctx, &c_len, c_tag_v, 0) };
                if (c_ptr != null) {
                    const c_tag = unsafe { c_ptr.?[0..c_len] };
                    const is_frame = (c_len == 6 && std.ascii.eqlIgnoreCase(c_tag, "iframe")) || (c_len == 5 && std.ascii.eqlIgnoreCase(c_tag, "frame"));
                    JS_FreeCString(ctx, c_ptr);
                    if (is_frame) {
                        callGlobal1(ctx, "__capsurf_on_iframe_disconnected", child);
                    }
                }
            }
            JS_FreeValue(ctx, c_tag_v);
        }
        callGlobal1(ctx, "markDetachedIframeContentWindow", child);
    }

    const rec = createMutationRecord(ctx, "childList", parent);
    if (rec.tag == JS_TAG_OBJECT) {
        if (mr := getMutationRecordData(ctx, rec)) {
            arrayPush(ctx, mr.removed_nodes, child);
            JS_FreeValue(ctx, mr.previous_sibling);
            mr.previous_sibling = JS_DupValue(ctx, prev_sib);
            JS_FreeValue(ctx, mr.next_sibling);
            mr.next_sibling = JS_DupValue(ctx, next_sib);
        }
        notifyMutation(ctx, rec);
    }
    JS_FreeValue(ctx, rec);

    const sr = JS_GetPropertyStr(ctx, parent, "_shadowRoot");
    if (jsToBool(ctx, sr)) {
        callGlobal1(ctx, "__capsurf_scheduleSlotChange", parent);
    } else {
        ncNotifySlotTreeMutation(ctx, parent, child);
    }
    JS_FreeValue(ctx, sr);

    bumpGlobalEpoch(ctx, "__capsurf_domMutationEpoch");
    if (ncInvalidateStyleSubtree(ctx, child, 0)) {
        bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
    }
    if (getNodeType(ctx, parent) == ELEMENT_NODE) {
        const alloc = std.heap.c_allocator;
        if (ptag := getLowerTagName(ctx, parent, alloc)) {
            if (std.mem.eql(u8, ptag, "style")) {
                * = JS_SetPropertyStr(ctx, parent, "_sheet", jsNull());
                bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
            } else if (std.mem.eql(u8, ptag, "select")) {
                syncSelectIndexedProps(ctx, parent);
            }
        }
    }

    if (!suppress_lifecycle && was_connected) {
        const g_ce_dc = JS_GetGlobalObject(ctx);
        const rq_dc = JS_GetPropertyStr(ctx, g_ce_dc, "__capsurf_ce_rq");
        const has_rq_dc = rq_dc.tag == JS_TAG_OBJECT;
        if (has_rq_dc) {
            const pf = JS_GetPropertyStr(ctx, rq_dc, "push");
            if (JS_IsFunction(ctx, pf)) {
                let d0: [1]JSValue = [jsUndefined()];
                const pr = unsafe { JS_Call(ctx, pf, rq_dc, 0, @ptrCast(&d0[0])) };
                if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
            }
            JS_FreeValue(ctx, pf);
        }
        defer {
            if (has_rq_dc) {
                const pp = JS_GetPropertyStr(ctx, rq_dc, "pop");
                if (JS_IsFunction(ctx, pp)) {
                    let d1: [1]JSValue = [jsUndefined()];
                    const ppr = unsafe { JS_Call(ctx, pp, rq_dc, 0, @ptrCast(&d1[0])) };
                    if (jsIsException(ppr)) clearPendingException(ctx) else JS_FreeValue(ctx, ppr);
                }
                JS_FreeValue(ctx, pp);
            }
            JS_FreeValue(ctx, rq_dc);
            JS_FreeValue(ctx, g_ce_dc);
        }
        callGlobal1(ctx, "notifyDisconnectedCustomElements", child);
    } else if (!suppress_lifecycle) {
        callGlobal1(ctx, "__capsurf_syncFaceState", child);
    }
    markDocumentIdDirty(ctx, parent);
    if (was_connected && getNodeType(ctx, child) == ELEMENT_NODE) {
        callGlobal0(ctx, "__capsurf_syncNamedGlobals");
    }
    return JS_DupValue(ctx, child);
}

fn detachFromExistingParent(ctx: *JSContext, parent: JSValue, child: JSValue) {
    const owner_frag = JS_GetPropertyStr(ctx, child, "_ownerFragment");
    if (owner_frag.tag == JS_TAG_OBJECT && !jsSameObject(owner_frag, parent)) {
        const res = detachChildInternal(ctx, owner_frag, child, true);
        if (jsIsException(res)) clearPendingException(ctx);
        JS_FreeValue(ctx, res);
        * = JS_SetPropertyStr(ctx, child, "_ownerFragment", jsNull());
    }
    JS_FreeValue(ctx, owner_frag);

    const cur_parent = JS_GetPropertyStr(ctx, child, "parentNode");
    if (cur_parent.tag == JS_TAG_OBJECT) {
        const res = detachChildInternal(ctx, cur_parent, child, true);
        if (jsIsException(res)) clearPendingException(ctx);
        JS_FreeValue(ctx, res);
    }
    JS_FreeValue(ctx, cur_parent);
    * = JS_SetPropertyStr(ctx, child, "_capsurf_disconnected", jsBool(false));
}

fn checkHierarchyAncestor(ctx: *JSContext, parent: JSValue, child: JSValue, method_name: []const u8): bool {
    let anc = JS_DupValue(ctx, parent);
    let guard: i32 = 0;
    while (anc.tag == JS_TAG_OBJECT && guard < 100000) : (guard += 1) {
        if (jsSameObject(anc, child)) {
            JS_FreeValue(ctx, anc);
            let buf: [160]u8 = undefined;
            const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': The new child element contains the parent.", .{method_name}) catch "HierarchyRequestError";
            * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
            return false;
        }
        const next = JS_GetPropertyStr(ctx, anc, "parentNode");
        JS_FreeValue(ctx, anc);
        anc = next;
    }
    JS_FreeValue(ctx, anc);
    return true;
}

fn validateInsertionTypes(ctx: *JSContext, parent_nt: i32, child_nt: i32, method_name: []const u8): bool {
    let buf: [192]u8 = undefined;
    if (parent_nt != ELEMENT_NODE && parent_nt != DOCUMENT_NODE && parent_nt != DOCUMENT_FRAGMENT_NODE) {
        const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': This node type does not support this method.", .{method_name}) catch "HierarchyRequestError";
        * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
        return false;
    }
    if (child_nt != DOCUMENT_FRAGMENT_NODE && child_nt != DOCUMENT_TYPE_NODE &&
        child_nt != ELEMENT_NODE && child_nt != TEXT_NODE &&
        child_nt != PROCESSING_INSTRUCTION_NODE && child_nt != COMMENT_NODE &&
        child_nt != CDATA_SECTION_NODE)
    {
        const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': Nodes of this type cannot be inserted.", .{method_name}) catch "HierarchyRequestError";
        * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
        return false;
    }
    if (child_nt == DOCUMENT_TYPE_NODE && parent_nt != DOCUMENT_NODE) {
        const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': Nodes of type '#documentType' may not be inserted inside non-document nodes.", .{method_name}) catch "HierarchyRequestError";
        * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
        return false;
    }
    if (child_nt == TEXT_NODE && parent_nt == DOCUMENT_NODE) {
        const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': Nodes of type '#text' may not be inserted inside nodes of type '#document'.", .{method_name}) catch "HierarchyRequestError";
        * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
        return false;
    }
    return true;
}

fn validateDocumentPreInsertion(
    ctx: *JSContext,
    parent: JSValue,
    new_child: JSValue,
    ref_child: JSValue,
    exclude_child: JSValue,
    method_name: []const u8,
): bool {
    let buf: [192]u8 = undefined;
    const child_nt = getNodeType(ctx, new_child);
    let adds_element = false;
    let adds_doctype = false;

    if (child_nt == DOCUMENT_FRAGMENT_NODE) {
        const frag_kids = ensureChildren(ctx, new_child);
        defer JS_FreeValue(ctx, frag_kids);
        const f_len = getArrayLength(ctx, frag_kids);
        let elem_count: i32 = 0;
        let fi: i32 = 0;
        while (fi < f_len) : (fi += 1) {
            const fk = JS_GetPropertyUint32(ctx, frag_kids, @as(u32, @intCast(fi)));
            const fnt = getNodeType(ctx, fk);
            JS_FreeValue(ctx, fk);
            if (fnt == TEXT_NODE) {
                const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': Nodes of type '#text' may not be inserted inside nodes of type '#document'.", .{method_name}) catch "HierarchyRequestError";
                * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
                return false;
            }
            if (fnt == ELEMENT_NODE) {
                elem_count += 1;
                if (elem_count > 1) {
                    const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': Only one element on document allowed.", .{method_name}) catch "HierarchyRequestError";
                    * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
                    return false;
                }
            }
        }
        adds_element = elem_count == 1;
    } else if (child_nt == ELEMENT_NODE) {
        adds_element = true;
    } else if (child_nt == DOCUMENT_TYPE_NODE) {
        adds_doctype = true;
    } else {
        return true;
    }

    if (!adds_element && !adds_doctype) return true;

    const kids = ensureChildren(ctx, parent);
    defer JS_FreeValue(ctx, kids);
    const klen = getArrayLength(ctx, kids);
    const ref_idx = if (ref_child.tag == JS_TAG_OBJECT) arrayIndexOf(ctx, kids, ref_child) else -1;
    const excl_idx = if (exclude_child.tag == JS_TAG_OBJECT) arrayIndexOf(ctx, kids, exclude_child) else -1;
    const pivot_idx = if (ref_idx >= 0) ref_idx else excl_idx;

    let has_other_element = false;
    let has_other_doctype = false;
    let has_doctype_following = false;
    let has_element_preceding = false;

    let i: i32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        const is_excl = exclude_child.tag == JS_TAG_OBJECT && jsSameObject(k, exclude_child);
        const k_nt = getNodeType(ctx, k);
        JS_FreeValue(ctx, k);
        if (is_excl) continue;
        if (k_nt == ELEMENT_NODE) {
            has_other_element = true;
            if (pivot_idx >= 0 && i < pivot_idx) {
                has_element_preceding = true;
            }
        } else if (k_nt == DOCUMENT_TYPE_NODE) {
            has_other_doctype = true;
            if (pivot_idx >= 0 && i > pivot_idx) {
                has_doctype_following = true;
            }
        }
    }

    if (adds_element) {
        if (has_other_element) {
            const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': Only one element on document allowed.", .{method_name}) catch "HierarchyRequestError";
            * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
            return false;
        }
        if (ref_child.tag == JS_TAG_OBJECT && getNodeType(ctx, ref_child) == DOCUMENT_TYPE_NODE) {
            const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': Cannot insert an element before a doctype.", .{method_name}) catch "HierarchyRequestError";
            * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
            return false;
        }
        if (has_doctype_following) {
            const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': Cannot insert an element before a doctype.", .{method_name}) catch "HierarchyRequestError";
            * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
            return false;
        }
    }

    if (adds_doctype) {
        if (has_other_doctype) {
            const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': Only one doctype on document allowed.", .{method_name}) catch "HierarchyRequestError";
            * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
            return false;
        }
        if (has_element_preceding || (pivot_idx < 0 && has_other_element)) {
            const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on 'Node': Cannot insert a doctype after an element.", .{method_name}) catch "HierarchyRequestError";
            * = throwDomErrorWithCode(ctx, msg, "HierarchyRequestError", 3);
            return false;
        }
    }

    return true;
}

// ============================================================================
// Node.prototype Core Methods
// ============================================================================

fn docDoctypeOffsetShift(ctx: *JSContext, parent: JSValue, parent_nt: i32, kids: JSValue): i32 {
    if (parent_nt != DOCUMENT_NODE) return 0;
    const is_js_doc = JS_GetPropertyStr(ctx, parent, "_isJsDocument");
    const is_js_doc_b = jsToBool(ctx, is_js_doc);
    JS_FreeValue(ctx, is_js_doc);
    if (is_js_doc_b) return 0;
    const dt = JS_GetPropertyStr(ctx, parent, "doctype");
    defer JS_FreeValue(ctx, dt);
    if (dt.tag != JS_TAG_OBJECT) return 0;
    if (arrayIndexOf(ctx, kids, dt) >= 0) return 0;
    const dt_norm = JS_GetPropertyStr(ctx, dt, "_capsurfDtNormalized");
    const is_norm = jsToBool(ctx, dt_norm);
    JS_FreeValue(ctx, dt_norm);
    if (is_norm) {
        const dt_pn = JS_GetPropertyStr(ctx, dt, "parentNode");
        const attached = jsSameObject(dt_pn, parent);
        JS_FreeValue(ctx, dt_pn);
        if (!attached) return 0;
    }
    return 1;
}

@c fn qjs_node_append_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'appendChild' on 'Node': 1 argument required, but only 0 present.");
    }
    const child = unsafe { argv[0] };
    if (!isGenuineNode(ctx, child)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'appendChild' on 'Node': parameter 1 is not of type 'Node'.");
    }
    const parent_nt = getNodeType(ctx, this_val);
    const child_nt = getNodeType(ctx, child);
    if (!validateInsertionTypes(ctx, parent_nt, child_nt, "appendChild")) return jsException();
    if (!checkHierarchyAncestor(ctx, this_val, child, "appendChild")) return jsException();
    if (parent_nt == DOCUMENT_NODE) {
        if (!validateDocumentPreInsertion(ctx, this_val, child, jsNull(), jsNull(), "appendChild")) return jsException();
    }

    if (child_nt == DOCUMENT_FRAGMENT_NODE) {
        const frag_kids = ensureChildren(ctx, child);
        defer JS_FreeValue(ctx, frag_kids);
        const klen = getArrayLength(ctx, frag_kids);
        const alloc = std.heap.c_allocator;
        let saved = ManagedVec<JSValue>.init(alloc);
        defer {
            for (k of saved.items) JS_FreeValue(ctx, k);
            saved.deinit();
        }
        let ki: i32 = 0;
        while (ki < klen) : (ki += 1) {
            saved.push(JS_GetPropertyUint32(ctx, frag_kids, @as(u32, @intCast(ki)))) catch {};
        }

        const append_kids = ensureChildren(ctx, this_val);
        defer JS_FreeValue(ctx, append_kids);
        const prev_len = getArrayLength(ctx, append_kids);
        const prev_sib = if (prev_len > 0) JS_GetPropertyUint32(ctx, append_kids, @as(u32, @intCast(prev_len - 1))) else jsNull();
        defer JS_FreeValue(ctx, prev_sib);

        const will_be_conn = nodeIsConnected(ctx, this_val);
        const sup_parent = pushSuppressTarget(ctx, this_val);
        const sup_frag = pushSuppressTarget(ctx, child);
        const prev_depth = getGlobalInt(ctx, "__capsurf_deferPostInsertionDepth");
        setGlobalInt(ctx, "__capsurf_deferPostInsertionDepth", prev_depth + 1);
        for (k of saved.items) {
            let a: [1]JSValue = [k];
            const r = qjs_node_append_child(ctx, this_val, 1, unsafe { @ptrCast(&a[0]) });
            if (jsIsException(r)) {
                setGlobalInt(ctx, "__capsurf_deferPostInsertionDepth", prev_depth);
                popSuppressTarget(ctx, child, sup_frag);
                popSuppressTarget(ctx, this_val, sup_parent);
                return r;
            }
            JS_FreeValue(ctx, r);
        }
        * = JS_SetPropertyStr(ctx, frag_kids, "length", jsInt(0));
        setGlobalInt(ctx, "__capsurf_deferPostInsertionDepth", prev_depth);
        popSuppressTarget(ctx, child, sup_frag);
        popSuppressTarget(ctx, this_val, sup_parent);

        if (saved.items.len > 0) {
            const rem_rec = createMutationRecord(ctx, "childList", child);
            if (rem_rec.tag == JS_TAG_OBJECT) {
                if (mr := getMutationRecordData(ctx, rem_rec)) {
                    for (k of saved.items) arrayPush(ctx, mr.removed_nodes, k);
                }
                notifyMutation(ctx, rem_rec);
            }
            JS_FreeValue(ctx, rem_rec);

            const rec = createMutationRecord(ctx, "childList", this_val);
            if (rec.tag == JS_TAG_OBJECT) {
                if (mr := getMutationRecordData(ctx, rec)) {
                    for (k of saved.items) arrayPush(ctx, mr.added_nodes, k);
                    JS_FreeValue(ctx, mr.previous_sibling);
                    mr.previous_sibling = JS_DupValue(ctx, prev_sib);
                }
                notifyMutation(ctx, rec);
            }
            JS_FreeValue(ctx, rec);
        }

        if (prev_depth == 0) {
            for (k of saved.items) {
                callGlobal1(ctx, "executeConnectedScripts", k);
            }
            for (k of saved.items) {
                if (will_be_conn) {
                    callGlobal1(ctx, "notifyConnectedCustomElements", k);
                    ncUpgradeScopedInSubtree(ctx, k, 0);
                }
                if (getNodeType(ctx, k) == ELEMENT_NODE && nodeIsConnected(ctx, k)) {
                    if (tag := getLowerTagName(ctx, k, alloc)) {
                        if (std.mem.eql(u8, tag, "iframe") || std.mem.eql(u8, tag, "frame") ||
                            std.mem.eql(u8, tag, "embed") || std.mem.eql(u8, tag, "object")) {
                            callGlobal1(ctx, "__capsurf_on_iframe_connected", k);
                        }
                    }
                }
            }
        }
        return JS_DupValue(ctx, child);
    }

    const old_doc = getOwnerDocOrNull(ctx, child);
    defer JS_FreeValue(ctx, old_doc);
    const new_doc = getEffectiveNewDoc(ctx, this_val);
    defer JS_FreeValue(ctx, new_doc);
    const was_connected = nodeIsConnected(ctx, child);
    const will_be_connected = nodeIsConnected(ctx, this_val);
    const doc_changed = old_doc.tag == JS_TAG_OBJECT && new_doc.tag == JS_TAG_OBJECT && !jsSameObject(old_doc, new_doc);

    const g_ce_ac = JS_GetGlobalObject(ctx);
    const rq_ac = JS_GetPropertyStr(ctx, g_ce_ac, "__capsurf_ce_rq");
    const has_rq_ac = rq_ac.tag == JS_TAG_OBJECT;
    if (has_rq_ac) {
        const pf = JS_GetPropertyStr(ctx, rq_ac, "push");
        if (JS_IsFunction(ctx, pf)) {
            let d0: [1]JSValue = [jsUndefined()];
            const pr = unsafe { JS_Call(ctx, pf, rq_ac, 0, @ptrCast(&d0[0])) };
            if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
        }
        JS_FreeValue(ctx, pf);
    }
    defer {
        if (has_rq_ac) {
            const pp = JS_GetPropertyStr(ctx, rq_ac, "pop");
            if (JS_IsFunction(ctx, pp)) {
                let d1: [1]JSValue = [jsUndefined()];
                const ppr = unsafe { JS_Call(ctx, pp, rq_ac, 0, @ptrCast(&d1[0])) };
                if (jsIsException(ppr)) clearPendingException(ctx) else JS_FreeValue(ctx, ppr);
            }
            JS_FreeValue(ctx, pp);
        }
        JS_FreeValue(ctx, rq_ac);
        JS_FreeValue(ctx, g_ce_ac);
    }

    detachFromExistingParent(ctx, this_val, child);
    if (was_connected && (!will_be_connected || doc_changed)) {
        callGlobal1(ctx, "notifyDisconnectedCustomElements", child);
    }
    if (doc_changed) {
        callGlobal3(ctx, "adoptSubtreeOnInsert", child, old_doc, new_doc);
    }

    const doc_to_set = if (new_doc.tag == JS_TAG_OBJECT) new_doc else this_val;
    * = JS_DefinePropertyValueStr(ctx, child, "_parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, child, "ownerDocument", JS_DupValue(ctx, doc_to_set), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (parent_nt == DOCUMENT_NODE && child_nt == DOCUMENT_TYPE_NODE) {
        * = JS_SetPropertyStr(ctx, child, "_capsurfDtNormalized", jsBool(true));
        * = JS_SetPropertyStr(ctx, this_val, "_doctype", JS_DupValue(ctx, child));
    }

    const append_kids = ensureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, append_kids);
    const prev_len = getArrayLength(ctx, append_kids);
    const range_ins_idx = prev_len + docDoctypeOffsetShift(ctx, this_val, parent_nt, append_kids);
    const prev_sib = if (prev_len > 0) JS_GetPropertyUint32(ctx, append_kids, @as(u32, @intCast(prev_len - 1))) else jsNull();
    defer JS_FreeValue(ctx, prev_sib);

    if (isParsedNode(ctx, child)) {
        if (child_nt == ELEMENT_NODE) {
            const ck = JS_GetPropertyStr(ctx, child, "_children");
            if (!JS_IsArray(ck)) {
                * = JS_SetPropertyStr(ctx, child, "_children", JS_NewArray(ctx));
            }
            JS_FreeValue(ctx, ck);
        }
        arrayPush(ctx, append_kids, child);
        if (g_suppress_range_insert_depth == 0) {
            callGlobal3(ctx, "__capsurf_rangeOnNodeInserted", this_val, jsInt(range_ins_idx), jsInt(1));
        }
        if (getGlobalInt(ctx, "__capsurf_deferPostInsertionDepth") <= 0) {
            callGlobal1(ctx, "executeConnectedScripts", child);
            if (will_be_connected && (!was_connected || doc_changed)) {
                callGlobal1(ctx, "notifyConnectedCustomElements", child);
                ncUpgradeScopedInSubtree(ctx, child, 0);
            }
        }
        return JS_DupValue(ctx, child);
    }

    arrayPush(ctx, append_kids, child);
    if (g_suppress_range_insert_depth == 0) {
        callGlobal3(ctx, "__capsurf_rangeOnNodeInserted", this_val, jsInt(range_ins_idx), jsInt(1));
    }

    let native_handled = false;
    let s = getNodeCoreState(ctx);
    if (s != null && JS_IsFunction(ctx, s.?.native_el_append_child)) {
        let args: [1]JSValue = [child];
        const r = unsafe { JS_Call(ctx, s.?.native_el_append_child, this_val, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) {
            clearPendingException(ctx);
        } else if (!jsIsUndefined(r) && !jsIsNull(r)) {
            native_handled = true;
        }
        JS_FreeValue(ctx, r);
    }
    if (!native_handled && parent_nt == DOCUMENT_FRAGMENT_NODE) {
        const this_nid = getNodeId(ctx, this_val);
        if (this_nid > 0) {
            callGlobal2(ctx, "__capsurf_node_append_child", this_val, child);
        }
    }

    const rec = createMutationRecord(ctx, "childList", this_val);
    if (rec.tag == JS_TAG_OBJECT) {
        if (mr := getMutationRecordData(ctx, rec)) {
            arrayPush(ctx, mr.added_nodes, child);
            JS_FreeValue(ctx, mr.previous_sibling);
            mr.previous_sibling = JS_DupValue(ctx, prev_sib);
        }
        notifyMutation(ctx, rec);
    }
    JS_FreeValue(ctx, rec);

    postInsertHooks(ctx, this_val, child, was_connected, will_be_connected, doc_changed);
    return JS_DupValue(ctx, child);
}

@c fn qjs_node_insert_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': 2 arguments required.");
    }
    const new_child = unsafe { argv[0] };
    const ref_child = unsafe { argv[1] };
    if (!isGenuineNode(ctx, new_child)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': parameter 1 is not of type 'Node'.");
    }
    if (!jsIsNull(ref_child) && !jsIsUndefined(ref_child) && !isGenuineNode(ctx, ref_child)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': parameter 2 is not of type 'Node'.");
    }
    const parent_nt = getNodeType(ctx, this_val);
    const child_nt = getNodeType(ctx, new_child);
    if (parent_nt != ELEMENT_NODE && parent_nt != DOCUMENT_NODE && parent_nt != DOCUMENT_FRAGMENT_NODE) {
        return throwDomErrorWithCode(ctx, "Failed to execute 'insertBefore' on 'Node': This node type does not support this method.", "HierarchyRequestError", 3);
    }
    if (!checkHierarchyAncestor(ctx, this_val, new_child, "insertBefore")) return jsException();

    const children = ensureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, children);
    if (!jsIsNull(ref_child) && !jsIsUndefined(ref_child)) {
        const ref_idx = arrayIndexOf(ctx, children, ref_child);
        const ref_parent = JS_GetPropertyStr(ctx, ref_child, "parentNode");
        const is_child = ref_idx != -1 || jsSameObject(ref_parent, this_val);
        JS_FreeValue(ctx, ref_parent);
        if (!is_child) {
            return throwDomErrorWithCode(ctx, "Failed to execute 'insertBefore' on 'Node': The node before which the new node is to be inserted is not a child of this node.", "NotFoundError", 8);
        }
    }

    if (!validateInsertionTypes(ctx, parent_nt, child_nt, "insertBefore")) return jsException();
    if (parent_nt == DOCUMENT_NODE) {
        if (!validateDocumentPreInsertion(ctx, this_val, new_child, ref_child, jsNull(), "insertBefore")) return jsException();
    }

    if (jsIsNull(ref_child) || jsIsUndefined(ref_child)) {
        let a: [1]JSValue = [new_child];
        return qjs_node_append_child(ctx, this_val, 1, unsafe { @ptrCast(&a[0]) });
    }

    if (jsSameObject(new_child, ref_child)) {
        return JS_DupValue(ctx, new_child);
    }

    const idx = arrayIndexOf(ctx, children, ref_child);
    if (idx == -1) {
        return throwDomErrorWithCode(ctx, "NotFoundError: Node was not found", "NotFoundError", 8);
    }

    if (child_nt == DOCUMENT_FRAGMENT_NODE) {
        const frag_kids = ensureChildren(ctx, new_child);
        defer JS_FreeValue(ctx, frag_kids);
        const klen = getArrayLength(ctx, frag_kids);
        const alloc = std.heap.c_allocator;
        let saved = ManagedVec<JSValue>.init(alloc);
        defer {
            for (k of saved.items) JS_FreeValue(ctx, k);
            saved.deinit();
        }
        let ki: i32 = 0;
        while (ki < klen) : (ki += 1) {
            saved.push(JS_GetPropertyUint32(ctx, frag_kids, @as(u32, @intCast(ki)))) catch {};
        }

        const prev_sib = if (idx > 0) JS_GetPropertyUint32(ctx, children, @as(u32, @intCast(idx - 1))) else jsNull();
        defer JS_FreeValue(ctx, prev_sib);
        const will_be_conn = nodeIsConnected(ctx, this_val);

        const sup_prev = pushSuppressTarget(ctx, this_val);
        const sup_frag = pushSuppressTarget(ctx, new_child);
        const prev_depth = getGlobalInt(ctx, "__capsurf_deferPostInsertionDepth");
        setGlobalInt(ctx, "__capsurf_deferPostInsertionDepth", prev_depth + 1);
        for (k of saved.items) {
            let a: [2]JSValue = [k, ref_child];
            const r = qjs_node_insert_before(ctx, this_val, 2, unsafe { @ptrCast(&a[0]) });
            if (jsIsException(r)) {
                setGlobalInt(ctx, "__capsurf_deferPostInsertionDepth", prev_depth);
                popSuppressTarget(ctx, new_child, sup_frag);
                popSuppressTarget(ctx, this_val, sup_prev);
                return r;
            }
            JS_FreeValue(ctx, r);
        }
        setGlobalInt(ctx, "__capsurf_deferPostInsertionDepth", prev_depth);
        popSuppressTarget(ctx, new_child, sup_frag);
        popSuppressTarget(ctx, this_val, sup_prev);
        * = JS_SetPropertyStr(ctx, frag_kids, "length", jsInt(0));

        if (saved.items.len > 0) {
            const rem_rec = createMutationRecord(ctx, "childList", new_child);
            if (rem_rec.tag == JS_TAG_OBJECT) {
                if (mr := getMutationRecordData(ctx, rem_rec)) {
                    for (k of saved.items) arrayPush(ctx, mr.removed_nodes, k);
                }
                notifyMutation(ctx, rem_rec);
            }
            JS_FreeValue(ctx, rem_rec);

            const rec = createMutationRecord(ctx, "childList", this_val);
            if (rec.tag == JS_TAG_OBJECT) {
                if (mr := getMutationRecordData(ctx, rec)) {
                    for (k of saved.items) arrayPush(ctx, mr.added_nodes, k);
                    JS_FreeValue(ctx, mr.previous_sibling);
                    mr.previous_sibling = JS_DupValue(ctx, prev_sib);
                    JS_FreeValue(ctx, mr.next_sibling);
                    mr.next_sibling = JS_DupValue(ctx, ref_child);
                }
                notifyMutation(ctx, rec);
            }
            JS_FreeValue(ctx, rec);
        }
        if (prev_depth == 0) {
            for (k of saved.items) {
                callGlobal1(ctx, "executeConnectedScripts", k);
            }
            for (k of saved.items) {
                if (will_be_conn) {
                    callGlobal1(ctx, "notifyConnectedCustomElements", k);
                    ncUpgradeScopedInSubtree(ctx, k, 0);
                }
            }
        }
        return JS_DupValue(ctx, new_child);
    }

    const old_doc = getOwnerDocOrNull(ctx, new_child);
    defer JS_FreeValue(ctx, old_doc);
    const new_doc = getEffectiveNewDoc(ctx, this_val);
    defer JS_FreeValue(ctx, new_doc);
    const was_connected = nodeIsConnected(ctx, new_child);
    const will_be_connected = nodeIsConnected(ctx, this_val);
    const doc_changed = old_doc.tag == JS_TAG_OBJECT && new_doc.tag == JS_TAG_OBJECT && !jsSameObject(old_doc, new_doc);

    const g_ce_ib = JS_GetGlobalObject(ctx);
    const rq_ib = JS_GetPropertyStr(ctx, g_ce_ib, "__capsurf_ce_rq");
    const has_rq_ib = rq_ib.tag == JS_TAG_OBJECT;
    if (has_rq_ib) {
        const pf = JS_GetPropertyStr(ctx, rq_ib, "push");
        if (JS_IsFunction(ctx, pf)) {
            let d0: [1]JSValue = [jsUndefined()];
            const pr = unsafe { JS_Call(ctx, pf, rq_ib, 0, @ptrCast(&d0[0])) };
            if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
        }
        JS_FreeValue(ctx, pf);
    }
    defer {
        if (has_rq_ib) {
            const pp = JS_GetPropertyStr(ctx, rq_ib, "pop");
            if (JS_IsFunction(ctx, pp)) {
                let d1: [1]JSValue = [jsUndefined()];
                const ppr = unsafe { JS_Call(ctx, pp, rq_ib, 0, @ptrCast(&d1[0])) };
                if (jsIsException(ppr)) clearPendingException(ctx) else JS_FreeValue(ctx, ppr);
            }
            JS_FreeValue(ctx, pp);
        }
        JS_FreeValue(ctx, rq_ib);
        JS_FreeValue(ctx, g_ce_ib);
    }

    detachFromExistingParent(ctx, this_val, new_child);
    if (was_connected && (!will_be_connected || doc_changed)) {
        callGlobal1(ctx, "notifyDisconnectedCustomElements", new_child);
    }
    if (doc_changed) {
        callGlobal3(ctx, "adoptSubtreeOnInsert", new_child, old_doc, new_doc);
    }

    const doc_to_set = if (new_doc.tag == JS_TAG_OBJECT) new_doc else this_val;
    * = JS_DefinePropertyValueStr(ctx, new_child, "_parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, new_child, "ownerDocument", JS_DupValue(ctx, doc_to_set), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (parent_nt == DOCUMENT_NODE && child_nt == DOCUMENT_TYPE_NODE) {
        * = JS_SetPropertyStr(ctx, new_child, "_capsurfDtNormalized", jsBool(true));
        * = JS_SetPropertyStr(ctx, this_val, "_doctype", JS_DupValue(ctx, new_child));
    }

    const ref_idx_after = arrayIndexOf(ctx, children, ref_child);
    const ins_pos = if (ref_idx_after >= 0) ref_idx_after else getArrayLength(ctx, children);
    const range_ins_idx = ins_pos + docDoctypeOffsetShift(ctx, this_val, parent_nt, children);
    const prev_sib = if (ins_pos > 0) JS_GetPropertyUint32(ctx, children, @as(u32, @intCast(ins_pos - 1))) else jsNull();
    defer JS_FreeValue(ctx, prev_sib);

    arrayInsertAt(ctx, children, ins_pos, new_child);
    if (g_suppress_range_insert_depth == 0) {
        callGlobal3(ctx, "__capsurf_rangeOnNodeInserted", this_val, jsInt(range_ins_idx), jsInt(1));
    }

    let s = getNodeCoreState(ctx);
    if (s != null && JS_IsFunction(ctx, s.?.native_el_insert_before)) {
        let args: [2]JSValue = [new_child, ref_child];
        const r = unsafe { JS_Call(ctx, s.?.native_el_insert_before, this_val, 2, @ptrCast(&args[0])) };
        if (jsIsException(r)) clearPendingException(ctx);
        JS_FreeValue(ctx, r);
    }

    const rec = createMutationRecord(ctx, "childList", this_val);
    if (rec.tag == JS_TAG_OBJECT) {
        if (mr := getMutationRecordData(ctx, rec)) {
            arrayPush(ctx, mr.added_nodes, new_child);
            JS_FreeValue(ctx, mr.previous_sibling);
            mr.previous_sibling = JS_DupValue(ctx, prev_sib);
            JS_FreeValue(ctx, mr.next_sibling);
            mr.next_sibling = JS_DupValue(ctx, ref_child);
        }
        notifyMutation(ctx, rec);
    }
    JS_FreeValue(ctx, rec);

    postInsertHooks(ctx, this_val, new_child, was_connected, will_be_connected, doc_changed);
    return JS_DupValue(ctx, new_child);
}

@c fn qjs_node_remove_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeChild' on 'Node': 1 argument required, but only 0 present.");
    }
    const child = unsafe { argv[0] };
    if (!isGenuineNode(ctx, child)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeChild' on 'Node': parameter 1 is not of type 'Node'.");
    }
    return detachChildInternal(ctx, this_val, child, false);
}

@c fn qjs_node_replace_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': 2 arguments required.");
    }
    const new_child = unsafe { argv[0] };
    const old_child = unsafe { argv[1] };
    if (!isGenuineNode(ctx, new_child)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': parameter 1 is not of type 'Node'.");
    }
    if (!isGenuineNode(ctx, old_child)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': parameter 2 is not of type 'Node'.");
    }
    const parent_nt = getNodeType(ctx, this_val);
    const child_nt = getNodeType(ctx, new_child);
    if (parent_nt != ELEMENT_NODE && parent_nt != DOCUMENT_NODE && parent_nt != DOCUMENT_FRAGMENT_NODE) {
        return throwDomErrorWithCode(ctx, "Failed to execute 'replaceChild' on 'Node': This node type does not support this method.", "HierarchyRequestError", 3);
    }
    if (!checkHierarchyAncestor(ctx, this_val, new_child, "replaceChild")) return jsException();

    const children = ensureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, children);
    const old_idx = arrayIndexOf(ctx, children, old_child);
    if (old_idx == -1) {
        return throwDomErrorWithCode(ctx, "Failed to execute 'replaceChild' on 'Node': The node to be replaced is not a child of this node.", "NotFoundError", 8);
    }
    if (!validateInsertionTypes(ctx, parent_nt, child_nt, "replaceChild")) return jsException();
    if (parent_nt == DOCUMENT_NODE) {
        if (!validateDocumentPreInsertion(ctx, this_val, new_child, jsNull(), old_child, "replaceChild")) return jsException();
    }
    const is_self_replace = jsSameObject(new_child, old_child);
    if (!is_self_replace && child_nt != DOCUMENT_FRAGMENT_NODE) {
        if (arrayIndexOf(ctx, children, new_child) != -1) {
            const rem_internal = detachChildInternal(ctx, this_val, new_child, false);
            if (jsIsException(rem_internal)) return rem_internal;
            JS_FreeValue(ctx, rem_internal);
        }
    }
    const cur_old_idx = arrayIndexOf(ctx, children, old_child);
    const prev_sib = if (cur_old_idx > 0 && cur_old_idx - 1 < getArrayLength(ctx, children)) JS_GetPropertyUint32(ctx, children, @as(u32, @intCast(cur_old_idx - 1))) else jsNull();
    defer JS_FreeValue(ctx, prev_sib);
    const next_sib = if (cur_old_idx >= 0 && cur_old_idx + 1 < getArrayLength(ctx, children)) JS_GetPropertyUint32(ctx, children, @as(u32, @intCast(cur_old_idx + 1))) else jsNull();
    defer JS_FreeValue(ctx, next_sib);

    const alloc = std.heap.c_allocator;
    let frag_saved = ManagedVec<JSValue>.init(alloc);
    defer {
        for (k of frag_saved.items) JS_FreeValue(ctx, k);
        frag_saved.deinit();
    }
    if (child_nt == DOCUMENT_FRAGMENT_NODE) {
        const frag_kids = ensureChildren(ctx, new_child);
        defer JS_FreeValue(ctx, frag_kids);
        const klen = getArrayLength(ctx, frag_kids);
        let ki: i32 = 0;
        while (ki < klen) : (ki += 1) {
            frag_saved.push(JS_GetPropertyUint32(ctx, frag_kids, @as(u32, @intCast(ki)))) catch {};
        }
    }

    if (is_self_replace) {
        const rem_same = detachChildInternal(ctx, this_val, old_child, false);
        if (jsIsException(rem_same)) return rem_same;
        JS_FreeValue(ctx, rem_same);
        const sup_same = pushSuppressTarget(ctx, this_val);
        let a_same: [2]JSValue = [new_child, next_sib];
        const ins_same = qjs_node_insert_before(ctx, this_val, 2, unsafe { @ptrCast(&a_same[0]) });
        popSuppressTarget(ctx, this_val, sup_same);
        if (jsIsException(ins_same)) return ins_same;
        JS_FreeValue(ctx, ins_same);

        const rec_same = createMutationRecord(ctx, "childList", this_val);
        if (rec_same.tag == JS_TAG_OBJECT) {
            if (mr := getMutationRecordData(ctx, rec_same)) {
                arrayPush(ctx, mr.added_nodes, new_child);
                JS_FreeValue(ctx, mr.previous_sibling);
                mr.previous_sibling = JS_DupValue(ctx, prev_sib);
                JS_FreeValue(ctx, mr.next_sibling);
                mr.next_sibling = JS_DupValue(ctx, next_sib);
            }
            notifyMutation(ctx, rec_same);
        }
        JS_FreeValue(ctx, rec_same);
        return JS_DupValue(ctx, old_child);
    }

    const sup_prev = pushSuppressTarget(ctx, this_val);
    const sup_frag = if (child_nt == DOCUMENT_FRAGMENT_NODE) pushSuppressTarget(ctx, new_child) else 0;
    if (parent_nt == DOCUMENT_NODE) {
        const rem_doc = detachChildInternal(ctx, this_val, old_child, false);
        if (jsIsException(rem_doc)) {
            if (child_nt == DOCUMENT_FRAGMENT_NODE) popSuppressTarget(ctx, new_child, sup_frag);
            popSuppressTarget(ctx, this_val, sup_prev);
            return rem_doc;
        }
        JS_FreeValue(ctx, rem_doc);
        let a_doc: [2]JSValue = [new_child, next_sib];
        const ins_doc = qjs_node_insert_before(ctx, this_val, 2, unsafe { @ptrCast(&a_doc[0]) });
        if (child_nt == DOCUMENT_FRAGMENT_NODE) popSuppressTarget(ctx, new_child, sup_frag);
        popSuppressTarget(ctx, this_val, sup_prev);
        if (jsIsException(ins_doc)) return ins_doc;
        JS_FreeValue(ctx, ins_doc);
    } else {
        let a_ins: [2]JSValue = [new_child, next_sib];
        const ins_res = qjs_node_insert_before(ctx, this_val, 2, unsafe { @ptrCast(&a_ins[0]) });
        if (jsIsException(ins_res)) {
            if (child_nt == DOCUMENT_FRAGMENT_NODE) popSuppressTarget(ctx, new_child, sup_frag);
            popSuppressTarget(ctx, this_val, sup_prev);
            return ins_res;
        }
        JS_FreeValue(ctx, ins_res);
        const rem_res = detachChildInternal(ctx, this_val, old_child, false);
        if (child_nt == DOCUMENT_FRAGMENT_NODE) popSuppressTarget(ctx, new_child, sup_frag);
        popSuppressTarget(ctx, this_val, sup_prev);
        if (jsIsException(rem_res)) return rem_res;
        JS_FreeValue(ctx, rem_res);
    }

    if (child_nt == DOCUMENT_FRAGMENT_NODE && frag_saved.items.len > 0) {
        const rem_rec = createMutationRecord(ctx, "childList", new_child);
        if (rem_rec.tag == JS_TAG_OBJECT) {
            if (mr := getMutationRecordData(ctx, rem_rec)) {
                for (k of frag_saved.items) arrayPush(ctx, mr.removed_nodes, k);
            }
            notifyMutation(ctx, rem_rec);
        }
        JS_FreeValue(ctx, rem_rec);
    }

    const rec = createMutationRecord(ctx, "childList", this_val);
    if (rec.tag == JS_TAG_OBJECT) {
        if (mr := getMutationRecordData(ctx, rec)) {
            if (child_nt == DOCUMENT_FRAGMENT_NODE) {
                for (k of frag_saved.items) arrayPush(ctx, mr.added_nodes, k);
            } else {
                arrayPush(ctx, mr.added_nodes, new_child);
            }
            arrayPush(ctx, mr.removed_nodes, old_child);
            JS_FreeValue(ctx, mr.previous_sibling);
            mr.previous_sibling = JS_DupValue(ctx, prev_sib);
            JS_FreeValue(ctx, mr.next_sibling);
            mr.next_sibling = JS_DupValue(ctx, next_sib);
        }
        notifyMutation(ctx, rec);
    }
    JS_FreeValue(ctx, rec);
    return JS_DupValue(ctx, old_child);
}

@c fn qjs_node_contains(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT || getNodeType(ctx, this_val) <= 0) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'contains' on 'Node': 1 argument required, but only 0 present.");
    }
    const other = unsafe { argv[0] };
    if (jsIsNull(other) || jsIsUndefined(other)) return jsBool(false);
    if (other.tag != JS_TAG_OBJECT || getNodeType(ctx, other) <= 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'contains' on 'Node': parameter 1 is not of type 'Node'.");
    }
    return jsBool(nodeContains(ctx, this_val, other));
}

@c fn qjs_node_get_child_nodes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    const cached = JS_GetPropertyStr(ctx, this_val, "_childNodesCache");
    if (cached.tag == JS_TAG_OBJECT) return cached;
    JS_FreeValue(ctx, cached);

    const kids = ensureChildren(ctx, this_val);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const make_nl = JS_GetPropertyStr(ctx, global, "__capsurf_makeLiveNodeList");
    defer JS_FreeValue(ctx, make_nl);
    if (JS_IsFunction(ctx, make_nl)) {
        let args: [1]JSValue = [kids];
        const nl = unsafe { JS_Call(ctx, make_nl, global, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, kids);
        if (nl.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, this_val, "_childNodesCache", JS_DupValue(ctx, nl), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
        }
        return nl;
    }
    return kids;
}

@c fn qjs_node_has_child_nodes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    const kids = ensureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);
    return jsBool(getArrayLength(ctx, kids) > 0);
}

@c fn qjs_node_is_same_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'isSameNode' on 'Node': 1 argument required, but only 0 present.");
    }
    return jsBool(jsSameObject(this_val, unsafe { argv[0] }));
}

fn isEqualNodeRecursive(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (jsSameObject(a, b)) return true;
    const nt_a = getNodeType(ctx, a);
    const nt_b = getNodeType(ctx, b);
    if (nt_a != nt_b) return false;

    const alloc = std.heap.c_allocator;
    if (nt_a == ELEMENT_NODE) {
        const ns_a = JS_GetPropertyStr(ctx, a, "namespaceURI");
        const ns_b = JS_GetPropertyStr(ctx, b, "namespaceURI");
        const s_ns_a_ob = jsStringOrEmpty(ctx, ns_a, alloc);
        const s_ns_a = s_ns_a_ob.asSlice();
        const s_ns_b_ob = jsStringOrEmpty(ctx, ns_b, alloc);
        const s_ns_b = s_ns_b_ob.asSlice();
        const ns_eq = std.mem.eql(u8, s_ns_a, s_ns_b);
        JS_FreeValue(ctx, ns_a);
        JS_FreeValue(ctx, ns_b);
        if (!ns_eq) return false;

        const px_a = JS_GetPropertyStr(ctx, a, "prefix");
        const px_b = JS_GetPropertyStr(ctx, b, "prefix");
        const s_px_a_ob = jsStringOrEmpty(ctx, px_a, alloc);
        const s_px_a = s_px_a_ob.asSlice();
        const s_px_b_ob = jsStringOrEmpty(ctx, px_b, alloc);
        const s_px_b = s_px_b_ob.asSlice();
        const px_eq = std.mem.eql(u8, s_px_a, s_px_b);
        JS_FreeValue(ctx, px_a);
        JS_FreeValue(ctx, px_b);
        if (!px_eq) return false;

        let ln_a = JS_GetPropertyStr(ctx, a, "localName");
        if (jsIsNull(ln_a) || jsIsUndefined(ln_a)) {
            JS_FreeValue(ctx, ln_a);
            ln_a = JS_GetPropertyStr(ctx, a, "tagName");
        }
        let ln_b = JS_GetPropertyStr(ctx, b, "localName");
        if (jsIsNull(ln_b) || jsIsUndefined(ln_b)) {
            JS_FreeValue(ctx, ln_b);
            ln_b = JS_GetPropertyStr(ctx, b, "tagName");
        }
        const s_ln_a_ob = jsStringOrEmpty(ctx, ln_a, alloc);
        const s_ln_a = s_ln_a_ob.asSlice();
        const s_ln_b_ob = jsStringOrEmpty(ctx, ln_b, alloc);
        const s_ln_b = s_ln_b_ob.asSlice();
        const ln_eq = std.mem.eql(u8, s_ln_a, s_ln_b);
        JS_FreeValue(ctx, ln_a);
        JS_FreeValue(ctx, ln_b);
        if (!ln_eq) return false;

        const attrs_a = JS_GetPropertyStr(ctx, a, "attributes");
        const attrs_b = JS_GetPropertyStr(ctx, b, "attributes");
        defer JS_FreeValue(ctx, attrs_a);
        defer JS_FreeValue(ctx, attrs_b);
        const len_a = getArrayLength(ctx, attrs_a);
        const len_b = getArrayLength(ctx, attrs_b);
        if (len_a != len_b) return false;

        let i: i32 = 0;
        while (i < len_a) : (i += 1) {
            const at1 = JS_GetPropertyUint32(ctx, attrs_a, @as(u32, @intCast(i)));
            defer JS_FreeValue(ctx, at1);
            const at1_ns = JS_GetPropertyStr(ctx, at1, "namespaceURI");
            const at1_ln = JS_GetPropertyStr(ctx, at1, "localName");
            const at1_nm = JS_GetPropertyStr(ctx, at1, "name");
            const at1_val = JS_GetPropertyStr(ctx, at1, "value");
            const s1_ns_ob = jsStringOrEmpty(ctx, at1_ns, alloc);
            const s1_ns = s1_ns_ob.asSlice();
            const s1_ln_ob = if (jsIsNull(at1_ln) || jsIsUndefined(at1_ln)) jsStringOrEmpty(ctx, at1_nm, alloc) else jsStringOrEmpty(ctx, at1_ln, alloc);
            const s1_ln = s1_ln_ob.asSlice();
            const s1_val_ob = jsStringOrEmpty(ctx, at1_val, alloc);
            const s1_val = s1_val_ob.asSlice();
            JS_FreeValue(ctx, at1_ns);
            JS_FreeValue(ctx, at1_ln);
            JS_FreeValue(ctx, at1_nm);
            JS_FreeValue(ctx, at1_val);

            let matched = false;
            let j: i32 = 0;
            while (j < len_b) : (j += 1) {
                const at2 = JS_GetPropertyUint32(ctx, attrs_b, @as(u32, @intCast(j)));
                defer JS_FreeValue(ctx, at2);
                const at2_ns = JS_GetPropertyStr(ctx, at2, "namespaceURI");
                const at2_ln = JS_GetPropertyStr(ctx, at2, "localName");
                const at2_nm = JS_GetPropertyStr(ctx, at2, "name");
                const at2_val = JS_GetPropertyStr(ctx, at2, "value");
                const s2_ns_ob = jsStringOrEmpty(ctx, at2_ns, alloc);
                const s2_ns = s2_ns_ob.asSlice();
                const s2_ln_ob = if (jsIsNull(at2_ln) || jsIsUndefined(at2_ln)) jsStringOrEmpty(ctx, at2_nm, alloc) else jsStringOrEmpty(ctx, at2_ln, alloc);
                const s2_ln = s2_ln_ob.asSlice();
                const s2_val_ob = jsStringOrEmpty(ctx, at2_val, alloc);
                const s2_val = s2_val_ob.asSlice();
                JS_FreeValue(ctx, at2_ns);
                JS_FreeValue(ctx, at2_ln);
                JS_FreeValue(ctx, at2_nm);
                JS_FreeValue(ctx, at2_val);

                if (std.mem.eql(u8, s1_ns, s2_ns) && std.mem.eql(u8, s1_ln, s2_ln) && std.mem.eql(u8, s1_val, s2_val)) {
                    matched = true;
                }
                if (matched) break;
            }
            if (!matched) return false;
        }
    } else if (nt_a == DOCUMENT_TYPE_NODE) {
        const va1 = JS_GetPropertyStr(ctx, a, "name");
        const vb1 = JS_GetPropertyStr(ctx, b, "name");
        const sa1_ob = jsStringOrEmpty(ctx, va1, alloc);
        const sa1 = sa1_ob.asSlice();
        const sb1_ob = jsStringOrEmpty(ctx, vb1, alloc);
        const sb1 = sb1_ob.asSlice();
        const eq1 = std.mem.eql(u8, sa1, sb1);
        JS_FreeValue(ctx, va1);
        JS_FreeValue(ctx, vb1);
        if (!eq1) return false;

        const va2 = JS_GetPropertyStr(ctx, a, "publicId");
        const vb2 = JS_GetPropertyStr(ctx, b, "publicId");
        const sa2_ob = jsStringOrEmpty(ctx, va2, alloc);
        const sa2 = sa2_ob.asSlice();
        const sb2_ob = jsStringOrEmpty(ctx, vb2, alloc);
        const sb2 = sb2_ob.asSlice();
        const eq2 = std.mem.eql(u8, sa2, sb2);
        JS_FreeValue(ctx, va2);
        JS_FreeValue(ctx, vb2);
        if (!eq2) return false;

        const va3 = JS_GetPropertyStr(ctx, a, "systemId");
        const vb3 = JS_GetPropertyStr(ctx, b, "systemId");
        const sa3_ob = jsStringOrEmpty(ctx, va3, alloc);
        const sa3 = sa3_ob.asSlice();
        const sb3_ob = jsStringOrEmpty(ctx, vb3, alloc);
        const sb3 = sb3_ob.asSlice();
        const eq3 = std.mem.eql(u8, sa3, sb3);
        JS_FreeValue(ctx, va3);
        JS_FreeValue(ctx, vb3);
        if (!eq3) return false;
    } else if (nt_a == PROCESSING_INSTRUCTION_NODE) {
        const va1 = JS_GetPropertyStr(ctx, a, "target");
        const vb1 = JS_GetPropertyStr(ctx, b, "target");
        const sa1_ob = jsStringOrEmpty(ctx, va1, alloc);
        const sa1 = sa1_ob.asSlice();
        const sb1_ob = jsStringOrEmpty(ctx, vb1, alloc);
        const sb1 = sb1_ob.asSlice();
        const eq1 = std.mem.eql(u8, sa1, sb1);
        JS_FreeValue(ctx, va1);
        JS_FreeValue(ctx, vb1);
        if (!eq1) return false;

        const va2 = JS_GetPropertyStr(ctx, a, "data");
        const vb2 = JS_GetPropertyStr(ctx, b, "data");
        const sa2_ob = jsStringOrEmpty(ctx, va2, alloc);
        const sa2 = sa2_ob.asSlice();
        const sb2_ob = jsStringOrEmpty(ctx, vb2, alloc);
        const sb2 = sb2_ob.asSlice();
        const eq2 = std.mem.eql(u8, sa2, sb2);
        JS_FreeValue(ctx, va2);
        JS_FreeValue(ctx, vb2);
        if (!eq2) return false;
    } else if (nt_a == TEXT_NODE || nt_a == CDATA_SECTION_NODE || nt_a == COMMENT_NODE) {
        let va = JS_GetPropertyStr(ctx, a, "data");
        if (jsIsUndefined(va)) {
            JS_FreeValue(ctx, va);
            va = JS_GetPropertyStr(ctx, a, "textContent");
        }
        let vb = JS_GetPropertyStr(ctx, b, "data");
        if (jsIsUndefined(vb)) {
            JS_FreeValue(ctx, vb);
            vb = JS_GetPropertyStr(ctx, b, "textContent");
        }
        const sa_ob = jsStringOrEmpty(ctx, va, alloc);
        const sa = sa_ob.asSlice();
        const sb_ob = jsStringOrEmpty(ctx, vb, alloc);
        const sb = sb_ob.asSlice();
        const eq = std.mem.eql(u8, sa, sb);
        JS_FreeValue(ctx, va);
        JS_FreeValue(ctx, vb);
        if (!eq) return false;
    } else if (nt_a == ATTRIBUTE_NODE) {
        const va = JS_GetPropertyStr(ctx, a, "value");
        const vb = JS_GetPropertyStr(ctx, b, "value");
        const sa_ob = jsStringOrEmpty(ctx, va, alloc);
        const sa = sa_ob.asSlice();
        const sb_ob = jsStringOrEmpty(ctx, vb, alloc);
        const sb = sb_ob.asSlice();
        const eq = std.mem.eql(u8, sa, sb);
        JS_FreeValue(ctx, va);
        JS_FreeValue(ctx, vb);
        if (!eq) return false;
    }

    const ka = ensureChildren(ctx, a);
    defer JS_FreeValue(ctx, ka);
    const kb = ensureChildren(ctx, b);
    defer JS_FreeValue(ctx, kb);
    const la = getArrayLength(ctx, ka);
    const lb = getArrayLength(ctx, kb);
    if (la != lb) return false;

    let i: i32 = 0;
    while (i < la) : (i += 1) {
        const ca = JS_GetPropertyUint32(ctx, ka, @as(u32, @intCast(i)));
        const cb = JS_GetPropertyUint32(ctx, kb, @as(u32, @intCast(i)));
        const eq = isEqualNodeRecursive(ctx, ca, cb);
        JS_FreeValue(ctx, ca);
        JS_FreeValue(ctx, cb);
        if (!eq) return false;
    }
    return true;
}

@c fn qjs_node_is_equal_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'isEqualNode' on 'Node': 1 argument required, but only 0 present.");
    }
    const other = unsafe { argv[0] };
    if (jsIsNull(other) || jsIsUndefined(other)) return jsBool(false);
    if (other.tag != JS_TAG_OBJECT || getNodeType(ctx, other) == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'isEqualNode' on 'Node': parameter 1 is not of type 'Node'.");
    }
    return jsBool(isEqualNodeRecursive(ctx, this_val, other));
}

@c fn qjs_node_get_root_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    let n = JS_DupValue(ctx, this_val);
    let guard: i32 = 0;
    while (guard < 100000) : (guard += 1) {
        const p = JS_GetPropertyStr(ctx, n, "parentNode");
        if (p.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, p);
            break;
        }
        JS_FreeValue(ctx, n);
        n = p;
    }
    let composed = false;
    if (argc >= 1 && unsafe { argv[0].tag == JS_TAG_OBJECT }) {
        const comp_v = JS_GetPropertyStr(ctx, unsafe { argv[0] }, "composed");
        composed = jsToBool(ctx, comp_v);
        JS_FreeValue(ctx, comp_v);
    }
    if (composed) {
        let cguard: i32 = 0;
        while (n.tag == JS_TAG_OBJECT && getNodeType(ctx, n) == DOCUMENT_FRAGMENT_NODE && cguard < 10000) : (cguard += 1) {
            const host = JS_GetPropertyStr(ctx, n, "host");
            if (host.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, host);
                break;
            }
            let hop = host;
            let hguard: i32 = 0;
            while (hguard < 100000) : (hguard += 1) {
                const hp = JS_GetPropertyStr(ctx, hop, "parentNode");
                if (hp.tag != JS_TAG_OBJECT) {
                    JS_FreeValue(ctx, hp);
                    break;
                }
                JS_FreeValue(ctx, hop);
                hop = hp;
            }
            JS_FreeValue(ctx, n);
            n = hop;
        }
    }
    return n;
}

fn getRootOrder(ctx: *JSContext, root: JSValue): i32 {
    if (root.tag != JS_TAG_OBJECT) return 0;
    const s = getNodeCoreState(ctx) orelse return 0;
    const cur = wmGet(ctx, s, s.root_order_wm, root);
    defer JS_FreeValue(ctx, cur);
    if (cur.tag == JS_TAG_INT) {
        let ord: i32 = 0;
        if (JS_ToInt32(ctx, &ord, cur) == 0) return ord;
    }
    s.root_order_seq += 1;
    wmSet(ctx, s, s.root_order_wm, root, jsInt(s.root_order_seq));
    return s.root_order_seq;
}

@c fn qjs_node_compare_document_position(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT || getNodeType(ctx, this_val) <= 0) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'compareDocumentPosition' on 'Node': 1 argument required, but only 0 present.");
    }
    const other = unsafe { argv[0] };
    if (other.tag != JS_TAG_OBJECT || getNodeType(ctx, other) <= 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'compareDocumentPosition' on 'Node': parameter 1 is not of type 'Node'.");
    }
    if (jsSameObject(this_val, other)) return jsInt(0);
    if (nodeContains(ctx, this_val, other)) {
        return jsInt(DOCUMENT_POSITION_CONTAINED_BY | DOCUMENT_POSITION_FOLLOWING);
    }
    if (nodeContains(ctx, other, this_val)) {
        return jsInt(DOCUMENT_POSITION_CONTAINS | DOCUMENT_POSITION_PRECEDING);
    }

    const alloc = std.heap.c_allocator;
    let path_a = ManagedVec<JSValue>.init(alloc);
    let path_b = ManagedVec<JSValue>.init(alloc);
    defer {
        for (v of path_a.items) JS_FreeValue(ctx, v);
        path_a.deinit();
        for (v of path_b.items) JS_FreeValue(ctx, v);
        path_b.deinit();
    }

    let ca = JS_DupValue(ctx, this_val);
    let ga: i32 = 0;
    while (ca.tag == JS_TAG_OBJECT && ga < 100000) : (ga += 1) {
        path_a.push(ca) catch {
            JS_FreeValue(ctx, ca);
            break;
        };
        let next = JS_GetPropertyStr(ctx, ca, "parentNode");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, ca, "parentElement");
        }
        ca = next;
    }

    let cb = JS_DupValue(ctx, other);
    let gb: i32 = 0;
    while (cb.tag == JS_TAG_OBJECT && gb < 100000) : (gb += 1) {
        path_b.push(cb) catch {
            JS_FreeValue(ctx, cb);
            break;
        };
        let next = JS_GetPropertyStr(ctx, cb, "parentNode");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cb, "parentElement");
        }
        cb = next;
    }

    if (path_a.items.len == 0 || path_b.items.len == 0) {
        return jsInt(DOCUMENT_POSITION_DISCONNECTED);
    }
    const root_a = path_a.items[path_a.items.len - 1];
    const root_b = path_b.items[path_b.items.len - 1];
    if (!jsSameObject(root_a, root_b)) {
        const ord_a = getRootOrder(ctx, root_a);
        const ord_b = getRootOrder(ctx, root_b);
        let dir: i32 = DOCUMENT_POSITION_PRECEDING;
        if (ord_a < ord_b) {
            dir = DOCUMENT_POSITION_FOLLOWING;
        } else if (ord_a == ord_b && unsafe { root_a.u.uint64 < root_b.u.uint64 }) {
            dir = DOCUMENT_POSITION_FOLLOWING;
        }
        return jsInt(DOCUMENT_POSITION_DISCONNECTED | DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC | dir);
    }

    // Paths are reversed (node -> root), walk from root downwards
    let ia = path_a.items.len;
    let ib = path_b.items.len;
    while (ia > 0 && ib > 0 && jsSameObject(path_a.items[ia - 1], path_b.items[ib - 1])) {
        ia -= 1;
        ib -= 1;
    }
    if (ia > 0 && ib > 0 && ia < path_a.items.len) {
        const child_a = path_a.items[ia - 1];
        const child_b = path_b.items[ib - 1];
        const parent = path_a.items[ia];
        const kids = ensureChildren(ctx, parent);
        defer JS_FreeValue(ctx, kids);
        const klen = getArrayLength(ctx, kids);
        let ki: i32 = 0;
        while (ki < klen) : (ki += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
            const is_a = jsSameObject(k, child_a);
            const is_b = jsSameObject(k, child_b);
            JS_FreeValue(ctx, k);
            if (is_a) return jsInt(DOCUMENT_POSITION_FOLLOWING);
            if (is_b) return jsInt(DOCUMENT_POSITION_PRECEDING);
        }
    }

    const nid_a = getNodeId(ctx, this_val);
    const nid_b = getNodeId(ctx, other);
    if (nid_a > 0 && nid_b > 0) {
        return jsInt(if (nid_a < nid_b) DOCUMENT_POSITION_FOLLOWING else DOCUMENT_POSITION_PRECEDING);
    }
    return jsInt(DOCUMENT_POSITION_DISCONNECTED);
}

fn normalizeVisit(ctx: *JSContext, parent: JSValue) {
    if (parent.tag != JS_TAG_OBJECT) return;
    const kids_arr = ensureChildren(ctx, parent);
    defer JS_FreeValue(ctx, kids_arr);
    const len = getArrayLength(ctx, kids_arr);
    if (len == 0) return;

    const alloc = std.heap.c_allocator;
    let snapshot = ManagedVec<JSValue>.init(alloc);
    defer {
        for (c of snapshot.items) JS_FreeValue(ctx, c);
        snapshot.deinit();
    }
    let idx: i32 = 0;
    while (idx < len) : (idx += 1) {
        snapshot.push(JS_GetPropertyUint32(ctx, kids_arr, @as(u32, @intCast(idx)))) catch {};
    }

    let i: usize = 0;
    while (i < snapshot.items.len) : (i += 1) {
        const c = snapshot.items[i];
        if (c.tag != JS_TAG_OBJECT) continue;
        const t = getNodeType(ctx, c);
        if (t == TEXT_NODE) {
            let c_data_val = JS_GetPropertyStr(ctx, c, "data");
            if (jsIsUndefined(c_data_val)) {
                JS_FreeValue(ctx, c_data_val);
                c_data_val = JS_GetPropertyStr(ctx, c, "textContent");
            }
            const c_str_ob = jsStringOrEmpty(ctx, c_data_val, alloc);
            const c_str = c_str_ob.asSlice();
            JS_FreeValue(ctx, c_data_val);

            if (c_str.len == 0) {
                const r = callMethod1(ctx, parent, "removeChild", c);
                if (jsIsException(r)) clearPendingException(ctx);
                JS_FreeValue(ctx, r);
                continue;
            }

            let merged = OwnedBytes.init(alloc);
            defer merged.deinit();
            merged.appendSlice(c_str) catch {};
            const orig_len = c_str.len;
            let j: usize = i + 1;
            while (j < snapshot.items.len) : (j += 1) {
                const nx = snapshot.items[j];
                if (nx.tag != JS_TAG_OBJECT) break;
                if (getNodeType(ctx, nx) != TEXT_NODE) break;

                let nx_data_val = JS_GetPropertyStr(ctx, nx, "data");
                if (jsIsUndefined(nx_data_val)) {
                    JS_FreeValue(ctx, nx_data_val);
                    nx_data_val = JS_GetPropertyStr(ctx, nx, "textContent");
                }
                const nx_str_ob = jsStringOrEmpty(ctx, nx_data_val, alloc);
                const nx_str = nx_str_ob.asSlice();
                JS_FreeValue(ctx, nx_data_val);
                merged.appendSlice(nx_str) catch {};
                const r = callMethod1(ctx, parent, "removeChild", nx);
                if (jsIsException(r)) clearPendingException(ctx);
                JS_FreeValue(ctx, r);
            }

            if (merged.items.len != orig_len) {
                * = JS_SetPropertyStr(ctx, c, "data", jsNewString(ctx, merged.items));
            }
            i = j - 1;
        } else if (t == ELEMENT_NODE || t == DOCUMENT_NODE || t == DOCUMENT_FRAGMENT_NODE) {
            normalizeVisit(ctx, c);
        }
    }
}

@c fn qjs_node_normalize(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    normalizeVisit(ctx, this_val);
    return jsUndefined();
}

fn cloneNodeImpl(ctx: *JSContext, node: JSValue, deep: bool): JSValue {
    if (node.tag != JS_TAG_OBJECT) return jsNull();
    const nt = getNodeType(ctx, node);
    const owner_doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
    defer JS_FreeValue(ctx, owner_doc);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (nt == DOCUMENT_FRAGMENT_NODE) {
        const sr_host = JS_GetPropertyStr(ctx, node, "host");
        const is_sr = sr_host.tag == JS_TAG_OBJECT;
        JS_FreeValue(ctx, sr_host);
        if (is_sr) {
            return throwDomErrorWithCode(ctx, "Failed to execute 'cloneNode' on 'Node': ShadowRoot nodes are not clonable.", "NotSupportedError", 9);
        }
        const doc = if (owner_doc.tag == JS_TAG_OBJECT) owner_doc else JS_GetPropertyStr(ctx, global, "document");
        defer if (!jsSameObject(doc, owner_doc)) JS_FreeValue(ctx, doc);
        const native_cdf = JS_GetPropertyStr(ctx, global, "__capsurf_native_createDocumentFragment");
        defer JS_FreeValue(ctx, native_cdf);
        let frag = jsUndefined();
        if (JS_IsFunction(ctx, native_cdf)) {
            let dummy_cdf: [1]JSValue = [jsUndefined()];
            frag = unsafe { JS_Call(ctx, native_cdf, doc, 0, @ptrCast(&dummy_cdf[0])) };
        } else {
            frag = callMethod0(ctx, doc, "createDocumentFragment");
        }
        if (frag.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, frag);
            const ctor = JS_GetPropertyStr(ctx, global, "DocumentFragment");
            let dummy: [1]JSValue = [jsUndefined()];
            frag = if (JS_IsFunction(ctx, ctor)) unsafe { JS_CallConstructor(ctx, ctor, 0, @ptrCast(&dummy[0])) } else jsNull();
            JS_FreeValue(ctx, ctor);
        }
        if (frag.tag == JS_TAG_OBJECT && doc.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, frag, "ownerDocument", JS_DupValue(ctx, doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        if (deep && frag.tag == JS_TAG_OBJECT) {
            const kids = ensureChildren(ctx, node);
            defer JS_FreeValue(ctx, kids);
            const klen = getArrayLength(ctx, kids);
            let i: i32 = 0;
            while (i < klen) : (i += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
                const ck = cloneNodeImpl(ctx, k, true);
                JS_FreeValue(ctx, k);
                if (jsIsException(ck)) {
                    JS_FreeValue(ctx, frag);
                    return ck;
                }
                let a: [1]JSValue = [ck];
                const r = qjs_node_append_child(ctx, frag, 1, unsafe { @ptrCast(&a[0]) });
                JS_FreeValue(ctx, ck);
                if (jsIsException(r)) {
                    JS_FreeValue(ctx, frag);
                    return r;
                }
                JS_FreeValue(ctx, r);
            }
        }
        return frag;
    }

    if (nt == TEXT_NODE || nt == COMMENT_NODE || nt == CDATA_SECTION_NODE) {
        const data_val = JS_GetPropertyStr(ctx, node, "data");
        defer JS_FreeValue(ctx, data_val);
        let args: [1]JSValue = [data_val];
        let cloned = jsNull();
        if (nt == CDATA_SECTION_NODE) {
            const factory = JS_GetPropertyStr(ctx, global, "__capsurf_createCDATASection");
            defer JS_FreeValue(ctx, factory);
            if (JS_IsFunction(ctx, factory)) {
                cloned = unsafe { JS_Call(ctx, factory, jsUndefined(), 1, @ptrCast(&args[0])) };
            }
        } else {
            const ctor_name: [*:0]const u8 = if (nt == TEXT_NODE) @as([*:0]const u8, "Text") else @as([*:0]const u8, "Comment");
            const ctor = JS_GetPropertyStr(ctx, global, ctor_name);
            defer JS_FreeValue(ctx, ctor);
            if (JS_IsFunction(ctx, ctor)) {
                cloned = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
            }
        }
        if (cloned.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, cloned, "ownerDocument", JS_DupValue(ctx, owner_doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        return cloned;
    }

    if (nt == PROCESSING_INSTRUCTION_NODE) {
        const factory = JS_GetPropertyStr(ctx, global, "__capsurf_createProcessingInstruction");
        defer JS_FreeValue(ctx, factory);
        const target_val = JS_GetPropertyStr(ctx, node, "target");
        const data_val = JS_GetPropertyStr(ctx, node, "data");
        defer JS_FreeValue(ctx, target_val);
        defer JS_FreeValue(ctx, data_val);
        let args: [2]JSValue = [target_val, data_val];
        const cloned = if (JS_IsFunction(ctx, factory)) unsafe { JS_Call(ctx, factory, jsUndefined(), 2, @ptrCast(&args[0])) } else jsNull();
        if (cloned.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, cloned, "ownerDocument", JS_DupValue(ctx, owner_doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        return cloned;
    }

    if (nt == ELEMENT_NODE) {
        let doc = JS_DupValue(ctx, owner_doc);
        if (doc.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, doc);
            doc = JS_GetPropertyStr(ctx, global, "document");
        }
        defer JS_FreeValue(ctx, doc);

        const ns = JS_GetPropertyStr(ctx, node, "namespaceURI");
        defer JS_FreeValue(ctx, ns);
        const alloc = std.heap.c_allocator;
        const pfx_v = JS_GetPropertyStr(ctx, node, "prefix");
        defer JS_FreeValue(ctx, pfx_v);
        const loc_v = JS_GetPropertyStr(ctx, node, "localName");
        defer JS_FreeValue(ctx, loc_v);
        const tn_v = JS_GetPropertyStr(ctx, node, "tagName");
        defer JS_FreeValue(ctx, tn_v);
        const el_pfx_s_ob = jsStringOrEmpty(ctx, pfx_v, alloc);
        const el_pfx_s = el_pfx_s_ob.asSlice();
        const el_loc_s_ob = jsStringOrEmpty(ctx, loc_v, alloc);
        const el_loc_s = el_loc_s_ob.asSlice();
        let qname = jsUndefined();
        if (pfx_v.tag == JS_TAG_STRING && el_pfx_s.len > 0 && loc_v.tag == JS_TAG_STRING && el_loc_s.len > 0) {
            const combined = std.fmt.allocPrint(alloc, "{s}:{s}", .{ el_pfx_s, el_loc_s }) catch "";
            qname = if (combined.len > 0) jsNewString(ctx, combined) else JS_DupValue(ctx, tn_v);
        } else if (loc_v.tag == JS_TAG_STRING && el_loc_s.len > 0) {
            qname = JS_DupValue(ctx, loc_v);
        } else {
            qname = JS_DupValue(ctx, tn_v);
        }
        defer JS_FreeValue(ctx, qname);
        const ns_str_ob = jsStringOrEmpty(ctx, ns, alloc);
        const ns_str = ns_str_ob.asSlice();
        const qname_str_ob = jsStringOrEmpty(ctx, qname, alloc);
        const qname_str = qname_str_ob.asSlice();
        const has_prefix = std.mem.indexOfScalar(u8, qname_str, ':') != null;
        const via_ns_v = JS_GetPropertyStr(ctx, node, "_viaNS");
        const is_via_ns = jsToBool(ctx, via_ns_v);
        JS_FreeValue(ctx, via_ns_v);
        const xml_owned_v = JS_GetPropertyStr(ctx, node, "_xmlOwned");
        const is_xml_owned = jsToBool(ctx, xml_owned_v);
        JS_FreeValue(ctx, xml_owned_v);
        const is_empty_ns = jsIsNull(ns) || (ns.tag == JS_TAG_STRING && ns_str.len == 0);
        let is_non_html_doc = false;
        if (is_empty_ns && !is_via_ns && !is_xml_owned) {
            const inert_tpl_v = JS_GetPropertyStr(ctx, doc, "_isInertTemplateDocument");
            const tpl_doc_v = JS_GetPropertyStr(ctx, doc, "_isTemplateDoc");
            const is_inert_tpl = jsToBool(ctx, inert_tpl_v) || jsToBool(ctx, tpl_doc_v);
            JS_FreeValue(ctx, inert_tpl_v);
            JS_FreeValue(ctx, tpl_doc_v);
            if (!is_inert_tpl) {
                const doc_ct_v = JS_GetPropertyStr(ctx, doc, "contentType");
                if (doc_ct_v.tag == JS_TAG_STRING) {
                    const doc_ct_s_ob = jsStringOrEmpty(ctx, doc_ct_v, alloc);
                    const doc_ct_s = doc_ct_s_ob.asSlice();
                    if (doc_ct_s.len > 0 && !std.mem.eql(u8, doc_ct_s, "text/html")) {
                        is_non_html_doc = true;
                    }
                }
                JS_FreeValue(ctx, doc_ct_v);
            }
        }

        let has_upper_loc = false;
        if (loc_v.tag == JS_TAG_STRING && el_loc_s.len > 0) {
            for (ch of el_loc_s) {
                if (ch >= 'A' && ch <= 'Z') {
                    has_upper_loc = true;
                    break;
                }
            }
        }
        let has_node_cer = false;
        let node_cer = jsNull();
        const n_has_cer_v = JS_GetPropertyStr(ctx, node, "_hasCustomElementRegistry");
        if (jsIsException(n_has_cer_v)) {
            clearPendingException(ctx);
        } else {
            if (jsToBool(ctx, n_has_cer_v)) {
                has_node_cer = true;
                let cval = JS_GetPropertyStr(ctx, node, "_customElementRegistry");
                if (jsIsException(cval)) {
                    clearPendingException(ctx);
                    cval = jsNull();
                } else if (jsIsUndefined(cval)) {
                    JS_FreeValue(ctx, cval);
                    cval = jsNull();
                }
                node_cer = cval;
            }
            JS_FreeValue(ctx, n_has_cer_v);
        }
        if (!has_node_cer) {
            const n_root = callMethod0(ctx, node, "getRootNode");
            if (!jsIsException(n_root) && n_root.tag == JS_TAG_OBJECT && !jsIsNull(n_root)) {
                const r_has_cer_v = JS_GetPropertyStr(ctx, n_root, "_hasCustomElementRegistry");
                if (jsIsException(r_has_cer_v)) {
                    clearPendingException(ctx);
                } else {
                    if (jsToBool(ctx, r_has_cer_v)) {
                        has_node_cer = true;
                        let cval = JS_GetPropertyStr(ctx, n_root, "_customElementRegistry");
                        if (jsIsException(cval)) {
                            clearPendingException(ctx);
                            cval = jsNull();
                        } else if (jsIsUndefined(cval)) {
                            JS_FreeValue(ctx, cval);
                            cval = jsNull();
                        }
                        node_cer = cval;
                    }
                    JS_FreeValue(ctx, r_has_cer_v);
                }
            } else if (jsIsException(n_root)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, n_root);
        }
        if (!has_node_cer && doc.tag == JS_TAG_OBJECT) {
            const inert_v = JS_GetPropertyStr(ctx, doc, "_isInertTemplateDocument");
            const tpl_v = JS_GetPropertyStr(ctx, doc, "_isTemplateDoc");
            const is_inert = jsToBool(ctx, inert_v) || jsToBool(ctx, tpl_v);
            JS_FreeValue(ctx, inert_v);
            JS_FreeValue(ctx, tpl_v);
            if (is_inert) {
                has_node_cer = true;
                node_cer = jsNull();
            }
        }
        defer JS_FreeValue(ctx, node_cer);

        let clone = jsNull();
        if (is_empty_ns && (is_via_ns || is_xml_owned || is_non_html_doc)) {
            clone = callMethod2(ctx, doc, "createElementNS", jsNull(), qname);
        } else if (ns.tag == JS_TAG_STRING && ns_str.len > 0 && (!std.mem.eql(u8, ns_str, "http://www.w3.org/1999/xhtml") || has_prefix || has_upper_loc)) {
            clone = callMethod2(ctx, doc, "createElementNS", ns, qname);
        } else {
            const tag = getLowerTagName(ctx, node, alloc);
            const tag_val = if (t := tag) jsNewString(ctx, t) else JS_DupValue(ctx, qname);
            if (has_node_cer) {
                const ce_opts = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, ce_opts, "customElementRegistry", JS_DupValue(ctx, node_cer));
                clone = callMethod2(ctx, doc, "createElement", tag_val, ce_opts);
                JS_FreeValue(ctx, ce_opts);
            } else {
                clone = callMethod1(ctx, doc, "createElement", tag_val);
            }
            JS_FreeValue(ctx, tag_val);
        }
        if (clone.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, clone);
            return JS_DupValue(ctx, node);
        }
        if (has_node_cer) {
            * = JS_DefinePropertyValueStr(ctx, clone, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, clone, "_customElementRegistry", JS_DupValue(ctx, node_cer), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }

        const attrs = JS_GetPropertyStr(ctx, node, "attributes");
        defer JS_FreeValue(ctx, attrs);
        const alen = getArrayLength(ctx, attrs);
        let ai: i32 = 0;
        while (ai < alen) : (ai += 1) {
            const at = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(ai)));
            const aname = JS_GetPropertyStr(ctx, at, "name");
            const aval = JS_GetPropertyStr(ctx, at, "value");
            const attr_ns = JS_GetPropertyStr(ctx, at, "namespaceURI");
            const attr_ns_s_ob = jsStringOrEmpty(ctx, attr_ns, alloc);
            const attr_ns_s = attr_ns_s_ob.asSlice();
            if (attr_ns.tag == JS_TAG_STRING && attr_ns_s.len > 0) {
                const attr_prefix = JS_GetPropertyStr(ctx, at, "prefix");
                const attr_local = JS_GetPropertyStr(ctx, at, "localName");
                const pfx_s_ob = jsStringOrEmpty(ctx, attr_prefix, alloc);
                const pfx_s = pfx_s_ob.asSlice();
                const loc_s_ob = jsStringOrEmpty(ctx, attr_local, alloc);
                const loc_s = loc_s_ob.asSlice();
                let qn_val = jsUndefined();
                if (attr_prefix.tag == JS_TAG_STRING && pfx_s.len > 0 && attr_local.tag == JS_TAG_STRING && loc_s.len > 0) {
                    const qbuf = std.fmt.allocPrint(alloc, "{s}:{s}", .{ pfx_s, loc_s }) catch null;
                    if (qb := qbuf) {
                        qn_val = jsNewString(ctx, qb);
                    } else {
                        qn_val = JS_DupValue(ctx, aname);
                    }
                } else {
                    qn_val = JS_DupValue(ctx, aname);
                }
                JS_FreeValue(ctx, attr_prefix);
                JS_FreeValue(ctx, attr_local);
                const r = callMethod3(ctx, clone, "setAttributeNS", attr_ns, qn_val, aval);
                if (jsIsException(r)) clearPendingException(ctx);
                JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, qn_val);
            } else if (aname.tag == JS_TAG_STRING) {
                const r = callMethod2(ctx, clone, "setAttribute", aname, aval);
                if (jsIsException(r)) clearPendingException(ctx);
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, attr_ns);
            JS_FreeValue(ctx, aname);
            JS_FreeValue(ctx, aval);
            JS_FreeValue(ctx, at);
        }

        // Copy [[CryptographicNonce]] internal slot if present as an own string property.
        let cn_desc = JSPropertyDescriptor{ flags: 0, value: jsUndefined(), getter: jsUndefined(), setter: jsUndefined() };
        const cn_atom = JS_NewAtom(ctx, "_cryptographicNonce");
        const has_cn = unsafe { JS_GetOwnProperty(ctx, &cn_desc, node, cn_atom) };
        JS_FreeAtom(ctx, cn_atom);
        if (has_cn > 0) {
            if (cn_desc.value.tag == JS_TAG_STRING) {
                * = JS_DefinePropertyValueStr(ctx, clone, "_cryptographicNonce", cn_desc.value, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
            } else {
                JS_FreeValue(ctx, cn_desc.value);
            }
            JS_FreeValue(ctx, cn_desc.getter);
            JS_FreeValue(ctx, cn_desc.setter);
        } else if (has_cn < 0) {
            clearPendingException(ctx);
        }

        // Clone clonable ShadowRoot (even on shallow clone, per DOM spec)
        const src_sr = JS_GetPropertyStr(ctx, node, "_shadowRoot");
        if (src_sr.tag == JS_TAG_OBJECT && !jsIsNull(src_sr)) {
            const clo_v = JS_GetPropertyStr(ctx, src_sr, "clonable");
            const is_clonable = jsToBool(ctx, clo_v);
            JS_FreeValue(ctx, clo_v);
            if (is_clonable) {
                const dst_sr = JS_GetPropertyStr(ctx, clone, "_shadowRoot");
                const has_dst_sr = dst_sr.tag == JS_TAG_OBJECT && !jsIsNull(dst_sr);
                JS_FreeValue(ctx, dst_sr);
                const attach_fn = JS_GetPropertyStr(ctx, clone, "attachShadow");
                if (!has_dst_sr && JS_IsFunction(ctx, attach_fn)) {
                    const init_obj = JS_NewObject(ctx);
                    let sr_mode = JS_GetPropertyStr(ctx, src_sr, "mode");
                    if (sr_mode.tag != JS_TAG_STRING) {
                        JS_FreeValue(ctx, sr_mode);
                        sr_mode = jsNewString(ctx, "open");
                    }
                    const sr_df = JS_GetPropertyStr(ctx, src_sr, "delegatesFocus");
                    const sr_ser = JS_GetPropertyStr(ctx, src_sr, "serializable");
                    let sr_sa = JS_GetPropertyStr(ctx, src_sr, "slotAssignment");
                    if (sr_sa.tag != JS_TAG_STRING) {
                        JS_FreeValue(ctx, sr_sa);
                        sr_sa = jsNewString(ctx, "named");
                    }
                    * = JS_SetPropertyStr(ctx, init_obj, "mode", sr_mode);
                    * = JS_SetPropertyStr(ctx, init_obj, "clonable", jsBool(true));
                    * = JS_SetPropertyStr(ctx, init_obj, "delegatesFocus", jsBool(jsToBool(ctx, sr_df)));
                    * = JS_SetPropertyStr(ctx, init_obj, "serializable", jsBool(jsToBool(ctx, sr_ser)));
                    * = JS_SetPropertyStr(ctx, init_obj, "slotAssignment", sr_sa);
                    const sr_has_cer = JS_GetPropertyStr(ctx, src_sr, "_hasCustomElementRegistry");
                    let has_cer = false;
                    if (jsIsException(sr_has_cer)) {
                        clearPendingException(ctx);
                    } else {
                        has_cer = jsToBool(ctx, sr_has_cer);
                        JS_FreeValue(ctx, sr_has_cer);
                    }
                    let sr_cer_copy = jsNull();
                    if (has_cer) {
                        let sr_cer = JS_GetPropertyStr(ctx, src_sr, "_customElementRegistry");
                        if (jsIsException(sr_cer)) {
                            clearPendingException(ctx);
                            sr_cer = jsNull();
                        } else if (jsIsUndefined(sr_cer)) {
                            JS_FreeValue(ctx, sr_cer);
                            sr_cer = jsNull();
                        }
                        sr_cer_copy = JS_DupValue(ctx, sr_cer);
                        * = JS_SetPropertyStr(ctx, init_obj, "customElementRegistry", sr_cer);
                    }
                    JS_FreeValue(ctx, sr_df);
                    JS_FreeValue(ctx, sr_ser);
                    let a_args: [1]JSValue = [init_obj];
                    const cloned_sr = unsafe { JS_Call(ctx, attach_fn, clone, 1, @ptrCast(&a_args[0])) };
                    JS_FreeValue(ctx, init_obj);
                    if (!jsIsException(cloned_sr) && cloned_sr.tag == JS_TAG_OBJECT && !jsIsNull(cloned_sr)) {
                        if (has_cer) {
                            * = JS_DefinePropertyValueStr(ctx, cloned_sr, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                            * = JS_DefinePropertyValueStr(ctx, cloned_sr, "_customElementRegistry", JS_DupValue(ctx, sr_cer_copy), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                            if (sr_cer_copy.tag == JS_TAG_OBJECT && !jsIsNull(sr_cer_copy)) {
                                const clone_od = JS_GetPropertyStr(ctx, clone, "ownerDocument");
                                if (jsIsException(clone_od)) {
                                    clearPendingException(ctx);
                                } else {
                                    registerScopedRegistryDoc(ctx, sr_cer_copy, clone_od);
                                    JS_FreeValue(ctx, clone_od);
                                }
                            }
                        }
                        const sr_kids = ensureChildren(ctx, src_sr);
                        const sr_klen = getArrayLength(ctx, sr_kids);
                        let ski: i32 = 0;
                        while (ski < sr_klen) : (ski += 1) {
                            const sk = JS_GetPropertyUint32(ctx, sr_kids, @as(u32, @intCast(ski)));
                            const csk = cloneNodeImpl(ctx, sk, true);
                            JS_FreeValue(ctx, sk);
                            if (!jsIsException(csk)) {
                                if (has_cer && csk.tag == JS_TAG_OBJECT && !jsIsNull(csk)) {
                                    const c_has = JS_GetPropertyStr(ctx, csk, "_hasCustomElementRegistry");
                                    let c_has_explicit = false;
                                    if (jsIsException(c_has)) {
                                        clearPendingException(ctx);
                                    } else {
                                        c_has_explicit = jsToBool(ctx, c_has);
                                        JS_FreeValue(ctx, c_has);
                                    }
                                    if (!c_has_explicit) {
                                        * = JS_DefinePropertyValueStr(ctx, csk, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                        * = JS_DefinePropertyValueStr(ctx, csk, "_customElementRegistry", JS_DupValue(ctx, sr_cer_copy), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                    }
                                }
                                let ca: [1]JSValue = [csk];
                                const cr = qjs_node_append_child(ctx, cloned_sr, 1, unsafe { @ptrCast(&ca[0]) });
                                if (jsIsException(cr)) clearPendingException(ctx) else JS_FreeValue(ctx, cr);
                                JS_FreeValue(ctx, csk);
                            } else {
                                clearPendingException(ctx);
                            }
                        }
                        JS_FreeValue(ctx, sr_kids);
                    } else if (jsIsException(cloned_sr)) {
                        clearPendingException(ctx);
                    }
                    JS_FreeValue(ctx, sr_cer_copy);
                    JS_FreeValue(ctx, cloned_sr);
                }
                JS_FreeValue(ctx, attach_fn);
            }
        }
        JS_FreeValue(ctx, src_sr);

        if (deep) {
            if (isTemplateElement(ctx, node)) {
                const src_content = JS_GetPropertyStr(ctx, node, "content");
                const dst_content = JS_GetPropertyStr(ctx, clone, "content");
                if (src_content.tag == JS_TAG_OBJECT && !jsIsNull(src_content) &&
                    dst_content.tag == JS_TAG_OBJECT && !jsIsNull(dst_content)) {
                    const tc_kids = ensureChildren(ctx, src_content);
                    const tc_len = getArrayLength(ctx, tc_kids);
                    let tci: i32 = 0;
                    while (tci < tc_len) : (tci += 1) {
                        const tk = JS_GetPropertyUint32(ctx, tc_kids, @as(u32, @intCast(tci)));
                        const ctk = cloneNodeImpl(ctx, tk, true);
                        JS_FreeValue(ctx, tk);
                        if (jsIsException(ctk)) {
                            JS_FreeValue(ctx, tc_kids);
                            JS_FreeValue(ctx, src_content);
                            JS_FreeValue(ctx, dst_content);
                            JS_FreeValue(ctx, clone);
                            return ctk;
                        }
                        let ta: [1]JSValue = [ctk];
                        const tr = qjs_node_append_child(ctx, dst_content, 1, unsafe { @ptrCast(&ta[0]) });
                        JS_FreeValue(ctx, ctk);
                        if (jsIsException(tr)) {
                            JS_FreeValue(ctx, tc_kids);
                            JS_FreeValue(ctx, src_content);
                            JS_FreeValue(ctx, dst_content);
                            JS_FreeValue(ctx, clone);
                            return tr;
                        }
                        JS_FreeValue(ctx, tr);
                    }
                    JS_FreeValue(ctx, tc_kids);
                }
                JS_FreeValue(ctx, src_content);
                JS_FreeValue(ctx, dst_content);
            }
            const kids = ensureChildren(ctx, node);
            defer JS_FreeValue(ctx, kids);
            const klen = getArrayLength(ctx, kids);
            let ki: i32 = 0;
            while (ki < klen) : (ki += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
                const ck = cloneNodeImpl(ctx, k, true);
                JS_FreeValue(ctx, k);
                if (jsIsException(ck)) {
                    JS_FreeValue(ctx, clone);
                    return ck;
                }
                let a: [1]JSValue = [ck];
                const r = qjs_node_append_child(ctx, clone, 1, unsafe { @ptrCast(&a[0]) });
                JS_FreeValue(ctx, ck);
                if (jsIsException(r)) {
                    JS_FreeValue(ctx, clone);
                    return r;
                }
                JS_FreeValue(ctx, r);
            }
        }
        return clone;
    }

    if (nt == DOCUMENT_TYPE_NODE) {
        const dt_ctor = JS_GetPropertyStr(ctx, global, "DocumentType");
        let proto = if (dt_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, dt_ctor)) JS_GetPropertyStr(ctx, dt_ctor, "prototype") else jsNull();
        JS_FreeValue(ctx, dt_ctor);
        if (proto.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, proto);
            const node_ctor = JS_GetPropertyStr(ctx, global, "Node");
            proto = if (node_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, node_ctor)) JS_GetPropertyStr(ctx, node_ctor, "prototype") else jsNull();
            JS_FreeValue(ctx, node_ctor);
        }
        const dt = JS_NewObject(ctx);
        if (proto.tag == JS_TAG_OBJECT) {
            * = JS_SetPrototype(ctx, dt, proto);
        }
        JS_FreeValue(ctx, proto);

        const dt_name = JS_GetPropertyStr(ctx, node, "name");
        const dt_pid = JS_GetPropertyStr(ctx, node, "publicId");
        const dt_sid = JS_GetPropertyStr(ctx, node, "systemId");
        const dt_name_v = if (dt_name.tag == JS_TAG_STRING) JS_DupValue(ctx, dt_name) else jsNewString(ctx, "");
        const dt_pid_v = if (dt_pid.tag == JS_TAG_STRING) JS_DupValue(ctx, dt_pid) else jsNewString(ctx, "");
        const dt_sid_v = if (dt_sid.tag == JS_TAG_STRING) JS_DupValue(ctx, dt_sid) else jsNewString(ctx, "");
        JS_FreeValue(ctx, dt_name);
        JS_FreeValue(ctx, dt_pid);
        JS_FreeValue(ctx, dt_sid);

        * = JS_DefinePropertyValueStr(ctx, dt, "nodeType", jsInt(DOCUMENT_TYPE_NODE), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dt, "nodeName", JS_DupValue(ctx, dt_name_v), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dt, "_dtName", dt_name_v, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dt, "_dtPublicId", dt_pid_v, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dt, "_dtSystemId", dt_sid_v, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dt, "ownerDocument", JS_DupValue(ctx, owner_doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dt, "parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        return dt;
    }

    if (nt == DOCUMENT_NODE) {
        const xml_ctor = JS_GetPropertyStr(ctx, global, "XMLDocument");
        defer JS_FreeValue(ctx, xml_ctor);
        const xml_proto = if (JS_IsFunction(ctx, xml_ctor)) JS_GetPropertyStr(ctx, xml_ctor, "prototype") else jsUndefined();
        defer JS_FreeValue(ctx, xml_proto);

        let is_xml_doc = false;
        if (xml_proto.tag == JS_TAG_OBJECT) {
            const is_p = callMethod1(ctx, xml_proto, "isPrototypeOf", node);
            is_xml_doc = jsToBool(ctx, is_p);
            JS_FreeValue(ctx, is_p);
        }
        if (!is_xml_doc) {
            const node_ctor_prop = JS_GetPropertyStr(ctx, node, "constructor");
            if (JS_IsFunction(ctx, xml_ctor) && jsSameObject(node_ctor_prop, xml_ctor)) {
                is_xml_doc = true;
            }
            JS_FreeValue(ctx, node_ctor_prop);
        }
        const orig_is_html = JS_GetPropertyStr(ctx, node, "_isHtml");
        defer JS_FreeValue(ctx, orig_is_html);
        const orig_ct = JS_GetPropertyStr(ctx, node, "contentType");
        defer JS_FreeValue(ctx, orig_ct);
        const alloc_doc = std.heap.c_allocator;
        const orig_ct_s_ob = jsStringOrEmpty(ctx, orig_ct, alloc_doc);
        const orig_ct_s = orig_ct_s_ob.asSlice();
        if (!is_xml_doc && orig_is_html.tag == JS_TAG_BOOL && !jsToBool(ctx, orig_is_html) &&
            orig_ct.tag == JS_TAG_STRING && !std.mem.eql(u8, orig_ct_s, "text/html")) {
            is_xml_doc = true;
        }

        let c = jsNull();
        let dummy: [1]JSValue = [jsUndefined()];
        if (is_xml_doc && JS_IsFunction(ctx, xml_ctor)) {
            c = unsafe { JS_CallConstructor(ctx, xml_ctor, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(c)) {
                clearPendingException(ctx);
                JS_FreeValue(ctx, c);
                c = jsNull();
            }
        }
        if (c.tag != JS_TAG_OBJECT) {
            const doc_ctor = JS_GetPropertyStr(ctx, global, "Document");
            defer JS_FreeValue(ctx, doc_ctor);
            c = if (JS_IsFunction(ctx, doc_ctor)) unsafe { JS_CallConstructor(ctx, doc_ctor, 0, @ptrCast(&dummy[0])) } else jsNull();
            if (c.tag == JS_TAG_OBJECT && is_xml_doc && xml_proto.tag == JS_TAG_OBJECT) {
                * = JS_SetPrototype(ctx, c, xml_proto);
            }
        }
        if (c.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, c);
            return JS_DupValue(ctx, node);
        }

        if (is_xml_doc) {
            * = JS_SetPropertyStr(ctx, c, "_isHtml", jsBool(false));
        }
        if (orig_ct.tag == JS_TAG_STRING && orig_ct_s.len > 0) {
            * = JS_SetPropertyStr(ctx, c, "_contentType", JS_DupValue(ctx, orig_ct));
            if (is_xml_doc) {
                * = JS_DefinePropertyValueStr(ctx, c, "contentType", JS_DupValue(ctx, orig_ct), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        }
        const orig_compat = JS_GetPropertyStr(ctx, node, "compatMode");
        if (orig_compat.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, c, "_compatMode", JS_DupValue(ctx, orig_compat));
        }
        JS_FreeValue(ctx, orig_compat);
        * = JS_SetPropertyStr(ctx, c, "_doctype", jsNull());

        if (deep) {
            const kids = ensureChildren(ctx, node);
            defer JS_FreeValue(ctx, kids);
            const klen = getArrayLength(ctx, kids);
            let ki: i32 = 0;
            let saw_doctype = false;
            while (ki < klen) : (ki += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
                const k_is_dt = getNodeType(ctx, k) == DOCUMENT_TYPE_NODE;
                const ck = cloneNodeImpl(ctx, k, true);
                JS_FreeValue(ctx, k);
                if (!jsIsException(ck) && ck.tag == JS_TAG_OBJECT) {
                    if (k_is_dt) {
                        saw_doctype = true;
                        * = JS_SetPropertyStr(ctx, c, "_doctype", JS_DupValue(ctx, ck));
                    }
                    let a: [1]JSValue = [ck];
                    const r = qjs_node_append_child(ctx, c, 1, unsafe { @ptrCast(&a[0]) });
                    if (jsIsException(r)) clearPendingException(ctx);
                    JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, ck);
            }
            if (!saw_doctype) {
                const orig_dt = JS_GetPropertyStr(ctx, node, "doctype");
                if (orig_dt.tag == JS_TAG_OBJECT && getNodeType(ctx, orig_dt) == DOCUMENT_TYPE_NODE) {
                    const ck_dt = cloneNodeImpl(ctx, orig_dt, true);
                    if (!jsIsException(ck_dt) && ck_dt.tag == JS_TAG_OBJECT) {
                        let a: [1]JSValue = [ck_dt];
                        const r = qjs_node_append_child(ctx, c, 1, unsafe { @ptrCast(&a[0]) });
                        if (jsIsException(r)) clearPendingException(ctx);
                        JS_FreeValue(ctx, r);
                    }
                    JS_FreeValue(ctx, ck_dt);
                }
                JS_FreeValue(ctx, orig_dt);
            }
        }
        return c;
    }

    return JS_DupValue(ctx, node);
}

@c fn qjs_node_clone_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    let s = getNodeCoreState(ctx);
    if (s != null && s.?.clone_depth > 128) {
        return webidlThrowTypeError(ctx, "cloneNode depth exceeded");
    }
    if (s != null) s.?.clone_depth += 1;
    const deep = if (argc >= 1) jsToBool(ctx, unsafe { argv[0] }) else false;
    const res = cloneNodeImpl(ctx, this_val, deep);
    if (s != null) s.?.clone_depth -= 1;
    return res;
}

@c fn qjs_node_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return JS_NewObject(ctx);
}

// ============================================================================
// Node.prototype Getters & Setters
// ============================================================================

fn checkNodeReceiver(ctx: *JSContext, this_val: JSValue): i32 {
    if (this_val.tag != JS_TAG_OBJECT || unsafe { this_val.u.uint64 == 0 }) {
        * = webidlThrowTypeError(ctx, "Illegal invocation");
        return 0;
    }
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        return 0;
    }
    let nt: i32 = 0;
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v) || JS_ToInt32(ctx, &nt, nt_v) < 0 || nt < 1 || nt > 12) {
        JS_FreeValue(ctx, nt_v);
        * = webidlThrowTypeError(ctx, "Illegal invocation");
        return 0;
    }
    JS_FreeValue(ctx, nt_v);
    return nt;
}

@c fn qjs_node_get_first_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    const kids = ensureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);
    if (getArrayLength(ctx, kids) > 0) {
        return JS_GetPropertyUint32(ctx, kids, 0);
    }
    return jsNull();
}

@c fn qjs_node_get_last_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    const kids = ensureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLength(ctx, kids);
    if (len > 0) {
        return JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(len - 1)));
    }
    return jsNull();
}

@c fn qjs_node_get_previous_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, p);
    if (p.tag != JS_TAG_OBJECT) return jsNull();
    const kids = ensureChildren(ctx, p);
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLength(ctx, kids);
    const my_nid = getNodeId(ctx, this_val);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        const is_match = jsSameObject(k, this_val) || (my_nid > 0 && getNodeId(ctx, k) == my_nid);
        JS_FreeValue(ctx, k);
        if (is_match) {
            return if (i > 0) JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i - 1))) else jsNull();
        }
    }
    return jsNull();
}

@c fn qjs_node_get_next_sibling(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, p);
    if (p.tag != JS_TAG_OBJECT) return jsNull();
    const kids = ensureChildren(ctx, p);
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLength(ctx, kids);
    const my_nid = getNodeId(ctx, this_val);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        const is_match = jsSameObject(k, this_val) || (my_nid > 0 && getNodeId(ctx, k) == my_nid);
        JS_FreeValue(ctx, k);
        if (is_match) {
            return if (i + 1 < len) JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i + 1))) else jsNull();
        }
    }
    return jsNull();
}

@c fn qjs_node_get_parent_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
    if (p.tag == JS_TAG_OBJECT && getNodeType(ctx, p) == ELEMENT_NODE) {
        return p;
    }
    JS_FreeValue(ctx, p);
    return jsNull();
}

@c fn qjs_node_get_is_connected(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    return jsBool(nodeIsConnected(ctx, this_val));
}

@c fn qjs_node_get_node_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const nt = checkNodeReceiver(ctx, this_val);
    if (nt == 0) return jsException();
    if (nt == TEXT_NODE || nt == CDATA_SECTION_NODE || nt == COMMENT_NODE || nt == PROCESSING_INSTRUCTION_NODE) {
        const d = JS_GetPropertyStr(ctx, this_val, "_data");
        if (!jsIsUndefined(d)) return d;
        JS_FreeValue(ctx, d);
        const data_v = JS_GetPropertyStr(ctx, this_val, "data");
        if (data_v.tag == JS_TAG_STRING) return data_v;
        JS_FreeValue(ctx, data_v);
        const tc = JS_GetPropertyStr(ctx, this_val, "textContent");
        if (tc.tag == JS_TAG_STRING) return tc;
        JS_FreeValue(ctx, tc);
        return jsNewString(ctx, "");
    }
    return jsNull();
}

@c fn qjs_node_set_node_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const nt = checkNodeReceiver(ctx, this_val);
    if (nt == 0) return jsException();
    if (argc < 1) return jsUndefined();
    if (nt == TEXT_NODE || nt == CDATA_SECTION_NODE || nt == COMMENT_NODE || nt == PROCESSING_INSTRUCTION_NODE) {
        return qjs_char_data_set_data(ctx, this_val, argc, argv);
    }
    return jsUndefined();
}

fn collectTextContent(ctx: *JSContext, node: JSValue, out: *OwnedBytes, alloc: std.mem.Allocator) {
    if (node.tag != JS_TAG_OBJECT) return;
    const nt = getNodeType(ctx, node);
    if (nt == TEXT_NODE || nt == CDATA_SECTION_NODE || nt == COMMENT_NODE || nt == PROCESSING_INSTRUCTION_NODE) {
        let d = JS_GetPropertyStr(ctx, node, "_data");
        if (jsIsUndefined(d)) {
            JS_FreeValue(ctx, d);
            d = jsUndefined();
            let st = getNodeCoreState(ctx);
            if (st != null && JS_IsFunction(ctx, st.?.native_el_get_text_content)) {
                let dummy: [1]JSValue = [jsUndefined()];
                const r = unsafe { JS_Call(ctx, st.?.native_el_get_text_content, node, 0, @ptrCast(&dummy[0])) };
                if (!jsIsException(r)) {
                    d = r;
                } else {
                    clearPendingException(ctx);
                    JS_FreeValue(ctx, r);
                }
            }
        }
        if (d.tag == JS_TAG_STRING) {
            if (s_ob := jsValToAllocSlice(ctx, d, alloc)) {
                const s = s_ob.asSlice();
                out.appendSlice(s) catch {};
            }
        }
        JS_FreeValue(ctx, d);
        return;
    }
    if (nt == ELEMENT_NODE || nt == DOCUMENT_FRAGMENT_NODE) {
        const kids = ensureChildren(ctx, node);
        defer JS_FreeValue(ctx, kids);
        const len = getArrayLength(ctx, kids);
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
            const cnt = getNodeType(ctx, c);
            if (cnt == ELEMENT_NODE || cnt == TEXT_NODE || cnt == CDATA_SECTION_NODE) {
                collectTextContent(ctx, c, out, alloc);
            }
            JS_FreeValue(ctx, c);
        }
    }
}

@c fn qjs_element_get_text_content(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const nt = checkNodeReceiver(ctx, this_val);
    if (nt == 0) return jsException();
    if (nt == DOCUMENT_NODE || nt == DOCUMENT_TYPE_NODE) return jsNull();
    if (nt == TEXT_NODE || nt == CDATA_SECTION_NODE || nt == COMMENT_NODE || nt == PROCESSING_INSTRUCTION_NODE) {
        const d = JS_GetPropertyStr(ctx, this_val, "_data");
        if (!jsIsUndefined(d)) return d;
        JS_FreeValue(ctx, d);
        let s = getNodeCoreState(ctx);
        if (s != null && JS_IsFunction(ctx, s.?.native_el_get_text_content)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, s.?.native_el_get_text_content, this_val, 0, @ptrCast(&dummy[0])) };
            if (!jsIsException(r)) return r;
            clearPendingException(ctx);
            JS_FreeValue(ctx, r);
        }
        return jsNewString(ctx, "");
    }

    const kids = ensureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);
    if (getArrayLength(ctx, kids) > 0) {
        const alloc = std.heap.c_allocator;
        let out = OwnedBytes.init(alloc);
        defer out.deinit();
        collectTextContent(ctx, this_val, &out, alloc);
        return jsNewString(ctx, out.items);
    }

    let s = getNodeCoreState(ctx);
    if (s != null && JS_IsFunction(ctx, s.?.native_el_get_text_content)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, s.?.native_el_get_text_content, this_val, 0, @ptrCast(&dummy[0])) };
        if (!jsIsException(r)) return r;
        clearPendingException(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_element_set_text_content(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const nt = checkNodeReceiver(ctx, this_val);
    if (nt == 0) return jsException();
    if (argc < 1) return jsUndefined();
    if (nt == DOCUMENT_NODE || nt == DOCUMENT_TYPE_NODE) return jsUndefined();
    if (nt == TEXT_NODE || nt == CDATA_SECTION_NODE || nt == COMMENT_NODE || nt == PROCESSING_INSTRUCTION_NODE) {
        bumpGlobalEpoch(ctx, "__capsurf_domMutationEpoch");
        return qjs_char_data_set_data(ctx, this_val, argc, argv);
    }

    const alloc = std.heap.c_allocator;
    const old_kids_arr = ensureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, old_kids_arr);
    const old_len = getArrayLength(ctx, old_kids_arr);

    let s = getNodeCoreState(ctx);
    let has_observers = false;
    if (st := s) {
        has_observers = st.active_observers.items.len > 0;
    }
    const global_for_hook = JS_GetGlobalObject(ctx);
    const iter_hook_val = JS_GetPropertyStr(ctx, global_for_hook, "__capsurf_onNodeRemovedForIterators");
    const has_iter_hook = JS_IsFunction(ctx, iter_hook_val);
    JS_FreeValue(ctx, iter_hook_val);
    JS_FreeValue(ctx, global_for_hook);
    const need_mutation_record = has_observers || (old_len > 0 && has_iter_hook);

    let old_kids = ManagedVec<JSValue>.init(alloc);
    defer {
        for (k of old_kids.items) JS_FreeValue(ctx, k);
        old_kids.deinit();
    }
    const was_connected = nodeIsConnected(ctx, this_val);
    let removed_style = false;
    let i: i32 = 0;
    while (i < old_len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, old_kids_arr, @as(u32, @intCast(i)));
        if (k.tag == JS_TAG_OBJECT) {
            if (was_connected) {
                callGlobal1(ctx, "notifyDisconnectedCustomElements", k);
            }
            if (ncInvalidateStyleSubtree(ctx, k, 0)) removed_style = true;
            * = JS_DefinePropertyValueStr(ctx, k, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_SetPropertyStr(ctx, k, "_ownerFragment", jsNull());
        }
        if (need_mutation_record) {
            old_kids.push(k) catch {
                JS_FreeValue(ctx, k);
            };
        } else {
            JS_FreeValue(ctx, k);
        }
    }

    const val_str_ob = jsStringOrEmpty(ctx, unsafe { argv[0] }, alloc);

    const val_str = val_str_ob.asSlice();
    const val_js = jsNewString(ctx, val_str);

    if (s != null && JS_IsFunction(ctx, s.?.native_el_set_text_content)) {
        const sup_prev = pushSuppressTarget(ctx, this_val);
        let args: [1]JSValue = [val_js];
        const r = unsafe { JS_Call(ctx, s.?.native_el_set_text_content, this_val, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) clearPendingException(ctx);
        JS_FreeValue(ctx, r);
        popSuppressTarget(ctx, this_val, sup_prev);
    }
    JS_FreeValue(ctx, val_js);

    * = JS_SetPropertyStr(ctx, old_kids_arr, "length", jsInt(0));
    let new_text = jsNull();
    defer JS_FreeValue(ctx, new_text);
    if (val_str.len > 0) {
        const global = JS_GetGlobalObject(ctx);
        const text_ctor = JS_GetPropertyStr(ctx, global, "Text");
        let targs: [1]JSValue = [jsNewString(ctx, val_str)];
        new_text = if (JS_IsFunction(ctx, text_ctor)) unsafe { JS_CallConstructor(ctx, text_ctor, 1, @ptrCast(&targs[0])) } else jsNull();
        JS_FreeValue(ctx, targs[0]);
        JS_FreeValue(ctx, text_ctor);
        JS_FreeValue(ctx, global);
        if (new_text.tag == JS_TAG_OBJECT) {
            const owner_doc = getOwnerDocOrNull(ctx, this_val);
            * = JS_DefinePropertyValueStr(ctx, new_text, "_parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, new_text, "ownerDocument", if (owner_doc.tag == JS_TAG_OBJECT) owner_doc else JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            if (owner_doc.tag != JS_TAG_OBJECT) JS_FreeValue(ctx, owner_doc);
            arrayPush(ctx, old_kids_arr, new_text);
        }
    }

    let bumped_cssom = false;
    if (tag := getLowerTagName(ctx, this_val, alloc)) {
        if (std.mem.eql(u8, tag, "style")) {
            * = JS_SetPropertyStr(ctx, this_val, "_sheet", jsNull());
            bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
            bumped_cssom = true;
        } else if (std.mem.eql(u8, tag, "textarea") && old_len > 0) {
            const dirty_v = JS_GetPropertyStr(ctx, this_val, "_valueDirty");
            const is_dirty = jsToBool(ctx, dirty_v);
            JS_FreeValue(ctx, dirty_v);
            if (!is_dirty) {
                * = JS_SetPropertyStr(ctx, this_val, "_selectionStart", jsInt(0));
                * = JS_SetPropertyStr(ctx, this_val, "_selectionEnd", jsInt(0));
            }
        }
    }
    if (removed_style && !bumped_cssom) {
        bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
    }
    bumpGlobalEpoch(ctx, "__capsurf_domMutationEpoch");

    if (need_mutation_record && (old_kids.items.len > 0 || new_text.tag == JS_TAG_OBJECT)) {
        const rec = createMutationRecord(ctx, "childList", this_val);
        if (rec.tag == JS_TAG_OBJECT) {
            if (mr := getMutationRecordData(ctx, rec)) {
                for (ok of old_kids.items) arrayPush(ctx, mr.removed_nodes, ok);
                if (new_text.tag == JS_TAG_OBJECT) arrayPush(ctx, mr.added_nodes, new_text);
            }
            notifyMutation(ctx, rec);
        }
        JS_FreeValue(ctx, rec);
    } else if (old_len > 0 || new_text.tag == JS_TAG_OBJECT) {
        bumpGlobalEpoch(ctx, "__treeSeq");
    }
    return jsUndefined();
}

// ============================================================================
// CharacterData & Text Methods
// ============================================================================

fn utf8SeqLen(b: u8): usize {
    if (b < 0x80) return 1;
    if ((b & 0xE0) == 0xC0) return 2;
    if ((b & 0xF0) == 0xE0) return 3;
    if ((b & 0xF8) == 0xF0) return 4;
    return 1;
}

fn utf16Len(s: []const u8): usize {
    let i: usize = 0;
    let u16_len: usize = 0;
    while (i < s.len) {
        const seq = utf8SeqLen(s[i]);
        const step: usize = if (seq == 4 && i + 4 <= s.len) 2 else 1;
        const adv: usize = if (i + seq <= s.len) seq else 1;
        i += adv;
        u16_len += step;
    }
    return u16_len;
}

fn utf16OffsetToUtf8Byte(s: []const u8, utf16_off: usize): usize {
    let i: usize = 0;
    let u16_pos: usize = 0;
    while (i < s.len && u16_pos < utf16_off) {
        const seq = utf8SeqLen(s[i]);
        const step: usize = if (seq == 4 && i + 4 <= s.len) 2 else 1;
        if (u16_pos + step > utf16_off) break;
        const adv: usize = if (i + seq <= s.len) seq else 1;
        i += adv;
        u16_pos += step;
    }
    return i;
}

fn ncToUint32(ctx: *JSContext, pres: *u32, val: JSValue): i32 {
    let f: f64 = 0.0;
    const rc = JS_ToFloat64(ctx, &f, val);
    if (rc < 0) return rc;
    if (std.math.isNan(f) || std.math.isInf(f) || f == 0.0) {
        pres.* = 0;
        return 0;
    }
    const t = @trunc(f);
    const m = @mod(t, 4294967296.0);
    const u = if (m < 0.0) m + 4294967296.0 else m;
    pres.* = @as(u32, @intFromFloat(u));
    return 0;
}

fn ncToDomString(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator, legacy_null_to_empty: bool): OwnedBytes? {
    if (legacy_null_to_empty && jsIsNull(val)) return OwnedBytes.init(alloc);
    return jsValToAllocSlice(ctx, val, alloc);
}

fn ncToUtf16Alloc(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator, legacy_null_to_empty: bool): ManagedVec<u16>? {
    if (legacy_null_to_empty && jsIsNull(val)) return ManagedVec<u16>.init(alloc);
    let len: usize = 0;
    const ptr = JS_ToCStringLenUTF16(ctx, &len, val);
    if (ptr == null) return null;
    defer JS_FreeCStringUTF16(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    let out = ManagedVec<u16>.init(alloc);
    out.appendSlice(s) catch return null;
    return out;
}

fn ncUtf16OrEmpty(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ManagedVec<u16> {
    if (jsIsNull(val) || jsIsUndefined(val)) return ManagedVec<u16>.init(alloc);
    if (s := ncToUtf16Alloc(ctx, val, alloc, false)) {
        return s;
    }
    clearPendingException(ctx);
    return ManagedVec<u16>.init(alloc);
}

fn characterDataReplaceDataImpl(ctx: *JSContext, node: JSValue, offset: u32, count: u32, data_val: JSValue, legacy_null_to_empty: bool): JSValue {
    const alloc = std.heap.c_allocator;
    const cur_val = JS_GetPropertyStr(ctx, node, "data");
    const cur_u16_v = ncUtf16OrEmpty(ctx, cur_val, alloc);
    const cur_u16 = cur_u16_v.asSlice();
    JS_FreeValue(ctx, cur_val);

    const len_u16 = cur_u16.len;
    const off_u = @as(usize, offset);
    if (off_u > len_u16) {
        return throwDomErrorWithCode(ctx, "IndexSizeError", "IndexSizeError", 1);
    }
    const cnt_u = @as(usize, count);
    const end_u16 = if (cnt_u > len_u16 - off_u) len_u16 else off_u + cnt_u;
    const ins_u16_opt = ncToUtf16Alloc(ctx, data_val, alloc, legacy_null_to_empty);
    if (ins_u16_opt == null) return jsException();
    const ins_u16_v = ins_u16_opt.?;
    const ins_u16 = ins_u16_v.asSlice();

    let out = ManagedVec<u16>.init(alloc);
    out.appendSlice(cur_u16[0..off_u]) catch {};
    out.appendSlice(ins_u16) catch {};
    out.appendSlice(cur_u16[end_u16..]) catch {};

    const new_js = jsNewStringUTF16(ctx, out.items);
    defer JS_FreeValue(ctx, new_js);
    * = JS_SetPropertyStr(ctx, node, "_data", JS_DupValue(ctx, new_js));
    let s = getNodeCoreState(ctx);
    if (s != null && JS_IsFunction(ctx, s.?.native_el_set_text_content)) {
        const sup_prev = pushSuppressTarget(ctx, node);
        let args: [1]JSValue = [new_js];
        const r = unsafe { JS_Call(ctx, s.?.native_el_set_text_content, node, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) clearPendingException(ctx);
        JS_FreeValue(ctx, r);
        popSuppressTarget(ctx, node, sup_prev);
    }

    bumpGlobalEpoch(ctx, "__capsurf_domMutationEpoch");
    const parent = JS_GetPropertyStr(ctx, node, "parentNode");
    if (parent.tag == JS_TAG_OBJECT) {
        if (getNodeType(ctx, parent) == ELEMENT_NODE) {
            if (ptag := getLowerTagName(ctx, parent, alloc)) {
                if (std.mem.eql(u8, ptag, "style")) {
                    if (s != null && JS_IsFunction(ctx, s.?.native_el_set_text_content)) {
                        const parent_tc = JS_GetPropertyStr(ctx, parent, "textContent");
                        let tc_buf = OwnedBytes.init(alloc);
                        defer tc_buf.deinit();
                        let has_text_child = false;
                        const cnodes = JS_GetPropertyStr(ctx, parent, "childNodes");
                        if (cnodes.tag == JS_TAG_OBJECT) {
                            const clen = getArrayLength(ctx, cnodes);
                            let ci: i32 = 0;
                            while (ci < clen) : (ci += 1) {
                                const ch = JS_GetPropertyUint32(ctx, cnodes, @as(u32, @intCast(ci)));
                                if (ch.tag == JS_TAG_OBJECT && getNodeType(ctx, ch) == TEXT_NODE) {
                                    has_text_child = true;
                                    let dv = JS_GetPropertyStr(ctx, ch, "_data");
                                    if (dv.tag != JS_TAG_STRING) {
                                        JS_FreeValue(ctx, dv);
                                        dv = JS_GetPropertyStr(ctx, ch, "data");
                                    }
                                    if (dv.tag == JS_TAG_STRING) {
                                        if (ds_ob := jsValToAllocSlice(ctx, dv, alloc)) {
                                            const ds = ds_ob.asSlice();
                                            tc_buf.appendSlice(ds) catch {};
                                        }
                                    }
                                    JS_FreeValue(ctx, dv);
                                }
                                JS_FreeValue(ctx, ch);
                            }
                        }
                        JS_FreeValue(ctx, cnodes);

                        let use_fallback = false;
                        if (parent_tc.tag != JS_TAG_STRING) {
                            use_fallback = true;
                        } else if (ptc_ob := jsValToAllocSlice(ctx, parent_tc, alloc)) {
                            const ptc_s = ptc_ob.asSlice();
                            if (ptc_s.len == 0 || (has_text_child && !std.mem.eql(u8, ptc_s, tc_buf.items))) {
                                use_fallback = true;
                            }
                        } else {
                            use_fallback = true;
                        }

                        const final_tc = if (use_fallback) (if (has_text_child) jsNewString(ctx, tc_buf.items) else JS_DupValue(ctx, new_js)) else JS_DupValue(ctx, parent_tc);
                        const sup_parent = pushSuppressTarget(ctx, parent);
                        let pargs: [1]JSValue = [final_tc];
                        const pr = unsafe { JS_Call(ctx, s.?.native_el_set_text_content, parent, 1, @ptrCast(&pargs[0])) };
                        if (jsIsException(pr)) clearPendingException(ctx);
                        JS_FreeValue(ctx, pr);
                        popSuppressTarget(ctx, parent, sup_parent);
                        JS_FreeValue(ctx, final_tc);
                        JS_FreeValue(ctx, parent_tc);
                    }
                    * = JS_SetPropertyStr(ctx, parent, "_sheet", jsNull());
                    bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
                }
            }
        }
    }
    JS_FreeValue(ctx, parent);

    const actual_count_u16 = @as(i32, @intCast(end_u16 - off_u));
    const ins_len_u16 = @as(i32, @intCast(ins_u16.len));
    callGlobal4(
        ctx,
        "__capsurf_rangeOnReplaceData",
        node,
        jsInt(@as(i32, @intCast(off_u))),
        jsInt(actual_count_u16),
        jsInt(ins_len_u16),
    );

    const rec = createMutationRecord(ctx, "characterData", node);
    if (rec.tag == JS_TAG_OBJECT) {
        if (mr := getMutationRecordData(ctx, rec)) {
            JS_FreeValue(ctx, mr.old_value);
            mr.old_value = jsNewStringUTF16(ctx, cur_u16);
        }
        notifyMutation(ctx, rec);
    }
    JS_FreeValue(ctx, rec);
    return jsUndefined();
}

pub fn nodeCoreSyncNativeTextContent(ctx: *JSContext, node: JSValue, text_val: JSValue) {
    let s = getNodeCoreState(ctx);
    if (s != null && JS_IsFunction(ctx, s.?.native_el_set_text_content)) {
        let args: [1]JSValue = [text_val];
        const r = unsafe { JS_Call(ctx, s.?.native_el_set_text_content, node, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) clearPendingException(ctx);
        JS_FreeValue(ctx, r);
    }
}

@c fn qjs_nc_character_data_replace_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsUndefined();
    const node = unsafe { argv[0] };
    if (node.tag != JS_TAG_OBJECT) return jsUndefined();
    let offset: u32 = 0;
    let count: u32 = 0;
    if (ncToUint32(ctx, &offset, unsafe { argv[1] }) < 0) return jsException();
    if (ncToUint32(ctx, &count, unsafe { argv[2] }) < 0) return jsException();
    const data_val = unsafe { argv[3] };
    return characterDataReplaceDataImpl(ctx, node, offset, count, data_val, false);
}

fn ncHasOwnCtor(ctx: *JSContext, this_val: JSValue): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = JS_GetPropertyStr(ctx, g, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
    defer JS_FreeValue(ctx, obj_proto);
    const has_own_fn = JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty");
    defer JS_FreeValue(ctx, has_own_fn);
    if (JS_IsFunction(ctx, has_own_fn)) {
        const key_val = jsNewString(ctx, "constructor");
        let args: [1]JSValue = [key_val];
        const has_own = unsafe { JS_Call(ctx, has_own_fn, this_val, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, key_val);
        const is_proto = jsToBool(ctx, has_own);
        JS_FreeValue(ctx, has_own);
        if (is_proto) return true;
    }
    return false;
}

fn ncRequireCharDataBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) return false;
    if (ncHasOwnCtor(ctx, this_val)) return false;
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        clearPendingException(ctx);
        return false;
    }
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    return nt == TEXT_NODE || nt == CDATA_SECTION_NODE || nt == 7 || nt == COMMENT_NODE;
}

fn ncRequireTextBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) return false;
    if (ncHasOwnCtor(ctx, this_val)) return false;
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        clearPendingException(ctx);
        return false;
    }
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    return nt == TEXT_NODE || nt == CDATA_SECTION_NODE;
}

fn ncRequirePiBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) return false;
    if (ncHasOwnCtor(ctx, this_val)) return false;
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        clearPendingException(ctx);
        return false;
    }
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    return nt == 7;
}

@c fn qjs_char_data_get_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!ncRequireCharDataBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = JS_GetPropertyStr(ctx, this_val, "_data");
    if (!jsIsUndefined(d)) return d;
    JS_FreeValue(ctx, d);
    const tc = JS_GetPropertyStr(ctx, this_val, "textContent");
    if (tc.tag == JS_TAG_STRING) return tc;
    JS_FreeValue(ctx, tc);
    return jsNewString(ctx, "");
}

@c fn qjs_char_data_set_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ncRequireCharDataBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = JS_GetPropertyStr(ctx, this_val, "data");
    const alloc = std.heap.c_allocator;
    const old_s = ncUtf16OrEmpty(ctx, d, alloc);
    JS_FreeValue(ctx, d);
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const old_u16_len = @as(u32, @intCast(old_s.len));
    return characterDataReplaceDataImpl(ctx, this_val, 0, old_u16_len, v, true);
}

@c fn qjs_char_data_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!ncRequireCharDataBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = qjs_char_data_get_data(ctx, this_val, 0, argv);
    defer JS_FreeValue(ctx, d);
    const alloc = std.heap.c_allocator;
    const s = ncUtf16OrEmpty(ctx, d, alloc);
    return jsInt(@as(i32, @intCast(s.len)));
}

@c fn qjs_char_data_substring(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ncRequireCharDataBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return webidlThrowTypeError(ctx, "2 arguments required");
    let offset: u32 = 0;
    let count: u32 = 0;
    if (ncToUint32(ctx, &offset, unsafe { argv[0] }) < 0) return jsException();
    if (ncToUint32(ctx, &count, unsafe { argv[1] }) < 0) return jsException();
    const d = qjs_char_data_get_data(ctx, this_val, 0, argv);
    defer JS_FreeValue(ctx, d);
    const alloc = std.heap.c_allocator;
    const s = ncUtf16OrEmpty(ctx, d, alloc);
    const len_u16 = s.len;
    const off_u = @as(usize, offset);
    if (off_u > len_u16) {
        return throwDomErrorWithCode(ctx, "IndexSizeError", "IndexSizeError", 1);
    }
    const cnt_u = @as(usize, count);
    const end_u16 = if (cnt_u > len_u16 - off_u) len_u16 else off_u + cnt_u;
    return jsNewStringUTF16(ctx, s.items[off_u..end_u16]);
}

@c fn qjs_char_data_append(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ncRequireCharDataBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "1 argument required");
    const d = qjs_char_data_get_data(ctx, this_val, 0, argv);
    defer JS_FreeValue(ctx, d);
    const alloc = std.heap.c_allocator;
    const s = ncUtf16OrEmpty(ctx, d, alloc);
    const len_u16 = @as(u32, @intCast(s.len));
    return characterDataReplaceDataImpl(ctx, this_val, len_u16, 0, unsafe { argv[0] }, false);
}

@c fn qjs_char_data_insert(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ncRequireCharDataBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return webidlThrowTypeError(ctx, "2 arguments required");
    let offset: u32 = 0;
    if (ncToUint32(ctx, &offset, unsafe { argv[0] }) < 0) return jsException();
    return characterDataReplaceDataImpl(ctx, this_val, offset, 0, unsafe { argv[1] }, false);
}

@c fn qjs_char_data_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ncRequireCharDataBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return webidlThrowTypeError(ctx, "2 arguments required");
    let offset: u32 = 0;
    let count: u32 = 0;
    if (ncToUint32(ctx, &offset, unsafe { argv[0] }) < 0) return jsException();
    if (ncToUint32(ctx, &count, unsafe { argv[1] }) < 0) return jsException();
    const empty_s = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, empty_s);
    return characterDataReplaceDataImpl(ctx, this_val, offset, count, empty_s, false);
}

@c fn qjs_char_data_replace(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ncRequireCharDataBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 3) return webidlThrowTypeError(ctx, "3 arguments required");
    let offset: u32 = 0;
    let count: u32 = 0;
    if (ncToUint32(ctx, &offset, unsafe { argv[0] }) < 0) return jsException();
    if (ncToUint32(ctx, &count, unsafe { argv[1] }) < 0) return jsException();
    return characterDataReplaceDataImpl(ctx, this_val, offset, count, unsafe { argv[2] }, false);
}

@c fn qjs_text_split_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ncRequireTextBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "1 argument required");
    let offset: u32 = 0;
    if (ncToUint32(ctx, &offset, unsafe { argv[0] }) < 0) return jsException();
    const d = qjs_char_data_get_data(ctx, this_val, 0, argv);
    defer JS_FreeValue(ctx, d);
    const alloc = std.heap.c_allocator;
    const s = ncUtf16OrEmpty(ctx, d, alloc);
    const len_u16 = s.len;
    const off_u = @as(usize, offset);
    if (off_u > len_u16) {
        return throwDomErrorWithCode(ctx, "Failed to execute 'splitText' on 'Text': The offset is larger than the Text node's length.", "IndexSizeError", 1);
    }

    const tail_s = jsNewStringUTF16(ctx, s.items[off_u..]);
    defer JS_FreeValue(ctx, tail_s);
    const global = JS_GetGlobalObject(ctx);
    const text_ctor = JS_GetPropertyStr(ctx, global, "Text");
    let targs: [1]JSValue = [tail_s];
    const new_node = if (JS_IsFunction(ctx, text_ctor)) unsafe { JS_CallConstructor(ctx, text_ctor, 1, @ptrCast(&targs[0])) } else jsNull();
    JS_FreeValue(ctx, text_ctor);
    JS_FreeValue(ctx, global);

    if (new_node.tag == JS_TAG_OBJECT) {
        const owner_doc = getOwnerDocOrNull(ctx, this_val);
        * = JS_DefinePropertyValueStr(ctx, new_node, "ownerDocument", owner_doc, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        webidlBindReceiverRealmProto(ctx, new_node, this_val, "Text");
    }

    const parent = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, parent);
    let node_idx: i32 = -1;
    if (parent.tag == JS_TAG_OBJECT) {
        const kids = ensureChildren(ctx, parent);
        node_idx = arrayIndexOf(ctx, kids, this_val);
        JS_FreeValue(ctx, kids);
    }

    const head_s = jsNewStringUTF16(ctx, s.items[0..off_u]);
    * = JS_SetPropertyStr(ctx, this_val, "_data", JS_DupValue(ctx, head_s));
    let st = getNodeCoreState(ctx);
    if (st != null && JS_IsFunction(ctx, st.?.native_el_set_text_content)) {
        let args: [1]JSValue = [head_s];
        const r = unsafe { JS_Call(ctx, st.?.native_el_set_text_content, this_val, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) clearPendingException(ctx);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, head_s);

    if (parent.tag == JS_TAG_OBJECT && new_node.tag == JS_TAG_OBJECT) {
        const next_sib = qjs_node_get_next_sibling(ctx, this_val, 0, argv);
        defer JS_FreeValue(ctx, next_sib);
        let iargs: [2]JSValue = [new_node, next_sib];
        g_suppress_range_insert_depth += 1;
        const r = qjs_node_insert_before(ctx, parent, 2, unsafe { @ptrCast(&iargs[0]) });
        g_suppress_range_insert_depth -= 1;
        if (jsIsException(r)) clearPendingException(ctx);
        JS_FreeValue(ctx, r);
    }

    if (new_node.tag == JS_TAG_OBJECT) {
        const g = JS_GetGlobalObject(ctx);
        const fn_v = JS_GetPropertyStr(ctx, g, "__capsurf_rangeOnSplitText");
        if (JS_IsFunction(ctx, fn_v)) {
            let rargs: [5]JSValue = [this_val, new_node, jsInt(@as(i32, @intCast(offset))), parent, jsInt(node_idx)];
            const rr = unsafe { JS_Call(ctx, fn_v, g, 5, @ptrCast(&rargs[0])) };
            if (jsIsException(rr)) clearPendingException(ctx) else JS_FreeValue(ctx, rr);
        }
        JS_FreeValue(ctx, fn_v);
        JS_FreeValue(ctx, g);
    }
    return new_node;
}

@c fn qjs_text_get_whole_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!ncRequireTextBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, p);
    if (p.tag != JS_TAG_OBJECT) {
        return qjs_char_data_get_data(ctx, this_val, 0, argv);
    }
    const kids = ensureChildren(ctx, p);
    defer JS_FreeValue(ctx, kids);
    const len = getArrayLength(ctx, kids);
    const idx = arrayIndexOf(ctx, kids, this_val);
    if (idx == -1) return qjs_char_data_get_data(ctx, this_val, 0, argv);

    let start = idx;
    while (start > 0) {
        const prev = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(start - 1)));
        const nt = getNodeType(ctx, prev);
        JS_FreeValue(ctx, prev);
        if (nt != TEXT_NODE && nt != CDATA_SECTION_NODE) break;
        start -= 1;
    }
    let end = idx;
    while (end + 1 < len) {
        const nx = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(end + 1)));
        const nt = getNodeType(ctx, nx);
        JS_FreeValue(ctx, nx);
        if (nt != TEXT_NODE && nt != CDATA_SECTION_NODE) break;
        end += 1;
    }

    const alloc = std.heap.c_allocator;
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let i = start;
    while (i <= end) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        const d = qjs_char_data_get_data(ctx, k, 0, argv);
        const s_ob = jsStringOrEmpty(ctx, d, alloc);
        const s = s_ob.asSlice();
        out.appendSlice(s) catch {};
        JS_FreeValue(ctx, d);
        JS_FreeValue(ctx, k);
    }
    return jsNewString(ctx, out.items);
}

// ============================================================================
// Patch Entry & Registration
// ============================================================================

fn lookupProto(ctx: *JSContext, global: JSValue, ctor_name: [*:0]const u8): JSValue {
    const ctor = JS_GetPropertyStr(ctx, global, ctor_name);
    defer JS_FreeValue(ctx, ctor);
    if (ctor.tag != JS_TAG_OBJECT && !JS_IsFunction(ctx, ctor)) return jsUndefined();
    return JS_GetPropertyStr(ctx, ctor, "prototype");
}

@c fn qjs_node_get_owner_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const nt = checkNodeReceiver(ctx, this_val);
    if (nt == 0) return jsException();
    if (nt == 9) return jsNull();

    // Fast path 1: explicit _ownerDocument property (e.g. Attr / cross-document nodes)
    const od = JS_GetPropertyStr(ctx, this_val, "_ownerDocument");
    if (od.tag == JS_TAG_OBJECT && unsafe { od.u.uint64 != 0 } && getNodeType(ctx, od) == 9) {
        return od;
    }
    JS_FreeValue(ctx, od);

    // Fast path 2: walk only JS _parentNode links (never trigger native Arena parent_node wrapper allocation).
    // Native Arena DOM elements have _parentNode === undefined and belong to global.document.
    let curr = JS_GetPropertyStr(ctx, this_val, "_parentNode");
    if (jsIsUndefined(curr)) {
        JS_FreeValue(ctx, curr);
        const g = JS_GetGlobalObject(ctx);
        const doc = JS_GetPropertyStr(ctx, g, "document");
        JS_FreeValue(ctx, g);
        return doc;
    }
    let guard: i32 = 0;
    while (curr.tag == JS_TAG_OBJECT && unsafe { curr.u.uint64 != 0 } && guard < 10000) : (guard += 1) {
        if (getNodeType(ctx, curr) == 9) {
            return curr;
        }
        const next = JS_GetPropertyStr(ctx, curr, "_parentNode");
        JS_FreeValue(ctx, curr);
        curr = next;
        if (curr.tag != JS_TAG_OBJECT || unsafe { curr.u.uint64 == 0 }) {
            if (jsIsException(curr)) {
                clearPendingException(ctx);
            } else {
                JS_FreeValue(ctx, curr);
            }
            curr = jsUndefined();
            break;
        }
    }
    if (jsIsException(curr)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, curr);
    }

    const g = JS_GetGlobalObject(ctx);
    const doc = JS_GetPropertyStr(ctx, g, "document");
    JS_FreeValue(ctx, g);
    return doc;
}

@c fn qjs_el_get_parent_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    const cp = JS_GetPropertyStr(ctx, this_val, "_parentNode");
    if (!jsIsUndefined(cp)) {
        return cp;
    }
    JS_FreeValue(ctx, cp);
    if (s := getNodeCoreState(ctx)) {
        if (JS_IsFunction(ctx, s.native_el_parent_node)) {
            let dummy: [1]JSValue = [jsUndefined()];
            return unsafe { JS_Call(ctx, s.native_el_parent_node, this_val, 0, @ptrCast(&dummy[0])) };
        }
    }
    return jsNull();
}

@c fn qjs_el_set_parent_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (checkNodeReceiver(ctx, this_val) == 0) return jsException();
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    * = JS_DefinePropertyValueStr(ctx, this_val, "_parentNode", JS_DupValue(ctx, v), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    return jsUndefined();
}

@c fn qjs_patch_node_core(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const node_proto = if (argc >= 1 && unsafe { argv[0].tag == JS_TAG_OBJECT }) JS_DupValue(ctx, unsafe { argv[0] }) else lookupProto(ctx, global, "Node");
    defer JS_FreeValue(ctx, node_proto);
    const char_proto = if (argc >= 2 && unsafe { argv[1].tag == JS_TAG_OBJECT }) JS_DupValue(ctx, unsafe { argv[1] }) else lookupProto(ctx, global, "CharacterData");
    defer JS_FreeValue(ctx, char_proto);
    const text_proto = if (argc >= 3 && unsafe { argv[2].tag == JS_TAG_OBJECT }) JS_DupValue(ctx, unsafe { argv[2] }) else lookupProto(ctx, global, "Text");
    defer JS_FreeValue(ctx, text_proto);
    const el_proto = if (argc >= 4 && unsafe { argv[3].tag == JS_TAG_OBJECT }) JS_DupValue(ctx, unsafe { argv[3] }) else lookupProto(ctx, global, "Element");
    defer JS_FreeValue(ctx, el_proto);

    if (s := getNodeCoreState(ctx)) {
        if (argc >= 5 && unsafe { argv[4].tag == JS_TAG_OBJECT }) {
            const natives = unsafe { argv[4] };
            if (jsIsUndefined(s.native_el_append_child)) s.native_el_append_child = JS_GetPropertyStr(ctx, natives, "appendChild");
            if (jsIsUndefined(s.native_el_insert_before)) s.native_el_insert_before = JS_GetPropertyStr(ctx, natives, "insertBefore");
            if (jsIsUndefined(s.native_el_remove_child)) s.native_el_remove_child = JS_GetPropertyStr(ctx, natives, "removeChild");
            if (jsIsUndefined(s.native_el_replace_child)) s.native_el_replace_child = JS_GetPropertyStr(ctx, natives, "replaceChild");
            if (jsIsUndefined(s.native_el_get_text_content)) s.native_el_get_text_content = JS_GetPropertyStr(ctx, natives, "getTextContent");
            if (jsIsUndefined(s.native_el_set_text_content)) s.native_el_set_text_content = JS_GetPropertyStr(ctx, natives, "setTextContent");
            if (jsIsUndefined(s.native_el_first_child)) s.native_el_first_child = JS_GetPropertyStr(ctx, natives, "firstChild");
            if (jsIsUndefined(s.native_el_next_sibling)) s.native_el_next_sibling = JS_GetPropertyStr(ctx, natives, "nextSibling");
        } else if (el_proto.tag == JS_TAG_OBJECT && jsIsUndefined(s.native_el_append_child)) {
            s.native_el_append_child = JS_GetPropertyStr(ctx, el_proto, "appendChild");
            s.native_el_insert_before = JS_GetPropertyStr(ctx, el_proto, "insertBefore");
            s.native_el_remove_child = JS_GetPropertyStr(ctx, el_proto, "removeChild");
            s.native_el_replace_child = JS_GetPropertyStr(ctx, el_proto, "replaceChild");
        }
        if (el_proto.tag == JS_TAG_OBJECT && jsIsUndefined(s.native_el_parent_node)) {
            const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
            const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
            if (JS_IsFunction(ctx, gopd)) {
                const pn_key = jsNewString(ctx, "parentNode");
                let gargs: [2]JSValue = [el_proto, pn_key];
                const desc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&gargs[0])) };
                JS_FreeValue(ctx, pn_key);
                if (desc.tag == JS_TAG_OBJECT) {
                    s.native_el_parent_node = JS_GetPropertyStr(ctx, desc, "get");
                    s.native_el_parent_node_set = JS_GetPropertyStr(ctx, desc, "set");
                }
                JS_FreeValue(ctx, desc);
            }
            JS_FreeValue(ctx, gopd);
            JS_FreeValue(ctx, obj_ctor);
        }
        const pnr = JS_GetPropertyStr(ctx, global, "__parsedNodeRegistry");
        if (pnr.tag == JS_TAG_OBJECT && jsIsUndefined(s.parsed_ws)) {
            s.parsed_ws = pnr;
            const ws_ctor = JS_GetPropertyStr(ctx, global, "WeakSet");
            const ws_proto = JS_GetPropertyStr(ctx, ws_ctor, "prototype");
            s.ws_has = JS_GetPropertyStr(ctx, ws_proto, "has");
            JS_FreeValue(ctx, ws_proto);
            JS_FreeValue(ctx, ws_ctor);
        } else {
            JS_FreeValue(ctx, pnr);
        }
    }

    if (node_proto.tag == JS_TAG_OBJECT) {
        webidlDefineMethod(ctx, node_proto, "appendChild", qjs_node_append_child, 1);
        webidlDefineMethod(ctx, node_proto, "insertBefore", qjs_node_insert_before, 2);
        webidlDefineMethod(ctx, node_proto, "removeChild", qjs_node_remove_child, 1);
        webidlDefineMethod(ctx, node_proto, "replaceChild", qjs_node_replace_child, 2);
        webidlDefineMethod(ctx, node_proto, "cloneNode", qjs_node_clone_node, 0);
        webidlDefineMethod(ctx, node_proto, "contains", qjs_node_contains, 1);
        webidlDefineMethod(ctx, node_proto, "compareDocumentPosition", qjs_node_compare_document_position, 1);
        webidlDefineMethod(ctx, node_proto, "isEqualNode", qjs_node_is_equal_node, 1);
        webidlDefineMethod(ctx, node_proto, "isSameNode", qjs_node_is_same_node, 1);
        webidlDefineMethod(ctx, node_proto, "hasChildNodes", qjs_node_has_child_nodes, 0);
        webidlDefineMethod(ctx, node_proto, "normalize", qjs_node_normalize, 0);
        webidlDefineMethod(ctx, node_proto, "getRootNode", qjs_node_get_root_node, 0);
        webidlDefineMethod(ctx, node_proto, "toJSON", qjs_node_to_json, 0);

        defineGetterSetter(ctx, node_proto, "childNodes", qjs_node_get_child_nodes, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "firstChild", qjs_node_get_first_child, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "lastChild", qjs_node_get_last_child, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "previousSibling", qjs_node_get_previous_sibling, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "nextSibling", qjs_node_get_next_sibling, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "parentNode", qjs_el_get_parent_node, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "parentElement", qjs_node_get_parent_element, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "ownerDocument", qjs_node_get_owner_document, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "isConnected", qjs_node_get_is_connected, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "nodeValue", qjs_node_get_node_value, qjs_node_set_node_value, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "textContent", qjs_element_get_text_content, qjs_element_set_text_content, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, node_proto, "baseURI", qjs_node_get_base_uri, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }

    if (el_proto.tag == JS_TAG_OBJECT) {
        webidlDefineMethod(ctx, el_proto, "appendChild", qjs_node_append_child, 1);
        webidlDefineMethod(ctx, el_proto, "insertBefore", qjs_node_insert_before, 2);
        webidlDefineMethod(ctx, el_proto, "removeChild", qjs_node_remove_child, 1);
        webidlDefineMethod(ctx, el_proto, "replaceChild", qjs_node_replace_child, 2);
        defineGetterSetter(ctx, el_proto, "parentNode", qjs_el_get_parent_node, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, el_proto, "ownerDocument", qjs_node_get_owner_document, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, el_proto, "firstChild", qjs_node_get_first_child, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, el_proto, "lastChild", qjs_node_get_last_child, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, el_proto, "previousSibling", qjs_node_get_previous_sibling, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, el_proto, "nextSibling", qjs_node_get_next_sibling, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, el_proto, "textContent", qjs_element_get_text_content, qjs_element_set_text_content, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, el_proto, "baseURI", qjs_node_get_base_uri, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }

    const doc_proto = lookupProto(ctx, global, "Document");
    defer JS_FreeValue(ctx, doc_proto);
    if (doc_proto.tag == JS_TAG_OBJECT) {
        defineGetterSetter(ctx, doc_proto, "firstChild", qjs_node_get_first_child, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, doc_proto, "lastChild", qjs_node_get_last_child, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }

    if (char_proto.tag == JS_TAG_OBJECT) {
        defineGetterSetter(ctx, char_proto, "data", qjs_char_data_get_data, qjs_char_data_set_data, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        defineGetterSetter(ctx, char_proto, "length", qjs_char_data_get_length, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        webidlDefineMethod(ctx, char_proto, "substringData", qjs_char_data_substring, 2);
        webidlDefineMethod(ctx, char_proto, "appendData", qjs_char_data_append, 1);
        webidlDefineMethod(ctx, char_proto, "insertData", qjs_char_data_insert, 2);
        webidlDefineMethod(ctx, char_proto, "deleteData", qjs_char_data_delete, 2);
        webidlDefineMethod(ctx, char_proto, "replaceData", qjs_char_data_replace, 3);
    }

    if (text_proto.tag == JS_TAG_OBJECT) {
        webidlDefineMethod(ctx, text_proto, "splitText", qjs_text_split_text, 1);
        defineGetterSetter(ctx, text_proto, "wholeText", qjs_text_get_whole_text, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }

    return jsBool(true);
}

pub fn registerNodeCoreClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    registerCoreClass(rt, &g_node_core_state_class_id, "__CapsurfNodeCoreState", qjs_node_core_state_finalizer, qjs_node_core_state_gc_mark);
    registerCoreClass(rt, &g_mutation_record_class_id, "MutationRecord", qjs_mutation_record_finalizer, qjs_mutation_record_gc_mark);
    registerCoreClass(rt, &g_mutation_observer_class_id, "MutationObserver", qjs_mutation_observer_finalizer, qjs_mutation_observer_gc_mark);

    const wm_ctor = JS_GetPropertyStr(ctx, global_obj, "WeakMap");
    const wm_proto = JS_GetPropertyStr(ctx, wm_ctor, "prototype");
    let dummy: [1]JSValue = [jsUndefined()];
    const alloc = std.heap.c_allocator;
    if (core := unsafe { alloc.create(NodeCoreState) } catch null) {
        core.* = NodeCoreState{
            children_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            suppressed_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            root_order_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            wm_get: JS_GetPropertyStr(ctx, wm_proto, "get"),
            wm_set: JS_GetPropertyStr(ctx, wm_proto, "set"),
            wm_has: JS_GetPropertyStr(ctx, wm_proto, "has"),
            wm_delete: JS_GetPropertyStr(ctx, wm_proto, "delete"),
            parsed_ws: jsUndefined(),
            ws_has: jsUndefined(),
            native_el_append_child: jsUndefined(),
            native_el_insert_before: jsUndefined(),
            native_el_remove_child: jsUndefined(),
            native_el_replace_child: jsUndefined(),
            native_el_get_text_content: jsUndefined(),
            native_el_set_text_content: jsUndefined(),
            native_el_first_child: jsUndefined(),
            native_el_next_sibling: jsUndefined(),
            native_el_parent_node: jsUndefined(),
            native_el_parent_node_set: jsUndefined(),
            active_observers: ManagedVec<JSValue>.init(alloc),
            mutation_scheduled: false,
            root_order_seq: 0,
            clone_depth: 0,
        };
        const holder = JS_NewObjectClass(ctx, g_node_core_state_class_id);
        * = unsafe { JS_SetOpaque(holder, @ptrCast(core)) };
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_node_core_state", holder, JS_PROP_CONFIGURABLE);
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_nodeChildrenMap", JS_DupValue(ctx, core.children_wm), JS_PROP_CONFIGURABLE);
    }
    JS_FreeValue(ctx, wm_proto);
    JS_FreeValue(ctx, wm_ctor);

    // Register MutationRecord
    const mr_proto = JS_NewObject(ctx);
    defineGetterSetter(ctx, mr_proto, "type", qjs_mr_get_type, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetterSetter(ctx, mr_proto, "target", qjs_mr_get_target, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetterSetter(ctx, mr_proto, "addedNodes", qjs_mr_get_added, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetterSetter(ctx, mr_proto, "removedNodes", qjs_mr_get_removed, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetterSetter(ctx, mr_proto, "previousSibling", qjs_mr_get_prev, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetterSetter(ctx, mr_proto, "nextSibling", qjs_mr_get_next, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetterSetter(ctx, mr_proto, "attributeName", qjs_mr_get_attr_name, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetterSetter(ctx, mr_proto, "attributeNamespace", qjs_mr_get_attr_ns, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetterSetter(ctx, mr_proto, "oldValue", qjs_mr_get_old_val, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    ncDefineToStringTag(ctx, global_obj, mr_proto, "MutationRecord");
    const mr_ctor = JS_NewCFunction2(ctx, qjs_mutation_record_ctor, "MutationRecord", 0, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, mr_ctor, mr_proto);
    JS_SetClassProto(ctx, g_mutation_record_class_id, mr_proto);
    * = JS_DefinePropertyValueStr(ctx, global_obj, "MutationRecord", mr_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);

    // Register MutationObserver
    const mo_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, mo_proto, "observe", qjs_mutation_observer_observe, 1);
    webidlDefineMethod(ctx, mo_proto, "disconnect", qjs_mutation_observer_disconnect, 0);
    webidlDefineMethod(ctx, mo_proto, "takeRecords", qjs_mutation_observer_take_records, 0);
    ncDefineToStringTag(ctx, global_obj, mo_proto, "MutationObserver");
    const mo_ctor = JS_NewCFunction2(ctx, qjs_mutation_observer_ctor, "MutationObserver", 1, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, mo_ctor, mo_proto);
    JS_SetClassProto(ctx, g_mutation_observer_class_id, mo_proto);
    * = JS_DefinePropertyValueStr(ctx, global_obj, "MutationObserver", mo_ctor, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);

    webidlDefineMethod(ctx, global_obj, "__capsurf_createMutationRecord", qjs_create_mutation_record_global, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_mrSetField", qjs_mr_set_field_global, 3);
    webidlDefineMethod(ctx, global_obj, "__capsurf_notifyMutation", qjs_notify_mutation_global, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_hasActiveMutationObservers", qjs_has_active_mutation_observers, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_scheduleMutationDelivery", qjs_schedule_mutation_delivery, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_suppressChildListMutations", qjs_suppress_child_list_mutations, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_patchNodeCore", qjs_patch_node_core, 4);
    webidlDefineMethod(ctx, global_obj, "__capsurf_computeDocumentBaseURI", qjs_compute_doc_base_uri, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_install_doc_node_methods", qjs_nc_install_doc_node_methods, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_install_char_subclasses", qjs_nc_install_char_subclasses, 0);
    webidlDefineMethod(ctx, global_obj, "characterDataReplaceData", qjs_nc_character_data_replace_data, 4);
}

// ============================================================================
// Node.prototype.baseURI & __capsurf_computeDocumentBaseURI
// ============================================================================

fn ncFindFirstBaseHrefEl(ctx: *JSContext, node: JSValue): JSValue {
    if (node.tag != JS_TAG_OBJECT || jsIsNull(node)) return jsNull();
    const nt = getNodeType(ctx, node);
    if (nt == 1) {
        let tag_v = JS_GetPropertyStr(ctx, node, "localName");
        if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
            JS_FreeValue(ctx, tag_v);
            tag_v = JS_GetPropertyStr(ctx, node, "tagName");
        }
        let tl: usize = 0;
        const tp = JS_ToCStringLen2(ctx, &tl, tag_v, 0);
        let is_base = false;
        if (tp != null) {
            is_base = std.ascii.eqlIgnoreCase(unsafe { tp.?[0..tl] }, "base");
            JS_FreeCString(ctx, tp);
        }
        JS_FreeValue(ctx, tag_v);
        if (is_base) {
            const ha = JS_GetPropertyStr(ctx, node, "hasAttribute");
            let has_href = false;
            if (JS_IsFunction(ctx, ha)) {
                let args: [1]JSValue = [jsNewString(ctx, "href")];
                const r = unsafe { JS_Call(ctx, ha, node, 1, @ptrCast(&args[0])) };
                JS_FreeValue(ctx, args[0]);
                if (!jsIsException(r)) has_href = jsToBool(ctx, r) else JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, ha);
            if (has_href) return JS_DupValue(ctx, node);
        }
    }
    let c = JS_GetPropertyStr(ctx, node, "firstChild");
    while (c.tag == JS_TAG_OBJECT && !jsIsNull(c)) {
        const found = ncFindFirstBaseHrefEl(ctx, c);
        if (found.tag == JS_TAG_OBJECT && !jsIsNull(found)) {
            JS_FreeValue(ctx, c);
            return found;
        }
        JS_FreeValue(ctx, found);
        const nxt = JS_GetPropertyStr(ctx, c, "nextSibling");
        JS_FreeValue(ctx, c);
        c = nxt;
    }
    JS_FreeValue(ctx, c);
    return jsNull();
}

@c fn qjs_compute_doc_base_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || unsafe { argv[0].tag != JS_TAG_OBJECT } || jsIsNull(unsafe { argv[0] })) {
        return jsNewString(ctx, "about:blank");
    }
    const doc = unsafe { argv[0] };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    let doc_url = JS_GetPropertyStr(ctx, doc, "URL");
    if (jsIsUndefined(doc_url) || jsIsNull(doc_url) || !jsToBool(ctx, doc_url)) {
        JS_FreeValue(ctx, doc_url);
        doc_url = JS_GetPropertyStr(ctx, doc, "documentURI");
    }
    if (jsIsUndefined(doc_url) || jsIsNull(doc_url) || !jsToBool(ctx, doc_url)) {
        JS_FreeValue(ctx, doc_url);
        const loc = JS_GetPropertyStr(ctx, doc, "location");
        doc_url = if (loc.tag == JS_TAG_OBJECT && !jsIsNull(loc)) JS_GetPropertyStr(ctx, loc, "href") else jsUndefined();
        JS_FreeValue(ctx, loc);
    }
    if (jsIsUndefined(doc_url) || jsIsNull(doc_url) || !jsToBool(ctx, doc_url)) {
        JS_FreeValue(ctx, doc_url);
        const main_doc = JS_GetPropertyStr(ctx, g, "document");
        const is_main = (doc.tag == main_doc.tag && doc.u.uint64 == main_doc.u.uint64);
        JS_FreeValue(ctx, main_doc);
        if (is_main) {
            const loc = JS_GetPropertyStr(ctx, g, "location");
            doc_url = if (loc.tag == JS_TAG_OBJECT && !jsIsNull(loc)) JS_GetPropertyStr(ctx, loc, "href") else jsUndefined();
            JS_FreeValue(ctx, loc);
        } else {
            doc_url = jsNewString(ctx, "about:blank");
        }
    }
    if (jsIsUndefined(doc_url) || jsIsNull(doc_url) || !jsToBool(ctx, doc_url)) {
        JS_FreeValue(ctx, doc_url);
        doc_url = jsNewString(ctx, "about:blank");
    }
    defer JS_FreeValue(ctx, doc_url);

    const base_el = ncFindFirstBaseHrefEl(ctx, doc);
    defer JS_FreeValue(ctx, base_el);
    if (base_el.tag == JS_TAG_OBJECT && !jsIsNull(base_el)) {
        const ga = JS_GetPropertyStr(ctx, base_el, "getAttribute");
        if (JS_IsFunction(ctx, ga)) {
            let args: [1]JSValue = [jsNewString(ctx, "href")];
            const b_href = unsafe { JS_Call(ctx, ga, base_el, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, args[0]);
            if (!jsIsException(b_href) && !jsIsNull(b_href) && !jsIsUndefined(b_href)) {
                let bl: usize = 0;
                const bp = JS_ToCStringLen2(ctx, &bl, b_href, 0);
                if (bp != null) {
                    const tr = std.mem.trim(u8, unsafe { bp.?[0..bl] }, " \t\r\n\x0c");
                    const url_ctor = JS_GetPropertyStr(ctx, g, "URL");
                    if (JS_IsFunction(ctx, url_ctor)) {
                        let uargs: [2]JSValue = [jsNewString(ctx, tr), doc_url];
                        const res_u = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
                        JS_FreeValue(ctx, uargs[0]);
                        if (!jsIsException(res_u)) {
                            const prot_v = JS_GetPropertyStr(ctx, res_u, "protocol");
                            let pl: usize = 0;
                            const pp = JS_ToCStringLen2(ctx, &pl, prot_v, 0);
                            let ok_prot = true;
                            if (pp != null) {
                                const ps = unsafe { pp.?[0..pl] };
                                if (std.mem.eql(u8, ps, "data:") || std.mem.eql(u8, ps, "javascript:")) ok_prot = false;
                                JS_FreeCString(ctx, pp);
                            }
                            JS_FreeValue(ctx, prot_v);
                            if (ok_prot) {
                                const href_v = JS_GetPropertyStr(ctx, res_u, "href");
                                JS_FreeValue(ctx, res_u);
                                JS_FreeValue(ctx, url_ctor);
                                JS_FreeCString(ctx, bp);
                                JS_FreeValue(ctx, b_href);
                                JS_FreeValue(ctx, ga);
                                return href_v;
                            }
                            JS_FreeValue(ctx, res_u);
                        } else {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                        }
                    }
                    JS_FreeValue(ctx, url_ctor);
                    JS_FreeCString(ctx, bp);
                }
                JS_FreeValue(ctx, b_href);
            } else if (jsIsException(b_href)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        JS_FreeValue(ctx, ga);
    }

    let dl: usize = 0;
    const dp = JS_ToCStringLen2(ctx, &dl, doc_url, 0);
    if (dp != null) {
        const res = jsNewString(ctx, unsafe { dp.?[0..dl] });
        JS_FreeCString(ctx, dp);
        return res;
    }
    return jsNewString(ctx, "about:blank");
}

@c fn qjs_node_get_base_uri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        return jsException();
    }
    let nt: i32 = 0;
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v) || JS_ToInt32(ctx, &nt, nt_v) < 0 || nt < 1 || nt > 12) {
        JS_FreeValue(ctx, nt_v);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    JS_FreeValue(ctx, nt_v);
    let doc = jsNull();
    if (nt == 9) {
        doc = JS_DupValue(ctx, this_val);
    } else {
        doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
        if (jsIsUndefined(doc) || jsIsNull(doc)) {
            JS_FreeValue(ctx, doc);
            const g = JS_GetGlobalObject(ctx);
            doc = JS_GetPropertyStr(ctx, g, "document");
            JS_FreeValue(ctx, g);
        }
    }
    defer JS_FreeValue(ctx, doc);
    let args: [1]JSValue = [doc];
    return qjs_compute_doc_base_uri(ctx, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
}

// ============================================================================
// Document.prototype textContent / createTextNode / createComment / createDocumentFragment / importNode
// ============================================================================

fn ncRequireDocBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = JS_GetPropertyStr(ctx, g, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
    defer JS_FreeValue(ctx, obj_proto);
    const has_own_fn = JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty");
    defer JS_FreeValue(ctx, has_own_fn);
    if (JS_IsFunction(ctx, has_own_fn)) {
        const key_val = jsNewString(ctx, "constructor");
        let args: [1]JSValue = [key_val];
        const has_own = unsafe { JS_Call(ctx, has_own_fn, this_val, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, key_val);
        const is_proto = jsToBool(ctx, has_own);
        JS_FreeValue(ctx, has_own);
        if (is_proto) return false;
    }
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    defer JS_FreeValue(ctx, nt_v);
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) return false;
    let nt_i: i32 = 0;
    if (JS_ToInt32(ctx, &nt_i, nt_v) != 0) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    return nt_i == 9;
}

@c fn qjs_nc_doc_text_content_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!ncRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNull();
}

@c fn qjs_nc_doc_text_content_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!ncRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

fn ncAttachOwnerDocIfNonGlobal(ctx: *JSContext, doc_val: JSValue, node_val: JSValue) {
    if (doc_val.tag != JS_TAG_OBJECT || jsIsNull(doc_val)) return;
    if (node_val.tag != JS_TAG_OBJECT || jsIsNull(node_val)) return;
    const g = JS_GetGlobalObject(ctx);
    const gdoc = JS_GetPropertyStr(ctx, g, "document");
    if (doc_val.u.uint64 != gdoc.u.uint64) {
        * = JS_DefinePropertyValueStr(ctx, node_val, "ownerDocument", JS_DupValue(ctx, doc_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    JS_FreeValue(ctx, gdoc);
    JS_FreeValue(ctx, g);
}

@c fn qjs_nc_doc_create_text_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ncRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createTextNode' on 'Document': 1 argument required, but only 0 present.");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = JS_GetPropertyStr(ctx, g, "Text");
    defer JS_FreeValue(ctx, ctor);
    let len: usize = 0;
    const p = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    const s_val = if (p != null) jsNewString(ctx, unsafe { p.?[0..len] }) else jsNewString(ctx, "");
    if (p != null) JS_FreeCString(ctx, p);
    let args: [1]JSValue = [s_val];
    const r = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, s_val);
    ncAttachOwnerDocIfNonGlobal(ctx, this_val, r);
    return r;
}

@c fn qjs_nc_doc_create_comment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ncRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createComment' on 'Document': 1 argument required, but only 0 present.");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = JS_GetPropertyStr(ctx, g, "Comment");
    defer JS_FreeValue(ctx, ctor);
    let len: usize = 0;
    const p = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    const s_val = if (p != null) jsNewString(ctx, unsafe { p.?[0..len] }) else jsNewString(ctx, "");
    if (p != null) JS_FreeCString(ctx, p);
    let args: [1]JSValue = [s_val];
    const r = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, s_val);
    ncAttachOwnerDocIfNonGlobal(ctx, this_val, r);
    return r;
}

@c fn qjs_nc_doc_create_fragment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!ncRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = JS_GetPropertyStr(ctx, g, "DocumentFragment");
    defer JS_FreeValue(ctx, ctor);
    let dummy: [1]JSValue = [jsUndefined()];
    const r = unsafe { JS_CallConstructor(ctx, ctor, 0, @ptrCast(&dummy[0])) };
    ncAttachOwnerDocIfNonGlobal(ctx, this_val, r);
    return r;
}

fn ncSetOwnerDocRec(ctx: *JSContext, g: JSValue, n: JSValue, target_doc: JSValue) {
    if (n.tag != JS_TAG_OBJECT || jsIsNull(n)) return;
    const obj_ctor = JS_GetPropertyStr(ctx, g, "Object");
    const dp = JS_GetPropertyStr(ctx, obj_ctor, "defineProperty");
    if (JS_IsFunction(ctx, dp)) {
        const desc = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, desc, "value", JS_DupValue(ctx, target_doc));
        * = JS_SetPropertyStr(ctx, desc, "writable", jsBool(true));
        * = JS_SetPropertyStr(ctx, desc, "configurable", jsBool(true));
        let dargs: [3]JSValue = [n, jsNewString(ctx, "ownerDocument"), desc];
        const dr = unsafe { JS_Call(ctx, dp, obj_ctor, 3, @ptrCast(&dargs[0])) };
        JS_FreeValue(ctx, dargs[1]);
        if (jsIsException(dr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, dr);
        JS_FreeValue(ctx, desc);
    }
    JS_FreeValue(ctx, dp);
    JS_FreeValue(ctx, obj_ctor);

    let kids = JS_GetPropertyStr(ctx, n, "_children");
    if (jsIsUndefined(kids) || jsIsNull(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, n, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    if (kids.tag == JS_TAG_OBJECT && !jsIsNull(kids)) {
        const lv = JS_GetPropertyStr(ctx, kids, "length");
        let klen: i32 = 0;
        * = JS_ToInt32(ctx, &klen, lv);
        JS_FreeValue(ctx, lv);
        let i: u32 = 0;
        while (i < @as(u32, @intCast(if (klen > 0) klen else 0))) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, kids, i);
            ncSetOwnerDocRec(ctx, g, c, target_doc);
            JS_FreeValue(ctx, c);
        }
    }
}

fn ncGetDocCustomElementRegistry(ctx: *JSContext, g: JSValue, doc: JSValue): JSValue {
    if (doc.tag == JS_TAG_OBJECT && !jsIsNull(doc)) {
        const cer = JS_GetPropertyStr(ctx, doc, "customElementRegistry");
        if (!jsIsException(cer) && cer.tag == JS_TAG_OBJECT && !jsIsNull(cer)) return cer;
        if (jsIsException(cer)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, cer);

        const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
        if (!jsIsException(dv) && dv.tag == JS_TAG_OBJECT && !jsIsNull(dv)) {
            const dce = JS_GetPropertyStr(ctx, dv, "customElements");
            JS_FreeValue(ctx, dv);
            if (!jsIsException(dce) && dce.tag == JS_TAG_OBJECT && !jsIsNull(dce)) return dce;
            if (jsIsException(dce)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, dce);
        } else {
            if (jsIsException(dv)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, dv);
        }
    }
    if (doc.tag == JS_TAG_OBJECT && !jsIsNull(doc)) {
        const g_doc = JS_GetPropertyStr(ctx, g, "document");
        const is_global_doc = (g_doc.tag == JS_TAG_OBJECT && doc.u.uint64 == g_doc.u.uint64);
        JS_FreeValue(ctx, g_doc);
        if (!is_global_doc) return jsNull();
    }
    return JS_GetPropertyStr(ctx, g, "customElements");
}

fn ncGetExplicitNodeCustomElementRegistry(ctx: *JSContext, node: JSValue): JSValue {
    if (node.tag != JS_TAG_OBJECT || jsIsNull(node)) return jsUndefined();
    const has_cer_v = JS_GetPropertyStr(ctx, node, "_hasCustomElementRegistry");
    if (jsIsException(has_cer_v)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    const has_explicit = jsToBool(ctx, has_cer_v);
    JS_FreeValue(ctx, has_cer_v);
    if (!has_explicit) return jsUndefined();
    const reg = JS_GetPropertyStr(ctx, node, "_customElementRegistry");
    if (jsIsException(reg)) {
        clearPendingException(ctx);
        return jsNull();
    }
    if (jsIsUndefined(reg)) {
        JS_FreeValue(ctx, reg);
        return jsNull();
    }
    return reg;
}

fn ncApplyFallbackRegistryRec(ctx: *JSContext, node: JSValue, target_ce: JSValue, depth: i32) {
    if (depth > 128 || node.tag != JS_TAG_OBJECT || jsIsNull(node)) return;
    if (target_ce.tag != JS_TAG_OBJECT || jsIsNull(target_ce)) return;
    const nt = getNodeType(ctx, node);
    if (nt == ELEMENT_NODE || nt == DOCUMENT_FRAGMENT_NODE) {
        const explicit_reg = ncGetExplicitNodeCustomElementRegistry(ctx, node);
        let should_apply = false;
        if (jsIsNull(explicit_reg)) {
            should_apply = true;
        } else if (jsIsUndefined(explicit_reg)) {
            const cur_reg = JS_GetPropertyStr(ctx, node, "customElementRegistry");
            if (jsIsException(cur_reg)) {
                clearPendingException(ctx);
                should_apply = true;
            } else {
                if (jsIsNull(cur_reg) || jsIsUndefined(cur_reg)) {
                    should_apply = true;
                }
                JS_FreeValue(ctx, cur_reg);
            }
        }
        JS_FreeValue(ctx, explicit_reg);
        if (should_apply) {
            * = JS_DefinePropertyValueStr(ctx, node, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, node, "_customElementRegistry", JS_DupValue(ctx, target_ce), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    }

    // Do not recurse into _shadowRoot or <template>.content; they preserve their own registries.
    let kids = JS_GetPropertyStr(ctx, node, "_children");
    if (jsIsUndefined(kids) || jsIsNull(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    if (kids.tag == JS_TAG_OBJECT && !jsIsNull(kids)) {
        const lv = JS_GetPropertyStr(ctx, kids, "length");
        let klen: i32 = 0;
        * = JS_ToInt32(ctx, &klen, lv);
        JS_FreeValue(ctx, lv);
        let i: u32 = 0;
        while (i < @as(u32, @intCast(if (klen > 0) klen else 0))) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, kids, i);
            ncApplyFallbackRegistryRec(ctx, c, target_ce, depth + 1);
            JS_FreeValue(ctx, c);
        }
    }
}

fn ncNodeHasIsValueRec(ctx: *JSContext, node: JSValue, deep: bool, depth: u32): bool {
    if (depth > 128 || node.tag != JS_TAG_OBJECT || jsIsNull(node)) return false;
    const is_v = JS_GetPropertyStr(ctx, node, "_isValue");
    let has_is = false;
    if (is_v.tag == JS_TAG_STRING) {
        const is_ob = jsStringOrEmpty(ctx, is_v, std.heap.c_allocator);
        has_is = is_ob.asSlice().len > 0;
    }
    JS_FreeValue(ctx, is_v);
    if (has_is) return true;
    if (!deep) return false;

    let kids = JS_GetPropertyStr(ctx, node, "_children");
    if (jsIsUndefined(kids) || jsIsNull(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    if (kids.tag == JS_TAG_OBJECT && !jsIsNull(kids)) {
        const lv = JS_GetPropertyStr(ctx, kids, "length");
        let klen: i32 = 0;
        * = JS_ToInt32(ctx, &klen, lv);
        JS_FreeValue(ctx, lv);
        let i: u32 = 0;
        while (i < @as(u32, @intCast(if (klen > 0) klen else 0))) : (i += 1) {
            const c = JS_GetPropertyUint32(ctx, kids, i);
            const found = ncNodeHasIsValueRec(ctx, c, true, depth + 1);
            JS_FreeValue(ctx, c);
            if (found) return true;
        }
    }
    return false;
}

fn ncImportElementWithTargetDoc(ctx: *JSContext, g: JSValue, target_doc: JSValue, target_ce: JSValue, node: JSValue, deep: bool): JSValue {
    const alloc = std.heap.c_allocator;
    const ns = JS_GetPropertyStr(ctx, node, "namespaceURI");
    defer JS_FreeValue(ctx, ns);
    const ns_str_ob = jsStringOrEmpty(ctx, ns, alloc);
    const ns_str = ns_str_ob.asSlice();
    const is_html_ns = jsIsNull(ns) || (ns.tag == JS_TAG_STRING && (ns_str.len == 0 || std.mem.eql(u8, ns_str, "http://www.w3.org/1999/xhtml")));
    if (!is_html_ns) return jsUndefined();

    const pfx_v = JS_GetPropertyStr(ctx, node, "prefix");
    defer JS_FreeValue(ctx, pfx_v);
    const pfx_ob = jsStringOrEmpty(ctx, pfx_v, alloc);
    if (pfx_ob.asSlice().len > 0) return jsUndefined();

    const loc_v = JS_GetPropertyStr(ctx, node, "localName");
    defer JS_FreeValue(ctx, loc_v);
    const loc_ob = jsStringOrEmpty(ctx, loc_v, alloc);
    const loc_s = loc_ob.asSlice();
    for (ch of loc_s) {
        if (ch >= 'A' && ch <= 'Z') return jsUndefined();
    }

    const tag_opt = getLowerTagName(ctx, node, alloc);
    const tag_val = if (t := tag_opt) jsNewString(ctx, t) else if (loc_v.tag == JS_TAG_STRING && loc_s.len > 0) JS_DupValue(ctx, loc_v) else return jsUndefined();
    defer JS_FreeValue(ctx, tag_val);

    // Create with null registry first so the source realm's registry cannot upgrade prematurely.
    const ce_opts = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, ce_opts, "customElementRegistry", jsNull());
    const cloned = callMethod2(ctx, target_doc, "createElement", tag_val, ce_opts);
    JS_FreeValue(ctx, ce_opts);
    if (jsIsException(cloned)) return cloned;
    if (cloned.tag != JS_TAG_OBJECT || jsIsNull(cloned)) {
        JS_FreeValue(ctx, cloned);
        return jsUndefined();
    }

    // Copy attributes.
    const attrs = JS_GetPropertyStr(ctx, node, "attributes");
    const alen = getArrayLength(ctx, attrs);
    let ai: i32 = 0;
    while (ai < alen) : (ai += 1) {
        const at = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(ai)));
        const aname = JS_GetPropertyStr(ctx, at, "name");
        const aval = JS_GetPropertyStr(ctx, at, "value");
        const attr_ns = JS_GetPropertyStr(ctx, at, "namespaceURI");
        const attr_ns_ob = jsStringOrEmpty(ctx, attr_ns, alloc);
        if (attr_ns.tag == JS_TAG_STRING && attr_ns_ob.asSlice().len > 0) {
            const sr = callMethod3(ctx, cloned, "setAttributeNS", attr_ns, aname, aval);
            if (jsIsException(sr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, sr);
        } else {
            const sr = callMethod2(ctx, cloned, "setAttribute", aname, aval);
            if (jsIsException(sr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, sr);
        }
        JS_FreeValue(ctx, attr_ns);
        JS_FreeValue(ctx, aname);
        JS_FreeValue(ctx, aval);
        JS_FreeValue(ctx, at);
    }
    JS_FreeValue(ctx, attrs);

    const src_is = JS_GetPropertyStr(ctx, node, "_isValue");
    if (src_is.tag == JS_TAG_STRING) {
        const src_is_ob = jsStringOrEmpty(ctx, src_is, alloc);
        if (src_is_ob.asSlice().len > 0) {
            * = JS_DefinePropertyValueStr(ctx, cloned, "_isValue", JS_DupValue(ctx, src_is), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    }
    JS_FreeValue(ctx, src_is);

    if (deep) {
        const kids = ensureChildren(ctx, node);
        const klen = getArrayLength(ctx, kids);
        let ki: i32 = 0;
        while (ki < klen) : (ki += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(ki)));
            let ck = jsUndefined();
            if (target_ce.tag == JS_TAG_OBJECT && !jsIsNull(target_ce)) {
                const rec_opts = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, rec_opts, "selfOnly", jsBool(false));
                * = JS_SetPropertyStr(ctx, rec_opts, "customElementRegistry", JS_DupValue(ctx, target_ce));
                ck = callMethod2(ctx, target_doc, "importNode", k, rec_opts);
                JS_FreeValue(ctx, rec_opts);
            } else {
                ck = callMethod2(ctx, target_doc, "importNode", k, jsBool(true));
            }
            JS_FreeValue(ctx, k);
            if (jsIsException(ck)) {
                JS_FreeValue(ctx, kids);
                JS_FreeValue(ctx, cloned);
                return ck;
            }
            let aargs: [1]JSValue = [ck];
            const ar = qjs_node_append_child(ctx, cloned, 1, unsafe { @ptrCast(&aargs[0]) });
            JS_FreeValue(ctx, ck);
            if (jsIsException(ar)) {
                JS_FreeValue(ctx, kids);
                JS_FreeValue(ctx, cloned);
                return ar;
            }
            JS_FreeValue(ctx, ar);
        }
        JS_FreeValue(ctx, kids);
    }

    ncSetOwnerDocRec(ctx, g, cloned, target_doc);
    const src_cer = ncGetExplicitNodeCustomElementRegistry(ctx, node);
    const g_ce = JS_GetPropertyStr(ctx, g, "customElements");
    const src_is_global_ce = (src_cer.tag == JS_TAG_OBJECT && !jsIsNull(src_cer) && g_ce.tag == JS_TAG_OBJECT && !jsIsNull(g_ce) && jsSameObject(src_cer, g_ce));
    JS_FreeValue(ctx, g_ce);
    const has_target_ce = (target_ce.tag == JS_TAG_OBJECT && !jsIsNull(target_ce));
    if (has_target_ce && src_is_global_ce && !jsSameObject(src_cer, target_ce)) {
        JS_FreeValue(ctx, src_cer);
        * = JS_DefinePropertyValueStr(ctx, cloned, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, cloned, "_customElementRegistry", JS_DupValue(ctx, target_ce), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        registerScopedRegistryDoc(ctx, target_ce, target_doc);
    } else if (src_cer.tag == JS_TAG_OBJECT && !jsIsNull(src_cer)) {
        registerScopedRegistryDoc(ctx, src_cer, target_doc);
        * = JS_DefinePropertyValueStr(ctx, cloned, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, cloned, "_customElementRegistry", src_cer, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    } else {
        JS_FreeValue(ctx, src_cer);
        if (has_target_ce) {
            * = JS_DefinePropertyValueStr(ctx, cloned, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, cloned, "_customElementRegistry", JS_DupValue(ctx, target_ce), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            registerScopedRegistryDoc(ctx, target_ce, target_doc);
        }
    }
    return cloned;
}

@c fn qjs_nc_doc_import_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!ncRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const orig_import = unsafe { func_data[0] };
    if (argc < 1 || unsafe { argv[0].tag != JS_TAG_OBJECT } || jsIsNull(unsafe { argv[0] })) {
        return webidlThrowTypeError(ctx, "Failed to execute 'importNode' on 'Document': parameter 1 is not of type 'Node'.");
    }
    const node = unsafe { argv[0] };
    let deep = false;
    let has_explicit_registry = false;
    let explicit_registry = jsUndefined();
    defer JS_FreeValue(ctx, explicit_registry);
    if (argc >= 2) {
        const opts = unsafe { argv[1] };
        if (opts.tag == JS_TAG_OBJECT && !jsIsNull(opts)) {
            const self_only_v = JS_GetPropertyStr(ctx, opts, "selfOnly");
            if (jsIsException(self_only_v)) return self_only_v;
            const self_only = if (jsIsUndefined(self_only_v)) false else jsToBool(ctx, self_only_v);
            JS_FreeValue(ctx, self_only_v);
            deep = !self_only;

            const cer_v = JS_GetPropertyStr(ctx, opts, "customElementRegistry");
            if (jsIsException(cer_v)) return cer_v;
            if (!jsIsUndefined(cer_v)) {
                if (jsIsNull(cer_v) || cer_v.tag != JS_TAG_OBJECT) {
                    JS_FreeValue(ctx, cer_v);
                    return webidlThrowTypeError(ctx, "Failed to execute 'importNode' on 'Document': Failed to read the 'customElementRegistry' property from 'ImportNodeOptions': Value is not of type 'CustomElementRegistry'.");
                }
                has_explicit_registry = true;
                explicit_registry = cer_v;
            } else {
                JS_FreeValue(ctx, cer_v);
            }
        } else {
            deep = jsToBool(ctx, opts);
        }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const sr_ctor = JS_GetPropertyStr(ctx, g, "ShadowRoot");
    if (JS_IsFunction(ctx, sr_ctor)) {
        const sr_proto = JS_GetPropertyStr(ctx, sr_ctor, "prototype");
        const is_p = callMethod1(ctx, sr_proto, "isPrototypeOf", node);
        const is_sr = jsToBool(ctx, is_p);
        JS_FreeValue(ctx, is_p);
        JS_FreeValue(ctx, sr_proto);
        if (is_sr) {
            JS_FreeValue(ctx, sr_ctor);
            return webidlThrowDOMException(ctx, "Failed to execute 'importNode' on 'Document': ShadowRoot nodes are not importable.", "NotSupportedError");
        }
    }
    JS_FreeValue(ctx, sr_ctor);

    let is_parsed = false;
    const ipn_fn = JS_GetPropertyStr(ctx, g, "isParsedNode");
    if (JS_IsFunction(ctx, ipn_fn)) {
        let iargs: [1]JSValue = [node];
        const ir = unsafe { JS_Call(ctx, ipn_fn, g, 1, @ptrCast(&iargs[0])) };
        if (!jsIsException(ir)) is_parsed = jsToBool(ctx, ir) else JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, ir);
    }
    JS_FreeValue(ctx, ipn_fn);

    let is_tmpl = false;
    let is_cross_doc = false;
    const od = JS_GetPropertyStr(ctx, node, "ownerDocument");
    if (od.tag == JS_TAG_OBJECT && !jsIsNull(od)) {
        const td = JS_GetPropertyStr(ctx, od, "_isTemplateDoc");
        is_tmpl = jsToBool(ctx, td);
        JS_FreeValue(ctx, td);
        if (!jsSameObject(od, this_val)) is_cross_doc = true;
    }
    JS_FreeValue(ctx, od);

    if (!is_parsed && !is_tmpl && !has_explicit_registry && JS_IsFunction(ctx, orig_import)) {
        const src_cer = ncGetExplicitNodeCustomElementRegistry(ctx, node);
        const has_null_src_cer = jsIsNull(src_cer);
        JS_FreeValue(ctx, src_cer);
        const has_is_val = ncNodeHasIsValueRec(ctx, node, deep, 0);
        if (!has_null_src_cer && !has_is_val) {
            let nargs: [2]JSValue = [node, jsBool(deep)];
            const nc = unsafe { JS_Call(ctx, orig_import, this_val, 2, @ptrCast(&nargs[0])) };
            if (!jsIsException(nc) && nc.tag == JS_TAG_OBJECT && !jsIsNull(nc)) {
                ncSetOwnerDocRec(ctx, g, nc, this_val);
                return nc;
            }
            if (jsIsException(nc)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, nc);
        }
    }

    const it_doc = JS_GetPropertyStr(ctx, this_val, "_isInertTemplateDocument");
    const is_inert = jsToBool(ctx, it_doc);
    JS_FreeValue(ctx, it_doc);

    const target_ce = if (has_explicit_registry)
        JS_DupValue(ctx, explicit_registry)
    else if (!is_inert)
        ncGetDocCustomElementRegistry(ctx, g, this_val)
    else
        jsNull();
    defer JS_FreeValue(ctx, target_ce);

    let cloned = jsUndefined();
    if (!is_inert && is_cross_doc && getNodeType(ctx, node) == ELEMENT_NODE) {
        const imp_el = ncImportElementWithTargetDoc(ctx, g, this_val, target_ce, node, deep);
        if (jsIsException(imp_el)) return imp_el;
        if (!jsIsUndefined(imp_el)) {
            cloned = imp_el;
        }
    }

    if (jsIsUndefined(cloned)) {
        const cn_fn = JS_GetPropertyStr(ctx, node, "cloneNode");
        defer JS_FreeValue(ctx, cn_fn);
        if (!JS_IsFunction(ctx, cn_fn)) return jsNull();
        let cargs: [1]JSValue = [jsBool(deep)];
        cloned = unsafe { JS_Call(ctx, cn_fn, node, 1, @ptrCast(&cargs[0])) };
        if (jsIsException(cloned)) return cloned;
        ncSetOwnerDocRec(ctx, g, cloned, this_val);
    }

    if (!is_inert && target_ce.tag == JS_TAG_OBJECT && !jsIsNull(target_ce)) {
        registerScopedRegistryDoc(ctx, target_ce, this_val);
        ncApplyFallbackRegistryRec(ctx, cloned, target_ce, 0);
        const up = JS_GetPropertyStr(ctx, target_ce, "upgrade");
        if (JS_IsFunction(ctx, up)) {
            let uargs: [1]JSValue = [cloned];
            const ur = unsafe { JS_Call(ctx, up, target_ce, 1, @ptrCast(&uargs[0])) };
            if (jsIsException(ur)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ur);
        }
        JS_FreeValue(ctx, up);
    }
    return cloned;
}

@c fn qjs_nc_install_doc_node_methods(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc_ctor = JS_GetPropertyStr(ctx, g, "Document");
    defer JS_FreeValue(ctx, doc_ctor);
    const doc_proto = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
    defer JS_FreeValue(ctx, doc_proto);
    if (doc_proto.tag != JS_TAG_OBJECT || jsIsNull(doc_proto)) return jsUndefined();

    const obj_ctor = JS_GetPropertyStr(ctx, g, "Object");
    const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
    let has_tc = false;
    if (JS_IsFunction(ctx, gopd)) {
        let args: [2]JSValue = [doc_proto, jsNewString(ctx, "textContent")];
        const d = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[1]);
        if (!jsIsException(d) && !jsIsUndefined(d) && !jsIsNull(d)) has_tc = true;
        if (jsIsException(d)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, d);
    }
    JS_FreeValue(ctx, gopd);
    JS_FreeValue(ctx, obj_ctor);
    if (!has_tc) {
        defineGetterSetter(ctx, doc_proto, "textContent", qjs_nc_doc_text_content_get, qjs_nc_doc_text_content_set, JS_PROP_CONFIGURABLE);
    }

    const ctn = JS_GetPropertyStr(ctx, doc_proto, "createTextNode");
    if (!JS_IsFunction(ctx, ctn)) webidlDefineMethod(ctx, doc_proto, "createTextNode", qjs_nc_doc_create_text_node, 1);
    JS_FreeValue(ctx, ctn);

    const cc = JS_GetPropertyStr(ctx, doc_proto, "createComment");
    if (!JS_IsFunction(ctx, cc)) webidlDefineMethod(ctx, doc_proto, "createComment", qjs_nc_doc_create_comment, 1);
    JS_FreeValue(ctx, cc);

    const cdf = JS_GetPropertyStr(ctx, doc_proto, "createDocumentFragment");
    if (!JS_IsFunction(ctx, cdf)) webidlDefineMethod(ctx, doc_proto, "createDocumentFragment", qjs_nc_doc_create_fragment, 0);
    JS_FreeValue(ctx, cdf);

    const orig_imp = JS_GetPropertyStr(ctx, doc_proto, "importNode");
    let fd: [1]JSValue = [orig_imp];
    const imp_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_nc_doc_import_node, "importNode", 1, 0, 1, @ptrCast(&fd[0])) };
    * = JS_SetPropertyStr(ctx, doc_proto, "importNode", JS_DupValue(ctx, imp_fn));
    JS_FreeValue(ctx, orig_imp);

    const doc_inst = JS_GetPropertyStr(ctx, g, "document");
    if (doc_inst.tag == JS_TAG_OBJECT && !jsIsNull(doc_inst)) {
        const obj_c2 = JS_GetPropertyStr(ctx, g, "Object");
        const hop = JS_GetPropertyStr(ctx, obj_c2, "prototype");
        const hop_fn = JS_GetPropertyStr(ctx, hop, "hasOwnProperty");
        if (JS_IsFunction(ctx, hop_fn)) {
            let hargs: [1]JSValue = [jsNewString(ctx, "importNode")];
            const hr = unsafe { JS_Call(ctx, hop_fn, doc_inst, 1, @ptrCast(&hargs[0])) };
            JS_FreeValue(ctx, hargs[0]);
            if (!jsIsException(hr) && jsToBool(ctx, hr)) {
                * = JS_SetPropertyStr(ctx, doc_inst, "importNode", JS_DupValue(ctx, imp_fn));
            } else if (jsIsException(hr)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, hr);
        }
        JS_FreeValue(ctx, hop_fn);
        JS_FreeValue(ctx, hop);
        JS_FreeValue(ctx, obj_c2);
    }
    JS_FreeValue(ctx, doc_inst);
    JS_FreeValue(ctx, imp_fn);
    return jsUndefined();
}

// ============================================================================
// Comment, CDATASection, ProcessingInstruction Subclasses
// ============================================================================

@c fn qjs_nc_char_data_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_nc_text_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = JS_GetPropertyStr(ctx, g, "Text");
    const proto = JS_GetPropertyStr(ctx, ctor, "prototype");
    JS_FreeValue(ctx, ctor);
    const obj = JS_NewObject(ctx);
    if (proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, obj, proto);
    JS_FreeValue(ctx, proto);
    const node_ctor = JS_GetPropertyStr(ctx, g, "Node");
    if (JS_IsFunction(ctx, node_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, node_ctor, obj, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, node_ctor);
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        let l: usize = 0;
        const p = JS_ToCStringLen2(ctx, &l, unsafe { argv[0] }, 0);
        * = JS_SetPropertyStr(ctx, obj, "_data", if (p != null) jsNewString(ctx, unsafe { p.?[0..l] }) else jsNewString(ctx, ""));
        if (p != null) JS_FreeCString(ctx, p);
    } else {
        * = JS_SetPropertyStr(ctx, obj, "_data", jsNewString(ctx, ""));
    }
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(TEXT_NODE), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeName", jsNewString(ctx, "#text"), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    return obj;
}

@c fn qjs_nc_node_tag_name_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc; * = argv; * = magic;
    if (getNodeType(ctx, this_val) != 1) return jsUndefined();
    const orig_get = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig_get)) {
        let dummy: [1]JSValue = [jsUndefined()];
        return unsafe { JS_Call(ctx, orig_get, this_val, 0, @ptrCast(&dummy[0])) };
    }
    return jsUndefined();
}

@c fn qjs_nc_comment_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = JS_GetPropertyStr(ctx, g, "Comment");
    const proto = JS_GetPropertyStr(ctx, ctor, "prototype");
    JS_FreeValue(ctx, ctor);
    const obj = JS_NewObject(ctx);
    if (proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, obj, proto);
    JS_FreeValue(ctx, proto);
    const node_ctor = JS_GetPropertyStr(ctx, g, "Node");
    if (JS_IsFunction(ctx, node_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, node_ctor, obj, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, node_ctor);
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        let l: usize = 0;
        const p = JS_ToCStringLen2(ctx, &l, unsafe { argv[0] }, 0);
        * = JS_SetPropertyStr(ctx, obj, "_data", if (p != null) jsNewString(ctx, unsafe { p.?[0..l] }) else jsNewString(ctx, ""));
        if (p != null) JS_FreeCString(ctx, p);
    } else {
        * = JS_SetPropertyStr(ctx, obj, "_data", jsNewString(ctx, ""));
    }
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(COMMENT_NODE), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeName", jsNewString(ctx, "#comment"), JS_PROP_CONFIGURABLE);
    return obj;
}

@c fn qjs_nc_comment_tag_name_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

@c fn qjs_nc_cdata_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_nc_cdata_create_internal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const text_ctor = JS_GetPropertyStr(ctx, g, "Text");
    let targs: [1]JSValue = [if (argc >= 1) unsafe { argv[0] } else jsUndefined()];
    const obj = unsafe { JS_CallConstructor(ctx, text_ctor, if (argc >= 1) 1 else 0, @ptrCast(&targs[0])) };
    JS_FreeValue(ctx, text_ctor);
    if (jsIsException(obj)) return obj;
    const ctor = JS_GetPropertyStr(ctx, g, "CDATASection");
    const proto = JS_GetPropertyStr(ctx, ctor, "prototype");
    JS_FreeValue(ctx, ctor);
    if (proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, obj, proto);
    JS_FreeValue(ctx, proto);
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(4), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeName", jsNewString(ctx, "#cdata-section"), JS_PROP_CONFIGURABLE);
    return obj;
}

@c fn qjs_nc_pi_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_nc_pi_create_internal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = JS_GetPropertyStr(ctx, g, "ProcessingInstruction");
    const proto = JS_GetPropertyStr(ctx, ctor, "prototype");
    JS_FreeValue(ctx, ctor);
    const obj = JS_NewObject(ctx);
    if (proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, obj, proto);
    JS_FreeValue(ctx, proto);
    const node_ctor = JS_GetPropertyStr(ctx, g, "Node");
    if (JS_IsFunction(ctx, node_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, node_ctor, obj, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, node_ctor);
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        let l: usize = 0;
        const p = JS_ToCStringLen2(ctx, &l, unsafe { argv[1] }, 0);
        * = JS_SetPropertyStr(ctx, obj, "_data", if (p != null) jsNewString(ctx, unsafe { p.?[0..l] }) else jsNewString(ctx, ""));
        if (p != null) JS_FreeCString(ctx, p);
    } else {
        * = JS_SetPropertyStr(ctx, obj, "_data", jsNewString(ctx, ""));
    }
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        let l: usize = 0;
        const p = JS_ToCStringLen2(ctx, &l, unsafe { argv[0] }, 0);
        * = JS_SetPropertyStr(ctx, obj, "_target", if (p != null) jsNewString(ctx, unsafe { p.?[0..l] }) else jsNewString(ctx, ""));
        if (p != null) JS_FreeCString(ctx, p);
    } else {
        * = JS_SetPropertyStr(ctx, obj, "_target", jsNewString(ctx, ""));
    }
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(7), JS_PROP_CONFIGURABLE);
    return obj;
}

@c fn qjs_nc_pi_target_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!ncRequirePiBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const tv = JS_GetPropertyStr(ctx, this_val, "_target");
    if (jsIsUndefined(tv) || jsIsNull(tv) || !jsToBool(ctx, tv)) {
        JS_FreeValue(ctx, tv);
        return jsNewString(ctx, "");
    }
    return tv;
}

fn ncDecodeXmlEntities(raw: []const u8, out_buf: []u8): []const u8 {
    let i: usize = 0;
    let o: usize = 0;
    while (i < raw.len && o < out_buf.len) {
        if (raw[i] == '&') {
            let semi = i + 1;
            while (semi < raw.len && raw[semi] != ';' && semi - i < 16) : (semi += 1) {}
            if (semi < raw.len && raw[semi] == ';') {
                const ent = raw[i + 1 .. semi];
                if (std.mem.eql(u8, ent, "amp")) {
                    out_buf[o] = '&';
                    o += 1;
                    i = semi + 1;
                    continue;
                } else if (std.mem.eql(u8, ent, "apos")) {
                    out_buf[o] = '\'';
                    o += 1;
                    i = semi + 1;
                    continue;
                } else if (std.mem.eql(u8, ent, "quot")) {
                    out_buf[o] = '"';
                    o += 1;
                    i = semi + 1;
                    continue;
                } else if (std.mem.eql(u8, ent, "lt")) {
                    out_buf[o] = '<';
                    o += 1;
                    i = semi + 1;
                    continue;
                } else if (std.mem.eql(u8, ent, "gt")) {
                    out_buf[o] = '>';
                    o += 1;
                    i = semi + 1;
                    continue;
                } else if (ent.len >= 2 && ent[0] == '#') {
                    let nc_code_pt: u32 = 0;
                    let valid = false;
                    if (ent.len >= 3 && (ent[1] == 'x' || ent[1] == 'X')) {
                        valid = true;
                        let k: usize = 2;
                        while (k < ent.len) : (k += 1) {
                            const ch = ent[k];
                            let d: u32 = 0;
                            if (ch >= '0' && ch <= '9') d = @as(u32, ch - '0')
                            else if (ch >= 'a' && ch <= 'f') d = @as(u32, ch - 'a' + 10)
                            else if (ch >= 'A' && ch <= 'F') d = @as(u32, ch - 'A' + 10)
                            else { valid = false; break; }
                            nc_code_pt = (nc_code_pt << 4) | d;
                        }
                    } else {
                        valid = true;
                        let k: usize = 1;
                        while (k < ent.len) : (k += 1) {
                            const ch = ent[k];
                            if (ch >= '0' && ch <= '9') {
                                nc_code_pt = nc_code_pt * 10 + @as(u32, ch - '0');
                            } else {
                                valid = false;
                                break;
                            }
                        }
                    }
                    if (valid && nc_code_pt <= 0x10FFFF) {
                        if (nc_code_pt < 0x80 && o < out_buf.len) {
                            out_buf[o] = @intCast(nc_code_pt);
                            o += 1;
                        } else if (nc_code_pt < 0x800 && o + 1 < out_buf.len) {
                            out_buf[o] = @intCast(0xC0 | (nc_code_pt >> 6));
                            out_buf[o + 1] = @intCast(0x80 | (nc_code_pt & 0x3F));
                            o += 2;
                        } else if (nc_code_pt < 0x10000 && o + 2 < out_buf.len) {
                            out_buf[o] = @intCast(0xE0 | (nc_code_pt >> 12));
                            out_buf[o + 1] = @intCast(0x80 | ((nc_code_pt >> 6) & 0x3F));
                            out_buf[o + 2] = @intCast(0x80 | (nc_code_pt & 0x3F));
                            o += 3;
                        } else if (o + 3 < out_buf.len) {
                            out_buf[o] = @intCast(0xF0 | (nc_code_pt >> 18));
                            out_buf[o + 1] = @intCast(0x80 | ((nc_code_pt >> 12) & 0x3F));
                            out_buf[o + 2] = @intCast(0x80 | ((nc_code_pt >> 6) & 0x3F));
                            out_buf[o + 3] = @intCast(0x80 | (nc_code_pt & 0x3F));
                            o += 4;
                        }
                        i = semi + 1;
                        continue;
                    }
                }
            }
        }
        out_buf[o] = raw[i];
        o += 1;
        i += 1;
    }
    return out_buf[0..o];
}

@c fn qjs_nc_pi_sheet_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const tv = JS_GetPropertyStr(ctx, this_val, "_target");
    defer JS_FreeValue(ctx, tv);
    let t_len: usize = 0;
    const t_ptr = JS_ToCStringLen2(ctx, &t_len, tv, 0);
    if (t_ptr == null) return jsNull();
    const is_ss = std.mem.eql(u8, unsafe { t_ptr.?[0..t_len] }, "xml-stylesheet");
    JS_FreeCString(ctx, t_ptr);
    if (!is_ss) return jsNull();

    const dv = JS_GetPropertyStr(ctx, this_val, "_data");
    defer JS_FreeValue(ctx, dv);
    let d_len: usize = 0;
    const d_ptr = JS_ToCStringLen2(ctx, &d_len, dv, 0);
    if (d_ptr == null) return jsNull();
    defer JS_FreeCString(ctx, d_ptr);
    const data = unsafe { d_ptr.?[0..d_len] };

    // Extract href="..." or href='...' pseudo-attribute from PI data.
    let i: usize = 0;
    let href_raw: []const u8 = "";
    let found_href = false;
    while (i + 5 <= data.len) : (i += 1) {
        if (i > 0 && data[i - 1] != ' ' && data[i - 1] != '\t' && data[i - 1] != '\r' && data[i - 1] != '\n') {
            continue;
        }
        if (std.mem.eql(u8, data[i .. i + 4], "href")) {
            let j = i + 4;
            while (j < data.len && (data[j] == ' ' || data[j] == '\t' || data[j] == '\r' || data[j] == '\n')) : (j += 1) {}
            if (j < data.len && data[j] == '=') {
                j += 1;
                while (j < data.len && (data[j] == ' ' || data[j] == '\t' || data[j] == '\r' || data[j] == '\n')) : (j += 1) {}
                if (j < data.len && (data[j] == '"' || data[j] == '\'')) {
                    const q = data[j];
                    j += 1;
                    const start = j;
                    while (j < data.len && data[j] != q) : (j += 1) {}
                    if (j < data.len) {
                        href_raw = data[start..j];
                        found_href = true;
                        break;
                    }
                }
            }
        }
    }
    if (!found_href) return jsNull();

    let dec_buf: [2048]u8 = undefined;
    let href_str: []const u8 = "";
    if (href_raw.len <= dec_buf.len) {
        href_str = ncDecodeXmlEntities(href_raw, dec_buf[0..dec_buf.len]);
    } else {
        href_str = href_raw;
    }
    const sheet = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, sheet, "href", jsNewString(ctx, href_str));
    return sheet;
}

fn ncGetAdjacentElementSibling(ctx: *JSContext, this_val: JSValue, prop_name: [*:0]const u8): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const nt = getNodeType(ctx, this_val);
    if (nt != TEXT_NODE && nt != COMMENT_NODE && nt != 4 && nt != 7) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    let sib = JS_GetPropertyStr(ctx, this_val, prop_name);
    let depth: usize = 0;
    while (sib.tag == JS_TAG_OBJECT && depth < 100000) : (depth += 1) {
        if (getNodeType(ctx, sib) == 1) return sib;
        const next_sib = JS_GetPropertyStr(ctx, sib, prop_name);
        JS_FreeValue(ctx, sib);
        sib = next_sib;
    }
    JS_FreeValue(ctx, sib);
    return jsNull();
}

@c fn qjs_nc_cd_prev_element_sibling_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return ncGetAdjacentElementSibling(ctx, this_val, "previousSibling");
}

@c fn qjs_nc_cd_next_element_sibling_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return ncGetAdjacentElementSibling(ctx, this_val, "nextSibling");
}

@c fn qjs_nc_install_char_subclasses(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const node_ctor = JS_GetPropertyStr(ctx, g, "Node");
    const node_proto = JS_GetPropertyStr(ctx, node_ctor, "prototype");
    defer JS_FreeValue(ctx, node_ctor);
    defer JS_FreeValue(ctx, node_proto);

    // CharacterData
    const cd_proto = JS_NewObject(ctx);
    if (node_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, cd_proto, node_proto);
    defineGetterSetter(ctx, cd_proto, "previousElementSibling", qjs_nc_cd_prev_element_sibling_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetterSetter(ctx, cd_proto, "nextElementSibling", qjs_nc_cd_next_element_sibling_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    const cd_ctor = JS_NewCFunction2(ctx, qjs_nc_char_data_ctor, "CharacterData", 0, JS_CFUNC_constructor, 0);
    if (node_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, node_ctor)) * = JS_SetPrototype(ctx, cd_ctor, node_ctor);
    * = JS_SetConstructor(ctx, cd_ctor, cd_proto);
    * = JS_DefinePropertyValueStr(ctx, g, "CharacterData", JS_DupValue(ctx, cd_ctor), JS_PROP_C_W_E);
    defer JS_FreeValue(ctx, cd_ctor);
    defer JS_FreeValue(ctx, cd_proto);

    // Text
    const text_proto = JS_NewObject(ctx);
    if (cd_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, text_proto, cd_proto);
    * = JS_DefinePropertyValueStr(ctx, text_proto, "nodeType", jsInt(TEXT_NODE), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, text_proto, "nodeName", jsNewString(ctx, "#text"), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    ncDefineToStringTag(ctx, g, text_proto, "Text");
    defineGetterSetter(ctx, text_proto, "tagName", qjs_nc_comment_tag_name_get, null, JS_PROP_CONFIGURABLE);
    const text_ctor = JS_NewCFunction2(ctx, qjs_nc_text_ctor, "Text", 0, JS_CFUNC_constructor, 0);
    * = JS_SetPrototype(ctx, text_ctor, cd_ctor);
    * = JS_SetConstructor(ctx, text_ctor, text_proto);
    * = JS_DefinePropertyValueStr(ctx, g, "Text", JS_DupValue(ctx, text_ctor), JS_PROP_C_W_E);
    defer JS_FreeValue(ctx, text_ctor);
    defer JS_FreeValue(ctx, text_proto);

    // Node.prototype.tagName
    if (node_proto.tag == JS_TAG_OBJECT) {
        const obj_ctor = JS_GetPropertyStr(ctx, g, "Object");
        const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
        const dp = JS_GetPropertyStr(ctx, obj_ctor, "defineProperty");
        let orig_tn_get = jsUndefined();
        if (JS_IsFunction(ctx, gopd)) {
            let args: [2]JSValue = [node_proto, jsNewString(ctx, "tagName")];
            const d = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, args[1]);
            if (!jsIsException(d) && d.tag == JS_TAG_OBJECT) {
                orig_tn_get = JS_GetPropertyStr(ctx, d, "get");
            } else if (jsIsException(d)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, d);
        }
        let fd: [1]JSValue = [orig_tn_get];
        const wrap_get = unsafe { JS_NewCFunctionData2(ctx, qjs_nc_node_tag_name_wrap, "get tagName", 0, 0, 1, @ptrCast(&fd[0])) };
        const nd = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, nd, "get", wrap_get);
        * = JS_SetPropertyStr(ctx, nd, "configurable", jsBool(true));
        if (JS_IsFunction(ctx, dp)) {
            let dargs: [3]JSValue = [node_proto, jsNewString(ctx, "tagName"), nd];
            const dr = unsafe { JS_Call(ctx, dp, obj_ctor, 3, @ptrCast(&dargs[0])) };
            JS_FreeValue(ctx, dargs[1]);
            if (jsIsException(dr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, dr);
        }
        JS_FreeValue(ctx, nd);
        JS_FreeValue(ctx, orig_tn_get);
        JS_FreeValue(ctx, dp);
        JS_FreeValue(ctx, gopd);
        JS_FreeValue(ctx, obj_ctor);
    }

    // Comment
    const cm_proto = JS_NewObject(ctx);
    if (cd_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, cm_proto, cd_proto);
    * = JS_DefinePropertyValueStr(ctx, cm_proto, "nodeType", jsInt(COMMENT_NODE), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, cm_proto, "nodeName", jsNewString(ctx, "#comment"), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    ncDefineToStringTag(ctx, g, cm_proto, "Comment");
    defineGetterSetter(ctx, cm_proto, "tagName", qjs_nc_comment_tag_name_get, null, JS_PROP_CONFIGURABLE);
    const cm_ctor = JS_NewCFunction2(ctx, qjs_nc_comment_ctor, "Comment", 0, JS_CFUNC_constructor, 0);
    * = JS_SetPrototype(ctx, cm_ctor, cd_ctor);
    * = JS_SetConstructor(ctx, cm_ctor, cm_proto);
    * = JS_DefinePropertyValueStr(ctx, g, "Comment", cm_ctor, JS_PROP_C_W_E);
    JS_FreeValue(ctx, cm_proto);

    // CDATASection
    const cd_s_proto = JS_NewObject(ctx);
    if (text_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, cd_s_proto, text_proto);
    * = JS_DefinePropertyValueStr(ctx, cd_s_proto, "nodeType", jsInt(4), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, cd_s_proto, "nodeName", jsNewString(ctx, "#cdata-section"), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    ncDefineToStringTag(ctx, g, cd_s_proto, "CDATASection");
    const cd_s_ctor = JS_NewCFunction2(ctx, qjs_nc_cdata_ctor, "CDATASection", 0, JS_CFUNC_constructor, 0);
    * = JS_SetPrototype(ctx, cd_s_ctor, text_ctor);
    * = JS_SetConstructor(ctx, cd_s_ctor, cd_s_proto);
    * = JS_DefinePropertyValueStr(ctx, g, "CDATASection", cd_s_ctor, JS_PROP_C_W_E);
    const cdata_factory = JS_NewCFunction2(ctx, qjs_nc_cdata_create_internal, "__capsurf_createCDATASection", 1, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyValueStr(ctx, g, "__capsurf_createCDATASection", cdata_factory, 0);
    JS_FreeValue(ctx, cd_s_proto);

    // ProcessingInstruction
    const pi_proto = JS_NewObject(ctx);
    if (cd_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, pi_proto, cd_proto);
    * = JS_DefinePropertyValueStr(ctx, pi_proto, "nodeType", jsInt(7), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    ncDefineToStringTag(ctx, g, pi_proto, "ProcessingInstruction");
    defineGetterSetter(ctx, pi_proto, "nodeName", qjs_nc_pi_target_get, null, JS_PROP_CONFIGURABLE);
    defineGetterSetter(ctx, pi_proto, "target", qjs_nc_pi_target_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetterSetter(ctx, pi_proto, "sheet", qjs_nc_pi_sheet_get, null, JS_PROP_CONFIGURABLE);
    const pi_ctor = JS_NewCFunction2(ctx, qjs_nc_pi_ctor, "ProcessingInstruction", 0, JS_CFUNC_constructor, 0);
    * = JS_SetPrototype(ctx, pi_ctor, cd_ctor);
    * = JS_SetConstructor(ctx, pi_ctor, pi_proto);
    * = JS_DefinePropertyValueStr(ctx, g, "ProcessingInstruction", pi_ctor, JS_PROP_C_W_E);
    const pi_factory = JS_NewCFunction2(ctx, qjs_nc_pi_create_internal, "__capsurf_createProcessingInstruction", 2, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyValueStr(ctx, g, "__capsurf_createProcessingInstruction", pi_factory, 0);
    // Upgrade any document-level ProcessingInstruction wrappers created before ProcessingInstruction global existed.
    const pi_doc_val = JS_GetPropertyStr(ctx, g, "document");
    if (pi_doc_val.tag == JS_TAG_OBJECT && !jsIsNull(pi_doc_val)) {
        const pi_dkids = JS_GetPropertyStr(ctx, pi_doc_val, "_children");
        if (pi_dkids.tag == JS_TAG_OBJECT && !jsIsNull(pi_dkids)) {
            const pi_lv = JS_GetPropertyStr(ctx, pi_dkids, "length");
            let pi_klen: i32 = 0;
            * = JS_ToInt32(ctx, &pi_klen, pi_lv);
            JS_FreeValue(ctx, pi_lv);
            let pi_ki: u32 = 0;
            while (pi_ki < @as(u32, @intCast(if (pi_klen > 0) pi_klen else 0))) : (pi_ki += 1) {
                const pi_kid = JS_GetPropertyUint32(ctx, pi_dkids, pi_ki);
                if (pi_kid.tag == JS_TAG_OBJECT && !jsIsNull(pi_kid)) {
                    if (getNodeType(ctx, pi_kid) == 7) {
                        * = JS_SetPrototype(ctx, pi_kid, pi_proto);
                    }
                }
                JS_FreeValue(ctx, pi_kid);
            }
        }
        JS_FreeValue(ctx, pi_dkids);
    }
    JS_FreeValue(ctx, pi_doc_val);
    JS_FreeValue(ctx, pi_proto);

    return jsUndefined();
}
