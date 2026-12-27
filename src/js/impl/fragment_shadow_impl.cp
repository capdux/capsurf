// src/js/impl/fragment_shadow_impl.cp
// Native CP implementation for DocumentFragment, ShadowRoot,
// installChildNodeMethods (before/after/replaceWith/remove),
// installParentNodeMethods (prepend/append/replaceChildren/querySelector/querySelectorAll),
// and getHTMLImpl.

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
    JS_GetRuntime,
    JS_GetProperty,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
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
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToString,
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
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    defineMethod,
    defineGetterSetter,
} from "../qjs_engine.cp";
import {
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import { ttRequireHtml, ttSetBypassInnerHtmlCheck } from "./trusted_types_impl.cp";

@c {
    fn JS_GetPrototype(ctx: *JSContext, val: JSValue): JSValue;
}

const ELEMENT_NODE: i32 = 1;
const TEXT_NODE: i32 = 3;
const PROCESSING_INSTRUCTION_NODE: i32 = 7;
const COMMENT_NODE: i32 = 8;
const DOCUMENT_NODE: i32 = 9;
const DOCUMENT_TYPE_NODE: i32 = 10;
const DOCUMENT_FRAGMENT_NODE: i32 = 11;

let g_df_class_id: u32 = 0;
let g_shadow_root_class_id: u32 = 0;

struct ShadowRootData {
    host: JSValue;
    mode: JSValue;
    children: JSValue;
    slot_assignment: JSValue;
    delegates_focus: bool;
    serializable: bool;
    clonable: bool;
    nid: JSValue;
    onslotchange: JSValue;
}

// ============================================================================
// GC Finalizers & Mark Hooks
// ============================================================================

@c fn qjs_df_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    * = val;
}

@c fn qjs_shadow_root_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_shadow_root_class_id)) {
        const s = unsafe { @as(*ShadowRootData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.host);
        JS_FreeValueRT(rt, s.mode);
        JS_FreeValueRT(rt, s.children);
        JS_FreeValueRT(rt, s.slot_assignment);
        JS_FreeValueRT(rt, s.nid);
        JS_FreeValueRT(rt, s.onslotchange);
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

@c fn qjs_shadow_root_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_shadow_root_class_id)) {
        const s = unsafe { @as(*ShadowRootData, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.host, mark_func);
        JS_MarkValue(rt, s.mode, mark_func);
        JS_MarkValue(rt, s.children, mark_func);
        JS_MarkValue(rt, s.slot_assignment, mark_func);
        JS_MarkValue(rt, s.nid, mark_func);
        JS_MarkValue(rt, s.onslotchange, mark_func);
    }
}

// ============================================================================
// Low-level Helpers
// ============================================================================

fn registerClassDef(
    rt: *JSRuntime,
    class_id: *u32,
    name: [*:0]const u8,
    finalizer: (@c fn(rt: *JSRuntime, val: JSValue))?,
    gc_mark: (@c fn(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?))?,
) {
    if (class_id.* == 0) {
        * = JS_NewClassID(rt, class_id);
    }
    let def = JSClassDef{
        class_name: name,
        finalizer: finalizer,
        gc_mark: gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, class_id.*, &def);
}

fn fsStrictEq(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    if (a.tag == JS_TAG_OBJECT || a.tag == JS_TAG_INT) {
        return unsafe { a.u.uint64 == b.u.uint64 };
    }
    if (a.tag == JS_TAG_NULL || a.tag == JS_TAG_UNDEFINED) return true;
    return false;
}

fn fsClearException(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn fsGetIntProp(ctx: *JSContext, obj: JSValue, prop: [*c]const u8, fallback: i32): i32 {
    if (obj.tag != JS_TAG_OBJECT) return fallback;
    const v = JS_GetPropertyStr(ctx, obj, prop);
    defer JS_FreeValue(ctx, v);
    if (v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64) {
        let f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &f, v) == 0 && !std.math.isNan(f)) {
            return @intFromFloat(f);
        }
    }
    return fallback;
}

fn fsGetArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (arr.tag != JS_TAG_OBJECT) return 0;
    const lv = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) == 0 && n > 0) {
        return @intCast(n);
    }
    return 0;
}

fn fsArrayPush(ctx: *JSContext, arr: JSValue, item: JSValue) {
    const len = fsGetArrayLen(ctx, arr);
    * = JS_SetPropertyUint32(ctx, arr, len, JS_DupValue(ctx, item));
}

fn fsArrayIndexOf(ctx: *JSContext, arr: JSValue, item: JSValue): i32 {
    const len = fsGetArrayLen(ctx, arr);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const elem = JS_GetPropertyUint32(ctx, arr, i);
        const eq = fsStrictEq(elem, item);
        JS_FreeValue(ctx, elem);
        if (eq) return @intCast(i);
    }
    return -1;
}

fn fsArraySpliceOne(ctx: *JSContext, arr: JSValue, idx: u32) {
    const splice_fn = JS_GetPropertyStr(ctx, arr, "splice");
    defer JS_FreeValue(ctx, splice_fn);
    if (JS_IsFunction(ctx, splice_fn)) {
        let args: [2]JSValue = [jsInt(@intCast(idx)), jsInt(1)];
        const r = unsafe { JS_Call(ctx, splice_fn, arr, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, r);
    }
}

fn fsValToAllocSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0) orelse return null;
    defer JS_FreeCString(ctx, ptr);
    const out = unsafe { alloc.alloc(u8, len) } catch return null;
    if (len > 0) {
        unsafe { @memcpy(out, ptr[0..len]); }
    }
    return out;
}

fn fsAsciiLowerAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    let out = unsafe { alloc.alloc(u8, s.len) } catch return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        out[i] = if (c >= 'A' && c <= 'Z') c + 32 else c;
    }
    return out;
}

fn fsSetHiddenProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, val: JSValue) {
    if (obj.tag != JS_TAG_OBJECT) return;
    * = JS_DefinePropertyValueStr(ctx, obj, name, JS_DupValue(ctx, val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
}

fn fsHasProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    return !jsIsUndefined(v) && !jsIsException(v);
}

fn fsHasOwnPropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = JS_GetPropertyStr(ctx, g, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
    defer JS_FreeValue(ctx, obj_proto);
    const has_own = JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty");
    defer JS_FreeValue(ctx, has_own);
    if (!JS_IsFunction(ctx, has_own)) return false;
    const key = jsNewString(ctx, unsafe { std.mem.span(name) });
    defer JS_FreeValue(ctx, key);
    let args: [1]JSValue = [key];
    const r = unsafe { JS_Call(ctx, has_own, obj, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        fsClearException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, r);
    return jsToBool(ctx, r);
}

fn fsIsKnownProtoObj(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const df_ctor = JS_GetPropertyStr(ctx, g, "DocumentFragment");
    const df_proto = JS_GetPropertyStr(ctx, df_ctor, "prototype");
    JS_FreeValue(ctx, df_ctor);
    if (fsStrictEq(val, df_proto)) {
        JS_FreeValue(ctx, df_proto);
        return true;
    }
    JS_FreeValue(ctx, df_proto);
    const sr_ctor = JS_GetPropertyStr(ctx, g, "ShadowRoot");
    const sr_proto = JS_GetPropertyStr(ctx, sr_ctor, "prototype");
    JS_FreeValue(ctx, sr_ctor);
    if (fsStrictEq(val, sr_proto)) {
        JS_FreeValue(ctx, sr_proto);
        return true;
    }
    JS_FreeValue(ctx, sr_proto);
    const doc_ctor = JS_GetPropertyStr(ctx, g, "Document");
    const doc_proto = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
    JS_FreeValue(ctx, doc_ctor);
    if (fsStrictEq(val, doc_proto)) {
        JS_FreeValue(ctx, doc_proto);
        return true;
    }
    JS_FreeValue(ctx, doc_proto);
    const el_ctor = JS_GetPropertyStr(ctx, g, "Element");
    const el_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
    JS_FreeValue(ctx, el_ctor);
    if (fsStrictEq(val, el_proto)) {
        JS_FreeValue(ctx, el_proto);
        return true;
    }
    JS_FreeValue(ctx, el_proto);
    return false;
}

fn fsRequireDocumentFragmentBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT) return false;
    if (getShadowRootData(this_val) != null) return true;
    if (fsIsKnownProtoObj(ctx, this_val)) return false;
    if (fsHasOwnPropStr(ctx, this_val, "constructor")) return false;
    if (!fsHasOwnPropStr(ctx, this_val, "_children") &&
        !fsHasOwnPropStr(ctx, this_val, "_nid") &&
        !fsHasOwnPropStr(ctx, this_val, "_id")) return false;
    return fsGetIntProp(ctx, this_val, "nodeType", 0) == DOCUMENT_FRAGMENT_NODE;
}

fn fsRequireParentNodeBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT) return false;
    if (getShadowRootData(this_val) != null) return true;
    if (fsIsKnownProtoObj(ctx, this_val)) return false;
    if (fsHasOwnPropStr(ctx, this_val, "constructor")) return false;
    const nt = fsGetIntProp(ctx, this_val, "nodeType", 0);
    if (nt == DOCUMENT_FRAGMENT_NODE) {
        return fsHasOwnPropStr(ctx, this_val, "_children") ||
            fsHasOwnPropStr(ctx, this_val, "_nid") ||
            fsHasOwnPropStr(ctx, this_val, "_id");
    }
    return nt == ELEMENT_NODE || nt == DOCUMENT_NODE;
}

fn fsCallMethod0(ctx: *JSContext, obj: JSValue, name: [*c]const u8): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const fn_v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, fn_v, obj, 0, @ptrCast(&dummy[0])) };
}

fn fsCallMethod1(ctx: *JSContext, obj: JSValue, name: [*c]const u8, a0: JSValue): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const fn_v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_v, obj, 1, @ptrCast(&args[0])) };
}

fn fsCallMethod2(ctx: *JSContext, obj: JSValue, name: [*c]const u8, a0: JSValue, a1: JSValue): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const fn_v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_v, obj, 2, @ptrCast(&args[0])) };
}

fn fsCallProtoMethod1(ctx: *JSContext, proto_name: [*c]const u8, method_name: [*c]const u8, this_obj: JSValue, a0: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = JS_GetPropertyStr(ctx, global, proto_name);
    defer JS_FreeValue(ctx, ctor);
    const proto = JS_GetPropertyStr(ctx, ctor, "prototype");
    defer JS_FreeValue(ctx, proto);
    const fn_v = JS_GetPropertyStr(ctx, proto, method_name);
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_v, this_obj, 1, @ptrCast(&args[0])) };
}

fn fsCallProtoMethod2(ctx: *JSContext, proto_name: [*c]const u8, method_name: [*c]const u8, this_obj: JSValue, a0: JSValue, a1: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = JS_GetPropertyStr(ctx, global, proto_name);
    defer JS_FreeValue(ctx, ctor);
    const proto = JS_GetPropertyStr(ctx, ctor, "prototype");
    defer JS_FreeValue(ctx, proto);
    const fn_v = JS_GetPropertyStr(ctx, proto, method_name);
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_v, this_obj, 2, @ptrCast(&args[0])) };
}

fn fsEnsureChildren(ctx: *JSContext, node: JSValue): JSValue {
    if (node.tag != JS_TAG_OBJECT) return JS_NewArray(ctx);
    const existing = JS_GetPropertyStr(ctx, node, "_children");
    if (JS_IsArray(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const arr = JS_NewArray(ctx);
    fsSetHiddenProp(ctx, node, "_children", arr);
    return arr;
}

fn fsToJsString(ctx: *JSContext, val: JSValue): JSValue {
    if (val.tag == JS_TAG_STRING) return JS_DupValue(ctx, val);
    return JS_ToString(ctx, val);
}

fn fsCreateTextNode(ctx: *JSContext, doc: JSValue, text_val: JSValue): JSValue {
    const str_val = fsToJsString(ctx, text_val);
    if (jsIsException(str_val)) return jsException();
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

fn fsCreateDocumentFragment(ctx: *JSContext, doc: JSValue): JSValue {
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

fn fsResolveDoc(ctx: *JSContext, owner_doc: JSValue): JSValue {
    if (owner_doc.tag == JS_TAG_OBJECT) return JS_DupValue(ctx, owner_doc);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    if (doc.tag == JS_TAG_OBJECT) return doc;
    JS_FreeValue(ctx, doc);
    return jsNull();
}

fn fsResolveNodeDoc(ctx: *JSContext, node: JSValue): JSValue {
    if (node.tag == JS_TAG_OBJECT && fsGetIntProp(ctx, node, "nodeType", 0) == DOCUMENT_NODE) {
        return JS_DupValue(ctx, node);
    }
    const owner_doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
    defer JS_FreeValue(ctx, owner_doc);
    return fsResolveDoc(ctx, owner_doc);
}

fn fsIsNode(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const nt = JS_GetPropertyStr(ctx, val, "nodeType");
    defer JS_FreeValue(ctx, nt);
    return nt.tag == JS_TAG_INT || nt.tag == JS_TAG_FLOAT64;
}

fn convertNodesToFragment(ctx: *JSContext, argc: i32, argv: [*]const JSValue!, owner_doc: JSValue): JSValue {
    const doc = fsResolveDoc(ctx, owner_doc);
    defer JS_FreeValue(ctx, doc);
    if (argc == 1) {
        const n = unsafe { argv[0] };
        if (fsIsNode(ctx, n)) return JS_DupValue(ctx, n);
        return fsCreateTextNode(ctx, doc, n);
    }
    const frag = fsCreateDocumentFragment(ctx, doc);
    if (jsIsException(frag) || frag.tag != JS_TAG_OBJECT) return frag;
    let i: i32 = 0;
    while (i < argc) : (i += 1) {
        const n = unsafe { argv[i] };
        const node = if (fsIsNode(ctx, n)) JS_DupValue(ctx, n) else fsCreateTextNode(ctx, doc, n);
        if (jsIsException(node)) {
            JS_FreeValue(ctx, frag);
            return node;
        }
        const res = fsCallMethod1(ctx, frag, "appendChild", node);
        JS_FreeValue(ctx, node);
        if (jsIsException(res)) {
            JS_FreeValue(ctx, frag);
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return frag;
}

fn fsArgvContains(argv: [*]const JSValue!, argc: i32, target: JSValue): bool {
    let i: i32 = 0;
    while (i < argc) : (i += 1) {
        if (fsStrictEq(unsafe { argv[i] }, target)) return true;
    }
    return false;
}

fn fsGetKidsArrayCopy(ctx: *JSContext, node: JSValue): JSValue {
    const out = JS_NewArray(ctx);
    const cn = JS_GetPropertyStr(ctx, node, "childNodes");
    if (cn.tag == JS_TAG_OBJECT) {
        const len = fsGetArrayLen(ctx, cn);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, cn, i);
            fsArrayPush(ctx, out, item);
            JS_FreeValue(ctx, item);
        }
        JS_FreeValue(ctx, cn);
        return out;
    }
    JS_FreeValue(ctx, cn);
    const ch = JS_GetPropertyStr(ctx, node, "_children");
    if (JS_IsArray(ch)) {
        const len = fsGetArrayLen(ctx, ch);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, ch, i);
            fsArrayPush(ctx, out, item);
            JS_FreeValue(ctx, item);
        }
    }
    JS_FreeValue(ctx, ch);
    return out;
}

// ============================================================================
// DocumentFragment Implementation
// ============================================================================

@c fn qjs_document_fragment_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let proto = jsUndefined();
    if (new_target.tag == JS_TAG_OBJECT) {
        proto = JS_GetPropertyStr(ctx, new_target, "prototype");
    }
    if (proto.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, proto);
        const df_ctor = JS_GetPropertyStr(ctx, global, "DocumentFragment");
        proto = JS_GetPropertyStr(ctx, df_ctor, "prototype");
        JS_FreeValue(ctx, df_ctor);
    }

    const obj = JS_NewObjectClass(ctx, g_df_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, proto);
        return obj;
    }
    if (proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);

    const node_ctor = JS_GetPropertyStr(ctx, global, "Node");
    defer JS_FreeValue(ctx, node_ctor);
    let node_init_ok = false;
    if (JS_IsFunction(ctx, node_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const call_res = unsafe { JS_Call(ctx, node_ctor, obj, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(call_res)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, call_res);
            node_init_ok = true;
        }
    }
    if (!node_init_ok) {
        const et_ctor = JS_GetPropertyStr(ctx, global, "EventTarget");
        if (JS_IsFunction(ctx, et_ctor)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const er = unsafe { JS_Call(ctx, et_ctor, obj, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(er)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, er);
        }
        JS_FreeValue(ctx, et_ctor);
        * = JS_DefinePropertyValueStr(ctx, obj, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }

    * = JS_DefinePropertyValueStr(ctx, obj, "nodeType", jsInt(DOCUMENT_FRAGMENT_NODE), JS_PROP_CONFIGURABLE);
    * = JS_DefinePropertyValueStr(ctx, obj, "nodeName", jsNewString(ctx, "#document-fragment"), JS_PROP_CONFIGURABLE);
    const kids = JS_NewArray(ctx);
    fsSetHiddenProp(ctx, obj, "_children", kids);
    JS_FreeValue(ctx, kids);
    return obj;
}

@c fn qjs_df_get_tag_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

fn fsDetachFromOwnerFragmentAndParent(ctx: *JSContext, child: JSValue, target_parent: JSValue) {
    const owner_frag = JS_GetPropertyStr(ctx, child, "_ownerFragment");
    if (owner_frag.tag == JS_TAG_OBJECT && !fsStrictEq(owner_frag, target_parent)) {
        const rm = JS_GetPropertyStr(ctx, owner_frag, "removeChild");
        if (JS_IsFunction(ctx, rm)) {
            let args: [1]JSValue = [child];
            const r = unsafe { JS_Call(ctx, rm, owner_frag, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) fsClearException(ctx);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, rm);
    }
    JS_FreeValue(ctx, owner_frag);

    const pnode = JS_GetPropertyStr(ctx, child, "parentNode");
    if (pnode.tag == JS_TAG_OBJECT && !fsStrictEq(pnode, target_parent)) {
        const rm = JS_GetPropertyStr(ctx, pnode, "removeChild");
        if (JS_IsFunction(ctx, rm)) {
            let args: [1]JSValue = [child];
            const r = unsafe { JS_Call(ctx, rm, pnode, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) fsClearException(ctx);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, rm);
    }
    JS_FreeValue(ctx, pnode);
}

fn fsIsNodeConnected(ctx: *JSContext, node: JSValue): bool {
    if (node.tag != JS_TAG_OBJECT) return false;
    const v = JS_GetPropertyStr(ctx, node, "isConnected");
    defer JS_FreeValue(ctx, v);
    return jsToBool(ctx, v);
}

fn fsDocsDiffer(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    const da = JS_GetPropertyStr(ctx, a, "ownerDocument");
    defer JS_FreeValue(ctx, da);
    const db = JS_GetPropertyStr(ctx, b, "ownerDocument");
    defer JS_FreeValue(ctx, db);
    return da.tag == JS_TAG_OBJECT && db.tag == JS_TAG_OBJECT && !fsStrictEq(da, db);
}

fn fsNotifyConnectedCeIfNeeded(ctx: *JSContext, child: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const notify_fn = JS_GetPropertyStr(ctx, g, "notifyConnectedCustomElements");
    defer JS_FreeValue(ctx, notify_fn);
    if (JS_IsFunction(ctx, notify_fn)) {
        let args: [1]JSValue = [child];
        const r = unsafe { JS_Call(ctx, notify_fn, g, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) fsClearException(ctx) else JS_FreeValue(ctx, r);
    }
}

fn fsShouldTrackShadowCe(ctx: *JSContext, parent: JSValue, child: JSValue): bool {
    return parent.tag == JS_TAG_OBJECT &&
        child.tag == JS_TAG_OBJECT &&
        fsGetIntProp(ctx, parent, "nodeType", 0) == DOCUMENT_FRAGMENT_NODE &&
        fsGetIntProp(ctx, child, "nodeType", 0) != DOCUMENT_FRAGMENT_NODE &&
        fsIsNodeConnected(ctx, parent);
}

@c fn qjs_df_append_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'appendChild' on 'Node': 1 argument required, but only 0 present.");
    }
    const child = unsafe { argv[0] };
    if (child.tag != JS_TAG_OBJECT) return JS_DupValue(ctx, child);

    const track_ce = fsShouldTrackShadowCe(ctx, this_val, child);
    const was_connected = if (track_ce) fsIsNodeConnected(ctx, child) else false;
    const doc_changed = if (track_ce) fsDocsDiffer(ctx, child, this_val) else false;

    fsDetachFromOwnerFragmentAndParent(ctx, child, this_val);
    fsSetHiddenProp(ctx, child, "_ownerFragment", this_val);
    const res = fsCallProtoMethod1(ctx, "Node", "appendChild", this_val, child);
    if (jsIsException(res)) return res;
    fsSetHiddenProp(ctx, child, "_ownerFragment", this_val);
    if (track_ce && !was_connected && !doc_changed && fsIsNodeConnected(ctx, child)) {
        fsNotifyConnectedCeIfNeeded(ctx, child);
    }
    return res;
}

@c fn qjs_df_insert_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) {
        if (argc <= 0) {
            return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': 2 arguments required, but only 0 present.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': 2 arguments required, but only 1 present.");
    }
    const new_child = unsafe { argv[0] };
    const ref_child = unsafe { argv[1] };
    if (new_child.tag != JS_TAG_OBJECT) return JS_DupValue(ctx, new_child);

    const track_ce = fsShouldTrackShadowCe(ctx, this_val, new_child);
    const was_connected = if (track_ce) fsIsNodeConnected(ctx, new_child) else false;
    const doc_changed = if (track_ce) fsDocsDiffer(ctx, new_child, this_val) else false;

    fsDetachFromOwnerFragmentAndParent(ctx, new_child, this_val);
    fsSetHiddenProp(ctx, new_child, "_ownerFragment", this_val);
    const res = fsCallProtoMethod2(ctx, "Node", "insertBefore", this_val, new_child, ref_child);
    if (jsIsException(res)) return res;
    fsSetHiddenProp(ctx, new_child, "_ownerFragment", this_val);
    if (track_ce && !was_connected && !doc_changed && fsIsNodeConnected(ctx, new_child)) {
        fsNotifyConnectedCeIfNeeded(ctx, new_child);
    }
    return res;
}

fn fsAddPendingSlotToHost(ctx: *JSContext, host: JSValue, slot_el: JSValue) {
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
            fsClearException(ctx);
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
        if (jsIsException(r)) fsClearException(ctx) else JS_FreeValue(ctx, r);
    }
}

fn fsCollectSlotsInSubtreeForHost(ctx: *JSContext, node: JSValue, host: JSValue, depth: u32): bool {
    if (depth > 32 || node.tag != JS_TAG_OBJECT) return false;
    const nt = fsGetIntProp(ctx, node, "nodeType", 0);
    if (nt != ELEMENT_NODE && nt != DOCUMENT_FRAGMENT_NODE) return false;
    let found = false;
    if (nt == ELEMENT_NODE) {
        let tag_v = JS_GetPropertyStr(ctx, node, "localName");
        if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
            JS_FreeValue(ctx, tag_v);
            tag_v = JS_GetPropertyStr(ctx, node, "tagName");
        }
        const alloc = std.heap.c_allocator;
        if (raw_tag := fsValToAllocSlice(ctx, tag_v, alloc)) {
            if (ltag := fsAsciiLowerAlloc(alloc, raw_tag)) {
                if (std.mem.eql(u8, ltag, "slot")) {
                    fsAddPendingSlotToHost(ctx, host, node);
                    found = true;
                }
                unsafe { alloc.free(ltag); }
            }
            unsafe { alloc.free(raw_tag); }
        }
        JS_FreeValue(ctx, tag_v);
    }
    const kids = JS_GetPropertyStr(ctx, node, "childNodes");
    defer JS_FreeValue(ctx, kids);
    if (kids.tag == JS_TAG_OBJECT) {
        const len = fsGetArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            if (fsCollectSlotsInSubtreeForHost(ctx, k, host, depth + 1)) found = true;
            JS_FreeValue(ctx, k);
        }
    }
    return found;
}

fn fsStampNullCerIfUnset(ctx: *JSContext, node: JSValue, depth: u32) {
    if (node.tag != JS_TAG_OBJECT || depth > 64) return;
    const nt = fsGetIntProp(ctx, node, "nodeType", 0);
    if (nt == ELEMENT_NODE || nt == DOCUMENT_FRAGMENT_NODE) {
        const has_v = JS_GetPropertyStr(ctx, node, "_hasCustomElementRegistry");
        const already = if (jsIsException(has_v)) blk: {
            fsClearException(ctx);
            break :blk false;
        } else jsToBool(ctx, has_v);
        if (!jsIsException(has_v)) JS_FreeValue(ctx, has_v);
        if (!already) {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, node, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                * = JS_DefinePropertyValueStr(ctx, node, "_customElementRegistry", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        }
    }
    if (nt == ELEMENT_NODE) {
        const tpl_c = JS_GetPropertyStr(ctx, node, "content");
        if (tpl_c.tag == JS_TAG_OBJECT && fsGetIntProp(ctx, tpl_c, "nodeType", 0) == DOCUMENT_FRAGMENT_NODE) {
            fsStampNullCerIfUnset(ctx, tpl_c, depth + 1);
        }
        JS_FreeValue(ctx, tpl_c);
        const sr = JS_GetPropertyStr(ctx, node, "_shadowRoot");
        if (sr.tag == JS_TAG_OBJECT) {
            fsStampNullCerIfUnset(ctx, sr, depth + 1);
        }
        JS_FreeValue(ctx, sr);
    }
    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (kids.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "_children");
    }
    if (kids.tag == JS_TAG_OBJECT) {
        const len = fsGetArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            fsStampNullCerIfUnset(ctx, k, depth + 1);
            JS_FreeValue(ctx, k);
        }
    }
    JS_FreeValue(ctx, kids);
}

fn fsNotifyDisconnectedCustomElements(ctx: *JSContext, node: JSValue, depth: u32) {
    if (node.tag != JS_TAG_OBJECT || depth > 64) return;
    const nt = fsGetIntProp(ctx, node, "nodeType", 0);
    if (nt == DOCUMENT_FRAGMENT_NODE) {
        let kids = JS_GetPropertyStr(ctx, node, "childNodes");
        if (kids.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, kids);
            kids = JS_GetPropertyStr(ctx, node, "_children");
        }
        if (kids.tag == JS_TAG_OBJECT) {
            const len = fsGetArrayLen(ctx, kids);
            let i: u32 = 0;
            while (i < len) : (i += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, i);
                fsNotifyDisconnectedCustomElements(ctx, k, depth + 1);
                JS_FreeValue(ctx, k);
            }
        }
        JS_FreeValue(ctx, kids);
        return;
    }
    if (nt != ELEMENT_NODE) return;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    let dc = JS_GetPropertyStr(ctx, node, "disconnectedCallback");
    if (!JS_IsFunction(ctx, dc)) {
        JS_FreeValue(ctx, dc);
        dc = jsUndefined();
        const get_cb = JS_GetPropertyStr(ctx, g, "__capsurf_getCustomElementCallback");
        if (JS_IsFunction(ctx, get_cb)) {
            const name_s = jsNewString(ctx, "disconnectedCallback");
            let cargs: [2]JSValue = [node, name_s];
            const fb = unsafe { JS_Call(ctx, get_cb, g, 2, @ptrCast(&cargs[0])) };
            JS_FreeValue(ctx, name_s);
            if (jsIsException(fb)) {
                fsClearException(ctx);
            } else {
                dc = fb;
            }
        }
        JS_FreeValue(ctx, get_cb);
    }
    if (JS_IsFunction(ctx, dc)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const dr = unsafe { JS_Call(ctx, dc, node, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(dr)) {
            const exc = JS_GetException(ctx);
            const cons = JS_GetPropertyStr(ctx, g, "console");
            const cw = JS_GetPropertyStr(ctx, cons, "warn");
            if (JS_IsFunction(ctx, cw)) {
                let wargs: [1]JSValue = [exc];
                const wr = unsafe { JS_Call(ctx, cw, cons, 1, @ptrCast(&wargs[0])) };
                if (jsIsException(wr)) fsClearException(ctx) else JS_FreeValue(ctx, wr);
            }
            JS_FreeValue(ctx, cw);
            JS_FreeValue(ctx, cons);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, dr);
        }
    }
    JS_FreeValue(ctx, dc);

    const sr = JS_GetPropertyStr(ctx, node, "_shadowRoot");
    if (sr.tag == JS_TAG_OBJECT) {
        fsNotifyDisconnectedCustomElements(ctx, sr, depth + 1);
    }
    JS_FreeValue(ctx, sr);

    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (kids.tag != JS_TAG_OBJECT || fsGetArrayLen(ctx, kids) == 0) {
        const alt = JS_GetPropertyStr(ctx, node, "_children");
        if (alt.tag == JS_TAG_OBJECT && fsGetArrayLen(ctx, alt) > 0) {
            JS_FreeValue(ctx, kids);
            kids = alt;
        } else {
            JS_FreeValue(ctx, alt);
        }
    }
    if (kids.tag == JS_TAG_OBJECT) {
        const len = fsGetArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            fsNotifyDisconnectedCustomElements(ctx, k, depth + 1);
            JS_FreeValue(ctx, k);
        }
    }
    JS_FreeValue(ctx, kids);
}

