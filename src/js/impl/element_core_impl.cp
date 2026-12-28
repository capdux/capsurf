// src/js/impl/element_core_impl.cp
// Native CP implementation for core Element.prototype methods and properties

import { OwnedBytes } from "cap:col";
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
    JS_CFUNC_generic,
    JS_CFUNC_getter,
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
import { ttRequireHtml, ttRequireAttrValue, ttRequireAttrValueNS, ttRequireAttrValueNSForElem, ttConfigureCspFromHeader } from "./trusted_types_impl.cp";
import { registerScopedRegistryDoc } from "./html_element_impl.cp";

@c {
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
}

let g_element_core_state_class_id: u32 = 0;

struct ElementCoreState {
    shadow_root_wm: JSValue;
    wm_get: JSValue;
    wm_set: JSValue;
    wm_has: JSValue;
    orig_get_attribute: JSValue;
    orig_set_attribute: JSValue;
    orig_set_attribute_ns: JSValue;
    orig_remove_attribute: JSValue;
    orig_has_attribute: JSValue;
}

@c fn qjs_element_core_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_element_core_state_class_id)) {
        let s = unsafe { @as(*ElementCoreState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.shadow_root_wm);
        JS_FreeValueRT(rt, s.wm_get);
        JS_FreeValueRT(rt, s.wm_set);
        JS_FreeValueRT(rt, s.wm_has);
        JS_FreeValueRT(rt, s.orig_get_attribute);
        JS_FreeValueRT(rt, s.orig_set_attribute);
        JS_FreeValueRT(rt, s.orig_set_attribute_ns);
        JS_FreeValueRT(rt, s.orig_remove_attribute);
        JS_FreeValueRT(rt, s.orig_has_attribute);
        // QuickJS opaque ElementCoreState is heap-allocated and released in GC finalizer
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

@c fn qjs_element_core_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_element_core_state_class_id)) {
        const s = unsafe { @as(*ElementCoreState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.shadow_root_wm, mark_func);
        JS_MarkValue(rt, s.wm_get, mark_func);
        JS_MarkValue(rt, s.wm_set, mark_func);
        JS_MarkValue(rt, s.wm_has, mark_func);
        JS_MarkValue(rt, s.orig_get_attribute, mark_func);
        JS_MarkValue(rt, s.orig_set_attribute, mark_func);
        JS_MarkValue(rt, s.orig_set_attribute_ns, mark_func);
        JS_MarkValue(rt, s.orig_remove_attribute, mark_func);
        JS_MarkValue(rt, s.orig_has_attribute, mark_func);
    }
}

fn registerCoreStateClass(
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

fn getCoreState(ctx: *JSContext): (*ElementCoreState)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const holder = JS_GetPropertyStr(ctx, global, "__capsurf_element_core_state");
    defer JS_FreeValue(ctx, holder);
    if (holder.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(holder, g_element_core_state_class_id)) {
        return unsafe { @as(*ElementCoreState, @ptrCast(ptr)) };
    }
    return null;
}

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn jsValToAllocSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): OwnedBytes? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return OwnedBytes.fromSlice(alloc, s) catch null;
}

fn asciiLowerAlloc(alloc: std.mem.Allocator, s: []const u8): OwnedBytes? {
    let out = OwnedBytes.fromSlice(alloc, s) catch return null;
    let ms = out.asMutSlice();
    let i: usize = 0;
    while (i < ms.len) : (i += 1) {
        ms[i] = std.ascii.toLower(ms[i]);
    }
    return out;
}

fn hasPrefix(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.mem.eql(u8, s[0..prefix.len], prefix);
}

fn hasPrefixIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn isValidAttrName(name: []const u8): bool {
    if (name.len == 0) return false;
    for (c of name) {
        if (c == '\t' || c == '\n' || c == '\x0c' || c == '\r' || c == ' ' || c == 0 || c == '=' || c == '/' || c == '>') {
            return false;
        }
    }
    return true;
}

fn isValidNamespacePrefix(name: []const u8): bool {
    if (name.len == 0) return false;
    for (c of name) {
        if (c == '\t' || c == '\n' || c == '\x0c' || c == '\r' || c == ' ' || c == 0 || c == '/' || c == '>') {
            return false;
        }
    }
    return true;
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

fn attachShadowNative(ctx: *JSContext, host: JSValue, shadow: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, "__capsurf_attach_shadow_native");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    let args: [2]JSValue = [host, shadow];
    const shadow_nid_val = unsafe { JS_Call(ctx, fn_val, global, 2, @ptrCast(&args[0])) };
    defer JS_FreeValue(ctx, shadow_nid_val);
    if (jsIsException(shadow_nid_val)) {
        clearPendingException(ctx);
        return;
    }
    if (shadow_nid_val.tag == JS_TAG_INT || shadow_nid_val.tag == JS_TAG_FLOAT64) {
        let nid_i: i32 = 0;
        if (JS_ToInt32(ctx, unsafe { &nid_i }, shadow_nid_val) == 0 && nid_i > 0) {
            * = JS_SetPropertyStr(ctx, shadow, "_nid", JS_DupValue(ctx, shadow_nid_val));
        }
    }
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

fn bumpGlobalEpoch(ctx: *JSContext, name: [*:0]const u8) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const cur = JS_GetPropertyStr(ctx, global, name);
    defer JS_FreeValue(ctx, cur);
    let n: i32 = 0;
    if (cur.tag == JS_TAG_INT || cur.tag == JS_TAG_FLOAT64) {
        * = JS_ToInt32(ctx, &n, cur);
    }
    * = JS_SetPropertyStr(ctx, global, name, jsInt(n + 1));
}

fn checkOwnerDocHtmlJs(ctx: *JSContext, el: JSValue): i32 {
    let od = JS_GetPropertyStr(ctx, el, "_ownerDocument");
    if (od.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, od);
        od = JS_GetPropertyStr(ctx, el, "ownerDocument");
    }
    if (od.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, od);
        return -1;
    }
    defer JS_FreeValue(ctx, od);

    const ct = JS_GetPropertyStr(ctx, od, "_contentType");
    if (ct.tag == JS_TAG_STRING) {
        defer JS_FreeValue(ctx, ct);
        let ct_len: usize = 0;
        const ct_ptr = JS_ToCStringLen2(ctx, &ct_len, ct, 0);
        if (ct_ptr != null) {
            const is_html_doc = std.mem.eql(u8, unsafe { ct_ptr.?[0..ct_len] }, "text/html");
            JS_FreeCString(ctx, ct_ptr.?);
            return if (is_html_doc) 1 else 0;
        }
        return -1;
    }
    JS_FreeValue(ctx, ct);

    const ct_get = JS_GetPropertyStr(ctx, od, "contentType");
    defer JS_FreeValue(ctx, ct_get);
    if (ct_get.tag == JS_TAG_STRING) {
        let ct_len: usize = 0;
        const ct_ptr = JS_ToCStringLen2(ctx, &ct_len, ct_get, 0);
        if (ct_ptr != null) {
            const is_html_doc = std.mem.eql(u8, unsafe { ct_ptr.?[0..ct_len] }, "text/html");
            JS_FreeCString(ctx, ct_ptr.?);
            return if (is_html_doc) 1 else 0;
        }
    }
    return -1;
}

fn isHtmlElementJs(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT) return true;

    // Fast path: check _namespaceURI first to avoid _ownerDocument/contentType
    // and localName/tagName/parentElement lookups on elements with known NS.
    const ns_prop = JS_GetPropertyStr(ctx, el, "_namespaceURI");
    if (!jsIsUndefined(ns_prop)) {
        defer JS_FreeValue(ctx, ns_prop);
        if (jsIsNull(ns_prop)) return false;
        let ns_len: usize = 0;
        const ns_ptr = JS_ToCStringLen2(ctx, &ns_len, ns_prop, 0);
        if (ns_ptr == null) return false;
        const is_xhtml = std.mem.eql(u8, unsafe { ns_ptr.?[0..ns_len] }, "http://www.w3.org/1999/xhtml");
        JS_FreeCString(ctx, ns_ptr.?);
        if (!is_xhtml) return false;
        return checkOwnerDocHtmlJs(ctx, el) != 0;
    }
    JS_FreeValue(ctx, ns_prop);

    const doc_state = checkOwnerDocHtmlJs(ctx, el);
    if (doc_state == 0) return false;
    const is_html_doc_known = doc_state == 1;

    if (is_html_doc_known) {
        let raw_tag = JS_GetPropertyStr(ctx, el, "_tagName");
        if (raw_tag.tag != JS_TAG_STRING) {
            JS_FreeValue(ctx, raw_tag);
            raw_tag = JS_GetPropertyStr(ctx, el, "_nodeName");
        }
        if (raw_tag.tag == JS_TAG_STRING) {
            let rt_len: usize = 0;
            const rt_ptr = JS_ToCStringLen2(ctx, &rt_len, raw_tag, 0);
            if (rt_ptr != null) {
                const rt_slice = unsafe { rt_ptr.?[0..rt_len] };
                const has_colon = std.mem.indexOfScalar(u8, rt_slice, ':') != null;
                const is_foreign_self = std.ascii.eqlIgnoreCase(rt_slice, "svg") || std.ascii.eqlIgnoreCase(rt_slice, "math");
                JS_FreeCString(ctx, rt_ptr.?);
                JS_FreeValue(ctx, raw_tag);
                if (!has_colon && !is_foreign_self) return true;
            } else {
                JS_FreeValue(ctx, raw_tag);
            }
        } else {
            JS_FreeValue(ctx, raw_tag);
        }
    }

    let curr = JS_DupValue(ctx, el);
    let depth: usize = 0;
    while (curr.tag == JS_TAG_OBJECT && depth < 128) : (depth += 1) {
        if (depth > 0) {
            const c_ns = JS_GetPropertyStr(ctx, curr, "_namespaceURI");
            if (!jsIsUndefined(c_ns)) {
                defer JS_FreeValue(ctx, c_ns);
                JS_FreeValue(ctx, curr);
                if (jsIsNull(c_ns)) return false;
                let ns_len: usize = 0;
                const ns_ptr = JS_ToCStringLen2(ctx, &ns_len, c_ns, 0);
                if (ns_ptr != null) {
                    defer JS_FreeCString(ctx, ns_ptr.?);
                    return std.mem.eql(u8, unsafe { ns_ptr.?[0..ns_len] }, "http://www.w3.org/1999/xhtml");
                }
                return false;
            }
            JS_FreeValue(ctx, c_ns);
        }

        let tag_val = JS_GetPropertyStr(ctx, curr, "_localNameOverride");
        if (jsIsUndefined(tag_val) || jsIsNull(tag_val)) {
            JS_FreeValue(ctx, tag_val);
            tag_val = JS_GetPropertyStr(ctx, curr, "_tagName");
        }
        if (jsIsUndefined(tag_val) || jsIsNull(tag_val)) {
            JS_FreeValue(ctx, tag_val);
            tag_val = JS_GetPropertyStr(ctx, curr, "_nodeName");
        }
        if (jsIsUndefined(tag_val) || jsIsNull(tag_val)) {
            JS_FreeValue(ctx, tag_val);
            tag_val = JS_GetPropertyStr(ctx, curr, "localName");
        }
        if (jsIsUndefined(tag_val) || jsIsNull(tag_val)) {
            JS_FreeValue(ctx, tag_val);
            tag_val = JS_GetPropertyStr(ctx, curr, "tagName");
        }
        if (!jsIsUndefined(tag_val) && !jsIsNull(tag_val)) {
            let tag_len: usize = 0;
            const tag_ptr = JS_ToCStringLen2(ctx, &tag_len, tag_val, 0);
            if (tag_ptr != null) {
                const tag_s = unsafe { tag_ptr.?[0..tag_len] };
                const is_fo = depth > 0 && std.ascii.eqlIgnoreCase(tag_s, "foreignobject");
                const is_foreign = std.ascii.eqlIgnoreCase(tag_s, "svg") || std.ascii.eqlIgnoreCase(tag_s, "math");
                const is_html_root = std.ascii.eqlIgnoreCase(tag_s, "html");
                JS_FreeCString(ctx, tag_ptr.?);
                if (is_fo) {
                    JS_FreeValue(ctx, tag_val);
                    JS_FreeValue(ctx, curr);
                    return true;
                }
                if (is_foreign) {
                    JS_FreeValue(ctx, tag_val);
                    JS_FreeValue(ctx, curr);
                    return false;
                }
                if (is_html_root) {
                    JS_FreeValue(ctx, tag_val);
                    JS_FreeValue(ctx, curr);
                    return true;
                }
            }
        }
        JS_FreeValue(ctx, tag_val);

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

fn isHtmlDocumentJs(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT) return true;
    const alloc = std.heap.c_allocator;
    let od = JS_GetPropertyStr(ctx, el, "_ownerDocument");
    if (od.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, od);
        od = JS_GetPropertyStr(ctx, el, "ownerDocument");
    }
    defer JS_FreeValue(ctx, od);
    if (od.tag == JS_TAG_OBJECT) {
        const ct = JS_GetPropertyStr(ctx, od, "contentType");
        defer JS_FreeValue(ctx, ct);
        if (ct_s_ob := jsValToAllocSlice(ctx, ct, alloc)) {
            const ct_s = ct_s_ob.asSlice();
            return std.mem.eql(u8, ct_s, "text/html");
        }
        const ct2 = JS_GetPropertyStr(ctx, od, "_contentType");
        defer JS_FreeValue(ctx, ct2);
        if (ct2_s_ob := jsValToAllocSlice(ctx, ct2, alloc)) {
            const ct2_s = ct2_s_ob.asSlice();
            return std.mem.eql(u8, ct2_s, "text/html");
        }
    }
    return true;
}

fn lookupXmlnsAttrUpwards(ctx: *JSContext, el: JSValue, prefix: JSValue): JSValue {
    if (prefix.tag != JS_TAG_STRING) return jsNull();
    const alloc = std.heap.c_allocator;
    const pfx_s_ob = jsValToAllocSlice(ctx, prefix, alloc) orelse return jsNull();
    const pfx_s = pfx_s_ob.asSlice();
    if (pfx_s.len == 0) return jsNull();
    if (std.mem.eql(u8, pfx_s, "xml")) return jsNewString(ctx, "http://www.w3.org/XML/1998/namespace");
    if (std.mem.eql(u8, pfx_s, "xmlns")) return jsNewString(ctx, "http://www.w3.org/2000/xmlns/");

    let xmlns_ob = OwnedBytes.init(alloc);
    xmlns_ob.appendFmt("xmlns:{s}", .{ pfx_s }) catch return jsNull();
    const xmlns_name = xmlns_ob.asSlice();
    const xmlns_js = jsNewString(ctx, xmlns_name);
    defer JS_FreeValue(ctx, xmlns_js);

    let curr = JS_DupValue(ctx, el);
    let guard: i32 = 0;
    while (curr.tag == JS_TAG_OBJECT && guard < 4096) : (guard += 1) {
        const attr_v = callMethod1(ctx, curr, "getAttribute", xmlns_js);
        if (jsIsException(attr_v)) {
            clearPendingException(ctx);
        } else if (attr_v.tag == JS_TAG_STRING) {
            if (val_s_ob := jsValToAllocSlice(ctx, attr_v, alloc)) {
                const val_s = val_s_ob.asSlice();
                const is_non_empty = val_s.len > 0;
                if (is_non_empty) {
                    JS_FreeValue(ctx, curr);
                    return attr_v;
                }
            }
            JS_FreeValue(ctx, attr_v);
            JS_FreeValue(ctx, curr);
            return jsNull();
        } else {
            JS_FreeValue(ctx, attr_v);
        }
        const next = JS_GetPropertyStr(ctx, curr, "parentNode");
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    return jsNull();
}

fn resolveAttrListNamespaces(ctx: *JSContext, el: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    const resolved_v = JS_GetPropertyStr(ctx, el, "_attrNsResolved");
    const is_resolved = JS_ToBool(ctx, resolved_v) > 0;
    JS_FreeValue(ctx, resolved_v);
    if (is_resolved) return;

    if (isHtmlDocumentJs(ctx, el)) {
        * = JS_SetPropertyStr(ctx, el, "_attrNsResolved", jsBool(true));
        return;
    }

    const attr_list = JS_GetPropertyStr(ctx, el, "_attrList");
    defer JS_FreeValue(ctx, attr_list);
    if (!JS_IsArray(attr_list)) return;

    // Set before lookup to guard against re-entrant getAttribute -> ensureAttrsSynced on `el`.
    * = JS_SetPropertyStr(ctx, el, "_attrNsResolved", jsBool(true));

    const len = getArrayLen(ctx, attr_list);
    let all_resolved = true;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, attr_list, i);
        if (item.tag == JS_TAG_OBJECT) {
            const item_ns = JS_GetPropertyStr(ctx, item, "namespaceURI");
            if (jsIsNull(item_ns) || jsIsUndefined(item_ns)) {
                const item_pfx = JS_GetPropertyStr(ctx, item, "prefix");
                if (item_pfx.tag == JS_TAG_STRING) {
                    let ns_res = callMethod1(ctx, el, "lookupNamespaceURI", item_pfx);
                    if (jsIsException(ns_res)) {
                        clearPendingException(ctx);
                        ns_res = lookupXmlnsAttrUpwards(ctx, el, item_pfx);
                    } else if (ns_res.tag != JS_TAG_STRING) {
                        JS_FreeValue(ctx, ns_res);
                        ns_res = lookupXmlnsAttrUpwards(ctx, el, item_pfx);
                    }
                    if (ns_res.tag == JS_TAG_STRING) {
                        * = JS_SetPropertyStr(ctx, item, "namespaceURI", ns_res);
                    } else {
                        JS_FreeValue(ctx, ns_res);
                        all_resolved = false;
                    }
                }
                JS_FreeValue(ctx, item_pfx);
            }
            JS_FreeValue(ctx, item_ns);
        }
        JS_FreeValue(ctx, item);
    }
    if (!all_resolved) {
        * = JS_SetPropertyStr(ctx, el, "_attrNsResolved", jsBool(false));
    }
}

fn ensureAttrsSynced(ctx: *JSContext, el: JSValue) {
    const attrs = JS_GetPropertyStr(ctx, el, "_attrs");
    const has_attrs = attrs.tag == JS_TAG_OBJECT;
    JS_FreeValue(ctx, attrs);
    if (!has_attrs) {
        const res = callMethod0(ctx, el, "_syncAttrs");
        if (jsIsException(res)) clearPendingException(ctx);
        JS_FreeValue(ctx, res);
    }
    resolveAttrListNamespaces(ctx, el);
}