fn fsStampAndUpgradeParsedSubtree(
    ctx: *JSContext,
    node: JSValue,
    has_cer: bool,
    cer_val: JSValue,
    doc_reg: JSValue,
    get_def: JSValue,
    up_ce: JSValue,
    depth: u32,
) {
    if (node.tag != JS_TAG_OBJECT || depth > 64) return;
    if (fsGetIntProp(ctx, node, "nodeType", 0) != ELEMENT_NODE) return;

    if (has_cer) {
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, node, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, node, "_customElementRegistry", JS_DupValue(ctx, cer_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    }

    const alloc = std.heap.c_allocator;
    let is_template = false;
    let tag_v = JS_GetPropertyStr(ctx, node, "localName");
    if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
        JS_FreeValue(ctx, tag_v);
        tag_v = JS_GetPropertyStr(ctx, node, "tagName");
    }
    let ln_owned: []u8 = "";
    let ln_has_owned = false;
    if (raw := fsValToAllocSlice(ctx, tag_v, alloc)) {
        if (lower := fsAsciiLowerAlloc(alloc, raw)) {
            ln_owned = lower;
            ln_has_owned = true;
            is_template = std.mem.eql(u8, lower, "template");
        }
        unsafe { alloc.free(raw); }
    }
    JS_FreeValue(ctx, tag_v);
    defer if (ln_has_owned) unsafe { alloc.free(ln_owned); }

    const effective_reg = if (has_cer) cer_val else doc_reg;
    if (ln_has_owned && ln_owned.len > 0 && effective_reg.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, get_def) && JS_IsFunction(ctx, up_ce)) {
        if (std.mem.indexOfScalar(u8, ln_owned, '-') != null) {
            const ln_js = jsNewString(ctx, ln_owned);
            let gd_args: [2]JSValue = [ln_js, effective_reg];
            const def = unsafe { JS_Call(ctx, get_def, jsUndefined(), 2, @ptrCast(&gd_args[0])) };
            JS_FreeValue(ctx, ln_js);
            if (jsIsException(def)) {
                fsClearException(ctx);
            } else if (def.tag == JS_TAG_OBJECT) {
                const ext_v = JS_GetPropertyStr(ctx, def, "extendsTag");
                const has_ext = jsToBool(ctx, ext_v);
                JS_FreeValue(ctx, ext_v);
                if (!has_ext) {
                    const ce_ctor = JS_GetPropertyStr(ctx, def, "constructor");
                    if (JS_IsFunction(ctx, ce_ctor)) {
                        const ce_proto = JS_GetPropertyStr(ctx, ce_ctor, "prototype");
                        let is_inst = false;
                        if (ce_proto.tag == JS_TAG_OBJECT) {
                            let cur = JS_GetPrototype(ctx, node);
                            let steps: u32 = 0;
                            while (cur.tag == JS_TAG_OBJECT && steps < 32) : (steps += 1) {
                                if (fsStrictEq(cur, ce_proto)) {
                                    is_inst = true;
                                    break;
                                }
                                const next = JS_GetPrototype(ctx, cur);
                                JS_FreeValue(ctx, cur);
                                cur = next;
                            }
                            if (jsIsException(cur)) fsClearException(ctx) else JS_FreeValue(ctx, cur);
                        }
                        JS_FreeValue(ctx, ce_proto);
                        if (!is_inst) {
                            const opts = JS_NewObject(ctx);
                            unsafe {
                                * = JS_SetPropertyStr(ctx, opts, "tagName", JS_GetPropertyStr(ctx, def, "name"));
                                * = JS_SetPropertyStr(ctx, opts, "fireConnectedCallback", jsBool(false));
                            }
                            let uc_args: [3]JSValue = [node, ce_ctor, opts];
                            const ur = unsafe { JS_Call(ctx, up_ce, jsUndefined(), 3, @ptrCast(&uc_args[0])) };
                            if (jsIsException(ur)) fsClearException(ctx) else JS_FreeValue(ctx, ur);
                            JS_FreeValue(ctx, opts);
                        }
                    }
                    JS_FreeValue(ctx, ce_ctor);
                }
            }
            JS_FreeValue(ctx, def);
        }
    }

    if (is_template) {
        const tpl_c = JS_GetPropertyStr(ctx, node, "content");
        if (tpl_c.tag == JS_TAG_OBJECT) {
            fsStampNullCerIfUnset(ctx, tpl_c, depth + 1);
        }
        JS_FreeValue(ctx, tpl_c);
        return;
    }

    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (kids.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "_children");
    }
    if (kids.tag == JS_TAG_OBJECT) {
        const len = fsGetArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            fsStampAndUpgradeParsedSubtree(ctx, k, has_cer, cer_val, doc_reg, get_def, up_ce, depth + 1);
            JS_FreeValue(ctx, k);
        }
    }
    JS_FreeValue(ctx, kids);
}

@c fn qjs_df_remove_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeChild' on 'Node': 1 argument required, but only 0 present.");
    }
    const child = unsafe { argv[0] };
    if (child.tag != JS_TAG_OBJECT) return JS_DupValue(ctx, child);

    const ic_v = JS_GetPropertyStr(ctx, this_val, "isConnected");
    const was_connected = jsToBool(ctx, ic_v);
    JS_FreeValue(ctx, ic_v);

    const kids = fsEnsureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);
    const idx = if (JS_IsArray(kids)) fsArrayIndexOf(ctx, kids, child) else -1;

    const owner_frag = JS_GetPropertyStr(ctx, child, "_ownerFragment");
    const pnode = JS_GetPropertyStr(ctx, child, "parentNode");
    const is_owned = fsStrictEq(owner_frag, this_val) || fsStrictEq(pnode, this_val);
    JS_FreeValue(ctx, owner_frag);
    JS_FreeValue(ctx, pnode);

    if (idx == -1 && !is_owned) {
        return webidlThrowDOMException(ctx, "NotFoundError: Node was not found", "NotFoundError");
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let prev_sib = jsNull();
    let next_sib = jsNull();
    if (idx >= 0) {
        const range_cb = JS_GetPropertyStr(ctx, global, "__capsurf_rangeOnNodeRemoved");
        if (JS_IsFunction(ctx, range_cb)) {
            let rargs: [3]JSValue = [this_val, child, jsInt(idx)];
            const rr = unsafe { JS_Call(ctx, range_cb, jsUndefined(), 3, @ptrCast(&rargs[0])) };
            if (jsIsException(rr)) fsClearException(ctx);
            JS_FreeValue(ctx, rr);
        }
        JS_FreeValue(ctx, range_cb);

        const klen = fsGetArrayLen(ctx, kids);
        if (idx > 0) prev_sib = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(idx - 1)));
        if (@as(u32, @intCast(idx)) + 1 < klen) next_sib = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(idx)) + 1);
        fsArraySpliceOne(ctx, kids, @intCast(idx));
    }
    defer JS_FreeValue(ctx, prev_sib);
    defer JS_FreeValue(ctx, next_sib);

    const cur_owner = JS_GetPropertyStr(ctx, child, "_ownerFragment");
    if (fsStrictEq(cur_owner, this_val)) {
        * = JS_SetPropertyStr(ctx, child, "_ownerFragment", jsNull());
    }
    JS_FreeValue(ctx, cur_owner);
    * = JS_DefinePropertyValueStr(ctx, child, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);

    if (was_connected && fsGetIntProp(ctx, child, "nodeType", 0) == ELEMENT_NODE) {
        let tag_v = JS_GetPropertyStr(ctx, child, "localName");
        if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
            JS_FreeValue(ctx, tag_v);
            tag_v = JS_GetPropertyStr(ctx, child, "tagName");
        }
        defer JS_FreeValue(ctx, tag_v);
        const alloc = std.heap.c_allocator;
        if (raw_tag := fsValToAllocSlice(ctx, tag_v, alloc)) {
            defer unsafe { alloc.free(raw_tag); }
            if (ltag := fsAsciiLowerAlloc(alloc, raw_tag)) {
                defer unsafe { alloc.free(ltag); }
                if (std.mem.eql(u8, ltag, "iframe") || std.mem.eql(u8, ltag, "frame")) {
                    const cb = JS_GetPropertyStr(ctx, global, "__capsurf_on_iframe_disconnected");
                    if (JS_IsFunction(ctx, cb)) {
                        let args: [1]JSValue = [child];
                        const r = unsafe { JS_Call(ctx, cb, global, 1, @ptrCast(&args[0])) };
                        JS_FreeValue(ctx, r);
                    }
                    JS_FreeValue(ctx, cb);
                }
            }
        }
    }

    * = JS_SetPropertyStr(ctx, child, "_capsurf_disconnected", jsBool(true));

    const mark_fn = JS_GetPropertyStr(ctx, global, "markDetachedIframeContentWindow");
    if (JS_IsFunction(ctx, mark_fn)) {
        let args: [1]JSValue = [child];
        const r = unsafe { JS_Call(ctx, mark_fn, global, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) fsClearException(ctx);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, mark_fn);

    const mirror = JS_GetPropertyStr(ctx, child, "_capsurfLinkMirror");
    if (mirror.tag == JS_TAG_OBJECT && !fsStrictEq(mirror, child)) {
        const m_parent = JS_GetPropertyStr(ctx, mirror, "parentNode");
        if (m_parent.tag == JS_TAG_OBJECT) {
            * = JS_SetPropertyStr(ctx, child, "_capsurfLinkMirror", jsNull());
            const r = fsCallMethod1(ctx, m_parent, "removeChild", mirror);
            if (jsIsException(r)) fsClearException(ctx);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, m_parent);
    }
    JS_FreeValue(ctx, mirror);

    const nid_v = JS_GetPropertyStr(ctx, this_val, "_nid");
    defer JS_FreeValue(ctx, nid_v);
    let nid: i32 = 0;
    if ((nid_v.tag == JS_TAG_INT || nid_v.tag == JS_TAG_FLOAT64) && JS_ToInt32(ctx, &nid, nid_v) == 0 && nid > 0) {
        const rm_native = JS_GetPropertyStr(ctx, global, "__capsurf_node_remove_child");
        if (JS_IsFunction(ctx, rm_native)) {
            let args: [2]JSValue = [nid_v, child];
            const r = unsafe { JS_Call(ctx, rm_native, global, 2, @ptrCast(&args[0])) };
            if (jsIsException(r)) fsClearException(ctx);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, rm_native);
    }

    if (idx >= 0) {
        const notify_fn = JS_GetPropertyStr(ctx, global, "__capsurf_notifyMutation");
        const mr_factory = JS_GetPropertyStr(ctx, global, "__capsurf_createMutationRecord");
        const mr_set = JS_GetPropertyStr(ctx, global, "__capsurf_mrSetField");
        if (JS_IsFunction(ctx, notify_fn) && JS_IsFunction(ctx, mr_factory)) {
            const type_s = jsNewString(ctx, "childList");
            let c_args: [2]JSValue = [type_s, this_val];
            const rec = unsafe { JS_Call(ctx, mr_factory, global, 2, @ptrCast(&c_args[0])) };
            JS_FreeValue(ctx, type_s);
            if (jsIsException(rec)) {
                fsClearException(ctx);
            } else if (rec.tag == JS_TAG_OBJECT) {
                const rem_arr = JS_NewArray(ctx);
                fsArrayPush(ctx, rem_arr, child);
                if (JS_IsFunction(ctx, mr_set)) {
                    const k_rn = jsNewString(ctx, "removedNodes");
                    let a1: [3]JSValue = [rec, k_rn, rem_arr];
                    const r1 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a1[0])) };
                    JS_FreeValue(ctx, k_rn);
                    if (jsIsException(r1)) fsClearException(ctx) else JS_FreeValue(ctx, r1);
                    const k_ps = jsNewString(ctx, "previousSibling");
                    let a2: [3]JSValue = [rec, k_ps, prev_sib];
                    const r2 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a2[0])) };
                    JS_FreeValue(ctx, k_ps);
                    if (jsIsException(r2)) fsClearException(ctx) else JS_FreeValue(ctx, r2);
                    const k_ns = jsNewString(ctx, "nextSibling");
                    let a3: [3]JSValue = [rec, k_ns, next_sib];
                    const r3 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a3[0])) };
                    JS_FreeValue(ctx, k_ns);
                    if (jsIsException(r3)) fsClearException(ctx) else JS_FreeValue(ctx, r3);
                }
                JS_FreeValue(ctx, rem_arr);
                let n_args: [1]JSValue = [rec];
                const nr = unsafe { JS_Call(ctx, notify_fn, global, 1, @ptrCast(&n_args[0])) };
                if (jsIsException(nr)) fsClearException(ctx);
                JS_FreeValue(ctx, nr);
            }
            JS_FreeValue(ctx, rec);
        }
        JS_FreeValue(ctx, notify_fn);
        JS_FreeValue(ctx, mr_set);
        JS_FreeValue(ctx, mr_factory);
    }

    const sr_host = JS_GetPropertyStr(ctx, this_val, "host");
    defer JS_FreeValue(ctx, sr_host);
    if (sr_host.tag == JS_TAG_OBJECT) {
        if (fsCollectSlotsInSubtreeForHost(ctx, child, sr_host, 0)) {
            const sched_fn = JS_GetPropertyStr(ctx, global, "__capsurf_scheduleSlotChange");
            if (JS_IsFunction(ctx, sched_fn)) {
                let sargs: [1]JSValue = [sr_host];
                const sr_res = unsafe { JS_Call(ctx, sched_fn, global, 1, @ptrCast(&sargs[0])) };
                if (jsIsException(sr_res)) fsClearException(ctx) else JS_FreeValue(ctx, sr_res);
            }
            JS_FreeValue(ctx, sched_fn);
        }
    }

    const sr_has_cer_rm_v = JS_GetPropertyStr(ctx, this_val, "_hasCustomElementRegistry");
    const sr_has_cer_rm = if (jsIsException(sr_has_cer_rm_v)) blk: {
        fsClearException(ctx);
        break :blk false;
    } else jsToBool(ctx, sr_has_cer_rm_v);
    if (!jsIsException(sr_has_cer_rm_v)) JS_FreeValue(ctx, sr_has_cer_rm_v);
    if (sr_has_cer_rm) {
        const sr_cer_rm = JS_GetPropertyStr(ctx, this_val, "_customElementRegistry");
        const sr_is_null_cer = jsIsNull(sr_cer_rm) || jsIsUndefined(sr_cer_rm);
        JS_FreeValue(ctx, sr_cer_rm);
        if (sr_is_null_cer) {
            fsStampNullCerIfUnset(ctx, child, 0);
        }
    }

    if (was_connected) {
        fsNotifyDisconnectedCustomElements(ctx, child, 0);
    }

    return JS_DupValue(ctx, child);
}

@c fn qjs_df_replace_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) {
        if (argc <= 0) {
            return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': 2 arguments required, but only 0 present.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': 2 arguments required, but only 1 present.");
    }
    const new_child = unsafe { argv[0] };
    const old_child = unsafe { argv[1] };
    if (new_child.tag != JS_TAG_OBJECT) return JS_DupValue(ctx, new_child);
    if (old_child.tag != JS_TAG_OBJECT) return JS_DupValue(ctx, old_child);

    const track_ce = fsShouldTrackShadowCe(ctx, this_val, new_child);
    const was_connected = if (track_ce) fsIsNodeConnected(ctx, new_child) else false;
    const doc_changed = if (track_ce) fsDocsDiffer(ctx, new_child, this_val) else false;

    fsDetachFromOwnerFragmentAndParent(ctx, new_child, jsUndefined());
    fsSetHiddenProp(ctx, new_child, "_ownerFragment", this_val);
    const res = fsCallProtoMethod2(ctx, "Node", "replaceChild", this_val, new_child, old_child);
    if (jsIsException(res)) return res;
    fsSetHiddenProp(ctx, new_child, "_ownerFragment", this_val);
    if (track_ce && !was_connected && !doc_changed && fsIsNodeConnected(ctx, new_child)) {
        fsNotifyConnectedCeIfNeeded(ctx, new_child);
    }
    return res;
}

@c fn qjs_df_get_child_nodes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!fsRequireDocumentFragmentBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const cached = JS_GetPropertyStr(ctx, this_val, "_childNodesCache");
    if (cached.tag == JS_TAG_OBJECT) return cached;
    JS_FreeValue(ctx, cached);

    const kids = fsEnsureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const make_nl = JS_GetPropertyStr(ctx, global, "__capsurf_makeLiveNodeList");
    defer JS_FreeValue(ctx, make_nl);
    if (JS_IsFunction(ctx, make_nl)) {
        let args: [1]JSValue = [kids];
        const nl = unsafe { JS_Call(ctx, make_nl, global, 1, @ptrCast(&args[0])) };
        if (nl.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, this_val, "_childNodesCache", JS_DupValue(ctx, nl), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
        }
        return nl;
    }
    return JS_DupValue(ctx, kids);
}

@c fn qjs_df_get_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!fsRequireDocumentFragmentBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const list = JS_NewArray(ctx);
    const kids = fsEnsureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);
    if (JS_IsArray(kids)) {
        const len = fsGetArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            if (fsGetIntProp(ctx, k, "nodeType", 0) == ELEMENT_NODE) {
                fsArrayPush(ctx, list, k);
            }
            JS_FreeValue(ctx, k);
        }
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const make_hc = JS_GetPropertyStr(ctx, global, "__capsurf_makeHtmlCollection");
    defer JS_FreeValue(ctx, make_hc);
    if (JS_IsFunction(ctx, make_hc)) {
        let args: [1]JSValue = [list];
        const res = unsafe { JS_Call(ctx, make_hc, global, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, list);
        return res;
    }
    return list;
}

@c fn qjs_df_get_first_element_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!fsRequireDocumentFragmentBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const kids = fsEnsureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);
    if (JS_IsArray(kids)) {
        const len = fsGetArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            if (fsGetIntProp(ctx, k, "nodeType", 0) == ELEMENT_NODE) return k;
            JS_FreeValue(ctx, k);
        }
    }
    return jsNull();
}

@c fn qjs_df_get_last_element_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!fsRequireDocumentFragmentBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const kids = fsEnsureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);
    if (JS_IsArray(kids)) {
        const len = fsGetArrayLen(ctx, kids);
        let i: u32 = len;
        while (i > 0) {
            i -= 1;
            const k = JS_GetPropertyUint32(ctx, kids, i);
            if (fsGetIntProp(ctx, k, "nodeType", 0) == ELEMENT_NODE) return k;
            JS_FreeValue(ctx, k);
        }
    }
    return jsNull();
}

@c fn qjs_df_get_child_element_count(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!fsRequireDocumentFragmentBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    let count: i32 = 0;
    const kids = fsEnsureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);
    if (JS_IsArray(kids)) {
        const len = fsGetArrayLen(ctx, kids);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, i);
            if (fsGetIntProp(ctx, k, "nodeType", 0) == ELEMENT_NODE) count += 1;
            JS_FreeValue(ctx, k);
        }
    }
    return jsInt(count);
}

// ============================================================================
// ParentNode Helpers & Methods (append, prepend, replaceChildren, querySelector*)
// ============================================================================

fn validateDocumentChildren(ctx: *JSContext, converted: JSValue): bool {
    let elem_count: i32 = 0;
    let doctype_count: i32 = 0;
    const len = fsGetArrayLen(ctx, converted);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, converted, i);
        defer JS_FreeValue(ctx, c);
        if (c.tag != JS_TAG_OBJECT) continue;
        const nt = fsGetIntProp(ctx, c, "nodeType", 0);
        if (nt == DOCUMENT_FRAGMENT_NODE) {
            const kids = fsGetKidsArrayCopy(ctx, c);
            defer JS_FreeValue(ctx, kids);
            const klen = fsGetArrayLen(ctx, kids);
            let j: u32 = 0;
            while (j < klen) : (j += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, j);
                defer JS_FreeValue(ctx, k);
                const knt = fsGetIntProp(ctx, k, "nodeType", 0);
                if (knt == TEXT_NODE) {
                    * = webidlThrowDOMException(ctx, "Nodes of type '#text' may not be inserted inside nodes of type '#document'.", "HierarchyRequestError");
                    return false;
                }
                if (knt == ELEMENT_NODE) {
                    elem_count += 1;
                    if (elem_count > 1) {
                        * = webidlThrowDOMException(ctx, "Only one element on document allowed.", "HierarchyRequestError");
                        return false;
                    }
                } else if (knt == DOCUMENT_TYPE_NODE) {
                    doctype_count += 1;
                    if (doctype_count > 1 || elem_count > 0) {
                        * = webidlThrowDOMException(ctx, "Invalid doctype position.", "HierarchyRequestError");
                        return false;
                    }
                }
            }
        } else if (nt == TEXT_NODE) {
            * = webidlThrowDOMException(ctx, "Nodes of type '#text' may not be inserted inside nodes of type '#document'.", "HierarchyRequestError");
            return false;
        } else if (nt == ELEMENT_NODE) {
            elem_count += 1;
            if (elem_count > 1) {
                * = webidlThrowDOMException(ctx, "Only one element on document allowed.", "HierarchyRequestError");
                return false;
            }
        } else if (nt == DOCUMENT_TYPE_NODE) {
            doctype_count += 1;
            if (doctype_count > 1 || elem_count > 0) {
                * = webidlThrowDOMException(ctx, "Invalid doctype position.", "HierarchyRequestError");
                return false;
            }
        } else if (nt != PROCESSING_INSTRUCTION_NODE && nt != COMMENT_NODE) {
            * = webidlThrowDOMException(ctx, "Nodes of this type may not be inserted inside nodes of type '#document'.", "HierarchyRequestError");
            return false;
        }
    }
    return true;
}

fn replaceChildrenClearDocSlot(ctx: *JSContext, parent: JSValue, child: JSValue) {
    const nt = fsGetIntProp(ctx, child, "nodeType", 0);
    if (nt == ELEMENT_NODE) {
        if (fsHasProp(ctx, parent, "_documentElement")) {
            * = JS_SetPropertyStr(ctx, parent, "_documentElement", jsNull());
        }
    } else if (nt == DOCUMENT_TYPE_NODE) {
        if (fsHasProp(ctx, parent, "_doctype")) {
            * = JS_SetPropertyStr(ctx, parent, "_doctype", jsNull());
        }
        if (fsHasProp(ctx, parent, "_doctypeInfo")) {
            * = JS_SetPropertyStr(ctx, parent, "_doctypeInfo", jsNull());
        }
    }
}

fn replaceChildrenRun(ctx: *JSContext, parent: JSValue, converted: JSValue): JSValue {
    const is_doc = fsGetIntProp(ctx, parent, "nodeType", 0) == DOCUMENT_NODE;
    let guard: i32 = 0;
    while (guard < 10000) : (guard += 1) {
        const fc = JS_GetPropertyStr(ctx, parent, "firstChild");
        if (fc.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, fc);
            break;
        }
        const rm_res = fsCallMethod1(ctx, parent, "removeChild", fc);
        if (jsIsException(rm_res)) {
            JS_FreeValue(ctx, fc);
            return rm_res;
        }
        JS_FreeValue(ctx, rm_res);

        if (is_doc) {
            replaceChildrenClearDocSlot(ctx, parent, fc);
        }

        const fc2 = JS_GetPropertyStr(ctx, parent, "firstChild");
        const stuck = fsStrictEq(fc2, fc);
        JS_FreeValue(ctx, fc2);
        if (stuck) {
            const p_kids = JS_GetPropertyStr(ctx, parent, "_children");
            if (JS_IsArray(p_kids)) {
                const idx = fsArrayIndexOf(ctx, p_kids, fc);
                if (idx >= 0) {
                    fsArraySpliceOne(ctx, p_kids, @intCast(idx));
                } else {
                    * = JS_SetPropertyStr(ctx, p_kids, "length", jsInt(0));
                }
            }
            JS_FreeValue(ctx, p_kids);
            if (is_doc) {
                replaceChildrenClearDocSlot(ctx, parent, fc);
            }
            const fc3 = JS_GetPropertyStr(ctx, parent, "firstChild");
            const still_stuck = fsStrictEq(fc3, fc);
            JS_FreeValue(ctx, fc3);
            JS_FreeValue(ctx, fc);
            if (still_stuck) break;
        } else {
            JS_FreeValue(ctx, fc);
        }
    }

    if (is_doc) {
        const p_kids = JS_GetPropertyStr(ctx, parent, "_children");
        if (JS_IsArray(p_kids)) {
            * = JS_SetPropertyStr(ctx, p_kids, "length", jsInt(0));
        }
        JS_FreeValue(ctx, p_kids);
        if (fsHasProp(ctx, parent, "_documentElement")) {
            * = JS_SetPropertyStr(ctx, parent, "_documentElement", jsNull());
        }
        if (fsHasProp(ctx, parent, "_doctype")) {
            * = JS_SetPropertyStr(ctx, parent, "_doctype", jsNull());
        }
        if (fsHasProp(ctx, parent, "_doctypeInfo")) {
            * = JS_SetPropertyStr(ctx, parent, "_doctypeInfo", jsNull());
        }
    }

    const clen = fsGetArrayLen(ctx, converted);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, converted, i);
        const app_res = fsCallMethod1(ctx, parent, "appendChild", item);
        JS_FreeValue(ctx, item);
        if (jsIsException(app_res)) return app_res;
        JS_FreeValue(ctx, app_res);
    }
    return jsUndefined();
}

@c fn qjs_replace_children_run_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const parent = unsafe { func_data[0] };
    const converted = unsafe { func_data[1] };
    return replaceChildrenRun(ctx, parent, converted);
}

fn replaceChildrenImpl(ctx: *JSContext, parent: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const converted = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, converted);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const g_doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, g_doc);

    let i: i32 = 0;
    while (i < argc) : (i += 1) {
        const n = unsafe { argv[i] };
        if (fsIsNode(ctx, n)) {
            const n_raw_nt = fsGetIntProp(ctx, n, "nodeType", 0);
            if (n_raw_nt == DOCUMENT_FRAGMENT_NODE) {
                let fanc = JS_DupValue(ctx, parent);
                let fguard: i32 = 0;
                while (fanc.tag == JS_TAG_OBJECT && fguard < 100000) : (fguard += 1) {
                    if (fsStrictEq(fanc, n)) {
                        JS_FreeValue(ctx, fanc);
                        return webidlThrowDOMException(ctx, "The new child element contains the parent.", "HierarchyRequestError");
                    }
                    let next_fanc = JS_GetPropertyStr(ctx, fanc, "parentNode");
                    if (next_fanc.tag != JS_TAG_OBJECT) {
                        JS_FreeValue(ctx, next_fanc);
                        next_fanc = JS_GetPropertyStr(ctx, fanc, "host");
                    }
                    JS_FreeValue(ctx, fanc);
                    fanc = next_fanc;
                }
                JS_FreeValue(ctx, fanc);
                const fkids = fsGetKidsArrayCopy(ctx, n);
                const flen = fsGetArrayLen(ctx, fkids);
                let j: u32 = 0;
                while (j < flen) : (j += 1) {
                    const fk = JS_GetPropertyUint32(ctx, fkids, j);
                    fsArrayPush(ctx, converted, fk);
                    JS_FreeValue(ctx, fk);
                }
                JS_FreeValue(ctx, fkids);
            } else {
                fsArrayPush(ctx, converted, n);
            }
        } else {
            const tn = fsCreateTextNode(ctx, g_doc, n);
            if (jsIsException(tn)) return tn;
            fsArrayPush(ctx, converted, tn);
            JS_FreeValue(ctx, tn);
        }
    }

    const parent_nt = fsGetIntProp(ctx, parent, "nodeType", 0);
    if (parent_nt == DOCUMENT_NODE) {
        if (!validateDocumentChildren(ctx, converted)) return jsException();
    }

    const clen = fsGetArrayLen(ctx, converted);
    let ci: u32 = 0;
    while (ci < clen) : (ci += 1) {
        const n = JS_GetPropertyUint32(ctx, converted, ci);
        defer JS_FreeValue(ctx, n);
        const n_nt = fsGetIntProp(ctx, n, "nodeType", 0);
        if (n_nt != ELEMENT_NODE && n_nt != TEXT_NODE && n_nt != 4 &&
            n_nt != PROCESSING_INSTRUCTION_NODE && n_nt != COMMENT_NODE &&
            n_nt != DOCUMENT_TYPE_NODE && n_nt != DOCUMENT_FRAGMENT_NODE)
        {
            return webidlThrowDOMException(ctx, "Nodes of this type cannot be inserted.", "HierarchyRequestError");
        }
        if (n_nt == DOCUMENT_TYPE_NODE && parent_nt != DOCUMENT_NODE) {
            return webidlThrowDOMException(ctx, "DocumentType may not be inserted inside an Element or DocumentFragment.", "HierarchyRequestError");
        }
        if (n_nt == DOCUMENT_NODE) {
            return webidlThrowDOMException(ctx, "Document may not be inserted.", "HierarchyRequestError");
        }
        let anc = JS_DupValue(ctx, parent);
        let aguard: i32 = 0;
        while (anc.tag == JS_TAG_OBJECT && aguard < 100000) : (aguard += 1) {
            if (fsStrictEq(anc, n)) {
                JS_FreeValue(ctx, anc);
                return webidlThrowDOMException(ctx, "The new child element contains the parent.", "HierarchyRequestError");
            }
            let next_anc = JS_GetPropertyStr(ctx, anc, "parentNode");
            if (next_anc.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, next_anc);
                next_anc = JS_GetPropertyStr(ctx, anc, "host");
            }
            JS_FreeValue(ctx, anc);
            anc = next_anc;
        }
        JS_FreeValue(ctx, anc);
    }

    const remaining = fsGetKidsArrayCopy(ctx, parent);
    defer JS_FreeValue(ctx, remaining);

    const suppress_fn = JS_GetPropertyStr(ctx, global, "__capsurf_suppressChildListMutations");
    let run_res = jsUndefined();
    if (JS_IsFunction(ctx, suppress_fn)) {
        let data: [2]JSValue = [parent, converted];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_replace_children_run_cb, "run", 0, 0, 2, @ptrCast(&data[0])) };
        let args: [2]JSValue = [parent, cb];
        run_res = unsafe { JS_Call(ctx, suppress_fn, global, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, cb);
    } else {
        run_res = replaceChildrenRun(ctx, parent, converted);
    }
    JS_FreeValue(ctx, suppress_fn);
    if (jsIsException(run_res)) return run_res;
    JS_FreeValue(ctx, run_res);

    const added = fsGetKidsArrayCopy(ctx, parent);
    defer JS_FreeValue(ctx, added);
    const added_len = fsGetArrayLen(ctx, added);
    const rem_len = fsGetArrayLen(ctx, remaining);
    if (added_len > 0 || rem_len > 0) {
        const notify_fn = JS_GetPropertyStr(ctx, global, "__capsurf_notifyMutation");
        const mr_factory = JS_GetPropertyStr(ctx, global, "__capsurf_createMutationRecord");
        const mr_set = JS_GetPropertyStr(ctx, global, "__capsurf_mrSetField");
        if (JS_IsFunction(ctx, notify_fn) && JS_IsFunction(ctx, mr_factory)) {
            const type_s = jsNewString(ctx, "childList");
            let c_args: [2]JSValue = [type_s, parent];
            const rec = unsafe { JS_Call(ctx, mr_factory, global, 2, @ptrCast(&c_args[0])) };
            JS_FreeValue(ctx, type_s);
            if (rec.tag == JS_TAG_OBJECT) {
                if (JS_IsFunction(ctx, mr_set)) {
                    const k_rn = jsNewString(ctx, "removedNodes");
                    let a1: [3]JSValue = [rec, k_rn, remaining];
                    const r1 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a1[0])) };
                    JS_FreeValue(ctx, k_rn);
                    if (jsIsException(r1)) fsClearException(ctx) else JS_FreeValue(ctx, r1);
                    const k_an = jsNewString(ctx, "addedNodes");
                    let a2: [3]JSValue = [rec, k_an, added];
                    const r2 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a2[0])) };
                    JS_FreeValue(ctx, k_an);
                    if (jsIsException(r2)) fsClearException(ctx) else JS_FreeValue(ctx, r2);
                }
                let n_args: [1]JSValue = [rec];
                const nr = unsafe { JS_Call(ctx, notify_fn, global, 1, @ptrCast(&n_args[0])) };
                JS_FreeValue(ctx, nr);
            }
            JS_FreeValue(ctx, rec);
        }
        JS_FreeValue(ctx, notify_fn);
        JS_FreeValue(ctx, mr_set);
        JS_FreeValue(ctx, mr_factory);
    }

    return jsUndefined();
}

fn fsValidatePreInsertion(ctx: *JSContext, parent: JSValue, node: JSValue, ref_child: JSValue): bool {
    const parent_nt = fsGetIntProp(ctx, parent, "nodeType", 0);
    if (parent_nt != ELEMENT_NODE && parent_nt != DOCUMENT_NODE && parent_nt != DOCUMENT_FRAGMENT_NODE) {
        * = webidlThrowDOMException(ctx, "This node type does not support this method.", "HierarchyRequestError");
        return false;
    }

    let anc = JS_DupValue(ctx, parent);
    let guard: i32 = 0;
    while (anc.tag == JS_TAG_OBJECT && guard < 100000) : (guard += 1) {
        if (fsStrictEq(anc, node)) {
            JS_FreeValue(ctx, anc);
            * = webidlThrowDOMException(ctx, "The new child element contains the parent.", "HierarchyRequestError");
            return false;
        }
        let next = JS_GetPropertyStr(ctx, anc, "parentNode");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, anc, "host");
        }
        JS_FreeValue(ctx, anc);
        anc = next;
    }
    JS_FreeValue(ctx, anc);

    if (ref_child.tag == JS_TAG_OBJECT) {
        const ref_parent = JS_GetPropertyStr(ctx, ref_child, "parentNode");
        const same_parent = fsStrictEq(ref_parent, parent);
        JS_FreeValue(ctx, ref_parent);
        if (!same_parent) {
            * = webidlThrowDOMException(ctx, "The node before which the new node is to be inserted is not a child of this node.", "NotFoundError");
            return false;
        }
    }

    const node_nt = fsGetIntProp(ctx, node, "nodeType", 0);
    if (node_nt != DOCUMENT_FRAGMENT_NODE && node_nt != DOCUMENT_TYPE_NODE &&
        node_nt != ELEMENT_NODE && node_nt != TEXT_NODE &&
        node_nt != PROCESSING_INSTRUCTION_NODE && node_nt != COMMENT_NODE &&
        node_nt != 4)
    {
        * = webidlThrowDOMException(ctx, "Nodes of this type cannot be inserted.", "HierarchyRequestError");
        return false;
    }

    if (node_nt == TEXT_NODE && parent_nt == DOCUMENT_NODE) {
        * = webidlThrowDOMException(ctx, "Nodes of type '#text' may not be inserted inside nodes of type '#document'.", "HierarchyRequestError");
        return false;
    }
    if (node_nt == DOCUMENT_TYPE_NODE && parent_nt != DOCUMENT_NODE) {
        * = webidlThrowDOMException(ctx, "Nodes of type '#documentType' may not be inserted inside non-document nodes.", "HierarchyRequestError");
        return false;
    }

    if (parent_nt == DOCUMENT_NODE) {
        const pkids = fsGetKidsArrayCopy(ctx, parent);
        defer JS_FreeValue(ctx, pkids);
        const plen = fsGetArrayLen(ctx, pkids);
        let parent_has_elem = false;
        let parent_has_doctype = false;
        let seen_ref = false;
        let doctype_following_child = false;
        let elem_preceding_child = false;
        const has_ref = ref_child.tag == JS_TAG_OBJECT;
        const child_is_doctype = has_ref && fsGetIntProp(ctx, ref_child, "nodeType", 0) == DOCUMENT_TYPE_NODE;

        let pi: u32 = 0;
        while (pi < plen) : (pi += 1) {
            const pk = JS_GetPropertyUint32(ctx, pkids, pi);
            const pk_nt = fsGetIntProp(ctx, pk, "nodeType", 0);
            const is_ref = has_ref && fsStrictEq(pk, ref_child);
            JS_FreeValue(ctx, pk);
            if (is_ref) {
                seen_ref = true;
            }
            if (pk_nt == ELEMENT_NODE) {
                parent_has_elem = true;
                if (has_ref && !seen_ref) elem_preceding_child = true;
            } else if (pk_nt == DOCUMENT_TYPE_NODE) {
                parent_has_doctype = true;
                if (seen_ref && !is_ref) doctype_following_child = true;
            }
        }

        if (node_nt == DOCUMENT_FRAGMENT_NODE) {
            const fkids = fsGetKidsArrayCopy(ctx, node);
            defer JS_FreeValue(ctx, fkids);
            const flen = fsGetArrayLen(ctx, fkids);
            let frag_elem_count: i32 = 0;
            let frag_has_text = false;
            let frag_has_doctype = false;
            let frag_doctype_after_elem = false;
            let fi: u32 = 0;
            while (fi < flen) : (fi += 1) {
                const fk = JS_GetPropertyUint32(ctx, fkids, fi);
                const fk_nt = fsGetIntProp(ctx, fk, "nodeType", 0);
                JS_FreeValue(ctx, fk);
                if (fk_nt == TEXT_NODE) {
                    frag_has_text = true;
                } else if (fk_nt == ELEMENT_NODE) {
                    frag_elem_count += 1;
                } else if (fk_nt == DOCUMENT_TYPE_NODE) {
                    frag_has_doctype = true;
                    if (frag_elem_count > 0) frag_doctype_after_elem = true;
                }
            }
            if (frag_has_text || frag_elem_count > 1 || frag_doctype_after_elem) {
                * = webidlThrowDOMException(ctx, "DocumentFragment cannot be inserted into Document.", "HierarchyRequestError");
                return false;
            }
            if (frag_elem_count == 1 && (parent_has_elem || child_is_doctype || doctype_following_child)) {
                * = webidlThrowDOMException(ctx, "Only one element on document allowed.", "HierarchyRequestError");
                return false;
            }
            if (frag_has_doctype && (parent_has_doctype || (has_ref && elem_preceding_child) || (!has_ref && parent_has_elem))) {
                * = webidlThrowDOMException(ctx, "Invalid doctype position on document.", "HierarchyRequestError");
                return false;
            }
        } else if (node_nt == ELEMENT_NODE) {
            if (parent_has_elem || child_is_doctype || doctype_following_child) {
                * = webidlThrowDOMException(ctx, "Only one element on document allowed.", "HierarchyRequestError");
                return false;
            }
        } else if (node_nt == DOCUMENT_TYPE_NODE) {
            if (parent_has_doctype || (has_ref && elem_preceding_child) || (!has_ref && parent_has_elem)) {
                * = webidlThrowDOMException(ctx, "Invalid doctype position on document.", "HierarchyRequestError");
                return false;
            }
        }
    }
    return true;
}

pub fn parentAppendOnNode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return jsUndefined();
    const doc = fsResolveNodeDoc(ctx, this_val);
    defer JS_FreeValue(ctx, doc);
    const node = convertNodesToFragment(ctx, argc, argv, doc);
    if (jsIsException(node)) return node;
    defer JS_FreeValue(ctx, node);
    if (!fsValidatePreInsertion(ctx, this_val, node, jsNull())) return jsException();
    const res = fsCallMethod1(ctx, this_val, "appendChild", node);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

pub fn parentPrependOnNode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return jsUndefined();
    const doc = fsResolveNodeDoc(ctx, this_val);
    defer JS_FreeValue(ctx, doc);
    const node = convertNodesToFragment(ctx, argc, argv, doc);
    if (jsIsException(node)) return node;
    defer JS_FreeValue(ctx, node);
    const first_child = JS_GetPropertyStr(ctx, this_val, "firstChild");
    defer JS_FreeValue(ctx, first_child);
    if (!fsValidatePreInsertion(ctx, this_val, node, first_child)) return jsException();
    const res = fsCallMethod2(ctx, this_val, "insertBefore", node, first_child);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_parent_append(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fsRequireParentNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return parentAppendOnNode(ctx, this_val, argc, argv);
}

@c fn qjs_parent_prepend(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fsRequireParentNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return parentPrependOnNode(ctx, this_val, argc, argv);
}

@c fn qjs_parent_replace_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fsRequireParentNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return replaceChildrenImpl(ctx, this_val, argc, argv);
}

pub fn replaceChildrenOnParent(ctx: *JSContext, parent: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return replaceChildrenImpl(ctx, parent, argc, argv);
}

fn fsCollectFragmentMatches(
    ctx: *JSContext,
    node: JSValue,
    sel: JSValue,
    out: JSValue,
    first_only: bool,
    visited_any: *bool,
): JSValue {
    const kids = fsGetKidsArrayCopy(ctx, node);
    defer JS_FreeValue(ctx, kids);
    const len = fsGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        if (k.tag == JS_TAG_OBJECT && fsGetIntProp(ctx, k, "nodeType", 0) == ELEMENT_NODE) {
            visited_any.* = true;
            const m = fsCallProtoMethod1(ctx, "Element", "matches", k, sel);
            if (jsIsException(m)) {
                JS_FreeValue(ctx, k);
                return m;
            }
            const matched = jsToBool(ctx, m);
            JS_FreeValue(ctx, m);
            if (matched) {
                if (first_only) return k;
                fsArrayPush(ctx, out, k);
            }
            const sub = fsCollectFragmentMatches(ctx, k, sel, out, first_only, visited_any);
            if (jsIsException(sub)) {
                JS_FreeValue(ctx, k);
                return sub;
            }
            if (first_only && sub.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, k);
                return sub;
            }
            JS_FreeValue(ctx, sub);
        }
        JS_FreeValue(ctx, k);
    }
    return if (first_only) jsNull() else jsUndefined();
}

fn fsValidateSelectorOnEmptyFragment(ctx: *JSContext, this_val: JSValue, sel: JSValue): JSValue {
    const od = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, od);
    const doc = fsResolveDoc(ctx, od);
    defer JS_FreeValue(ctx, doc);
    if (doc.tag == JS_TAG_OBJECT) {
        const div_str = jsNewString(ctx, "div");
        defer JS_FreeValue(ctx, div_str);
        const probe = fsCallMethod1(ctx, doc, "createElement", div_str);
        defer JS_FreeValue(ctx, probe);
        if (probe.tag == JS_TAG_OBJECT) {
            const v = fsCallProtoMethod1(ctx, "Element", "querySelector", probe, sel);
            if (jsIsException(v)) return v;
            JS_FreeValue(ctx, v);
        }
    }
    return jsUndefined();
}

@c fn qjs_parent_query_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fsRequireParentNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) return webidlThrowTypeError(ctx, "querySelector: 1 argument required");
    const sel = JS_ToString(ctx, unsafe { argv[0] });
    if (jsIsException(sel)) return sel;
    defer JS_FreeValue(ctx, sel);
    const nt = fsGetIntProp(ctx, this_val, "nodeType", 0);
    if (nt == DOCUMENT_FRAGMENT_NODE) {
        let visited_any = false;
        const found = fsCollectFragmentMatches(ctx, this_val, sel, jsUndefined(), true, &visited_any);
        if (jsIsException(found)) return found;
        if (!visited_any) {
            const val_res = fsValidateSelectorOnEmptyFragment(ctx, this_val, sel);
            if (jsIsException(val_res)) {
                JS_FreeValue(ctx, found);
                return val_res;
            }
            JS_FreeValue(ctx, val_res);
        }
        return found;
    }
    return fsCallProtoMethod1(ctx, "Element", "querySelector", this_val, sel);
}

@c fn qjs_parent_query_selector_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fsRequireParentNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) return webidlThrowTypeError(ctx, "querySelectorAll: 1 argument required");
    const sel = JS_ToString(ctx, unsafe { argv[0] });
    if (jsIsException(sel)) return sel;
    defer JS_FreeValue(ctx, sel);
    const nt = fsGetIntProp(ctx, this_val, "nodeType", 0);
    if (nt == DOCUMENT_FRAGMENT_NODE) {
        const out = JS_NewArray(ctx);
        let visited_any = false;
        const res = fsCollectFragmentMatches(ctx, this_val, sel, out, false, &visited_any);
        if (jsIsException(res)) {
            JS_FreeValue(ctx, out);
            return res;
        }
        JS_FreeValue(ctx, res);
        if (!visited_any) {
            const val_res = fsValidateSelectorOnEmptyFragment(ctx, this_val, sel);
            if (jsIsException(val_res)) {
                JS_FreeValue(ctx, out);
                return val_res;
            }
            JS_FreeValue(ctx, val_res);
        }
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const make_nl = JS_GetPropertyStr(ctx, global, "__capsurf_makeLiveNodeList");
        defer JS_FreeValue(ctx, make_nl);
        if (JS_IsFunction(ctx, make_nl)) {
            let args: [1]JSValue = [out];
            const nl = unsafe { JS_Call(ctx, make_nl, global, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, out);
            return nl;
        }
        return out;
    }
    return fsCallProtoMethod1(ctx, "Element", "querySelectorAll", this_val, sel);
}

// ============================================================================
// ChildNode Methods (before, after, replaceWith, remove)
// ============================================================================

fn fsRequireChildNodeBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT) return false;
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        fsClearException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, nt_v);
    if (nt_v.tag != JS_TAG_INT && nt_v.tag != JS_TAG_FLOAT64) return false;
    let nt: i32 = 0;
    if (JS_ToInt32(ctx, &nt, nt_v) != 0) {
        fsClearException(ctx);
        return false;
    }
    return nt == ELEMENT_NODE || nt == TEXT_NODE || nt == 4 || nt == PROCESSING_INSTRUCTION_NODE || nt == COMMENT_NODE || nt == DOCUMENT_TYPE_NODE;
}

@c fn qjs_child_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fsRequireChildNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const parent = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (parent.tag != JS_TAG_OBJECT) return jsUndefined();

    let viable_prev = JS_GetPropertyStr(ctx, this_val, "previousSibling");
    while (viable_prev.tag == JS_TAG_OBJECT && fsArgvContains(argv, argc, viable_prev)) {
        const next_p = JS_GetPropertyStr(ctx, viable_prev, "previousSibling");
        JS_FreeValue(ctx, viable_prev);
        viable_prev = next_p;
    }

    const parent_was_connected = fsIsNodeConnected(ctx, parent);
    const owner_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, owner_doc);
    const node = convertNodesToFragment(ctx, argc, argv, owner_doc);
    if (jsIsException(node)) {
        JS_FreeValue(ctx, viable_prev);
        return node;
    }
    defer JS_FreeValue(ctx, node);

    const ref_node = if (viable_prev.tag == JS_TAG_OBJECT)
        JS_GetPropertyStr(ctx, viable_prev, "nextSibling")
    else
        JS_GetPropertyStr(ctx, parent, "firstChild");
    JS_FreeValue(ctx, viable_prev);
    defer JS_FreeValue(ctx, ref_node);

    const res = fsCallMethod2(ctx, parent, "insertBefore", node, ref_node);
    if (jsIsException(res)) {
        if (parent_was_connected && !fsIsNodeConnected(ctx, parent)) {
            fsNotifyDisconnectedCustomElements(ctx, node, 0);
        }
        return res;
    }
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_child_after(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fsRequireChildNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const parent = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (parent.tag != JS_TAG_OBJECT) return jsUndefined();

    let viable_next = JS_GetPropertyStr(ctx, this_val, "nextSibling");
    while (viable_next.tag == JS_TAG_OBJECT && fsArgvContains(argv, argc, viable_next)) {
        const next_n = JS_GetPropertyStr(ctx, viable_next, "nextSibling");
        JS_FreeValue(ctx, viable_next);
        viable_next = next_n;
    }
    defer JS_FreeValue(ctx, viable_next);

    const owner_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, owner_doc);
    const node = convertNodesToFragment(ctx, argc, argv, owner_doc);
    if (jsIsException(node)) return node;
    defer JS_FreeValue(ctx, node);

    const res = fsCallMethod2(ctx, parent, "insertBefore", node, viable_next);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_child_replace_with(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fsRequireChildNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const parent = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (parent.tag != JS_TAG_OBJECT) return jsUndefined();

    if (argc == 0) {
        const cur_p = JS_GetPropertyStr(ctx, this_val, "parentNode");
        const same = fsStrictEq(cur_p, parent);
        JS_FreeValue(ctx, cur_p);
        if (same) {
            const rm_res = fsCallMethod1(ctx, parent, "removeChild", this_val);
            if (jsIsException(rm_res)) return rm_res;
            JS_FreeValue(ctx, rm_res);
        }
        return jsUndefined();
    }

    let viable_next = JS_GetPropertyStr(ctx, this_val, "nextSibling");
    while (viable_next.tag == JS_TAG_OBJECT && fsArgvContains(argv, argc, viable_next)) {
        const next_n = JS_GetPropertyStr(ctx, viable_next, "nextSibling");
        JS_FreeValue(ctx, viable_next);
        viable_next = next_n;
    }
    defer JS_FreeValue(ctx, viable_next);

    const owner_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    defer JS_FreeValue(ctx, owner_doc);
    const node = convertNodesToFragment(ctx, argc, argv, owner_doc);
    if (jsIsException(node)) return node;
    defer JS_FreeValue(ctx, node);

    const cur_p1 = JS_GetPropertyStr(ctx, this_val, "parentNode");
    const same1 = fsStrictEq(cur_p1, parent);
    JS_FreeValue(ctx, cur_p1);

    const ins_res = fsCallMethod2(ctx, parent, "insertBefore", node, viable_next);
    if (jsIsException(ins_res)) return ins_res;
    JS_FreeValue(ctx, ins_res);

    if (same1) {
        const cur_p2 = JS_GetPropertyStr(ctx, this_val, "parentNode");
        const same2 = fsStrictEq(cur_p2, parent);
        JS_FreeValue(ctx, cur_p2);
        if (same2) {
            const rm_res = fsCallMethod1(ctx, parent, "removeChild", this_val);
            if (jsIsException(rm_res)) return rm_res;
            JS_FreeValue(ctx, rm_res);
        }
    }
    return jsUndefined();
}

@c fn qjs_child_remove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!fsRequireChildNodeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const parent = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (parent.tag == JS_TAG_OBJECT) {
        const rm = JS_GetPropertyStr(ctx, parent, "removeChild");
        if (JS_IsFunction(ctx, rm)) {
            let args: [1]JSValue = [this_val];
            const res = unsafe { JS_Call(ctx, rm, parent, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, rm);
            if (jsIsException(res)) return res;
            JS_FreeValue(ctx, res);
            return jsUndefined();
        }
        JS_FreeValue(ctx, rm);
    }
    return jsUndefined();
}

fn fsGetOrCreateUnscopables(ctx: *JSContext, proto: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
    defer JS_FreeValue(ctx, sym_ctor);
    const unscopables_sym = JS_GetPropertyStr(ctx, sym_ctor, "unscopables");
    defer JS_FreeValue(ctx, unscopables_sym);
    if (jsIsUndefined(unscopables_sym) || jsIsNull(unscopables_sym)) return jsUndefined();
    const atom = JS_ValueToAtom(ctx, unscopables_sym);
    defer JS_FreeAtom(ctx, atom);

    const existing = JS_GetProperty(ctx, proto, atom);
    if (existing.tag == JS_TAG_OBJECT) {
        return existing;
    }
    JS_FreeValue(ctx, existing);

    const obj = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, obj, jsNull());
    * = JS_DefinePropertyValue(ctx, proto, atom, JS_DupValue(ctx, obj), JS_PROP_CONFIGURABLE);
    return obj;
}

fn installChildNodeMethodsOnProto(ctx: *JSContext, proto: JSValue) {
    if (proto.tag != JS_TAG_OBJECT) return;

    if (!fsHasProp(ctx, proto, "before")) {
        webidlDefineMethod(ctx, proto, "before", qjs_child_before, 0);
    }
    if (!fsHasProp(ctx, proto, "after")) {
        webidlDefineMethod(ctx, proto, "after", qjs_child_after, 0);
    }
    if (!fsHasProp(ctx, proto, "replaceWith")) {
        webidlDefineMethod(ctx, proto, "replaceWith", qjs_child_replace_with, 0);
    }
    if (!fsHasProp(ctx, proto, "remove")) {
        webidlDefineMethod(ctx, proto, "remove", qjs_child_remove, 0);
    }

    const unscopables = fsGetOrCreateUnscopables(ctx, proto);
    if (unscopables.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(ctx, unscopables, "before", jsBool(true));
        * = JS_SetPropertyStr(ctx, unscopables, "after", jsBool(true));
        * = JS_SetPropertyStr(ctx, unscopables, "replaceWith", jsBool(true));
        * = JS_SetPropertyStr(ctx, unscopables, "remove", jsBool(true));
    }
    JS_FreeValue(ctx, unscopables);
}

fn installParentNodeMethodsOnProto(ctx: *JSContext, proto: JSValue) {
    if (proto.tag != JS_TAG_OBJECT) return;

    if (!fsHasProp(ctx, proto, "prepend")) {
        webidlDefineMethod(ctx, proto, "prepend", qjs_parent_prepend, 0);
    }
    if (!fsHasProp(ctx, proto, "append")) {
        webidlDefineMethod(ctx, proto, "append", qjs_parent_append, 0);
    }
    if (!fsHasProp(ctx, proto, "replaceChildren")) {
        webidlDefineMethod(ctx, proto, "replaceChildren", qjs_parent_replace_children, 0);
    }
    if (!fsHasProp(ctx, proto, "querySelector")) {
        webidlDefineMethod(ctx, proto, "querySelector", qjs_parent_query_selector, 1);
    }
    if (!fsHasProp(ctx, proto, "querySelectorAll")) {
        webidlDefineMethod(ctx, proto, "querySelectorAll", qjs_parent_query_selector_all, 1);
    }

    const unscopables = fsGetOrCreateUnscopables(ctx, proto);
    if (unscopables.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(ctx, unscopables, "prepend", jsBool(true));
        * = JS_SetPropertyStr(ctx, unscopables, "append", jsBool(true));
        * = JS_SetPropertyStr(ctx, unscopables, "replaceChildren", jsBool(true));
    }
    JS_FreeValue(ctx, unscopables);
}

@c fn qjs_install_child_node_methods(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const proto = unsafe { argv[0] };
    installChildNodeMethodsOnProto(ctx, proto);
    return jsUndefined();
}

@c fn qjs_install_parent_node_methods(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const proto = unsafe { argv[0] };
    installParentNodeMethodsOnProto(ctx, proto);
    return jsUndefined();
}

// ============================================================================
// ShadowRoot Implementation
// ============================================================================

fn getShadowRootData(val: JSValue): (*ShadowRootData)? {
    if (val.tag != JS_TAG_OBJECT) return null;
    const ptr = JS_GetOpaque(val, g_shadow_root_class_id) orelse return null;
    return unsafe { @as(*ShadowRootData, @ptrCast(ptr)) };
}

@c fn qjs_shadow_root_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const host = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const mode = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const token = if (argc >= 3) unsafe { argv[2] } else jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const expected_token = JS_GetPropertyStr(ctx, global, "__capsurf_shadowRootToken");
    defer JS_FreeValue(ctx, expected_token);

    if (expected_token.tag != JS_TAG_OBJECT || !fsStrictEq(token, expected_token)) {
        return webidlThrowTypeError(ctx, "Illegal constructor");
    }

    let proto = jsUndefined();
    if (new_target.tag == JS_TAG_OBJECT) {
        proto = JS_GetPropertyStr(ctx, new_target, "prototype");
    }
    if (proto.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, proto);
        const sr_ctor = JS_GetPropertyStr(ctx, global, "ShadowRoot");
        proto = JS_GetPropertyStr(ctx, sr_ctor, "prototype");
        JS_FreeValue(ctx, sr_ctor);
    }

    const obj = JS_NewObjectClass(ctx, g_shadow_root_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, proto);
        return obj;
    }
    if (proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);

    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(ShadowRootData) } catch {
        JS_FreeValue(ctx, obj);
        return webidlThrowTypeError(ctx, "Out of memory");
    };
    const mode_val = if (jsToBool(ctx, mode)) JS_DupValue(ctx, mode) else jsNewString(ctx, "open");
    const host_val = if (jsToBool(ctx, host)) JS_DupValue(ctx, host) else jsNull();
    data.* = ShadowRootData{
        host: host_val,
        mode: mode_val,
        children: JS_NewArray(ctx),
        slot_assignment: jsNewString(ctx, "named"),
        delegates_focus: false,
        serializable: false,
        clonable: false,
        nid: jsUndefined(),
        onslotchange: jsNull(),
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    if (host_val.tag == JS_TAG_OBJECT) {
        const host_doc = JS_GetPropertyStr(ctx, host_val, "ownerDocument");
        if (host_doc.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, obj, "ownerDocument", host_doc, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        } else {
            JS_FreeValue(ctx, host_doc);
        }
    }
    return obj;
}

@c fn qjs_sr_get_node_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsInt(DOCUMENT_FRAGMENT_NODE);
}

@c fn qjs_sr_get_node_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return jsNewString(ctx, "#document-fragment");
}

@c fn qjs_sr_get_parent_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsNull();
}

@c fn qjs_sr_get_host(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return JS_DupValue(ctx, st.host);
}

@c fn qjs_sr_get_mode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return JS_DupValue(ctx, st.mode);
}

@c fn qjs_sr_get_slot_assignment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return JS_DupValue(ctx, st.slot_assignment);
}