fn ecGetOrCreateGlobalWeakMap(ctx: *JSContext, prop_name: [*c]const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const existing = JS_GetPropertyStr(ctx, global, prop_name);
    if (!jsIsException(existing) && existing.tag == JS_TAG_OBJECT) return existing;
    if (jsIsException(existing)) clearPendingException(ctx) else JS_FreeValue(ctx, existing);
    const wm_ctor = JS_GetPropertyStr(ctx, global, "WeakMap");
    defer JS_FreeValue(ctx, wm_ctor);
    if (!JS_IsFunction(ctx, wm_ctor)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    const wm = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(wm)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    * = JS_DefinePropertyValueStr(ctx, global, prop_name, JS_DupValue(ctx, wm), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    return wm;
}

fn ecWeakMapGet(ctx: *JSContext, prop_name: [*c]const u8, el: JSValue): JSValue {
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const wm = ecGetOrCreateGlobalWeakMap(ctx, prop_name);
    defer JS_FreeValue(ctx, wm);
    if (wm.tag != JS_TAG_OBJECT) return jsUndefined();
    const get_fn = JS_GetPropertyStr(ctx, wm, "get");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsUndefined();
    let args: [1]JSValue = [el];
    const r = unsafe { JS_Call(ctx, get_fn, wm, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return r;
}

fn ecWeakMapSet(ctx: *JSContext, prop_name: [*c]const u8, el: JSValue, val: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    const wm = ecGetOrCreateGlobalWeakMap(ctx, prop_name);
    defer JS_FreeValue(ctx, wm);
    if (wm.tag != JS_TAG_OBJECT) return;
    const set_fn = JS_GetPropertyStr(ctx, wm, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    let args: [2]JSValue = [el, val];
    const r = unsafe { JS_Call(ctx, set_fn, wm, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
}

fn clearAriaOrPopoverExplicit(ctx: *JSContext, el: JSValue, key_lower: []const u8) {
    if (std.mem.eql(u8, key_lower, "popovertarget")) {
        const setting = ecWeakMapGet(ctx, "__capsurf_settingPopoverTargetMap", el);
        const is_setting = JS_ToBool(ctx, setting) > 0;
        JS_FreeValue(ctx, setting);
        if (!is_setting) {
            ecWeakMapSet(ctx, "__capsurf_popoverTargetExplicitMap", el, jsNull());
        }
    }
    if (hasPrefix(key_lower, "aria-")) {
        const setting = JS_GetPropertyStr(ctx, el, "_settingAriaRef");
        const is_setting = JS_ToBool(ctx, setting) > 0;
        JS_FreeValue(ctx, setting);
        if (!is_setting) {
            const aria_map = JS_GetPropertyStr(ctx, el, "_ariaExplicitMap");
            if (aria_map.tag == JS_TAG_OBJECT) {
                const key_js = jsNewString(ctx, key_lower);
                const del_res = callMethod1(ctx, aria_map, "delete", key_js);
                JS_FreeValue(ctx, del_res);
                JS_FreeValue(ctx, key_js);
            }
            JS_FreeValue(ctx, aria_map);
        }
    }
}

fn getArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!JS_IsArray(arr)) return 0;
    const len_val = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, len_val);
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_val);
    if (len_i <= 0) return 0;
    return @as(u32, @intCast(len_i));
}

fn mapGet(ctx: *JSContext, map_obj: JSValue, key_js: JSValue): JSValue {
    if (map_obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const res = callMethod1(ctx, map_obj, "get", key_js);
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return res;
}

fn mapHas(ctx: *JSContext, map_obj: JSValue, key_js: JSValue): bool {
    if (map_obj.tag != JS_TAG_OBJECT) return false;
    const res = callMethod1(ctx, map_obj, "has", key_js);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return false;
    }
    return JS_ToBool(ctx, res) > 0;
}

fn mapSet(ctx: *JSContext, map_obj: JSValue, key_js: JSValue, val_js: JSValue) {
    if (map_obj.tag != JS_TAG_OBJECT) return;
    const res = callMethod2(ctx, map_obj, "set", key_js, val_js);
    if (jsIsException(res)) clearPendingException(ctx);
    JS_FreeValue(ctx, res);
}

fn mapDelete(ctx: *JSContext, map_obj: JSValue, key_js: JSValue) {
    if (map_obj.tag != JS_TAG_OBJECT) return;
    const res = callMethod1(ctx, map_obj, "delete", key_js);
    if (jsIsException(res)) clearPendingException(ctx);
    JS_FreeValue(ctx, res);
}

fn syncAttributesMap(ctx: *JSContext, el: JSValue) {
    const am = JS_GetPropertyStr(ctx, el, "_attributesMap");
    if (am.tag == JS_TAG_OBJECT) {
        const res = callMethod0(ctx, am, "_sync");
        if (jsIsException(res)) clearPendingException(ctx);
        JS_FreeValue(ctx, res);
    }
    JS_FreeValue(ctx, am);
}

pub fn ecSetRawAttrNoNonce(ctx: *JSContext, el: JSValue, name_js: JSValue, val_js: JSValue) {
    if (core := getCoreState(ctx)) {
        if (JS_IsFunction(ctx, core.orig_set_attribute)) {
            let call_args: [2]JSValue = [name_js, val_js];
            const res = unsafe { JS_Call(ctx, core.orig_set_attribute, el, 2, @ptrCast(&call_args[0])) };
            if (jsIsException(res)) clearPendingException(ctx);
            JS_FreeValue(ctx, res);
        }
    }
    syncAttributesMap(ctx, el);
}

fn notifyAttrMutation(ctx: *JSContext, el: JSValue, attr_name_js: JSValue, attr_ns_js: JSValue, old_val_js: JSValue) {
    bumpGlobalEpoch(ctx, "__treeSeq");
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const notify_fn = JS_GetPropertyStr(ctx, global, "notifyMutation");
    defer JS_FreeValue(ctx, notify_fn);
    if (!JS_IsFunction(ctx, notify_fn)) return;
    const rec_factory = JS_GetPropertyStr(ctx, global, "__capsurf_createMutationRecord");
    defer JS_FreeValue(ctx, rec_factory);
    const mr_set = JS_GetPropertyStr(ctx, global, "__capsurf_mrSetField");
    defer JS_FreeValue(ctx, mr_set);
    let rec = jsUndefined();
    let is_native_mr = false;
    if (JS_IsFunction(ctx, rec_factory)) {
        const type_js = jsNewString(ctx, "attributes");
        let args: [2]JSValue = [type_js, el];
        rec = unsafe { JS_Call(ctx, rec_factory, global, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, type_js);
        is_native_mr = true;
    } else {
        rec = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, rec, "type", jsNewString(ctx, "attributes"));
        * = JS_SetPropertyStr(ctx, rec, "target", JS_DupValue(ctx, el));
    }
    if (jsIsException(rec)) {
        clearPendingException(ctx);
        return;
    }
    if (is_native_mr && JS_IsFunction(ctx, mr_set)) {
        const k_an = jsNewString(ctx, "attributeName");
        let a1: [3]JSValue = [rec, k_an, attr_name_js];
        const r1 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a1[0])) };
        JS_FreeValue(ctx, k_an);
        if (jsIsException(r1)) clearPendingException(ctx) else JS_FreeValue(ctx, r1);
        if (!jsIsUndefined(attr_ns_js)) {
            const k_ns = jsNewString(ctx, "attributeNamespace");
            let a2: [3]JSValue = [rec, k_ns, attr_ns_js];
            const r2 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a2[0])) };
            JS_FreeValue(ctx, k_ns);
            if (jsIsException(r2)) clearPendingException(ctx) else JS_FreeValue(ctx, r2);
        }
        const k_ov = jsNewString(ctx, "oldValue");
        let a3: [3]JSValue = [rec, k_ov, old_val_js];
        const r3 = unsafe { JS_Call(ctx, mr_set, global, 3, @ptrCast(&a3[0])) };
        JS_FreeValue(ctx, k_ov);
        if (jsIsException(r3)) clearPendingException(ctx) else JS_FreeValue(ctx, r3);
    } else {
        * = JS_SetPropertyStr(ctx, rec, "attributeName", JS_DupValue(ctx, attr_name_js));
        if (!jsIsUndefined(attr_ns_js)) {
            * = JS_SetPropertyStr(ctx, rec, "attributeNamespace", JS_DupValue(ctx, attr_ns_js));
        }
        * = JS_SetPropertyStr(ctx, rec, "oldValue", JS_DupValue(ctx, old_val_js));
    }
    let n_args: [1]JSValue = [rec];
    const r = unsafe { JS_Call(ctx, notify_fn, global, 1, @ptrCast(&n_args[0])) };
    if (jsIsException(r)) clearPendingException(ctx);
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, rec);
    // Sync formAssociatedCallback / formDisabledCallback on form/disabled/id mutations.
    if (attr_name_js.tag == JS_TAG_STRING) {
        let an_len: usize = 0;
        const an_ptr = JS_ToCStringLen2(ctx, &an_len, attr_name_js, 0);
        if (an_ptr != null) {
            const an = unsafe { an_ptr.?[0..an_len] };
            const is_form_attr = std.ascii.eqlIgnoreCase(an, "form");
            const is_dis_attr = std.ascii.eqlIgnoreCase(an, "disabled");
            const is_id_attr = std.ascii.eqlIgnoreCase(an, "id");
            JS_FreeCString(ctx, an_ptr);
            if (is_form_attr || is_dis_attr || is_id_attr) {
                const sf = JS_GetPropertyStr(ctx, global, "__capsurf_syncFaceState");
                if (JS_IsFunction(ctx, sf)) {
                    let sargs: [1]JSValue = [el];
                    const sr = unsafe { JS_Call(ctx, sf, global, 1, @ptrCast(&sargs[0])) };
                    if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
                    if (is_dis_attr || is_id_attr) {
                        const qsa = JS_GetPropertyStr(ctx, el, "querySelectorAll");
                        const doc_q = if (is_id_attr) JS_GetPropertyStr(ctx, el, "ownerDocument") else jsUndefined();
                        const q_root = if (is_id_attr && doc_q.tag == JS_TAG_OBJECT) doc_q else el;
                        const q_fn = if (is_id_attr && doc_q.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc_q, "querySelectorAll") else qsa;
                        if (JS_IsFunction(ctx, q_fn)) {
                            const sel_s = jsNewString(ctx, if (is_id_attr) "[form]" else "*");
                            let qargs: [1]JSValue = [sel_s];
                            const nl = unsafe { JS_Call(ctx, q_fn, q_root, 1, @ptrCast(&qargs[0])) };
                            JS_FreeValue(ctx, sel_s);
                            if (!jsIsException(nl) && nl.tag == JS_TAG_OBJECT) {
                                const len_v = JS_GetPropertyStr(ctx, nl, "length");
                                let nlen: i32 = 0;
                                * = JS_ToInt32(ctx, &nlen, len_v);
                                JS_FreeValue(ctx, len_v);
                                let qi: i32 = 0;
                                while (qi < nlen && qi < 512) : (qi += 1) {
                                    const node = JS_GetPropertyUint32(ctx, nl, @as(u32, @intCast(qi)));
                                    if (node.tag == JS_TAG_OBJECT) {
                                        let nargs: [1]JSValue = [node];
                                        const nr = unsafe { JS_Call(ctx, sf, global, 1, @ptrCast(&nargs[0])) };
                                        if (jsIsException(nr)) clearPendingException(ctx) else JS_FreeValue(ctx, nr);
                                    }
                                    JS_FreeValue(ctx, node);
                                }
                            } else if (jsIsException(nl)) {
                                clearPendingException(ctx);
                            }
                            JS_FreeValue(ctx, nl);
                        }
                        if (is_id_attr && doc_q.tag == JS_TAG_OBJECT) JS_FreeValue(ctx, q_fn);
                        JS_FreeValue(ctx, doc_q);
                        JS_FreeValue(ctx, qsa);
                    }
                }
                JS_FreeValue(ctx, sf);
            }
        }
    }
}

fn notifyCeAttrChanged(ctx: *JSContext, el: JSValue, name_js: JSValue, old_val_js: JSValue, new_val_js: JSValue, ns_js: JSValue) {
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

fn isDisplayNoneCss(val: []const u8): bool {
    // Match /(?:^|;)\s*display\s*:\s*none\b/i
    let i: usize = 0;
    while (i <= val.len) {
        while (i < val.len && (val[i] == ' ' || val[i] == '\t' || val[i] == '\n' || val[i] == '\r' || val[i] == '\x0c')) : (i += 1) {}
        if (i + 7 <= val.len && std.ascii.eqlIgnoreCase(val[i..i + 7], "display")) {
            let j = i + 7;
            while (j < val.len && (val[j] == ' ' || val[j] == '\t' || val[j] == '\n' || val[j] == '\r')) : (j += 1) {}
            if (j < val.len && val[j] == ':') {
                j += 1;
                while (j < val.len && (val[j] == ' ' || val[j] == '\t' || val[j] == '\n' || val[j] == '\r')) : (j += 1) {}
                if (j + 4 <= val.len && std.ascii.eqlIgnoreCase(val[j..j + 4], "none")) {
                    const after = j + 4;
                    if (after == val.len || !(std.ascii.isAlphanumeric(val[after]) || val[after] == '_' || val[after] == '-')) {
                        return true;
                    }
                }
            }
        }
        while (i < val.len && val[i] != ';') : (i += 1) {}
        if (i >= val.len) break;
        i += 1;
    }
    return false;
}

fn getElementTagLower(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    const tag_val = JS_GetPropertyStr(ctx, el, "tagName");
    defer JS_FreeValue(ctx, tag_val);
    if (jsIsUndefined(tag_val) || jsIsNull(tag_val)) return null;
    const raw_ob = jsValToAllocSlice(ctx, tag_val, alloc) orelse return null;
    let ob = asciiLowerAlloc(alloc, raw_ob.asSlice()) orelse return null;
    return ob.toOwnedSlice() catch null;
}

fn isElementConnected(ctx: *JSContext, el: JSValue): bool {
    const v = JS_GetPropertyStr(ctx, el, "isConnected");
    defer JS_FreeValue(ctx, v);
    return JS_ToBool(ctx, v) > 0;
}

// ---------------------------------------------------------------------------
// Attribute Methods
// ---------------------------------------------------------------------------

@c fn qjs_element_get_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getAttribute' on 'Element': 1 argument required, but only 0 present.");
    const alloc = std.heap.c_allocator;
    const name_arg = unsafe { argv[0] };
    const raw_name_ob = jsValToAllocSlice(ctx, name_arg, alloc) orelse return jsNull();
    const raw_name = raw_name_ob.asSlice();
    const is_html = isHtmlElementJs(ctx, this_val);
    const key_ob = if (is_html) (asciiLowerAlloc(alloc, raw_name) orelse return jsNull()) else (OwnedBytes.fromSlice(alloc, raw_name) catch return jsNull());
    const key = key_ob.asSlice();
    ensureAttrsSynced(ctx, this_val);

    const attr_list = JS_GetPropertyStr(ctx, this_val, "_attrList");
    defer JS_FreeValue(ctx, attr_list);
    if (JS_IsArray(attr_list)) {
        const len = getArrayLen(ctx, attr_list);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, attr_list, i);
            const item_name_v = JS_GetPropertyStr(ctx, item, "name");
            if (item_name_ob := jsValToAllocSlice(ctx, item_name_v, alloc)) {
                const item_name = item_name_ob.asSlice();
                const matched = if (is_html)
                    std.mem.eql(u8, item_name, key)
                else
                    (std.mem.eql(u8, item_name, key) || (std.mem.eql(u8, key, "xmlns") && std.ascii.eqlIgnoreCase(item_name, "xmlns")));
                if (matched) {
                    const val = JS_GetPropertyStr(ctx, item, "value");
                    JS_FreeValue(ctx, item_name_v);
                    JS_FreeValue(ctx, item);
                    return val;
                }
            }
            JS_FreeValue(ctx, item_name_v);
            JS_FreeValue(ctx, item);
        }
    }

    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    if (attrs.tag == JS_TAG_OBJECT) {
        const key_js = jsNewString(ctx, key);
        const entry = mapGet(ctx, attrs, key_js);
        JS_FreeValue(ctx, key_js);
        if (entry.tag == JS_TAG_OBJECT) {
            const val = JS_GetPropertyStr(ctx, entry, "value");
            JS_FreeValue(ctx, entry);
            return val;
        }
        JS_FreeValue(ctx, entry);
        if (is_html && !JS_IsArray(attr_list)) {
            if (core := getCoreState(ctx)) {
                if (JS_IsFunction(ctx, core.orig_get_attribute)) {
                    let call_args: [1]JSValue = [name_arg];
                    const res = unsafe { JS_Call(ctx, core.orig_get_attribute, this_val, 1, @ptrCast(&call_args[0])) };
                    if (!jsIsNull(res) && !jsIsException(res)) return res;
                    if (jsIsException(res)) clearPendingException(ctx);
                    JS_FreeValue(ctx, res);
                }
            }
        }
        return jsNull();
    }

    if (is_html) {
        if (core := getCoreState(ctx)) {
            if (JS_IsFunction(ctx, core.orig_get_attribute)) {
                let call_args: [1]JSValue = [name_arg];
                return unsafe { JS_Call(ctx, core.orig_get_attribute, this_val, 1, @ptrCast(&call_args[0])) };
            }
        }
    }
    return jsNull();
}

@c fn qjs_element_set_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        const msg = if (argc == 0)
            "Failed to execute 'setAttribute' on 'Element': 2 arguments required, but only 0 present."
        else
            "Failed to execute 'setAttribute' on 'Element': 2 arguments required, but only 1 present.";
        return webidlThrowTypeError(ctx, msg);
    }
    const alloc = std.heap.c_allocator;
    const name_arg = unsafe { argv[0] };
    const val_arg = unsafe { argv[1] };
    const raw_name_ob = jsValToAllocSlice(ctx, name_arg, alloc) orelse return jsException();
    const raw_name = raw_name_ob.asSlice();
    if (!isValidAttrName(raw_name)) {
        let msg_ob = OwnedBytes.init(alloc);
        msg_ob.appendFmt("Failed to execute 'setAttribute' on 'Element': '{s}' is not a valid attribute name.", .{raw_name}) catch {};
        const msg = if (msg_ob.len > 0) msg_ob.asSlice() else "Invalid attribute name";
        return throwDomErrorWithCode(ctx, msg, "InvalidCharacterError", 5);
    }

    const is_html = isHtmlElementJs(ctx, this_val);
    const key_ob = if (is_html) (asciiLowerAlloc(alloc, raw_name) orelse return jsException()) else (OwnedBytes.fromSlice(alloc, raw_name) catch return jsException());
    const key = key_ob.asSlice();
    clearAriaOrPopoverExplicit(ctx, this_val, key);

    const elem_tag_v = JS_GetPropertyStr(ctx, this_val, "tagName");
    defer JS_FreeValue(ctx, elem_tag_v);
    let elem_tag_ob = OwnedBytes.init(alloc);
    if (elem_tag_v.tag == JS_TAG_STRING) {
        if (et_ob := jsValToAllocSlice(ctx, elem_tag_v, alloc)) {
            elem_tag_ob = et_ob;
        }
    }
    const elem_ns_v = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
    defer JS_FreeValue(ctx, elem_ns_v);
    let elem_ns_ob = OwnedBytes.init(alloc);
    if (elem_ns_v.tag == JS_TAG_STRING) {
        if (en_ob := jsValToAllocSlice(ctx, elem_ns_v, alloc)) {
            elem_ns_ob = en_ob;
        }
    }
    const checked_val = ttRequireAttrValueNSForElem(ctx, this_val, elem_tag_ob.asSlice(), elem_ns_ob.asSlice(), key, "", val_arg);
    if (jsIsException(checked_val)) return jsException();
    defer JS_FreeValue(ctx, checked_val);
    const val_str_ob = jsValToAllocSlice(ctx, checked_val, alloc) orelse return jsException();

    const val_str = val_str_ob.asSlice();
    const val_js = jsNewString(ctx, val_str);
    defer JS_FreeValue(ctx, val_js);
    const key_js = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, key_js);

    if (std.mem.eql(u8, key, "class") || std.mem.eql(u8, key, "style")) {
        callGlobal1(ctx, "__capsurf_ensureBeforeChangeSnapshot", this_val);
    }
    if (std.mem.eql(u8, key, "nonce")) {
        * = JS_DefinePropertyValueStr(ctx, this_val, "_cryptographicNonce", JS_DupValue(ctx, val_js), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
    }

    ensureAttrsSynced(ctx, this_val);

    let existing = jsNull();
    let attr_list = JS_GetPropertyStr(ctx, this_val, "_attrList");
    if (JS_IsArray(attr_list)) {
        const len = getArrayLen(ctx, attr_list);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, attr_list, i);
            const item_name_v = JS_GetPropertyStr(ctx, item, "name");
            if (item_name_ob := jsValToAllocSlice(ctx, item_name_v, alloc)) {
                const item_name = item_name_ob.asSlice();
                const matched = if (is_html) std.ascii.eqlIgnoreCase(item_name, key) else std.mem.eql(u8, item_name, key);
                if (matched) {
                    existing = item;
                    JS_FreeValue(ctx, item_name_v);
                    break;
                }
            }
            JS_FreeValue(ctx, item_name_v);
            JS_FreeValue(ctx, item);
        }
    }

    let old_val = jsNull();
    let attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    if (existing.tag == JS_TAG_OBJECT) {
        old_val = JS_GetPropertyStr(ctx, existing, "value");
        * = JS_SetPropertyStr(ctx, existing, "value", JS_DupValue(ctx, val_js));
    } else {
        if (attrs.tag == JS_TAG_OBJECT) {
            const prev_entry = mapGet(ctx, attrs, key_js);
            if (prev_entry.tag == JS_TAG_OBJECT) {
                old_val = JS_GetPropertyStr(ctx, prev_entry, "value");
            }
            JS_FreeValue(ctx, prev_entry);
        }
        const entry = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, entry, "name", JS_DupValue(ctx, key_js));
        * = JS_SetPropertyStr(ctx, entry, "value", JS_DupValue(ctx, val_js));
        * = JS_SetPropertyStr(ctx, entry, "namespaceURI", jsNull());
        * = JS_SetPropertyStr(ctx, entry, "prefix", jsNull());
        * = JS_SetPropertyStr(ctx, entry, "localName", JS_DupValue(ctx, key_js));
        if (!JS_IsArray(attr_list)) {
            JS_FreeValue(ctx, attr_list);
            attr_list = JS_NewArray(ctx);
            * = JS_SetPropertyStr(ctx, this_val, "_attrList", JS_DupValue(ctx, attr_list));
        }
        const push_res = callMethod1(ctx, attr_list, "push", entry);
        JS_FreeValue(ctx, push_res);
        JS_FreeValue(ctx, entry);
    }
    JS_FreeValue(ctx, existing);
    JS_FreeValue(ctx, attr_list);

    if (attrs.tag == JS_TAG_OBJECT) {
        const map_entry = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, map_entry, "name", JS_DupValue(ctx, key_js));
        * = JS_SetPropertyStr(ctx, map_entry, "value", JS_DupValue(ctx, val_js));
        mapSet(ctx, attrs, key_js, map_entry);
        JS_FreeValue(ctx, map_entry);
    }
    JS_FreeValue(ctx, attrs);

    bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
    bumpGlobalEpoch(ctx, "__capsurf_domMutationEpoch");
    if (std.ascii.eqlIgnoreCase(key, "style")) {
        bumpGlobalEpoch(ctx, "__capsurf_inlineStyleEpoch");
        * = JS_SetPropertyStr(ctx, this_val, "_displayNone", jsBool(isDisplayNoneCss(val_str)));
        * = JS_SetPropertyStr(ctx, this_val, "_styleCascadeText", jsUndefined());
    } else if (std.ascii.eqlIgnoreCase(key, "async")) {
        callGlobal1(ctx, "__capsurf_clearScriptForceAsync", this_val);
    } else if (std.ascii.eqlIgnoreCase(key, "id")) {
        if (isElementConnected(ctx, this_val)) {
            callGlobal0(ctx, "__capsurf_syncNamedGlobals");
        }
    } else if (std.ascii.eqlIgnoreCase(key, "name")) {
        if (isElementConnected(ctx, this_val)) {
            callGlobal0(ctx, "__capsurf_syncNamedGlobals");
        }
    } else if (std.ascii.eqlIgnoreCase(key, "selected")) {
        if (tag_l := getElementTagLower(ctx, this_val, alloc)) {
            if (std.mem.eql(u8, tag_l, "option")) {
                * = JS_SetPropertyStr(ctx, this_val, "_selected", jsBool(true));
            }
        }
    }

    if (core := getCoreState(ctx)) {
        if (JS_IsFunction(ctx, core.orig_set_attribute)) {
            let call_args: [2]JSValue = [key_js, val_js];
            const res = unsafe { JS_Call(ctx, core.orig_set_attribute, this_val, 2, @ptrCast(&call_args[0])) };
            if (jsIsException(res)) clearPendingException(ctx);
            JS_FreeValue(ctx, res);
        }
    }

    if (key.len > 2 && key[0] == 'o' && key[1] == 'n') {
        callGlobal3(ctx, "__capsurf_syncContentEventHandlerAttr", this_val, key_js, val_js);
    }
    syncAttributesMap(ctx, this_val);
    notifyAttrMutation(ctx, this_val, key_js, jsUndefined(), old_val);
    notifyCeAttrChanged(ctx, this_val, key_js, old_val, val_js, jsNull());
    JS_FreeValue(ctx, old_val);

    if (std.mem.eql(u8, key, "class") || std.mem.eql(u8, key, "style")) {
        callGlobal1(ctx, "__capsurf_notifyCssStyleChange", this_val);
    }
    if (std.mem.eql(u8, key, "slot")) {
        const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
        if (p.tag == JS_TAG_OBJECT) {
            const sr = JS_GetPropertyStr(ctx, p, "_shadowRoot");
            if (sr.tag == JS_TAG_OBJECT) {
                callGlobal1(ctx, "__capsurf_scheduleSlotChange", p);
            }
            JS_FreeValue(ctx, sr);
        }
        JS_FreeValue(ctx, p);
    }
    if ((std.mem.eql(u8, key, "rel") || std.mem.eql(u8, key, "href")) && isElementConnected(ctx, this_val)) {
        if (tag_l := getElementTagLower(ctx, this_val, alloc)) {
            if (std.mem.eql(u8, tag_l, "link")) {
                callGlobal1(ctx, "__capsurf_triggerLinkLoad", this_val);
            }
        }
    }
    if ((std.mem.eql(u8, key, "src") || std.mem.eql(u8, key, "data") || std.mem.eql(u8, key, "srcdoc") || std.mem.eql(u8, key, "loading") || std.mem.eql(u8, key, "hidden")) && isElementConnected(ctx, this_val)) {
        if (tag_l := getElementTagLower(ctx, this_val, alloc)) {
            if (std.mem.eql(u8, tag_l, "iframe") ||
                ((std.mem.eql(u8, tag_l, "frame") || std.mem.eql(u8, tag_l, "embed")) && std.mem.eql(u8, key, "src")) ||
                (std.mem.eql(u8, tag_l, "object") && std.mem.eql(u8, key, "data"))) {
                callGlobal3(ctx, "__capsurf_on_iframe_attr_changed", this_val, key_js, val_js);
            }
        }
    }

    return jsUndefined();
}