@c fn qjs_sr_set_slot_assignment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (st := getShadowRootData(this_val)) {
        const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        JS_FreeValue(ctx, st.slot_assignment);
        st.slot_assignment = JS_DupValue(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_sr_get_delegates_focus(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(st.delegates_focus);
}

@c fn qjs_sr_set_delegates_focus(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (st := getShadowRootData(this_val)) {
        const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        st.delegates_focus = jsToBool(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_sr_get_serializable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(st.serializable);
}

@c fn qjs_sr_set_serializable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (st := getShadowRootData(this_val)) {
        const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        st.serializable = jsToBool(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_sr_get_clonable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(st.clonable);
}

@c fn qjs_sr_set_clonable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (st := getShadowRootData(this_val)) {
        const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        st.clonable = jsToBool(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_sr_get_nid(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (st := getShadowRootData(this_val)) {
        return JS_DupValue(ctx, st.nid);
    }
    return jsUndefined();
}

@c fn qjs_sr_set_nid(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (st := getShadowRootData(this_val)) {
        const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        JS_FreeValue(ctx, st.nid);
        st.nid = JS_DupValue(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_sr_get_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (st := getShadowRootData(this_val)) {
        return JS_DupValue(ctx, st.children);
    }
    return jsUndefined();
}

@c fn qjs_sr_set_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (st := getShadowRootData(this_val)) {
        const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        JS_FreeValue(ctx, st.children);
        st.children = JS_DupValue(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_sr_get_style_sheets(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_v = JS_GetPropertyStr(ctx, global, "getOrCreateStyleSheetList");
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        let args: [1]JSValue = [this_val];
        return unsafe { JS_Call(ctx, fn_v, global, 1, @ptrCast(&args[0])) };
    }
    return JS_NewArray(ctx);
}

@c fn qjs_sr_get_onslotchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return JS_DupValue(ctx, st.onslotchange);
}

@c fn qjs_sr_set_onslotchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const st = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const old_val = st.onslotchange;
    if (JS_IsFunction(ctx, old_val)) {
        const ev_name = jsNewString(ctx, "slotchange");
        const rr = fsCallMethod2(ctx, this_val, "removeEventListener", ev_name, old_val);
        JS_FreeValue(ctx, ev_name);
        if (jsIsException(rr)) fsClearException(ctx) else JS_FreeValue(ctx, rr);
    }
    JS_FreeValue(ctx, old_val);
    if (JS_IsFunction(ctx, raw)) {
        st.onslotchange = JS_DupValue(ctx, raw);
        const ev_name = jsNewString(ctx, "slotchange");
        const ar = fsCallMethod2(ctx, this_val, "addEventListener", ev_name, raw);
        JS_FreeValue(ctx, ev_name);
        if (jsIsException(ar)) fsClearException(ctx) else JS_FreeValue(ctx, ar);
    } else {
        st.onslotchange = jsNull();
    }
    return jsUndefined();
}

@c fn qjs_sr_get_custom_element_registry(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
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
    if (st.host.tag != JS_TAG_OBJECT) return jsNull();
    const doc = JS_GetPropertyStr(ctx, st.host, "ownerDocument");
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

@c fn qjs_sr_get_fullscreen_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const st = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    if (st.host.tag != JS_TAG_OBJECT) return jsNull();
    const doc = JS_GetPropertyStr(ctx, st.host, "ownerDocument");
    if (jsIsException(doc)) return doc;
    if (doc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, doc);
        return jsNull();
    }
    const fe = JS_GetPropertyStr(ctx, doc, "fullscreenElement");
    JS_FreeValue(ctx, doc);
    if (jsIsException(fe)) return fe;
    if (fe.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, fe);
        return jsNull();
    }
    const root_fn = JS_GetPropertyStr(ctx, fe, "getRootNode");
    if (JS_IsFunction(ctx, root_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, root_fn, fe, 0, @ptrCast(&dummy[0])) };
        JS_FreeValue(ctx, root_fn);
        if (jsIsException(r)) {
            fsClearException(ctx);
            JS_FreeValue(ctx, fe);
            return jsNull();
        }
        const in_shadow = (r.tag == JS_TAG_OBJECT && unsafe { r.u.uint64 == this_val.u.uint64 });
        JS_FreeValue(ctx, r);
        if (in_shadow) return fe;
        JS_FreeValue(ctx, fe);
        return jsNull();
    }
    JS_FreeValue(ctx, root_fn);
    JS_FreeValue(ctx, fe);
    return jsNull();
}

@c fn qjs_sr_set_fullscreen_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

fn fsDefineAccessor(
    ctx: *JSContext,
    proto: JSValue,
    name: [*:0]const u8,
    get_name: [*:0]const u8,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    set_name: [*:0]const u8,
    setter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)?,
) {
    const atom = JS_NewAtom(ctx, name);
    defer JS_FreeAtom(ctx, atom);
    const g_fn = JS_NewCFunction2(ctx, getter, get_name, 0, JS_CFUNC_generic, 0);
    let s_fn = jsUndefined();
    if (s := setter) {
        s_fn = JS_NewCFunction2(ctx, s, set_name, 1, JS_CFUNC_generic, 0);
    }
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g_fn, s_fn, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
}

@c fn qjs_sr_get_active_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return jsNull();

    let ae = JS_GetPropertyStr(ctx, doc, "_activeElement");
    if (ae.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, ae);
        ae = JS_GetPropertyStr(ctx, doc, "activeElement");
    }
    if (ae.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, ae);
        return jsNull();
    }
    const ic = JS_GetPropertyStr(ctx, ae, "isConnected");
    const is_conn = jsToBool(ctx, ic);
    JS_FreeValue(ctx, ic);
    if (!is_conn && !jsIsUndefined(ic)) {
        JS_FreeValue(ctx, ae);
        return jsNull();
    }

    let cur = ae;
    while (cur.tag == JS_TAG_OBJECT) {
        const grn = JS_GetPropertyStr(ctx, cur, "getRootNode");
        if (!JS_IsFunction(ctx, grn)) {
            JS_FreeValue(ctx, grn);
            break;
        }
        let dummy: [1]JSValue = [jsUndefined()];
        const rn = unsafe { JS_Call(ctx, grn, cur, 0, @ptrCast(&dummy[0])) };
        JS_FreeValue(ctx, grn);
        if (fsStrictEq(rn, this_val)) {
            JS_FreeValue(ctx, rn);
            return cur;
        }
        const rn_host = JS_GetPropertyStr(ctx, rn, "host");
        JS_FreeValue(ctx, rn);
        JS_FreeValue(ctx, cur);
        if (rn_host.tag == JS_TAG_OBJECT) {
            cur = rn_host;
        } else {
            JS_FreeValue(ctx, rn_host);
            cur = jsNull();
            break;
        }
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

@c fn qjs_sr_get_inner_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const kids = fsEnsureChildren(ctx, this_val);
    defer JS_FreeValue(ctx, kids);

    const alloc = std.heap.c_allocator;
    let buf = OwnedBytes.init(alloc);

    const len = fsGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        defer JS_FreeValue(ctx, k);
        const nt = fsGetIntProp(ctx, k, "nodeType", 0);
        if (nt == ELEMENT_NODE) {
            const oh = JS_GetPropertyStr(ctx, k, "outerHTML");
            defer JS_FreeValue(ctx, oh);
            if (oh.tag == JS_TAG_STRING) {
                if (s := fsValToAllocSlice(ctx, oh, alloc)) {
                    defer unsafe { alloc.free(s); }
                    buf.appendSlice(s) catch {};
                }
            }
        } else if (nt == TEXT_NODE) {
            const tc = JS_GetPropertyStr(ctx, k, "textContent");
            defer JS_FreeValue(ctx, tc);
            if (tc.tag == JS_TAG_STRING) {
                if (s := fsValToAllocSlice(ctx, tc, alloc)) {
                    defer unsafe { alloc.free(s); }
                    buf.appendSlice(s) catch {};
                }
            }
        } else if (nt == COMMENT_NODE) {
            buf.appendSlice("<!--") catch {};
            const d = JS_GetPropertyStr(ctx, k, "data");
            defer JS_FreeValue(ctx, d);
            if (d.tag == JS_TAG_STRING) {
                if (s := fsValToAllocSlice(ctx, d, alloc)) {
                    defer unsafe { alloc.free(s); }
                    buf.appendSlice(s) catch {};
                }
            }
            buf.appendSlice("-->") catch {};
        }
    }
    return jsNewString(ctx, buf.items);
}

fn fsAppendXmlEscapedAttr(alloc: std.mem.Allocator, out: *OwnedBytes, s: []const u8) {
    * = alloc;
    for (ch of s) {
        if (ch == '&') {
            out.appendSlice("&amp;") catch {};
        } else if (ch == '<') {
            out.appendSlice("&lt;") catch {};
        } else if (ch == '"') {
            out.appendSlice("&quot;") catch {};
        } else {
            out.appendByte(ch) catch {};
        }
    }
}

fn fsHasSeenXmlns(seen: []const []u8, name: []const u8): bool {
    for (item of seen) {
        if (std.mem.eql(u8, item, name)) return true;
    }
    return false;
}

fn fsCollectAncestorXmlns(ctx: *JSContext, host: JSValue, alloc: std.mem.Allocator, out: *OwnedBytes) {
    let seen = ManagedVec<[]u8>.init(alloc);
    defer {
        for (item of seen.items) unsafe { alloc.free(item); }
    }

    let cur = JS_DupValue(ctx, host);
    let hops: u32 = 0;
    while (cur.tag == JS_TAG_OBJECT && hops < 64) : (hops += 1) {
        if (fsGetIntProp(ctx, cur, "nodeType", 0) == ELEMENT_NODE) {
            const attrs = JS_GetPropertyStr(ctx, cur, "attributes");
            if (attrs.tag == JS_TAG_OBJECT) {
                const alen = fsGetIntProp(ctx, attrs, "length", 0);
                let ai: i32 = 0;
                while (ai < alen) : (ai += 1) {
                    const attr = JS_GetPropertyUint32(ctx, attrs, @as(u32, @intCast(ai)));
                    if (attr.tag == JS_TAG_OBJECT) {
                        const nv = JS_GetPropertyStr(ctx, attr, "name");
                        if (ns_name := fsValToAllocSlice(ctx, nv, alloc)) {
                            const is_xmlns = std.mem.eql(u8, ns_name, "xmlns") ||
                                (ns_name.len > 6 && std.mem.eql(u8, ns_name[0..6], "xmlns:"));
                            if (is_xmlns && !fsHasSeenXmlns(seen.items, ns_name)) {
                                seen.push(ns_name) catch {
                                    unsafe { alloc.free(ns_name); }
                                };
                                const vv = JS_GetPropertyStr(ctx, attr, "value");
                                const ns_val = fsValToAllocSlice(ctx, vv, alloc) orelse (unsafe { alloc.alloc(u8, 0) } catch "");
                                JS_FreeValue(ctx, vv);
                                out.appendByte(' ') catch {};
                                out.appendSlice(ns_name) catch {};
                                out.appendSlice("=\"") catch {};
                                fsAppendXmlEscapedAttr(alloc, out, ns_val);
                                out.appendByte('"') catch {};
                                if (ns_val.len > 0) unsafe { alloc.free(ns_val); }
                            } else {
                                unsafe { alloc.free(ns_name); }
                            }
                        }
                        JS_FreeValue(ctx, nv);
                    }
                    JS_FreeValue(ctx, attr);
                }
            }
            JS_FreeValue(ctx, attrs);
        }
        const next = JS_GetPropertyStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);

    if (!fsHasSeenXmlns(seen.items, "xmlns") && host.tag == JS_TAG_OBJECT) {
        const pfx_v = JS_GetPropertyStr(ctx, host, "prefix");
        const has_pfx = pfx_v.tag == JS_TAG_STRING;
        let pfx_nonempty = false;
        if (has_pfx) {
            if (ps := fsValToAllocSlice(ctx, pfx_v, alloc)) {
                pfx_nonempty = ps.len > 0;
                unsafe { alloc.free(ps); }
            }
        }
        JS_FreeValue(ctx, pfx_v);
        if (!pfx_nonempty) {
            const ns_v = JS_GetPropertyStr(ctx, host, "namespaceURI");
            if (ns_v.tag == JS_TAG_STRING) {
                if (ns_s := fsValToAllocSlice(ctx, ns_v, alloc)) {
                    if (ns_s.len > 0) {
                        out.appendSlice(" xmlns=\"") catch {};
                        fsAppendXmlEscapedAttr(alloc, out, ns_s);
                        out.appendByte('"') catch {};
                    }
                    unsafe { alloc.free(ns_s); }
                }
            }
            JS_FreeValue(ctx, ns_v);
        }
    }
}

@c fn qjs_sr_set_inner_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw_val = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "");
    const val = ttRequireHtml(ctx, raw_val, "ShadowRoot innerHTML");
    if (argc < 1) JS_FreeValue(ctx, raw_val);
    if (jsIsException(val)) return jsException();
    defer JS_FreeValue(ctx, val);

    const owner_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    const doc = fsResolveDoc(ctx, owner_doc);
    JS_FreeValue(ctx, owner_doc);
    defer JS_FreeValue(ctx, doc);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const alloc = std.heap.c_allocator;
    let is_xml_doc = false;
    if (doc.tag == JS_TAG_OBJECT) {
        const ct_v = JS_GetPropertyStr(ctx, doc, "contentType");
        if (ct_s := fsValToAllocSlice(ctx, ct_v, alloc)) {
            if (ct_s.len > 0 && !std.mem.eql(u8, ct_s, "text/html")) {
                is_xml_doc = true;
            }
            unsafe { alloc.free(ct_s); }
        }
        JS_FreeValue(ctx, ct_v);
    }

    if (is_xml_doc) {
        let markup: []u8 = "";
        let markup_owned = false;
        if (!jsIsNull(val) && !jsIsUndefined(val)) {
            if (ms := fsValToAllocSlice(ctx, val, alloc)) {
                markup = ms;
                markup_owned = true;
            }
        }
        defer if (markup_owned) unsafe { alloc.free(markup); }

        let parsed_root = jsNull();
        defer JS_FreeValue(ctx, parsed_root);

        if (markup.len > 0) {
            const host = JS_GetPropertyStr(ctx, this_val, "host");
            defer JS_FreeValue(ctx, host);

            let wrapped = OwnedBytes.init(alloc);
            wrapped.appendSlice("<__capsurf_xml_frag") catch {};
            fsCollectAncestorXmlns(ctx, host, alloc, &wrapped);
            wrapped.appendByte('>') catch {};
            wrapped.appendSlice(markup) catch {};
            wrapped.appendSlice("</__capsurf_xml_frag>") catch {};

            const dp_ctor = JS_GetPropertyStr(ctx, global, "DOMParser");
            defer JS_FreeValue(ctx, dp_ctor);
            if (JS_IsFunction(ctx, dp_ctor)) {
                let dummy: [1]JSValue = [jsUndefined()];
                const dp = unsafe { JS_CallConstructor(ctx, dp_ctor, 0, @ptrCast(&dummy[0])) };
                defer JS_FreeValue(ctx, dp);
                if (jsIsException(dp)) return dp;
                const w_js = jsNewString(ctx, wrapped.items);
                const mime_js = jsNewString(ctx, "application/xml");
                const pdoc = fsCallMethod2(ctx, dp, "parseFromString", w_js, mime_js);
                JS_FreeValue(ctx, w_js);
                JS_FreeValue(ctx, mime_js);
                defer JS_FreeValue(ctx, pdoc);
                if (jsIsException(pdoc)) return pdoc;

                let has_err = false;
                if (pdoc.tag == JS_TAG_OBJECT) {
                    const de = JS_GetPropertyStr(ctx, pdoc, "documentElement");
                    if (de.tag == JS_TAG_OBJECT) {
                        const ln_v = JS_GetPropertyStr(ctx, de, "localName");
                        if (ln_s := fsValToAllocSlice(ctx, ln_v, alloc)) {
                            if (std.mem.eql(u8, ln_s, "parsererror")) has_err = true;
                            unsafe { alloc.free(ln_s); }
                        }
                        JS_FreeValue(ctx, ln_v);
                        if (!has_err) {
                            const pe_tag = jsNewString(ctx, "parsererror");
                            const pe_list = fsCallMethod1(ctx, pdoc, "getElementsByTagName", pe_tag);
                            JS_FreeValue(ctx, pe_tag);
                            if (pe_list.tag == JS_TAG_OBJECT && fsGetIntProp(ctx, pe_list, "length", 0) > 0) {
                                has_err = true;
                            }
                            if (jsIsException(pe_list)) fsClearException(ctx) else JS_FreeValue(ctx, pe_list);
                        }
                        if (!has_err) {
                            parsed_root = de;
                        } else {
                            JS_FreeValue(ctx, de);
                        }
                    } else {
                        JS_FreeValue(ctx, de);
                        has_err = true;
                    }
                } else {
                    has_err = true;
                }
                if (has_err) {
                    return webidlThrowDOMException(ctx, "The provided markup is not well-formed XML.", "SyntaxError");
                }
            }
        }

        let guard_x: i32 = 0;
        while (guard_x < 10000) : (guard_x += 1) {
            const fc = JS_GetPropertyStr(ctx, this_val, "firstChild");
            if (fc.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, fc);
                break;
            }
            const rm = fsCallMethod1(ctx, this_val, "removeChild", fc);
            JS_FreeValue(ctx, fc);
            if (jsIsException(rm)) return rm;
            JS_FreeValue(ctx, rm);
        }

        if (parsed_root.tag == JS_TAG_OBJECT) {
            let guard_x2: i32 = 0;
            while (guard_x2 < 10000) : (guard_x2 += 1) {
                const ch = JS_GetPropertyStr(ctx, parsed_root, "firstChild");
                if (ch.tag != JS_TAG_OBJECT) {
                    JS_FreeValue(ctx, ch);
                    break;
                }
                const rm = fsCallMethod1(ctx, parsed_root, "removeChild", ch);
                if (jsIsException(rm)) fsClearException(ctx);
                JS_FreeValue(ctx, rm);

                if (doc.tag == JS_TAG_OBJECT) {
                    const adopt = fsCallMethod1(ctx, doc, "adoptNode", ch);
                    if (jsIsException(adopt)) fsClearException(ctx);
                    JS_FreeValue(ctx, adopt);
                }
                const app = fsCallMethod1(ctx, this_val, "appendChild", ch);
                JS_FreeValue(ctx, ch);
                if (jsIsException(app)) return app;
                JS_FreeValue(ctx, app);
            }
        }
        return jsUndefined();
    }

    let guard: i32 = 0;
    while (guard < 10000) : (guard += 1) {
        const fc = JS_GetPropertyStr(ctx, this_val, "firstChild");
        if (fc.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, fc);
            break;
        }
        const rm = fsCallMethod1(ctx, this_val, "removeChild", fc);
        JS_FreeValue(ctx, fc);
        if (jsIsException(rm)) return rm;
        JS_FreeValue(ctx, rm);
    }

    let temp = jsNull();
    const native_create = JS_GetPropertyStr(ctx, global, "__capsurf_native_createElement");
    if (doc.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, native_create)) {
        const div_s = jsNewString(ctx, "div");
        let args: [1]JSValue = [div_s];
        temp = unsafe { JS_Call(ctx, native_create, doc, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, div_s);
    } else if (doc.tag == JS_TAG_OBJECT) {
        const div_s = jsNewString(ctx, "div");
        temp = fsCallMethod1(ctx, doc, "createElement", div_s);
        JS_FreeValue(ctx, div_s);
    }
    JS_FreeValue(ctx, native_create);
    defer JS_FreeValue(ctx, temp);

    if (temp.tag == JS_TAG_OBJECT) {
        // Prevent the HTML parser from prematurely upgrading elements using the
        // owner document's global registry; fsStampAndUpgradeParsedSubtree below
        // stamps and upgrades them against the shadow root's registry (sr_cer).
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, temp, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, temp, "_customElementRegistry", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        const raw_set = JS_GetPropertyStr(ctx, global, "__capsurf_raw_setInnerHTML");
        if (JS_IsFunction(ctx, raw_set)) {
            let sargs: [1]JSValue = [val];
            const sr = unsafe { JS_Call(ctx, raw_set, temp, 1, @ptrCast(&sargs[0])) };
            if (jsIsException(sr)) fsClearException(ctx) else JS_FreeValue(ctx, sr);
        } else {
            if (JS_SetPropertyStr(ctx, temp, "innerHTML", JS_DupValue(ctx, val)) < 0) {
                fsClearException(ctx);
            }
        }
        JS_FreeValue(ctx, raw_set);
        const text_ctor = JS_GetPropertyStr(ctx, global, "Text");
        defer JS_FreeValue(ctx, text_ctor);
        const text_proto = JS_GetPropertyStr(ctx, text_ctor, "prototype");
        defer JS_FreeValue(ctx, text_proto);

        const sr_has_cer_v = JS_GetPropertyStr(ctx, this_val, "_hasCustomElementRegistry");
        const sr_has_cer = if (jsIsException(sr_has_cer_v)) blk: {
            fsClearException(ctx);
            break :blk false;
        } else jsToBool(ctx, sr_has_cer_v);
        if (!jsIsException(sr_has_cer_v)) JS_FreeValue(ctx, sr_has_cer_v);
        let sr_cer = jsNull();
        if (sr_has_cer) {
            sr_cer = JS_GetPropertyStr(ctx, this_val, "_customElementRegistry");
            if (jsIsException(sr_cer)) {
                fsClearException(ctx);
                sr_cer = jsNull();
            } else if (jsIsUndefined(sr_cer)) {
                JS_FreeValue(ctx, sr_cer);
                sr_cer = jsNull();
            }
        }
        defer JS_FreeValue(ctx, sr_cer);

        let doc_reg = jsNull();
        if (!sr_has_cer && doc.tag == JS_TAG_OBJECT) {
            const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
            if (dv.tag == JS_TAG_OBJECT) {
                const ce_obj = JS_GetPropertyStr(ctx, dv, "customElements");
                if (ce_obj.tag == JS_TAG_OBJECT) {
                    doc_reg = ce_obj;
                } else {
                    JS_FreeValue(ctx, ce_obj);
                }
            }
            JS_FreeValue(ctx, dv);
        }
        defer JS_FreeValue(ctx, doc_reg);

        const get_def = JS_GetPropertyStr(ctx, global, "__capsurf_getCustomElementDefinition");
        defer JS_FreeValue(ctx, get_def);
        const up_ce = JS_GetPropertyStr(ctx, global, "upgradeCustomElement");
        defer JS_FreeValue(ctx, up_ce);

        let guard2: i32 = 0;
        while (guard2 < 10000) : (guard2 += 1) {
            let ch = JS_GetPropertyStr(ctx, temp, "firstChild");
            if (ch.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, ch);
                break;
            }
            const rm = fsCallMethod1(ctx, temp, "removeChild", ch);
            if (jsIsException(rm)) fsClearException(ctx);
            JS_FreeValue(ctx, rm);

            if (fsGetIntProp(ctx, ch, "nodeType", 0) == TEXT_NODE && JS_IsFunction(ctx, text_ctor) && text_proto.tag == JS_TAG_OBJECT) {
                if (JS_SetPrototype(ctx, ch, text_proto) < 0) {
                    fsClearException(ctx);
                    const tc = JS_GetPropertyStr(ctx, ch, "textContent");
                    const new_ch = fsCreateTextNode(ctx, doc, tc);
                    JS_FreeValue(ctx, tc);
                    JS_FreeValue(ctx, ch);
                    ch = new_ch;
                }
            } else if (fsGetIntProp(ctx, ch, "nodeType", 0) == ELEMENT_NODE) {
                fsStampAndUpgradeParsedSubtree(ctx, ch, sr_has_cer, sr_cer, doc_reg, get_def, up_ce, 0);
            }
            let app = jsUndefined();
            if (sr_has_cer) {
                // Skip post-insertion notifyConnectedCustomElements (which uses the
                // document's global customElements registry and would overwrite the
                // scoped-registry upgrade just applied above).
                const prev_defer = fsGetIntProp(ctx, global, "__capsurf_deferPostInsertionDepth", 0);
                * = JS_SetPropertyStr(ctx, global, "__capsurf_deferPostInsertionDepth", jsInt(prev_defer + 1));
                fsSetHiddenProp(ctx, ch, "_ownerFragment", this_val);
                app = fsCallProtoMethod1(ctx, "Node", "appendChild", this_val, ch);
                if (!jsIsException(app)) {
                    fsSetHiddenProp(ctx, ch, "_ownerFragment", this_val);
                }
                * = JS_SetPropertyStr(ctx, global, "__capsurf_deferPostInsertionDepth", jsInt(prev_defer));
            } else {
                app = fsCallMethod1(ctx, this_val, "appendChild", ch);
            }
            JS_FreeValue(ctx, ch);
            if (jsIsException(app)) return app;
            JS_FreeValue(ctx, app);
        }
    }
    return jsUndefined();
}

// ============================================================================
// ShadowRoot elementFromPoint & elementsFromPoint
// ============================================================================

fn isElementInert(ctx: *JSContext, el: JSValue): bool {
    const alloc = std.heap.c_allocator;
    let cur = JS_DupValue(ctx, el);
    while (cur.tag == JS_TAG_OBJECT && fsGetIntProp(ctx, cur, "nodeType", 0) == ELEMENT_NODE) {
        const ns = JS_GetPropertyStr(ctx, cur, "namespaceURI");
        let is_html_ns = jsIsUndefined(ns) || jsIsNull(ns);
        if (!is_html_ns && ns.tag == JS_TAG_STRING) {
            if (ns_s := fsValToAllocSlice(ctx, ns, alloc)) {
                defer unsafe { alloc.free(ns_s); }
                is_html_ns = std.mem.eql(u8, ns_s, "http://www.w3.org/1999/xhtml");
            }
        }
        JS_FreeValue(ctx, ns);

        if (is_html_ns) {
            const inert_s = jsNewString(ctx, "inert");
            const has_inert = fsCallMethod1(ctx, cur, "hasAttribute", inert_s);
            JS_FreeValue(ctx, inert_s);
            const b = jsToBool(ctx, has_inert);
            JS_FreeValue(ctx, has_inert);
            if (b) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }

        let next = JS_GetPropertyStr(ctx, cur, "parentElement");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            const pn = JS_GetPropertyStr(ctx, cur, "parentNode");
            if (pn.tag == JS_TAG_OBJECT && fsGetIntProp(ctx, pn, "nodeType", 0) == DOCUMENT_FRAGMENT_NODE) {
                next = JS_GetPropertyStr(ctx, pn, "host");
            } else {
                next = jsNull();
            }
            JS_FreeValue(ctx, pn);
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn hasInertAttribute(ctx: *JSContext, el: JSValue): bool {
    const alloc = std.heap.c_allocator;
    const ns = JS_GetPropertyStr(ctx, el, "namespaceURI");
    let is_html_ns = jsIsUndefined(ns) || jsIsNull(ns);
    if (!is_html_ns && ns.tag == JS_TAG_STRING) {
        if (ns_s := fsValToAllocSlice(ctx, ns, alloc)) {
            defer unsafe { alloc.free(ns_s); }
            is_html_ns = std.mem.eql(u8, ns_s, "http://www.w3.org/1999/xhtml");
        }
    }
    JS_FreeValue(ctx, ns);
    if (!is_html_ns) return false;
    const inert_s = jsNewString(ctx, "inert");
    const res = fsCallMethod1(ctx, el, "hasAttribute", inert_s);
    JS_FreeValue(ctx, inert_s);
    const b = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return b;
}

fn rectContainsPoint(ctx: *JSContext, rect: JSValue, vx: f64, vy: f64): bool {
    if (rect.tag != JS_TAG_OBJECT) return false;
    const w_v = JS_GetPropertyStr(ctx, rect, "width");
    const h_v = JS_GetPropertyStr(ctx, rect, "height");
    const l_v = JS_GetPropertyStr(ctx, rect, "left");
    const r_v = JS_GetPropertyStr(ctx, rect, "right");
    const t_v = JS_GetPropertyStr(ctx, rect, "top");
    const b_v = JS_GetPropertyStr(ctx, rect, "bottom");
    defer {
        JS_FreeValue(ctx, w_v);
        JS_FreeValue(ctx, h_v);
        JS_FreeValue(ctx, l_v);
        JS_FreeValue(ctx, r_v);
        JS_FreeValue(ctx, t_v);
        JS_FreeValue(ctx, b_v);
    }
    let w: f64 = 0.0;
    let h: f64 = 0.0;
    let l: f64 = 0.0;
    let r: f64 = 0.0;
    let t: f64 = 0.0;
    let b: f64 = 0.0;
    if (JS_ToFloat64(ctx, &w, w_v) != 0 || JS_ToFloat64(ctx, &h, h_v) != 0) return false;
    if (w <= 0.0 || h <= 0.0) return false;
    if (JS_ToFloat64(ctx, &l, l_v) != 0 || JS_ToFloat64(ctx, &r, r_v) != 0) return false;
    if (JS_ToFloat64(ctx, &t, t_v) != 0 || JS_ToFloat64(ctx, &b, b_v) != 0) return false;
    return vx >= l && vx <= r && vy >= t && vy <= b;
}

fn rectIsEmpty(ctx: *JSContext, rect: JSValue): bool {
    if (rect.tag != JS_TAG_OBJECT) return true;
    const w_v = JS_GetPropertyStr(ctx, rect, "width");
    const h_v = JS_GetPropertyStr(ctx, rect, "height");
    defer {
        JS_FreeValue(ctx, w_v);
        JS_FreeValue(ctx, h_v);
    }
    let w: f64 = 0.0;
    let h: f64 = 0.0;
    if (JS_ToFloat64(ctx, &w, w_v) != 0 || JS_ToFloat64(ctx, &h, h_v) != 0) return true;
    return w <= 0.0 || h <= 0.0;
}

fn fsIsElementHiddenForHit(ctx: *JSContext, win: JSValue, el: JSValue): bool {
    if (win.tag != JS_TAG_OBJECT) return false;
    const alloc = std.heap.c_allocator;
    const gcs = JS_GetPropertyStr(ctx, win, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return false;
    let args: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&args[0])) };
    if (jsIsException(cs)) {
        fsClearException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return false;
    let hidden = false;
    const pe_v = JS_GetPropertyStr(ctx, cs, "pointerEvents");
    const vis_v = JS_GetPropertyStr(ctx, cs, "visibility");
    const disp_v = JS_GetPropertyStr(ctx, cs, "display");
    if (s := fsValToAllocSlice(ctx, pe_v, alloc)) {
        if (std.mem.eql(u8, s, "none")) hidden = true;
        unsafe { alloc.free(s); }
    }
    if (!hidden) {
        if (s := fsValToAllocSlice(ctx, vis_v, alloc)) {
            if (std.mem.eql(u8, s, "hidden")) hidden = true;
            unsafe { alloc.free(s); }
        }
    }
    if (!hidden) {
        if (s := fsValToAllocSlice(ctx, disp_v, alloc)) {
            if (std.mem.eql(u8, s, "none")) hidden = true;
            unsafe { alloc.free(s); }
        }
    }
    JS_FreeValue(ctx, pe_v);
    JS_FreeValue(ctx, vis_v);
    JS_FreeValue(ctx, disp_v);
    return hidden;
}

fn fsElementHasRenderedContent(ctx: *JSContext, global: JSValue, node: JSValue, depth: i32): bool {
    if (depth > 8 || node.tag != JS_TAG_OBJECT) return false;
    const alloc = std.heap.c_allocator;
    const nt = fsGetIntProp(ctx, node, "nodeType", 0);
    if (nt == TEXT_NODE) {
        const tc = JS_GetPropertyStr(ctx, node, "textContent");
        defer JS_FreeValue(ctx, tc);
        if (s := fsValToAllocSlice(ctx, tc, alloc)) {
            const has = std.mem.trim(u8, s, " \t\r\n").len > 0;
            unsafe { alloc.free(s); }
            return has;
        }
        return false;
    }
    if (nt == ELEMENT_NODE) {
        const sr = fsGetInternalShadowRoot(ctx, node);
        if (fsIsShadowRoot(ctx, sr)) {
            const res = fsElementHasRenderedContent(ctx, global, sr, depth + 1);
            JS_FreeValue(ctx, sr);
            return res;
        }
        JS_FreeValue(ctx, sr);
        if (ltag := getLowerTagName(ctx, node, alloc)) {
            const is_slot = std.mem.eql(u8, ltag, "slot");
            const is_skip = std.mem.eql(u8, ltag, "style") || std.mem.eql(u8, ltag, "script") || std.mem.eql(u8, ltag, "template") || std.mem.eql(u8, ltag, "head") || std.mem.eql(u8, ltag, "title") || std.mem.eql(u8, ltag, "meta") || std.mem.eql(u8, ltag, "link");
            unsafe { alloc.free(ltag); }
            if (is_skip) return false;
            if (is_slot) {
                const an = fsGetSlotAssignedNodes(ctx, global, node);
                const alen = if (an.tag == JS_TAG_OBJECT) fsGetArrayLen(ctx, an) else 0;
                if (alen > 0) {
                    let ai: u32 = 0;
                    while (ai < alen) : (ai += 1) {
                        const ak = JS_GetPropertyUint32(ctx, an, ai);
                        const ok = fsElementHasRenderedContent(ctx, global, ak, depth + 1);
                        JS_FreeValue(ctx, ak);
                        if (ok) {
                            JS_FreeValue(ctx, an);
                            return true;
                        }
                    }
                    JS_FreeValue(ctx, an);
                    return false;
                }
                JS_FreeValue(ctx, an);
            }
        }
    }
    const cn = JS_GetPropertyStr(ctx, node, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (cn.tag != JS_TAG_OBJECT) return false;
    const len = fsGetArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, cn, i);
        const ok = fsElementHasRenderedContent(ctx, global, ch, depth + 1);
        JS_FreeValue(ctx, ch);
        if (ok) return true;
    }
    return false;
}