@c fn qjs_element_remove_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'removeAttribute' on 'Element': 1 argument required, but only 0 present.");
    const alloc = std.heap.c_allocator;
    const name_arg = unsafe { argv[0] };
    const raw_name_ob = jsValToAllocSlice(ctx, name_arg, alloc) orelse return jsUndefined();
    const raw_name = raw_name_ob.asSlice();
    const is_html = isHtmlElementJs(ctx, this_val);
    const key_ob = if (is_html) (asciiLowerAlloc(alloc, raw_name) orelse return jsUndefined()) else (OwnedBytes.fromSlice(alloc, raw_name) catch return jsUndefined());
    const key = key_ob.asSlice();
    const key_js = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, key_js);

    clearAriaOrPopoverExplicit(ctx, this_val, key);
    if (std.mem.eql(u8, key, "class") || std.mem.eql(u8, key, "style")) {
        callGlobal1(ctx, "__capsurf_ensureBeforeChangeSnapshot", this_val);
    }
    ensureAttrsSynced(ctx, this_val);

    let old_val = jsNull();
    const attr_list = JS_GetPropertyStr(ctx, this_val, "_attrList");
    if (JS_IsArray(attr_list)) {
        const len = getArrayLen(ctx, attr_list);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, attr_list, i);
            const item_name_v = JS_GetPropertyStr(ctx, item, "name");
            if (item_name_ob := jsValToAllocSlice(ctx, item_name_v, alloc)) {
                const item_name = item_name_ob.asSlice();
                const matched = std.mem.eql(u8, item_name, key);
                if (matched) {
                    old_val = JS_GetPropertyStr(ctx, item, "value");
                    const sp_res = callMethod2(ctx, attr_list, "splice", jsInt(@as(i32, @intCast(i))), jsInt(1));
                    JS_FreeValue(ctx, sp_res);
                    JS_FreeValue(ctx, item_name_v);
                    JS_FreeValue(ctx, item);
                    break;
                }
            }
            JS_FreeValue(ctx, item_name_v);
            JS_FreeValue(ctx, item);
        }
    }
    JS_FreeValue(ctx, attr_list);

    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    if (attrs.tag == JS_TAG_OBJECT) {
        if (jsIsNull(old_val)) {
            const prev_entry = mapGet(ctx, attrs, key_js);
            if (prev_entry.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, old_val);
                old_val = JS_GetPropertyStr(ctx, prev_entry, "value");
            }
            JS_FreeValue(ctx, prev_entry);
        }
        mapDelete(ctx, attrs, key_js);
    }
    JS_FreeValue(ctx, attrs);

    if (std.ascii.eqlIgnoreCase(key, "async")) {
        callGlobal1(ctx, "__capsurf_clearScriptForceAsync", this_val);
    } else if (std.ascii.eqlIgnoreCase(key, "slot")) {
        const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
        if (p.tag == JS_TAG_OBJECT) {
            const sr = JS_GetPropertyStr(ctx, p, "_shadowRoot");
            if (sr.tag == JS_TAG_OBJECT) {
                callGlobal1(ctx, "__capsurf_scheduleSlotChange", p);
            }
            JS_FreeValue(ctx, sr);
        }
        JS_FreeValue(ctx, p);
    } else if (std.ascii.eqlIgnoreCase(key, "style")) {
        * = JS_SetPropertyStr(ctx, this_val, "_displayNone", jsBool(false));
        * = JS_SetPropertyStr(ctx, this_val, "_styleCascadeText", jsUndefined());
    } else if (std.ascii.eqlIgnoreCase(key, "selected")) {
        if (tag_l := getElementTagLower(ctx, this_val, alloc)) {
            if (std.mem.eql(u8, tag_l, "option")) {
                * = JS_SetPropertyStr(ctx, this_val, "_selected", jsBool(false));
            }
        }
    }

    if (std.mem.eql(u8, key, "nonce")) {
        * = JS_DefinePropertyValueStr(ctx, this_val, "_cryptographicNonce", jsNewString(ctx, ""), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
    }

    if (core := getCoreState(ctx)) {
        if (JS_IsFunction(ctx, core.orig_remove_attribute)) {
            let call_args: [1]JSValue = [name_arg];
            const res = unsafe { JS_Call(ctx, core.orig_remove_attribute, this_val, 1, @ptrCast(&call_args[0])) };
            if (jsIsException(res)) clearPendingException(ctx);
            JS_FreeValue(ctx, res);
        }
    }

    const rem_key_ob = asciiLowerAlloc(alloc, raw_name) orelse return jsUndefined();

    const rem_key = rem_key_ob.asSlice();
    if (rem_key.len > 2 && rem_key[0] == 'o' && rem_key[1] == 'n') {
        const rk_js = jsNewString(ctx, rem_key);
        callGlobal3(ctx, "__capsurf_syncContentEventHandlerAttr", this_val, rk_js, jsNull());
        JS_FreeValue(ctx, rk_js);
    }

    bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
    bumpGlobalEpoch(ctx, "__capsurf_domMutationEpoch");
    if (std.mem.eql(u8, rem_key, "style")) {
        bumpGlobalEpoch(ctx, "__capsurf_inlineStyleEpoch");
    }

    syncAttributesMap(ctx, this_val);
    const had_attr = !jsIsNull(old_val);
    if (had_attr) {
        notifyAttrMutation(ctx, this_val, name_arg, jsUndefined(), old_val);
        notifyCeAttrChanged(ctx, this_val, key_js, old_val, jsNull(), jsNull());
    }
    JS_FreeValue(ctx, old_val);

    if ((std.mem.eql(u8, key, "id") || std.mem.eql(u8, key, "name")) && isElementConnected(ctx, this_val)) {
        callGlobal0(ctx, "__capsurf_syncNamedGlobals");
    }
    if (had_attr && (std.mem.eql(u8, key, "src") || std.mem.eql(u8, key, "data") || std.mem.eql(u8, key, "srcdoc") || std.mem.eql(u8, key, "loading") || std.mem.eql(u8, key, "hidden")) && isElementConnected(ctx, this_val)) {
        if (tag_l := getElementTagLower(ctx, this_val, alloc)) {
            if (std.mem.eql(u8, tag_l, "iframe") ||
                ((std.mem.eql(u8, tag_l, "frame") || std.mem.eql(u8, tag_l, "embed")) && std.mem.eql(u8, key, "src")) ||
                (std.mem.eql(u8, tag_l, "object") && std.mem.eql(u8, key, "data"))) {
                callGlobal3(ctx, "__capsurf_on_iframe_attr_changed", this_val, key_js, jsNull());
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_element_has_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'hasAttribute' on 'Element': 1 argument required, but only 0 present.");
    const alloc = std.heap.c_allocator;
    const name_arg = unsafe { argv[0] };
    const raw_name_ob = jsValToAllocSlice(ctx, name_arg, alloc) orelse return jsBool(false);
    const raw_name = raw_name_ob.asSlice();
    const is_html = isHtmlElementJs(ctx, this_val);
    const key_ob = if (is_html) (asciiLowerAlloc(alloc, raw_name) orelse return jsBool(false)) else (OwnedBytes.fromSlice(alloc, raw_name) catch return jsBool(false));
    const key = key_ob.asSlice();
    ensureAttrsSynced(ctx, this_val);

    const attr_list = JS_GetPropertyStr(ctx, this_val, "_attrList");
    defer JS_FreeValue(ctx, attr_list);
    if (JS_IsArray(attr_list)) {
        const len = getArrayLen(ctx, attr_list);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, attr_list, i);
            const item_name_v = JS_GetPropertyStr(ctx, item, "name");
            if (item_name_ob := jsValToAllocSlice(ctx, item_name_v, alloc)) {
                const item_name = item_name_ob.asSlice();
                const matched = std.mem.eql(u8, item_name, key);
                if (matched) {
                    JS_FreeValue(ctx, item_name_v);
                    JS_FreeValue(ctx, item);
                    return jsBool(true);
                }
            }
            JS_FreeValue(ctx, item_name_v);
            JS_FreeValue(ctx, item);
        }
    }

    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    if (attrs.tag == JS_TAG_OBJECT) {
        const key_js = jsNewString(ctx, key);
        const has = mapHas(ctx, attrs, key_js);
        JS_FreeValue(ctx, key_js);
        if (has) return jsBool(true);
        if (is_html && !JS_IsArray(attr_list)) {
            if (core := getCoreState(ctx)) {
                if (JS_IsFunction(ctx, core.orig_has_attribute)) {
                    let call_args: [1]JSValue = [name_arg];
                    return unsafe { JS_Call(ctx, core.orig_has_attribute, this_val, 1, @ptrCast(&call_args[0])) };
                }
            }
        }
        return jsBool(false);
    }

    if (is_html) {
        if (core := getCoreState(ctx)) {
            if (JS_IsFunction(ctx, core.orig_has_attribute)) {
                let call_args: [1]JSValue = [name_arg];
                return unsafe { JS_Call(ctx, core.orig_has_attribute, this_val, 1, @ptrCast(&call_args[0])) };
            }
        }
    }
    return jsBool(false);
}

@c fn qjs_element_toggle_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'toggleAttribute' on 'Element': 1 argument required, but only 0 present.");
    const alloc = std.heap.c_allocator;
    const name_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const raw_name_ob = jsValToAllocSlice(ctx, name_arg, alloc) orelse return jsException();
    const raw_name = raw_name_ob.asSlice();
    if (!isValidAttrName(raw_name)) {
        let msg_ob = OwnedBytes.init(alloc);
        msg_ob.appendFmt("Failed to execute 'toggleAttribute' on 'Element': '{s}' is not a valid attribute name.", .{raw_name}) catch {};
        const msg = if (msg_ob.len > 0) msg_ob.asSlice() else "Invalid attribute name";
        return throwDomErrorWithCode(ctx, msg, "InvalidCharacterError", 5);
    }
    const is_html = isHtmlElementJs(ctx, this_val);
    const attr_name_ob = if (is_html) (asciiLowerAlloc(alloc, raw_name) orelse return jsException()) else (OwnedBytes.fromSlice(alloc, raw_name) catch return jsException());
    const attr_name = attr_name_ob.asSlice();
    const attr_js = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, attr_js);

    const has_res = callMethod1(ctx, this_val, "hasAttribute", attr_js);
    if (jsIsException(has_res)) return has_res;
    const has = JS_ToBool(ctx, has_res) > 0;
    JS_FreeValue(ctx, has_res);

    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        const force_bool = JS_ToBool(ctx, unsafe { argv[1] }) > 0;
        if (force_bool) {
            if (!has) {
                const empty = jsNewString(ctx, "");
                const r = callMethod2(ctx, this_val, "setAttribute", attr_js, empty);
                JS_FreeValue(ctx, empty);
                if (jsIsException(r)) return r;
                JS_FreeValue(ctx, r);
            }
            return jsBool(true);
        } else {
            if (has) {
                const r = callMethod1(ctx, this_val, "removeAttribute", attr_js);
                if (jsIsException(r)) return r;
                JS_FreeValue(ctx, r);
            }
            return jsBool(false);
        }
    }

    if (has) {
        const r = callMethod1(ctx, this_val, "removeAttribute", attr_js);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
        return jsBool(false);
    } else {
        const empty = jsNewString(ctx, "");
        const r = callMethod2(ctx, this_val, "setAttribute", attr_js, empty);
        JS_FreeValue(ctx, empty);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
        return jsBool(true);
    }
}

@c fn qjs_element_get_attribute_names(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    ensureAttrsSynced(ctx, this_val);
    const names = JS_NewArray(ctx);
    const attr_list = JS_GetPropertyStr(ctx, this_val, "_attrList");
    defer JS_FreeValue(ctx, attr_list);
    if (JS_IsArray(attr_list)) {
        const len = getArrayLen(ctx, attr_list);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, attr_list, i);
            const nm = JS_GetPropertyStr(ctx, item, "name");
            * = JS_SetPropertyUint32(ctx, names, i, nm);
            JS_FreeValue(ctx, item);
        }
    }
    return names;
}

@c fn qjs_element_has_attributes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        clearPendingException(ctx);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt != 1) return webidlThrowTypeError(ctx, "Illegal invocation");
    ensureAttrsSynced(ctx, this_val);
    const attr_list = JS_GetPropertyStr(ctx, this_val, "_attrList");
    defer JS_FreeValue(ctx, attr_list);
    if (JS_IsArray(attr_list) && getArrayLen(ctx, attr_list) > 0) return jsBool(true);
    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    if (attrs.tag == JS_TAG_OBJECT) {
        const sz = JS_GetPropertyStr(ctx, attrs, "size");
        defer JS_FreeValue(ctx, sz);
        if (sz.tag == JS_TAG_INT || sz.tag == JS_TAG_FLOAT64) {
            let n: i32 = 0;
            * = JS_ToInt32(ctx, &n, sz);
            if (n > 0) return jsBool(true);
        }
    }
    const named_map = JS_GetPropertyStr(ctx, this_val, "attributes");
    if (jsIsException(named_map)) {
        clearPendingException(ctx);
        return jsBool(false);
    }
    defer JS_FreeValue(ctx, named_map);
    if (named_map.tag == JS_TAG_OBJECT) {
        const len_val = JS_GetPropertyStr(ctx, named_map, "length");
        defer JS_FreeValue(ctx, len_val);
        let n: i32 = 0;
        * = JS_ToInt32(ctx, &n, len_val);
        return jsBool(n > 0);
    }
    return jsBool(false);
}

@c fn qjs_element_get_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        const msg = if (argc == 0)
            "Failed to execute 'getAttributeNS' on 'Element': 2 arguments required, but only 0 present."
        else
            "Failed to execute 'getAttributeNS' on 'Element': 2 arguments required, but only 1 present.";
        return webidlThrowTypeError(ctx, msg);
    }
    const loc_arg = unsafe { argv[1] };
    if (loc_arg.tag != JS_TAG_STRING) return jsNull();
    ensureAttrsSynced(ctx, this_val);
    const alloc = std.heap.c_allocator;
    const ns_arg = unsafe { argv[0] };
    let ns_str = OwnedBytes.init(alloc);
    
    if (!jsIsUndefined(ns_arg) && !jsIsNull(ns_arg)) {
        if (s_ob := jsValToAllocSlice(ctx, ns_arg, alloc)) {
            const s = s_ob.asSlice();
            if (s.len > 0) {
                ns_str.clear();
                ns_str.appendSlice(s) catch {};
            }
        }
    }
    const loc_raw_ob = jsValToAllocSlice(ctx, loc_arg, alloc) orelse return jsNull();
    const loc_raw = loc_raw_ob.asSlice();
    const attr_list = JS_GetPropertyStr(ctx, this_val, "_attrList");
    defer JS_FreeValue(ctx, attr_list);
    if (!JS_IsArray(attr_list)) return jsNull();
    const len = getArrayLen(ctx, attr_list);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, attr_list, i);
        const item_ns_v = JS_GetPropertyStr(ctx, item, "namespaceURI");
        let item_ns = OwnedBytes.init(alloc);
        if (!jsIsNull(item_ns_v) && !jsIsUndefined(item_ns_v)) {
            if (s_ob := jsValToAllocSlice(ctx, item_ns_v, alloc)) {
                const s = s_ob.asSlice();
                if (s.len > 0) {
                    item_ns.clear();
                    item_ns.appendSlice(s) catch {};
                }
            }
        }
        JS_FreeValue(ctx, item_ns_v);

        let item_loc_v = JS_GetPropertyStr(ctx, item, "localName");
        if (jsIsNull(item_loc_v) || jsIsUndefined(item_loc_v)) {
            JS_FreeValue(ctx, item_loc_v);
            item_loc_v = JS_GetPropertyStr(ctx, item, "name");
        }
        const item_loc_ob = jsValToAllocSlice(ctx, item_loc_v, alloc);
        JS_FreeValue(ctx, item_loc_v);

        let matched = false;
        if (il_ob := item_loc_ob) {
            const il = il_ob.asSlice();
            const ns_eq = std.mem.eql(u8, ns_str.asSlice(), item_ns.asSlice());
            if (ns_eq && std.mem.eql(u8, il, loc_raw)) matched = true;
        }
        
        if (matched) {
            const val = JS_GetPropertyStr(ctx, item, "value");
            JS_FreeValue(ctx, item);
            return val;
        }
        JS_FreeValue(ctx, item);
    }
    if (ns_str.len > 0) {
        const ns_a = ns_str.asSlice();
        let j: u32 = 0;
        while (j < len) : (j += 1) {
            const item = JS_GetPropertyUint32(ctx, attr_list, j);
            if (item.tag == JS_TAG_OBJECT) {
                const item_ns_v = JS_GetPropertyStr(ctx, item, "namespaceURI");
                let is_null_ns = jsIsNull(item_ns_v) || jsIsUndefined(item_ns_v);
                if (!is_null_ns) {
                    if (s_ob := jsValToAllocSlice(ctx, item_ns_v, alloc)) {
                        const s = s_ob.asSlice();
                        if (s.len == 0) is_null_ns = true;
                    }
                }
                JS_FreeValue(ctx, item_ns_v);
                if (is_null_ns) {
                    const name_v = JS_GetPropertyStr(ctx, item, "name");
                    const name_s_ob = jsValToAllocSlice(ctx, name_v, alloc);
                    const name_s = if (ns_ob := name_s_ob) ns_ob.asSlice() else null;
                    JS_FreeValue(ctx, name_v);
                    if (ns_name := name_s) {
                        if (colon := std.mem.indexOfScalar(u8, ns_name, ':')) {
                            const pfx_s = ns_name[0..colon];
                            const suf_s = ns_name[colon + 1 ..];
                            let loc_match = std.mem.eql(u8, suf_s, loc_raw);
                            if (!loc_match) {
                                const loc_v = JS_GetPropertyStr(ctx, item, "localName");
                                if (il_ob := jsValToAllocSlice(ctx, loc_v, alloc)) {
                                    const il = il_ob.asSlice();
                                    loc_match = std.mem.eql(u8, il, loc_raw);
                                }
                                JS_FreeValue(ctx, loc_v);
                            }
                            if (loc_match && pfx_s.len > 0) {
                                const pfx_js = jsNewString(ctx, pfx_s);
                                const resolved_ns = lookupXmlnsAttrUpwards(ctx, this_val, pfx_js);
                                JS_FreeValue(ctx, pfx_js);
                                if (resolved_ns.tag == JS_TAG_STRING) {
                                    let ns_matched = false;
                                    if (res_s_ob := jsValToAllocSlice(ctx, resolved_ns, alloc)) {
                                        const res_s = res_s_ob.asSlice();
                                        ns_matched = std.mem.eql(u8, res_s, ns_a);
                                    }
                                    if (ns_matched) {
                                        * = JS_SetPropertyStr(ctx, item, "namespaceURI", resolved_ns);
                                        const val = JS_GetPropertyStr(ctx, item, "value");
                                        JS_FreeValue(ctx, item);
                                        return val;
                                    }
                                }
                                JS_FreeValue(ctx, resolved_ns);
                            }
                        }
                    }
                }
            }
            JS_FreeValue(ctx, item);
        }
    }
    return jsNull();
}

@c fn qjs_element_has_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        const msg = if (argc == 0)
            "Failed to execute 'hasAttributeNS' on 'Element': 2 arguments required, but only 0 present."
        else
            "Failed to execute 'hasAttributeNS' on 'Element': 2 arguments required, but only 1 present.";
        return webidlThrowTypeError(ctx, msg);
    }
    const res = qjs_element_get_attribute_ns(ctx, this_val, argc, argv);
    if (jsIsException(res)) return res;
    const has = !jsIsNull(res);
    JS_FreeValue(ctx, res);
    return jsBool(has);
}

@c fn qjs_element_set_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 3) {
        const msg = if (argc == 0)
            "Failed to execute 'setAttributeNS' on 'Element': 3 arguments required, but only 0 present."
        else if (argc == 1)
            "Failed to execute 'setAttributeNS' on 'Element': 3 arguments required, but only 1 present."
        else
            "Failed to execute 'setAttributeNS' on 'Element': 3 arguments required, but only 2 present.";
        return webidlThrowTypeError(ctx, msg);
    }
    const alloc = std.heap.c_allocator;
    const ns_arg = unsafe { argv[0] };
    const qname_arg = unsafe { argv[1] };
    const val_arg = unsafe { argv[2] };

    const qname_ob = jsValToAllocSlice(ctx, qname_arg, alloc) orelse return jsException();

    const qname = qname_ob.asSlice();
    const elem_tag_v = JS_GetPropertyStr(ctx, this_val, "tagName");
    defer JS_FreeValue(ctx, elem_tag_v);
    let elem_tag_ob = OwnedBytes.init(alloc);
    if (elem_tag_v.tag == JS_TAG_STRING) {
        if (et_ob := jsValToAllocSlice(ctx, elem_tag_v, alloc)) {
            elem_tag_ob = et_ob;
        }
    }
    let attr_local = qname;
    if (colon_i := std.mem.indexOfScalar(u8, qname, ':')) {
        attr_local = qname[colon_i + 1 ..];
    }
    const elem_ns_v = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
    defer JS_FreeValue(ctx, elem_ns_v);
    let elem_ns_ob = OwnedBytes.init(alloc);
    if (elem_ns_v.tag == JS_TAG_STRING) {
        if (en_ob := jsValToAllocSlice(ctx, elem_ns_v, alloc)) {
            elem_ns_ob = en_ob;
        }
    }
    let attr_ns_ob = OwnedBytes.init(alloc);
    if (!jsIsNull(ns_arg) && !jsIsUndefined(ns_arg)) {
        if (an_ob := jsValToAllocSlice(ctx, ns_arg, alloc)) {
            attr_ns_ob = an_ob;
        }
    }
    const checked_val = ttRequireAttrValueNSForElem(ctx, this_val, elem_tag_ob.asSlice(), elem_ns_ob.asSlice(), attr_local, attr_ns_ob.asSlice(), val_arg);
    if (jsIsException(checked_val)) return jsException();
    defer JS_FreeValue(ctx, checked_val);
    const val_str_ob = jsValToAllocSlice(ctx, checked_val, alloc) orelse return jsException();
    const val_str = val_str_ob.asSlice();
    let ns_str = OwnedBytes.init(alloc);
    
    if (!jsIsUndefined(ns_arg) && !jsIsNull(ns_arg)) {
        if (s_ob := jsValToAllocSlice(ctx, ns_arg, alloc)) {
            const s = s_ob.asSlice();
            if (s.len > 0) {
                ns_str.clear();
                ns_str.appendSlice(s) catch {};
            }
        }
    }

    const colon = std.mem.indexOfScalar(u8, qname, ':');
    const prefix = if (c := colon) qname[0..c] else "";
    const has_prefix = colon != null;
    const local_name = if (c := colon) qname[c + 1..] else qname;

    if (has_prefix) {
        if (!isValidNamespacePrefix(prefix) || !isValidAttrName(local_name) || std.mem.indexOfScalar(u8, local_name, ':') != null) {
            let msg_ob = OwnedBytes.init(alloc);
            msg_ob.appendFmt("Failed to execute 'setAttributeNS' on 'Element': '{s}' is not a valid qualified name.", .{qname}) catch {};
            const msg = if (msg_ob.len > 0) msg_ob.asSlice() else "Invalid qualified name";
            return throwDomErrorWithCode(ctx, msg, "InvalidCharacterError", 5);
        }
    } else {
        if (!isValidAttrName(qname)) {
            let msg_ob = OwnedBytes.init(alloc);
            msg_ob.appendFmt("Failed to execute 'setAttributeNS' on 'Element': '{s}' is not a valid attribute name.", .{qname}) catch {};
            const msg = if (msg_ob.len > 0) msg_ob.asSlice() else "Invalid attribute name";
            return throwDomErrorWithCode(ctx, msg, "InvalidCharacterError", 5);
        }
    }

    const XML_NS: []const u8 = "http://www.w3.org/XML/1998/namespace";
    const XMLNS_NS: []const u8 = "http://www.w3.org/2000/xmlns/";
    const is_xml_ns = if (ns_str.len > 0) std.mem.eql(u8, ns_str.asSlice(), XML_NS) else false;
    const is_xmlns_ns = if (ns_str.len > 0) std.mem.eql(u8, ns_str.asSlice(), XMLNS_NS) else false;
    if (has_prefix && ns_str.len == 0) {
        return throwDomErrorWithCode(ctx, "Failed to execute 'setAttributeNS' on 'Element': A prefix cannot be used when namespace is null.", "NamespaceError", 14);
    }
    if (has_prefix && std.mem.eql(u8, prefix, "xml") && !is_xml_ns) {
        return throwDomErrorWithCode(ctx, "Failed to execute 'setAttributeNS' on 'Element': The 'xml' prefix requires the XML namespace.", "NamespaceError", 14);
    }
    if ((std.mem.eql(u8, qname, "xmlns") || (has_prefix && std.mem.eql(u8, prefix, "xmlns"))) && !is_xmlns_ns) {
        return throwDomErrorWithCode(ctx, "Failed to execute 'setAttributeNS' on 'Element': The 'xmlns' prefix/name requires the XMLNS namespace.", "NamespaceError", 14);
    }
    if (is_xmlns_ns && !std.mem.eql(u8, qname, "xmlns") && !(has_prefix && std.mem.eql(u8, prefix, "xmlns"))) {
        return throwDomErrorWithCode(ctx, "Failed to execute 'setAttributeNS' on 'Element': The XMLNS namespace requires 'xmlns'.", "NamespaceError", 14);
    }

    ensureAttrsSynced(ctx, this_val);

    let existing = jsNull();
    let attr_list = JS_GetPropertyStr(ctx, this_val, "_attrList");
    if (JS_IsArray(attr_list)) {
        const len = getArrayLen(ctx, attr_list);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, attr_list, i);
            const item_ns_v = JS_GetPropertyStr(ctx, item, "namespaceURI");
            let item_ns = OwnedBytes.init(alloc);
            if (!jsIsNull(item_ns_v) && !jsIsUndefined(item_ns_v)) {
                if (s_ob := jsValToAllocSlice(ctx, item_ns_v, alloc)) {
                    const s = s_ob.asSlice();
                    if (s.len > 0) {
                    item_ns.clear();
                    item_ns.appendSlice(s) catch {};
                }
                }
            }
            JS_FreeValue(ctx, item_ns_v);

            let item_loc_v = JS_GetPropertyStr(ctx, item, "localName");
            if (jsIsNull(item_loc_v) || jsIsUndefined(item_loc_v)) {
                JS_FreeValue(ctx, item_loc_v);
                item_loc_v = JS_GetPropertyStr(ctx, item, "name");
            }
            const item_loc_ob = jsValToAllocSlice(ctx, item_loc_v, alloc);
            JS_FreeValue(ctx, item_loc_v);

            let matched = false;
            if (il_ob := item_loc_ob) {
                const il = il_ob.asSlice();
                const ns_eq = std.mem.eql(u8, ns_str.asSlice(), item_ns.asSlice());
                if (ns_eq && std.mem.eql(u8, il, local_name)) matched = true;
            }
            
            if (matched) {
                existing = item;
                break;
            }
            JS_FreeValue(ctx, item);
        }
    }

    const qname_js = jsNewString(ctx, qname);
    defer JS_FreeValue(ctx, qname_js);
    const val_js = jsNewString(ctx, val_str);
    defer JS_FreeValue(ctx, val_js);
    const ns_js = if (ns_str.len > 0) jsNewString(ctx, ns_str.asSlice()) else jsNull();
    defer JS_FreeValue(ctx, ns_js);
    const local_js = jsNewString(ctx, local_name);
    defer JS_FreeValue(ctx, local_js);
    const prefix_js = if (has_prefix) jsNewString(ctx, prefix) else jsNull();
    defer JS_FreeValue(ctx, prefix_js);

    let old_val = jsNull();
    let effective_qname = JS_DupValue(ctx, qname_js);
    defer JS_FreeValue(ctx, effective_qname);
    let effective_prefix = JS_DupValue(ctx, prefix_js);
    defer JS_FreeValue(ctx, effective_prefix);
    if (existing.tag == JS_TAG_OBJECT) {
        old_val = JS_GetPropertyStr(ctx, existing, "value");
        * = JS_SetPropertyStr(ctx, existing, "value", JS_DupValue(ctx, val_js));
        const ex_name = JS_GetPropertyStr(ctx, existing, "name");
        if (!jsIsNull(ex_name) && !jsIsUndefined(ex_name)) {
            JS_FreeValue(ctx, effective_qname);
            effective_qname = ex_name;
        } else {
            JS_FreeValue(ctx, ex_name);
        }
        const ex_pfx = JS_GetPropertyStr(ctx, existing, "prefix");
        if (!jsIsUndefined(ex_pfx)) {
            JS_FreeValue(ctx, effective_prefix);
            effective_prefix = ex_pfx;
        } else {
            JS_FreeValue(ctx, ex_pfx);
        }
    } else {
        const entry = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, entry, "name", JS_DupValue(ctx, qname_js));
        * = JS_SetPropertyStr(ctx, entry, "value", JS_DupValue(ctx, val_js));
        * = JS_SetPropertyStr(ctx, entry, "namespaceURI", JS_DupValue(ctx, ns_js));
        * = JS_SetPropertyStr(ctx, entry, "localName", JS_DupValue(ctx, local_js));
        * = JS_SetPropertyStr(ctx, entry, "prefix", JS_DupValue(ctx, prefix_js));
        if (!JS_IsArray(attr_list)) {
            JS_FreeValue(ctx, attr_list);
            attr_list = JS_NewArray(ctx);
            * = JS_SetPropertyStr(ctx, this_val, "_attrList", JS_DupValue(ctx, attr_list));
        }
        const push_res = callMethod1(ctx, attr_list, "push", entry);
        JS_FreeValue(ctx, push_res);
        JS_FreeValue(ctx, entry);
    }
    JS_FreeValue(ctx, existing);
    JS_FreeValue(ctx, attr_list);

    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    if (attrs.tag == JS_TAG_OBJECT) {
        const map_entry = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, map_entry, "name", JS_DupValue(ctx, effective_qname));
        * = JS_SetPropertyStr(ctx, map_entry, "value", JS_DupValue(ctx, val_js));
        * = JS_SetPropertyStr(ctx, map_entry, "namespaceURI", JS_DupValue(ctx, ns_js));
        * = JS_SetPropertyStr(ctx, map_entry, "localName", JS_DupValue(ctx, local_js));
        * = JS_SetPropertyStr(ctx, map_entry, "prefix", JS_DupValue(ctx, effective_prefix));
        mapSet(ctx, attrs, effective_qname, map_entry);
        JS_FreeValue(ctx, map_entry);
    }
    JS_FreeValue(ctx, attrs);

    bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
    bumpGlobalEpoch(ctx, "__capsurf_domMutationEpoch");
    if (ns_str.len == 0 && std.ascii.eqlIgnoreCase(qname, "style")) {
        bumpGlobalEpoch(ctx, "__capsurf_inlineStyleEpoch");
        * = JS_SetPropertyStr(ctx, this_val, "_displayNone", jsBool(isDisplayNoneCss(val_str)));
        * = JS_SetPropertyStr(ctx, this_val, "_styleCascadeText", jsUndefined());
    }

    if (std.ascii.eqlIgnoreCase(qname, "async") || std.ascii.eqlIgnoreCase(local_name, "async")) {
        callGlobal1(ctx, "__capsurf_clearScriptForceAsync", this_val);
    }
    if (ns_str.len == 0 && std.ascii.eqlIgnoreCase(qname, "class")) {
        * = JS_SetPropertyStr(ctx, this_val, "className", JS_DupValue(ctx, val_js));
    }

    if (core := getCoreState(ctx)) {
        if (JS_IsFunction(ctx, core.orig_set_attribute_ns)) {
            let call_args: [3]JSValue = [ns_js, qname_js, val_js];
            const res = unsafe { JS_Call(ctx, core.orig_set_attribute_ns, this_val, 3, @ptrCast(&call_args[0])) };
            if (jsIsException(res)) clearPendingException(ctx);
            JS_FreeValue(ctx, res);
        } else if (JS_IsFunction(ctx, core.orig_set_attribute)) {
            let call_args: [2]JSValue = [qname_js, val_js];
            const res = unsafe { JS_Call(ctx, core.orig_set_attribute, this_val, 2, @ptrCast(&call_args[0])) };
            if (jsIsException(res)) clearPendingException(ctx);
            JS_FreeValue(ctx, res);
        }
    }
    syncAttributesMap(ctx, this_val);
    notifyAttrMutation(ctx, this_val, local_js, ns_js, old_val);
    notifyCeAttrChanged(ctx, this_val, local_js, old_val, val_js, ns_js);
    if (ns_str.len == 0 && (std.mem.eql(u8, qname, "class") || std.mem.eql(u8, qname, "style"))) {
        callGlobal1(ctx, "__capsurf_notifyCssStyleChange", this_val);
    }
    JS_FreeValue(ctx, old_val);
    return jsUndefined();
}

@c fn qjs_element_remove_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        const msg = if (argc == 0)
            "Failed to execute 'removeAttributeNS' on 'Element': 2 arguments required, but only 0 present."
        else
            "Failed to execute 'removeAttributeNS' on 'Element': 2 arguments required, but only 1 present.";
        return webidlThrowTypeError(ctx, msg);
    }
    const loc_arg = unsafe { argv[1] };
    if (loc_arg.tag != JS_TAG_STRING) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const loc_raw_ob = jsValToAllocSlice(ctx, loc_arg, alloc) orelse return jsUndefined();
    const loc_raw = loc_raw_ob.asSlice();
    if (loc_raw.len == 0) return jsUndefined();

    ensureAttrsSynced(ctx, this_val);

    let ns_str = OwnedBytes.init(alloc);
    
    const ns_arg = unsafe { argv[0] };
    if (!jsIsUndefined(ns_arg) && !jsIsNull(ns_arg)) {
        if (s_ob := jsValToAllocSlice(ctx, ns_arg, alloc)) {
            const s = s_ob.asSlice();
            if (s.len > 0) {
                ns_str.clear();
                ns_str.appendSlice(s) catch {};
            }
        }
    }

    let removed = jsNull();
    const attr_list = JS_GetPropertyStr(ctx, this_val, "_attrList");
    if (JS_IsArray(attr_list)) {
        const len = getArrayLen(ctx, attr_list);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, attr_list, i);
            const item_ns_v = JS_GetPropertyStr(ctx, item, "namespaceURI");
            let item_ns = OwnedBytes.init(alloc);
            if (!jsIsNull(item_ns_v) && !jsIsUndefined(item_ns_v)) {
                if (s_ob := jsValToAllocSlice(ctx, item_ns_v, alloc)) {
                    const s = s_ob.asSlice();
                    if (s.len > 0) {
                    item_ns.clear();
                    item_ns.appendSlice(s) catch {};
                }
                }
            }
            JS_FreeValue(ctx, item_ns_v);

            let item_loc_v = JS_GetPropertyStr(ctx, item, "localName");
            if (jsIsNull(item_loc_v) || jsIsUndefined(item_loc_v)) {
                JS_FreeValue(ctx, item_loc_v);
                item_loc_v = JS_GetPropertyStr(ctx, item, "name");
            }
            const item_loc_ob = jsValToAllocSlice(ctx, item_loc_v, alloc);
            JS_FreeValue(ctx, item_loc_v);

            let matched = false;
            if (il_ob := item_loc_ob) {
                const il = il_ob.asSlice();
                const ns_eq = std.mem.eql(u8, ns_str.asSlice(), item_ns.asSlice());
                if (ns_eq && std.mem.eql(u8, il, loc_raw)) matched = true;
            }
            
            if (matched) {
                removed = item;
                const sp_res = callMethod2(ctx, attr_list, "splice", jsInt(@as(i32, @intCast(i))), jsInt(1));
                JS_FreeValue(ctx, sp_res);
                break;
            }
            JS_FreeValue(ctx, item);
        }
    }
    JS_FreeValue(ctx, attr_list);

    let old_val = jsNull();
    let rem_name_js = JS_DupValue(ctx, loc_arg);
    if (removed.tag == JS_TAG_OBJECT) {
        old_val = JS_GetPropertyStr(ctx, removed, "value");
        JS_FreeValue(ctx, rem_name_js);
        rem_name_js = JS_GetPropertyStr(ctx, removed, "name");
    }

    const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
    if (attrs.tag == JS_TAG_OBJECT) {
        if (rn_ob := jsValToAllocSlice(ctx, rem_name_js, alloc)) {
            const rn = rn_ob.asSlice();
            if (rn_l_ob := asciiLowerAlloc(alloc, rn)) {
                const rn_l = rn_l_ob.asSlice();
                const rn_l_js = jsNewString(ctx, rn_l);
                mapDelete(ctx, attrs, rn_l_js);
                JS_FreeValue(ctx, rn_l_js);
            }
        }
        const loc_js = jsNewString(ctx, loc_raw);
        mapDelete(ctx, attrs, loc_js);
        JS_FreeValue(ctx, loc_js);
    }
    JS_FreeValue(ctx, attrs);

    bumpGlobalEpoch(ctx, "__capsurf_cssom_epoch");
    bumpGlobalEpoch(ctx, "__capsurf_domMutationEpoch");
    if (ns_str.len == 0 && std.ascii.eqlIgnoreCase(loc_raw, "style")) {
        bumpGlobalEpoch(ctx, "__capsurf_inlineStyleEpoch");
        * = JS_SetPropertyStr(ctx, this_val, "_displayNone", jsBool(false));
        * = JS_SetPropertyStr(ctx, this_val, "_styleCascadeText", jsUndefined());
    }

    if (std.mem.eql(u8, loc_raw, "async")) {
        callGlobal1(ctx, "__capsurf_clearScriptForceAsync", this_val);
    }

    if (core := getCoreState(ctx)) {
        if (JS_IsFunction(ctx, core.orig_remove_attribute)) {
            let call_args: [1]JSValue = [rem_name_js];
            const res = unsafe { JS_Call(ctx, core.orig_remove_attribute, this_val, 1, @ptrCast(&call_args[0])) };
            if (jsIsException(res)) clearPendingException(ctx);
            JS_FreeValue(ctx, res);
        }
    }
    syncAttributesMap(ctx, this_val);
    if (removed.tag == JS_TAG_OBJECT) {
        const ns_js = if (ns_str.len > 0) jsNewString(ctx, ns_str.asSlice()) else jsNull();
        const loc_js = jsNewString(ctx, loc_raw);
        notifyAttrMutation(ctx, this_val, rem_name_js, ns_js, old_val);
        notifyCeAttrChanged(ctx, this_val, loc_js, old_val, jsNull(), ns_js);
        JS_FreeValue(ctx, ns_js);
        JS_FreeValue(ctx, loc_js);
    }
    JS_FreeValue(ctx, old_val);
    JS_FreeValue(ctx, rem_name_js);
    JS_FreeValue(ctx, removed);
    return jsUndefined();
}