fn srHitWalkEmptyRectFallback(ctx: *JSContext, global: JSValue, win: JSValue, root: JSValue, vx: f64, vy: f64, best: *JSValue) {
    const alloc = std.heap.c_allocator;
    let kids = JS_GetPropertyStr(ctx, root, "children");
    if (kids.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, root, "_children");
    }
    if (kids.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, root, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    if (kids.tag != JS_TAG_OBJECT) return;
    const klen = fsGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        defer JS_FreeValue(ctx, k);
        if (fsGetIntProp(ctx, k, "nodeType", 0) != ELEMENT_NODE) continue;
        const ltag = getLowerTagName(ctx, k, alloc) orelse continue;
        defer unsafe { alloc.free(ltag); }
        if (std.mem.eql(u8, ltag, "style") || std.mem.eql(u8, ltag, "script") || std.mem.eql(u8, ltag, "template") || std.mem.eql(u8, ltag, "head") || std.mem.eql(u8, ltag, "title") || std.mem.eql(u8, ltag, "meta") || std.mem.eql(u8, ltag, "link")) continue;
        if (hasInertAttribute(ctx, k)) continue;

        if (std.mem.eql(u8, ltag, "slot")) {
            const an = fsGetSlotAssignedNodes(ctx, global, k);
            const alen = if (an.tag == JS_TAG_OBJECT) fsGetArrayLen(ctx, an) else 0;
            if (alen > 0) {
                let ai: u32 = 0;
                while (ai < alen) : (ai += 1) {
                    const ak = JS_GetPropertyUint32(ctx, an, ai);
                    if (fsGetIntProp(ctx, ak, "nodeType", 0) == ELEMENT_NODE && !hasInertAttribute(ctx, ak) && !fsIsElementHiddenForHit(ctx, win, ak)) {
                        const ar = fsCallMethod0(ctx, ak, "getBoundingClientRect");
                        const hit_ak = rectContainsPoint(ctx, ar, vx, vy) || (rectIsEmpty(ctx, ar) && fsElementHasRenderedContent(ctx, global, ak, 0));
                        JS_FreeValue(ctx, ar);
                        if (hit_ak) {
                            JS_FreeValue(ctx, best.*);
                            best.* = JS_DupValue(ctx, ak);
                            const ak_sr = fsGetInternalShadowRoot(ctx, ak);
                            const ak_is_host = fsIsShadowRoot(ctx, ak_sr);
                            JS_FreeValue(ctx, ak_sr);
                            if (!ak_is_host) {
                                srHitWalkEmptyRectFallback(ctx, global, win, ak, vx, vy, best);
                            }
                        }
                    }
                    JS_FreeValue(ctx, ak);
                }
                JS_FreeValue(ctx, an);
                continue;
            }
            JS_FreeValue(ctx, an);
        }

        if (fsIsElementHiddenForHit(ctx, win, k)) continue;
        const r = fsCallMethod0(ctx, k, "getBoundingClientRect");
        const hit_k = rectContainsPoint(ctx, r, vx, vy) || (rectIsEmpty(ctx, r) && fsElementHasRenderedContent(ctx, global, k, 0));
        JS_FreeValue(ctx, r);
        if (hit_k) {
            JS_FreeValue(ctx, best.*);
            best.* = JS_DupValue(ctx, k);
            srHitWalkEmptyRectFallback(ctx, global, win, k, vx, vy, best);
        }
    }
}

fn getLowerTagName(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let tv = JS_GetPropertyStr(ctx, el, "localName");
    if (jsIsUndefined(tv) || jsIsNull(tv)) {
        JS_FreeValue(ctx, tv);
        tv = JS_GetPropertyStr(ctx, el, "tagName");
    }
    defer JS_FreeValue(ctx, tv);
    const raw = fsValToAllocSlice(ctx, tv, alloc) orelse return null;
    defer unsafe { alloc.free(raw); }
    return fsAsciiLowerAlloc(alloc, raw);
}

fn getComputedStyleProp(ctx: *JSContext, win: JSValue, el: JSValue, prop: [*c]const u8, alloc: std.mem.Allocator): ([]u8)? {
    const gcs = JS_GetPropertyStr(ctx, win, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return null;
    let args: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&args[0])) };
    if (jsIsException(cs)) {
        fsClearException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return null;
    const pv = JS_GetPropertyStr(ctx, cs, prop);
    defer JS_FreeValue(ctx, pv);
    if (pv.tag != JS_TAG_STRING) return null;
    return fsValToAllocSlice(ctx, pv, alloc);
}

fn fsGetInternalShadowRoot(ctx: *JSContext, el: JSValue): JSValue {
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    let sr = JS_GetPropertyStr(ctx, el, "_shadowRoot");
    if (fsIsShadowRoot(ctx, sr)) return sr;
    JS_FreeValue(ctx, sr);
    sr = JS_GetPropertyStr(ctx, el, "shadowRoot");
    if (fsIsShadowRoot(ctx, sr)) return sr;
    JS_FreeValue(ctx, sr);
    return jsNull();
}

fn fsGetSlotAssignedNodes(ctx: *JSContext, global: JSValue, slot: JSValue): JSValue {
    if (slot.tag != JS_TAG_OBJECT) return jsUndefined();
    const an_fn = JS_GetPropertyStr(ctx, slot, "assignedNodes");
    if (JS_IsFunction(ctx, an_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_Call(ctx, an_fn, slot, 0, @ptrCast(&dummy[0])) };
        JS_FreeValue(ctx, an_fn);
        if (jsIsException(res)) {
            fsClearException(ctx);
            return jsUndefined();
        }
        return res;
    }
    JS_FreeValue(ctx, an_fn);
    const slot_ctor = JS_GetPropertyStr(ctx, global, "HTMLSlotElement");
    defer JS_FreeValue(ctx, slot_ctor);
    if (slot_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, slot_ctor)) {
        const slot_proto = JS_GetPropertyStr(ctx, slot_ctor, "prototype");
        defer JS_FreeValue(ctx, slot_proto);
        if (slot_proto.tag == JS_TAG_OBJECT) {
            const pfn = JS_GetPropertyStr(ctx, slot_proto, "assignedNodes");
            defer JS_FreeValue(ctx, pfn);
            if (JS_IsFunction(ctx, pfn)) {
                let dummy: [1]JSValue = [jsUndefined()];
                const res = unsafe { JS_Call(ctx, pfn, slot, 0, @ptrCast(&dummy[0])) };
                if (jsIsException(res)) {
                    fsClearException(ctx);
                    return jsUndefined();
                }
                return res;
            }
        }
    }
    return jsUndefined();
}

fn fsHasBlockElementChild(ctx: *JSContext, win: JSValue, root: JSValue): bool {
    const alloc = std.heap.c_allocator;
    let kids = JS_GetPropertyStr(ctx, root, "children");
    if (kids.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, root, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    if (kids.tag != JS_TAG_OBJECT) return false;
    const klen = fsGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        defer JS_FreeValue(ctx, k);
        if (fsGetIntProp(ctx, k, "nodeType", 0) != ELEMENT_NODE) continue;
        if (disp := getComputedStyleProp(ctx, win, k, "display", alloc)) {
            defer unsafe { alloc.free(disp); }
            const trimmed = std.mem.trim(u8, disp, " \t\r\n");
            if (std.mem.eql(u8, trimmed, "block") || std.mem.eql(u8, trimmed, "flex") || std.mem.eql(u8, trimmed, "grid") || std.mem.eql(u8, trimmed, "flow-root")) {
                return true;
            }
        }
    }
    return false;
}

fn srHitWalkInlineFallback(ctx: *JSContext, global: JSValue, win: JSValue, root: JSValue, vx: f64, vy: f64, best: *JSValue) {
    const alloc = std.heap.c_allocator;
    let kids = JS_GetPropertyStr(ctx, root, "children");
    if (kids.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, root, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    if (kids.tag != JS_TAG_OBJECT) return;
    const klen = fsGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        defer JS_FreeValue(ctx, k);
        if (fsGetIntProp(ctx, k, "nodeType", 0) != ELEMENT_NODE) continue;
        const ltag = getLowerTagName(ctx, k, alloc) orelse continue;
        defer unsafe { alloc.free(ltag); }
        if (std.mem.eql(u8, ltag, "style") || std.mem.eql(u8, ltag, "script") || std.mem.eql(u8, ltag, "template") || std.mem.eql(u8, ltag, "head") || std.mem.eql(u8, ltag, "title") || std.mem.eql(u8, ltag, "meta") || std.mem.eql(u8, ltag, "link")) continue;
        if (hasInertAttribute(ctx, k)) continue;

        if (std.mem.eql(u8, ltag, "slot")) {
            const an = fsGetSlotAssignedNodes(ctx, global, k);
            const alen = if (an.tag == JS_TAG_OBJECT) fsGetArrayLen(ctx, an) else 0;
            if (alen > 0) {
                let ai: u32 = 0;
                while (ai < alen) : (ai += 1) {
                    const ak = JS_GetPropertyUint32(ctx, an, ai);
                    if (fsGetIntProp(ctx, ak, "nodeType", 0) == ELEMENT_NODE && !hasInertAttribute(ctx, ak)) {
                        JS_FreeValue(ctx, best.*);
                        best.* = JS_DupValue(ctx, ak);
                        const ak_sr = fsGetInternalShadowRoot(ctx, ak);
                        const ak_is_host = fsIsShadowRoot(ctx, ak_sr);
                        JS_FreeValue(ctx, ak_sr);
                        if (!ak_is_host) {
                            srHitWalkInlineFallback(ctx, global, win, ak, vx, vy, best);
                        }
                    }
                    JS_FreeValue(ctx, ak);
                }
                JS_FreeValue(ctx, an);
                continue;
            }
            JS_FreeValue(ctx, an);
            // Fallback content rendered
            JS_FreeValue(ctx, best.*);
            best.* = JS_DupValue(ctx, k);
            srHitWalkInlineFallback(ctx, global, win, k, vx, vy, best);
            continue;
        }

        JS_FreeValue(ctx, best.*);
        best.* = JS_DupValue(ctx, k);
        srHitWalkInlineFallback(ctx, global, win, k, vx, vy, best);
    }
}

fn srHitWalk(ctx: *JSContext, global: JSValue, win: JSValue, root: JSValue, vx: f64, vy: f64, best: *JSValue) {
    const alloc = std.heap.c_allocator;
    let kids = JS_GetPropertyStr(ctx, root, "children");
    if (kids.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, root, "_children");
    }
    if (kids.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, root, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    if (kids.tag != JS_TAG_OBJECT) return;

    const klen = fsGetArrayLen(ctx, kids);
    if (klen == 0) return;

    // Collect children (and sort by CSS order if flex/grid)
    let items = ManagedVec<JSValue>.init(alloc);
    defer {
        for (it of items.items) JS_FreeValue(ctx, it);
    }
    let idx: u32 = 0;
    while (idx < klen) : (idx += 1) {
        items.push(JS_GetPropertyUint32(ctx, kids, idx)) catch {};
    }

    if (fsGetIntProp(ctx, root, "nodeType", 0) == ELEMENT_NODE && klen > 1 && win.tag == JS_TAG_OBJECT) {
        if (disp := getComputedStyleProp(ctx, win, root, "display", alloc)) {
            defer unsafe { alloc.free(disp); }
            const trimmed = std.mem.trim(u8, disp, " \t\r\n");
            if (std.mem.eql(u8, trimmed, "flex") || std.mem.eql(u8, trimmed, "inline-flex") ||
                std.mem.eql(u8, trimmed, "grid") || std.mem.eql(u8, trimmed, "inline-grid")) {
                // Insertion sort by CSS order (stable)
                const orders = unsafe { alloc.alloc(f64, items.items.len) } catch null;
                if (orders != null) {
                    let ord_arr = orders.?;
                    defer unsafe { alloc.free(ord_arr); }
                    let oi: usize = 0;
                    while (oi < items.items.len) : (oi += 1) {
                        let o_val: f64 = 0.0;
                        if (fsGetIntProp(ctx, items.items[oi], "nodeType", 0) == ELEMENT_NODE) {
                            if (os := getComputedStyleProp(ctx, win, items.items[oi], "order", alloc)) {
                                defer unsafe { alloc.free(os); }
                                o_val = std.fmt.parseFloat(f64, os) catch 0.0;
                            }
                        }
                        ord_arr[oi] = o_val;
                    }
                    let si: usize = 1;
                    while (si < items.items.len) : (si += 1) {
                        const key_v = items.items[si];
                        const key_o = ord_arr[si];
                        let sj: usize = si;
                        while (sj > 0 && ord_arr[sj - 1] > key_o) {
                            items.items[sj] = items.items[sj - 1];
                            ord_arr[sj] = ord_arr[sj - 1];
                            sj -= 1;
                        }
                        items.items[sj] = key_v;
                        ord_arr[sj] = key_o;
                    }
                }
            }
        }
    }

    for (k of items.items) {
        if (fsGetIntProp(ctx, k, "nodeType", 0) != ELEMENT_NODE) continue;
        const ltag = getLowerTagName(ctx, k, alloc) orelse continue;
        defer unsafe { alloc.free(ltag); }
        if (std.mem.eql(u8, ltag, "style") || std.mem.eql(u8, ltag, "script") || std.mem.eql(u8, ltag, "template") || std.mem.eql(u8, ltag, "head") || std.mem.eql(u8, ltag, "title") || std.mem.eql(u8, ltag, "meta") || std.mem.eql(u8, ltag, "link")) continue;
        if (hasInertAttribute(ctx, k)) continue;

        if (std.mem.eql(u8, ltag, "slot")) {
            const an = fsGetSlotAssignedNodes(ctx, global, k);
            const alen = if (an.tag == JS_TAG_OBJECT) fsGetArrayLen(ctx, an) else 0;
            if (alen > 0) {
                let ai: u32 = 0;
                while (ai < alen) : (ai += 1) {
                    const ak = JS_GetPropertyUint32(ctx, an, ai);
                    if (fsGetIntProp(ctx, ak, "nodeType", 0) == ELEMENT_NODE && !hasInertAttribute(ctx, ak) && !fsIsElementHiddenForHit(ctx, win, ak)) {
                        const ar = fsCallMethod0(ctx, ak, "getBoundingClientRect");
                        const hit_ak = rectContainsPoint(ctx, ar, vx, vy) || (rectIsEmpty(ctx, ar) && best.*.tag == JS_TAG_OBJECT && fsElementHasRenderedContent(ctx, global, ak, 0));
                        if (hit_ak) {
                            JS_FreeValue(ctx, best.*);
                            best.* = JS_DupValue(ctx, ak);
                        }
                        JS_FreeValue(ctx, ar);
                        const ak_sr = fsGetInternalShadowRoot(ctx, ak);
                        const ak_is_host = fsIsShadowRoot(ctx, ak_sr);
                        JS_FreeValue(ctx, ak_sr);
                        if (!ak_is_host) {
                            srHitWalk(ctx, global, win, ak, vx, vy, best);
                        }
                    }
                    JS_FreeValue(ctx, ak);
                }
                JS_FreeValue(ctx, an);
                continue;
            }
            JS_FreeValue(ctx, an);
            // No assignedNodes -> fallback content is rendered; fall through to test <slot> and its fallback children.
        }

        let pe_none = false;
        let vis_hidden = false;
        let disp_none = false;
        if (win.tag == JS_TAG_OBJECT) {
            const gcs = JS_GetPropertyStr(ctx, win, "getComputedStyle");
            if (JS_IsFunction(ctx, gcs)) {
                let args: [1]JSValue = [k];
                const cs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&args[0])) };
                if (jsIsException(cs)) {
                    fsClearException(ctx);
                } else if (cs.tag == JS_TAG_OBJECT) {
                    const pe_v = JS_GetPropertyStr(ctx, cs, "pointerEvents");
                    const vis_v = JS_GetPropertyStr(ctx, cs, "visibility");
                    const disp_v = JS_GetPropertyStr(ctx, cs, "display");
                    if (s := fsValToAllocSlice(ctx, pe_v, alloc)) {
                        pe_none = std.mem.eql(u8, s, "none");
                        unsafe { alloc.free(s); }
                    }
                    if (s := fsValToAllocSlice(ctx, vis_v, alloc)) {
                        vis_hidden = std.mem.eql(u8, s, "hidden");
                        unsafe { alloc.free(s); }
                    }
                    if (s := fsValToAllocSlice(ctx, disp_v, alloc)) {
                        disp_none = std.mem.eql(u8, s, "none");
                        unsafe { alloc.free(s); }
                    }
                    JS_FreeValue(ctx, pe_v);
                    JS_FreeValue(ctx, vis_v);
                    JS_FreeValue(ctx, disp_v);
                }
                JS_FreeValue(ctx, cs);
            }
            JS_FreeValue(ctx, gcs);
        }
        if (disp_none) continue;

        const r = fsCallMethod0(ctx, k, "getBoundingClientRect");
        if (rectContainsPoint(ctx, r, vx, vy) && !pe_none && !vis_hidden) {
            JS_FreeValue(ctx, best.*);
            best.* = JS_DupValue(ctx, k);
        }
        JS_FreeValue(ctx, r);

        const pseudo_fn = JS_GetPropertyStr(ctx, global, "__capsurf_getPseudoHitRect");
        if (JS_IsFunction(ctx, pseudo_fn)) {
            const before_s = jsNewString(ctx, "::before");
            let b_args: [2]JSValue = [k, before_s];
            const pb = unsafe { JS_Call(ctx, pseudo_fn, global, 2, @ptrCast(&b_args[0])) };
            JS_FreeValue(ctx, before_s);
            if (rectContainsPoint(ctx, pb, vx, vy)) {
                JS_FreeValue(ctx, best.*);
                best.* = JS_DupValue(ctx, k);
            }
            JS_FreeValue(ctx, pb);

            const after_s = jsNewString(ctx, "::after");
            let a_args: [2]JSValue = [k, after_s];
            const pa = unsafe { JS_Call(ctx, pseudo_fn, global, 2, @ptrCast(&a_args[0])) };
            JS_FreeValue(ctx, after_s);
            if (rectContainsPoint(ctx, pa, vx, vy)) {
                JS_FreeValue(ctx, best.*);
                best.* = JS_DupValue(ctx, k);
            }
            JS_FreeValue(ctx, pa);
        }
        JS_FreeValue(ctx, pseudo_fn);

        srHitWalk(ctx, global, win, k, vx, vy, best);
    }
}

fn fsHasObjProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const v = JS_GetPropertyStr(ctx, obj, name);
    const ok = v.tag == JS_TAG_OBJECT;
    JS_FreeValue(ctx, v);
    return ok;
}

fn fsIsShadowRoot(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    if (getShadowRootData(val) != null) return true;
    if (fsGetIntProp(ctx, val, "nodeType", 0) != DOCUMENT_FRAGMENT_NODE) return false;
    return fsHasObjProp(ctx, val, "host");
}

fn fsIsShadowIncludingInclusiveAncestor(ctx: *JSContext, candidate_root: JSValue, target: JSValue): bool {
    let cur = JS_DupValue(ctx, target);
    while (cur.tag == JS_TAG_OBJECT) {
        if (fsStrictEq(cur, candidate_root)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const r = fsCallMethod0(ctx, cur, "getRootNode");
        if (fsStrictEq(r, candidate_root)) {
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, cur);
            return true;
        }
        if (fsIsShadowRoot(ctx, r)) {
            const h = JS_GetPropertyStr(ctx, r, "host");
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, cur);
            cur = h;
            continue;
        }
        JS_FreeValue(ctx, r);
        break;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn fsRetargetToContext(ctx: *JSContext, node: JSValue, context_root: JSValue): JSValue {
    if (node.tag != JS_TAG_OBJECT) return JS_DupValue(ctx, node);
    let a = JS_DupValue(ctx, node);
    while (a.tag == JS_TAG_OBJECT) {
        const root = fsCallMethod0(ctx, a, "getRootNode");
        if (!fsIsShadowRoot(ctx, root)) {
            JS_FreeValue(ctx, root);
            return a;
        }
        if (fsIsShadowIncludingInclusiveAncestor(ctx, root, context_root)) {
            JS_FreeValue(ctx, root);
            return a;
        }
        const h = JS_GetPropertyStr(ctx, root, "host");
        JS_FreeValue(ctx, root);
        JS_FreeValue(ctx, a);
        a = h;
    }
    return a;
}

fn fsCallDocElementFromPoint(ctx: *JSContext, global: JSValue, vx: f64, vy: f64): JSValue {
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return jsNull();
    const efp = JS_GetPropertyStr(ctx, doc, "elementFromPoint");
    defer JS_FreeValue(ctx, efp);
    if (!JS_IsFunction(ctx, efp)) return jsNull();
    let args: [2]JSValue = [jsFloat(vx), jsFloat(vy)];
    const res = unsafe { JS_Call(ctx, efp, doc, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        fsClearException(ctx);
        return jsNull();
    }
    return res;
}

@c fn qjs_sr_element_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const x_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const y_v = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let vx: f64 = 0.0;
    let vy: f64 = 0.0;
    if (JS_ToFloat64(ctx, &vx, x_v) != 0 || JS_ToFloat64(ctx, &vy, y_v) != 0) return jsNull();
    if (std.math.isNan(vx) || std.math.isNan(vy)) return jsNull();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const conn_v = JS_GetPropertyStr(ctx, this_val, "isConnected");
    const is_connected = jsToBool(ctx, conn_v);
    JS_FreeValue(ctx, conn_v);
    if (!is_connected) {
        const doc_hit = fsCallDocElementFromPoint(ctx, global, vx, vy);
        const retargeted = fsRetargetToContext(ctx, doc_hit, this_val);
        JS_FreeValue(ctx, doc_hit);
        return retargeted;
    }

    const host = JS_GetPropertyStr(ctx, this_val, "host");
    defer JS_FreeValue(ctx, host);
    if (host.tag == JS_TAG_OBJECT && isElementInert(ctx, host)) {
        const parent_root = fsCallMethod0(ctx, host, "getRootNode");
        defer JS_FreeValue(ctx, parent_root);
        if (parent_root.tag == JS_TAG_OBJECT && !fsStrictEq(parent_root, this_val)) {
            const efp = JS_GetPropertyStr(ctx, parent_root, "elementFromPoint");
            if (JS_IsFunction(ctx, efp)) {
                let args: [2]JSValue = [jsFloat(vx), jsFloat(vy)];
                const res = unsafe { JS_Call(ctx, efp, parent_root, 2, @ptrCast(&args[0])) };
                JS_FreeValue(ctx, efp);
                const retargeted = fsRetargetToContext(ctx, res, this_val);
                JS_FreeValue(ctx, res);
                return retargeted;
            }
            JS_FreeValue(ctx, efp);
        }
        const doc_hit = fsCallDocElementFromPoint(ctx, global, vx, vy);
        const retargeted = fsRetargetToContext(ctx, doc_hit, this_val);
        JS_FreeValue(ctx, doc_hit);
        return retargeted;
    }

    const win = JS_GetPropertyStr(ctx, global, "window");
    defer JS_FreeValue(ctx, win);

    let best = jsNull();
    srHitWalk(ctx, global, win, this_val, vx, vy, &best);

    if (best.tag != JS_TAG_OBJECT && host.tag == JS_TAG_OBJECT) {
        if (!hasInertAttribute(ctx, host)) {
            const hr = fsCallMethod0(ctx, host, "getBoundingClientRect");
            const hit_host = rectContainsPoint(ctx, hr, vx, vy);
            JS_FreeValue(ctx, hr);
            if (hit_host) {
                srHitWalkEmptyRectFallback(ctx, global, win, this_val, vx, vy, &best);
                if (best.tag == JS_TAG_OBJECT) {
                    const retargeted_er = fsRetargetToContext(ctx, best, this_val);
                    JS_FreeValue(ctx, best);
                    return retargeted_er;
                }
                const alloc = std.heap.c_allocator;
                let host_inline = false;
                if (hdisp := getComputedStyleProp(ctx, win, host, "display", alloc)) {
                    host_inline = std.mem.eql(u8, std.mem.trim(u8, hdisp, " \t\r\n"), "inline");
                    unsafe { alloc.free(hdisp); }
                }
                if (host_inline && fsHasBlockElementChild(ctx, win, this_val)) {
                    srHitWalkInlineFallback(ctx, global, win, this_val, vx, vy, &best);
                    if (best.tag == JS_TAG_OBJECT) {
                        const retargeted_ib = fsRetargetToContext(ctx, best, this_val);
                        JS_FreeValue(ctx, best);
                        return retargeted_ib;
                    }
                }
                JS_FreeValue(ctx, best);
                return JS_DupValue(ctx, host);
            }
        }
        const parent_root = fsCallMethod0(ctx, host, "getRootNode");
        defer JS_FreeValue(ctx, parent_root);
        if (parent_root.tag == JS_TAG_OBJECT && !fsStrictEq(parent_root, this_val)) {
            const efp = JS_GetPropertyStr(ctx, parent_root, "elementFromPoint");
            if (JS_IsFunction(ctx, efp)) {
                let args: [2]JSValue = [jsFloat(vx), jsFloat(vy)];
                const res = unsafe { JS_Call(ctx, efp, parent_root, 2, @ptrCast(&args[0])) };
                JS_FreeValue(ctx, efp);
                if (fsStrictEq(res, host)) {
                    srHitWalkEmptyRectFallback(ctx, global, win, this_val, vx, vy, &best);
                    if (best.tag == JS_TAG_OBJECT) {
                        JS_FreeValue(ctx, res);
                        const retargeted_er2 = fsRetargetToContext(ctx, best, this_val);
                        JS_FreeValue(ctx, best);
                        return retargeted_er2;
                    }
                }
                JS_FreeValue(ctx, best);
                const retargeted = fsRetargetToContext(ctx, res, this_val);
                JS_FreeValue(ctx, res);
                return retargeted;
            }
            JS_FreeValue(ctx, efp);
        }
        JS_FreeValue(ctx, best);
        const doc_hit = fsCallDocElementFromPoint(ctx, global, vx, vy);
        if (fsStrictEq(doc_hit, host)) {
            let best2 = jsNull();
            srHitWalkEmptyRectFallback(ctx, global, win, this_val, vx, vy, &best2);
            if (best2.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, doc_hit);
                const retargeted_er3 = fsRetargetToContext(ctx, best2, this_val);
                JS_FreeValue(ctx, best2);
                return retargeted_er3;
            }
            JS_FreeValue(ctx, best2);
        }
        const retargeted = fsRetargetToContext(ctx, doc_hit, this_val);
        JS_FreeValue(ctx, doc_hit);
        return retargeted;
    }

    const retargeted = fsRetargetToContext(ctx, best, this_val);
    JS_FreeValue(ctx, best);
    return retargeted;
}