fn ensureAttributesMap(ctx: *JSContext, el: JSValue): JSValue {
    let am = JS_GetPropertyStr(ctx, el, "_attributesMap");
    if (am.tag == JS_TAG_OBJECT) return am;
    JS_FreeValue(ctx, am);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const factory = JS_GetPropertyStr(ctx, global, "__capsurf_createNamedNodeMap");
    defer JS_FreeValue(ctx, factory);
    if (!JS_IsFunction(ctx, factory)) return jsNull();
    let args: [1]JSValue = [el];
    am = unsafe { JS_Call(ctx, factory, jsUndefined(), 1, @ptrCast(&args[0])) };
    if (jsIsException(am)) return am;
    * = JS_SetPropertyStr(ctx, el, "_attributesMap", JS_DupValue(ctx, am));
    return am;
}

@c fn qjs_element_get_attribute_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getAttributeNode' on 'Element': 1 argument required, but only 0 present.");
    const am = ensureAttributesMap(ctx, this_val);
    if (jsIsException(am)) return am;
    defer JS_FreeValue(ctx, am);
    if (am.tag != JS_TAG_OBJECT) return jsNull();
    const arg0 = unsafe { argv[0] };
    return callMethod1(ctx, am, "getNamedItem", arg0);
}

@c fn qjs_element_get_attribute_node_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        const msg = if (argc == 0)
            "Failed to execute 'getAttributeNodeNS' on 'Element': 2 arguments required, but only 0 present."
        else
            "Failed to execute 'getAttributeNodeNS' on 'Element': 2 arguments required, but only 1 present.";
        return webidlThrowTypeError(ctx, msg);
    }
    const am = ensureAttributesMap(ctx, this_val);
    if (jsIsException(am)) return am;
    defer JS_FreeValue(ctx, am);
    if (am.tag != JS_TAG_OBJECT) return jsNull();
    const arg0 = unsafe { argv[0] };
    const arg1 = unsafe { argv[1] };
    return callMethod2(ctx, am, "getNamedItemNS", arg0, arg1);
}

@c fn qjs_element_set_attribute_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1 || unsafe { argv[0] }.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Attr required");
    const attr = unsafe { argv[0] };
    const name = JS_GetPropertyStr(ctx, attr, "name");
    const has_name = JS_ToBool(ctx, name) > 0;
    JS_FreeValue(ctx, name);
    if (!has_name) return webidlThrowTypeError(ctx, "Attr required");
    const am = ensureAttributesMap(ctx, this_val);
    if (jsIsException(am)) return am;
    defer JS_FreeValue(ctx, am);
    if (am.tag != JS_TAG_OBJECT) return jsNull();
    return callMethod1(ctx, am, "setNamedItem", attr);
}

@c fn qjs_element_set_attribute_node_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1 || unsafe { argv[0] }.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Attr required");
    const attr = unsafe { argv[0] };
    const name = JS_GetPropertyStr(ctx, attr, "name");
    const has_name = JS_ToBool(ctx, name) > 0;
    JS_FreeValue(ctx, name);
    if (!has_name) return webidlThrowTypeError(ctx, "Attr required");
    const am = ensureAttributesMap(ctx, this_val);
    if (jsIsException(am)) return am;
    defer JS_FreeValue(ctx, am);
    if (am.tag != JS_TAG_OBJECT) return jsNull();
    return callMethod1(ctx, am, "setNamedItemNS", attr);
}

@c fn qjs_element_remove_attribute_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1 || unsafe { argv[0] }.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Attr required");
    const attr = unsafe { argv[0] };
    const attr_name = JS_GetPropertyStr(ctx, attr, "name");
    defer JS_FreeValue(ctx, attr_name);
    if (JS_ToBool(ctx, attr_name) <= 0) return webidlThrowTypeError(ctx, "Attr required");
    const owner = JS_GetPropertyStr(ctx, attr, "ownerElement");
    const is_owner = owner.tag == this_val.tag && owner.u.uint64 == this_val.u.uint64;
    JS_FreeValue(ctx, owner);
    if (!is_owner) {
        return throwDomErrorWithCode(ctx, "NotFoundError: Attr does not belong to this element", "NotFoundError", 8);
    }
    const owner_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (owner_doc.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(ctx, attr, "_ownerDocument", JS_DupValue(ctx, owner_doc));
    }
    JS_FreeValue(ctx, owner_doc);
    const attr_ns = JS_GetPropertyStr(ctx, attr, "namespaceURI");
    defer JS_FreeValue(ctx, attr_ns);
    let has_ns = false;
    if (attr_ns.tag == JS_TAG_STRING) {
        let ns_len: usize = 0;
        const ns_ptr = JS_ToCStringLen2(ctx, &ns_len, attr_ns, 0);
        if (ns_ptr != null) {
            has_ns = ns_len > 0;
            JS_FreeCString(ctx, ns_ptr);
        }
    }
    let rem_res = jsUndefined();
    if (has_ns) {
        let attr_loc = JS_GetPropertyStr(ctx, attr, "localName");
        if (jsIsNull(attr_loc) || jsIsUndefined(attr_loc)) {
            JS_FreeValue(ctx, attr_loc);
            attr_loc = JS_DupValue(ctx, attr_name);
        }
        rem_res = callMethod2(ctx, this_val, "removeAttributeNS", attr_ns, attr_loc);
        JS_FreeValue(ctx, attr_loc);
    } else {
        rem_res = callMethod1(ctx, this_val, "removeAttribute", attr_name);
    }
    if (jsIsException(rem_res)) return rem_res;
    JS_FreeValue(ctx, rem_res);
    * = JS_SetPropertyStr(ctx, attr, "ownerElement", jsNull());
    return JS_DupValue(ctx, attr);
}

// ---------------------------------------------------------------------------
// insertAdjacentElement / insertAdjacentText / insertAdjacentHTML
// ---------------------------------------------------------------------------

@c fn qjs_element_insert_adjacent_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        const msg = if (argc == 0)
            "Failed to execute 'insertAdjacentElement' on 'Element': 2 arguments required, but only 0 present."
        else
            "Failed to execute 'insertAdjacentElement' on 'Element': 2 arguments required, but only 1 present.";
        return webidlThrowTypeError(ctx, msg);
    }
    const alloc = std.heap.c_allocator;
    const pos_arg = unsafe { argv[0] };
    const elem_arg = unsafe { argv[1] };
    const pos_ob = jsValToAllocSlice(ctx, pos_arg, alloc) orelse return jsException();
    const pos = pos_ob.asSlice();
    if (std.ascii.eqlIgnoreCase(pos, "beforebegin")) {
        const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
        defer JS_FreeValue(ctx, p);
        if (p.tag != JS_TAG_OBJECT) return jsNull();
        return callMethod2(ctx, p, "insertBefore", elem_arg, this_val);
    }
    if (std.ascii.eqlIgnoreCase(pos, "afterbegin")) {
        const fc = JS_GetPropertyStr(ctx, this_val, "firstChild");
        defer JS_FreeValue(ctx, fc);
        return callMethod2(ctx, this_val, "insertBefore", elem_arg, fc);
    }
    if (std.ascii.eqlIgnoreCase(pos, "beforeend")) {
        return callMethod1(ctx, this_val, "appendChild", elem_arg);
    }
    if (std.ascii.eqlIgnoreCase(pos, "afterend")) {
        const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
        defer JS_FreeValue(ctx, p);
        if (p.tag != JS_TAG_OBJECT) return jsNull();
        const ns = JS_GetPropertyStr(ctx, this_val, "nextSibling");
        defer JS_FreeValue(ctx, ns);
        return callMethod2(ctx, p, "insertBefore", elem_arg, ns);
    }
    return throwDomErrorWithCode(ctx, "The value provided is not one of 'beforeBegin', 'afterBegin', 'beforeEnd', or 'afterEnd'.", "SyntaxError", 12);
}

@c fn qjs_element_insert_adjacent_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        const msg = if (argc == 0)
            "Failed to execute 'insertAdjacentText' on 'Element': 2 arguments required, but only 0 present."
        else
            "Failed to execute 'insertAdjacentText' on 'Element': 2 arguments required, but only 1 present.";
        return webidlThrowTypeError(ctx, msg);
    }
    const alloc = std.heap.c_allocator;
    const pos_arg = unsafe { argv[0] };
    const data_arg = unsafe { argv[1] };
    const pos_ob = jsValToAllocSlice(ctx, pos_arg, alloc) orelse return jsException();
    const pos = pos_ob.asSlice();
    const data_str_ob = jsValToAllocSlice(ctx, data_arg, alloc) orelse return jsException();
    const data_str = data_str_ob.asSlice();
    const data_js = jsNewString(ctx, data_str);
    defer JS_FreeValue(ctx, data_js);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (doc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, doc);
        doc = JS_GetPropertyStr(ctx, global, "document");
    }
    defer JS_FreeValue(ctx, doc);

    let text_node = jsUndefined();
    if (doc.tag == JS_TAG_OBJECT) {
        text_node = callMethod1(ctx, doc, "createTextNode", data_js);
    } else {
        const text_ctor = JS_GetPropertyStr(ctx, global, "Text");
        if (JS_IsFunction(ctx, text_ctor)) {
            let args: [1]JSValue = [data_js];
            text_node = unsafe { JS_CallConstructor(ctx, text_ctor, 1, @ptrCast(&args[0])) };
        }
        JS_FreeValue(ctx, text_ctor);
    }
    if (jsIsException(text_node)) return text_node;
    defer JS_FreeValue(ctx, text_node);

    if (std.ascii.eqlIgnoreCase(pos, "beforebegin")) {
        const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
        defer JS_FreeValue(ctx, p);
        if (p.tag != JS_TAG_OBJECT) return jsUndefined();
        const r = callMethod2(ctx, p, "insertBefore", text_node, this_val);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    if (std.ascii.eqlIgnoreCase(pos, "afterbegin")) {
        const fc = JS_GetPropertyStr(ctx, this_val, "firstChild");
        defer JS_FreeValue(ctx, fc);
        const r = callMethod2(ctx, this_val, "insertBefore", text_node, fc);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    if (std.ascii.eqlIgnoreCase(pos, "beforeend")) {
        const r = callMethod1(ctx, this_val, "appendChild", text_node);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    if (std.ascii.eqlIgnoreCase(pos, "afterend")) {
        const p = JS_GetPropertyStr(ctx, this_val, "parentNode");
        defer JS_FreeValue(ctx, p);
        if (p.tag != JS_TAG_OBJECT) return jsUndefined();
        const ns = JS_GetPropertyStr(ctx, this_val, "nextSibling");
        defer JS_FreeValue(ctx, ns);
        const r = callMethod2(ctx, p, "insertBefore", text_node, ns);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    return throwDomErrorWithCode(ctx, "The value provided is not one of 'beforeBegin', 'afterBegin', 'beforeEnd', or 'afterEnd'.", "SyntaxError", 12);
}

fn isHtmlRawTextContextTag(tag_lower: []const u8): bool {
    return std.mem.eql(u8, tag_lower, "script") ||
        std.mem.eql(u8, tag_lower, "style") ||
        std.mem.eql(u8, tag_lower, "title") ||
        std.mem.eql(u8, tag_lower, "textarea") ||
        std.mem.eql(u8, tag_lower, "xmp") ||
        std.mem.eql(u8, tag_lower, "iframe") ||
        std.mem.eql(u8, tag_lower, "noembed") ||
        std.mem.eql(u8, tag_lower, "noframes") ||
        std.mem.eql(u8, tag_lower, "plaintext") ||
        std.mem.eql(u8, tag_lower, "noscript");
}

fn enforceScriptAttrCspOnSubtreeLocal(ctx: *JSContext, node: JSValue, csp_fn: JSValue, g: JSValue) {
    if (node.tag != JS_TAG_OBJECT) return;
    const nt_v = JS_GetPropertyStr(ctx, node, "nodeType");
    let is_elem = false;
    if (jsIsException(nt_v)) {
        clearPendingException(ctx);
    } else {
        let nt: i32 = 0;
        if (JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 1) {
            is_elem = true;
        } else {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, nt_v);
    }
    if (is_elem) {
        const attrs = JS_GetPropertyStr(ctx, node, "attributes");
        if (!jsIsException(attrs) && attrs.tag == JS_TAG_OBJECT) {
            const alen_v = JS_GetPropertyStr(ctx, attrs, "length");
            let alen_i: i32 = 0;
            if (JS_ToInt32(ctx, &alen_i, alen_v) < 0) clearPendingException(ctx);
            JS_FreeValue(ctx, alen_v);
            const alen: u32 = if (alen_i > 0) @as(u32, @intCast(alen_i)) else 0;
            let removed_names = jsUndefined();
            let removed_count: u32 = 0;
            let ai: u32 = 0;
            while (ai < alen) : (ai += 1) {
                const a = JS_GetPropertyUint32(ctx, attrs, ai);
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
                        clearPendingException(ctx);
                    }
                    if (is_on_attr) {
                        const av = JS_GetPropertyStr(ctx, a, "value");
                        let cargs: [2]JSValue = [av, node];
                        const cr = unsafe { JS_Call(ctx, csp_fn, g, 2, @ptrCast(&cargs[0])) };
                        let allowed = true;
                        if (jsIsException(cr)) {
                            clearPendingException(ctx);
                        } else {
                            allowed = JS_ToBool(ctx, cr) > 0;
                            JS_FreeValue(ctx, cr);
                        }
                        JS_FreeValue(ctx, av);
                        if (!allowed) {
                            if (removed_count == 0) {
                                removed_names = JS_NewArray(ctx);
                            }
                            * = JS_SetPropertyUint32(ctx, removed_names, removed_count, JS_DupValue(ctx, an));
                            removed_count += 1;
                        }
                    }
                    JS_FreeValue(ctx, an);
                }
                JS_FreeValue(ctx, a);
            }
            if (removed_count > 0) {
                let ri: u32 = 0;
                while (ri < removed_count) : (ri += 1) {
                    const rname = JS_GetPropertyUint32(ctx, removed_names, ri);
                    const rr = callMethod1(ctx, node, "removeAttribute", rname);
                    if (jsIsException(rr)) clearPendingException(ctx) else JS_FreeValue(ctx, rr);
                    JS_FreeValue(ctx, rname);
                }
                JS_FreeValue(ctx, removed_names);
            }
        }
        if (jsIsException(attrs)) clearPendingException(ctx) else JS_FreeValue(ctx, attrs);
    }
    const kids = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, kids);
    let klen: u32 = 0;
    let ch = JS_GetPropertyStr(ctx, node, "firstChild");
    while (ch.tag == JS_TAG_OBJECT) {
        const next = JS_GetPropertyStr(ctx, ch, "nextSibling");
        * = JS_SetPropertyUint32(ctx, kids, klen, ch);
        klen += 1;
        ch = next;
    }
    if (jsIsException(ch)) clearPendingException(ctx) else JS_FreeValue(ctx, ch);
    let ki: u32 = 0;
    while (ki < klen) : (ki += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, ki);
        enforceScriptAttrCspOnSubtreeLocal(ctx, k, csp_fn, g);
        JS_FreeValue(ctx, k);
    }
}

@c fn qjs_element_insert_adjacent_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const nt_v_chk = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v_chk)) {
        clearPendingException(ctx);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    let nt_chk: i32 = 0;
    * = JS_ToInt32(ctx, &nt_chk, nt_v_chk);
    JS_FreeValue(ctx, nt_v_chk);
    if (nt_chk != 1) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        const msg = if (argc == 0)
            "Failed to execute 'insertAdjacentHTML' on 'Element': 2 arguments required, but only 0 present."
        else
            "Failed to execute 'insertAdjacentHTML' on 'Element': 2 arguments required, but only 1 present.";
        return webidlThrowTypeError(ctx, msg);
    }
    const alloc = std.heap.c_allocator;
    const pos_arg = unsafe { argv[0] };
    const raw_text_arg = unsafe { argv[1] };
    const text_arg = ttRequireHtml(ctx, raw_text_arg, "Element insertAdjacentHTML");
    if (jsIsException(text_arg)) return jsException();
    defer JS_FreeValue(ctx, text_arg);
    const pos_ob = jsValToAllocSlice(ctx, pos_arg, alloc) orelse return jsException();
    const pos = pos_ob.asSlice();
    const is_bb = std.ascii.eqlIgnoreCase(pos, "beforebegin");
    const is_ab = std.ascii.eqlIgnoreCase(pos, "afterbegin");
    const is_be = std.ascii.eqlIgnoreCase(pos, "beforeend");
    const is_ae = std.ascii.eqlIgnoreCase(pos, "afterend");
    if (!is_bb && !is_ab && !is_be && !is_ae) {
        return throwDomErrorWithCode(ctx, "The value provided is not one of 'beforeBegin', 'afterBegin', 'beforeEnd', or 'afterEnd'.", "SyntaxError", 12);
    }

    const parent_node = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, parent_node);
    if (is_bb || is_ae) {
        let p_nt: i32 = 0;
        if (parent_node.tag == JS_TAG_OBJECT) {
            const nt_v = JS_GetPropertyStr(ctx, parent_node, "nodeType");
            * = JS_ToInt32(ctx, &p_nt, nt_v);
            JS_FreeValue(ctx, nt_v);
        }
        if (parent_node.tag != JS_TAG_OBJECT || p_nt == 9) {
            return throwDomErrorWithCode(ctx, "The element has no parent.", "NoModificationAllowedError", 7);
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (doc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, doc);
        doc = JS_GetPropertyStr(ctx, global, "document");
    }
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return jsUndefined();

    const ctx_node = if (is_bb || is_ae) parent_node else this_val;
    let ctx_nt: i32 = 0;
    if (ctx_node.tag == JS_TAG_OBJECT) {
        const nt_v = JS_GetPropertyStr(ctx, ctx_node, "nodeType");
        * = JS_ToInt32(ctx, &ctx_nt, nt_v);
        JS_FreeValue(ctx, nt_v);
    }

    let is_svg_ns = false;
    let is_html_ns = true;
    let ctx_tag_ob = OwnedBytes.fromSlice(alloc, "body") catch return jsException();

    if (ctx_nt == 1) {
        const ns_v = JS_GetPropertyStr(ctx, ctx_node, "namespaceURI");
        if (!jsIsNull(ns_v) && !jsIsUndefined(ns_v)) {
            if (ns_s_ob := jsValToAllocSlice(ctx, ns_v, alloc)) {
                const ns_s = ns_s_ob.asSlice();
                is_svg_ns = std.mem.eql(u8, ns_s, "http://www.w3.org/2000/svg");
                is_html_ns = std.mem.eql(u8, ns_s, "http://www.w3.org/1999/xhtml");
            }
        }
        JS_FreeValue(ctx, ns_v);

        let tag_v = JS_GetPropertyStr(ctx, ctx_node, "localName");
        if (jsIsNull(tag_v) || jsIsUndefined(tag_v)) {
            JS_FreeValue(ctx, tag_v);
            tag_v = JS_GetPropertyStr(ctx, ctx_node, "tagName");
        }
        if (tv_ob := jsValToAllocSlice(ctx, tag_v, alloc)) {
            const tv = tv_ob.asSlice();
            ctx_tag_ob.clear();
            ctx_tag_ob.appendSlice(tv) catch {};
        }
        JS_FreeValue(ctx, tag_v);
    }

    const ctx_lower_ob = asciiLowerAlloc(alloc, ctx_tag_ob.asSlice()) orelse return jsException();

    const ctx_lower = ctx_lower_ob.asSlice();
    const effective_tag = if (std.mem.eql(u8, ctx_lower, "html")) "body" else ctx_lower;

    const html_str_ob = jsValToAllocSlice(ctx, text_arg, alloc) orelse return jsException();

    const html_str = html_str_ob.asSlice();
    const html_js = jsNewString(ctx, html_str);
    defer JS_FreeValue(ctx, html_js);

    // XML/XHTML documents must throw SyntaxError when markup is not well-formed XML.
    const doc_ct_v = JS_GetPropertyStr(ctx, doc, "contentType");
    let is_xml_doc_iah = false;
    if (dct_ob := jsValToAllocSlice(ctx, doc_ct_v, alloc)) {
        const dct = dct_ob.asSlice();
        if (dct.len > 0 && !std.mem.eql(u8, dct, "text/html")) {
            is_xml_doc_iah = true;
        }
    }
    JS_FreeValue(ctx, doc_ct_v);
    if (is_xml_doc_iah) {
        const val_fn = JS_GetPropertyStr(ctx, global, "__capsurf_validateXmlFragment");
        defer JS_FreeValue(ctx, val_fn);
        if (JS_IsFunction(ctx, val_fn)) {
            let vargs: [1]JSValue = [html_js];
            const vr = JS_Call(ctx, val_fn, global, 1, &vargs);
            if (jsIsException(vr)) return vr;
            const ok = (vr.tag == JS_TAG_BOOL && vr.u.uint64 != 0);
            JS_FreeValue(ctx, vr);
            if (!ok) {
                return throwDomErrorWithCode(ctx, "The provided markup is not well-formed XML.", "SyntaxError", 12);
            }
        }
    }

    const nodes = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, nodes);

    if (is_html_ns && isHtmlRawTextContextTag(effective_tag)) {
        if (html_str.len > 0) {
            const tn = callMethod1(ctx, doc, "createTextNode", html_js);
            if (tn.tag == JS_TAG_OBJECT) {
                const p_res = callMethod1(ctx, nodes, "push", tn);
                JS_FreeValue(ctx, p_res);
            }
            JS_FreeValue(ctx, tn);
        }
    } else {
        let temp = jsNull();
        if (is_svg_ns && !std.mem.eql(u8, effective_tag, "foreignobject")) {
            const svg_ns_js = jsNewString(ctx, "http://www.w3.org/2000/svg");
            const tag_js = jsNewString(ctx, ctx_tag_ob.asSlice());
            temp = callMethod2(ctx, doc, "createElementNS", svg_ns_js, tag_js);
            JS_FreeValue(ctx, svg_ns_js);
            JS_FreeValue(ctx, tag_js);
        } else {
            const tag_js = jsNewString(ctx, effective_tag);
            temp = callMethod1(ctx, doc, "createElement", tag_js);
            JS_FreeValue(ctx, tag_js);
        }
        if (jsIsException(temp)) return temp;
        defer JS_FreeValue(ctx, temp);
        if (temp.tag != JS_TAG_OBJECT) return jsUndefined();

        const raw_set = JS_GetPropertyStr(ctx, global, "__capsurf_raw_setInnerHTML");
        defer JS_FreeValue(ctx, raw_set);
        if (JS_IsFunction(ctx, raw_set)) {
            let rargs: [1]JSValue = [html_js];
            const raw_res = JS_Call(ctx, raw_set, temp, 1, unsafe { @ptrCast(&rargs[0]) });
            if (jsIsException(raw_res)) {
                clearPendingException(ctx);
            } else {
                JS_FreeValue(ctx, raw_res);
            }
        } else {
            if (unsafe { JS_SetPropertyStr(ctx, temp, "innerHTML", JS_DupValue(ctx, html_js)) } < 0) {
                clearPendingException(ctx);
            }
        }
        let ch = JS_GetPropertyStr(ctx, temp, "firstChild");
        while (ch.tag == JS_TAG_OBJECT) {
            const next = JS_GetPropertyStr(ctx, ch, "nextSibling");
            const p_res = callMethod1(ctx, nodes, "push", ch);
            JS_FreeValue(ctx, p_res);
            JS_FreeValue(ctx, ch);
            ch = next;
        }
        JS_FreeValue(ctx, ch);
    }

    const nlen = getArrayLen(ctx, nodes);
    if (is_bb) {
        let i: u32 = 0;
        while (i < nlen) : (i += 1) {
            const nd = JS_GetPropertyUint32(ctx, nodes, i);
            const r = callMethod2(ctx, parent_node, "insertBefore", nd, this_val);
            JS_FreeValue(ctx, nd);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
    } else if (is_ab) {
        const ref_node = JS_GetPropertyStr(ctx, this_val, "firstChild");
        defer JS_FreeValue(ctx, ref_node);
        let i: u32 = 0;
        while (i < nlen) : (i += 1) {
            const nd = JS_GetPropertyUint32(ctx, nodes, i);
            const r = callMethod2(ctx, this_val, "insertBefore", nd, ref_node);
            JS_FreeValue(ctx, nd);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
    } else if (is_be) {
        let i: u32 = 0;
        while (i < nlen) : (i += 1) {
            const nd = JS_GetPropertyUint32(ctx, nodes, i);
            const r = callMethod1(ctx, this_val, "appendChild", nd);
            JS_FreeValue(ctx, nd);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
    } else if (is_ae) {
        const ref_node = JS_GetPropertyStr(ctx, this_val, "nextSibling");
        defer JS_FreeValue(ctx, ref_node);
        let i: u32 = 0;
        while (i < nlen) : (i += 1) {
            const nd = JS_GetPropertyUint32(ctx, nodes, i);
            const r = callMethod2(ctx, parent_node, "insertBefore", nd, ref_node);
            JS_FreeValue(ctx, nd);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
        }
    }
    // Enforce script-src-attr CSP on inserted subtrees (skip inert template documents).
    let is_inert_tpl = false;
    const od_csp = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (jsIsException(od_csp)) {
        clearPendingException(ctx);
    } else {
        if (od_csp.tag == JS_TAG_OBJECT) {
            const it_v = JS_GetPropertyStr(ctx, od_csp, "_isInertTemplateDocument");
            const td_v = JS_GetPropertyStr(ctx, od_csp, "_isTemplateDoc");
            const it_b = if (jsIsException(it_v)) false else JS_ToBool(ctx, it_v) > 0;
            const td_b = if (jsIsException(td_v)) false else JS_ToBool(ctx, td_v) > 0;
            if (jsIsException(it_v)) clearPendingException(ctx) else JS_FreeValue(ctx, it_v);
            if (jsIsException(td_v)) clearPendingException(ctx) else JS_FreeValue(ctx, td_v);
            is_inert_tpl = it_b || td_b;
        }
        JS_FreeValue(ctx, od_csp);
    }
    if (!is_inert_tpl) {
        const csp_attr_fn = JS_GetPropertyStr(ctx, global, "__capsurf_native_check_script_attr_csp");
        if (JS_IsFunction(ctx, csp_attr_fn)) {
            let ci: u32 = 0;
            while (ci < nlen) : (ci += 1) {
                const nd = JS_GetPropertyUint32(ctx, nodes, ci);
                enforceScriptAttrCspOnSubtreeLocal(ctx, nd, csp_attr_fn, global);
                JS_FreeValue(ctx, nd);
            }
        }
        if (jsIsException(csp_attr_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, csp_attr_fn);
    }
    // Apply dynamically inserted <meta http-equiv="Content-Security-Policy"> to Trusted Types state.
    let mi: u32 = 0;
    while (mi < nlen) : (mi += 1) {
        const nd = JS_GetPropertyUint32(ctx, nodes, mi);
        defer JS_FreeValue(ctx, nd);
        if (nd.tag != JS_TAG_OBJECT) continue;
        const tn_v = JS_GetPropertyStr(ctx, nd, "tagName");
        if (tn_ob := jsValToAllocSlice(ctx, tn_v, alloc)) {
            if (std.ascii.eqlIgnoreCase(tn_ob.asSlice(), "meta")) {
                const he_arg = jsNewString(ctx, "http-equiv");
                const he_v = callMethod1(ctx, nd, "getAttribute", he_arg);
                JS_FreeValue(ctx, he_arg);
                if (he_ob := jsValToAllocSlice(ctx, he_v, alloc)) {
                    if (std.ascii.eqlIgnoreCase(he_ob.asSlice(), "content-security-policy")) {
                        const ct_arg = jsNewString(ctx, "content");
                        const ct_v = callMethod1(ctx, nd, "getAttribute", ct_arg);
                        JS_FreeValue(ctx, ct_arg);
                        if (ct_ob := jsValToAllocSlice(ctx, ct_v, alloc)) {
                            ttConfigureCspFromHeader(ctx, ct_ob.asSlice());
                        }
                        JS_FreeValue(ctx, ct_v);
                    }
                }
                JS_FreeValue(ctx, he_v);
            }
        }
        JS_FreeValue(ctx, tn_v);
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Scroll / Geometry / Visibility / Fullscreen / Shadow DOM
// ---------------------------------------------------------------------------

fn getPropFloatOrZero(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): f64 {
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return 0.0;
    let f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &f, v);
    if (std.math.isNan(f)) return 0.0;
    return f;
}

fn ecHasActiveView(ctx: *JSContext, el: JSValue): bool {
    let od = JS_GetPropertyStr(ctx, el, "_ownerDocument");
    if (od.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, od);
        od = JS_GetPropertyStr(ctx, el, "ownerDocument");
    }
    defer JS_FreeValue(ctx, od);
    if (od.tag == JS_TAG_OBJECT) {
        const dv = JS_GetPropertyStr(ctx, od, "defaultView");
        const has_dv = dv.tag == JS_TAG_OBJECT;
        JS_FreeValue(ctx, dv);
        return has_dv;
    }
    const conn = JS_GetPropertyStr(ctx, el, "isConnected");
    const is_conn = JS_ToBool(ctx, conn) > 0;
    JS_FreeValue(ctx, conn);
    if (!is_conn) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return false;
    const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
    const has_dv = dv.tag == JS_TAG_OBJECT;
    JS_FreeValue(ctx, dv);
    return has_dv;
}

fn ecValidateScrollArgs(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): bool {
    if (argc == 1) {
        const a0 = unsafe { argv[0] };
        if (!jsIsUndefined(a0) && !jsIsNull(a0) && a0.tag != JS_TAG_OBJECT) {
            * = webidlThrowTypeError(ctx, "Failed to execute 'scroll': parameter 1 is not of type 'ScrollToOptions'.");
            return false;
        }
    }
    if (argc >= 1) {
        const a0 = unsafe { argv[0] };
        if (a0.tag == JS_TAG_OBJECT) {
            const bv = JS_GetPropertyStr(ctx, a0, "behavior");
            defer JS_FreeValue(ctx, bv);
            if (jsIsException(bv)) return false;
            if (!jsIsUndefined(bv)) {
                const alloc = std.heap.c_allocator;
                if (bs_ob := jsValToAllocSlice(ctx, bv, alloc)) {
                    const bs = bs_ob.asSlice();
                    if (!std.mem.eql(u8, bs, "auto") && !std.mem.eql(u8, bs, "instant") && !std.mem.eql(u8, bs, "smooth")) {
                        * = webidlThrowTypeError(ctx, "Failed to execute 'scroll': The provided value is not a valid enum value of type ScrollBehavior.");
                        return false;
                    }
                } else {
                    * = webidlThrowTypeError(ctx, "Failed to execute 'scroll': The provided value is not a valid enum value of type ScrollBehavior.");
                    return false;
                }
            }
        }
    }
    return true;
}

@c fn qjs_element_scroll_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!ecValidateScrollArgs(ctx, argc, argv)) return jsException();
    if (!ecHasActiveView(ctx, this_val)) return jsUndefined();

    let target_x = getPropFloatOrZero(ctx, this_val, "scrollLeft");
    let target_y = getPropFloatOrZero(ctx, this_val, "scrollTop");
    if (argc >= 1 && unsafe { argv[0] }.tag == JS_TAG_OBJECT) {
        const opts = unsafe { argv[0] };
        const left_v = JS_GetPropertyStr(ctx, opts, "left");
        if (!jsIsUndefined(left_v)) {
            let f: f64 = 0.0;
            * = JS_ToFloat64(ctx, &f, left_v);
            if (!std.math.isNan(f)) target_x = f;
        }
        JS_FreeValue(ctx, left_v);
        const top_v = JS_GetPropertyStr(ctx, opts, "top");
        if (!jsIsUndefined(top_v)) {
            let f: f64 = 0.0;
            * = JS_ToFloat64(ctx, &f, top_v);
            if (!std.math.isNan(f)) target_y = f;
        }
        JS_FreeValue(ctx, top_v);
    } else if (argc >= 2) {
        let fx: f64 = 0.0;
        let fy: f64 = 0.0;
        * = JS_ToFloat64(ctx, &fx, unsafe { argv[0] });
        * = JS_ToFloat64(ctx, &fy, unsafe { argv[1] });
        target_x = if (std.math.isNan(fx)) 0.0 else fx;
        target_y = if (std.math.isNan(fy)) 0.0 else fy;
    }

    * = JS_SetPropertyStr(ctx, this_val, "scrollLeft", jsFloat(target_x));
    * = JS_SetPropertyStr(ctx, this_val, "scrollTop", jsFloat(target_y));
    return jsUndefined();
}

@c fn qjs_element_scroll_by(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!ecValidateScrollArgs(ctx, argc, argv)) return jsException();
    if (!ecHasActiveView(ctx, this_val)) return jsUndefined();

    let dx: f64 = 0.0;
    let dy: f64 = 0.0;
    if (argc >= 1 && unsafe { argv[0] }.tag == JS_TAG_OBJECT) {
        const opts = unsafe { argv[0] };
        const left_v = JS_GetPropertyStr(ctx, opts, "left");
        if (!jsIsUndefined(left_v)) {
            let f: f64 = 0.0;
            * = JS_ToFloat64(ctx, &f, left_v);
            if (!std.math.isNan(f)) dx = f;
        }
        JS_FreeValue(ctx, left_v);
        const top_v = JS_GetPropertyStr(ctx, opts, "top");
        if (!jsIsUndefined(top_v)) {
            let f: f64 = 0.0;
            * = JS_ToFloat64(ctx, &f, top_v);
            if (!std.math.isNan(f)) dy = f;
        }
        JS_FreeValue(ctx, top_v);
    } else if (argc >= 2) {
        let fx: f64 = 0.0;
        let fy: f64 = 0.0;
        * = JS_ToFloat64(ctx, &fx, unsafe { argv[0] });
        * = JS_ToFloat64(ctx, &fy, unsafe { argv[1] });
        dx = if (std.math.isNan(fx)) 0.0 else fx;
        dy = if (std.math.isNan(fy)) 0.0 else fy;
    }

    const cur_x = getPropFloatOrZero(ctx, this_val, "scrollLeft");
    const cur_y = getPropFloatOrZero(ctx, this_val, "scrollTop");
    * = JS_SetPropertyStr(ctx, this_val, "scrollLeft", jsFloat(cur_x + dx));
    * = JS_SetPropertyStr(ctx, this_val, "scrollTop", jsFloat(cur_y + dy));
    return jsUndefined();
}

fn computeScrollAxis(pos_in_view: f64, elem_size: f64, view_size: f64, cur_scroll: f64, alignment: []const u8): f64 {
    if (std.mem.eql(u8, alignment, "start")) {
        return pos_in_view;
    }
    if (std.mem.eql(u8, alignment, "end")) {
        return pos_in_view + elem_size - view_size;
    }
    if (std.mem.eql(u8, alignment, "center")) {
        return pos_in_view + (elem_size - view_size) / 2.0;
    }
    if (pos_in_view < cur_scroll && pos_in_view + elem_size > cur_scroll + view_size) {
        return cur_scroll;
    }
    if (pos_in_view < cur_scroll) {
        return pos_in_view;
    }
    if (pos_in_view + elem_size > cur_scroll + view_size) {
        return pos_in_view + elem_size - view_size;
    }
    return cur_scroll;
}

fn isScrollOverflowValue(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "auto") ||
        std.ascii.eqlIgnoreCase(s, "scroll") ||
        std.ascii.eqlIgnoreCase(s, "hidden");
}

fn isSameJsObj(a: JSValue, b: JSValue): bool {
    return a.tag == JS_TAG_OBJECT && b.tag == JS_TAG_OBJECT && a.u.uint64 == b.u.uint64;
}

fn getScrollChainParent(ctx: *JSContext, node: JSValue): JSValue {
    if (node.tag != JS_TAG_OBJECT) return jsNull();
    let p = JS_GetPropertyStr(ctx, node, "parentElement");
    if (!jsIsException(p) && p.tag == JS_TAG_OBJECT) return p;
    if (jsIsException(p)) clearPendingException(ctx) else JS_FreeValue(ctx, p);
    const pn = JS_GetPropertyStr(ctx, node, "parentNode");
    if (jsIsException(pn) || pn.tag != JS_TAG_OBJECT) {
        if (jsIsException(pn)) clearPendingException(ctx) else JS_FreeValue(ctx, pn);
        return jsNull();
    }
    const nt_v = JS_GetPropertyStr(ctx, pn, "nodeType");
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt == 11) {
        const host = JS_GetPropertyStr(ctx, pn, "host");
        JS_FreeValue(ctx, pn);
        if (!jsIsException(host) && host.tag == JS_TAG_OBJECT) return host;
        if (jsIsException(host)) clearPendingException(ctx) else JS_FreeValue(ctx, host);
        return jsNull();
    }
    return pn;
}