fn fsFindSlotForNodeWalk(ctx: *JSContext, global: JSValue, root: JSValue, target: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let kids = JS_GetPropertyStr(ctx, root, "children");
    if (kids.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, root, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    if (kids.tag != JS_TAG_OBJECT) return jsNull();
    const klen = fsGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        if (fsGetIntProp(ctx, k, "nodeType", 0) == ELEMENT_NODE) {
            if (ltag := getLowerTagName(ctx, k, alloc)) {
                const is_slot = std.mem.eql(u8, ltag, "slot");
                unsafe { alloc.free(ltag); }
                if (is_slot) {
                    const an = fsGetSlotAssignedNodes(ctx, global, k);
                    if (an.tag == JS_TAG_OBJECT) {
                        const alen = fsGetArrayLen(ctx, an);
                        let ai: u32 = 0;
                        while (ai < alen) : (ai += 1) {
                            const ak = JS_GetPropertyUint32(ctx, an, ai);
                            const eq = fsStrictEq(ak, target);
                            JS_FreeValue(ctx, ak);
                            if (eq) {
                                JS_FreeValue(ctx, an);
                                return k;
                            }
                        }
                    }
                    JS_FreeValue(ctx, an);
                }
            }
            const sub = fsFindSlotForNodeWalk(ctx, global, k, target);
            if (sub.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, k);
                return sub;
            }
            JS_FreeValue(ctx, sub);
        }
        JS_FreeValue(ctx, k);
    }
    return jsNull();
}

fn fsFindAssignedSlotInternal(ctx: *JSContext, global: JSValue, node: JSValue, context_root: JSValue): JSValue {
    const open_slot = JS_GetPropertyStr(ctx, node, "assignedSlot");
    if (open_slot.tag == JS_TAG_OBJECT) return open_slot;
    JS_FreeValue(ctx, open_slot);

    const pn = JS_GetPropertyStr(ctx, node, "parentNode");
    defer JS_FreeValue(ctx, pn);
    if (pn.tag != JS_TAG_OBJECT) return jsNull();
    const sr = fsGetInternalShadowRoot(ctx, pn);
    defer JS_FreeValue(ctx, sr);
    if (!fsIsShadowRoot(ctx, sr)) return jsNull();
    if (!fsIsShadowIncludingInclusiveAncestor(ctx, sr, context_root)) return jsNull();
    return fsFindSlotForNodeWalk(ctx, global, sr, node);
}

@c fn qjs_sr_elements_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const out = JS_NewArray(ctx);
    const x_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const y_v = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let cur = fsCallMethod2(ctx, this_val, "elementFromPoint", x_v, y_v);
    if (jsIsException(cur)) {
        JS_FreeValue(ctx, out);
        return cur;
    }
    while (cur.tag == JS_TAG_OBJECT) {
        if (fsGetIntProp(ctx, cur, "nodeType", 0) == ELEMENT_NODE) {
            fsArrayPush(ctx, out, cur);
        }
        const assigned_slot = fsFindAssignedSlotInternal(ctx, global, cur, this_val);
        if (assigned_slot.tag == JS_TAG_OBJECT) {
            let slot_cur = assigned_slot;
            while (slot_cur.tag == JS_TAG_OBJECT) {
                if (fsGetIntProp(ctx, slot_cur, "nodeType", 0) == ELEMENT_NODE) {
                    if (ltag := getLowerTagName(ctx, slot_cur, alloc)) {
                        const is_slot = std.mem.eql(u8, ltag, "slot");
                        unsafe { alloc.free(ltag); }
                        if (!is_slot) fsArrayPush(ctx, out, slot_cur);
                    }
                }
                let next_slot = fsFindAssignedSlotInternal(ctx, global, slot_cur, this_val);
                if (next_slot.tag != JS_TAG_OBJECT) {
                    JS_FreeValue(ctx, next_slot);
                    next_slot = JS_GetPropertyStr(ctx, slot_cur, "parentNode");
                }
                if (next_slot.tag != JS_TAG_OBJECT) {
                    JS_FreeValue(ctx, next_slot);
                    next_slot = JS_GetPropertyStr(ctx, slot_cur, "parentElement");
                }
                if (next_slot.tag == JS_TAG_OBJECT && fsGetIntProp(ctx, next_slot, "nodeType", 0) == DOCUMENT_FRAGMENT_NODE) {
                    const h = JS_GetPropertyStr(ctx, next_slot, "host");
                    JS_FreeValue(ctx, next_slot);
                    next_slot = h;
                }
                JS_FreeValue(ctx, slot_cur);
                slot_cur = next_slot;
            }
            JS_FreeValue(ctx, cur);
            break;
        }
        JS_FreeValue(ctx, assigned_slot);

        let next = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentElement");
        }
        if (next.tag == JS_TAG_OBJECT && fsGetIntProp(ctx, next, "nodeType", 0) == DOCUMENT_FRAGMENT_NODE) {
            const h = JS_GetPropertyStr(ctx, next, "host");
            JS_FreeValue(ctx, next);
            next = h;
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    return out;
}

// ============================================================================
// getHTMLImpl & ShadowRoot.prototype.getHTML
// ============================================================================

fn isVoidHtmlTag(tag: []const u8): bool {
    const void_tags: [18][]const u8 = [
        "area", "base", "basefont", "bgsound", "br", "col", "embed", "frame",
        "hr", "img", "input", "keygen", "link", "meta", "param", "source",
        "track", "wbr",
    ];
    for (vt of void_tags) {
        if (std.mem.eql(u8, tag, vt)) return true;
    }
    return false;
}

fn appendEscapedHtmlText(alloc: std.mem.Allocator, out: *OwnedBytes, s: []const u8) {
    * = alloc;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const b = s[i];
        if (b == '&') {
            out.appendSlice("&amp;") catch {};
        } else if (b == '<') {
            out.appendSlice("&lt;") catch {};
        } else if (b == '>') {
            out.appendSlice("&gt;") catch {};
        } else if (b == 0xC2 && i + 1 < s.len && s[i + 1] == 0xA0) {
            out.appendSlice("&nbsp;") catch {};
            i += 1;
        } else {
            out.appendByte(b) catch {};
        }
    }
}

fn appendEscapedHtmlAttr(alloc: std.mem.Allocator, out: *OwnedBytes, s: []const u8) {
    * = alloc;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const b = s[i];
        if (b == '&') {
            out.appendSlice("&amp;") catch {};
        } else if (b == '"') {
            out.appendSlice("&quot;") catch {};
        } else if (b == 0xC2 && i + 1 < s.len && s[i + 1] == 0xA0) {
            out.appendSlice("&nbsp;") catch {};
            i += 1;
        } else {
            out.appendByte(b) catch {};
        }
    }
}

fn getHtmlNodeKids(ctx: *JSContext, node: JSValue): JSValue {
    const out = JS_NewArray(ctx);
    let c = JS_GetPropertyStr(ctx, node, "firstChild");
    if (c.tag == JS_TAG_OBJECT) {
        let guard: i32 = 0;
        while (c.tag == JS_TAG_OBJECT && guard < 100000) : (guard += 1) {
            fsArrayPush(ctx, out, c);
            const next = JS_GetPropertyStr(ctx, c, "nextSibling");
            JS_FreeValue(ctx, c);
            c = next;
        }
        JS_FreeValue(ctx, c);
        return out;
    }
    JS_FreeValue(ctx, c);

    const ch = JS_GetPropertyStr(ctx, node, "_children");
    if (JS_IsArray(ch) && fsGetArrayLen(ctx, ch) > 0) {
        JS_FreeValue(ctx, out);
        return ch;
    }
    JS_FreeValue(ctx, ch);

    const cn = JS_GetPropertyStr(ctx, node, "childNodes");
    if (cn.tag == JS_TAG_OBJECT && fsGetArrayLen(ctx, cn) > 0) {
        JS_FreeValue(ctx, out);
        return cn;
    }
    JS_FreeValue(ctx, cn);
    return out;
}

fn shouldSerializeShadowRoot(ctx: *JSContext, sr: JSValue, serializable_sr: bool, sr_set: JSValue): bool {
    if (sr.tag != JS_TAG_OBJECT) return false;
    if (serializable_sr) {
        const ser_v = JS_GetPropertyStr(ctx, sr, "serializable");
        const is_ser = jsToBool(ctx, ser_v);
        JS_FreeValue(ctx, ser_v);
        if (is_ser) return true;
    }
    if (sr_set.tag == JS_TAG_OBJECT) {
        const has_res = fsCallMethod1(ctx, sr_set, "has", sr);
        const has_b = jsToBool(ctx, has_res);
        JS_FreeValue(ctx, has_res);
        if (has_b) return true;
    }
    return false;
}

fn appendShadowRootTemplateOpen(ctx: *JSContext, alloc: std.mem.Allocator, out: *OwnedBytes, sr: JSValue) {
    out.appendSlice("<template shadowrootmode=\"") catch {};
    const mode_v = JS_GetPropertyStr(ctx, sr, "mode");
    defer JS_FreeValue(ctx, mode_v);
    if (mode_v.tag == JS_TAG_STRING) {
        if (ms := fsValToAllocSlice(ctx, mode_v, alloc)) {
            out.appendSlice(ms) catch {};
            unsafe { alloc.free(ms); }
        } else {
            out.appendSlice("open") catch {};
        }
    } else {
        out.appendSlice("open") catch {};
    }
    out.appendByte('"') catch {};

    const df_v = JS_GetPropertyStr(ctx, sr, "delegatesFocus");
    if (jsToBool(ctx, df_v)) out.appendSlice(" shadowrootdelegatesfocus=\"\"") catch {};
    JS_FreeValue(ctx, df_v);

    const ser_v = JS_GetPropertyStr(ctx, sr, "serializable");
    if (jsToBool(ctx, ser_v)) out.appendSlice(" shadowrootserializable=\"\"") catch {};
    JS_FreeValue(ctx, ser_v);

    const clo_v = JS_GetPropertyStr(ctx, sr, "clonable");
    if (jsToBool(ctx, clo_v)) out.appendSlice(" shadowrootclonable=\"\"") catch {};
    JS_FreeValue(ctx, clo_v);

    out.appendByte('>') catch {};
}

fn serializeChildrenHtml(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    out: *OwnedBytes,
    node: JSValue,
    serializable_sr: bool,
    sr_set: JSValue,
) {
    const kids = getHtmlNodeKids(ctx, node);
    defer JS_FreeValue(ctx, kids);
    const klen = fsGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, kids, i);
        defer JS_FreeValue(ctx, ch);
        if (ch.tag != JS_TAG_OBJECT) continue;
        const nt = fsGetIntProp(ctx, ch, "nodeType", 0);
        if (nt == ELEMENT_NODE) {
            const tag = getLowerTagName(ctx, ch, alloc) orelse continue;
            defer unsafe { alloc.free(tag); }

            out.appendByte('<') catch {};
            out.appendSlice(tag) catch {};

            const attrs = JS_GetPropertyStr(ctx, ch, "attributes");
            if (attrs.tag == JS_TAG_OBJECT) {
                const alen = fsGetArrayLen(ctx, attrs);
                let ai: u32 = 0;
                while (ai < alen) : (ai += 1) {
                    const a = JS_GetPropertyUint32(ctx, attrs, ai);
                    if (a.tag == JS_TAG_OBJECT) {
                        const aname_v = JS_GetPropertyStr(ctx, a, "name");
                        const aval_v = JS_GetPropertyStr(ctx, a, "value");
                        if (aname := fsValToAllocSlice(ctx, aname_v, alloc)) {
                            out.appendByte(' ') catch {};
                            out.appendSlice(aname) catch {};
                            out.appendSlice("=\"") catch {};
                            if (!jsIsNull(aval_v) && !jsIsUndefined(aval_v)) {
                                if (aval := fsValToAllocSlice(ctx, aval_v, alloc)) {
                                    appendEscapedHtmlAttr(alloc, out, aval);
                                    unsafe { alloc.free(aval); }
                                }
                            }
                            out.appendByte('"') catch {};
                            unsafe { alloc.free(aname); }
                        }
                        JS_FreeValue(ctx, aname_v);
                        JS_FreeValue(ctx, aval_v);
                    }
                    JS_FreeValue(ctx, a);
                }
            }
            JS_FreeValue(ctx, attrs);
            out.appendByte('>') catch {};

            if (!isVoidHtmlTag(tag)) {
                const sr = JS_GetPropertyStr(ctx, ch, "_shadowRoot");
                if (shouldSerializeShadowRoot(ctx, sr, serializable_sr, sr_set)) {
                    appendShadowRootTemplateOpen(ctx, alloc, out, sr);
                    serializeChildrenHtml(ctx, alloc, out, sr, serializable_sr, sr_set);
                    out.appendSlice("</template>") catch {};
                }
                JS_FreeValue(ctx, sr);

                if (std.mem.eql(u8, tag, "template")) {
                    const content = JS_GetPropertyStr(ctx, ch, "content");
                    if (content.tag == JS_TAG_OBJECT) {
                        serializeChildrenHtml(ctx, alloc, out, content, serializable_sr, sr_set);
                    } else {
                        serializeChildrenHtml(ctx, alloc, out, ch, serializable_sr, sr_set);
                    }
                    JS_FreeValue(ctx, content);
                } else {
                    serializeChildrenHtml(ctx, alloc, out, ch, serializable_sr, sr_set);
                }
                out.appendSlice("</") catch {};
                out.appendSlice(tag) catch {};
                out.appendByte('>') catch {};
            }
        } else if (nt == TEXT_NODE) {
            let txt = JS_GetPropertyStr(ctx, ch, "data");
            if (jsIsUndefined(txt)) {
                JS_FreeValue(ctx, txt);
                txt = JS_GetPropertyStr(ctx, ch, "textContent");
            }
            if (txt.tag == JS_TAG_STRING) {
                if (s := fsValToAllocSlice(ctx, txt, alloc)) {
                    appendEscapedHtmlText(alloc, out, s);
                    unsafe { alloc.free(s); }
                }
            }
            JS_FreeValue(ctx, txt);
        } else if (nt == COMMENT_NODE) {
            out.appendSlice("<!--") catch {};
            let cdata = JS_GetPropertyStr(ctx, ch, "data");
            if (jsIsUndefined(cdata)) {
                JS_FreeValue(ctx, cdata);
                cdata = JS_GetPropertyStr(ctx, ch, "textContent");
            }
            if (cdata.tag == JS_TAG_STRING) {
                if (s := fsValToAllocSlice(ctx, cdata, alloc)) {
                    out.appendSlice(s) catch {};
                    unsafe { alloc.free(s); }
                }
            }
            JS_FreeValue(ctx, cdata);
            out.appendSlice("-->") catch {};
        } else if (nt == PROCESSING_INSTRUCTION_NODE) {
            out.appendSlice("<?") catch {};
            const targ = JS_GetPropertyStr(ctx, ch, "target");
            const data = JS_GetPropertyStr(ctx, ch, "data");
            if (targ.tag == JS_TAG_STRING) {
                if (s := fsValToAllocSlice(ctx, targ, alloc)) {
                    out.appendSlice(s) catch {};
                    unsafe { alloc.free(s); }
                }
            }
            out.appendByte(' ') catch {};
            if (data.tag == JS_TAG_STRING) {
                if (s := fsValToAllocSlice(ctx, data, alloc)) {
                    out.appendSlice(s) catch {};
                    unsafe { alloc.free(s); }
                }
            }
            JS_FreeValue(ctx, targ);
            JS_FreeValue(ctx, data);
            out.appendSlice("?>") catch {};
        }
    }
}

fn getHtmlImplNative(ctx: *JSContext, node: JSValue, options: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let serializable_sr = false;
    let sr_set = jsNull();
    defer JS_FreeValue(ctx, sr_set);

    if (options.tag == JS_TAG_OBJECT) {
        const ssr_v = JS_GetPropertyStr(ctx, options, "serializableShadowRoots");
        serializable_sr = jsToBool(ctx, ssr_v);
        JS_FreeValue(ctx, ssr_v);

        const srs_v = JS_GetPropertyStr(ctx, options, "shadowRoots");
        defer JS_FreeValue(ctx, srs_v);
        if (!jsIsNull(srs_v) && !jsIsUndefined(srs_v)) {
            const global = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global);
            const set_ctor = JS_GetPropertyStr(ctx, global, "Set");
            defer JS_FreeValue(ctx, set_ctor);
            if (JS_IsFunction(ctx, set_ctor)) {
                let args: [1]JSValue = [srs_v];
                sr_set = unsafe { JS_CallConstructor(ctx, set_ctor, 1, @ptrCast(&args[0])) };
                if (jsIsException(sr_set)) return sr_set;
            }
        }
    }

    let out = OwnedBytes.init(alloc);

    if (node.tag == JS_TAG_OBJECT && fsGetIntProp(ctx, node, "nodeType", 0) == ELEMENT_NODE) {
        const sr = JS_GetPropertyStr(ctx, node, "_shadowRoot");
        if (shouldSerializeShadowRoot(ctx, sr, serializable_sr, sr_set)) {
            appendShadowRootTemplateOpen(ctx, alloc, &out, sr);
            serializeChildrenHtml(ctx, alloc, &out, sr, serializable_sr, sr_set);
            out.appendSlice("</template>") catch {};
        }
        JS_FreeValue(ctx, sr);
    }
    if (node.tag == JS_TAG_OBJECT) {
        serializeChildrenHtml(ctx, alloc, &out, node, serializable_sr, sr_set);
    }
    return jsNewString(ctx, out.items);
}

@c fn qjs_get_html_impl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const node = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const opts = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    return getHtmlImplNative(ctx, node, opts);
}

fn fsFindElementById(ctx: *JSContext, parent: JSValue, target_id: []const u8): JSValue {
    if (target_id.len == 0) return jsNull();
    let cur = JS_GetPropertyStr(ctx, parent, "firstChild");
    let guard: u32 = 0;
    while (guard < 100000) : (guard += 1) {
        if (jsIsException(cur)) {
            fsClearException(ctx);
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        if (!fsIsNode(ctx, cur)) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        const nt = fsGetIntProp(ctx, cur, "nodeType", 0);
        if (nt == 1) {
            const id_val = JS_GetPropertyStr(ctx, cur, "id");
            if (!jsIsException(id_val)) {
                let id_len: usize = 0;
                const id_ptr = JS_ToCStringLen2(ctx, &id_len, id_val, 0);
                if (id_ptr != null) {
                    const id_s = unsafe { id_ptr.?[0..id_len] };
                    const matched = std.mem.eql(u8, id_s, target_id);
                    JS_FreeCString(ctx, id_ptr);
                    if (matched) {
                        JS_FreeValue(ctx, id_val);
                        return cur;
                    }
                }
            } else {
                fsClearException(ctx);
            }
            JS_FreeValue(ctx, id_val);
            const child_hit = fsFindElementById(ctx, cur, target_id);
            if (fsIsNode(ctx, child_hit)) {
                JS_FreeValue(ctx, cur);
                return child_hit;
            }
            JS_FreeValue(ctx, child_hit);
        }
        const nxt = JS_GetPropertyStr(ctx, cur, "nextSibling");
        JS_FreeValue(ctx, cur);
        cur = nxt;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

@c fn qjs_df_get_element_by_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!fsRequireDocumentFragmentBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getElementById' on 'DocumentFragment': 1 argument required, but only 0 present.");
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const id_s = unsafe { ptr.?[0..len] };
    return fsFindElementById(ctx, this_val, id_s);
}

@c fn qjs_sr_get_element_by_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const id_s = unsafe { ptr.?[0..len] };
    return fsFindElementById(ctx, this_val, id_s);
}

@c fn qjs_sr_get_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const opts = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return getHtmlImplNative(ctx, this_val, opts);
}

// ============================================================================
// CaretPosition & Document.prototype.caretPositionFromPoint (with shadowRoots)
// ============================================================================

@c fn qjs_caret_position_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_sr_set_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setHTML' on 'ShadowRoot': 1 argument required, but only 0 present.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const html_impl = JS_GetPropertyStr(ctx, global, "__capsurf_setHTMLImpl");
    if (JS_IsFunction(ctx, html_impl)) {
        const opts = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
        let args: [3]JSValue = [this_val, unsafe { argv[0] }, opts];
        const r = unsafe { JS_Call(ctx, html_impl, global, 3, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, html_impl);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    JS_FreeValue(ctx, html_impl);
    const val = unsafe { argv[0] };
    * = JS_SetPropertyStr(ctx, this_val, "innerHTML", JS_DupValue(ctx, val));
    return jsUndefined();
}

@c fn qjs_sr_set_html_unsafe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = getShadowRootData(this_val) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setHTMLUnsafe' on 'ShadowRoot': 1 argument required, but only 0 present.");
    }
    const val = unsafe { argv[0] };
    const checked_v = ttRequireHtml(ctx, val, "ShadowRoot setHTMLUnsafe");
    if (jsIsException(checked_v)) return jsException();
    defer JS_FreeValue(ctx, checked_v);
    const prev_bypass = ttSetBypassInnerHtmlCheck(true);
    const set_ret = JS_SetPropertyStr(ctx, this_val, "innerHTML", JS_DupValue(ctx, checked_v));
    * = ttSetBypassInnerHtmlCheck(prev_bypass);
    if (set_ret < 0) return jsException();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const proc_fn = JS_GetPropertyStr(ctx, global, "__capsurf_processSubtreeTemplates");
    defer JS_FreeValue(ctx, proc_fn);
    if (JS_IsFunction(ctx, proc_fn)) {
        let args: [1]JSValue = [this_val];
        const r = unsafe { JS_Call(ctx, proc_fn, global, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_fs_caret_pos_get_client_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const cached_rect = JS_GetPropertyStr(ctx, this_val, "__caretRect");
    if (cached_rect.tag == JS_TAG_OBJECT) {
        return cached_rect;
    }
    JS_FreeValue(ctx, cached_rect);
    const rng = JS_GetPropertyStr(ctx, this_val, "__range");
    if (rng.tag == JS_TAG_OBJECT) {
        const fn_v = JS_GetPropertyStr(ctx, rng, "getBoundingClientRect");
        if (JS_IsFunction(ctx, fn_v)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, fn_v, rng, 0, @ptrCast(&dummy[0])) };
            JS_FreeValue(ctx, fn_v);
            JS_FreeValue(ctx, rng);
            if (!jsIsException(r)) return r;
            fsClearException(ctx);
        } else {
            JS_FreeValue(ctx, fn_v);
        }
    }
    JS_FreeValue(ctx, rng);

    const onode = JS_GetPropertyStr(ctx, this_val, "offsetNode");
    defer JS_FreeValue(ctx, onode);
    const off = fsGetIntProp(ctx, this_val, "offset", 0);
    if (onode.tag == JS_TAG_OBJECT) {
        const doc_v = JS_GetPropertyStr(ctx, onode, "ownerDocument");
        if (doc_v.tag == JS_TAG_OBJECT) {
            const r_obj = fsCallMethod0(ctx, doc_v, "createRange");
            if (r_obj.tag == JS_TAG_OBJECT) {
                const ss = fsCallMethod2(ctx, r_obj, "setStart", onode, jsInt(off));
                JS_FreeValue(ctx, ss);
                const se = fsCallMethod2(ctx, r_obj, "setEnd", onode, jsInt(off));
                JS_FreeValue(ctx, se);
                const rect = fsCallMethod0(ctx, r_obj, "getBoundingClientRect");
                JS_FreeValue(ctx, r_obj);
                JS_FreeValue(ctx, doc_v);
                if (rect.tag == JS_TAG_OBJECT) return rect;
                JS_FreeValue(ctx, rect);
            } else {
                JS_FreeValue(ctx, r_obj);
            }
        }
        JS_FreeValue(ctx, doc_v);
    }

    const out = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, out, "x", jsFloat(0.0));
    * = JS_SetPropertyStr(ctx, out, "y", jsFloat(0.0));
    * = JS_SetPropertyStr(ctx, out, "left", jsFloat(0.0));
    * = JS_SetPropertyStr(ctx, out, "top", jsFloat(0.0));
    * = JS_SetPropertyStr(ctx, out, "right", jsFloat(0.0));
    * = JS_SetPropertyStr(ctx, out, "bottom", jsFloat(0.0));
    * = JS_SetPropertyStr(ctx, out, "width", jsFloat(0.0));
    * = JS_SetPropertyStr(ctx, out, "height", jsFloat(0.0));
    return out;
}

fn fsEnsureTextPrototype(ctx: *JSContext, global: JSValue, node: JSValue) {
    if (node.tag != JS_TAG_OBJECT) return;
    if (fsGetIntProp(ctx, node, "nodeType", 0) != TEXT_NODE) return;
    const text_ctor = JS_GetPropertyStr(ctx, global, "Text");
    defer JS_FreeValue(ctx, text_ctor);
    if (!JS_IsFunction(ctx, text_ctor)) return;
    const text_proto = JS_GetPropertyStr(ctx, text_ctor, "prototype");
    defer JS_FreeValue(ctx, text_proto);
    if (text_proto.tag != JS_TAG_OBJECT) return;
    if (JS_SetPrototype(ctx, node, text_proto) < 0) {
        fsClearException(ctx);
    }
}

fn fsMakeCaretPosition(ctx: *JSContext, global: JSValue, offset_node: JSValue, offset: i32, rng: JSValue): JSValue {
    fsEnsureTextPrototype(ctx, global, offset_node);
    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, obj, "offsetNode", JS_DupValue(ctx, offset_node));
    * = JS_SetPropertyStr(ctx, obj, "offset", jsInt(offset));
    if (rng.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(ctx, obj, "__range", JS_DupValue(ctx, rng));
    }
    const cp_ctor = JS_GetPropertyStr(ctx, global, "CaretPosition");
    if (cp_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, cp_ctor)) {
        const cp_proto = JS_GetPropertyStr(ctx, cp_ctor, "prototype");
        if (cp_proto.tag == JS_TAG_OBJECT) {
            * = JS_SetPrototype(ctx, obj, cp_proto);
        }
        JS_FreeValue(ctx, cp_proto);
    }
    JS_FreeValue(ctx, cp_ctor);
    return obj;
}

fn fsDecodeUtf8Cp(bytes: []const u8, i: usize, step_out: *usize): u32 {
    if (i >= bytes.len) {
        step_out.* = 1;
        return 0;
    }
    const b0 = bytes[i];
    if (b0 < 0x80) {
        step_out.* = 1;
        return @as(u32, b0);
    }
    if ((b0 & 0xE0) == 0xC0 && i + 1 < bytes.len) {
        step_out.* = 2;
        return (@as(u32, b0 & 0x1F) << 6) | @as(u32, bytes[i + 1] & 0x3F);
    }
    if ((b0 & 0xF0) == 0xE0 && i + 2 < bytes.len) {
        step_out.* = 3;
        return (@as(u32, b0 & 0x0F) << 12) | (@as(u32, bytes[i + 1] & 0x3F) << 6) | @as(u32, bytes[i + 2] & 0x3F);
    }
    if ((b0 & 0xF8) == 0xF0 && i + 3 < bytes.len) {
        step_out.* = 4;
        return (@as(u32, b0 & 0x07) << 18) | (@as(u32, bytes[i + 1] & 0x3F) << 12) | (@as(u32, bytes[i + 2] & 0x3F) << 6) | @as(u32, bytes[i + 3] & 0x3F);
    }
    step_out.* = 1;
    return @as(u32, b0);
}

fn fsTextBytesUsesRtlOrder(bytes: []const u8, is_rtl: bool): bool {
    let has_rtl = false;
    let has_ltr = false;
    let i: usize = 0;
    while (i < bytes.len) {
        let step: usize = 1;
        const cp = fsDecodeUtf8Cp(bytes, i, &step);
        if (cp == 0x202E) return true;
        if (cp == 0x202D) return false;
        if ((cp >= 0x0590 && cp <= 0x08FF) || (cp >= 0xFB1D && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFC)) {
            has_rtl = true;
        } else if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z')) {
            has_ltr = true;
        }
        i += step;
    }
    if (!is_rtl) return false;
    if (has_rtl) return true;
    if (has_ltr) return false;
    return true;
}

fn fsGetStyleDirection(ctx: *JSContext, style_obj: JSValue): i32 {
    if (style_obj.tag != JS_TAG_OBJECT) return 0;
    const dv = JS_GetPropertyStr(ctx, style_obj, "direction");
    defer JS_FreeValue(ctx, dv);
    if (dv.tag != JS_TAG_STRING) return 0;
    let dlen: usize = 0;
    const dcstr = JS_ToCStringLen2(ctx, &dlen, dv, 0);
    if (dcstr == null) return 0;
    defer JS_FreeCString(ctx, dcstr);
    const ds = std.mem.trim(u8, unsafe { dcstr.?[0..dlen] }, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(ds, "rtl")) return 1;
    if (std.ascii.eqlIgnoreCase(ds, "ltr")) return -1;
    return 0;
}