fn scrollIntoViewInternalDepth(ctx: *JSContext, el: JSValue, block: []const u8, inline_align: []const u8, only_if_needed: bool, frame_depth: u32) {
    if (el.tag != JS_TAG_OBJECT || frame_depth >= 16) return;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let doc = JS_GetPropertyStr(ctx, el, "ownerDocument");
    if (jsIsException(doc)) {
        clearPendingException(ctx);
        doc = JS_GetPropertyStr(ctx, global, "document");
    } else if (doc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, doc);
        doc = JS_GetPropertyStr(ctx, global, "document");
    }
    if (jsIsException(doc)) {
        clearPendingException(ctx);
        doc = jsNull();
    }
    defer JS_FreeValue(ctx, doc);

    let win = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "defaultView") else jsNull();
    if (jsIsException(win)) {
        clearPendingException(ctx);
        win = JS_GetPropertyStr(ctx, global, "window");
    } else if (win.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, win);
        win = JS_GetPropertyStr(ctx, global, "window");
    }
    if (jsIsException(win)) {
        clearPendingException(ctx);
        win = jsNull();
    }
    defer JS_FreeValue(ctx, win);

    let vw: f64 = 1280.0;
    let vh: f64 = 720.0;
    if (win.tag == JS_TAG_OBJECT) {
        const w_v = getPropFloatOrZero(ctx, win, "innerWidth");
        const h_v = getPropFloatOrZero(ctx, win, "innerHeight");
        if (w_v > 0.0) vw = w_v;
        if (h_v > 0.0) vh = h_v;
    }

    const r = callMethod0(ctx, el, "getBoundingClientRect");
    if (jsIsException(r)) {
        clearPendingException(ctx);
        return;
    }
    if (r.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, r);
        return;
    }
    const r_top = getPropFloatOrZero(ctx, r, "top");
    const r_left = getPropFloatOrZero(ctx, r, "left");
    const r_width = getPropFloatOrZero(ctx, r, "width");
    const r_height = getPropFloatOrZero(ctx, r, "height");
    JS_FreeValue(ctx, r);

    let ty = r_top;
    let tx = r_left;

    const doc_body = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "body") else jsNull();
    defer JS_FreeValue(ctx, doc_body);
    const doc_el = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "documentElement") else jsNull();
    defer JS_FreeValue(ctx, doc_el);

    const gcs_fn = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs_fn);
    const alloc = std.heap.c_allocator;

    let cur = getScrollChainParent(ctx, el);
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 256) : (depth += 1) {
        if (isSameJsObj(cur, doc_body) || isSameJsObj(cur, doc_el)) {
            break;
        }
        let is_svg_root = false;
        const cur_ln = JS_GetPropertyStr(ctx, cur, "localName");
        if (ln_s_ob := jsValToAllocSlice(ctx, cur_ln, alloc)) {
            const ln_s = ln_s_ob.asSlice();
            is_svg_root = std.ascii.eqlIgnoreCase(ln_s, "svg");
        }
        JS_FreeValue(ctx, cur_ln);
        if (is_svg_root) {
            const next = getScrollChainParent(ctx, cur);
            JS_FreeValue(ctx, cur);
            cur = next;
            continue;
        }
        let scroll_x_css = false;
        let scroll_y_css = false;
        if (JS_IsFunction(ctx, gcs_fn)) {
            let args: [1]JSValue = [cur];
            const cs = unsafe { JS_Call(ctx, gcs_fn, global, 1, @ptrCast(&args[0])) };
            if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
                const ox_v = JS_GetPropertyStr(ctx, cs, "overflowX");
                if (ox_ob := jsValToAllocSlice(ctx, ox_v, alloc)) {
                    const ox = ox_ob.asSlice();
                    scroll_x_css = isScrollOverflowValue(ox);
                }
                JS_FreeValue(ctx, ox_v);

                const oy_v = JS_GetPropertyStr(ctx, cs, "overflowY");
                if (oy_ob := jsValToAllocSlice(ctx, oy_v, alloc)) {
                    const oy = oy_ob.asSlice();
                    scroll_y_css = isScrollOverflowValue(oy);
                }
                JS_FreeValue(ctx, oy_v);
            } else {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, cs);
        }

        const cur_sh = getPropFloatOrZero(ctx, cur, "scrollHeight");
        const cur_ch = getPropFloatOrZero(ctx, cur, "clientHeight");
        const cur_sw = getPropFloatOrZero(ctx, cur, "scrollWidth");
        const cur_cw = getPropFloatOrZero(ctx, cur, "clientWidth");
        const can_scroll_y = scroll_y_css && cur_sh > cur_ch;
        const can_scroll_x = scroll_x_css && cur_sw > cur_cw;

        if (can_scroll_y || can_scroll_x) {
            const cr = callMethod0(ctx, cur, "getBoundingClientRect");
            if (!jsIsException(cr) && cr.tag == JS_TAG_OBJECT) {
                const cr_top = getPropFloatOrZero(ctx, cr, "top");
                const cr_left = getPropFloatOrZero(ctx, cr, "left");
                if (can_scroll_y && cur_ch > 0.0) {
                    const cur_st = getPropFloatOrZero(ctx, cur, "scrollTop");
                    const rel_top = ty - cr_top;
                    const in_view_y = rel_top >= 0.0 && (rel_top + r_height) <= cur_ch;
                    if (!(only_if_needed && in_view_y)) {
                        let new_st = computeScrollAxis(rel_top + cur_st, r_height, cur_ch, cur_st, block);
                        const max_st = cur_sh - cur_ch;
                        if (new_st < 0.0) new_st = 0.0;
                        if (new_st > max_st) new_st = max_st;
                        let rounded_st = @round(new_st);
                        if (rel_top + r_height - (rounded_st - cur_st) > cur_ch) {
                            rounded_st = @ceil(new_st);
                            if (rounded_st > max_st) rounded_st = max_st;
                        }
                        const delta_y = rounded_st - cur_st;
                        if (delta_y != 0.0) {
                            * = JS_SetPropertyStr(ctx, cur, "scrollTop", jsFloat(rounded_st));
                            ty -= delta_y;
                        }
                    }
                }
                if (can_scroll_x && cur_cw > 0.0) {
                    const cur_sl = getPropFloatOrZero(ctx, cur, "scrollLeft");
                    const rel_left = tx - cr_left;
                    const in_view_x = rel_left >= 0.0 && (rel_left + r_width) <= cur_cw;
                    if (!(only_if_needed && in_view_x)) {
                        let new_sl = computeScrollAxis(rel_left + cur_sl, r_width, cur_cw, cur_sl, inline_align);
                        const max_sl = cur_sw - cur_cw;
                        if (new_sl < 0.0) new_sl = 0.0;
                        if (new_sl > max_sl) new_sl = max_sl;
                        let rounded_sl = @round(new_sl);
                        if (rel_left + r_width - (rounded_sl - cur_sl) > cur_cw) {
                            rounded_sl = @ceil(new_sl);
                            if (rounded_sl > max_sl) rounded_sl = max_sl;
                        }
                        const delta_x = rounded_sl - cur_sl;
                        if (delta_x != 0.0) {
                            * = JS_SetPropertyStr(ctx, cur, "scrollLeft", jsFloat(rounded_sl));
                            tx -= delta_x;
                        }
                    }
                }
            } else {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, cr);
        }

        const next = getScrollChainParent(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);

    if (only_if_needed && ty >= 0.0 && (ty + r_height) <= vh && tx >= 0.0 && (tx + r_width) <= vw) {
        return;
    }

    if (win.tag == JS_TAG_OBJECT) {
        const cur_wx = getPropFloatOrZero(ctx, win, "scrollX");
        const cur_wy = getPropFloatOrZero(ctx, win, "scrollY");
        const new_wx = computeScrollAxis(tx + cur_wx, r_width, vw, cur_wx, inline_align);
        const new_wy = computeScrollAxis(ty + cur_wy, r_height, vh, cur_wy, block);
        const fx = if (new_wx < 0.0) 0.0 else @round(new_wx);
        const fy = if (new_wy < 0.0) 0.0 else @round(new_wy);
        const res = callMethod2(ctx, win, "scrollTo", jsFloat(fx), jsFloat(fy));
        if (jsIsException(res)) clearPendingException(ctx);
        JS_FreeValue(ctx, res);
    }

    // CSSOM View: propagate scroll-into-view to enclosing browsing context container (iframe).
    let frame_el = if (doc.tag == JS_TAG_OBJECT) JS_GetPropertyStr(ctx, doc, "_iframeElement") else jsNull();
    if (jsIsException(frame_el)) {
        clearPendingException(ctx);
        frame_el = jsNull();
    }
    if (frame_el.tag != JS_TAG_OBJECT && win.tag == JS_TAG_OBJECT) {
        JS_FreeValue(ctx, frame_el);
        frame_el = JS_GetPropertyStr(ctx, win, "_frameElement");
        if (jsIsException(frame_el)) {
            clearPendingException(ctx);
            frame_el = jsNull();
        }
    }
    if (frame_el.tag != JS_TAG_OBJECT && win.tag == JS_TAG_OBJECT) {
        JS_FreeValue(ctx, frame_el);
        frame_el = JS_GetPropertyStr(ctx, win, "frameElement");
        if (jsIsException(frame_el)) {
            clearPendingException(ctx);
            frame_el = jsNull();
        }
    }
    defer JS_FreeValue(ctx, frame_el);
    if (frame_el.tag == JS_TAG_OBJECT) {
        const is_popup_v = JS_GetPropertyStr(ctx, frame_el, "_isTopLevelPopup");
        const is_popup = if (jsIsException(is_popup_v)) blk: {
            clearPendingException(ctx);
            break :blk false;
        } else JS_ToBool(ctx, is_popup_v) > 0;
        JS_FreeValue(ctx, is_popup_v);
        if (!is_popup) {
            const p_doc = JS_GetPropertyStr(ctx, frame_el, "ownerDocument");
            if (jsIsException(p_doc)) {
                clearPendingException(ctx);
            } else {
                const diff_doc = p_doc.tag == JS_TAG_OBJECT && !isSameJsObj(p_doc, doc);
                JS_FreeValue(ctx, p_doc);
                if (diff_doc) {
                    scrollIntoViewInternalDepth(ctx, frame_el, block, inline_align, only_if_needed, frame_depth + 1);
                }
            }
        }
    }
}

fn scrollIntoViewInternal(ctx: *JSContext, el: JSValue, block: []const u8, inline_align: []const u8, only_if_needed: bool) {
    scrollIntoViewInternalDepth(ctx, el, block, inline_align, only_if_needed, 0);
}

@c fn qjs_element_scroll_into_view(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    let block_ob = OwnedBytes.fromSlice(alloc, "start") catch return jsUndefined();
    let inline_align_ob = OwnedBytes.fromSlice(alloc, "nearest") catch return jsUndefined();

    if (argc >= 1) {
        const arg = unsafe { argv[0] };
        if (arg.tag == JS_TAG_BOOL && JS_ToBool(ctx, arg) == 0) {
            block_ob.deinit();
            block_ob = OwnedBytes.fromSlice(alloc, "end") catch return jsUndefined();
        } else if (arg.tag == JS_TAG_OBJECT) {
            const b_v = JS_GetPropertyStr(ctx, arg, "block");
            if (!jsIsUndefined(b_v) && !jsIsNull(b_v)) {
                if (bs_ob := jsValToAllocSlice(ctx, b_v, alloc)) {
                    const bs = bs_ob.asSlice();
                    block_ob.clear();
                    block_ob.appendSlice(bs) catch {};
                }
            }
            JS_FreeValue(ctx, b_v);
            const i_v = JS_GetPropertyStr(ctx, arg, "inline");
            if (!jsIsUndefined(i_v) && !jsIsNull(i_v)) {
                if (is_ob := jsValToAllocSlice(ctx, i_v, alloc)) {
                    const is = is_ob.asSlice();
                    inline_align_ob.clear();
                    inline_align_ob.appendSlice(is) catch {};
                }
            }
            JS_FreeValue(ctx, i_v);
        }
    }
    scrollIntoViewInternal(ctx, this_val, block_ob.asSlice(), inline_align_ob.asSlice(), false);
    return jsUndefined();
}

@c fn qjs_element_scroll_into_view_if_needed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    let center = true;
    if (argc >= 1) {
        const arg = unsafe { argv[0] };
        if (arg.tag == JS_TAG_BOOL && JS_ToBool(ctx, arg) == 0) {
            center = false;
        }
    }
    const align_str = if (center) "center" else "nearest";
    scrollIntoViewInternal(ctx, this_val, align_str, align_str, true);
    return jsUndefined();
}

fn wrapDomRectList(ctx: *JSContext, arr: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = JS_GetPropertyStr(ctx, global, "__capsurf_createDOMRectList");
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        let args: [1]JSValue = [arr];
        const res = unsafe { JS_Call(ctx, fn_val, global, 1, @ptrCast(&args[0])) };
        if (!jsIsException(res)) {
            JS_FreeValue(ctx, arr);
            return res;
        }
        clearPendingException(ctx);
    }
    return arr;
}

@c fn qjs_element_get_client_rects(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const dn = JS_GetPropertyStr(ctx, this_val, "_displayNone");
    const is_dn = JS_ToBool(ctx, dn) > 0;
    JS_FreeValue(ctx, dn);
    if (is_dn) {
        return wrapDomRectList(ctx, JS_NewArray(ctx));
    }
    const rect = callMethod0(ctx, this_val, "getBoundingClientRect");
    if (jsIsException(rect)) return rect;
    const arr = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, arr, 0, rect);
    return wrapDomRectList(ctx, arr);
}

@c fn qjs_element_check_visibility(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!isElementConnected(ctx, this_val)) return jsBool(false);
    const dn = JS_GetPropertyStr(ctx, this_val, "_displayNone");
    const is_dn = JS_ToBool(ctx, dn) > 0;
    JS_FreeValue(ctx, dn);
    if (is_dn) return jsBool(false);

    let check_opacity = false;
    let check_vis = false;
    let check_cv_auto = false;
    if (argc >= 1 && unsafe { argv[0] }.tag == JS_TAG_OBJECT) {
        const opts = unsafe { argv[0] };
        const op1 = JS_GetPropertyStr(ctx, opts, "opacityProperty");
        const op2 = JS_GetPropertyStr(ctx, opts, "checkOpacity");
        check_opacity = JS_ToBool(ctx, op1) > 0 || JS_ToBool(ctx, op2) > 0;
        JS_FreeValue(ctx, op1);
        JS_FreeValue(ctx, op2);

        const vp1 = JS_GetPropertyStr(ctx, opts, "visibilityProperty");
        const vp2 = JS_GetPropertyStr(ctx, opts, "checkVisibilityCSS");
        check_vis = JS_ToBool(ctx, vp1) > 0 || JS_ToBool(ctx, vp2) > 0;
        JS_FreeValue(ctx, vp1);
        JS_FreeValue(ctx, vp2);

        const cva = JS_GetPropertyStr(ctx, opts, "contentVisibilityAuto");
        check_cv_auto = JS_ToBool(ctx, cva) > 0;
        JS_FreeValue(ctx, cva);
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs_fn = JS_GetPropertyStr(ctx, global, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs_fn);
    const alloc = std.heap.c_allocator;

    if (JS_IsFunction(ctx, gcs_fn)) {
        let vw = getPropFloatOrZero(ctx, global, "innerWidth");
        if (vw <= 0.0) vw = 800.0;
        let vh = getPropFloatOrZero(ctx, global, "innerHeight");
        if (vh <= 0.0) vh = 600.0;

        let cur = JS_DupValue(ctx, this_val);
        let is_self = true;
        let depth: usize = 0;
        while (cur.tag == JS_TAG_OBJECT && depth < 256) : (depth += 1) {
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
                let args: [1]JSValue = [cur];
                const cs = unsafe { JS_Call(ctx, gcs_fn, global, 1, @ptrCast(&args[0])) };
                if (!jsIsException(cs) && cs.tag == JS_TAG_OBJECT) {
                    const disp_v = JS_GetPropertyStr(ctx, cs, "display");
                    if (disp_ob := jsValToAllocSlice(ctx, disp_v, alloc)) {
                        const disp = disp_ob.asSlice();
                        const hidden_disp = std.ascii.eqlIgnoreCase(disp, "none") || (is_self && std.ascii.eqlIgnoreCase(disp, "contents"));
                        if (hidden_disp) {
                            JS_FreeValue(ctx, disp_v);
                            JS_FreeValue(ctx, cs);
                            JS_FreeValue(ctx, cur);
                            return jsBool(false);
                        }
                    }
                    JS_FreeValue(ctx, disp_v);

                    if (!is_self) {
                        const cv_v = JS_GetPropertyStr(ctx, cs, "contentVisibility");
                        let cv_hidden = false;
                        let cv_auto = false;
                        if (cv_s_ob := jsValToAllocSlice(ctx, cv_v, alloc)) {
                            const cv_s = cv_s_ob.asSlice();
                            const cv_t = std.mem.trim(u8, cv_s, " \t\n\r");
                            if (std.ascii.eqlIgnoreCase(cv_t, "hidden")) {
                                cv_hidden = true;
                            } else if (check_cv_auto && std.ascii.eqlIgnoreCase(cv_t, "auto")) {
                                cv_auto = true;
                            }
                        }
                        JS_FreeValue(ctx, cv_v);
                        if (cv_hidden) {
                            JS_FreeValue(ctx, cs);
                            JS_FreeValue(ctx, cur);
                            return jsBool(false);
                        }
                        if (cv_auto) {
                            const cr = callMethod0(ctx, cur, "getBoundingClientRect");
                            let offscreen = false;
                            if (!jsIsException(cr) && cr.tag == JS_TAG_OBJECT) {
                                const ct = getPropFloatOrZero(ctx, cr, "top");
                                const cb = getPropFloatOrZero(ctx, cr, "bottom");
                                const cl = getPropFloatOrZero(ctx, cr, "left");
                                const crt = getPropFloatOrZero(ctx, cr, "right");
                                if (cb < 0.0 || ct > vh || crt < 0.0 || cl > vw) {
                                    offscreen = true;
                                }
                            } else if (jsIsException(cr)) {
                                clearPendingException(ctx);
                            }
                            JS_FreeValue(ctx, cr);
                            if (offscreen) {
                                JS_FreeValue(ctx, cs);
                                JS_FreeValue(ctx, cur);
                                return jsBool(false);
                            }
                        }
                    }

                    if (check_opacity) {
                        const op_v = JS_GetPropertyStr(ctx, cs, "opacity");
                        if (op_s_ob := jsValToAllocSlice(ctx, op_v, alloc)) {
                            const op_s = op_s_ob.asSlice();
                            const trimmed = std.mem.trim(u8, op_s, " \t\n\r");
                            let is_zero = false;
                            if (trimmed.len > 0) {
                                const f = std.fmt.parseFloat(f64, trimmed) catch 1.0;
                                if (f == 0.0) is_zero = true;
                            }
                            if (is_zero) {
                                JS_FreeValue(ctx, op_v);
                                JS_FreeValue(ctx, cs);
                                JS_FreeValue(ctx, cur);
                                return jsBool(false);
                            }
                        }
                        JS_FreeValue(ctx, op_v);
                    }

                    if (is_self && check_vis) {
                        const vis_v = JS_GetPropertyStr(ctx, cs, "visibility");
                        if (vis_ob := jsValToAllocSlice(ctx, vis_v, alloc)) {
                            const vis = vis_ob.asSlice();
                            const hidden_vis = std.ascii.eqlIgnoreCase(vis, "hidden") || std.ascii.eqlIgnoreCase(vis, "collapse");
                            if (hidden_vis) {
                                JS_FreeValue(ctx, vis_v);
                                JS_FreeValue(ctx, cs);
                                JS_FreeValue(ctx, cur);
                                return jsBool(false);
                            }
                        }
                        JS_FreeValue(ctx, vis_v);
                    }
                } else if (jsIsException(cs)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, cs);
            }
            let next = JS_GetPropertyStr(ctx, cur, "assignedSlot");
            if (jsIsException(next) || next.tag != JS_TAG_OBJECT) {
                if (jsIsException(next)) clearPendingException(ctx) else JS_FreeValue(ctx, next);
                next = JS_GetPropertyStr(ctx, cur, "parentElement");
                if (next.tag != JS_TAG_OBJECT) {
                    JS_FreeValue(ctx, next);
                    next = JS_GetPropertyStr(ctx, cur, "parentNode");
                }
            }
            JS_FreeValue(ctx, cur);
            cur = next;
            is_self = false;
        }
        JS_FreeValue(ctx, cur);
    }
    return jsBool(true);
}

fn elementRejectTypeError(ctx: *JSContext, global: JSValue, msg: []const u8): JSValue {
    const promise_ctor = JS_GetPropertyStr(ctx, global, "Promise");
    defer JS_FreeValue(ctx, promise_ctor);
    const te_ctor = JS_GetPropertyStr(ctx, global, "TypeError");
    defer JS_FreeValue(ctx, te_ctor);
    let te_args: [1]JSValue = [jsNewString(ctx, msg)];
    const err_obj = unsafe { JS_CallConstructor(ctx, te_ctor, 1, @ptrCast(&te_args[0])) };
    JS_FreeValue(ctx, te_args[0]);
    if (JS_IsFunction(ctx, promise_ctor)) {
        const res = callMethod1(ctx, promise_ctor, "reject", err_obj);
        JS_FreeValue(ctx, err_obj);
        return res;
    }
    JS_FreeValue(ctx, err_obj);
    return webidlThrowTypeError(ctx, msg);
}

@c fn qjs_element_request_fullscreen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!coreRequireElementBrand(ctx, this_val)) return elementRejectTypeError(ctx, global, "Illegal invocation");
    let doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (doc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, doc);
        doc = JS_GetPropertyStr(ctx, global, "document");
    }
    defer JS_FreeValue(ctx, doc);
    if (doc.tag == JS_TAG_OBJECT) {
        * = JS_SetPropertyStr(ctx, doc, "_fullscreenElement", JS_DupValue(ctx, this_val));
        const ev_ctor = JS_GetPropertyStr(ctx, global, "Event");
        if (JS_IsFunction(ctx, ev_ctor)) {
            const ev_name = jsNewString(ctx, "fullscreenchange");
            const ev_opts = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, ev_opts, "bubbles", jsBool(true));
            let c_args: [2]JSValue = [ev_name, ev_opts];
            const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&c_args[0])) };
            if (!jsIsException(ev)) {
                const d_res = callMethod1(ctx, doc, "dispatchEvent", ev);
                JS_FreeValue(ctx, d_res);
            } else {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, ev);
            JS_FreeValue(ctx, ev_name);
            JS_FreeValue(ctx, ev_opts);
        }
        JS_FreeValue(ctx, ev_ctor);
    }
    const promise_ctor = JS_GetPropertyStr(ctx, global, "Promise");
    defer JS_FreeValue(ctx, promise_ctor);
    if (JS_IsFunction(ctx, promise_ctor)) {
        return callMethod1(ctx, promise_ctor, "resolve", jsUndefined());
    }
    return jsUndefined();
}

fn isValidShadowHostName(local_name: []const u8): bool {
    const safelist: [18][]const u8 = [
        "article", "aside", "blockquote", "body", "div", "footer",
        "h1", "h2", "h3", "h4", "h5", "h6",
        "header", "main", "nav", "p", "section", "span",
    ];
    for (s of safelist) {
        if (std.mem.eql(u8, local_name, s)) return true;
    }
    if (local_name.len == 0) return false;
    if (local_name[0] < 'a' || local_name[0] > 'z') return false;
    if (std.mem.indexOfScalar(u8, local_name, '-') == null) return false;
    const forbidden: [8][]const u8 = [
        "annotation-xml", "color-profile", "font-face", "font-face-src",
        "font-face-uri", "font-face-format", "font-face-name", "missing-glyph",
    ];
    for (f of forbidden) {
        if (std.mem.eql(u8, local_name, f)) return false;
    }
    return true;
}

@c fn qjs_element_attach_shadow(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1 || unsafe { argv[0] }.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'attachShadow' on 'Element': 1 argument required, but only 0 present.");
    }
    const init = unsafe { argv[0] };
    const mode_v = JS_GetPropertyStr(ctx, init, "mode");
    defer JS_FreeValue(ctx, mode_v);
    if (jsIsUndefined(mode_v) || jsIsNull(mode_v) || JS_ToBool(ctx, mode_v) == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'attachShadow' on 'Element': 1 argument required, but only 0 present.");
    }
    const alloc = std.heap.c_allocator;
    const mode_ob = jsValToAllocSlice(ctx, mode_v, alloc) orelse return jsException();
    const mode = mode_ob.asSlice();
    if (!std.mem.eql(u8, mode, "open") && !std.mem.eql(u8, mode, "closed")) {
        return webidlThrowTypeError(ctx, "Failed to execute 'attachShadow' on 'Element': invalid mode.");
    }

    const sa_v = JS_GetPropertyStr(ctx, init, "slotAssignment");
    defer JS_FreeValue(ctx, sa_v);
    let is_manual_slot = false;
    if (!jsIsUndefined(sa_v)) {
        const sa_ob = jsValToAllocSlice(ctx, sa_v, alloc) orelse return jsException();
        const sa = sa_ob.asSlice();
        if (!std.mem.eql(u8, sa, "named") && !std.mem.eql(u8, sa, "manual")) {
            return webidlThrowTypeError(ctx, "Failed to execute 'attachShadow' on 'Element': invalid slotAssignment.");
        }
        is_manual_slot = std.mem.eql(u8, sa, "manual");
    }

    const cer_v = JS_GetPropertyStr(ctx, init, "customElementRegistry");
    if (jsIsException(cer_v)) return cer_v;
    defer JS_FreeValue(ctx, cer_v);
    let has_custom_cer = false;
    if (!jsIsUndefined(cer_v)) {
        if (jsIsNull(cer_v)) {
            has_custom_cer = true;
        } else if (cer_v.tag != JS_TAG_OBJECT) {
            return webidlThrowTypeError(ctx, "Failed to execute 'attachShadow' on 'Element': Failed to read the 'customElementRegistry' property from 'ShadowRootInit': Failed to convert value to 'CustomElementRegistry'.");
        } else {
            const cer_global = JS_GetGlobalObject(ctx);
            const cer_ctor = JS_GetPropertyStr(ctx, cer_global, "CustomElementRegistry");
            JS_FreeValue(ctx, cer_global);
            const is_cer_inst = cer_ctor.tag == JS_TAG_OBJECT && unsafe { JS_IsInstanceOf(ctx, cer_v, cer_ctor) } > 0;
            JS_FreeValue(ctx, cer_ctor);
            if (!is_cer_inst) {
                return webidlThrowTypeError(ctx, "Failed to execute 'attachShadow' on 'Element': Failed to read the 'customElementRegistry' property from 'ShadowRootInit': Failed to convert value to 'CustomElementRegistry'.");
            }
            has_custom_cer = true;
        }
    }

    const ns_v = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
    defer JS_FreeValue(ctx, ns_v);
    let is_html_ns = false;
    if (!jsIsNull(ns_v) && !jsIsUndefined(ns_v)) {
        if (ns_s_ob := jsValToAllocSlice(ctx, ns_v, alloc)) {
            const ns_s = ns_s_ob.asSlice();
            is_html_ns = std.mem.eql(u8, ns_s, "http://www.w3.org/1999/xhtml");
        }
    }
    let tag_v = JS_GetPropertyStr(ctx, this_val, "localName");
    if (jsIsNull(tag_v) || jsIsUndefined(tag_v)) {
        JS_FreeValue(ctx, tag_v);
        tag_v = JS_GetPropertyStr(ctx, this_val, "tagName");
    }
    defer JS_FreeValue(ctx, tag_v);
    const raw_local_ob_ob = jsValToAllocSlice(ctx, tag_v, alloc) orelse OwnedBytes.init(alloc);
    const raw_local_ob = raw_local_ob_ob.asSlice();
    const local_lower_ob_ob = asciiLowerAlloc(alloc, raw_local_ob) orelse return jsException();
    const local_lower = local_lower_ob_ob.asSlice();
    const host_local = if (is_html_ns) local_lower else if (c := std.mem.indexOfScalar(u8, local_lower, ':')) local_lower[c + 1..] else local_lower;

    if (!is_html_ns || !isValidShadowHostName(host_local)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'attachShadow' on 'Element': This element does not support attachShadow", "NotSupportedError");
    }

    // Per DOM spec: if custom element definition has disabledFeatures containing "shadow", throw NotSupportedError.
    const ce_global = JS_GetGlobalObject(ctx);
    const has_df_fn = JS_GetPropertyStr(ctx, ce_global, "__capsurf_hasDisabledFeature");
    if (JS_IsFunction(ctx, has_df_fn)) {
        const feat_s = jsNewString(ctx, "shadow");
        let df_args: [2]JSValue = [this_val, feat_s];
        const df_res = unsafe { JS_Call(ctx, has_df_fn, ce_global, 2, @ptrCast(&df_args[0])) };
        JS_FreeValue(ctx, feat_s);
        const shadow_disabled = !jsIsException(df_res) && JS_ToBool(ctx, df_res) > 0;
        if (jsIsException(df_res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, df_res);
        }
        if (shadow_disabled) {
            JS_FreeValue(ctx, has_df_fn);
            JS_FreeValue(ctx, ce_global);
            return webidlThrowDOMException(ctx, "Failed to execute 'attachShadow' on 'Element': Shadow root cannot be created on a custom element with disabled shadow.", "NotSupportedError");
        }
    }
    JS_FreeValue(ctx, has_df_fn);
    JS_FreeValue(ctx, ce_global);

    const core = getCoreState(ctx) orelse return jsNull();
    let wm_get_args: [1]JSValue = [this_val];
    const existing_sr = unsafe { JS_Call(ctx, core.wm_get, core.shadow_root_wm, 1, @ptrCast(&wm_get_args[0])) };
    if (existing_sr.tag == JS_TAG_OBJECT) {
        const decl_v = JS_GetPropertyStr(ctx, existing_sr, "_declarative");
        const is_decl = JS_ToBool(ctx, decl_v) > 0;
        JS_FreeValue(ctx, decl_v);
        const ex_mode_v = JS_GetPropertyStr(ctx, existing_sr, "mode");
        let same_mode = false;
        if (em_ob := jsValToAllocSlice(ctx, ex_mode_v, alloc)) {
            const em = em_ob.asSlice();
            same_mode = std.mem.eql(u8, em, mode);
        }
        JS_FreeValue(ctx, ex_mode_v);
        if (is_decl && same_mode) {
            * = JS_SetPropertyStr(ctx, existing_sr, "_declarative", jsBool(false));
            let fc = JS_GetPropertyStr(ctx, existing_sr, "firstChild");
            while (fc.tag == JS_TAG_OBJECT) {
                const rm = callMethod1(ctx, existing_sr, "removeChild", fc);
                JS_FreeValue(ctx, rm);
                JS_FreeValue(ctx, fc);
                fc = JS_GetPropertyStr(ctx, existing_sr, "firstChild");
            }
            JS_FreeValue(ctx, fc);
            const cur_nid_v = JS_GetPropertyStr(ctx, existing_sr, "_nid");
            let has_nid = false;
            if (cur_nid_v.tag == JS_TAG_INT || cur_nid_v.tag == JS_TAG_FLOAT64) {
                let cur_nid_i: i32 = 0;
                if (JS_ToInt32(ctx, unsafe { &cur_nid_i }, cur_nid_v) == 0 && cur_nid_i > 0) {
                    has_nid = true;
                }
            }
            JS_FreeValue(ctx, cur_nid_v);
            if (!has_nid) {
                attachShadowNative(ctx, this_val, existing_sr);
            }
            return existing_sr;
        }
        JS_FreeValue(ctx, existing_sr);
        return webidlThrowDOMException(ctx, "Shadow root cannot be created on a host which already hosts a shadow tree", "NotSupportedError");
    }
    JS_FreeValue(ctx, existing_sr);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sr_ctor = JS_GetPropertyStr(ctx, global, "ShadowRoot");
    defer JS_FreeValue(ctx, sr_ctor);
    let shadow = jsUndefined();
    if (JS_IsFunction(ctx, sr_ctor)) {
        const sr_token = JS_GetPropertyStr(ctx, global, "__capsurf_shadowRootToken");
        defer JS_FreeValue(ctx, sr_token);
        let c_args: [3]JSValue = [this_val, mode_v, sr_token];
        shadow = unsafe { JS_CallConstructor(ctx, sr_ctor, 3, @ptrCast(&c_args[0])) };
    } else {
        const df_ctor = JS_GetPropertyStr(ctx, global, "DocumentFragment");
        defer JS_FreeValue(ctx, df_ctor);
        let dummy: [1]JSValue = [jsUndefined()];
        shadow = unsafe { JS_CallConstructor(ctx, df_ctor, 0, @ptrCast(&dummy[0])) };
    }
    if (jsIsException(shadow)) return shadow;

    * = JS_SetPropertyStr(ctx, shadow, "_slotAssignment", jsNewString(ctx, if (is_manual_slot) "manual" else "named"));
    const df_v = JS_GetPropertyStr(ctx, init, "delegatesFocus");
    * = JS_SetPropertyStr(ctx, shadow, "_delegatesFocus", jsBool(JS_ToBool(ctx, df_v) > 0));
    JS_FreeValue(ctx, df_v);
    const ser_v = JS_GetPropertyStr(ctx, init, "serializable");
    * = JS_SetPropertyStr(ctx, shadow, "_serializable", jsBool(JS_ToBool(ctx, ser_v) > 0));
    JS_FreeValue(ctx, ser_v);
    const clo_v = JS_GetPropertyStr(ctx, init, "clonable");
    * = JS_SetPropertyStr(ctx, shadow, "_clonable", jsBool(JS_ToBool(ctx, clo_v) > 0));
    JS_FreeValue(ctx, clo_v);
    * = JS_SetPropertyStr(ctx, shadow, "_hasCustomElementRegistry", jsBool(has_custom_cer));
    if (has_custom_cer) {
        * = JS_SetPropertyStr(ctx, shadow, "_customElementRegistry", if (jsIsNull(cer_v)) jsNull() else JS_DupValue(ctx, cer_v));
        if (!jsIsNull(cer_v)) {
            const owner_doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
            registerScopedRegistryDoc(ctx, cer_v, owner_doc);
            JS_FreeValue(ctx, owner_doc);
        }
    }

    // Per HTML spec: ShadowRoot's "available to element internals" is false when attached
    // to a custom element candidate before it has been defined/upgraded.
    if (std.mem.indexOfScalar(u8, host_local, '-') != null) {
        let is_upgraded_ce = false;
        const has_own_cer_v = JS_GetPropertyStr(ctx, this_val, "_hasCustomElementRegistry");
        const has_own_cer = JS_ToBool(ctx, has_own_cer_v) > 0;
        JS_FreeValue(ctx, has_own_cer_v);
        const reg = if (has_own_cer) JS_GetPropertyStr(ctx, this_val, "_customElementRegistry") else JS_GetPropertyStr(ctx, global, "customElements");
        if (reg.tag == JS_TAG_OBJECT) {
            const get_fn = JS_GetPropertyStr(ctx, reg, "get");
            if (JS_IsFunction(ctx, get_fn)) {
                const name_v = jsNewString(ctx, host_local);
                let gargs: [1]JSValue = [name_v];
                const ctor = unsafe { JS_Call(ctx, get_fn, reg, 1, @ptrCast(&gargs[0])) };
                JS_FreeValue(ctx, name_v);
                if (jsIsException(ctor)) {
                    clearPendingException(ctx);
                } else {
                    if (JS_IsFunction(ctx, ctor)) {
                        is_upgraded_ce = unsafe { JS_IsInstanceOf(ctx, this_val, ctor) } > 0;
                    }
                    JS_FreeValue(ctx, ctor);
                }
            }
            JS_FreeValue(ctx, get_fn);
        }
        JS_FreeValue(ctx, reg);
        if (!is_upgraded_ce) {
            * = JS_SetPropertyStr(ctx, shadow, "_preDefinition", jsBool(true));
        }
    }

    let wm_set_args: [2]JSValue = [this_val, shadow];
    const s_res = unsafe { JS_Call(ctx, core.wm_set, core.shadow_root_wm, 2, @ptrCast(&wm_set_args[0])) };
    JS_FreeValue(ctx, s_res);
    * = JS_DefinePropertyValueStr(ctx, this_val, "_shadowRoot", JS_DupValue(ctx, shadow), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    attachShadowNative(ctx, this_val, shadow);
    return shadow;
}

fn coreHasOwnPropStr(ctx: *JSContext, obj: JSValue, prop_name: []const u8): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const has_own = JS_GetPropertyStr(ctx, obj_ctor, "hasOwn");
    defer JS_FreeValue(ctx, has_own);
    if (!JS_IsFunction(ctx, has_own)) return false;
    const pname = jsNewString(ctx, prop_name);
    defer JS_FreeValue(ctx, pname);
    let args: [2]JSValue = [obj, pname];
    const r = unsafe { JS_Call(ctx, has_own, jsUndefined(), 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, r);
    return JS_ToBool(ctx, r) > 0;
}

fn coreRequireElementBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (this_val.tag != JS_TAG_OBJECT) return false;
    if (coreHasOwnPropStr(ctx, this_val, "constructor")) return false;
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        clearPendingException(ctx);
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
        clearPendingException(ctx);
        return false;
    }
    return nt == 1;
}

@c fn qjs_element_get_shadow_root(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!coreRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const core = getCoreState(ctx) orelse return jsNull();
    let wm_args: [1]JSValue = [this_val];
    const sr = unsafe { JS_Call(ctx, core.wm_get, core.shadow_root_wm, 1, @ptrCast(&wm_args[0])) };
    if (sr.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, sr);
        return jsNull();
    }
    const mode_v = JS_GetPropertyStr(ctx, sr, "mode");
    defer JS_FreeValue(ctx, mode_v);
    const alloc = std.heap.c_allocator;
    if (mode_ob := jsValToAllocSlice(ctx, mode_v, alloc)) {
        const mode = mode_ob.asSlice();
        const is_open = std.mem.eql(u8, mode, "open");
        if (is_open) return sr;
    }
    JS_FreeValue(ctx, sr);
    return jsNull();
}

@c fn qjs_element_get_internal_shadow_root(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) return jsNull();
    const core = getCoreState(ctx) orelse return jsNull();
    let wm_args: [1]JSValue = [this_val];
    const sr = unsafe { JS_Call(ctx, core.wm_get, core.shadow_root_wm, 1, @ptrCast(&wm_args[0])) };
    if (sr.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, sr);
        return jsNull();
    }
    return sr;
}

fn defineGetter(
    ctx: *JSContext,
    obj: JSValue,
    name: [*:0]const u8,
    getter_fn: (@c fn(*JSContext, JSValue, i32, [*]const JSValue!): JSValue),
    flags: i32,
) {
    const atom = JS_NewAtom(ctx, name);
    const get_val = JS_NewCFunction2(ctx, getter_fn, name, 0, JS_CFUNC_generic, 0);
    * = JS_DefinePropertyGetSet(ctx, obj, atom, get_val, jsUndefined(), flags);
    JS_FreeAtom(ctx, atom);
}

@c fn qjs_patch_element_core(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let proto = if (argc >= 1) JS_DupValue(ctx, unsafe { argv[0] }) else jsUndefined();
    if (proto.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, proto);
        const global = JS_GetGlobalObject(ctx);
        const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
        proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
        JS_FreeValue(ctx, el_ctor);
        JS_FreeValue(ctx, global);
    }
    if (proto.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, proto);
        return jsBool(false);
    }
    defer JS_FreeValue(ctx, proto);

    if (core := getCoreState(ctx)) {
        if (jsIsUndefined(core.orig_get_attribute)) {
            core.orig_get_attribute = JS_GetPropertyStr(ctx, proto, "getAttribute");
        }
        if (jsIsUndefined(core.orig_set_attribute)) {
            core.orig_set_attribute = JS_GetPropertyStr(ctx, proto, "setAttribute");
        }
        if (jsIsUndefined(core.orig_set_attribute_ns)) {
            core.orig_set_attribute_ns = JS_GetPropertyStr(ctx, proto, "setAttributeNS");
        }
        if (jsIsUndefined(core.orig_remove_attribute)) {
            core.orig_remove_attribute = JS_GetPropertyStr(ctx, proto, "removeAttribute");
        }
        if (jsIsUndefined(core.orig_has_attribute)) {
            core.orig_has_attribute = JS_GetPropertyStr(ctx, proto, "hasAttribute");
        }
    }

    webidlDefineMethod(ctx, proto, "getAttribute", qjs_element_get_attribute, 1);
    webidlDefineMethod(ctx, proto, "setAttribute", qjs_element_set_attribute, 2);
    webidlDefineMethod(ctx, proto, "removeAttribute", qjs_element_remove_attribute, 1);
    webidlDefineMethod(ctx, proto, "hasAttribute", qjs_element_has_attribute, 1);
    webidlDefineMethod(ctx, proto, "toggleAttribute", qjs_element_toggle_attribute, 1);
    webidlDefineMethod(ctx, proto, "getAttributeNames", qjs_element_get_attribute_names, 0);
    webidlDefineMethod(ctx, proto, "hasAttributes", qjs_element_has_attributes, 0);
    webidlDefineMethod(ctx, proto, "getAttributeNS", qjs_element_get_attribute_ns, 2);
    webidlDefineMethod(ctx, proto, "setAttributeNS", qjs_element_set_attribute_ns, 3);
    webidlDefineMethod(ctx, proto, "removeAttributeNS", qjs_element_remove_attribute_ns, 2);
    webidlDefineMethod(ctx, proto, "hasAttributeNS", qjs_element_has_attribute_ns, 2);
    webidlDefineMethod(ctx, proto, "getAttributeNode", qjs_element_get_attribute_node, 1);
    webidlDefineMethod(ctx, proto, "getAttributeNodeNS", qjs_element_get_attribute_node_ns, 2);
    webidlDefineMethod(ctx, proto, "setAttributeNode", qjs_element_set_attribute_node, 1);
    webidlDefineMethod(ctx, proto, "setAttributeNodeNS", qjs_element_set_attribute_node_ns, 1);
    webidlDefineMethod(ctx, proto, "removeAttributeNode", qjs_element_remove_attribute_node, 1);

    webidlDefineMethod(ctx, proto, "insertAdjacentElement", qjs_element_insert_adjacent_element, 2);
    webidlDefineMethod(ctx, proto, "insertAdjacentText", qjs_element_insert_adjacent_text, 2);
    webidlDefineMethod(ctx, proto, "insertAdjacentHTML", qjs_element_insert_adjacent_html, 2);

    webidlDefineMethod(ctx, proto, "scroll", qjs_element_scroll_to, 0);
    webidlDefineMethod(ctx, proto, "scrollTo", qjs_element_scroll_to, 0);
    webidlDefineMethod(ctx, proto, "scrollBy", qjs_element_scroll_by, 0);
    webidlDefineMethod(ctx, proto, "scrollIntoView", qjs_element_scroll_into_view, 0);
    webidlDefineMethod(ctx, proto, "scrollIntoViewIfNeeded", qjs_element_scroll_into_view_if_needed, 0);
    webidlDefineMethod(ctx, proto, "getClientRects", qjs_element_get_client_rects, 0);
    webidlDefineMethod(ctx, proto, "checkVisibility", qjs_element_check_visibility, 0);
    webidlDefineMethod(ctx, proto, "requestFullscreen", qjs_element_request_fullscreen, 0);
    webidlDefineMethod(ctx, proto, "attachShadow", qjs_element_attach_shadow, 1);

    defineGetter(ctx, proto, "shadowRoot", qjs_element_get_shadow_root, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    defineGetter(ctx, proto, "_shadowRoot", qjs_element_get_internal_shadow_root, JS_PROP_CONFIGURABLE);

    return jsBool(true);
}

pub fn elementNativeGetAttr(ctx: *JSContext, this_val: JSValue, attr: []const u8): JSValue {
    let args: [1]JSValue = [jsNewString(ctx, attr)];
    defer JS_FreeValue(ctx, args[0]);
    return unsafe { qjs_element_get_attribute(ctx, this_val, 1, @ptrCast(&args[0])) };
}

pub fn elementNativeSetAttr(ctx: *JSContext, this_val: JSValue, attr: []const u8, val_js: JSValue): JSValue {
    let args: [2]JSValue = [jsNewString(ctx, attr), val_js];
    defer JS_FreeValue(ctx, args[0]);
    return unsafe { qjs_element_set_attribute(ctx, this_val, 2, @ptrCast(&args[0])) };
}

pub fn elementNativeRemoveAttr(ctx: *JSContext, this_val: JSValue, attr: []const u8): JSValue {
    let args: [1]JSValue = [jsNewString(ctx, attr)];
    defer JS_FreeValue(ctx, args[0]);
    return unsafe { qjs_element_remove_attribute(ctx, this_val, 1, @ptrCast(&args[0])) };
}

pub fn elementNativeHasAttr(ctx: *JSContext, this_val: JSValue, attr: []const u8): JSValue {
    let args: [1]JSValue = [jsNewString(ctx, attr)];
    defer JS_FreeValue(ctx, args[0]);
    return unsafe { qjs_element_has_attribute(ctx, this_val, 1, @ptrCast(&args[0])) };
}

pub fn registerElementCoreHelpers(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    registerCoreStateClass(rt, &g_element_core_state_class_id, "__CapsurfElementCoreState", qjs_element_core_state_finalizer, qjs_element_core_state_gc_mark);

    const wm_ctor = JS_GetPropertyStr(ctx, global_obj, "WeakMap");
    const wm_proto = JS_GetPropertyStr(ctx, wm_ctor, "prototype");
    let dummy: [1]JSValue = [jsUndefined()];
    const alloc = std.heap.c_allocator;
    // QuickJS opaque ElementCoreState is heap-allocated and released in GC finalizer
    if (core := unsafe { alloc.create(ElementCoreState) } catch null) {
        core.* = ElementCoreState{
            shadow_root_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            wm_get: JS_GetPropertyStr(ctx, wm_proto, "get"),
            wm_set: JS_GetPropertyStr(ctx, wm_proto, "set"),
            wm_has: JS_GetPropertyStr(ctx, wm_proto, "has"),
            orig_get_attribute: jsUndefined(),
            orig_set_attribute: jsUndefined(),
            orig_set_attribute_ns: jsUndefined(),
            orig_remove_attribute: jsUndefined(),
            orig_has_attribute: jsUndefined(),
        };
        const holder = JS_NewObjectClass(ctx, g_element_core_state_class_id);
        * = unsafe { JS_SetOpaque(holder, @ptrCast(core)) };
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_element_core_state", holder, JS_PROP_CONFIGURABLE);
    }
    JS_FreeValue(ctx, wm_proto);
    JS_FreeValue(ctx, wm_ctor);

    webidlDefineMethod(ctx, global_obj, "__capsurf_patchElementCore", qjs_patch_element_core, 1);
}