struct FsInlineTextMetrics {
    font_size: f64 = 0.0,
    letter_spacing: f64 = 0.0,
    has_letter_spacing: bool = false,
}

fn fsParseFontPxFromStr(s: []const u8): f64 {
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n' || s[i] == ',')) {
            i += 1;
        }
        const start = i;
        while (i < s.len && s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && s[i] != '\n' && s[i] != ',' && s[i] != '/') {
            i += 1;
        }
        const tok = s[start..i];
        if (tok.len > 2 &&
            (tok[tok.len - 2] == 'p' || tok[tok.len - 2] == 'P') &&
            (tok[tok.len - 1] == 'x' || tok[tok.len - 1] == 'X')) {
            const v = std.fmt.parseFloat(f64, tok[0..(tok.len - 2)]) catch 0.0;
            if (!std.math.isNan(v) && v > 0.0 && v != std.math.inf(f64)) return v;
        }
        if (i < s.len && s[i] == '/') {
            i += 1;
            while (i < s.len && s[i] != ' ' && s[i] != '\t' && s[i] != '\r' && s[i] != '\n' && s[i] != ',') {
                i += 1;
            }
        }
    }
    return 0.0;
}

fn fsReadInlineFontAndLs(ctx: *JSContext, el: JSValue): FsInlineTextMetrics {
    let out = FsInlineTextMetrics{};
    if (el.tag != JS_TAG_OBJECT) return out;
    const st = JS_GetPropertyStr(ctx, el, "style");
    defer JS_FreeValue(ctx, st);
    if (st.tag != JS_TAG_OBJECT) return out;

    const fsv = JS_GetPropertyStr(ctx, st, "fontSize");
    if (fsv.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const cs = JS_ToCStringLen2(ctx, &len, fsv, 0);
        if (cs != null) {
            out.font_size = fsParseFontPxFromStr(unsafe { cs.?[0..len] });
            JS_FreeCString(ctx, cs);
        }
    }
    JS_FreeValue(ctx, fsv);

    if (out.font_size <= 0.0) {
        const fv = JS_GetPropertyStr(ctx, st, "font");
        if (fv.tag == JS_TAG_STRING) {
            let len: usize = 0;
            const cs = JS_ToCStringLen2(ctx, &len, fv, 0);
            if (cs != null) {
                out.font_size = fsParseFontPxFromStr(unsafe { cs.?[0..len] });
                JS_FreeCString(ctx, cs);
            }
        }
        JS_FreeValue(ctx, fv);
    }

    const lsv = JS_GetPropertyStr(ctx, st, "letterSpacing");
    if (lsv.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const cs = JS_ToCStringLen2(ctx, &len, lsv, 0);
        if (cs != null) {
            const s = std.mem.trim(u8, unsafe { cs.?[0..len] }, " \t\r\n");
            if (s.len > 0) {
                out.has_letter_spacing = true;
                const v = fsParseCssPx(s, 0.0);
                if (!std.math.isNan(v) && v != std.math.inf(f64) && v != -std.math.inf(f64)) {
                    out.letter_spacing = v;
                }
            }
            JS_FreeCString(ctx, cs);
        }
    }
    JS_FreeValue(ctx, lsv);
    return out;
}

fn fsIsKerningPair(a: u8, b: u8): bool {
    if (a == 'T' && (b == 'A' || b == 'o' || b == 'r' || b == 'u' || b == 'y' || b == 'a' || b == 'e')) return true;
    if (a == 'A' && (b == 'W' || b == 'V' || b == 'T' || b == 'Y')) return true;
    if (a == 'W' && (b == 'A' || b == 'a' || b == 'e' || b == 'o')) return true;
    if (a == 'V' && (b == 'A' || b == 'a' || b == 'e' || b == 'o')) return true;
    if (a == 'Y' && (b == 'A' || b == 'a' || b == 'o')) return true;
    if (a == 'L' && (b == 'T' || b == 'V' || b == 'W' || b == 'Y')) return true;
    if (a == 'P' && b == 'A') return true;
    if (a == 'F' && b == 'A') return true;
    return false;
}

fn fsIsZeroWidthControl(cp: u32): bool {
    if (cp == 0 || cp == 0x061C || cp == 0x200D || cp == 0x200E || cp == 0x200F || cp == 0xFE0E) return true;
    if (cp >= 0x202A && cp <= 0x202E) return true;
    if (cp >= 0x2066 && cp <= 0x2069) return true;
    return false;
}

fn fsIsTextNodeDirectionRtl(ctx: *JSContext, text_node: JSValue): bool {
    let win = jsUndefined();
    let gcs = jsUndefined();
    let gcs_checked = false;
    let has_gcs = false;
    defer {
        if (gcs_checked) {
            JS_FreeValue(ctx, gcs);
            JS_FreeValue(ctx, win);
        }
    }

    let cur = JS_GetPropertyStr(ctx, text_node, "parentNode");
    let depth: u32 = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 64) : (depth += 1) {
        if (fsGetIntProp(ctx, cur, "nodeType", 0) == ELEMENT_NODE) {
            const st = JS_GetPropertyStr(ctx, cur, "style");
            const sd = fsGetStyleDirection(ctx, st);
            JS_FreeValue(ctx, st);
            if (sd != 0) {
                JS_FreeValue(ctx, cur);
                return sd > 0;
            }
            if (!gcs_checked) {
                win = JS_GetGlobalObject(ctx);
                gcs = JS_GetPropertyStr(ctx, win, "getComputedStyle");
                has_gcs = JS_IsFunction(ctx, gcs);
                gcs_checked = true;
            }
            if (has_gcs) {
                let args: [1]JSValue = [cur];
                const cs = unsafe { JS_Call(ctx, gcs, win, 1, @ptrCast(&args[0])) };
                if (jsIsException(cs)) {
                    fsClearException(ctx);
                } else {
                    const d = fsGetStyleDirection(ctx, cs);
                    JS_FreeValue(ctx, cs);
                    if (d != 0) {
                        JS_FreeValue(ctx, cur);
                        return d > 0;
                    }
                }
            }
        }
        const next = JS_GetPropertyStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn fsComputeTextOffsetAtPoint(ctx: *JSContext, doc: JSValue, text_node: JSValue, vx: f64): i32 {
    const tlen = fsGetIntProp(ctx, text_node, "length", 0);
    if (tlen <= 0) return 0;

    const parent = JS_GetPropertyStr(ctx, text_node, "parentNode");
    defer JS_FreeValue(ctx, parent);
    const im = fsReadInlineFontAndLs(ctx, parent);

    if (im.font_size > 0.0 && im.has_letter_spacing) {
        let base_left: f64 = 0.0;
        let has_base_left = false;
        if (parent.tag == JS_TAG_OBJECT) {
            const pr = fsCallMethod0(ctx, parent, "getBoundingClientRect");
            if (pr.tag == JS_TAG_OBJECT) {
                const plv = JS_GetPropertyStr(ctx, pr, "left");
                let pl: f64 = 0.0;
                if (JS_ToFloat64(ctx, &pl, plv) == 0 && !std.math.isNan(pl) && pl != std.math.inf(f64) && pl != -std.math.inf(f64)) {
                    base_left = pl;
                    has_base_left = true;
                }
                JS_FreeValue(ctx, plv);
            }
            JS_FreeValue(ctx, pr);
        }
        if (!has_base_left) {
            const rng0 = fsCallMethod0(ctx, doc, "createRange");
            if (rng0.tag == JS_TAG_OBJECT) {
                const ss0 = fsCallMethod2(ctx, rng0, "setStart", text_node, jsInt(0));
                JS_FreeValue(ctx, ss0);
                const se0 = fsCallMethod2(ctx, rng0, "setEnd", text_node, jsInt(tlen));
                JS_FreeValue(ctx, se0);
                const fr0 = fsCallMethod0(ctx, rng0, "getBoundingClientRect");
                if (fr0.tag == JS_TAG_OBJECT) {
                    const lv0 = JS_GetPropertyStr(ctx, fr0, "left");
                    let fl: f64 = 0.0;
                    if (JS_ToFloat64(ctx, &fl, lv0) == 0 && !std.math.isNan(fl) && fl != std.math.inf(f64) && fl != -std.math.inf(f64)) {
                        base_left = fl;
                        has_base_left = true;
                    }
                    JS_FreeValue(ctx, lv0);
                }
                JS_FreeValue(ctx, fr0);
            }
            JS_FreeValue(ctx, rng0);
        }
        if (has_base_left) {
            const tv = JS_GetPropertyStr(ctx, text_node, "data");
            defer JS_FreeValue(ctx, tv);
            if (tv.tag == JS_TAG_STRING) {
                let blen: usize = 0;
                const cstr = JS_ToCStringLen2(ctx, &blen, tv, 0);
                if (cstr != null) {
                    defer JS_FreeCString(ctx, cstr);
                    const bytes = unsafe { cstr.?[0..blen] };
                    const is_rtl = fsIsTextNodeDirectionRtl(ctx, text_node);
                    const visual_rtl = fsTextBytesUsesRtlOrder(bytes, is_rtl);

                    let total_w: f64 = 0.0;
                    {
                        let prev_cp: u32 = 0;
                        let has_prev = false;
                        let i: usize = 0;
                        while (i < bytes.len) {
                            let step: usize = 1;
                            const cp = fsDecodeUtf8Cp(bytes, i, &step);
                            let cw: f64 = 0.0;
                            let is_zw = false;
                            if (fsIsZeroWidthControl(cp)) {
                                is_zw = true;
                                if (cp == 0) has_prev = false;
                            } else if (cp == 0xFE0F) {
                                is_zw = true;
                                if (has_prev) cw = im.font_size * 0.4;
                            } else {
                                cw = im.font_size * 0.6;
                                if (has_prev && prev_cp < 128 && cp < 128 && fsIsKerningPair(@as(u8, @intCast(prev_cp)), @as(u8, @intCast(cp)))) {
                                    cw -= im.font_size * 0.04;
                                }
                                if (has_prev && prev_cp == 'f' && cp == 'i') {
                                    cw -= im.font_size * 0.05;
                                }
                                cw += im.letter_spacing;
                            }
                            if (cw > 0.0) total_w += cw;
                            if (!is_zw) {
                                prev_cp = cp;
                                has_prev = true;
                            }
                            i += step;
                        }
                    }

                    if (total_w <= 0.0) return 0;
                    const rel_x = vx - base_left;
                    if (rel_x <= 0.0) return if (is_rtl) tlen else 0;
                    if (rel_x >= total_w) return if (is_rtl) 0 else tlen;

                    const lookup_x = if (visual_rtl) total_w - rel_x else rel_x;
                    let utf16_pos: i32 = 0;
                    let pen_x: f64 = 0.0;
                    let prev_cp: u32 = 0;
                    let has_prev = false;
                    let i: usize = 0;
                    while (i < bytes.len) {
                        let step: usize = 1;
                        const cp = fsDecodeUtf8Cp(bytes, i, &step);
                        const cp_u16: i32 = if (cp > 0xFFFF) 2 else 1;
                        const char_start_u16 = utf16_pos;
                        utf16_pos += cp_u16;
                        let cw: f64 = 0.0;
                        let is_zw = false;
                        if (fsIsZeroWidthControl(cp)) {
                            is_zw = true;
                            if (cp == 0) has_prev = false;
                        } else if (cp == 0xFE0F) {
                            is_zw = true;
                            if (has_prev) cw = im.font_size * 0.4;
                        } else {
                            cw = im.font_size * 0.6;
                            if (has_prev && prev_cp < 128 && cp < 128 && fsIsKerningPair(@as(u8, @intCast(prev_cp)), @as(u8, @intCast(cp)))) {
                                cw -= im.font_size * 0.04;
                            }
                            if (has_prev && prev_cp == 'f' && cp == 'i') {
                                cw -= im.font_size * 0.05;
                            }
                            cw += im.letter_spacing;
                        }
                        if (cw > 0.0) {
                            if (lookup_x <= pen_x + cw * 0.5) return char_start_u16;
                            pen_x += cw;
                        }
                        if (!is_zw) {
                            prev_cp = cp;
                            has_prev = true;
                        }
                        i += step;
                    }
                    return tlen;
                }
            }
        }
    }

    const rng = fsCallMethod0(ctx, doc, "createRange");
    if (rng.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, rng);
        return 0;
    }
    defer JS_FreeValue(ctx, rng);

    const ss0 = fsCallMethod2(ctx, rng, "setStart", text_node, jsInt(0));
    JS_FreeValue(ctx, ss0);
    const se0 = fsCallMethod2(ctx, rng, "setEnd", text_node, jsInt(tlen));
    JS_FreeValue(ctx, se0);
    const full_rect = fsCallMethod0(ctx, rng, "getBoundingClientRect");
    defer JS_FreeValue(ctx, full_rect);
    if (full_rect.tag != JS_TAG_OBJECT) return 0;

    let left: f64 = 0.0;
    let width: f64 = 0.0;
    const lv = JS_GetPropertyStr(ctx, full_rect, "left");
    const wv = JS_GetPropertyStr(ctx, full_rect, "width");
    * = JS_ToFloat64(ctx, &left, lv);
    * = JS_ToFloat64(ctx, &width, wv);
    JS_FreeValue(ctx, lv);
    JS_FreeValue(ctx, wv);
    if (width <= 0.0) return 0;
    const is_rtl = fsIsTextNodeDirectionRtl(ctx, text_node);
    if (vx <= left) return if (is_rtl) tlen else 0;
    if (vx >= left + width) return if (is_rtl) 0 else tlen;
    let visual_rtl = false;
    const tv = JS_GetPropertyStr(ctx, text_node, "data");
    if (tv.tag == JS_TAG_STRING) {
        let blen: usize = 0;
        const cstr = JS_ToCStringLen2(ctx, &blen, tv, 0);
        if (cstr != null) {
            visual_rtl = fsTextBytesUsesRtlOrder(unsafe { cstr.?[0..blen] }, is_rtl);
            JS_FreeCString(ctx, cstr);
        }
    }
    JS_FreeValue(ctx, tv);
    let ratio = (vx - left) / width;
    if (visual_rtl) ratio = 1.0 - ratio;
    let idx: i32 = @as(i32, @intFromFloat(@round(ratio * @as(f64, @floatFromInt(tlen)))));
    if (idx < 0) idx = 0;
    if (idx > tlen) idx = tlen;
    return idx;
}

fn fsFindTextChild(ctx: *JSContext, el: JSValue): JSValue {
    const cn = JS_GetPropertyStr(ctx, el, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (cn.tag != JS_TAG_OBJECT) return jsNull();
    const len = fsGetArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, cn, i);
        if (fsGetIntProp(ctx, ch, "nodeType", 0) == TEXT_NODE) {
            return ch;
        }
        JS_FreeValue(ctx, ch);
    }
    return jsNull();
}

fn fsChildIndexInParent(ctx: *JSContext, parent: JSValue, child: JSValue): i32 {
    const cn = JS_GetPropertyStr(ctx, parent, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (cn.tag != JS_TAG_OBJECT) return 0;
    const len = fsGetArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, cn, i);
        const eq = fsStrictEq(ch, child);
        JS_FreeValue(ctx, ch);
        if (eq) return @as(i32, @intCast(i));
    }
    return 0;
}

fn fsParseCssPx(s: []const u8, fallback: f64): f64 {
    let trimmed = std.mem.trim(u8, s, " \t\r\n");
    if (trimmed.len >= 2 && (trimmed[trimmed.len - 2] == 'p' || trimmed[trimmed.len - 2] == 'P') &&
        (trimmed[trimmed.len - 1] == 'x' || trimmed[trimmed.len - 1] == 'X')) {
        trimmed = trimmed[0..(trimmed.len - 2)];
    }
    return std.fmt.parseFloat(f64, trimmed) catch fallback;
}

struct FsTextareaCaretInfo {
    offset: i32 = 0,
    left: f64 = 0.0,
    top: f64 = 0.0,
    height: f64 = 16.0,
}

fn fsContainsAsciiIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn fsComputeTextareaCaret(ctx: *JSContext, win: JSValue, el: JSValue, vx: f64, vy: f64): FsTextareaCaretInfo {
    const alloc = std.heap.c_allocator;
    let info = FsTextareaCaretInfo{};
    const rect = fsCallMethod0(ctx, el, "getBoundingClientRect");
    defer JS_FreeValue(ctx, rect);
    let r_left: f64 = 0.0;
    let r_top: f64 = 0.0;
    let r_w: f64 = 0.0;
    let r_h: f64 = 0.0;
    if (rect.tag == JS_TAG_OBJECT) {
        const lv = JS_GetPropertyStr(ctx, rect, "left");
        const tv = JS_GetPropertyStr(ctx, rect, "top");
        const wv = JS_GetPropertyStr(ctx, rect, "width");
        const hv = JS_GetPropertyStr(ctx, rect, "height");
        * = JS_ToFloat64(ctx, &r_left, lv);
        * = JS_ToFloat64(ctx, &r_top, tv);
        * = JS_ToFloat64(ctx, &r_w, wv);
        * = JS_ToFloat64(ctx, &r_h, hv);
        JS_FreeValue(ctx, lv);
        JS_FreeValue(ctx, tv);
        JS_FreeValue(ctx, wv);
        JS_FreeValue(ctx, hv);
    }

    let font_size: f64 = 16.0;
    let line_height: f64 = 16.0;
    let is_ahem_font = false;
    let pad_l: f64 = 0.0;
    let pad_t: f64 = 0.0;
    let border_l: f64 = 0.0;
    let border_t: f64 = 0.0;
    if (win.tag == JS_TAG_OBJECT) {
        if (fs_s := getComputedStyleProp(ctx, win, el, "fontSize", alloc)) {
            font_size = fsParseCssPx(fs_s, 16.0);
            unsafe { alloc.free(fs_s); }
        }
        if (ff_s := getComputedStyleProp(ctx, win, el, "fontFamily", alloc)) {
            if (fsContainsAsciiIgnoreCase(ff_s, "ahem")) is_ahem_font = true;
            unsafe { alloc.free(ff_s); }
        }
        if (!is_ahem_font) {
            if (f_s := getComputedStyleProp(ctx, win, el, "font", alloc)) {
                if (fsContainsAsciiIgnoreCase(f_s, "ahem")) is_ahem_font = true;
                unsafe { alloc.free(f_s); }
            }
        }
        line_height = font_size;
        if (lh_s := getComputedStyleProp(ctx, win, el, "lineHeight", alloc)) {
            const lh_trim = std.mem.trim(u8, lh_s, " \t\r\n");
            if (!std.mem.eql(u8, lh_trim, "normal")) {
                const parsed = fsParseCssPx(lh_trim, font_size);
                if (parsed > 0.0) {
                    if (std.mem.endsWith(u8, lh_trim, "px")) {
                        line_height = parsed;
                    } else if (parsed <= 5.0) {
                        line_height = parsed * font_size;
                    } else {
                        line_height = parsed;
                    }
                }
            }
            unsafe { alloc.free(lh_s); }
        }
        if (pl_s := getComputedStyleProp(ctx, win, el, "paddingLeft", alloc)) {
            pad_l = fsParseCssPx(pl_s, 0.0);
            unsafe { alloc.free(pl_s); }
        }
        if (pt_s := getComputedStyleProp(ctx, win, el, "paddingTop", alloc)) {
            pad_t = fsParseCssPx(pt_s, 0.0);
            unsafe { alloc.free(pt_s); }
        }
        if (bl_s := getComputedStyleProp(ctx, win, el, "borderLeftWidth", alloc)) {
            border_l = fsParseCssPx(bl_s, 0.0);
            unsafe { alloc.free(bl_s); }
        }
        if (bt_s := getComputedStyleProp(ctx, win, el, "borderTopWidth", alloc)) {
            border_t = fsParseCssPx(bt_s, 0.0);
            unsafe { alloc.free(bt_s); }
        }
    }

    const content_left = r_left + border_l + pad_l;
    const content_top = r_top + border_t + pad_t;
    const content_w = if (r_w > border_l * 2.0 + pad_l * 2.0) r_w - border_l * 2.0 - pad_l * 2.0 else r_w;
    const content_h = if (r_h > border_t * 2.0 + pad_t * 2.0) r_h - border_t * 2.0 - pad_t * 2.0 else r_h;

    const val_v = JS_GetPropertyStr(ctx, el, "value");
    defer JS_FreeValue(ctx, val_v);
    const text = fsValToAllocSlice(ctx, val_v, alloc) orelse {
        info.left = content_left;
        info.top = content_top;
        info.height = line_height;
        return info;
    };
    defer unsafe { alloc.free(text); }

    let cols: usize = 0;
    const cols_v = JS_GetPropertyStr(ctx, el, "cols");
    let cols_i: i32 = 0;
    if (JS_ToInt32(ctx, &cols_i, cols_v) == 0 && cols_i > 0) {
        cols = @intCast(cols_i);
    }
    JS_FreeValue(ctx, cols_v);

    let rows: usize = 0;
    const rows_v = JS_GetPropertyStr(ctx, el, "rows");
    let rows_i: i32 = 0;
    if (JS_ToInt32(ctx, &rows_i, rows_v) == 0 && rows_i > 0) {
        rows = @intCast(rows_i);
    }
    JS_FreeValue(ctx, rows_v);

    let scroll_top: f64 = 0.0;
    const st_v = JS_GetPropertyStr(ctx, el, "scrollTop");
    * = JS_ToFloat64(ctx, &scroll_top, st_v);
    JS_FreeValue(ctx, st_v);

    const eff_line_h: f64 = if (rows > 0 && content_h > 0.0) content_h / @as(f64, @floatFromInt(rows)) else line_height;
    const char_w: f64 = if (is_ahem_font && font_size > 0.0) font_size else if (cols > 0 && content_w > 0.0) content_w / @as(f64, @floatFromInt(cols)) else font_size;
    let max_cols: usize = if (cols > 0) cols else if (char_w > 0.0 && content_w > 0.0) @as(usize, @intFromFloat(@floor(content_w / char_w))) else 20;
    if (max_cols == 0) max_cols = 1;

    // Split text into visual lines (each entry is start_idx, len)
    let line_starts = ManagedVec<usize>.init(alloc);
    let line_lens = ManagedVec<usize>.init(alloc);

    let pos: usize = 0;
    while (pos <= text.len) {
        let seg_end = pos;
        while (seg_end < text.len && text[seg_end] != '\n') : (seg_end += 1) {}
        if (seg_end == pos) {
            line_starts.push(pos) catch {};
            line_lens.push(0) catch {};
        } else {
            let cur = pos;
            while (cur < seg_end) {
                const take = @min(max_cols, seg_end - cur);
                line_starts.push(cur) catch {};
                line_lens.push(take) catch {};
                cur += take;
            }
        }
        if (seg_end >= text.len) break;
        pos = seg_end + 1;
    }

    if (line_starts.items.len == 0) {
        info.left = content_left;
        info.top = content_top;
        info.height = eff_line_h;
        return info;
    }

    let row_f = @floor((vy - content_top + scroll_top) / eff_line_h);
    if (row_f < 0.0) row_f = 0.0;
    let row: usize = @as(usize, @intFromFloat(row_f));
    if (rows > 0 && scroll_top <= 0.0 && row >= rows) row = rows - 1;
    if (row >= line_starts.items.len) row = line_starts.items.len - 1;

    const l_start = line_starts.items[row];
    const l_len = line_lens.items[row];
    let col_f = if (char_w > 0.0) @round((vx - content_left) / char_w) else 0.0;
    if (col_f < 0.0) col_f = 0.0;
    let col: usize = @as(usize, @intFromFloat(col_f));
    if (col > l_len) col = l_len;

    info.offset = @as(i32, @intCast(l_start + col));
    info.left = content_left + @as(f64, @floatFromInt(col)) * char_w;
    info.top = content_top + @as(f64, @floatFromInt(row)) * eff_line_h - scroll_top;
    info.height = eff_line_h;
    return info;
}

fn fsMakeCaretPositionWithRect(ctx: *JSContext, global: JSValue, offset_node: JSValue, offset: i32, left: f64, top: f64, height: f64): JSValue {
    const obj = fsMakeCaretPosition(ctx, global, offset_node, offset, jsNull());
    const rect_obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, rect_obj, "x", jsFloat(left));
    * = JS_SetPropertyStr(ctx, rect_obj, "y", jsFloat(top));
    * = JS_SetPropertyStr(ctx, rect_obj, "left", jsFloat(left));
    * = JS_SetPropertyStr(ctx, rect_obj, "top", jsFloat(top));
    * = JS_SetPropertyStr(ctx, rect_obj, "right", jsFloat(left));
    * = JS_SetPropertyStr(ctx, rect_obj, "bottom", jsFloat(top + height));
    * = JS_SetPropertyStr(ctx, rect_obj, "width", jsFloat(0.0));
    * = JS_SetPropertyStr(ctx, rect_obj, "height", jsFloat(height));
    * = JS_SetPropertyStr(ctx, obj, "__caretRect", rect_obj);
    return obj;
}

fn fsIsInAllowedShadowRoots(sr: JSValue, allowed_srs: []const JSValue): bool {
    for (asr of allowed_srs) {
        if (fsStrictEq(asr, sr)) return true;
    }
    return false;
}

fn fsResolveCaretInShadowRoot(
    ctx: *JSContext,
    global: JSValue,
    win: JSValue,
    doc: JSValue,
    sr: JSValue,
    vx: f64,
    vy: f64,
    allowed_srs: []const JSValue,
    depth: i32,
): JSValue {
    if (depth > 16) return jsNull();
    const alloc = std.heap.c_allocator;
    const conn_v = JS_GetPropertyStr(ctx, sr, "isConnected");
    const is_conn = jsToBool(ctx, conn_v);
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return jsNull();

    let best = jsNull();
    srHitWalk(ctx, global, win, sr, vx, vy, &best);
    if (best.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, best);
        return jsNull();
    }

    const inner_sr = fsGetInternalShadowRoot(ctx, best);
    if (fsIsShadowRoot(ctx, inner_sr)) {
        if (fsIsInAllowedShadowRoots(inner_sr, allowed_srs)) {
            const sub = fsResolveCaretInShadowRoot(ctx, global, win, doc, inner_sr, vx, vy, allowed_srs, depth + 1);
            JS_FreeValue(ctx, inner_sr);
            if (sub.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, best);
                return sub;
            }
            JS_FreeValue(ctx, sub);
        } else {
            JS_FreeValue(ctx, inner_sr);
            const pn = JS_GetPropertyStr(ctx, best, "parentNode");
            const idx = if (pn.tag == JS_TAG_OBJECT) fsChildIndexInParent(ctx, pn, best) else 0;
            const res = if (pn.tag == JS_TAG_OBJECT) fsMakeCaretPosition(ctx, global, pn, idx, jsNull()) else fsMakeCaretPosition(ctx, global, best, 0, jsNull());
            JS_FreeValue(ctx, pn);
            JS_FreeValue(ctx, best);
            return res;
        }
    } else {
        JS_FreeValue(ctx, inner_sr);
    }

    if (ltag := getLowerTagName(ctx, best, alloc)) {
        const is_textarea = std.mem.eql(u8, ltag, "textarea");
        const is_input = std.mem.eql(u8, ltag, "input");
        unsafe { alloc.free(ltag); }
        if (is_textarea) {
            const ta = fsComputeTextareaCaret(ctx, win, best, vx, vy);
            const res = fsMakeCaretPositionWithRect(ctx, global, best, ta.offset, ta.left, ta.top, ta.height);
            JS_FreeValue(ctx, best);
            return res;
        }
        if (is_input) {
            const res = fsMakeCaretPosition(ctx, global, best, 0, jsNull());
            JS_FreeValue(ctx, best);
            return res;
        }
    }

    const tnode = fsFindTextChild(ctx, best);
    if (tnode.tag == JS_TAG_OBJECT) {
        const off = fsComputeTextOffsetAtPoint(ctx, doc, tnode, vx);
        const res = fsMakeCaretPosition(ctx, global, tnode, off, jsNull());
        JS_FreeValue(ctx, tnode);
        JS_FreeValue(ctx, best);
        return res;
    }
    JS_FreeValue(ctx, tnode);
    const res = fsMakeCaretPosition(ctx, global, best, 0, jsNull());
    JS_FreeValue(ctx, best);
    return res;
}

@c fn qjs_fs_doc_caret_position_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'caretPositionFromPoint' on 'Document': 2 arguments required.");
    }
    const alloc = std.heap.c_allocator;
    let allowed_srs = ManagedVec<JSValue>.init(alloc);
    defer {
        for (sr_it of allowed_srs.items) JS_FreeValue(ctx, sr_it);
    }

    if (argc >= 3) {
        const opt = unsafe { argv[2] };
        if (!jsIsUndefined(opt) && !jsIsNull(opt)) {
            if (opt.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to execute 'caretPositionFromPoint' on 'Document': parameter 3 is not of type 'CaretPositionFromPointOptions'.");
            }
            const srs = JS_GetPropertyStr(ctx, opt, "shadowRoots");
            defer JS_FreeValue(ctx, srs);
            if (!jsIsUndefined(srs) && !jsIsNull(srs)) {
                if (srs.tag != JS_TAG_OBJECT) {
                    return webidlThrowTypeError(ctx, "Failed to execute 'caretPositionFromPoint' on 'Document': shadowRoots must be a sequence.");
                }
                const slen = fsGetArrayLen(ctx, srs);
                let si: u32 = 0;
                while (si < slen) : (si += 1) {
                    const item = JS_GetPropertyUint32(ctx, srs, si);
                    if (!fsIsShadowRoot(ctx, item)) {
                        JS_FreeValue(ctx, item);
                        return webidlThrowTypeError(ctx, "Failed to execute 'caretPositionFromPoint' on 'Document': shadowRoots items must be ShadowRoot instances.");
                    }
                    allowed_srs.push(item) catch {
                        JS_FreeValue(ctx, item);
                    };
                }
            }
        }
    }

    let vx: f64 = 0.0;
    let vy: f64 = 0.0;
    if (JS_ToFloat64(ctx, &vx, unsafe { argv[0] }) != 0 || JS_ToFloat64(ctx, &vy, unsafe { argv[1] }) != 0) {
        return jsNull();
    }
    if (!std.math.isFinite(vx) || !std.math.isFinite(vy)) return jsNull();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const win = JS_GetPropertyStr(ctx, global, "window");
    defer JS_FreeValue(ctx, win);

    // Check allowed ShadowRoots first if any
    let sri: usize = allowed_srs.items.len;
    while (sri > 0) {
        sri -= 1;
        const sr = allowed_srs.items[sri];
        const res = fsResolveCaretInShadowRoot(ctx, global, win, this_val, sr, vx, vy, allowed_srs.items, 0);
        if (res.tag == JS_TAG_OBJECT) return res;
        JS_FreeValue(ctx, res);
    }

    // Check document.elementFromPoint hit
    const hit_doc = fsCallMethod2(ctx, this_val, "elementFromPoint", jsFloat(vx), jsFloat(vy));
    let need_body_fallback = (hit_doc.tag != JS_TAG_OBJECT);
    if (hit_doc.tag == JS_TAG_OBJECT) {
        const host_sr = fsGetInternalShadowRoot(ctx, hit_doc);
        const has_shadow = fsIsShadowRoot(ctx, host_sr);
        const sr_allowed = if (has_shadow) fsIsInAllowedShadowRoots(host_sr, allowed_srs.items) else false;
        JS_FreeValue(ctx, host_sr);
        if (has_shadow && !sr_allowed) {
            const pn = JS_GetPropertyStr(ctx, hit_doc, "parentNode");
            const idx = if (pn.tag == JS_TAG_OBJECT) fsChildIndexInParent(ctx, pn, hit_doc) else 0;
            const res = if (pn.tag == JS_TAG_OBJECT) fsMakeCaretPosition(ctx, global, pn, idx, jsNull()) else fsMakeCaretPosition(ctx, global, hit_doc, 0, jsNull());
            JS_FreeValue(ctx, pn);
            JS_FreeValue(ctx, hit_doc);
            return res;
        }
        if (ltag := getLowerTagName(ctx, hit_doc, alloc)) {
            const is_textarea = std.mem.eql(u8, ltag, "textarea");
            const is_input = std.mem.eql(u8, ltag, "input");
            const is_body_or_html = std.mem.eql(u8, ltag, "body") || std.mem.eql(u8, ltag, "html");
            unsafe { alloc.free(ltag); }
            if (is_body_or_html) {
                need_body_fallback = true;
            }
            if (is_textarea) {
                const ta = fsComputeTextareaCaret(ctx, win, hit_doc, vx, vy);
                const res = fsMakeCaretPositionWithRect(ctx, global, hit_doc, ta.offset, ta.left, ta.top, ta.height);
                JS_FreeValue(ctx, hit_doc);
                return res;
            }
            if (is_input) {
                const res = fsMakeCaretPosition(ctx, global, hit_doc, 0, jsNull());
                JS_FreeValue(ctx, hit_doc);
                return res;
            }
        }
        if (!need_body_fallback) {
            const tnode = fsFindTextChild(ctx, hit_doc);
            if (tnode.tag == JS_TAG_OBJECT) {
                const off = fsComputeTextOffsetAtPoint(ctx, this_val, tnode, vx);
                const res = fsMakeCaretPosition(ctx, global, tnode, off, jsNull());
                JS_FreeValue(ctx, tnode);
                JS_FreeValue(ctx, hit_doc);
                return res;
            }
            JS_FreeValue(ctx, tnode);
        }
    }

    if (need_body_fallback) {
        const body = JS_GetPropertyStr(ctx, this_val, "body");
        if (body.tag == JS_TAG_OBJECT) {
            const children = JS_GetPropertyStr(ctx, body, "children");
            if (children.tag == JS_TAG_OBJECT) {
                const clen = fsGetArrayLen(ctx, children);
                let ci: u32 = clen;
                let checked: u32 = 0;
                while (ci > 0 && checked < 16) : (checked += 1) {
                    ci -= 1;
                    const el = JS_GetPropertyUint32(ctx, children, ci);
                    if (el.tag == JS_TAG_OBJECT) {
                        const er = fsCallMethod0(ctx, el, "getBoundingClientRect");
                        if (er.tag == JS_TAG_OBJECT) {
                            let r_left: f64 = 0.0;
                            let r_top: f64 = 0.0;
                            let r_bottom: f64 = 0.0;
                            let r_width: f64 = 0.0;
                            let r_height: f64 = 0.0;
                            const lv = JS_GetPropertyStr(ctx, er, "left");
                            const tv = JS_GetPropertyStr(ctx, er, "top");
                            const bv = JS_GetPropertyStr(ctx, er, "bottom");
                            const wv = JS_GetPropertyStr(ctx, er, "width");
                            const hv = JS_GetPropertyStr(ctx, er, "height");
                            * = JS_ToFloat64(ctx, &r_left, lv);
                            * = JS_ToFloat64(ctx, &r_top, tv);
                            * = JS_ToFloat64(ctx, &r_bottom, bv);
                            * = JS_ToFloat64(ctx, &r_width, wv);
                            * = JS_ToFloat64(ctx, &r_height, hv);
                            JS_FreeValue(ctx, lv);
                            JS_FreeValue(ctx, tv);
                            JS_FreeValue(ctx, bv);
                            JS_FreeValue(ctx, wv);
                            JS_FreeValue(ctx, hv);
                            JS_FreeValue(ctx, er);
                            if (r_height > 0.0 && vy >= r_top && vy <= r_bottom && vx >= r_left) {
                                const tnode = fsFindTextChild(ctx, el);
                                if (tnode.tag == JS_TAG_OBJECT) {
                                    const tlen = fsGetIntProp(ctx, tnode, "length", 0);
                                    const im = fsReadInlineFontAndLs(ctx, el);
                                    const fsz = if (im.font_size > 0.0) im.font_size else 16.0;
                                    const char_step = @max(0.0, fsz * 0.6 + im.letter_spacing);
                                    const est_w = @max(r_width, @as(f64, @floatFromInt(tlen)) * char_step);
                                    if (vx <= r_left + est_w + 4.0) {
                                        const off = fsComputeTextOffsetAtPoint(ctx, this_val, tnode, vx);
                                        const res = fsMakeCaretPosition(ctx, global, tnode, off, jsNull());
                                        JS_FreeValue(ctx, tnode);
                                        JS_FreeValue(ctx, el);
                                        JS_FreeValue(ctx, children);
                                        JS_FreeValue(ctx, body);
                                        JS_FreeValue(ctx, hit_doc);
                                        return res;
                                    }
                                    JS_FreeValue(ctx, tnode);
                                } else {
                                    JS_FreeValue(ctx, tnode);
                                }
                            }
                        } else {
                            JS_FreeValue(ctx, er);
                        }
                    }
                    JS_FreeValue(ctx, el);
                }
            }
            JS_FreeValue(ctx, children);
        }
        JS_FreeValue(ctx, body);

        if (hit_doc.tag == JS_TAG_OBJECT) {
            const tnode = fsFindTextChild(ctx, hit_doc);
            if (tnode.tag == JS_TAG_OBJECT) {
                const off = fsComputeTextOffsetAtPoint(ctx, this_val, tnode, vx);
                const res = fsMakeCaretPosition(ctx, global, tnode, off, jsNull());
                JS_FreeValue(ctx, tnode);
                JS_FreeValue(ctx, hit_doc);
                return res;
            }
            JS_FreeValue(ctx, tnode);
        }
    }
    JS_FreeValue(ctx, hit_doc);

    // Fallback to original caretPositionFromPoint
    const orig_fn = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig_fn)) {
        let args: [2]JSValue = [jsFloat(vx), jsFloat(vy)];
        const orig_res = unsafe { JS_Call(ctx, orig_fn, this_val, 2, @ptrCast(&args[0])) };
        if (jsIsException(orig_res)) return orig_res;
        if (orig_res.tag == JS_TAG_OBJECT) {
            const on_v = JS_GetPropertyStr(ctx, orig_res, "offsetNode");
            fsEnsureTextPrototype(ctx, global, on_v);
            JS_FreeValue(ctx, on_v);
            const cp_ctor = JS_GetPropertyStr(ctx, global, "CaretPosition");
            if (cp_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, cp_ctor)) {
                const cp_proto = JS_GetPropertyStr(ctx, cp_ctor, "prototype");
                if (cp_proto.tag == JS_TAG_OBJECT) {
                    * = JS_SetPrototype(ctx, orig_res, cp_proto);
                }
                JS_FreeValue(ctx, cp_proto);
            }
            JS_FreeValue(ctx, cp_ctor);
        }
        return orig_res;
    }
    return jsNull();
}

@c fn qjs_fs_doc_element_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0] };
    if (!JS_IsFunction(ctx, orig_fn)) return jsNull();
    const x_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const y_v = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let call_args: [2]JSValue = [x_v, y_v];
    const hit = unsafe { JS_Call(ctx, orig_fn, this_val, 2, @ptrCast(&call_args[0])) };
    if (jsIsException(hit) || hit.tag != JS_TAG_OBJECT) return hit;

    const sr = fsGetInternalShadowRoot(ctx, hit);
    if (!fsIsShadowRoot(ctx, sr)) {
        JS_FreeValue(ctx, sr);
        return hit;
    }
    defer JS_FreeValue(ctx, sr);

    let vx: f64 = 0.0;
    let vy: f64 = 0.0;
    if (JS_ToFloat64(ctx, &vx, x_v) != 0 || JS_ToFloat64(ctx, &vy, y_v) != 0) return hit;
    if (std.math.isNan(vx) || std.math.isNan(vy)) return hit;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const win = JS_GetPropertyStr(ctx, global, "window");
    defer JS_FreeValue(ctx, win);

    let best = jsNull();
    srHitWalk(ctx, global, win, sr, vx, vy, &best);
    if (best.tag != JS_TAG_OBJECT) {
        srHitWalkEmptyRectFallback(ctx, global, win, sr, vx, vy, &best);
    }
    if (best.tag != JS_TAG_OBJECT) {
        const alloc = std.heap.c_allocator;
        let host_inline = false;
        if (hdisp := getComputedStyleProp(ctx, win, hit, "display", alloc)) {
            host_inline = std.mem.eql(u8, std.mem.trim(u8, hdisp, " \t\r\n"), "inline");
            unsafe { alloc.free(hdisp); }
        }
        if (host_inline && fsHasBlockElementChild(ctx, win, sr)) {
            srHitWalkInlineFallback(ctx, global, win, sr, vx, vy, &best);
        }
    }
    if (best.tag == JS_TAG_OBJECT) {
        const retargeted = fsRetargetToContext(ctx, best, this_val);
        JS_FreeValue(ctx, best);
        if (retargeted.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, hit);
            return retargeted;
        }
        JS_FreeValue(ctx, retargeted);
    } else {
        JS_FreeValue(ctx, best);
    }
    return hit;
}

fn installCaretPositionAndShadowWrap(ctx: *JSContext, global: JSValue) {
    // Install CaretPosition constructor & prototype if not already installed
    const existing_cp = JS_GetPropertyStr(ctx, global, "CaretPosition");
    const has_cp = existing_cp.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, existing_cp);
    JS_FreeValue(ctx, existing_cp);
    if (!has_cp) {
        const cp_proto = JS_NewObject(ctx);
        webidlDefineToStringTag(ctx, cp_proto, "CaretPosition");
        webidlDefineMethod(ctx, cp_proto, "getClientRect", qjs_fs_caret_pos_get_client_rect, 0);
        const cp_ctor = JS_NewCFunction2(ctx, qjs_caret_position_ctor, "CaretPosition", 0, JS_CFUNC_constructor, 0);
        * = JS_SetConstructor(ctx, cp_ctor, cp_proto);
        * = JS_DefinePropertyValueStr(ctx, global, "CaretPosition", JS_DupValue(ctx, cp_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        const gt_obj2 = JS_GetPropertyStr(ctx, global, "globalThis");
        if (gt_obj2.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, gt_obj2, "CaretPosition", JS_DupValue(ctx, cp_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        JS_FreeValue(ctx, gt_obj2);
        const win_obj = JS_GetPropertyStr(ctx, global, "window");
        if (win_obj.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, win_obj, "CaretPosition", JS_DupValue(ctx, cp_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        JS_FreeValue(ctx, win_obj);
        JS_FreeValue(ctx, cp_ctor);
        JS_FreeValue(ctx, cp_proto);
    }

    const doc_ctor = JS_GetPropertyStr(ctx, global, "Document");
    if (doc_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, doc_ctor)) {
        const doc_proto = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
        if (doc_proto.tag == JS_TAG_OBJECT) {
            // Wrap Document.prototype.caretPositionFromPoint once
            const cw_v = JS_GetPropertyStr(ctx, doc_proto, "_capsurfCaretWrapped");
            const cw = jsToBool(ctx, cw_v);
            JS_FreeValue(ctx, cw_v);
            if (!cw) {
                * = JS_SetPropertyStr(ctx, doc_proto, "_capsurfCaretWrapped", jsBool(true));
                const orig_cpf = JS_GetPropertyStr(ctx, doc_proto, "caretPositionFromPoint");
                let fdata: [1]JSValue = [orig_cpf];
                const wrapped = unsafe { JS_NewCFunctionData2(ctx, qjs_fs_doc_caret_position_from_point, "caretPositionFromPoint", 2, 0, 1, @ptrCast(&fdata[0])) };
                * = JS_SetPropertyStr(ctx, doc_proto, "caretPositionFromPoint", wrapped);
                JS_FreeValue(ctx, orig_cpf);
            }

            // Wrap Document.prototype.elementFromPoint for shadow-slotted elements once
            const ew_v = JS_GetPropertyStr(ctx, doc_proto, "_capsurfShadowEfpWrapped");
            const ew = jsToBool(ctx, ew_v);
            JS_FreeValue(ctx, ew_v);
            if (!ew) {
                const orig_efp = JS_GetPropertyStr(ctx, doc_proto, "elementFromPoint");
                if (JS_IsFunction(ctx, orig_efp)) {
                    * = JS_SetPropertyStr(ctx, doc_proto, "_capsurfShadowEfpWrapped", jsBool(true));
                    let edata: [1]JSValue = [orig_efp];
                    const ewrapped = unsafe { JS_NewCFunctionData2(ctx, qjs_fs_doc_element_from_point, "elementFromPoint", 2, 0, 1, @ptrCast(&edata[0])) };
                    * = JS_SetPropertyStr(ctx, doc_proto, "elementFromPoint", JS_DupValue(ctx, ewrapped));
                    const doc_inst = JS_GetPropertyStr(ctx, global, "document");
                    if (doc_inst.tag == JS_TAG_OBJECT) {
                        const bound = fsCallMethod1(ctx, ewrapped, "bind", doc_inst);
                        if (JS_IsFunction(ctx, bound)) {
                            * = JS_SetPropertyStr(ctx, doc_inst, "elementFromPoint", bound);
                        } else {
                            JS_FreeValue(ctx, bound);
                        }
                    }
                    JS_FreeValue(ctx, doc_inst);
                    JS_FreeValue(ctx, ewrapped);
                }
                JS_FreeValue(ctx, orig_efp);
            }
        }
        JS_FreeValue(ctx, doc_proto);
    }
    JS_FreeValue(ctx, doc_ctor);
}

// ============================================================================
// Registration Entrypoint
// ============================================================================

fn defineInternalSetter(
    ctx: *JSContext,
    obj: JSValue,
    name: [*c]const u8,
    setter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
) {
    const atom = JS_NewAtom(ctx, name);
    defer JS_FreeAtom(ctx, atom);
    const s_fn = JS_NewCFunction2(ctx, setter, name, 1, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyGetSet(ctx, obj, atom, jsUndefined(), s_fn, JS_PROP_CONFIGURABLE);
}

@c fn qjs_register_fragment_shadow_hook(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    registerFragmentAndShadowClasses(ctx, global);
    return jsUndefined();
}

pub fn registerFragmentAndShadowClasses(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    registerClassDef(rt, &g_df_class_id, "DocumentFragment", qjs_df_finalizer, null);
    registerClassDef(rt, &g_shadow_root_class_id, "ShadowRoot", qjs_shadow_root_finalizer, qjs_shadow_root_gc_mark);

    const gt_obj = JS_GetPropertyStr(ctx, global, "globalThis");
    defer JS_FreeValue(ctx, gt_obj);

    // Ensure __capsurf_shadowRootToken exists
    const existing_tok = JS_GetPropertyStr(ctx, global, "__capsurf_shadowRootToken");
    if (existing_tok.tag != JS_TAG_OBJECT) {
        const tok = JS_NewObject(ctx);
        * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_shadowRootToken", JS_DupValue(ctx, tok), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        if (gt_obj.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, gt_obj, "__capsurf_shadowRootToken", JS_DupValue(ctx, tok), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        JS_FreeValue(ctx, tok);
    }
    JS_FreeValue(ctx, existing_tok);

    // DocumentFragment.prototype
    const df_proto = JS_NewObject(ctx);
    const node_ctor = JS_GetPropertyStr(ctx, global, "Node");
    if (node_ctor.tag == JS_TAG_OBJECT) {
        const node_proto = JS_GetPropertyStr(ctx, node_ctor, "prototype");
        if (node_proto.tag == JS_TAG_OBJECT) {
            * = JS_SetPrototype(ctx, df_proto, node_proto);
        }
        JS_FreeValue(ctx, node_proto);
    }
    JS_FreeValue(ctx, node_ctor);

    const move_before_fn = JS_GetPropertyStr(ctx, global, "__capsurf_moveBeforeFn");
    if (JS_IsFunction(ctx, move_before_fn)) {
        * = JS_DefinePropertyValueStr(ctx, df_proto, "moveBefore", JS_DupValue(ctx, move_before_fn), JS_PROP_C_W_E);
    }
    JS_FreeValue(ctx, move_before_fn);

    webidlDefineToStringTag(ctx, df_proto, "DocumentFragment");
    webidlDefineGetterSetter(ctx, df_proto, "nodeType", qjs_sr_get_node_type, null);
    webidlDefineGetterSetter(ctx, df_proto, "tagName", qjs_df_get_tag_name, null);
    webidlDefineMethod(ctx, df_proto, "appendChild", qjs_df_append_child, 1);
    webidlDefineMethod(ctx, df_proto, "insertBefore", qjs_df_insert_before, 2);
    webidlDefineMethod(ctx, df_proto, "removeChild", qjs_df_remove_child, 1);
    webidlDefineMethod(ctx, df_proto, "replaceChild", qjs_df_replace_child, 2);
    webidlDefineGetterSetter(ctx, df_proto, "childNodes", qjs_df_get_child_nodes, null);
    webidlDefineGetterSetter(ctx, df_proto, "children", qjs_df_get_children, null);
    webidlDefineGetterSetter(ctx, df_proto, "firstElementChild", qjs_df_get_first_element_child, null);
    webidlDefineGetterSetter(ctx, df_proto, "lastElementChild", qjs_df_get_last_element_child, null);
    webidlDefineGetterSetter(ctx, df_proto, "childElementCount", qjs_df_get_child_element_count, null);
    webidlDefineMethod(ctx, df_proto, "append", qjs_parent_append, 0);
    webidlDefineMethod(ctx, df_proto, "prepend", qjs_parent_prepend, 0);
    webidlDefineMethod(ctx, df_proto, "replaceChildren", qjs_parent_replace_children, 0);
    webidlDefineMethod(ctx, df_proto, "querySelector", qjs_parent_query_selector, 1);
    webidlDefineMethod(ctx, df_proto, "querySelectorAll", qjs_parent_query_selector_all, 1);
    webidlDefineMethod(ctx, df_proto, "getElementById", qjs_df_get_element_by_id, 1);
    installParentNodeMethodsOnProto(ctx, df_proto);

    const df_ctor = JS_NewCFunction2(ctx, qjs_document_fragment_ctor, "DocumentFragment", 0, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, df_ctor, df_proto);
    const node_ctor_df = JS_GetPropertyStr(ctx, global, "Node");
    if (JS_IsFunction(ctx, node_ctor_df)) {
        * = JS_SetPrototype(ctx, df_ctor, node_ctor_df);
    }
    JS_FreeValue(ctx, node_ctor_df);
    JS_SetClassProto(ctx, g_df_class_id, JS_DupValue(ctx, df_proto));
    * = JS_DefinePropertyValueStr(ctx, global, "DocumentFragment", JS_DupValue(ctx, df_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (gt_obj.tag == JS_TAG_OBJECT) {
        * = JS_DefinePropertyValueStr(ctx, gt_obj, "DocumentFragment", JS_DupValue(ctx, df_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }

    // ShadowRoot.prototype
    const sr_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, sr_proto, df_proto);
    JS_FreeValue(ctx, df_proto);

    webidlDefineToStringTag(ctx, sr_proto, "ShadowRoot");
    webidlDefineGetterSetter(ctx, sr_proto, "innerHTML", qjs_sr_get_inner_html, qjs_sr_set_inner_html);
    webidlDefineGetterSetter(ctx, sr_proto, "nodeType", qjs_sr_get_node_type, null);
    webidlDefineGetterSetter(ctx, sr_proto, "nodeName", qjs_sr_get_node_name, null);
    webidlDefineGetterSetter(ctx, sr_proto, "parentNode", qjs_sr_get_parent_node, null);
    webidlDefineGetterSetter(ctx, sr_proto, "host", qjs_sr_get_host, null);
    webidlDefineGetterSetter(ctx, sr_proto, "mode", qjs_sr_get_mode, null);
    webidlDefineGetterSetter(ctx, sr_proto, "slotAssignment", qjs_sr_get_slot_assignment, null);
    webidlDefineGetterSetter(ctx, sr_proto, "delegatesFocus", qjs_sr_get_delegates_focus, null);
    webidlDefineGetterSetter(ctx, sr_proto, "serializable", qjs_sr_get_serializable, null);
    webidlDefineGetterSetter(ctx, sr_proto, "clonable", qjs_sr_get_clonable, null);
    defineInternalSetter(ctx, sr_proto, "_slotAssignment", qjs_sr_set_slot_assignment);
    defineInternalSetter(ctx, sr_proto, "_delegatesFocus", qjs_sr_set_delegates_focus);
    defineInternalSetter(ctx, sr_proto, "_serializable", qjs_sr_set_serializable);
    defineInternalSetter(ctx, sr_proto, "_clonable", qjs_sr_set_clonable);
    webidlDefineGetterSetter(ctx, sr_proto, "_nid", qjs_sr_get_nid, qjs_sr_set_nid);
    webidlDefineGetterSetter(ctx, sr_proto, "_children", qjs_sr_get_children, qjs_sr_set_children);
    webidlDefineGetterSetter(ctx, sr_proto, "styleSheets", qjs_sr_get_style_sheets, null);
    webidlDefineGetterSetter(ctx, sr_proto, "activeElement", qjs_sr_get_active_element, null);
    fsDefineAccessor(ctx, sr_proto, "onslotchange", "get onslotchange", qjs_sr_get_onslotchange, "set onslotchange", qjs_sr_set_onslotchange);
    fsDefineAccessor(ctx, sr_proto, "customElementRegistry", "get customElementRegistry", qjs_sr_get_custom_element_registry, "", null);
    fsDefineAccessor(ctx, sr_proto, "fullscreenElement", "get fullscreenElement", qjs_sr_get_fullscreen_element, "set fullscreenElement", qjs_sr_set_fullscreen_element);
    webidlDefineMethod(ctx, sr_proto, "elementFromPoint", qjs_sr_element_from_point, 2);
    webidlDefineMethod(ctx, sr_proto, "elementsFromPoint", qjs_sr_elements_from_point, 2);
    webidlDefineMethod(ctx, sr_proto, "getHTML", qjs_sr_get_html, 0);
    webidlDefineMethod(ctx, sr_proto, "setHTML", qjs_sr_set_html, 1);
    webidlDefineMethod(ctx, sr_proto, "setHTMLUnsafe", qjs_sr_set_html_unsafe, 1);
    webidlDefineMethod(ctx, sr_proto, "getElementById", qjs_sr_get_element_by_id, 1);

    const adopt_fn = JS_GetPropertyStr(ctx, global, "__capsurf_defineAdoptedStyleSheets");
    if (JS_IsFunction(ctx, adopt_fn)) {
        let args: [1]JSValue = [sr_proto];
        const r = unsafe { JS_Call(ctx, adopt_fn, global, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) fsClearException(ctx);
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, adopt_fn);

    const sr_ctor = JS_NewCFunction2(ctx, qjs_shadow_root_ctor, "ShadowRoot", 0, JS_CFUNC_constructor, 0);
    * = JS_SetConstructor(ctx, sr_ctor, sr_proto);
    * = JS_SetPrototype(ctx, sr_ctor, df_ctor);
    JS_FreeValue(ctx, df_ctor);
    JS_SetClassProto(ctx, g_shadow_root_class_id, sr_proto);
    * = JS_DefinePropertyValueStr(ctx, global, "ShadowRoot", JS_DupValue(ctx, sr_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (gt_obj.tag == JS_TAG_OBJECT) {
        * = JS_DefinePropertyValueStr(ctx, gt_obj, "ShadowRoot", JS_DupValue(ctx, sr_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    JS_FreeValue(ctx, sr_ctor);

    // Mount __capsurf_installChildNodeMethods, __capsurf_installParentNodeMethods, __capsurf_getHTMLImpl, __capsurf_register_fragment_shadow
    const install_child_fn = JS_NewCFunction2(ctx, qjs_install_child_node_methods, "__capsurf_installChildNodeMethods", 1, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_installChildNodeMethods", JS_DupValue(ctx, install_child_fn), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (gt_obj.tag == JS_TAG_OBJECT) {
        * = JS_DefinePropertyValueStr(ctx, gt_obj, "__capsurf_installChildNodeMethods", JS_DupValue(ctx, install_child_fn), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    JS_FreeValue(ctx, install_child_fn);

    const install_parent_fn = JS_NewCFunction2(ctx, qjs_install_parent_node_methods, "__capsurf_installParentNodeMethods", 1, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_installParentNodeMethods", JS_DupValue(ctx, install_parent_fn), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (gt_obj.tag == JS_TAG_OBJECT) {
        * = JS_DefinePropertyValueStr(ctx, gt_obj, "__capsurf_installParentNodeMethods", JS_DupValue(ctx, install_parent_fn), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    JS_FreeValue(ctx, install_parent_fn);

    const get_html_fn = JS_NewCFunction2(ctx, qjs_get_html_impl, "__capsurf_getHTMLImpl", 2, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_getHTMLImpl", JS_DupValue(ctx, get_html_fn), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (gt_obj.tag == JS_TAG_OBJECT) {
        * = JS_DefinePropertyValueStr(ctx, gt_obj, "__capsurf_getHTMLImpl", JS_DupValue(ctx, get_html_fn), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    JS_FreeValue(ctx, get_html_fn);

    webidlDefineMethod(ctx, global, "__capsurf_register_fragment_shadow", qjs_register_fragment_shadow_hook, 0);

    // Backfill ChildNode/ParentNode methods on prototypes registered earlier in registerNodeDomCore
    const char_data_ctor = JS_GetPropertyStr(ctx, global, "CharacterData");
    if (char_data_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, char_data_ctor)) {
        const char_data_proto = JS_GetPropertyStr(ctx, char_data_ctor, "prototype");
        installChildNodeMethodsOnProto(ctx, char_data_proto);
        JS_FreeValue(ctx, char_data_proto);
    }
    JS_FreeValue(ctx, char_data_ctor);

    const doc_type_ctor = JS_GetPropertyStr(ctx, global, "DocumentType");
    if (doc_type_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, doc_type_ctor)) {
        const doc_type_proto = JS_GetPropertyStr(ctx, doc_type_ctor, "prototype");
        installChildNodeMethodsOnProto(ctx, doc_type_proto);
        JS_FreeValue(ctx, doc_type_proto);
    }
    JS_FreeValue(ctx, doc_type_ctor);

    const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
    if (el_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, el_ctor)) {
        const el_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
        installParentNodeMethodsOnProto(ctx, el_proto);
        installChildNodeMethodsOnProto(ctx, el_proto);
        JS_FreeValue(ctx, el_proto);
    }
    JS_FreeValue(ctx, el_ctor);

    installCaretPositionAndShadowWrap(ctx, global);
}
