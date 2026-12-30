// src/js/impl/index_boot_impl.cp
// Native CP implementation for src/js/shim/index.js (lines 1-1500):
// - Event / DOM / Collection / Observer / Traversal / Range / Parser / XPath / Canvas global exposure
// - Element / Document / Window native constructor wrappers
// - Element.prototype extensions (tagName, CharacterData/Text forwarding, cloneNode, outerHTML,
//   attachInternals, animate, getAnimations, getContext, querySelector/All, getElementsBy*, toDataURL, toBlob)
// - HTML classes & window installation dispatch
// - upgradeElement, upgradedElementsSet, elementNidMap, Node.prototype._nid
// - Document.prototype enhancements (getElementsBy*, body/head/documentElement, doctype,
//   firstChild/lastChild/childNodes, compatMode, createElement, createDocumentFragment, createTextNode + nativeTextProto)

import { OwnedBytes } from "cap:col";
import { ttRequireHtml } from "./trusted_types_impl.cp";
import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_GetProperty,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToString,
    JS_ToFloat64,
    JS_ToInt32,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_Throw,
    JS_NewError,
    JS_IsArray,
    JS_IsFunction,
    JS_GetUint8Array,
    JS_NewUint8ArrayCopy,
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
    webidlThrowTypeError,
    webidlThrowDOMException,
} from "../webidl_runtime.cp";

@c {
    "quickjs.h",
    fn JS_GetPrototype(ctx: *JSContext, val: JSValue): JSValue;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_NewAtomLen(ctx: *JSContext, str: [*]const u8, len: usize): u32;
}

const IB_PROP_C_W: i32 = JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE;
const IB_PROP_C_E: i32 = JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE;

const IB_HTML_NS: []const u8 = "http://www.w3.org/1999/xhtml";
const IB_SVG_NS: []const u8 = "http://www.w3.org/2000/svg";
const IB_MATHML_NS: []const u8 = "http://www.w3.org/1998/Math/MathML";

// ============================================================================
// Common Helpers
// ============================================================================

fn ibGetArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) return unsafe { argv[idx] };
    return jsUndefined();
}

let ib_dummy_argv: [1]JSValue = undefined;
let ib_empty_u8: [0]u8 = [];

fn ibIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v);
}

fn ibSameObj(a: JSValue, b: JSValue): bool {
    if (!ibIsObj(a) || !ibIsObj(b)) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn ibIsStr(v: JSValue): bool {
    return v.tag == JS_TAG_STRING;
}

fn ibIsNum(v: JSValue): bool {
    return v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64;
}

fn ibAsciiLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []u8! {
    // Low-level owned string slice freed by caller (defer alloc.free)
    let out = unsafe { alloc.alloc(u8, s.len)? };
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch >= 'A' && ch <= 'Z') {
            out[i] = ch + 32;
        } else {
            out[i] = ch;
        }
    }
    return out;
}

fn ibAsciiEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        let ca = a[i];
        let cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return false;
    }
    return true;
}

fn ibIndexOfByte(s: []const u8, needle: u8): usize? {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == needle) return i;
    }
    return null;
}

fn ibEndsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return ibAsciiEqlIgnoreCase(s[s.len - suffix.len .. s.len], suffix);
}

fn ibToOwnedSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8! {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return error.JsException;
    defer JS_FreeCString(ctx, ptr);
    const src = unsafe { ptr.?[0..len] };
    // Low-level owned string slice freed by caller (defer alloc.free)
    const out = unsafe { alloc.alloc(u8, len)? };
    if (len > 0) {
        @memcpy(out, src);
    }
    return out;
}

@tls let g_ib_nt_ctx: usize = 0;
@tls let g_ib_nt_atom: u32 = 0;

fn ibGetNodeType(ctx: *JSContext, obj: JSValue): i32 {
    if (!ibIsObj(obj)) return 0;
    const ctx_key = unsafe { @intFromPtr(ctx) };
    if (g_ib_nt_ctx != ctx_key || g_ib_nt_atom == 0) {
        g_ib_nt_ctx = ctx_key;
        g_ib_nt_atom = JS_NewAtom(ctx, "nodeType");
    }
    const nt = JS_GetProperty(ctx, obj, g_ib_nt_atom);
    defer JS_FreeValue(ctx, nt);
    let res: i32 = 0;
    if (JS_ToInt32(ctx, &res, nt) != 0) return 0;
    return res;
}

fn ibGetGlobalOrFallback(ctx: *JSContext, global: JSValue, name: [*:0]const u8): JSValue {
    const v = JS_GetPropertyStr(ctx, global, name);
    if (!jsIsUndefined(v) && !jsIsException(v)) return v;
    JS_FreeValue(ctx, v);
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    return JS_GetPropertyStr(ctx, gt, name);
}

fn ibCallGlobalFn1(ctx: *JSContext, global: JSValue, name: [*:0]const u8, arg0: JSValue): JSValue {
    const fn_val = ibGetGlobalOrFallback(ctx, global, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [arg0];
    return JS_Call(ctx, fn_val, jsUndefined(), 1, &args);
}

fn ibCallGlobalFn2(ctx: *JSContext, global: JSValue, name: [*:0]const u8, arg0: JSValue, arg1: JSValue): JSValue {
    const fn_val = ibGetGlobalOrFallback(ctx, global, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [2]JSValue = [arg0, arg1];
    return JS_Call(ctx, fn_val, jsUndefined(), 2, &args);
}

fn ibMarkNative(ctx: *JSContext, global: JSValue, val: JSValue, name: []const u8) {
    let mn = JS_GetPropertyStr(ctx, global, "markNative");
    if (!JS_IsFunction(ctx, mn)) {
        JS_FreeValue(ctx, mn);
        mn = JS_GetPropertyStr(ctx, global, "__capsurf_markNative");
    }
    if (!JS_IsFunction(ctx, mn)) {
        JS_FreeValue(ctx, mn);
        const gt = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, gt);
        mn = JS_GetPropertyStr(ctx, gt, "markNative");
        if (!JS_IsFunction(ctx, mn)) {
            JS_FreeValue(ctx, mn);
            mn = JS_GetPropertyStr(ctx, gt, "__capsurf_markNative");
        }
    }
    if (JS_IsFunction(ctx, mn)) {
        const name_val = jsNewString(ctx, name);
        let args: [2]JSValue = [val, name_val];
        const r = JS_Call(ctx, mn, jsUndefined(), 2, &args);
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, name_val);
    }
    JS_FreeValue(ctx, mn);
}

fn ibSetToStringTag(ctx: *JSContext, global: JSValue, proto: JSValue, tag: []const u8) {
    if (!ibIsObj(proto)) return;
    const sym_ctor = ibGetGlobalOrFallback(ctx, global, "Symbol");
    defer JS_FreeValue(ctx, sym_ctor);
    if (!ibIsObj(sym_ctor) && !JS_IsFunction(ctx, sym_ctor)) return;
    const tag_sym = JS_GetPropertyStr(ctx, sym_ctor, "toStringTag");
    defer JS_FreeValue(ctx, tag_sym);
    if (jsIsUndefined(tag_sym) || jsIsException(tag_sym)) return;
    const atom = JS_ValueToAtom(ctx, tag_sym);
    defer JS_FreeAtom(ctx, atom);
    const val = jsNewString(ctx, tag);
    unsafe { * = JS_DefinePropertyValue(ctx, proto, atom, val, JS_PROP_CONFIGURABLE); }
}

fn ibGetOwnPropDesc(ctx: *JSContext, global: JSValue, obj: JSValue, prop: []const u8): JSValue {
    const obj_ctor = ibGetGlobalOrFallback(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    if (!ibIsObj(obj_ctor) && !JS_IsFunction(ctx, obj_ctor)) return jsUndefined();
    const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
    defer JS_FreeValue(ctx, gopd);
    if (!JS_IsFunction(ctx, gopd)) return jsUndefined();
    const pval = jsNewString(ctx, prop);
    defer JS_FreeValue(ctx, pval);
    let args: [2]JSValue = [obj, pval];
    const res = JS_Call(ctx, gopd, obj_ctor, 2, &args);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return jsUndefined();
    }
    return res;
}

fn ibDefinePropDesc(ctx: *JSContext, global: JSValue, obj: JSValue, prop: []const u8, desc: JSValue) {
    const obj_ctor = ibGetGlobalOrFallback(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    if (!ibIsObj(obj_ctor) && !JS_IsFunction(ctx, obj_ctor)) return;
    const dp = JS_GetPropertyStr(ctx, obj_ctor, "defineProperty");
    defer JS_FreeValue(ctx, dp);
    if (!JS_IsFunction(ctx, dp)) return;
    const pval = jsNewString(ctx, prop);
    defer JS_FreeValue(ctx, pval);
    let args: [3]JSValue = [obj, pval, desc];
    const res = JS_Call(ctx, dp, obj_ctor, 3, &args);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn ibDefineGetSet(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, getter: JSValue, setter: JSValue, flags: i32) {
    const atom = JS_NewAtom(ctx, prop);
    defer JS_FreeAtom(ctx, atom);
    unsafe { * = JS_DefinePropertyGetSet(ctx, obj, atom, getter, setter, flags); }
}

fn ibHasOwnProp(ctx: *JSContext, global: JSValue, obj: JSValue, prop: []const u8): bool {
    const d = ibGetOwnPropDesc(ctx, global, obj, prop);
    defer JS_FreeValue(ctx, d);
    return ibIsObj(d);
}

fn ibGetArrayLen(ctx: *JSContext, arr: JSValue): i32 {
    if (!ibIsObj(arr)) return 0;
    const lv = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) != 0) return 0;
    if (n < 0) return 0;
    return n;
}

fn ibIsInstanceOf(ctx: *JSContext, proto: JSValue, obj: JSValue): bool {
    if (!ibIsObj(proto) || !ibIsObj(obj)) return false;
    const fn_val = JS_GetPropertyStr(ctx, proto, "isPrototypeOf");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    let args: [1]JSValue = [obj];
    const r = JS_Call(ctx, fn_val, proto, 1, &args);
    defer JS_FreeValue(ctx, r);
    if (jsIsException(r)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    return jsToBool(ctx, r);
}

fn ibThrowDomEx(ctx: *JSContext, msg: []const u8, name: []const u8): JSValue {
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const ctor = JS_GetPropertyStr(ctx, gt, "DOMException");
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        const m = jsNewString(ctx, msg);
        const n = jsNewString(ctx, name);
        let args: [2]JSValue = [m, n];
        const ex = JS_CallConstructor(ctx, ctor, 2, &args);
        JS_FreeValue(ctx, m);
        JS_FreeValue(ctx, n);
        if (!jsIsException(ex)) {
            return JS_Throw(ctx, ex);
        }
        JS_FreeValue(ctx, ex);
    }
    return webidlThrowDOMException(ctx, msg, name);
}

fn ibThrowDomExForDoc(ctx: *JSContext, doc: JSValue, msg: []const u8, name: []const u8): JSValue {
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    let ctor = jsUndefined();
    if (ibIsObj(doc)) {
        const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
        if (ibIsObj(dv)) {
            ctor = JS_GetPropertyStr(ctx, dv, "DOMException");
        }
        JS_FreeValue(ctx, dv);
    }
    if (!JS_IsFunction(ctx, ctor)) {
        JS_FreeValue(ctx, ctor);
        ctor = JS_GetPropertyStr(ctx, gt, "DOMException");
    }
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        const m = jsNewString(ctx, msg);
        const n = jsNewString(ctx, name);
        let args: [2]JSValue = [m, n];
        const ex = JS_CallConstructor(ctx, ctor, 2, &args);
        JS_FreeValue(ctx, m);
        JS_FreeValue(ctx, n);
        if (!jsIsException(ex)) {
            return JS_Throw(ctx, ex);
        }
        JS_FreeValue(ctx, ex);
    }
    return webidlThrowDOMException(ctx, msg, name);
}

// ============================================================================
// Global Exposure Helpers (Sections 1-8)
// ============================================================================

fn ibExposeProp(ctx: *JSContext, global: JSValue, gt: JSValue, win: JSValue, name: [*:0]const u8, to_gt: bool, to_win: bool, skip_if_undef: bool, non_enum: bool) {
    const val = ibGetGlobalOrFallback(ctx, global, name);
    defer JS_FreeValue(ctx, val);
    if (skip_if_undef && jsIsUndefined(val)) return;
    if (non_enum) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, global, name, JS_DupValue(ctx, val), IB_PROP_C_W); }
        if (to_gt && ibIsObj(gt)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, gt, name, JS_DupValue(ctx, val), IB_PROP_C_W); }
        }
        if (to_win && ibIsObj(win)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, win, name, JS_DupValue(ctx, val), IB_PROP_C_W); }
        }
    } else {
        unsafe { * = JS_SetPropertyStr(ctx, global, name, JS_DupValue(ctx, val)); }
        if (to_gt && ibIsObj(gt)) {
            unsafe { * = JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val)); }
        }
        if (to_win && ibIsObj(win)) {
            unsafe { * = JS_SetPropertyStr(ctx, win, name, JS_DupValue(ctx, val)); }
        }
    }
}

fn ibInstallGlobalExposures(ctx: *JSContext, global: JSValue, gt: JSValue, win: JSValue) {
    // __capsurf_nativeEvents
    const ev_names: [12][:0]const u8 = [
        "Event", "MouseEvent", "PointerEvent", "WheelEvent",
        "InputEvent", "KeyboardEvent", "MessageEvent", "HashChangeEvent",
        "PopStateEvent", "Touch", "TouchList", "TouchEvent",
    ];
    const native_events = JS_NewObject(ctx);
    let ei: usize = 0;
    while (ei < ev_names.len) : (ei += 1) {
        const v = ibGetGlobalOrFallback(ctx, global, ev_names[ei].ptr);
        if (!jsIsUndefined(v)) {
            unsafe { * = JS_SetPropertyStr(ctx, native_events, ev_names[ei].ptr, v); }
        } else {
            JS_FreeValue(ctx, v);
        }
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_nativeEvents", native_events, IB_PROP_C_W); }

    // 1. Expose Event classes
    const enum_events: [33][:0]const u8 = [
        "Event", "CustomEvent", "UIEvent", "MouseEvent", "KeyboardEvent",
        "FocusEvent", "InputEvent", "MessageEvent", "SubmitEvent", "FormDataEvent",
        "EventTarget", "DeviceMotionEvent", "DeviceMotionEventAcceleration",
        "DeviceMotionEventRotationRate", "DeviceOrientationEvent",
        "PromiseRejectionEvent", "WheelEvent", "PointerEvent", "DragEvent",
        "TextEvent", "CompositionEvent", "StorageEvent", "ErrorEvent",
        "GamepadEvent", "HashChangeEvent", "PopStateEvent", "PageTransitionEvent",
        "BeforeUnloadEvent", "Touch", "TouchList", "TouchEvent",
        "ClipboardEvent", "SecurityPolicyViolationEvent",
    ];
    let i: usize = 0;
    while (i < enum_events.len) : (i += 1) {
        ibExposeProp(ctx, global, gt, win, enum_events[i].ptr, true, false, false, false);
    }
    ibExposeProp(ctx, global, gt, win, "TransitionEvent", true, false, false, true);
    ibExposeProp(ctx, global, gt, win, "AnimationEvent", true, false, false, true);

    // 2. Expose DOM Collections and Nodes
    const dom_cols: [13][:0]const u8 = [
        "DOMTokenList", "HTMLCollection", "HTMLOptionsCollection",
        "NodeList", "NamedNodeMap", "Attr", "Node",
        "CharacterData", "Text", "Comment", "CDATASection",
        "ProcessingInstruction", "DocumentFragment",
    ];
    i = 0;
    while (i < dom_cols.len) : (i += 1) {
        ibExposeProp(ctx, global, gt, win, dom_cols[i].ptr, false, false, false, false);
    }
    ibExposeProp(ctx, global, gt, win, "HTMLFormControlsCollection", false, false, true, false);
    ibExposeProp(ctx, global, gt, win, "RadioNodeList", false, false, true, false);

    const node_val = ibGetGlobalOrFallback(ctx, global, "Node");
    if (!jsIsUndefined(node_val)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_orig_Node", node_val, 0); }
    } else {
        JS_FreeValue(ctx, node_val);
    }

    // 3. Expose Mutation Observer
    ibExposeProp(ctx, global, gt, win, "MutationObserver", false, false, false, false);
    const mo_val = ibGetGlobalOrFallback(ctx, global, "MutationObserver");
    if (!jsIsUndefined(mo_val)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_orig_MutationObserver", mo_val, 0); }
    } else {
        JS_FreeValue(ctx, mo_val);
    }
    ibExposeProp(ctx, global, gt, win, "MutationRecord", false, false, false, false);

    // 4. Hooks & FormData/FileReader/Request/Response/etc.
    const hook_names: [3][:0]const u8 = [
        "__capsurf_install_proxy_fmt_hook",
        "__capsurf_register_formdata_filereader_classes",
        "__capsurf_register_request_response_classes",
    ];
    i = 0;
    while (i < hook_names.len) : (i += 1) {
        const f = JS_GetPropertyStr(ctx, global, hook_names[i].ptr);
        if (JS_IsFunction(ctx, f)) {
            const r = JS_Call(ctx, f, global, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
            if (jsIsException(r)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, r);
            }
        }
        JS_FreeValue(ctx, f);
    }

    ibExposeProp(ctx, global, gt, win, "Blob", true, false, false, false);
    ibExposeProp(ctx, global, gt, win, "File", true, false, false, false);
    ibExposeProp(ctx, global, gt, win, "FileList", true, false, true, false);
    ibExposeProp(ctx, global, gt, win, "DataTransfer", true, false, true, false);
    ibExposeProp(ctx, global, gt, win, "DataTransferItem", true, false, true, false);
    ibExposeProp(ctx, global, gt, win, "DataTransferItemList", true, false, true, false);
    ibExposeProp(ctx, global, gt, win, "FormData", true, false, true, false);
    ibExposeProp(ctx, global, gt, win, "FileReader", true, false, true, false);
    ibExposeProp(ctx, global, gt, win, "Headers", false, false, true, false);
    ibExposeProp(ctx, global, gt, win, "Request", true, false, true, false);
    ibExposeProp(ctx, global, gt, win, "Response", true, false, true, false);

    ibExposeProp(ctx, global, gt, win, "History", true, true, true, true);
    ibExposeProp(ctx, global, gt, win, "WebSocket", true, true, true, false);
    ibExposeProp(ctx, global, gt, win, "CloseEvent", true, true, true, false);
    ibExposeProp(ctx, global, gt, win, "XMLHttpRequest", true, true, true, false);
    ibExposeProp(ctx, global, gt, win, "XMLHttpRequestEventTarget", true, true, true, false);
    ibExposeProp(ctx, global, gt, win, "XMLHttpRequestUpload", true, true, true, false);

    // 5, 6, 7, 7.5, 8
    const misc_names: [9][:0]const u8 = [
        "NodeFilter", "TreeWalker", "NodeIterator",
        "AbstractRange", "StaticRange", "Range", "Selection",
        "DOMParser", "XMLSerializer",
    ];
    i = 0;
    while (i < misc_names.len) : (i += 1) {
        ibExposeProp(ctx, global, gt, win, misc_names[i].ptr, false, false, false, false);
    }
    const xr = ibGetGlobalOrFallback(ctx, global, "XPathResult");
    const has_xr = !jsIsUndefined(xr);
    JS_FreeValue(ctx, xr);
    if (has_xr) {
        ibExposeProp(ctx, global, gt, win, "XPathResult", false, false, false, false);
        ibExposeProp(ctx, global, gt, win, "XPathExpression", false, false, false, false);
        ibExposeProp(ctx, global, gt, win, "XPathEvaluator", false, false, false, false);
    }
    ibExposeProp(ctx, global, gt, win, "OffscreenCanvas", true, true, true, false);
}

// ============================================================================
// Section 10: Native Constructor Wrappers (Element, Document, Window)
// ============================================================================

@c fn qjs_ib_illegal_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn ibDefStrIfMissing(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, val: []const u8) {
    const cur = JS_GetPropertyStr(ctx, obj, prop);
    const is_undef = jsIsUndefined(cur);
    JS_FreeValue(ctx, cur);
    if (is_undef) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, obj, prop, jsNewString(ctx, val), IB_PROP_C_W); }
    }
}

@c fn qjs_ib_document_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let proto = if (ibIsObj(new_target)) JS_GetPropertyStr(ctx, new_target, "prototype") else jsUndefined();
    if (!ibIsObj(proto)) {
        JS_FreeValue(ctx, proto);
        const doc_ctor = JS_GetPropertyStr(ctx, global, "Document");
        proto = if (ibIsObj(doc_ctor)) JS_GetPropertyStr(ctx, doc_ctor, "prototype") else JS_NewObject(ctx);
        JS_FreeValue(ctx, doc_ctor);
    }

    const inst = JS_NewObject(ctx);
    if (ibIsObj(proto)) {
        unsafe { * = JS_SetPrototype(ctx, inst, proto); }
    }
    JS_FreeValue(ctx, proto);
    if (!ibIsObj(inst)) return inst;

    unsafe {
        * = JS_SetPropertyStr(ctx, inst, "_children", JS_NewArray(ctx));
        * = JS_SetPropertyStr(ctx, inst, "_isJsDocument", jsBool(true));
    }
    if (ibGetNodeType(ctx, inst) != 9) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "nodeType", jsInt(9), IB_PROP_C_W); }
    }
    const nn = JS_GetPropertyStr(ctx, inst, "nodeName");
    const nn_ok = ibIsStr(nn);
    JS_FreeValue(ctx, nn);
    if (!nn_ok) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "nodeName", jsNewString(ctx, "#document"), IB_PROP_C_W); }
    }
    ibDefStrIfMissing(ctx, inst, "URL", "about:blank");
    ibDefStrIfMissing(ctx, inst, "documentURI", "about:blank");
    ibDefStrIfMissing(ctx, inst, "compatMode", "CSS1Compat");
    ibDefStrIfMissing(ctx, inst, "characterSet", "UTF-8");
    ibDefStrIfMissing(ctx, inst, "charset", "UTF-8");
    ibDefStrIfMissing(ctx, inst, "inputEncoding", "UTF-8");
    unsafe {
        * = JS_SetPropertyStr(ctx, inst, "_contentType", jsNewString(ctx, "application/xml"));
        * = JS_DefinePropertyValueStr(ctx, inst, "contentType", jsNewString(ctx, "application/xml"), IB_PROP_C_W);
    }
    ibDefStrIfMissing(ctx, inst, "readyState", "complete");
    const loc = JS_GetPropertyStr(ctx, inst, "location");
    const loc_undef = jsIsUndefined(loc);
    JS_FreeValue(ctx, loc);
    if (loc_undef) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "location", jsNull(), IB_PROP_C_W); }
    }
    return inst;
}

fn ibInstallNativeCtors(ctx: *JSContext, global: JSValue, gt: JSValue, win: JSValue) {
    // Element
    const el_val = JS_GetPropertyStr(ctx, global, "Element");
    if (ibIsObj(el_val) && !JS_IsFunction(ctx, el_val)) {
        const native_proto = JS_GetPropertyStr(ctx, el_val, "prototype");
        const ctor = JS_NewCFunction2(ctx, qjs_ib_illegal_ctor, "Element", 0, JS_CFUNC_constructor, 0);
        unsafe { * = JS_SetConstructor(ctx, ctor, native_proto); }
        ibSetToStringTag(ctx, global, native_proto, "Element");
        ibMarkNative(ctx, global, ctor, "Element");
        unsafe { * = JS_SetPropertyStr(ctx, global, "Element", JS_DupValue(ctx, ctor)); }
        if (ibIsObj(gt)) unsafe { * = JS_SetPropertyStr(ctx, gt, "Element", JS_DupValue(ctx, ctor)); }
        if (ibIsObj(win)) unsafe { * = JS_SetPropertyStr(ctx, win, "Element", JS_DupValue(ctx, ctor)); }
        JS_FreeValue(ctx, ctor);
        JS_FreeValue(ctx, native_proto);
    }
    JS_FreeValue(ctx, el_val);

    // Document
    const doc_val = JS_GetPropertyStr(ctx, global, "Document");
    if (ibIsObj(doc_val) && !JS_IsFunction(ctx, doc_val)) {
        const native_proto = JS_GetPropertyStr(ctx, doc_val, "prototype");
        const ctor = JS_NewCFunction2(ctx, qjs_ib_document_ctor, "Document", 0, JS_CFUNC_constructor, 0);
        unsafe { * = JS_SetConstructor(ctx, ctor, native_proto); }
        ibSetToStringTag(ctx, global, native_proto, "Document");
        ibMarkNative(ctx, global, ctor, "Document");
        unsafe { * = JS_SetPropertyStr(ctx, global, "Document", JS_DupValue(ctx, ctor)); }
        if (ibIsObj(gt)) unsafe { * = JS_SetPropertyStr(ctx, gt, "Document", JS_DupValue(ctx, ctor)); }
        if (ibIsObj(win)) unsafe { * = JS_SetPropertyStr(ctx, win, "Document", JS_DupValue(ctx, ctor)); }
        JS_FreeValue(ctx, ctor);
        JS_FreeValue(ctx, native_proto);
    }
    JS_FreeValue(ctx, doc_val);

    // Window
    const win_ctor_val = JS_GetPropertyStr(ctx, global, "Window");
    if (ibIsObj(win_ctor_val) && !JS_IsFunction(ctx, win_ctor_val)) {
        const native_proto = JS_GetPropertyStr(ctx, win_ctor_val, "prototype");
        const ctor = JS_NewCFunction2(ctx, qjs_ib_illegal_ctor, "Window", 0, JS_CFUNC_constructor, 0);
        unsafe { * = JS_SetConstructor(ctx, ctor, native_proto); }
        ibSetToStringTag(ctx, global, native_proto, "Window");
        ibMarkNative(ctx, global, ctor, "Window");
        unsafe { * = JS_DefinePropertyValueStr(ctx, global, "Window", JS_DupValue(ctx, ctor), IB_PROP_C_W); }
        if (ibIsObj(gt)) unsafe { * = JS_DefinePropertyValueStr(ctx, gt, "Window", JS_DupValue(ctx, ctor), IB_PROP_C_W); }
        if (ibIsObj(win)) unsafe { * = JS_DefinePropertyValueStr(ctx, win, "Window", JS_DupValue(ctx, ctor), IB_PROP_C_W); }
        JS_FreeValue(ctx, ctor);
        JS_FreeValue(ctx, native_proto);
    }
    JS_FreeValue(ctx, win_ctor_val);
}

// ============================================================================
// Element.prototype & CharacterData/Text/Clone/OuterHTML Extensions
// ============================================================================

@c fn qjs_ib_el_tag_name_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (ibGetNodeType(ctx, this_val) != 1) return jsUndefined();
    const orig_get = unsafe { func_data[0] };
    return JS_Call(ctx, orig_get, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
}

@c fn qjs_ib_el_data_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const nt = ibGetNodeType(ctx, this_val);
    if (nt == 3 || nt == 4 || nt == 8) {
        const d = JS_GetPropertyStr(ctx, this_val, "_data");
        if (!jsIsUndefined(d)) return d;
        JS_FreeValue(ctx, d);
        const nv = JS_GetPropertyStr(ctx, this_val, "nodeValue");
        if (ibIsStr(nv)) return nv;
        JS_FreeValue(ctx, nv);
        const tc = JS_GetPropertyStr(ctx, this_val, "textContent");
        if (ibIsStr(tc)) return tc;
        JS_FreeValue(ctx, tc);
        return jsNewString(ctx, "");
    }
    return jsUndefined();
}

@c fn qjs_ib_el_data_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const nt = ibGetNodeType(ctx, this_val);
    if (nt == 3 || nt == 4 || nt == 8) {
        const v = ibGetArg(argc, argv, 0);
        let s = jsUndefined();
        if (jsIsNull(v)) {
            s = jsNewString(ctx, "");
        } else {
            const alloc = std.heap.c_allocator;
            const sl = ibToOwnedSlice(ctx, alloc, v) catch return jsException();
            s = jsNewString(ctx, sl);
            unsafe { alloc.free(sl); }
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, this_val, "_data", JS_DupValue(ctx, s));
            * = JS_SetPropertyStr(ctx, this_val, "nodeValue", s);
        }
    }
    return jsUndefined();
}

@c fn qjs_ib_tp_data_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const nt = ibGetNodeType(ctx, this_val);
    if (nt == 3 || nt == 4 || nt == 8) {
        const d = JS_GetPropertyStr(ctx, this_val, "_data");
        if (!jsIsUndefined(d)) return d;
        JS_FreeValue(ctx, d);
        const tc = JS_GetPropertyStr(ctx, this_val, "textContent");
        if (ibIsStr(tc)) return tc;
        JS_FreeValue(ctx, tc);
        return jsNewString(ctx, "");
    }
    return jsUndefined();
}

@c fn qjs_ib_tp_data_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const nt = ibGetNodeType(ctx, this_val);
    if (nt == 3 || nt == 4 || nt == 8) {
        const v = ibGetArg(argc, argv, 0);
        let s = jsUndefined();
        if (jsIsNull(v)) {
            s = jsNewString(ctx, "");
        } else {
            const alloc = std.heap.c_allocator;
            const sl = ibToOwnedSlice(ctx, alloc, v) catch return jsException();
            s = jsNewString(ctx, sl);
            unsafe { alloc.free(sl); }
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, this_val, "_data", JS_DupValue(ctx, s));
            * = JS_SetPropertyStr(ctx, this_val, "textContent", s);
        }
    }
    return jsUndefined();
}

@c fn qjs_ib_cd_length_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const nt = ibGetNodeType(ctx, this_val);
    if (nt == 3 || nt == 4 || nt == 8) {
        const d = JS_GetPropertyStr(ctx, this_val, "data");
        defer JS_FreeValue(ctx, d);
        if (ibIsStr(d)) {
            const lv = JS_GetPropertyStr(ctx, d, "length");
            return lv;
        }
        return jsInt(0);
    }
    return jsUndefined();
}

@c fn qjs_ib_tp_node_value_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const orig_get = unsafe { func_data[0] };
    let v = jsNull();
    if (JS_IsFunction(ctx, orig_get)) {
        v = JS_Call(ctx, orig_get, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
        if (jsIsException(v)) return v;
    }
    const nt = ibGetNodeType(ctx, this_val);
    if (jsIsNull(v) && (nt == 3 || nt == 4 || nt == 8)) {
        JS_FreeValue(ctx, v);
        const d = JS_GetPropertyStr(ctx, this_val, "_data");
        if (!jsIsUndefined(d)) return d;
        JS_FreeValue(ctx, d);
        const tc = JS_GetPropertyStr(ctx, this_val, "textContent");
        if (ibIsStr(tc)) return tc;
        JS_FreeValue(ctx, tc);
        return jsNewString(ctx, "");
    }
    return v;
}

@c fn qjs_ib_tp_node_value_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const v = ibGetArg(argc, argv, 0);
    const orig_set = unsafe { func_data[0] };
    const has_orig_set = JS_IsFunction(ctx, orig_set);
    if (has_orig_set) {
        let args: [1]JSValue = [v];
        const r = JS_Call(ctx, orig_set, this_val, 1, &args);
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }
    const nt = ibGetNodeType(ctx, this_val);
    if (nt == 3 || nt == 4 || nt == 8) {
        let s = jsUndefined();
        if (jsIsNull(v) || jsIsUndefined(v)) {
            s = jsNewString(ctx, "");
        } else {
            const alloc = std.heap.c_allocator;
            const sl = ibToOwnedSlice(ctx, alloc, v) catch return jsException();
            s = jsNewString(ctx, sl);
            unsafe { alloc.free(sl); }
        }
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_data", JS_DupValue(ctx, s)); }
        if (!has_orig_set) {
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "textContent", s); }
        } else {
            JS_FreeValue(ctx, s);
        }
    }
    return jsUndefined();
}

@c fn qjs_ib_tp_text_content_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const nt = ibGetNodeType(ctx, this_val);
    if (nt == 3 || nt == 4 || nt == 8) {
        const d = JS_GetPropertyStr(ctx, this_val, "_data");
        if (!jsIsUndefined(d)) return d;
        JS_FreeValue(ctx, d);
    }
    const orig_get = unsafe { func_data[0] };
    return JS_Call(ctx, orig_get, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
}

@c fn qjs_ib_tp_text_content_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const v = ibGetArg(argc, argv, 0);
    const nt = ibGetNodeType(ctx, this_val);
    if (nt == 3 || nt == 4 || nt == 8) {
        let s = jsUndefined();
        if (jsIsNull(v) || jsIsUndefined(v)) {
            s = jsNewString(ctx, "");
        } else {
            const alloc = std.heap.c_allocator;
            const sl = ibToOwnedSlice(ctx, alloc, v) catch return jsException();
            s = jsNewString(ctx, sl);
            unsafe { alloc.free(sl); }
        }
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_data", s); }
    }
    const orig_set = unsafe { func_data[0] };
    let args: [1]JSValue = [v];
    return JS_Call(ctx, orig_set, this_val, 1, &args);
}

fn ibGetLowerTag(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): []u8! {
    let tag_val = JS_GetPropertyStr(ctx, el, "localName");
    if (jsIsUndefined(tag_val) || jsIsNull(tag_val)) {
        JS_FreeValue(ctx, tag_val);
        tag_val = JS_GetPropertyStr(ctx, el, "tagName");
    }
    if (jsIsUndefined(tag_val) || jsIsNull(tag_val)) {
        JS_FreeValue(ctx, tag_val);
        return unsafe { alloc.alloc(u8, 0) };
    }
    defer JS_FreeValue(ctx, tag_val);
    const raw = ibToOwnedSlice(ctx, alloc, tag_val)?;
    defer unsafe { alloc.free(raw); }
    return ibAsciiLowerAlloc(alloc, raw);
}

fn ibCopyCloneCustomElementRegistry(ctx: *JSContext, src: JSValue, dst: JSValue, deep: bool) {
    if (!ibIsObj(src) || !ibIsObj(dst)) return;
    let has_cer = false;
    let cer_val = jsNull();
    const src_has_v = JS_GetPropertyStr(ctx, src, "_hasCustomElementRegistry");
    if (jsIsException(src_has_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (jsToBool(ctx, src_has_v)) {
            has_cer = true;
            let cv = JS_GetPropertyStr(ctx, src, "_customElementRegistry");
            if (jsIsException(cv)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                cv = jsNull();
            } else if (jsIsUndefined(cv)) {
                JS_FreeValue(ctx, cv);
                cv = jsNull();
            }
            cer_val = cv;
        }
        JS_FreeValue(ctx, src_has_v);
    }
    if (!has_cer) {
        const get_root = JS_GetPropertyStr(ctx, src, "getRootNode");
        if (JS_IsFunction(ctx, get_root)) {
            const n_root = JS_Call(ctx, get_root, src, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
            if (jsIsException(n_root)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (ibIsObj(n_root)) {
                const r_has_v = JS_GetPropertyStr(ctx, n_root, "_hasCustomElementRegistry");
                if (jsIsException(r_has_v)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    if (jsToBool(ctx, r_has_v)) {
                        has_cer = true;
                        let cv = JS_GetPropertyStr(ctx, n_root, "_customElementRegistry");
                        if (jsIsException(cv)) {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                            cv = jsNull();
                        } else if (jsIsUndefined(cv)) {
                            JS_FreeValue(ctx, cv);
                            cv = jsNull();
                        }
                        cer_val = cv;
                    }
                    JS_FreeValue(ctx, r_has_v);
                }
            }
            JS_FreeValue(ctx, n_root);
        }
        JS_FreeValue(ctx, get_root);
    }
    if (has_cer) {
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, dst, "_hasCustomElementRegistry", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, dst, "_customElementRegistry", cer_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    } else {
        JS_FreeValue(ctx, cer_val);
    }
    if (deep) {
        let s_kids = JS_GetPropertyStr(ctx, src, "childNodes");
        if (!ibIsObj(s_kids)) {
            JS_FreeValue(ctx, s_kids);
            s_kids = JS_GetPropertyStr(ctx, src, "_children");
        }
        let d_kids = JS_GetPropertyStr(ctx, dst, "childNodes");
        if (!ibIsObj(d_kids)) {
            JS_FreeValue(ctx, d_kids);
            d_kids = JS_GetPropertyStr(ctx, dst, "_children");
        }
        if (ibIsObj(s_kids) && ibIsObj(d_kids)) {
            const s_len = ibGetArrayLen(ctx, s_kids);
            const d_len = ibGetArrayLen(ctx, d_kids);
            const min_len = if (s_len < d_len) s_len else d_len;
            let ci: i32 = 0;
            while (ci < min_len) : (ci += 1) {
                const sc = JS_GetPropertyUint32(ctx, s_kids, @as(u32, ci));
                const dc = JS_GetPropertyUint32(ctx, d_kids, @as(u32, ci));
                if (ibGetNodeType(ctx, sc) == 1 && ibGetNodeType(ctx, dc) == 1) {
                    ibCopyCloneCustomElementRegistry(ctx, sc, dc, true);
                }
                JS_FreeValue(ctx, sc);
                JS_FreeValue(ctx, dc);
            }
        }
        JS_FreeValue(ctx, s_kids);
        JS_FreeValue(ctx, d_kids);
    }
}

fn ibCopyCloneFormState(ctx: *JSContext, src: JSValue, dst: JSValue, deep: bool): JSValue {
    if (!ibIsObj(src) || !ibIsObj(dst)) return JS_DupValue(ctx, dst);
    const via_ns_v = JS_GetPropertyStr(ctx, src, "_viaNS");
    const is_via_ns = jsToBool(ctx, via_ns_v);
    JS_FreeValue(ctx, via_ns_v);
    if (is_via_ns) {
        let src_ns = JS_GetPropertyStr(ctx, src, "_namespaceURI");
        if (jsIsUndefined(src_ns)) {
            JS_FreeValue(ctx, src_ns);
            src_ns = JS_GetPropertyStr(ctx, src, "namespaceURI");
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, dst, "_viaNS", jsBool(true));
            * = JS_SetPropertyStr(ctx, dst, "_namespaceURI", JS_DupValue(ctx, src_ns));
            * = JS_DefinePropertyValueStr(ctx, dst, "namespaceURI", src_ns, IB_PROP_C_W);
        }
    }
    const alloc = std.heap.c_allocator;
    const tag = ibGetLowerTag(ctx, alloc, src) catch return JS_DupValue(ctx, dst);
    defer unsafe { alloc.free(tag); }

    if (std.mem.eql(u8, tag, "input")) {
        const vd = JS_GetPropertyStr(ctx, src, "_valueDirty");
        if (jsToBool(ctx, vd)) {
            unsafe { * = JS_SetPropertyStr(ctx, dst, "_valueDirty", jsBool(true)); }
            unsafe { * = JS_SetPropertyStr(ctx, dst, "_value", JS_GetPropertyStr(ctx, src, "_value")); }
        }
        JS_FreeValue(ctx, vd);
        const cd = JS_GetPropertyStr(ctx, src, "_checkedDirty");
        if (jsToBool(ctx, cd)) {
            unsafe { * = JS_SetPropertyStr(ctx, dst, "_checkedDirty", jsBool(true)); }
            unsafe { * = JS_SetPropertyStr(ctx, dst, "_checked", JS_GetPropertyStr(ctx, src, "_checked")); }
        }
        JS_FreeValue(ctx, cd);
        const ind = JS_GetPropertyStr(ctx, src, "_indeterminate");
        if (jsToBool(ctx, ind)) {
            unsafe { * = JS_SetPropertyStr(ctx, dst, "_indeterminate", jsBool(true)); }
        }
        JS_FreeValue(ctx, ind);
    } else if (std.mem.eql(u8, tag, "textarea")) {
        const vd = JS_GetPropertyStr(ctx, src, "_valueDirty");
        if (jsToBool(ctx, vd)) {
            unsafe { * = JS_SetPropertyStr(ctx, dst, "_valueDirty", jsBool(true)); }
            unsafe { * = JS_SetPropertyStr(ctx, dst, "_value", JS_GetPropertyStr(ctx, src, "_value")); }
        } else {
            const sv = JS_GetPropertyStr(ctx, src, "_value");
            if (!jsIsUndefined(sv)) {
                unsafe { * = JS_SetPropertyStr(ctx, dst, "_value", sv); }
            } else {
                JS_FreeValue(ctx, sv);
            }
        }
        JS_FreeValue(ctx, vd);
    } else if (std.mem.eql(u8, tag, "script")) {
        const as_val = JS_GetPropertyStr(ctx, src, "_alreadyStarted");
        if (jsToBool(ctx, as_val)) {
            unsafe { * = JS_SetPropertyStr(ctx, dst, "_alreadyStarted", jsBool(true)); }
        }
        JS_FreeValue(ctx, as_val);
    }

    // Custom element registry (scoped / null registry, including root inheritance)
    ibCopyCloneCustomElementRegistry(ctx, src, dst, false);

    // ShadowRoot clonable
    const sr = JS_GetPropertyStr(ctx, src, "_shadowRoot");
    const dst_sr = JS_GetPropertyStr(ctx, dst, "_shadowRoot");
    const dst_attach = JS_GetPropertyStr(ctx, dst, "attachShadow");
    if (ibIsObj(sr) && !ibIsObj(dst_sr) && JS_IsFunction(ctx, dst_attach)) {
        const clonable = JS_GetPropertyStr(ctx, sr, "clonable");
        const is_clonable = jsToBool(ctx, clonable);
        JS_FreeValue(ctx, clonable);
        if (is_clonable) {
            const init_obj = JS_NewObject(ctx);
            let mode = JS_GetPropertyStr(ctx, sr, "mode");
            if (!jsToBool(ctx, mode)) {
                JS_FreeValue(ctx, mode);
                mode = jsNewString(ctx, "open");
            }
            const df = JS_GetPropertyStr(ctx, sr, "delegatesFocus");
            const ser = JS_GetPropertyStr(ctx, sr, "serializable");
            let sa = JS_GetPropertyStr(ctx, sr, "slotAssignment");
            if (!jsToBool(ctx, sa)) {
                JS_FreeValue(ctx, sa);
                sa = jsNewString(ctx, "named");
            }
            unsafe {
                * = JS_SetPropertyStr(ctx, init_obj, "mode", mode);
                * = JS_SetPropertyStr(ctx, init_obj, "clonable", jsBool(true));
                * = JS_SetPropertyStr(ctx, init_obj, "delegatesFocus", jsBool(jsToBool(ctx, df)));
                * = JS_SetPropertyStr(ctx, init_obj, "serializable", jsBool(jsToBool(ctx, ser)));
                * = JS_SetPropertyStr(ctx, init_obj, "slotAssignment", sa);
            }
            const sr_has_cer = JS_GetPropertyStr(ctx, sr, "_hasCustomElementRegistry");
            if (jsToBool(ctx, sr_has_cer)) {
                const sr_cer = JS_GetPropertyStr(ctx, sr, "_customElementRegistry");
                unsafe {
                    * = JS_SetPropertyStr(ctx, init_obj, "customElementRegistry", sr_cer);
                }
            }
            JS_FreeValue(ctx, sr_has_cer);
            JS_FreeValue(ctx, df);
            JS_FreeValue(ctx, ser);

            let attach_args: [1]JSValue = [init_obj];
            const cloned_sr = JS_Call(ctx, dst_attach, dst, 1, &attach_args);
            JS_FreeValue(ctx, init_obj);
            if (!jsIsException(cloned_sr) && ibIsObj(cloned_sr)) {
                let sr_kids = JS_GetPropertyStr(ctx, sr, "childNodes");
                if (!ibIsObj(sr_kids)) {
                    JS_FreeValue(ctx, sr_kids);
                    sr_kids = JS_GetPropertyStr(ctx, sr, "_children");
                }
                if (ibIsObj(sr_kids)) {
                    const sk_len = ibGetArrayLen(ctx, sr_kids);
                    const app_fn = JS_GetPropertyStr(ctx, cloned_sr, "appendChild");
                    if (JS_IsFunction(ctx, app_fn)) {
                        let si: i32 = 0;
                        while (si < sk_len) : (si += 1) {
                            const kid = JS_GetPropertyUint32(ctx, sr_kids, @as(u32, si));
                            const cn_fn = JS_GetPropertyStr(ctx, kid, "cloneNode");
                            if (JS_IsFunction(ctx, cn_fn)) {
                                let cn_args: [1]JSValue = [jsBool(true)];
                                const ck = JS_Call(ctx, cn_fn, kid, 1, &cn_args);
                                if (!jsIsException(ck)) {
                                    let a_args: [1]JSValue = [ck];
                                    const ar = JS_Call(ctx, app_fn, cloned_sr, 1, &a_args);
                                    JS_FreeValue(ctx, ar);
                                }
                                JS_FreeValue(ctx, ck);
                            }
                            JS_FreeValue(ctx, cn_fn);
                            JS_FreeValue(ctx, kid);
                        }
                    }
                    JS_FreeValue(ctx, app_fn);
                }
                JS_FreeValue(ctx, sr_kids);
            }
            JS_FreeValue(ctx, cloned_sr);
        }
    }
    JS_FreeValue(ctx, sr);
    JS_FreeValue(ctx, dst_sr);
    JS_FreeValue(ctx, dst_attach);

    if (deep) {
        if (std.mem.eql(u8, tag, "template")) {
            const sc = JS_GetPropertyStr(ctx, src, "content");
            const dc = JS_GetPropertyStr(ctx, dst, "content");
            if (ibIsObj(sc) && ibIsObj(dc)) {
                const rem_fn = JS_GetPropertyStr(ctx, dc, "removeChild");
                if (JS_IsFunction(ctx, rem_fn)) {
                    while (true) {
                        const fc = JS_GetPropertyStr(ctx, dc, "firstChild");
                        if (!ibIsObj(fc)) {
                            JS_FreeValue(ctx, fc);
                            break;
                        }
                        let r_args: [1]JSValue = [fc];
                        const rr = JS_Call(ctx, rem_fn, dc, 1, &r_args);
                        JS_FreeValue(ctx, rr);
                        JS_FreeValue(ctx, fc);
                    }
                }
                JS_FreeValue(ctx, rem_fn);

                let t_kids = JS_GetPropertyStr(ctx, sc, "childNodes");
                if (!ibIsObj(t_kids)) {
                    JS_FreeValue(ctx, t_kids);
                    t_kids = JS_GetPropertyStr(ctx, sc, "_children");
                }
                if (ibIsObj(t_kids)) {
                    const tk_len = ibGetArrayLen(ctx, t_kids);
                    const app_fn = JS_GetPropertyStr(ctx, dc, "appendChild");
                    if (JS_IsFunction(ctx, app_fn)) {
                        let ti: i32 = 0;
                        while (ti < tk_len) : (ti += 1) {
                            const kid = JS_GetPropertyUint32(ctx, t_kids, @as(u32, ti));
                            const cn_fn = JS_GetPropertyStr(ctx, kid, "cloneNode");
                            if (JS_IsFunction(ctx, cn_fn)) {
                                let cn_args: [1]JSValue = [jsBool(true)];
                                const ck = JS_Call(ctx, cn_fn, kid, 1, &cn_args);
                                if (!jsIsException(ck)) {
                                    let a_args: [1]JSValue = [ck];
                                    const ar = JS_Call(ctx, app_fn, dc, 1, &a_args);
                                    JS_FreeValue(ctx, ar);
                                }
                                JS_FreeValue(ctx, ck);
                            }
                            JS_FreeValue(ctx, cn_fn);
                            JS_FreeValue(ctx, kid);
                        }
                    }
                    JS_FreeValue(ctx, app_fn);
                }
                JS_FreeValue(ctx, t_kids);
            }
            JS_FreeValue(ctx, sc);
            JS_FreeValue(ctx, dc);
        }

        let s_item = JS_GetPropertyStr(ctx, src, "firstElementChild");
        let d_item = JS_GetPropertyStr(ctx, dst, "firstElementChild");
        if (ibIsObj(s_item) && ibIsObj(d_item)) {
            const gt = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, gt);
            const up_fn = JS_GetPropertyStr(ctx, gt, "upgradeElement");
            defer JS_FreeValue(ctx, up_fn);
            while (ibIsObj(s_item) && ibIsObj(d_item)) {
                let up_d = JS_DupValue(ctx, d_item);
                if (JS_IsFunction(ctx, up_fn)) {
                    let u_args: [1]JSValue = [d_item];
                    const ur = JS_Call(ctx, up_fn, jsUndefined(), 1, &u_args);
                    if (!jsIsException(ur)) {
                        JS_FreeValue(ctx, up_d);
                        up_d = ur;
                    } else {
                        JS_FreeValue(ctx, ur);
                    }
                }
                const next = ibCopyCloneFormState(ctx, s_item, up_d, true);
                JS_FreeValue(ctx, next);
                JS_FreeValue(ctx, up_d);
                const s_next = JS_GetPropertyStr(ctx, s_item, "nextElementSibling");
                const d_next = JS_GetPropertyStr(ctx, d_item, "nextElementSibling");
                JS_FreeValue(ctx, s_item);
                JS_FreeValue(ctx, d_item);
                s_item = s_next;
                d_item = d_next;
            }
        }
        JS_FreeValue(ctx, s_item);
        JS_FreeValue(ctx, d_item);
    }

    return JS_DupValue(ctx, dst);
}

fn ibResolveDocCeRegistry(ctx: *JSContext, doc: JSValue): JSValue {
    if (!ibIsObj(doc)) return jsUndefined();
    const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
    defer JS_FreeValue(ctx, dv);
    if (!ibIsObj(dv)) return jsUndefined();
    const reg = JS_GetPropertyStr(ctx, dv, "customElements");
    if (ibIsObj(reg)) return reg;
    JS_FreeValue(ctx, reg);
    return jsUndefined();
}

fn ibIsNonEmptyJsStr(ctx: *JSContext, val: JSValue): bool {
    if (!ibIsStr(val)) return false;
    let out_len: usize = 0;
    const cptr = JS_ToCStringLen2(ctx, &out_len, val, 0);
    if (cptr == null) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    JS_FreeCString(ctx, cptr);
    return out_len > 0;
}

fn ibGetIsAttrFallback(ctx: *JSContext, el: JSValue, lower_tag: []const u8): JSValue {
    if (lower_tag.len == 0 || std.mem.indexOfScalar(u8, lower_tag, '-') != null) return jsNull();
    const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
    if (jsIsException(ga)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsNull();
    }
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return jsNull();
    const is_k = jsNewString(ctx, "is");
    defer JS_FreeValue(ctx, is_k);
    let args: [1]JSValue = [is_k];
    const attr_v = JS_Call(ctx, ga, el, 1, &args);
    if (jsIsException(attr_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsNull();
    }
    if (ibIsNonEmptyJsStr(ctx, attr_v)) return attr_v;
    JS_FreeValue(ctx, attr_v);
    return jsNull();
}

fn ibUpgradeCustomTree(ctx: *JSContext, node: JSValue, deep: bool, get_def: JSValue, up_ce: JSValue) {
    if (!ibIsObj(node) || ibGetNodeType(ctx, node) != 1) return;
    const alloc = std.heap.c_allocator;
    const ln = ibGetLowerTag(ctx, alloc, node) catch return;
    defer unsafe { alloc.free(ln); }
    const ln_val = jsNewString(ctx, ln);
    defer JS_FreeValue(ctx, ln_val);

    const owner_doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
    defer JS_FreeValue(ctx, owner_doc);
    const has_cer_v = JS_GetPropertyStr(ctx, node, "_hasCustomElementRegistry");
    let skip_upgrade = false;
    let ce_reg = jsUndefined();
    if (jsToBool(ctx, has_cer_v)) {
        const node_cer = JS_GetPropertyStr(ctx, node, "_customElementRegistry");
        if (ibIsObj(node_cer)) {
            ce_reg = node_cer;
        } else {
            JS_FreeValue(ctx, node_cer);
            skip_upgrade = true;
        }
    } else {
        ce_reg = ibResolveDocCeRegistry(ctx, owner_doc);
    }
    JS_FreeValue(ctx, has_cer_v);
    defer JS_FreeValue(ctx, ce_reg);

    if (!skip_upgrade) {
        let def = jsNull();
        let used_is_val = false;
        let is_val_js = JS_GetPropertyStr(ctx, node, "_isValue");
        if (jsIsException(is_val_js)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            is_val_js = jsNull();
        }
        if (!ibIsNonEmptyJsStr(ctx, is_val_js)) {
            const fb_is = ibGetIsAttrFallback(ctx, node, ln);
            if (ibIsStr(fb_is)) {
                JS_FreeValue(ctx, is_val_js);
                is_val_js = fb_is;
                if (unsafe { JS_DefinePropertyValueStr(ctx, node, "_isValue", JS_DupValue(ctx, is_val_js), IB_PROP_C_W) } < 0) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
            } else {
                JS_FreeValue(ctx, fb_is);
            }
        }
        defer JS_FreeValue(ctx, is_val_js);
        if (ibIsStr(is_val_js)) {
            let ed = jsNull();
            if (ibIsObj(ce_reg)) {
                let gd_args: [2]JSValue = [is_val_js, ce_reg];
                ed = JS_Call(ctx, get_def, jsUndefined(), 2, &gd_args);
            } else {
                let gd_args: [1]JSValue = [is_val_js];
                ed = JS_Call(ctx, get_def, jsUndefined(), 1, &gd_args);
            }
            if (!jsIsException(ed) && ibIsObj(ed)) {
                const ext_v = JS_GetPropertyStr(ctx, ed, "extendsTag");
                if (ibIsStr(ext_v)) {
                    if (es := ibToOwnedSlice(ctx, alloc, ext_v) catch null) {
                        if (std.mem.eql(u8, es, ln)) {
                            JS_FreeValue(ctx, def);
                            def = JS_DupValue(ctx, ed);
                            used_is_val = true;
                        }
                        unsafe { alloc.free(es); }
                    }
                }
                JS_FreeValue(ctx, ext_v);
            }
            JS_FreeValue(ctx, ed);
        }
        if (!ibIsObj(def)) {
            if (ibIsObj(ce_reg)) {
                let gd_args: [2]JSValue = [ln_val, ce_reg];
                def = JS_Call(ctx, get_def, jsUndefined(), 2, &gd_args);
            } else {
                let gd_args: [1]JSValue = [ln_val];
                def = JS_Call(ctx, get_def, jsUndefined(), 1, &gd_args);
            }
            if (!jsIsException(def) && ibIsObj(def)) {
                const ext_v = JS_GetPropertyStr(ctx, def, "extendsTag");
                const has_ext = jsToBool(ctx, ext_v);
                JS_FreeValue(ctx, ext_v);
                if (has_ext) {
                    JS_FreeValue(ctx, def);
                    def = jsNull();
                }
            }
        }
        if (!jsIsException(def) && ibIsObj(def)) {
            const ce_ctor = JS_GetPropertyStr(ctx, def, "constructor");
            if (JS_IsFunction(ctx, ce_ctor)) {
                const ce_proto = JS_GetPropertyStr(ctx, ce_ctor, "prototype");
                if (!ibIsInstanceOf(ctx, ce_proto, node)) {
                    const opts = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, opts, "tagName", JS_GetPropertyStr(ctx, def, "name"));
                        * = JS_SetPropertyStr(ctx, opts, "fireConnectedCallback", jsBool(false));
                        if (used_is_val) {
                            * = JS_SetPropertyStr(ctx, opts, "is", JS_DupValue(ctx, is_val_js));
                        }
                    }
                    let uc_args: [3]JSValue = [node, ce_ctor, opts];
                    const ur = JS_Call(ctx, up_ce, jsUndefined(), 3, &uc_args);
                    JS_FreeValue(ctx, ur);
                    JS_FreeValue(ctx, opts);
                }
                JS_FreeValue(ctx, ce_proto);
            }
            JS_FreeValue(ctx, ce_ctor);
        }
        JS_FreeValue(ctx, def);
    }

    if (deep) {
        let kid = JS_GetPropertyStr(ctx, node, "firstElementChild");
        while (ibIsObj(kid)) {
            ibUpgradeCustomTree(ctx, kid, true, get_def, up_ce);
            const next = JS_GetPropertyStr(ctx, kid, "nextElementSibling");
            JS_FreeValue(ctx, kid);
            kid = next;
        }
        JS_FreeValue(ctx, kid);
    }
}

@c fn qjs_ib_el_clone_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_clone = unsafe { func_data[0] };
    const deep = if (argc >= 1) jsToBool(ctx, unsafe { argv[0] }) else false;

    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);

    let ns_val = JS_GetPropertyStr(ctx, this_val, "_namespaceURI");
    if (jsIsUndefined(ns_val)) {
        JS_FreeValue(ctx, ns_val);
        ns_val = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
    }
    defer JS_FreeValue(ctx, ns_val);

    let is_non_html_ns = false;
    let is_xml_or_null_ns = jsIsNull(ns_val);
    if (ibIsStr(ns_val)) {
        const alloc = std.heap.c_allocator;
        if (ns_str := ibToOwnedSlice(ctx, alloc, ns_val) catch null) {
            if (ns_str.len > 0 && !std.mem.eql(u8, ns_str, IB_HTML_NS)) {
                is_non_html_ns = true;
            }
            unsafe { alloc.free(ns_str); }
        }
    }
    if (!is_xml_or_null_ns) {
        const xo = JS_GetPropertyStr(ctx, this_val, "_xmlOwned");
        is_xml_or_null_ns = jsToBool(ctx, xo);
        JS_FreeValue(ctx, xo);
    }

    let has_prefix = false;
    const pfx_val = JS_GetPropertyStr(ctx, this_val, "_prefix");
    if (ibIsStr(pfx_val)) {
        if (pfx_str := ibToOwnedSlice(ctx, std.heap.c_allocator, pfx_val) catch null) {
            if (pfx_str.len > 0) has_prefix = true;
            unsafe { std.heap.c_allocator.free(pfx_str); }
        }
    }
    JS_FreeValue(ctx, pfx_val);

    let has_js_children = false;
    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    if (JS_IsArray(kids)) {
        const klen = ibGetArrayLen(ctx, kids);
        let i: i32 = 0;
        while (i < klen) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, i));
            const knt = ibGetNodeType(ctx, k);
            JS_FreeValue(ctx, k);
            if (knt == 8 || knt == 4 || knt == 7) {
                has_js_children = true;
                break;
            }
        }
    }
    JS_FreeValue(ctx, kids);

    const up_fn = JS_GetPropertyStr(ctx, gt, "upgradeElement");
    defer JS_FreeValue(ctx, up_fn);

    if (is_non_html_ns || is_xml_or_null_ns || has_js_children || has_prefix) {
        const node_ctor = JS_GetPropertyStr(ctx, gt, "Node");
        defer JS_FreeValue(ctx, node_ctor);
        if (ibIsObj(node_ctor) || JS_IsFunction(ctx, node_ctor)) {
            const node_proto = JS_GetPropertyStr(ctx, node_ctor, "prototype");
            defer JS_FreeValue(ctx, node_proto);
            const node_cn = JS_GetPropertyStr(ctx, node_proto, "cloneNode");
            defer JS_FreeValue(ctx, node_cn);
            if (JS_IsFunction(ctx, node_cn)) {
                let c_args: [1]JSValue = [jsBool(deep)];
                const cloned = JS_Call(ctx, node_cn, this_val, 1, &c_args);
                if (jsIsException(cloned) || !jsToBool(ctx, cloned)) return cloned;
                let up = cloned;
                if (JS_IsFunction(ctx, up_fn)) {
                    let u_args: [1]JSValue = [cloned];
                    const ur = JS_Call(ctx, up_fn, jsUndefined(), 1, &u_args);
                    if (jsIsException(ur)) {
                        JS_FreeValue(ctx, cloned);
                        return ur;
                    }
                    JS_FreeValue(ctx, cloned);
                    up = ur;
                }
                const res = ibCopyCloneFormState(ctx, this_val, up, deep);
                JS_FreeValue(ctx, up);
                return res;
            }
        }
    }

    let c_args: [1]JSValue = [jsBool(deep)];
    const cloned = JS_Call(ctx, orig_clone, this_val, 1, &c_args);
    if (jsIsException(cloned) || !jsToBool(ctx, cloned)) return cloned;

    let upgraded = cloned;
    if (JS_IsFunction(ctx, up_fn)) {
        let u_args: [1]JSValue = [cloned];
        const ur = JS_Call(ctx, up_fn, jsUndefined(), 1, &u_args);
        if (jsIsException(ur)) {
            JS_FreeValue(ctx, cloned);
            return ur;
        }
        JS_FreeValue(ctx, cloned);
        upgraded = ur;
    }

    // Propagate scoped/null customElementRegistry before upgrading cloned custom elements.
    ibCopyCloneCustomElementRegistry(ctx, this_val, upgraded, deep);

    if (ibIsObj(this_val) && ibIsObj(upgraded)) {
        let src_is_v = JS_GetPropertyStr(ctx, this_val, "_isValue");
        if (jsIsException(src_is_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            src_is_v = jsNull();
        }
        if (!ibIsNonEmptyJsStr(ctx, src_is_v)) {
            const alloc = std.heap.c_allocator;
            if (ln := ibGetLowerTag(ctx, alloc, this_val) catch null) {
                const fb_is = ibGetIsAttrFallback(ctx, this_val, ln);
                unsafe { alloc.free(ln); }
                if (ibIsStr(fb_is)) {
                    JS_FreeValue(ctx, src_is_v);
                    src_is_v = fb_is;
                } else {
                    JS_FreeValue(ctx, fb_is);
                }
            }
        }
        if (ibIsNonEmptyJsStr(ctx, src_is_v)) {
            if (unsafe { JS_DefinePropertyValueStr(ctx, upgraded, "_isValue", JS_DupValue(ctx, src_is_v), IB_PROP_C_W) } < 0) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        JS_FreeValue(ctx, src_is_v);
    }

    const get_def = JS_GetPropertyStr(ctx, gt, "__capsurf_getCustomElementDefinition");
    const up_ce = JS_GetPropertyStr(ctx, gt, "upgradeCustomElement");
    if (JS_IsFunction(ctx, get_def) && JS_IsFunction(ctx, up_ce)) {
        ibUpgradeCustomTree(ctx, upgraded, deep, get_def, up_ce);
    }
    JS_FreeValue(ctx, get_def);
    JS_FreeValue(ctx, up_ce);

    const res = ibCopyCloneFormState(ctx, this_val, upgraded, deep);
    JS_FreeValue(ctx, upgraded);
    return res;
}

fn ibIsVoidOuterTag(tag: []const u8): bool {
    const void_tags: [18][]const u8 = [
        "area", "base", "basefont", "bgsound", "br", "col", "embed", "frame",
        "hr", "img", "input", "keygen", "link", "meta", "param", "source", "track", "wbr",
    ];
    let i: usize = 0;
    while (i < void_tags.len) : (i += 1) {
        if (std.mem.eql(u8, tag, void_tags[i])) return true;
    }
    return false;
}

fn ibIndexOfSubstr(hay: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (hay.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.mem.eql(u8, hay[i .. i + needle.len], needle)) return i;
    }
    return null;
}

fn ibLastIndexOfSubstr(hay: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return hay.len;
    if (hay.len < needle.len) return null;
    let i: usize = hay.len - needle.len;
    while (true) {
        if (std.mem.eql(u8, hay[i .. i + needle.len], needle)) return i;
        if (i == 0) break;
        i -= 1;
    }
    return null;
}

fn ibHasIsContentAttr(ctx: *JSContext, el: JSValue): bool {
    const has_fn = JS_GetPropertyStr(ctx, el, "hasAttribute");
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    const is_k = jsNewString(ctx, "is");
    defer JS_FreeValue(ctx, is_k);
    let args: [1]JSValue = [is_k];
    const res = JS_Call(ctx, has_fn, el, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    const b = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return b;
}

fn ibFindOpenTagNameEnd(raw: []const u8): usize? {
    if (raw.len < 3 || raw[0] != '<') return null;
    let i: usize = 1;
    while (i < raw.len) : (i += 1) {
        const ch = raw[i];
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '>' || ch == '/') {
            return i;
        }
    }
    return null;
}

fn ibAppendEscapedAttr(alloc: std.mem.Allocator, out: *OwnedBytes, val: []const u8)! {
    * = alloc;
    let i: usize = 0;
    while (i < val.len) : (i += 1) {
        const ch = val[i];
        if (ch == '&') {
            out.appendSlice("&amp;")?;
        } else if (ch == '"') {
            out.appendSlice("&quot;")?;
        } else {
            out.appendByte(ch)?;
        }
    }
}

@c fn qjs_ib_el_outer_html_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!ibIsObj(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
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
    const orig_get = unsafe { func_data[0] };
    const raw_val = JS_Call(ctx, orig_get, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
    if (jsIsException(raw_val)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        let is_html_fb = true;
        let ns_fb = JS_GetPropertyStr(ctx, this_val, "_namespaceURI");
        if (jsIsUndefined(ns_fb)) {
            JS_FreeValue(ctx, ns_fb);
            ns_fb = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
        }
        if (ibIsStr(ns_fb)) {
            const alloc_fb = std.heap.c_allocator;
            if (ns_s_fb := ibToOwnedSlice(ctx, alloc_fb, ns_fb) catch null) {
                is_html_fb = ns_s_fb.len == 0 || std.mem.eql(u8, ns_s_fb, IB_HTML_NS);
                unsafe { alloc_fb.free(ns_s_fb); }
            }
        }
        JS_FreeValue(ctx, ns_fb);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        let fb = jsUndefined();
        if (is_html_fb) {
            fb = ibCallGlobalFn1(ctx, g, "__capsurf_serializeHtmlNode", this_val);
        } else {
            const ser_fn = ibGetGlobalOrFallback(ctx, g, "__capsurf_serializeXmlNode");
            defer JS_FreeValue(ctx, ser_fn);
            if (JS_IsFunction(ctx, ser_fn)) {
                let args: [3]JSValue = [this_val, jsNull(), jsBool(true)];
                fb = JS_Call(ctx, ser_fn, jsUndefined(), 3, &args);
            }
        }
        if (jsIsException(fb)) return fb;
        if (ibIsStr(fb)) return fb;
        JS_FreeValue(ctx, fb);
        return jsNewString(ctx, "");
    }
    if (!ibIsStr(raw_val)) return raw_val;

    const alloc = std.heap.c_allocator;
    const raw = ibToOwnedSlice(ctx, alloc, raw_val) catch {
        JS_FreeValue(ctx, raw_val);
        return jsException();
    };
    defer unsafe { alloc.free(raw); }

    let ns_val = JS_GetPropertyStr(ctx, this_val, "_namespaceURI");
    if (jsIsUndefined(ns_val)) {
        JS_FreeValue(ctx, ns_val);
        ns_val = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
    }
    defer JS_FreeValue(ctx, ns_val);

    let is_svg = false;
    let is_html = true;
    if (ibIsStr(ns_val)) {
        if (ns_s := ibToOwnedSlice(ctx, alloc, ns_val) catch null) {
            is_svg = std.mem.eql(u8, ns_s, IB_SVG_NS);
            is_html = ns_s.len == 0 || std.mem.eql(u8, ns_s, IB_HTML_NS);
            unsafe { alloc.free(ns_s); }
        }
    }

    const tag = ibGetLowerTag(ctx, alloc, this_val) catch return raw_val;
    defer unsafe { alloc.free(tag); }

    if (is_svg) {
        const attrs = JS_GetPropertyStr(ctx, this_val, "_attrs");
        const has_attrs = jsToBool(ctx, attrs);
        JS_FreeValue(ctx, attrs);
        if (!has_attrs) {
            const sync_fn = JS_GetPropertyStr(ctx, this_val, "_syncAttrs");
            if (JS_IsFunction(ctx, sync_fn)) {
                const sr = JS_Call(ctx, sync_fn, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
                JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, sync_fn);
        }
        const attr_list = JS_GetPropertyStr(ctx, this_val, "_attrList");
        defer JS_FreeValue(ctx, attr_list);
        const alen = ibGetArrayLen(ctx, attr_list);
        if (alen > 0) {
            if (gt := ibIndexOfByte(raw, '>')) {
                const close_idx = ibLastIndexOfSubstr(raw, "</");
                let tn_val = JS_GetPropertyStr(ctx, this_val, "localName");
                if (!jsToBool(ctx, tn_val)) {
                    JS_FreeValue(ctx, tn_val);
                    tn_val = JS_GetPropertyStr(ctx, this_val, "tagName");
                }
                const tn_slice = if (jsToBool(ctx, tn_val)) (ibToOwnedSlice(ctx, alloc, tn_val) catch null) else null;
                JS_FreeValue(ctx, tn_val);
                const tname = tn_slice orelse tag;
                defer if (tn_slice != null) unsafe { alloc.free(tn_slice.?); }

                let out = OwnedBytes.init(alloc);
                out.appendByte('<') catch return raw_val;
                out.appendSlice(tname) catch return raw_val;
                let ai: i32 = 0;
                while (ai < alen) : (ai += 1) {
                    const a = JS_GetPropertyUint32(ctx, attr_list, @as(u32, ai));
                    if (ibIsObj(a)) {
                        const an = JS_GetPropertyStr(ctx, a, "name");
                        if (jsToBool(ctx, an)) {
                            if (an_s := ibToOwnedSlice(ctx, alloc, an) catch null) {
                                const av = JS_GetPropertyStr(ctx, a, "value");
                                const av_s = if (jsIsNull(av) || jsIsUndefined(av)) null else (ibToOwnedSlice(ctx, alloc, av) catch null);
                                out.appendByte(' ') catch {};
                                out.appendSlice(an_s) catch {};
                                out.appendSlice("=\"") catch {};
                                if (av_s != null) {
                                    ibAppendEscapedAttr(alloc, &out, av_s.?) catch {};
                                    unsafe { alloc.free(av_s.?); }
                                }
                                out.appendByte('"') catch {};
                                JS_FreeValue(ctx, av);
                                unsafe { alloc.free(an_s); }
                            }
                        }
                        JS_FreeValue(ctx, an);
                    }
                    JS_FreeValue(ctx, a);
                }
                out.appendByte('>') catch return raw_val;
                if (cidx := close_idx) {
                    if (cidx > gt) {
                        const kids = JS_GetPropertyStr(ctx, this_val, "_children");
                        const has_kids = ibGetArrayLen(ctx, kids) > 0;
                        JS_FreeValue(ctx, kids);
                        if (has_kids) {
                            const ih = JS_GetPropertyStr(ctx, this_val, "innerHTML");
                            if (jsToBool(ctx, ih)) {
                                if (ih_s := ibToOwnedSlice(ctx, alloc, ih) catch null) {
                                    out.appendSlice(ih_s) catch {};
                                    unsafe { alloc.free(ih_s); }
                                }
                            }
                            JS_FreeValue(ctx, ih);
                        } else {
                            out.appendSlice(raw[gt + 1 .. cidx]) catch {};
                        }
                        out.appendSlice("</") catch {};
                        out.appendSlice(tname) catch {};
                        out.appendByte('>') catch {};
                        JS_FreeValue(ctx, raw_val);
                        return jsNewString(ctx, out.asSlice());
                    }
                }
                out.appendSlice(raw[gt + 1 .. raw.len]) catch return raw_val;
                JS_FreeValue(ctx, raw_val);
                return jsNewString(ctx, out.asSlice());
            }
        }
    }

    let is_attr_buf = OwnedBytes.init(alloc);
    if (is_html) {
        const is_v = JS_GetPropertyStr(ctx, this_val, "_isValue");
        if (jsIsException(is_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            defer JS_FreeValue(ctx, is_v);
            if (!jsIsUndefined(is_v) && !jsIsNull(is_v) && !ibHasIsContentAttr(ctx, this_val)) {
                let is_len: usize = 0;
                const is_ptr = JS_ToCStringLen2(ctx, &is_len, is_v, 0);
                if (is_ptr != null) {
                    defer JS_FreeCString(ctx, is_ptr);
                    if (is_len > 0) {
                        const is_s = unsafe { is_ptr.?[0..is_len] };
                        is_attr_buf.appendSlice(" is=\"") catch {};
                        ibAppendEscapedAttr(alloc, &is_attr_buf, is_s) catch {};
                        is_attr_buf.appendByte('"') catch {};
                    }
                }
            }
        }
    }
    const is_inject = is_attr_buf.asSlice();

    if (is_html && ibIsVoidOuterTag(tag)) {
        const suffix_len = 2 + tag.len + 1;
        let base = raw;
        if (raw.len >= suffix_len) {
            const tail = raw[raw.len - suffix_len .. raw.len];
            if (tail[0] == '<' && tail[1] == '/' && tail[tail.len - 1] == '>' &&
                ibAsciiEqlIgnoreCase(tail[2 .. 2 + tag.len], tag)) {
                base = raw[0 .. raw.len - suffix_len];
            }
        }
        if (is_inject.len > 0) {
            if (name_end := ibFindOpenTagNameEnd(base)) {
                let out = OwnedBytes.init(alloc);
                out.appendSlice(base[0..name_end]) catch return raw_val;
                out.appendSlice(is_inject) catch return raw_val;
                out.appendSlice(base[name_end..base.len]) catch return raw_val;
                JS_FreeValue(ctx, raw_val);
                return jsNewString(ctx, out.asSlice());
            }
        }
        if (base.len != raw.len) {
            const trimmed = jsNewString(ctx, base);
            JS_FreeValue(ctx, raw_val);
            return trimmed;
        }
        return raw_val;
    }

    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    const has_kids = ibGetArrayLen(ctx, kids) > 0;
    JS_FreeValue(ctx, kids);

    if (has_kids || (is_html && std.mem.eql(u8, tag, "template"))) {
        if (gt := ibIndexOfByte(raw, '>')) {
            if (cidx := ibLastIndexOfSubstr(raw, "</")) {
                if (cidx > gt) {
                    const ih = JS_GetPropertyStr(ctx, this_val, "innerHTML");
                    defer JS_FreeValue(ctx, ih);
                    let out = OwnedBytes.init(alloc);
                    if (is_inject.len > 0) {
                        if (name_end := ibFindOpenTagNameEnd(raw[0 .. gt + 1])) {
                            out.appendSlice(raw[0..name_end]) catch return raw_val;
                            out.appendSlice(is_inject) catch return raw_val;
                            out.appendSlice(raw[name_end .. gt + 1]) catch return raw_val;
                        } else {
                            out.appendSlice(raw[0 .. gt + 1]) catch return raw_val;
                        }
                    } else {
                        out.appendSlice(raw[0 .. gt + 1]) catch return raw_val;
                    }
                    if (jsToBool(ctx, ih)) {
                        if (ih_s := ibToOwnedSlice(ctx, alloc, ih) catch null) {
                            out.appendSlice(ih_s) catch {};
                            unsafe { alloc.free(ih_s); }
                        }
                    }
                    out.appendSlice(raw[cidx .. raw.len]) catch return raw_val;
                    JS_FreeValue(ctx, raw_val);
                    return jsNewString(ctx, out.asSlice());
                }
            }
        }
    }

    if (is_inject.len > 0) {
        if (name_end := ibFindOpenTagNameEnd(raw)) {
            let out = OwnedBytes.init(alloc);
            out.appendSlice(raw[0..name_end]) catch return raw_val;
            out.appendSlice(is_inject) catch return raw_val;
            out.appendSlice(raw[name_end..raw.len]) catch return raw_val;
            JS_FreeValue(ctx, raw_val);
            return jsNewString(ctx, out.asSlice());
        }
    }

    return raw_val;
}

@c fn qjs_ib_el_outer_html_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ibIsObj(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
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
    const raw_val = ibGetArg(argc, argv, 0);
    // [LegacyNullToEmptyString] for Element.prototype.outerHTML
    const norm_raw = if (jsIsNull(raw_val)) jsNewString(ctx, "") else JS_DupValue(ctx, raw_val);
    const val = ttRequireHtml(ctx, norm_raw, "Element outerHTML");
    JS_FreeValue(ctx, norm_raw);
    if (jsIsException(val)) return jsException();
    defer JS_FreeValue(ctx, val);
    const parent = JS_GetPropertyStr(ctx, this_val, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!jsToBool(ctx, parent)) return jsUndefined();
    if (ibGetNodeType(ctx, parent) == 9) {
        return webidlThrowDOMException(ctx, "This element has no parent node.", "NoModificationAllowedError");
    }

    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    let doc = JS_GetPropertyStr(ctx, this_val, "ownerDocument");
    if (!jsToBool(ctx, doc)) {
        JS_FreeValue(ctx, doc);
        doc = JS_GetPropertyStr(ctx, gt, "document");
    }
    defer JS_FreeValue(ctx, doc);
    if (!ibIsObj(doc)) return jsUndefined();

    const alloc = std.heap.c_allocator;
    let ctx_tag_str: []const u8 = "div";
    let owned_ptag: []u8 = ib_empty_u8[0..0];
    if (ibGetNodeType(ctx, parent) == 1) {
        if (pt := ibGetLowerTag(ctx, alloc, parent) catch null) {
            if (pt.len > 0 && !std.mem.eql(u8, pt, "html") && !std.mem.eql(u8, pt, "head")) {
                owned_ptag = pt;
                ctx_tag_str = pt;
            } else {
                unsafe { alloc.free(pt); }
            }
        }
    }
    defer if (owned_ptag.len > 0) unsafe { alloc.free(owned_ptag); }

    const ctx_tag_val = jsNewString(ctx, ctx_tag_str);
    defer JS_FreeValue(ctx, ctx_tag_val);

    let temp = jsNull();
    const native_create = JS_GetPropertyStr(ctx, gt, "__capsurf_native_createElement");
    if (JS_IsFunction(ctx, native_create)) {
        let c_args: [1]JSValue = [ctx_tag_val];
        temp = JS_Call(ctx, native_create, doc, 1, &c_args);
    } else {
        const ce = JS_GetPropertyStr(ctx, doc, "createElement");
        if (JS_IsFunction(ctx, ce)) {
            let c_args: [1]JSValue = [ctx_tag_val];
            temp = JS_Call(ctx, ce, doc, 1, &c_args);
        }
        JS_FreeValue(ctx, ce);
    }
    JS_FreeValue(ctx, native_create);
    defer JS_FreeValue(ctx, temp);
    if (jsIsException(temp)) return temp;
    if (!ibIsObj(temp)) return jsUndefined();

    let html_val = jsNull();
    if (jsIsNull(val)) {
        html_val = jsNewString(ctx, "");
    } else {
        const s = ibToOwnedSlice(ctx, alloc, val) catch return jsException();
        html_val = jsNewString(ctx, s);
        unsafe { alloc.free(s); }
    }
    defer JS_FreeValue(ctx, html_val);
    const raw_set = JS_GetPropertyStr(ctx, gt, "__capsurf_raw_setInnerHTML");
    defer JS_FreeValue(ctx, raw_set);
    if (JS_IsFunction(ctx, raw_set)) {
        let rargs: [1]JSValue = [html_val];
        const raw_res = JS_Call(ctx, raw_set, temp, 1, &rargs);
        if (jsIsException(raw_res)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, raw_res);
        }
    } else {
        if (unsafe { JS_SetPropertyStr(ctx, temp, "innerHTML", JS_DupValue(ctx, html_val)) } < 0) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
    }

    const cdf = JS_GetPropertyStr(ctx, doc, "createDocumentFragment");
    let dummy_cdf: [1]JSValue = [jsUndefined()];
    const frag = if (JS_IsFunction(ctx, cdf)) JS_Call(ctx, cdf, doc, 0, &dummy_cdf) else jsUndefined();
    JS_FreeValue(ctx, cdf);
    defer JS_FreeValue(ctx, frag);

    const temp_rem = JS_GetPropertyStr(ctx, temp, "removeChild");
    const frag_app = if (ibIsObj(frag)) JS_GetPropertyStr(ctx, frag, "appendChild") else jsUndefined();
    const par_rep = JS_GetPropertyStr(ctx, parent, "replaceChild");
    defer JS_FreeValue(ctx, temp_rem);
    defer JS_FreeValue(ctx, frag_app);
    defer JS_FreeValue(ctx, par_rep);

    if (ibIsObj(frag) && JS_IsFunction(ctx, frag_app) && JS_IsFunction(ctx, par_rep)) {
        while (true) {
            const ch = JS_GetPropertyStr(ctx, temp, "firstChild");
            if (!ibIsObj(ch)) {
                JS_FreeValue(ctx, ch);
                break;
            }
            if (JS_IsFunction(ctx, temp_rem)) {
                let r_args: [1]JSValue = [ch];
                const rr = JS_Call(ctx, temp_rem, temp, 1, &r_args);
                if (jsIsException(rr)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                } else {
                    JS_FreeValue(ctx, rr);
                }
            }
            let a_args: [1]JSValue = [ch];
            const ar = JS_Call(ctx, frag_app, frag, 1, &a_args);
            if (jsIsException(ar)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, ar);
            }
            JS_FreeValue(ctx, ch);
        }
        let rep_args: [2]JSValue = [frag, this_val];
        const repr = JS_Call(ctx, par_rep, parent, 2, &rep_args);
        if (jsIsException(repr)) return repr;
        JS_FreeValue(ctx, repr);
        return jsUndefined();
    }

    const par_ins = JS_GetPropertyStr(ctx, parent, "insertBefore");
    const par_rem = JS_GetPropertyStr(ctx, parent, "removeChild");
    defer JS_FreeValue(ctx, par_ins);
    defer JS_FreeValue(ctx, par_rem);

    while (true) {
        const ch = JS_GetPropertyStr(ctx, temp, "firstChild");
        if (!ibIsObj(ch)) {
            JS_FreeValue(ctx, ch);
            break;
        }
        if (JS_IsFunction(ctx, temp_rem)) {
            let r_args: [1]JSValue = [ch];
            const rr = JS_Call(ctx, temp_rem, temp, 1, &r_args);
            if (jsIsException(rr)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, rr);
            }
        }
        if (JS_IsFunction(ctx, par_ins)) {
            let i_args: [2]JSValue = [ch, this_val];
            const ir = JS_Call(ctx, par_ins, parent, 2, &i_args);
            JS_FreeValue(ctx, ir);
        }
        JS_FreeValue(ctx, ch);
    }
    if (JS_IsFunction(ctx, par_rem)) {
        let pr_args: [1]JSValue = [this_val];
        const pr = JS_Call(ctx, par_rem, parent, 1, &pr_args);
        JS_FreeValue(ctx, pr);
    }
    return jsUndefined();
}

@c fn qjs_ib_el_animate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const fn_val = JS_GetPropertyStr(ctx, gt, "__capsurf_animateElement");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [3]JSValue = [this_val, ibGetArg(argc, argv, 0), ibGetArg(argc, argv, 1)];
    return JS_Call(ctx, fn_val, jsUndefined(), 3, &args);
}

@c fn qjs_ib_el_get_animations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const fn_val = JS_GetPropertyStr(ctx, gt, "__capsurf_animationsFor");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return JS_NewArray(ctx);
    let args: [1]JSValue = [this_val];
    return JS_Call(ctx, fn_val, jsUndefined(), 1, &args);
}

@c fn qjs_ib_el_get_context(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getContext' on 'HTMLCanvasElement': 1 argument required, but only 0 present.");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const up_fn = JS_GetPropertyStr(ctx, gt, "upgradeElement");
    if (JS_IsFunction(ctx, up_fn)) {
        let u_args: [1]JSValue = [this_val];
        const ur = JS_Call(ctx, up_fn, jsUndefined(), 1, &u_args);
        JS_FreeValue(ctx, ur);
    }
    JS_FreeValue(ctx, up_fn);

    const alloc = std.heap.c_allocator;
    const raw = ibToOwnedSlice(ctx, alloc, ibGetArg(argc, argv, 0)) catch return jsException();
    defer unsafe { alloc.free(raw); }
    const t = ibAsciiLowerAlloc(alloc, raw) catch return jsException();
    defer unsafe { alloc.free(t); }

    const attrs = ibGetArg(argc, argv, 1);

    if (std.mem.eql(u8, t, "webgl") || std.mem.eql(u8, t, "experimental-webgl")) {
        const cur2d = JS_GetPropertyStr(ctx, this_val, "_ctx2d");
        const has2d = jsToBool(ctx, cur2d);
        JS_FreeValue(ctx, cur2d);
        if (has2d) return jsNull();
        const cur_wgl2 = JS_GetPropertyStr(ctx, this_val, "_ctxWebGL2");
        const has_wgl2 = jsToBool(ctx, cur_wgl2);
        JS_FreeValue(ctx, cur_wgl2);
        if (has_wgl2) return jsNull();

        const cur_wgl = JS_GetPropertyStr(ctx, this_val, "_ctxWebGL");
        if (jsToBool(ctx, cur_wgl)) return cur_wgl;
        JS_FreeValue(ctx, cur_wgl);

        const cr_gl = JS_GetPropertyStr(ctx, gt, "__capsurf_createWebGLRenderingContext");
        defer JS_FreeValue(ctx, cr_gl);
        if (JS_IsFunction(ctx, cr_gl)) {
            let g_args: [3]JSValue = [this_val, jsBool(false), attrs];
            const gl = JS_Call(ctx, cr_gl, jsUndefined(), 3, &g_args);
            if (!jsIsException(gl) && jsToBool(ctx, gl)) {
                unsafe { * = JS_SetPropertyStr(ctx, this_val, "_ctxWebGL", JS_DupValue(ctx, gl)); }
            }
            return gl;
        }
        return jsNull();
    }
    if (std.mem.eql(u8, t, "webgl2")) {
        const cur2d = JS_GetPropertyStr(ctx, this_val, "_ctx2d");
        const has2d = jsToBool(ctx, cur2d);
        JS_FreeValue(ctx, cur2d);
        if (has2d) return jsNull();
        const cur_wgl1 = JS_GetPropertyStr(ctx, this_val, "_ctxWebGL");
        const has_wgl1 = jsToBool(ctx, cur_wgl1);
        JS_FreeValue(ctx, cur_wgl1);
        if (has_wgl1) return jsNull();

        const cur_wgl2 = JS_GetPropertyStr(ctx, this_val, "_ctxWebGL2");
        if (jsToBool(ctx, cur_wgl2)) return cur_wgl2;
        JS_FreeValue(ctx, cur_wgl2);

        const cr_gl2 = JS_GetPropertyStr(ctx, gt, "__capsurf_createWebGLRenderingContext");
        defer JS_FreeValue(ctx, cr_gl2);
        if (JS_IsFunction(ctx, cr_gl2)) {
            let g2_args: [3]JSValue = [this_val, jsBool(true), attrs];
            const gl2 = JS_Call(ctx, cr_gl2, jsUndefined(), 3, &g2_args);
            if (!jsIsException(gl2) && jsToBool(ctx, gl2)) {
                unsafe { * = JS_SetPropertyStr(ctx, this_val, "_ctxWebGL2", JS_DupValue(ctx, gl2)); }
            }
            return gl2;
        }
        return jsNull();
    }
    if (std.mem.eql(u8, t, "2d")) {
        const cur_wgl1 = JS_GetPropertyStr(ctx, this_val, "_ctxWebGL");
        const has_wgl1 = jsToBool(ctx, cur_wgl1);
        JS_FreeValue(ctx, cur_wgl1);
        if (has_wgl1) return jsNull();
        const cur_wgl2 = JS_GetPropertyStr(ctx, this_val, "_ctxWebGL2");
        const has_wgl2 = jsToBool(ctx, cur_wgl2);
        JS_FreeValue(ctx, cur_wgl2);
        if (has_wgl2) return jsNull();

        const cur = JS_GetPropertyStr(ctx, this_val, "_ctx2d");
        if (jsToBool(ctx, cur)) return cur;
        JS_FreeValue(ctx, cur);
        const cr = JS_GetPropertyStr(ctx, gt, "__capsurf_createCanvasRenderingContext2D");
        defer JS_FreeValue(ctx, cr);
        if (JS_IsFunction(ctx, cr)) {
            let c_args: [1]JSValue = [this_val];
            const ctx2d = JS_Call(ctx, cr, jsUndefined(), 1, &c_args);
            if (!jsIsException(ctx2d)) {
                unsafe { * = JS_SetPropertyStr(ctx, this_val, "_ctx2d", JS_DupValue(ctx, ctx2d)); }
            }
            return ctx2d;
        }
    }
    return jsNull();
}

fn ibStartsWithIgnoreCaseAt(s: []const u8, pos: usize, pat: []const u8): bool {
    if (pos + pat.len > s.len) return false;
    return ibAsciiEqlIgnoreCase(s[pos .. pos + pat.len], pat);
}

fn ibHasComplexPseudoOrNonAscii(sel: []const u8): bool {
    // Matches JS: /:(?:dir|focus|state|valid|invalid|defined)|::slotted|&|\\|\0|[^\x00-\x7f]/i
    let i: usize = 0;
    while (i < sel.len) : (i += 1) {
        const ch = sel[i];
        if (ch == 0 || ch >= 0x80 || ch == '&' || ch == '\\') return true;
        if (ch == ':') {
            if (ibStartsWithIgnoreCaseAt(sel, i + 1, "dir")) return true;
            if (ibStartsWithIgnoreCaseAt(sel, i + 1, "focus")) return true;
            if (ibStartsWithIgnoreCaseAt(sel, i + 1, "state")) return true;
            if (ibStartsWithIgnoreCaseAt(sel, i + 1, "valid")) return true;
            if (ibStartsWithIgnoreCaseAt(sel, i + 1, "invalid")) return true;
            if (ibStartsWithIgnoreCaseAt(sel, i + 1, "defined")) return true;
            if (ibStartsWithIgnoreCaseAt(sel, i + 1, ":slotted")) return true;
        }
    }
    return false;
}

@c fn qjs_ib_el_qs_matcher(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = magic;
    const el = ibGetArg(argc, argv, 0);
    const sel = unsafe { func_data[0] };
    const self_el = unsafe { func_data[1] };
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const fn_val = JS_GetPropertyStr(ctx, gt, "matchesElementSelector");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsBool(false);
    let args: [4]JSValue = [el, sel, self_el, jsBool(true)];
    return JS_Call(ctx, fn_val, jsUndefined(), 4, &args);
}

@c fn qjs_ib_el_query_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    const is_all = magic != 0;
    if (argc == 0) return webidlThrowTypeError(ctx, if (is_all) "querySelectorAll: 1 argument required" else "querySelector: 1 argument required");
    const sel = JS_ToString(ctx, unsafe { argv[0] });
    if (jsIsException(sel)) return sel;
    defer JS_FreeValue(ctx, sel);
    const orig_qs = unsafe { func_data[0] };

    if (ibIsStr(sel) && JS_IsFunction(ctx, orig_qs)) {
        const sr1 = JS_GetPropertyStr(ctx, this_val, "_shadowRoot");
        const sr2 = JS_GetPropertyStr(ctx, this_val, "shadowRoot");
        const has_sr = jsToBool(ctx, sr1) || jsToBool(ctx, sr2);
        JS_FreeValue(ctx, sr1);
        JS_FreeValue(ctx, sr2);
        if (!has_sr) {
            const alloc = std.heap.c_allocator;
            if (sel_s := ibToOwnedSlice(ctx, alloc, sel) catch null) {
                const complex = ibHasComplexPseudoOrNonAscii(sel_s);
                unsafe { alloc.free(sel_s); }
                if (!complex) {
                    let o_args: [1]JSValue = [sel];
                    return JS_Call(ctx, orig_qs, this_val, 1, &o_args);
                }
            }
        }
    }

    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const fis = JS_GetPropertyStr(ctx, gt, "findInScope");
    const mes = JS_GetPropertyStr(ctx, gt, "matchesElementSelector");
    defer JS_FreeValue(ctx, fis);
    defer JS_FreeValue(ctx, mes);
    if (JS_IsFunction(ctx, fis) && JS_IsFunction(ctx, mes)) {
        let cb_data: [2]JSValue = [sel, this_val];
        const pred = JS_NewCFunctionData2(ctx, qjs_ib_el_qs_matcher, "pred", 1, 0, 2, &cb_data);
        defer JS_FreeValue(ctx, pred);
        let f_args: [4]JSValue = [this_val, sel, pred, jsBool(!is_all)];
        const res = JS_Call(ctx, fis, jsUndefined(), 4, &f_args);
        if (jsIsException(res)) return res;
        if (is_all && !jsToBool(ctx, res)) {
            JS_FreeValue(ctx, res);
            return JS_NewArray(ctx);
        }
        return res;
    }
    return if (is_all) JS_NewArray(ctx) else jsNull();
}

fn ibRequireDocOrElBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!ibIsObj(this_val)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (ibHasOwnProp(ctx, g, this_val, "constructor")) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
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
    return nt_i == 1 || nt_i == 9;
}

@c fn qjs_ib_get_elements_by_tag_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ibRequireDocOrElBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) return webidlThrowTypeError(ctx, "getElementsByTagName: 1 argument required");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    return ibCallGlobalFn2(ctx, gt, "__capsurf_makeTagCollection", this_val, unsafe { argv[0] });
}

@c fn qjs_ib_get_elements_by_tag_name_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ibRequireDocOrElBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return webidlThrowTypeError(ctx, "getElementsByTagNameNS: 2 arguments required");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const fn_val = JS_GetPropertyStr(ctx, gt, "__capsurf_makeTagNSCollection");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [3]JSValue = [this_val, unsafe { argv[0] }, unsafe { argv[1] }];
    return JS_Call(ctx, fn_val, jsUndefined(), 3, &args);
}

@c fn qjs_ib_get_elements_by_class_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ibRequireDocOrElBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) return webidlThrowTypeError(ctx, "getElementsByClassName: 1 argument required");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    return ibCallGlobalFn2(ctx, gt, "__capsurf_makeClassCollection", this_val, unsafe { argv[0] });
}

fn ibGetCanvasDim(ctx: *JSContext, el: JSValue, prop: [*:0]const u8, fallback: f64): f64 {
    let v = JS_GetPropertyStr(ctx, el, prop);
    if (jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
        if (JS_IsFunction(ctx, ga)) {
            const pstr = jsNewString(ctx, if (unsafe { prop[0] } == 'w') "width" else "height");
            let g_args: [1]JSValue = [pstr];
            v = JS_Call(ctx, ga, el, 1, &g_args);
            JS_FreeValue(ctx, pstr);
        }
        JS_FreeValue(ctx, ga);
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return fallback;
    let res: f64 = fallback;
    if (JS_ToFloat64(ctx, &res, v) != 0) return fallback;
    return res;
}

@c fn qjs_ib_el_to_data_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const w = ibGetCanvasDim(ctx, this_val, "width", 300.0);
    const h = ibGetCanvasDim(ctx, this_val, "height", 150.0);
    if (w == 0.0 || h == 0.0) return jsNewString(ctx, "data:,");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const ctx2d = JS_GetPropertyStr(ctx, this_val, "_ctx2d");
    defer JS_FreeValue(ctx, ctx2d);
    if (jsToBool(ctx, ctx2d)) {
        const eb = JS_GetPropertyStr(ctx, gt, "ensureBitmap");
        const enc = JS_GetPropertyStr(ctx, gt, "encodePngBase64");
        defer JS_FreeValue(ctx, eb);
        defer JS_FreeValue(ctx, enc);
        if (JS_IsFunction(ctx, eb) && JS_IsFunction(ctx, enc)) {
            let eb_args: [1]JSValue = [ctx2d];
            const bm = JS_Call(ctx, eb, jsUndefined(), 1, &eb_args);
            defer JS_FreeValue(ctx, bm);
            if (jsIsException(bm)) return JS_DupValue(ctx, bm);
            let enc_args: [3]JSValue = [jsFloat(w), jsFloat(h), bm];
            return JS_Call(ctx, enc, jsUndefined(), 3, &enc_args);
        }
    }
    return JS_GetPropertyStr(ctx, gt, "VALID_PNG_BASE64");
}

@c fn qjs_ib_to_blob_task(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const cb = unsafe { func_data[0] };
    const data_url = unsafe { func_data[1] };
    const is_empty = jsToBool(ctx, unsafe { func_data[2] });
    if (is_empty) {
        let c_args: [1]JSValue = [jsNull()];
        return JS_Call(ctx, cb, jsUndefined(), 1, &c_args);
    }
    const alloc = std.heap.c_allocator;
    const du_slice = ibToOwnedSlice(ctx, alloc, data_url) catch return jsException();
    defer unsafe { alloc.free(du_slice); }
    if (std.mem.eql(u8, du_slice, "data:,")) {
        let c_args: [1]JSValue = [jsNull()];
        return JS_Call(ctx, cb, jsUndefined(), 1, &c_args);
    }
    let b64_slice: []const u8 = "";
    if (comma := ibIndexOfByte(du_slice, ',')) {
        b64_slice = du_slice[comma + 1 .. du_slice.len];
    }
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const atob_fn = JS_GetPropertyStr(ctx, gt, "atob");
    defer JS_FreeValue(ctx, atob_fn);
    let bin_val = jsNewString(ctx, "");
    if (JS_IsFunction(ctx, atob_fn)) {
        const b64_val = jsNewString(ctx, b64_slice);
        let a_args: [1]JSValue = [b64_val];
        JS_FreeValue(ctx, bin_val);
        bin_val = JS_Call(ctx, atob_fn, jsUndefined(), 1, &a_args);
        JS_FreeValue(ctx, b64_val);
        if (jsIsException(bin_val)) return bin_val;
    }
    defer JS_FreeValue(ctx, bin_val);

    const bin_s = ibToOwnedSlice(ctx, alloc, bin_val) catch return jsException();
    defer unsafe { alloc.free(bin_s); }
    const u8_arr = JS_NewUint8ArrayCopy(ctx, bin_s.ptr, bin_s.len);
    defer JS_FreeValue(ctx, u8_arr);

    const blob_ctor = JS_GetPropertyStr(ctx, gt, "Blob");
    defer JS_FreeValue(ctx, blob_ctor);
    const parts = JS_NewArray(ctx);
    unsafe { * = JS_SetPropertyUint32(ctx, parts, 0, JS_DupValue(ctx, u8_arr)); }
    const opts = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, opts, "type", jsNewString(ctx, "image/png")); }
    let b_args: [2]JSValue = [parts, opts];
    const blob = JS_CallConstructor(ctx, blob_ctor, 2, &b_args);
    JS_FreeValue(ctx, parts);
    JS_FreeValue(ctx, opts);
    if (jsIsException(blob)) return blob;
    let c_args: [1]JSValue = [blob];
    const res = JS_Call(ctx, cb, jsUndefined(), 1, &c_args);
    JS_FreeValue(ctx, blob);
    return res;
}

@c fn qjs_ib_el_to_blob(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const cb = ibGetArg(argc, argv, 0);
    if (!JS_IsFunction(ctx, cb)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'toBlob' on 'HTMLCanvasElement': parameter 1 is not of type 'Function'.");
    }
    const w = ibGetCanvasDim(ctx, this_val, "width", 300.0);
    const h = ibGetCanvasDim(ctx, this_val, "height", 150.0);
    const is_empty = w == 0.0 || h == 0.0;
    let data_url = jsNewString(ctx, "data:,");
    if (!is_empty) {
        const tdu = JS_GetPropertyStr(ctx, this_val, "toDataURL");
        if (JS_IsFunction(ctx, tdu)) {
            let t_args: [2]JSValue = [ibGetArg(argc, argv, 1), ibGetArg(argc, argv, 2)];
            JS_FreeValue(ctx, data_url);
            data_url = JS_Call(ctx, tdu, this_val, 2, &t_args);
        }
        JS_FreeValue(ctx, tdu);
        if (jsIsException(data_url)) return data_url;
    }
    defer JS_FreeValue(ctx, data_url);

    let t_data: [3]JSValue = [cb, data_url, jsBool(is_empty)];
    const task = JS_NewCFunctionData2(ctx, qjs_ib_to_blob_task, "toBlobTask", 0, 0, 3, &t_data);
    defer JS_FreeValue(ctx, task);

    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const st = JS_GetPropertyStr(ctx, gt, "setTimeout");
    if (JS_IsFunction(ctx, st)) {
        let s_args: [2]JSValue = [task, jsInt(0)];
        const r = JS_Call(ctx, st, jsUndefined(), 2, &s_args);
        JS_FreeValue(ctx, r);
    } else {
        const prom_ctor = JS_GetPropertyStr(ctx, gt, "Promise");
        const res_fn = JS_GetPropertyStr(ctx, prom_ctor, "resolve");
        if (JS_IsFunction(ctx, res_fn)) {
            const p = JS_Call(ctx, res_fn, prom_ctor, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
            const then_fn = JS_GetPropertyStr(ctx, p, "then");
            if (JS_IsFunction(ctx, then_fn)) {
                let p_args: [1]JSValue = [task];
                const tr = JS_Call(ctx, then_fn, p, 1, &p_args);
                JS_FreeValue(ctx, tr);
            }
            JS_FreeValue(ctx, then_fn);
            JS_FreeValue(ctx, p);
        }
        JS_FreeValue(ctx, res_fn);
        JS_FreeValue(ctx, prom_ctor);
    }
    JS_FreeValue(ctx, st);
    return jsUndefined();
}

fn ibPatchCharDataTarget(ctx: *JSContext, global: JSValue, tp: JSValue, is_native_node_proto: bool, cd_proto: JSValue) {
    if (is_native_node_proto && ibIsObj(cd_proto)) {
        if (!ibHasOwnProp(ctx, global, tp, "data")) {
            const g = JS_NewCFunction2(ctx, qjs_ib_tp_data_get, "get data", 0, JS_CFUNC_generic, 0);
            const s = JS_NewCFunction2(ctx, qjs_ib_tp_data_set, "set data", 1, JS_CFUNC_generic, 0);
            ibDefineGetSet(ctx, tp, "data", g, s, JS_PROP_CONFIGURABLE);
        }
    }
    const orig_nv = ibGetOwnPropDesc(ctx, global, tp, "nodeValue");
    defer JS_FreeValue(ctx, orig_nv);
    const nv_is_obj = ibIsObj(orig_nv);
    let nv_cfg = true;
    if (nv_is_obj) {
        const cfg_v = JS_GetPropertyStr(ctx, orig_nv, "configurable");
        nv_cfg = jsToBool(ctx, cfg_v);
        JS_FreeValue(ctx, cfg_v);
    }
    if (!nv_is_obj || nv_cfg) {
        let orig_nv_get = jsNull();
        let orig_nv_set = jsNull();
        if (nv_is_obj) {
            JS_FreeValue(ctx, orig_nv_get);
            orig_nv_get = JS_GetPropertyStr(ctx, orig_nv, "get");
            JS_FreeValue(ctx, orig_nv_set);
            orig_nv_set = JS_GetPropertyStr(ctx, orig_nv, "set");
        }
        let g_data: [1]JSValue = [orig_nv_get];
        let s_data: [1]JSValue = [orig_nv_set];
        const g = JS_NewCFunctionData2(ctx, qjs_ib_tp_node_value_get, "get nodeValue", 0, 0, 1, &g_data);
        const s = JS_NewCFunctionData2(ctx, qjs_ib_tp_node_value_set, "set nodeValue", 1, 0, 1, &s_data);
        ibDefineGetSet(ctx, tp, "nodeValue", g, s, JS_PROP_CONFIGURABLE);
        JS_FreeValue(ctx, orig_nv_get);
        JS_FreeValue(ctx, orig_nv_set);
    }

    const orig_tc = ibGetOwnPropDesc(ctx, global, tp, "textContent");
    defer JS_FreeValue(ctx, orig_tc);
    if (ibIsObj(orig_tc)) {
        const tc_get = JS_GetPropertyStr(ctx, orig_tc, "get");
        const tc_set = JS_GetPropertyStr(ctx, orig_tc, "set");
        const tc_cfg_v = JS_GetPropertyStr(ctx, orig_tc, "configurable");
        const tc_cfg = jsToBool(ctx, tc_cfg_v);
        JS_FreeValue(ctx, tc_cfg_v);
        if (JS_IsFunction(ctx, tc_get) && JS_IsFunction(ctx, tc_set) && tc_cfg) {
            let g_data: [1]JSValue = [tc_get];
            let s_data: [1]JSValue = [tc_set];
            const g = JS_NewCFunctionData2(ctx, qjs_ib_tp_text_content_get, "get textContent", 0, 0, 1, &g_data);
            const s = JS_NewCFunctionData2(ctx, qjs_ib_tp_text_content_set, "set textContent", 1, 0, 1, &s_data);
            ibDefineGetSet(ctx, tp, "textContent", g, s, JS_PROP_CONFIGURABLE);
        }
        JS_FreeValue(ctx, tc_get);
        JS_FreeValue(ctx, tc_set);
    }
}

fn ibInstallElementExtensions(ctx: *JSContext, global: JSValue) {
    const el_ctor = JS_GetPropertyStr(ctx, global, "Element");
    defer JS_FreeValue(ctx, el_ctor);
    if (!ibIsObj(el_ctor) && !JS_IsFunction(ctx, el_ctor)) return;
    const el_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
    defer JS_FreeValue(ctx, el_proto);
    if (!ibIsObj(el_proto)) return;

    * = ibCallGlobalFn1(ctx, global, "installElementExtensions", el_proto);
    * = ibCallGlobalFn1(ctx, global, "installHtmlElementExtensions", el_proto);

    // tagName patch
    const tag_desc = ibGetOwnPropDesc(ctx, global, el_proto, "tagName");
    if (ibIsObj(tag_desc)) {
        const tg = JS_GetPropertyStr(ctx, tag_desc, "get");
        const tcfg = JS_GetPropertyStr(ctx, tag_desc, "configurable");
        if (JS_IsFunction(ctx, tg) && jsToBool(ctx, tcfg)) {
            let g_data: [1]JSValue = [tg];
            const g = JS_NewCFunctionData2(ctx, qjs_ib_el_tag_name_get, "get tagName", 0, 0, 1, &g_data);
            ibDefineGetSet(ctx, el_proto, "tagName", g, jsUndefined(), JS_PROP_CONFIGURABLE);
        }
        JS_FreeValue(ctx, tg);
        JS_FreeValue(ctx, tcfg);
    }
    JS_FreeValue(ctx, tag_desc);

    // Text wholeText / splitText forwarding
    const text_ctor = JS_GetPropertyStr(ctx, global, "Text");
    if (ibIsObj(text_ctor) || JS_IsFunction(ctx, text_ctor)) {
        const text_proto = JS_GetPropertyStr(ctx, text_ctor, "prototype");
        if (ibIsObj(text_proto)) {
            const wt_desc = ibGetOwnPropDesc(ctx, global, text_proto, "wholeText");
            if (ibIsObj(wt_desc) && !ibHasOwnProp(ctx, global, el_proto, "wholeText")) {
                ibDefinePropDesc(ctx, global, el_proto, "wholeText", wt_desc);
            }
            JS_FreeValue(ctx, wt_desc);
            const ep_st = JS_GetPropertyStr(ctx, el_proto, "splitText");
            const tp_st = JS_GetPropertyStr(ctx, text_proto, "splitText");
            if (!JS_IsFunction(ctx, ep_st) && JS_IsFunction(ctx, tp_st)) {
                unsafe { * = JS_SetPropertyStr(ctx, el_proto, "splitText", JS_DupValue(ctx, tp_st)); }
            }
            JS_FreeValue(ctx, ep_st);
            JS_FreeValue(ctx, tp_st);
        }
        JS_FreeValue(ctx, text_proto);
    }
    JS_FreeValue(ctx, text_ctor);

    // CharacterData forwarding
    const cd_ctor = JS_GetPropertyStr(ctx, global, "CharacterData");
    if (ibIsObj(cd_ctor) || JS_IsFunction(ctx, cd_ctor)) {
        const cd_proto = JS_GetPropertyStr(ctx, cd_ctor, "prototype");
        if (ibIsObj(cd_proto)) {
            if (!ibHasOwnProp(ctx, global, el_proto, "data")) {
                const g = JS_NewCFunction2(ctx, qjs_ib_el_data_get, "get data", 0, JS_CFUNC_generic, 0);
                const s = JS_NewCFunction2(ctx, qjs_ib_el_data_set, "set data", 1, JS_CFUNC_generic, 0);
                ibDefineGetSet(ctx, el_proto, "data", g, s, JS_PROP_CONFIGURABLE);
            }
            if (!ibHasOwnProp(ctx, global, el_proto, "length")) {
                const g = JS_NewCFunction2(ctx, qjs_ib_cd_length_get, "get length", 0, JS_CFUNC_generic, 0);
                ibDefineGetSet(ctx, el_proto, "length", g, jsUndefined(), JS_PROP_CONFIGURABLE);
            }
            const cd_methods: [5][:0]const u8 = [
                "substringData", "appendData", "insertData", "deleteData", "replaceData",
            ];
            let mi: usize = 0;
            while (mi < cd_methods.len) : (mi += 1) {
                const mname = cd_methods[mi].ptr;
                const ep_m = JS_GetPropertyStr(ctx, el_proto, mname);
                const cd_m = JS_GetPropertyStr(ctx, cd_proto, mname);
                if (!JS_IsFunction(ctx, ep_m) && JS_IsFunction(ctx, cd_m)) {
                    unsafe { * = JS_SetPropertyStr(ctx, el_proto, mname, JS_DupValue(ctx, cd_m)); }
                }
                JS_FreeValue(ctx, ep_m);
                JS_FreeValue(ctx, cd_m);
            }

            const native_node_proto = JS_GetPrototype(ctx, el_proto);
            const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
            const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
            ibPatchCharDataTarget(ctx, global, el_proto, false, cd_proto);
            if (ibIsObj(native_node_proto) &&
                !(native_node_proto.tag == obj_proto.tag && native_node_proto.u.uint64 == obj_proto.u.uint64) &&
                !(native_node_proto.tag == el_proto.tag && native_node_proto.u.uint64 == el_proto.u.uint64)) {
                ibPatchCharDataTarget(ctx, global, native_node_proto, true, cd_proto);
            }
            JS_FreeValue(ctx, obj_proto);
            JS_FreeValue(ctx, obj_ctor);
            JS_FreeValue(ctx, native_node_proto);
        }
        JS_FreeValue(ctx, cd_proto);
    }
    JS_FreeValue(ctx, cd_ctor);

    // cloneNode
    const orig_clone = JS_GetPropertyStr(ctx, el_proto, "cloneNode");
    if (JS_IsFunction(ctx, orig_clone)) {
        let c_data: [1]JSValue = [orig_clone];
        const cn_fn = JS_NewCFunctionData2(ctx, qjs_ib_el_clone_node, "cloneNode", 1, 0, 1, &c_data);
        ibMarkNative(ctx, global, cn_fn, "cloneNode");
        unsafe { * = JS_SetPropertyStr(ctx, el_proto, "cloneNode", cn_fn); }
    }
    JS_FreeValue(ctx, orig_clone);

    // outerHTML
    const oh_desc = ibGetOwnPropDesc(ctx, global, el_proto, "outerHTML");
    if (ibIsObj(oh_desc)) {
        const oh_get = JS_GetPropertyStr(ctx, oh_desc, "get");
        const oh_set = JS_GetPropertyStr(ctx, oh_desc, "set");
        if (JS_IsFunction(ctx, oh_get) && !JS_IsFunction(ctx, oh_set)) {
            let g_data: [1]JSValue = [oh_get];
            const g = JS_NewCFunctionData2(ctx, qjs_ib_el_outer_html_get, "get outerHTML", 0, 0, 1, &g_data);
            const s = JS_NewCFunction2(ctx, qjs_ib_el_outer_html_set, "set outerHTML", 1, JS_CFUNC_generic, 0);
            ibDefineGetSet(ctx, el_proto, "outerHTML", g, s, IB_PROP_C_E);
        }
        JS_FreeValue(ctx, oh_get);
        JS_FreeValue(ctx, oh_set);
    }
    JS_FreeValue(ctx, oh_desc);

    // attachInternals
    const html_el_ctor = JS_GetPropertyStr(ctx, global, "HTMLElement");
    if (ibIsObj(html_el_ctor) || JS_IsFunction(ctx, html_el_ctor)) {
        const html_el_proto = JS_GetPropertyStr(ctx, html_el_ctor, "prototype");
        if (ibIsObj(html_el_proto)) {
            const cur_ai = JS_GetPropertyStr(ctx, html_el_proto, "attachInternals");
            const ai_fn = JS_GetPropertyStr(ctx, global, "__capsurf_attachInternalsFn");
            if (!jsToBool(ctx, cur_ai) && JS_IsFunction(ctx, ai_fn)) {
                unsafe { * = JS_SetPropertyStr(ctx, html_el_proto, "attachInternals", JS_DupValue(ctx, ai_fn)); }
            }
            JS_FreeValue(ctx, cur_ai);
            JS_FreeValue(ctx, ai_fn);
        }
        JS_FreeValue(ctx, html_el_proto);
    }
    JS_FreeValue(ctx, html_el_ctor);

    // animate, getAnimations, getContext
    const anim_fn = JS_NewCFunction2(ctx, qjs_ib_el_animate, "animate", 2, JS_CFUNC_generic, 0);
    ibMarkNative(ctx, global, anim_fn, "animate");
    unsafe { * = JS_SetPropertyStr(ctx, el_proto, "animate", anim_fn); }

    const get_anim_fn = JS_NewCFunction2(ctx, qjs_ib_el_get_animations, "getAnimations", 0, JS_CFUNC_generic, 0);
    ibMarkNative(ctx, global, get_anim_fn, "getAnimations");
    unsafe { * = JS_SetPropertyStr(ctx, el_proto, "getAnimations", get_anim_fn); }

    const get_ctx_fn = JS_NewCFunction2(ctx, qjs_ib_el_get_context, "getContext", 1, JS_CFUNC_generic, 0);
    ibMarkNative(ctx, global, get_ctx_fn, "getContext");
    unsafe { * = JS_SetPropertyStr(ctx, el_proto, "getContext", get_ctx_fn); }

    // querySelector & querySelectorAll
    const orig_qs = JS_GetPropertyStr(ctx, el_proto, "querySelector");
    const orig_qsa = JS_GetPropertyStr(ctx, el_proto, "querySelectorAll");
    let qs_data: [1]JSValue = [orig_qs];
    let qsa_data: [1]JSValue = [orig_qsa];
    const raw_qs = JS_NewCFunctionData2(ctx, qjs_ib_el_query_selector, "querySelector", 1, 0, 1, &qs_data);
    const raw_qsa = JS_NewCFunctionData2(ctx, qjs_ib_el_query_selector, "querySelectorAll", 1, 1, 1, &qsa_data);
    const wrapped_qs = ibCallGlobalFn1(ctx, global, "wrapQuerySelector", raw_qs);
    const wrapped_qsa = ibCallGlobalFn1(ctx, global, "wrapQuerySelectorAll", raw_qsa);
    unsafe {
        * = JS_SetPropertyStr(ctx, el_proto, "querySelector", if (JS_IsFunction(ctx, wrapped_qs)) wrapped_qs else JS_DupValue(ctx, raw_qs));
        * = JS_SetPropertyStr(ctx, el_proto, "querySelectorAll", if (JS_IsFunction(ctx, wrapped_qsa)) wrapped_qsa else JS_DupValue(ctx, raw_qsa));
    }
    if (!JS_IsFunction(ctx, wrapped_qs)) JS_FreeValue(ctx, wrapped_qs);
    if (!JS_IsFunction(ctx, wrapped_qsa)) JS_FreeValue(ctx, wrapped_qsa);
    JS_FreeValue(ctx, raw_qs);
    JS_FreeValue(ctx, raw_qsa);
    JS_FreeValue(ctx, orig_qs);
    JS_FreeValue(ctx, orig_qsa);

    // getElementsByTagName, getElementsByTagNameNS, getElementsByClassName
    const gbtn = JS_NewCFunction2(ctx, qjs_ib_get_elements_by_tag_name, "getElementsByTagName", 1, JS_CFUNC_generic, 0);
    ibMarkNative(ctx, global, gbtn, "getElementsByTagName");
    unsafe { * = JS_SetPropertyStr(ctx, el_proto, "getElementsByTagName", gbtn); }

    const gbtn_ns = JS_NewCFunction2(ctx, qjs_ib_get_elements_by_tag_name_ns, "getElementsByTagNameNS", 2, JS_CFUNC_generic, 0);
    ibMarkNative(ctx, global, gbtn_ns, "getElementsByTagNameNS");
    unsafe { * = JS_SetPropertyStr(ctx, el_proto, "getElementsByTagNameNS", gbtn_ns); }

    const gbcn = JS_NewCFunction2(ctx, qjs_ib_get_elements_by_class_name, "getElementsByClassName", 1, JS_CFUNC_generic, 0);
    ibMarkNative(ctx, global, gbcn, "getElementsByClassName");
    unsafe { * = JS_SetPropertyStr(ctx, el_proto, "getElementsByClassName", gbcn); }

    // toDataURL & toBlob
    const tdu = JS_NewCFunction2(ctx, qjs_ib_el_to_data_url, "toDataURL", 1, JS_CFUNC_generic, 0);
    ibMarkNative(ctx, global, tdu, "toDataURL");
    unsafe { * = JS_SetPropertyStr(ctx, el_proto, "toDataURL", tdu); }

    const tb = JS_NewCFunction2(ctx, qjs_ib_el_to_blob, "toBlob", 3, JS_CFUNC_generic, 0);
    ibMarkNative(ctx, global, tb, "toBlob");
    unsafe { * = JS_SetPropertyStr(ctx, el_proto, "toBlob", tb); }
}

// ============================================================================
// Sections 11 & 12: Install Specialized Elements, Forms & Window
// ============================================================================

fn ibInstallSpecializedAndWindow(ctx: *JSContext, global: JSValue) {
    const installers: [9][:0]const u8 = [
        "installHtmlClasses",
        "installInputElement",
        "installTextAreaElement",
        "installSelectElement",
        "installButtonElement",
        "installFormElement",
        "installFieldSetElement",
        "installLabelElement",
        "installWindow",
    ];
    let i: usize = 0;
    while (i < 8) : (i += 1) {
        const r = ibCallGlobalFn1(ctx, global, installers[i].ptr, global);
        if (jsIsException(r)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    const ce_reg = JS_GetPropertyStr(ctx, global, "__capsurf_register_custom_element_and_dialog");
    if (JS_IsFunction(ctx, ce_reg)) {
        const r = JS_Call(ctx, ce_reg, global, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
        if (jsIsException(r)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    JS_FreeValue(ctx, ce_reg);

    const wr = ibCallGlobalFn1(ctx, global, installers[8].ptr, global);
    if (jsIsException(wr)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, wr);
    }
}

// ============================================================================
// upgradeElement, upgradedElementsSet, elementNidMap, Node.prototype._nid
// ============================================================================

struct IbTagMapping {
    tag: []const u8,
    ctor: [*:0]const u8,
}

const IB_SVG_EXACT_MAP: [57]IbTagMapping = [
    IbTagMapping{ tag: "svg", ctor: "SVGSVGElement" },
    IbTagMapping{ tag: "script", ctor: "SVGScriptElement" },
    IbTagMapping{ tag: "g", ctor: "SVGGElement" },
    IbTagMapping{ tag: "defs", ctor: "SVGDefsElement" },
    IbTagMapping{ tag: "desc", ctor: "SVGDescElement" },
    IbTagMapping{ tag: "metadata", ctor: "SVGMetadataElement" },
    IbTagMapping{ tag: "title", ctor: "SVGTitleElement" },
    IbTagMapping{ tag: "symbol", ctor: "SVGSymbolElement" },
    IbTagMapping{ tag: "a", ctor: "SVGAElement" },
    IbTagMapping{ tag: "use", ctor: "SVGUseElement" },
    IbTagMapping{ tag: "switch", ctor: "SVGSwitchElement" },
    IbTagMapping{ tag: "view", ctor: "SVGViewElement" },
    IbTagMapping{ tag: "foreignObject", ctor: "SVGForeignObjectElement" },
    IbTagMapping{ tag: "image", ctor: "SVGImageElement" },
    IbTagMapping{ tag: "path", ctor: "SVGPathElement" },
    IbTagMapping{ tag: "rect", ctor: "SVGRectElement" },
    IbTagMapping{ tag: "circle", ctor: "SVGCircleElement" },
    IbTagMapping{ tag: "ellipse", ctor: "SVGEllipseElement" },
    IbTagMapping{ tag: "line", ctor: "SVGLineElement" },
    IbTagMapping{ tag: "polyline", ctor: "SVGPolylineElement" },
    IbTagMapping{ tag: "polygon", ctor: "SVGPolygonElement" },
    IbTagMapping{ tag: "text", ctor: "SVGTextElement" },
    IbTagMapping{ tag: "tspan", ctor: "SVGTSpanElement" },
    IbTagMapping{ tag: "textPath", ctor: "SVGTextPathElement" },
    IbTagMapping{ tag: "linearGradient", ctor: "SVGLinearGradientElement" },
    IbTagMapping{ tag: "radialGradient", ctor: "SVGRadialGradientElement" },
    IbTagMapping{ tag: "stop", ctor: "SVGStopElement" },
    IbTagMapping{ tag: "clipPath", ctor: "SVGClipPathElement" },
    IbTagMapping{ tag: "mask", ctor: "SVGMaskElement" },
    IbTagMapping{ tag: "marker", ctor: "SVGMarkerElement" },
    IbTagMapping{ tag: "pattern", ctor: "SVGPatternElement" },
    IbTagMapping{ tag: "filter", ctor: "SVGFilterElement" },
    IbTagMapping{ tag: "feBlend", ctor: "SVGFEBlendElement" },
    IbTagMapping{ tag: "feColorMatrix", ctor: "SVGFEColorMatrixElement" },
    IbTagMapping{ tag: "feComponentTransfer", ctor: "SVGFEComponentTransferElement" },
    IbTagMapping{ tag: "feComposite", ctor: "SVGFECompositeElement" },
    IbTagMapping{ tag: "feConvolveMatrix", ctor: "SVGFEConvolveMatrixElement" },
    IbTagMapping{ tag: "feDiffuseLighting", ctor: "SVGFEDiffuseLightingElement" },
    IbTagMapping{ tag: "feDisplacementMap", ctor: "SVGFEDisplacementMapElement" },
    IbTagMapping{ tag: "feDistantLight", ctor: "SVGFEDistantLightElement" },
    IbTagMapping{ tag: "feDropShadow", ctor: "SVGFEDropShadowElement" },
    IbTagMapping{ tag: "feFlood", ctor: "SVGFEFloodElement" },
    IbTagMapping{ tag: "feFuncA", ctor: "SVGFEFuncAElement" },
    IbTagMapping{ tag: "feFuncB", ctor: "SVGFEFuncBElement" },
    IbTagMapping{ tag: "feFuncG", ctor: "SVGFEFuncGElement" },
    IbTagMapping{ tag: "feFuncR", ctor: "SVGFEFuncRElement" },
    IbTagMapping{ tag: "feGaussianBlur", ctor: "SVGFEGaussianBlurElement" },
    IbTagMapping{ tag: "feImage", ctor: "SVGFEImageElement" },
    IbTagMapping{ tag: "feMerge", ctor: "SVGFEMergeElement" },
    IbTagMapping{ tag: "feMergeNode", ctor: "SVGFEMergeNodeElement" },
    IbTagMapping{ tag: "feMorphology", ctor: "SVGFEMorphologyElement" },
    IbTagMapping{ tag: "feOffset", ctor: "SVGFEOffsetElement" },
    IbTagMapping{ tag: "fePointLight", ctor: "SVGFEPointLightElement" },
    IbTagMapping{ tag: "feSpecularLighting", ctor: "SVGFESpecularLightingElement" },
    IbTagMapping{ tag: "feSpotLight", ctor: "SVGFESpotLightElement" },
    IbTagMapping{ tag: "feTile", ctor: "SVGFETileElement" },
    IbTagMapping{ tag: "feTurbulence", ctor: "SVGFETurbulenceElement" },
];

fn ibLookupSvgCtor(exact: []const u8, allow_ci: bool): [*:0]const u8 {
    let i: usize = 0;
    while (i < IB_SVG_EXACT_MAP.len) : (i += 1) {
        if (std.mem.eql(u8, exact, IB_SVG_EXACT_MAP[i].tag)) {
            return IB_SVG_EXACT_MAP[i].ctor;
        }
    }
    if (allow_ci) {
        i = 0;
        while (i < IB_SVG_EXACT_MAP.len) : (i += 1) {
            if (ibAsciiEqlIgnoreCase(exact, IB_SVG_EXACT_MAP[i].tag)) {
                return IB_SVG_EXACT_MAP[i].ctor;
            }
        }
    }
    return "SVGElement";
}

fn ibSetProtoFromCtorName(ctx: *JSContext, global: JSValue, el: JSValue, ctor_name: [*:0]const u8, fallback_name: [*:0]const u8) {
    let ctor = jsUndefined();
    const od = JS_GetPropertyStr(ctx, el, "ownerDocument");
    if (ibIsObj(od)) {
        const dv = JS_GetPropertyStr(ctx, od, "defaultView");
        if (ibIsObj(dv) && !(dv.tag == global.tag && dv.u.uint64 == global.u.uint64)) {
            ctor = JS_GetPropertyStr(ctx, dv, ctor_name);
            if (!ibIsObj(ctor) && !JS_IsFunction(ctx, ctor)) {
                JS_FreeValue(ctx, ctor);
                ctor = JS_GetPropertyStr(ctx, dv, fallback_name);
            }
        }
        JS_FreeValue(ctx, dv);
    }
    JS_FreeValue(ctx, od);
    if (!ibIsObj(ctor) && !JS_IsFunction(ctx, ctor)) {
        JS_FreeValue(ctx, ctor);
        ctor = JS_GetPropertyStr(ctx, global, ctor_name);
    }
    if (!ibIsObj(ctor) && !JS_IsFunction(ctx, ctor)) {
        JS_FreeValue(ctx, ctor);
        ctor = JS_GetPropertyStr(ctx, global, fallback_name);
    }
    defer JS_FreeValue(ctx, ctor);
    if (ibIsObj(ctor) || JS_IsFunction(ctx, ctor)) {
        const proto = JS_GetPropertyStr(ctx, ctor, "prototype");
        if (ibIsObj(proto)) {
            unsafe { * = JS_SetPrototype(ctx, el, proto); }
        }
        JS_FreeValue(ctx, proto);
    }
}

fn ibLookupHtmlCtor(tag: []const u8): [*:0]const u8 {
    if (std.mem.eql(u8, tag, "base")) return "HTMLBaseElement";
    if (std.mem.eql(u8, tag, "input")) return "HTMLInputElement";
    if (std.mem.eql(u8, tag, "textarea")) return "HTMLTextAreaElement";
    if (std.mem.eql(u8, tag, "option")) return "HTMLOptionElement";
    if (std.mem.eql(u8, tag, "optgroup")) return "HTMLOptGroupElement";
    if (std.mem.eql(u8, tag, "button")) return "HTMLButtonElement";
    if (std.mem.eql(u8, tag, "fieldset")) return "HTMLFieldSetElement";
    if (std.mem.eql(u8, tag, "legend")) return "HTMLLegendElement";
    if (std.mem.eql(u8, tag, "label")) return "HTMLLabelElement";
    if (std.mem.eql(u8, tag, "a")) return "HTMLAnchorElement";
    if (std.mem.eql(u8, tag, "area")) return "HTMLAreaElement";
    if (std.mem.eql(u8, tag, "img")) return "HTMLImageElement";
    if (std.mem.eql(u8, tag, "picture")) return "HTMLPictureElement";
    if (std.mem.eql(u8, tag, "source")) return "HTMLSourceElement";
    if (std.mem.eql(u8, tag, "canvas")) return "HTMLCanvasElement";
    if (std.mem.eql(u8, tag, "script")) return "HTMLScriptElement";
    if (std.mem.eql(u8, tag, "iframe")) return "HTMLIFrameElement";
    if (std.mem.eql(u8, tag, "embed")) return "HTMLEmbedElement";
    if (std.mem.eql(u8, tag, "template")) return "HTMLTemplateElement";
    if (std.mem.eql(u8, tag, "slot")) return "HTMLSlotElement";
    if (std.mem.eql(u8, tag, "details")) return "HTMLDetailsElement";
    if (std.mem.eql(u8, tag, "dialog")) return "HTMLDialogElement";
    if (std.mem.eql(u8, tag, "style")) return "HTMLStyleElement";
    if (std.mem.eql(u8, tag, "link")) return "HTMLLinkElement";
    if (std.mem.eql(u8, tag, "track")) return "HTMLTrackElement";
    if (std.mem.eql(u8, tag, "datalist")) return "HTMLDataListElement";
    if (std.mem.eql(u8, tag, "div")) return "HTMLDivElement";
    if (std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") || std.mem.eql(u8, tag, "h3") ||
        std.mem.eql(u8, tag, "h4") || std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6")) return "HTMLHeadingElement";
    if (std.mem.eql(u8, tag, "span")) return "HTMLSpanElement";
    if (std.mem.eql(u8, tag, "p")) return "HTMLParagraphElement";
    if (std.mem.eql(u8, tag, "ul")) return "HTMLUListElement";
    if (std.mem.eql(u8, tag, "ol")) return "HTMLOListElement";
    if (std.mem.eql(u8, tag, "dl")) return "HTMLDListElement";
    if (std.mem.eql(u8, tag, "li")) return "HTMLLIElement";
    if (std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "listing") || std.mem.eql(u8, tag, "xmp")) return "HTMLPreElement";
    if (std.mem.eql(u8, tag, "br")) return "HTMLBRElement";
    if (std.mem.eql(u8, tag, "hr")) return "HTMLHRElement";
    if (std.mem.eql(u8, tag, "body")) return "HTMLBodyElement";
    if (std.mem.eql(u8, tag, "frameset")) return "HTMLFrameSetElement";
    if (std.mem.eql(u8, tag, "head")) return "HTMLHeadElement";
    if (std.mem.eql(u8, tag, "html")) return "HTMLHtmlElement";
    if (std.mem.eql(u8, tag, "title")) return "HTMLTitleElement";
    if (std.mem.eql(u8, tag, "meta")) return "HTMLMetaElement";
    if (std.mem.eql(u8, tag, "table")) return "HTMLTableElement";
    if (std.mem.eql(u8, tag, "tr")) return "HTMLTableRowElement";
    if (std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th")) return "HTMLTableCellElement";
    if (std.mem.eql(u8, tag, "thead") || std.mem.eql(u8, tag, "tbody") || std.mem.eql(u8, tag, "tfoot")) return "HTMLTableSectionElement";
    if (std.mem.eql(u8, tag, "caption")) return "HTMLTableCaptionElement";
    if (std.mem.eql(u8, tag, "col") || std.mem.eql(u8, tag, "colgroup")) return "HTMLTableColElement";
    if (std.mem.eql(u8, tag, "output")) return "HTMLOutputElement";
    if (std.mem.eql(u8, tag, "progress")) return "HTMLProgressElement";
    if (std.mem.eql(u8, tag, "meter")) return "HTMLMeterElement";
    if (std.mem.eql(u8, tag, "geolocation")) return "HTMLGeolocationElement";
    if (std.mem.eql(u8, tag, "usermedia")) return "HTMLUserMediaElement";
    if (std.mem.eql(u8, tag, "marquee")) return "HTMLMarqueeElement";
    if (std.mem.eql(u8, tag, "time")) return "HTMLTimeElement";
    if (std.mem.eql(u8, tag, "data")) return "HTMLDataElement";
    if (std.mem.eql(u8, tag, "del") || std.mem.eql(u8, tag, "ins")) return "HTMLModElement";
    if (std.mem.eql(u8, tag, "dir")) return "HTMLDirectoryElement";
    if (std.mem.eql(u8, tag, "map")) return "HTMLMapElement";
    if (std.mem.eql(u8, tag, "object")) return "HTMLObjectElement";
    if (std.mem.eql(u8, tag, "blockquote") || std.mem.eql(u8, tag, "q")) return "HTMLQuoteElement";
    if (std.mem.eql(u8, tag, "param")) return "HTMLParamElement";
    if (std.mem.eql(u8, tag, "font")) return "HTMLFontElement";
    if (std.mem.eql(u8, tag, "menu")) return "HTMLMenuElement";

    const plain_html_tags: [50][]const u8 = [
        "abbr", "acronym", "address", "article", "aside", "b", "basefont", "bdi", "bdo", "big",
        "center", "cite", "code", "dd", "dfn", "dt", "em", "figcaption", "figure", "footer",
        "header", "hgroup", "i", "kbd", "main", "mark", "nav", "nobr", "noembed", "noframes",
        "noscript", "plaintext", "rb", "rp", "rt", "rtc", "ruby", "s", "samp", "search",
        "section", "small", "strike", "strong", "sub", "summary", "sup", "tt", "u", "var",
    ];
    let i: usize = 0;
    while (i < plain_html_tags.len) : (i += 1) {
        if (std.mem.eql(u8, tag, plain_html_tags[i])) return "HTMLElement";
    }
    if (std.mem.eql(u8, tag, "wbr")) return "HTMLElement";
    if (ibIsValidCustomElementName(tag)) return "HTMLElement";
    return "HTMLUnknownElement";
}

fn ibIsPCENChar(cp: u32): bool {
    if (cp == 0x2d || cp == 0x2e || cp == 0x5f || cp == 0xb7) return true;
    if (cp >= 0x30 && cp <= 0x39) return true;
    if (cp >= 0x61 && cp <= 0x7a) return true;
    if (cp >= 0xc0 && cp <= 0xd6) return true;
    if (cp >= 0xd8 && cp <= 0xf6) return true;
    if (cp >= 0xf8 && cp <= 0x37d) return true;
    if (cp >= 0x37f && cp <= 0x1fff) return true;
    if (cp == 0x200c || cp == 0x200d) return true;
    if (cp == 0x203f || cp == 0x2040) return true;
    if (cp >= 0x2070 && cp <= 0x218f) return true;
    if (cp >= 0x2c00 && cp <= 0x2fef) return true;
    if (cp >= 0x3001 && cp <= 0xd7ff) return true;
    if (cp >= 0xf900 && cp <= 0xfdcf) return true;
    if (cp >= 0xfdf0 && cp <= 0xfffd) return true;
    if (cp >= 0x10000 && cp <= 0xeffff) return true;
    return false;
}

fn ibIsReservedCustomElementName(name: []const u8): bool {
    if (std.mem.eql(u8, name, "annotation-xml")) return true;
    if (std.mem.eql(u8, name, "color-profile")) return true;
    if (std.mem.eql(u8, name, "font-face")) return true;
    if (std.mem.eql(u8, name, "font-face-src")) return true;
    if (std.mem.eql(u8, name, "font-face-uri")) return true;
    if (std.mem.eql(u8, name, "font-face-format")) return true;
    if (std.mem.eql(u8, name, "font-face-name")) return true;
    if (std.mem.eql(u8, name, "missing-glyph")) return true;
    return false;
}

fn ibIsValidCustomElementName(name: []const u8): bool {
    if (name.len == 0) return false;
    const first = name[0];
    if (first < 'a' || first > 'z') return false;
    if (ibIndexOfByte(name, '-') == null) return false;
    if (ibIsReservedCustomElementName(name)) return false;
    let i: usize = 1;
    while (i < name.len) {
        const b0 = name[i];
        let cp: u32 = 0;
        let step: usize = 1;
        if (b0 < 0x80) {
            cp = @as(u32, b0);
            step = 1;
        } else if ((b0 & 0xe0) == 0xc0 && i + 1 < name.len) {
            cp = ((@as(u32, b0 & 0x1f)) << 6) | @as(u32, name[i + 1] & 0x3f);
            step = 2;
        } else if ((b0 & 0xf0) == 0xe0 && i + 2 < name.len) {
            cp = ((@as(u32, b0 & 0x0f)) << 12) | ((@as(u32, name[i + 1] & 0x3f)) << 6) | @as(u32, name[i + 2] & 0x3f);
            step = 3;
        } else if ((b0 & 0xf8) == 0xf0 && i + 3 < name.len) {
            cp = ((@as(u32, b0 & 0x07)) << 18) | ((@as(u32, name[i + 1] & 0x3f)) << 12) | ((@as(u32, name[i + 2] & 0x3f)) << 6) | @as(u32, name[i + 3] & 0x3f);
            step = 4;
        } else {
            return false;
        }
        if (cp >= 'A' && cp <= 'Z') return false;
        if (cp == 0x00 || cp == 0x09 || cp == 0x0a || cp == 0x0c || cp == 0x0d || cp == 0x20 || cp == '/' || cp == '>') {
            return false;
        }
        i += step;
    }
    return true;
}

@c fn qjs_ib_nid_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const map = unsafe { func_data[0] };
    const get_fn = JS_GetPropertyStr(ctx, map, "get");
    defer JS_FreeValue(ctx, get_fn);
    let args: [1]JSValue = [this_val];
    return JS_Call(ctx, get_fn, map, 1, &args);
}

@c fn qjs_ib_nid_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const map = unsafe { func_data[0] };
    const set_fn = JS_GetPropertyStr(ctx, map, "set");
    defer JS_FreeValue(ctx, set_fn);
    let args: [2]JSValue = [this_val, ibGetArg(argc, argv, 0)];
    const r = JS_Call(ctx, set_fn, map, 2, &args);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

fn ibHideInternalNid(ctx: *JSContext, global: JSValue, nid_map: JSValue, el: JSValue) {
    if (!ibIsObj(el)) return;
    if (ibHasOwnProp(ctx, global, el, "_nid")) {
        const n = JS_GetPropertyStr(ctx, el, "_nid");
        if (ibIsNum(n)) {
            const set_fn = JS_GetPropertyStr(ctx, nid_map, "set");
            if (JS_IsFunction(ctx, set_fn)) {
                let s_args: [2]JSValue = [el, n];
                const sr = JS_Call(ctx, set_fn, nid_map, 2, &s_args);
                JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, set_fn);
            const cur_id = JS_GetPropertyStr(ctx, el, "_id");
            if (jsIsUndefined(cur_id)) {
                unsafe { * = JS_SetPropertyStr(ctx, el, "_id", JS_DupValue(ctx, n)); }
            }
            JS_FreeValue(ctx, cur_id);
        }
        JS_FreeValue(ctx, n);
        const atom = JS_NewAtom(ctx, "_nid");
        unsafe { * = JS_DeleteProperty(ctx, el, atom, 0); }
        JS_FreeAtom(ctx, atom);
    }
}

fn ibWeakSetHas(ctx: *JSContext, ws: JSValue, el: JSValue): bool {
    const f = JS_GetPropertyStr(ctx, ws, "has");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return false;
    let args: [1]JSValue = [el];
    const r = JS_Call(ctx, f, ws, 1, &args);
    defer JS_FreeValue(ctx, r);
    return jsToBool(ctx, r);
}

fn ibWeakSetHasFast(ctx: *JSContext, ws_has: JSValue, ws: JSValue, el: JSValue): bool {
    if (!JS_IsFunction(ctx, ws_has)) return ibWeakSetHas(ctx, ws, el);
    let args: [1]JSValue = [el];
    const r = JS_Call(ctx, ws_has, ws, 1, &args);
    defer JS_FreeValue(ctx, r);
    return jsToBool(ctx, r);
}

fn ibWeakSetAdd(ctx: *JSContext, ws: JSValue, el: JSValue) {
    const f = JS_GetPropertyStr(ctx, ws, "add");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return;
    let args: [1]JSValue = [el];
    const r = JS_Call(ctx, f, ws, 1, &args);
    JS_FreeValue(ctx, r);
}

fn ibWeakSetAddFast(ctx: *JSContext, ws_add: JSValue, ws: JSValue, el: JSValue) {
    if (!JS_IsFunction(ctx, ws_add)) {
        ibWeakSetAdd(ctx, ws, el);
        return;
    }
    let args: [1]JSValue = [el];
    const r = JS_Call(ctx, ws_add, ws, 1, &args);
    JS_FreeValue(ctx, r);
}

fn ibAsciiLowerBuf(src: []const u8, dst: []u8): []const u8 {
    let i: usize = 0;
    while (i < src.len) : (i += 1) {
        const c = src[i];
        dst[i] = if (c >= 'A' && c <= 'Z') c + 32 else c;
    }
    return dst[0..src.len];
}

fn ibShouldSkipGlobalUceProtoRestore(ctx: *JSContext, el: JSValue): bool {
    const has_reg_v = JS_GetPropertyStr(ctx, el, "_hasCustomElementRegistry");
    const has_reg = jsToBool(ctx, has_reg_v);
    JS_FreeValue(ctx, has_reg_v);
    if (has_reg) return true;

    const st_v = JS_GetPropertyStr(ctx, el, "_customElementState");
    defer JS_FreeValue(ctx, st_v);
    if (st_v.tag == JS_TAG_STRING) {
        let slen: usize = 0;
        const scs = JS_ToCStringLen2(ctx, &slen, st_v, 0);
        if (scs != null) {
            const state = unsafe { scs.?[0..slen] };
            const is_custom = std.mem.eql(u8, state, "custom");
            const is_failed = std.mem.eql(u8, state, "failed");
            JS_FreeCString(ctx, scs);
            if (is_custom) return true;
            if (is_failed) {
                const is_v = JS_GetPropertyStr(ctx, el, "_isValue");
                const has_is = jsToBool(ctx, is_v);
                JS_FreeValue(ctx, is_v);
                if (!has_is) return true;
            }
        }
    }
    return false;
}

@c fn qjs_ib_upgrade_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const el = ibGetArg(argc, argv, 0);
    if (!ibIsObj(el)) return JS_DupValue(ctx, el);

    const up_set = unsafe { func_data[0] };
    const nid_map = unsafe { func_data[1] };
    const ws_has = unsafe { func_data[2] };
    const ws_add = unsafe { func_data[3] };

    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);

    // Fast path: already-upgraded elements only need custom-element check when custom elements exist.
    if (ibWeakSetHasFast(ctx, ws_has, up_set, el)) {
        const uce_map = JS_GetPropertyStr(ctx, gt, "__capsurf_upgradedCustomNodeIds");
        if (ibIsObj(uce_map)) {
            const sz_v = JS_GetPropertyStr(ctx, uce_map, "size");
            let uce_sz: i32 = 0;
            if (ibIsNum(sz_v)) {
                * = JS_ToInt32(ctx, &uce_sz, sz_v);
            }
            JS_FreeValue(ctx, sz_v);
            if (uce_sz > 0) {
                const nid_v0 = JS_GetPropertyStr(ctx, el, "_nid");
                const id_v0 = JS_GetPropertyStr(ctx, el, "_id");
                let nid_ce0: i32 = -1;
                if (ibIsNum(nid_v0)) {
                    * = JS_ToInt32(ctx, &nid_ce0, nid_v0);
                } else if (ibIsNum(id_v0)) {
                    * = JS_ToInt32(ctx, &nid_ce0, id_v0);
                }
                JS_FreeValue(ctx, nid_v0);
                JS_FreeValue(ctx, id_v0);
                if (nid_ce0 > 0) {
                    const has_fn = JS_GetPropertyStr(ctx, uce_map, "has");
                    let h_args: [1]JSValue = [jsInt(nid_ce0)];
                    const hr = JS_Call(ctx, has_fn, uce_map, 1, &h_args);
                    const has_ce = jsToBool(ctx, hr);
                    JS_FreeValue(ctx, hr);
                    JS_FreeValue(ctx, has_fn);
                    if (has_ce) {
                        const get_fn = JS_GetPropertyStr(ctx, uce_map, "get");
                        let g_args: [1]JSValue = [jsInt(nid_ce0)];
                        const ce_ctor = JS_Call(ctx, get_fn, uce_map, 1, &g_args);
                        JS_FreeValue(ctx, get_fn);
                        if (ibIsObj(ce_ctor) || JS_IsFunction(ctx, ce_ctor)) {
                            const ce_proto = JS_GetPropertyStr(ctx, ce_ctor, "prototype");
                            if (ibIsObj(ce_proto) && !ibIsInstanceOf(ctx, ce_proto, el) && !ibShouldSkipGlobalUceProtoRestore(ctx, el)) {
                                unsafe { * = JS_SetPrototype(ctx, el, ce_proto); }
                            }
                            JS_FreeValue(ctx, ce_proto);
                        }
                        JS_FreeValue(ctx, ce_ctor);
                    }
                }
            }
        }
        JS_FreeValue(ctx, uce_map);
        return JS_DupValue(ctx, el);
    }

    const ipn = JS_GetPropertyStr(ctx, gt, "isParsedNode");
    if (JS_IsFunction(ctx, ipn)) {
        let i_args: [1]JSValue = [el];
        const ir = JS_Call(ctx, ipn, jsUndefined(), 1, &i_args);
        const is_p = jsToBool(ctx, ir);
        JS_FreeValue(ctx, ir);
        if (is_p) {
            JS_FreeValue(ctx, ipn);
            return JS_DupValue(ctx, el);
        }
    }
    JS_FreeValue(ctx, ipn);

    ibHideInternalNid(ctx, gt, nid_map, el);

    const nt_v = JS_GetPropertyStr(ctx, el, "nodeType");
    const has_nt = !jsIsUndefined(nt_v);
    let nt: i32 = 0;
    if (has_nt) {
        * = JS_ToInt32(ctx, &nt, nt_v);
    }
    JS_FreeValue(ctx, nt_v);

    if (nt == 3) {
        const text_ctor = JS_GetPropertyStr(ctx, gt, "Text");
        if (ibIsObj(text_ctor) || JS_IsFunction(ctx, text_ctor)) {
            const tp = JS_GetPropertyStr(ctx, text_ctor, "prototype");
            if (ibIsObj(tp) && !ibIsInstanceOf(ctx, tp, el)) {
                const d = JS_GetPropertyStr(ctx, el, "_data");
                if (jsIsUndefined(d)) {
                    const tc = JS_GetPropertyStr(ctx, el, "textContent");
                    if (ibIsStr(tc)) {
                        unsafe { * = JS_SetPropertyStr(ctx, el, "_data", tc); }
                    } else {
                        JS_FreeValue(ctx, tc);
                    }
                } else {
                    JS_FreeValue(ctx, d);
                }
                unsafe { * = JS_SetPrototype(ctx, el, tp); }
            }
            JS_FreeValue(ctx, tp);
        }
        JS_FreeValue(ctx, text_ctor);
        return JS_DupValue(ctx, el);
    }

    if (nt == 8) {
        const cm_ctor = JS_GetPropertyStr(ctx, gt, "Comment");
        if (ibIsObj(cm_ctor) || JS_IsFunction(ctx, cm_ctor)) {
            const cp = JS_GetPropertyStr(ctx, cm_ctor, "prototype");
            if (ibIsObj(cp) && !ibIsInstanceOf(ctx, cp, el)) {
                const d = JS_GetPropertyStr(ctx, el, "_data");
                if (jsIsUndefined(d)) {
                    const tc = JS_GetPropertyStr(ctx, el, "textContent");
                    if (ibIsStr(tc)) {
                        unsafe { * = JS_SetPropertyStr(ctx, el, "_data", tc); }
                    } else {
                        JS_FreeValue(ctx, tc);
                    }
                } else {
                    JS_FreeValue(ctx, d);
                }
                unsafe { * = JS_SetPrototype(ctx, el, cp); }
            }
            JS_FreeValue(ctx, cp);
        }
        JS_FreeValue(ctx, cm_ctor);
        return JS_DupValue(ctx, el);
    }

    if (has_nt && nt != 1) {
        return JS_DupValue(ctx, el);
    }

    // Check __capsurf_upgradedCustomNodeIds
    const nid_v = JS_GetPropertyStr(ctx, el, "_nid");
    const id_v = JS_GetPropertyStr(ctx, el, "_id");
    let nid_for_ce: i32 = -1;
    if (ibIsNum(nid_v)) {
        * = JS_ToInt32(ctx, &nid_for_ce, nid_v);
    } else if (ibIsNum(id_v)) {
        * = JS_ToInt32(ctx, &nid_for_ce, id_v);
    }
    if (nid_for_ce > 0) {
        const uce_map = JS_GetPropertyStr(ctx, gt, "__capsurf_upgradedCustomNodeIds");
        if (ibIsObj(uce_map)) {
            const has_fn = JS_GetPropertyStr(ctx, uce_map, "has");
            let h_args: [1]JSValue = [jsInt(nid_for_ce)];
            const hr = JS_Call(ctx, has_fn, uce_map, 1, &h_args);
            const has_ce = jsToBool(ctx, hr);
            JS_FreeValue(ctx, hr);
            JS_FreeValue(ctx, has_fn);
            if (has_ce) {
                const get_fn = JS_GetPropertyStr(ctx, uce_map, "get");
                let g_args: [1]JSValue = [jsInt(nid_for_ce)];
                const ce_ctor = JS_Call(ctx, get_fn, uce_map, 1, &g_args);
                JS_FreeValue(ctx, get_fn);
                if (ibIsObj(ce_ctor) || JS_IsFunction(ctx, ce_ctor)) {
                    const ce_proto = JS_GetPropertyStr(ctx, ce_ctor, "prototype");
                    if (ibIsObj(ce_proto) && !ibIsInstanceOf(ctx, ce_proto, el) && !ibShouldSkipGlobalUceProtoRestore(ctx, el)) {
                        unsafe { * = JS_SetPrototype(ctx, el, ce_proto); }
                    }
                    JS_FreeValue(ctx, ce_proto);
                }
                JS_FreeValue(ctx, ce_ctor);
                ibWeakSetAdd(ctx, up_set, el);
                JS_FreeValue(ctx, uce_map);
                JS_FreeValue(ctx, nid_v);
                JS_FreeValue(ctx, id_v);
                return JS_DupValue(ctx, el);
            }
        }
        JS_FreeValue(ctx, uce_map);
    }

    if (ibWeakSetHas(ctx, up_set, el)) {
        JS_FreeValue(ctx, nid_v);
        JS_FreeValue(ctx, id_v);
        return JS_DupValue(ctx, el);
    }
    ibWeakSetAddFast(ctx, ws_add, up_set, el);

    if (ibIsNum(nid_v) && jsIsUndefined(id_v)) {
        unsafe { * = JS_SetPropertyStr(ctx, el, "_id", JS_DupValue(ctx, nid_v)); }
    }
    JS_FreeValue(ctx, nid_v);
    JS_FreeValue(ctx, id_v);

    const rec_fn = JS_GetPropertyStr(ctx, gt, "__capsurf_recordCanonicalId");
    if (JS_IsFunction(ctx, rec_fn)) {
        let r_args: [1]JSValue = [el];
        const rr = JS_Call(ctx, rec_fn, jsUndefined(), 1, &r_args);
        JS_FreeValue(ctx, rr);
    }
    JS_FreeValue(ctx, rec_fn);

    const alloc = std.heap.c_allocator;
    const lno = JS_GetPropertyStr(ctx, el, "_localNameOverride");
    let raw_tag_val = jsUndefined();
    if (!jsIsUndefined(lno)) {
        raw_tag_val = lno;
    } else {
        JS_FreeValue(ctx, lno);
        raw_tag_val = JS_GetPropertyStr(ctx, el, "localName");
        if (!jsToBool(ctx, raw_tag_val)) {
            JS_FreeValue(ctx, raw_tag_val);
            raw_tag_val = JS_GetPropertyStr(ctx, el, "tagName");
        }
    }
    defer JS_FreeValue(ctx, raw_tag_val);
    let exact_tag_buf: [64]u8 = [0; 64];
    let lower_tag_buf: [64]u8 = [0; 64];
    let exact_tag_heap: []u8 = ib_empty_u8[0..0];
    let lower_tag_heap: []u8 = ib_empty_u8[0..0];
    defer if (exact_tag_heap.len > 0) unsafe { alloc.free(exact_tag_heap); }
    defer if (lower_tag_heap.len > 0) unsafe { alloc.free(lower_tag_heap); }
    let exact_tag: []const u8 = "";
    let tag: []const u8 = "";
    if (jsToBool(ctx, raw_tag_val)) {
        let t_len: usize = 0;
        const t_ptr = JS_ToCStringLen2(ctx, &t_len, raw_tag_val, 0);
        if (t_ptr != null) {
            const t_slice = unsafe { t_ptr.?[0..t_len] };
            if (t_len <= exact_tag_buf.len) {
                std.mem.copyForwards(u8, exact_tag_buf[0..t_len], t_slice);
                exact_tag = exact_tag_buf[0..t_len];
                tag = ibAsciiLowerBuf(exact_tag, lower_tag_buf[0..t_len]);
            } else {
                exact_tag_heap = unsafe { alloc.dupe(u8, t_slice) } catch {
                    JS_FreeCString(ctx, t_ptr);
                    return JS_DupValue(ctx, el);
                };
                exact_tag = exact_tag_heap;
                lower_tag_heap = ibAsciiLowerAlloc(alloc, exact_tag) catch {
                    JS_FreeCString(ctx, t_ptr);
                    return JS_DupValue(ctx, el);
                };
                tag = lower_tag_heap;
            }
            JS_FreeCString(ctx, t_ptr);
        }
    }

    const ns_val = JS_GetPropertyStr(ctx, el, "namespaceURI");
    defer JS_FreeValue(ctx, ns_val);
    let ns_buf: [64]u8 = [0; 64];
    let ns_heap: []u8 = ib_empty_u8[0..0];
    defer if (ns_heap.len > 0) unsafe { alloc.free(ns_heap); }
    let ns_s: []const u8 = "";
    if (ibIsStr(ns_val)) {
        let n_len: usize = 0;
        const n_ptr = JS_ToCStringLen2(ctx, &n_len, ns_val, 0);
        if (n_ptr != null) {
            const n_slice = unsafe { n_ptr.?[0..n_len] };
            if (n_len <= ns_buf.len) {
                std.mem.copyForwards(u8, ns_buf[0..n_len], n_slice);
                ns_s = ns_buf[0..n_len];
            } else {
                ns_heap = unsafe { alloc.dupe(u8, n_slice) } catch {
                    JS_FreeCString(ctx, n_ptr);
                    return JS_DupValue(ctx, el);
                };
                ns_s = ns_heap;
            }
            JS_FreeCString(ctx, n_ptr);
        }
    }

    if (std.mem.eql(u8, ns_s, IB_SVG_NS)) {
        const allow_ci = jsIsUndefined(JS_GetPropertyStr(ctx, el, "_localNameOverride"));
        const svg_ctor = ibLookupSvgCtor(exact_tag, allow_ci);
        ibSetProtoFromCtorName(ctx, gt, el, svg_ctor, "SVGElement");
        return JS_DupValue(ctx, el);
    }
    if (std.mem.eql(u8, ns_s, IB_MATHML_NS)) {
        ibSetProtoFromCtorName(ctx, gt, el, "MathMLElement", "MathMLElement");
        return JS_DupValue(ctx, el);
    }
    if (!std.mem.eql(u8, ns_s, IB_HTML_NS)) {
        return JS_DupValue(ctx, el);
    }

    if (std.mem.eql(u8, tag, "select")) {
        ibSetProtoFromCtorName(ctx, gt, el, "HTMLSelectElement", "HTMLElement");
        return JS_DupValue(ctx, el);
    }
    if (std.mem.eql(u8, tag, "form")) {
        const proxy = JS_GetPropertyStr(ctx, gt, "__capsurf_formNamedPropsProxy");
        if (ibIsObj(proxy)) {
            unsafe { * = JS_SetPrototype(ctx, el, proxy); }
            JS_FreeValue(ctx, proxy);
        } else {
            JS_FreeValue(ctx, proxy);
            ibSetProtoFromCtorName(ctx, gt, el, "HTMLFormElement", "HTMLElement");
        }
        return JS_DupValue(ctx, el);
    }
    if (std.mem.eql(u8, tag, "frame")) {
        ibSetProtoFromCtorName(ctx, gt, el, "HTMLFrameElement", "HTMLIFrameElement");
        return JS_DupValue(ctx, el);
    }
    if (std.mem.eql(u8, tag, "video")) {
        let ctor_v = JS_GetPropertyStr(ctx, gt, "HTMLVideoElement");
        if (!ibIsObj(ctor_v) && !JS_IsFunction(ctx, ctor_v)) {
            JS_FreeValue(ctx, ctor_v);
            ctor_v = JS_GetPropertyStr(ctx, gt, "HTMLMediaElement");
        }
        if (!ibIsObj(ctor_v) && !JS_IsFunction(ctx, ctor_v)) {
            JS_FreeValue(ctx, ctor_v);
            ctor_v = JS_GetPropertyStr(ctx, gt, "HTMLElement");
        }
        if (ibIsObj(ctor_v) || JS_IsFunction(ctx, ctor_v)) {
            const p = JS_GetPropertyStr(ctx, ctor_v, "prototype");
            if (ibIsObj(p)) unsafe { * = JS_SetPrototype(ctx, el, p); }
            JS_FreeValue(ctx, p);
        }
        JS_FreeValue(ctx, ctor_v);
        return JS_DupValue(ctx, el);
    }
    if (std.mem.eql(u8, tag, "audio")) {
        let ctor_v = JS_GetPropertyStr(ctx, gt, "HTMLAudioElement");
        if (!ibIsObj(ctor_v) && !JS_IsFunction(ctx, ctor_v)) {
            JS_FreeValue(ctx, ctor_v);
            ctor_v = JS_GetPropertyStr(ctx, gt, "HTMLMediaElement");
        }
        if (!ibIsObj(ctor_v) && !JS_IsFunction(ctx, ctor_v)) {
            JS_FreeValue(ctx, ctor_v);
            ctor_v = JS_GetPropertyStr(ctx, gt, "HTMLElement");
        }
        if (ibIsObj(ctor_v) || JS_IsFunction(ctx, ctor_v)) {
            const p = JS_GetPropertyStr(ctx, ctor_v, "prototype");
            if (ibIsObj(p)) unsafe { * = JS_SetPrototype(ctx, el, p); }
            JS_FreeValue(ctx, p);
        }
        JS_FreeValue(ctx, ctor_v);
        return JS_DupValue(ctx, el);
    }

    const html_ctor = ibLookupHtmlCtor(tag);
    ibSetProtoFromCtorName(ctx, gt, el, html_ctor, "HTMLElement");
    return JS_DupValue(ctx, el);
}

fn ibInstallUpgradeElement(ctx: *JSContext, global: JSValue, gt: JSValue): JSValue {
    const ws_ctor = ibGetGlobalOrFallback(ctx, global, "WeakSet");
    const wm_ctor = ibGetGlobalOrFallback(ctx, global, "WeakMap");
    defer JS_FreeValue(ctx, ws_ctor);
    defer JS_FreeValue(ctx, wm_ctor);

    const up_set = JS_CallConstructor(ctx, ws_ctor, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
    const nid_map = JS_CallConstructor(ctx, wm_ctor, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
    unsafe {
        * = JS_SetPropertyStr(ctx, global, "__capsurf_upgradedElementsSet", JS_DupValue(ctx, up_set));
        * = JS_SetPropertyStr(ctx, global, "__capsurf_elementNidMap", JS_DupValue(ctx, nid_map));
    }

    const node_ctor = JS_GetPropertyStr(ctx, global, "Node");
    if (ibIsObj(node_ctor) || JS_IsFunction(ctx, node_ctor)) {
        const node_proto = JS_GetPropertyStr(ctx, node_ctor, "prototype");
        if (ibIsObj(node_proto) && !ibHasOwnProp(ctx, global, node_proto, "_nid")) {
            let m_data: [1]JSValue = [nid_map];
            const g = JS_NewCFunctionData2(ctx, qjs_ib_nid_get, "get _nid", 0, 0, 1, &m_data);
            const s = JS_NewCFunctionData2(ctx, qjs_ib_nid_set, "set _nid", 1, 0, 1, &m_data);
            ibDefineGetSet(ctx, node_proto, "_nid", g, s, JS_PROP_CONFIGURABLE);
        }
        JS_FreeValue(ctx, node_proto);
    }
    JS_FreeValue(ctx, node_ctor);

    const ws_has_fn = JS_GetPropertyStr(ctx, up_set, "has");
    const ws_add_fn = JS_GetPropertyStr(ctx, up_set, "add");
    let ue_data: [4]JSValue = [up_set, nid_map, ws_has_fn, ws_add_fn];
    const ue_fn = JS_NewCFunctionData2(ctx, qjs_ib_upgrade_element, "upgradeElement", 1, 0, 4, &ue_data);
    JS_FreeValue(ctx, ws_has_fn);
    JS_FreeValue(ctx, ws_add_fn);
    unsafe {
        * = JS_SetPropertyStr(ctx, global, "upgradeElement", JS_DupValue(ctx, ue_fn));
        * = JS_SetPropertyStr(ctx, global, "__capsurf_upgradeElement", JS_DupValue(ctx, ue_fn));
    }
    if (ibIsObj(gt)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, "upgradeElement", JS_DupValue(ctx, ue_fn)); }
    }
    JS_FreeValue(ctx, up_set);
    JS_FreeValue(ctx, nid_map);
    return ue_fn;
}

// ============================================================================
// Section 13: Document.prototype Enhancements (lines 1052-1500)
// ============================================================================

@c fn qjs_ib_get_elements_by_name_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const doc = unsafe { func_data[0] };
    const target_name = unsafe { func_data[1] };
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const fis = JS_GetPropertyStr(ctx, gt, "findInSubtree");
    defer JS_FreeValue(ctx, fis);
    let list = JS_NewArray(ctx);
    if (JS_IsFunction(ctx, fis)) {
        // Call findInSubtree with a JS predicate
        const alloc = std.heap.c_allocator;
        const tn_s = ibToOwnedSlice(ctx, alloc, target_name) catch "";
        defer if (tn_s.len > 0) unsafe { alloc.free(tn_s); }
        let p_data: [1]JSValue = [target_name];
        const pred = JS_NewCFunctionData2(ctx, qjs_ib_name_pred, "pred", 1, 0, 1, &p_data);
        defer JS_FreeValue(ctx, pred);
        let f_args: [3]JSValue = [doc, pred, jsBool(false)];
        const res = JS_Call(ctx, fis, jsUndefined(), 3, &f_args);
        if (!jsIsException(res) && ibIsObj(res)) {
            JS_FreeValue(ctx, list);
            list = res;
        } else {
            JS_FreeValue(ctx, res);
        }
    }
    const up_fn = JS_GetPropertyStr(ctx, gt, "upgradeElement");
    if (JS_IsFunction(ctx, up_fn)) {
        const len = ibGetArrayLen(ctx, list);
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, list, @as(u32, i));
            let u_args: [1]JSValue = [item];
            const up = JS_Call(ctx, up_fn, jsUndefined(), 1, &u_args);
            if (!jsIsException(up)) {
                unsafe { * = JS_SetPropertyUint32(ctx, list, @as(u32, i), up); }
            } else {
                JS_FreeValue(ctx, up);
            }
            JS_FreeValue(ctx, item);
        }
    }
    JS_FreeValue(ctx, up_fn);
    return list;
}

@c fn qjs_ib_name_pred(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const el = ibGetArg(argc, argv, 0);
    const target_name = unsafe { func_data[0] };
    const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return jsBool(false);
    const n_str = jsNewString(ctx, "name");
    let g_args: [1]JSValue = [n_str];
    const attr_val = JS_Call(ctx, ga, el, 1, &g_args);
    JS_FreeValue(ctx, n_str);
    defer JS_FreeValue(ctx, attr_val);
    if (!ibIsStr(attr_val)) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const a_s = ibToOwnedSlice(ctx, alloc, attr_val) catch return jsBool(false);
    defer unsafe { alloc.free(a_s); }
    const t_s = ibToOwnedSlice(ctx, alloc, target_name) catch return jsBool(false);
    defer unsafe { alloc.free(t_s); }
    return jsBool(std.mem.eql(u8, a_s, t_s));
}

fn ibRequireDocBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!ibIsObj(this_val)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (ibHasOwnProp(ctx, g, this_val, "constructor")) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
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

@c fn qjs_ib_doc_get_elements_by_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) return webidlThrowTypeError(ctx, "getElementsByName: 1 argument required");
    const alloc = std.heap.c_allocator;
    const tn = ibToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException();
    const tn_val = jsNewString(ctx, tn);
    unsafe { alloc.free(tn); }
    defer JS_FreeValue(ctx, tn_val);

    let l_data: [2]JSValue = [this_val, tn_val];
    const get_list = JS_NewCFunctionData2(ctx, qjs_ib_get_elements_by_name_list, "getList", 0, 0, 2, &l_data);
    defer JS_FreeValue(ctx, get_list);

    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const mhc = JS_GetPropertyStr(ctx, gt, "makeHtmlCollection");
    defer JS_FreeValue(ctx, mhc);
    if (JS_IsFunction(ctx, mhc)) {
        let m_args: [1]JSValue = [get_list];
        return JS_Call(ctx, mhc, jsUndefined(), 1, &m_args);
    }
    return JS_Call(ctx, get_list, jsUndefined(), 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
}

@c fn qjs_ib_doc_elem_prop_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    // magic: 0 = body, 1 = head, 2 = documentElement
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const up_fn = JS_GetPropertyStr(ctx, gt, "upgradeElement");
    defer JS_FreeValue(ctx, up_fn);

    const is_js_doc = jsToBool(ctx, JS_GetPropertyStr(ctx, this_val, "_isJsDocument"));
    if (is_js_doc) {
        const kids = JS_GetPropertyStr(ctx, this_val, "_children");
        defer JS_FreeValue(ctx, kids);
        let de = jsNull();
        if (ibIsObj(kids)) {
            const klen = ibGetArrayLen(ctx, kids);
            let ki: i32 = 0;
            while (ki < klen) : (ki += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, @as(u32, ki));
                if (ibGetNodeType(ctx, k) == 1) {
                    JS_FreeValue(ctx, de);
                    de = k;
                    break;
                }
                JS_FreeValue(ctx, k);
            }
        }
        if (magic == 2) {
            if (jsIsNull(de)) return jsNull();
            if (JS_IsFunction(ctx, up_fn)) {
                let u_args: [1]JSValue = [de];
                const ur = JS_Call(ctx, up_fn, jsUndefined(), 1, &u_args);
                JS_FreeValue(ctx, de);
                return ur;
            }
            return de;
        }
        if (jsIsNull(de)) return jsNull();
        defer JS_FreeValue(ctx, de);
        let de_kids = JS_GetPropertyStr(ctx, de, "_children");
        if (!ibIsObj(de_kids)) {
            JS_FreeValue(ctx, de_kids);
            const ch = JS_GetPropertyStr(ctx, de, "children");
            if (ibIsObj(ch)) {
                const arr_ctor = JS_GetPropertyStr(ctx, gt, "Array");
                const from_fn = JS_GetPropertyStr(ctx, arr_ctor, "from");
                if (JS_IsFunction(ctx, from_fn)) {
                    let f_args: [1]JSValue = [ch];
                    de_kids = JS_Call(ctx, from_fn, arr_ctor, 1, &f_args);
                }
                JS_FreeValue(ctx, from_fn);
                JS_FreeValue(ctx, arr_ctor);
            }
            JS_FreeValue(ctx, ch);
        }
        defer JS_FreeValue(ctx, de_kids);
        if (ibIsObj(de_kids)) {
            const dlen = ibGetArrayLen(ctx, de_kids);
            const alloc = std.heap.c_allocator;
            let ki: i32 = 0;
            while (ki < dlen) : (ki += 1) {
                const k = JS_GetPropertyUint32(ctx, de_kids, @as(u32, ki));
                if (ibGetNodeType(ctx, k) == 1) {
                    if (tn := ibGetLowerTag(ctx, alloc, k) catch null) {
                        const matched = (magic == 1 && std.mem.eql(u8, tn, "head")) ||
                            (magic == 0 && (std.mem.eql(u8, tn, "body") || std.mem.eql(u8, tn, "frameset")));
                        unsafe { alloc.free(tn); }
                        if (matched) {
                            if (JS_IsFunction(ctx, up_fn)) {
                                let u_args: [1]JSValue = [k];
                                const ur = JS_Call(ctx, up_fn, jsUndefined(), 1, &u_args);
                                JS_FreeValue(ctx, k);
                                return ur;
                            }
                            return k;
                        }
                    }
                }
                JS_FreeValue(ctx, k);
            }
        }
        return jsNull();
    }

    const orig_get = unsafe { func_data[0] };
    const raw = JS_Call(ctx, orig_get, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
    if (jsIsException(raw)) return raw;
    if (JS_IsFunction(ctx, up_fn)) {
        let u_args: [1]JSValue = [raw];
        const ur = JS_Call(ctx, up_fn, jsUndefined(), 1, &u_args);
        JS_FreeValue(ctx, raw);
        return ur;
    }
    return raw;
}

@c fn qjs_ib_doc_body_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = ibGetArg(argc, argv, 0);
    if (jsIsNull(val) || jsIsUndefined(val)) {
        return ibThrowDomEx(ctx, "Failed to set the 'body' property on 'Document': The new body element is of an invalid type.", "HierarchyRequestError");
    }
    if (!ibIsObj(val)) {
        return webidlThrowTypeError(ctx, "Failed to set the 'body' property on 'Document': Failed to convert value to 'HTMLElement'.");
    }
    const nt_v = JS_GetPropertyStr(ctx, val, "nodeType");
    const nt_undef = jsIsUndefined(nt_v);
    let nt: i32 = 0;
    if (!nt_undef) * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt_undef || nt != 1) {
        return webidlThrowTypeError(ctx, "Failed to set the 'body' property on 'Document': Failed to convert value to 'HTMLElement'.");
    }
    const alloc = std.heap.c_allocator;
    const tag = ibGetLowerTag(ctx, alloc, val) catch return jsException();
    defer unsafe { alloc.free(tag); }
    if (!std.mem.eql(u8, tag, "body") && !std.mem.eql(u8, tag, "frameset")) {
        return ibThrowDomEx(ctx, "Failed to set the 'body' property on 'Document': The new body element is of an invalid type.", "HierarchyRequestError");
    }
    const current = JS_GetPropertyStr(ctx, this_val, "body");
    defer JS_FreeValue(ctx, current);
    if (current.tag == val.tag && current.u.uint64 == val.u.uint64) return jsUndefined();
    const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
    defer JS_FreeValue(ctx, de);
    if (!jsToBool(ctx, de)) {
        return ibThrowDomEx(ctx, "Failed to set the 'body' property on 'Document': No documentElement.", "HierarchyRequestError");
    }
    const cur_par = JS_GetPropertyStr(ctx, current, "parentNode");
    const same_par = ibIsObj(current) && cur_par.tag == de.tag && cur_par.u.uint64 == de.u.uint64;
    JS_FreeValue(ctx, cur_par);
    if (same_par) {
        const rep = JS_GetPropertyStr(ctx, de, "replaceChild");
        if (JS_IsFunction(ctx, rep)) {
            let args: [2]JSValue = [val, current];
            const r = JS_Call(ctx, rep, de, 2, &args);
            JS_FreeValue(ctx, rep);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
            return jsUndefined();
        }
        JS_FreeValue(ctx, rep);
    } else {
        const app = JS_GetPropertyStr(ctx, de, "appendChild");
        if (JS_IsFunction(ctx, app)) {
            let args: [1]JSValue = [val];
            const r = JS_Call(ctx, app, de, 1, &args);
            JS_FreeValue(ctx, app);
            if (jsIsException(r)) return r;
            JS_FreeValue(ctx, r);
            return jsUndefined();
        }
        JS_FreeValue(ctx, app);
    }
    return jsUndefined();
}

@c fn qjs_ib_dt_next_sib_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const cur = unsafe { func_data[0] };
    if (!jsIsUndefined(cur)) return JS_DupValue(ctx, cur);
    const doc_ref = unsafe { func_data[1] };
    const de = JS_GetPropertyStr(ctx, doc_ref, "documentElement");
    if (jsToBool(ctx, de)) return de;
    JS_FreeValue(ctx, de);
    return jsNull();
}

@c fn qjs_ib_dt_next_sib_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    unsafe {
        JS_FreeValue(ctx, func_data[0]);
        func_data[0] = JS_DupValue(ctx, ibGetArg(argc, argv, 0));
    }
    return jsUndefined();
}

@c fn qjs_ib_doc_doctype_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const orig_get = unsafe { func_data[0] };
    const dt = JS_Call(ctx, orig_get, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
    if (jsIsException(dt)) return dt;
    if (!ibIsObj(dt)) {
        JS_FreeValue(ctx, dt);
        return jsNull();
    }
    const dname = JS_GetPropertyStr(ctx, dt, "name");
    const has_name = jsToBool(ctx, dname);
    if (!has_name) {
        JS_FreeValue(ctx, dname);
        JS_FreeValue(ctx, dt);
        return jsNull();
    }
    const norm_flag = JS_GetPropertyStr(ctx, dt, "_capsurfDtNormalized");
    if (!jsToBool(ctx, norm_flag)) {
        unsafe { * = JS_SetPropertyStr(ctx, dt, "_capsurfDtNormalized", jsBool(true)); }
        const nt = JS_GetPropertyStr(ctx, dt, "nodeType");
        if (!ibIsNum(nt)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, dt, "nodeType", jsInt(10), IB_PROP_C_W); }
        }
        JS_FreeValue(ctx, nt);
        const nn = JS_GetPropertyStr(ctx, dt, "nodeName");
        if (!jsToBool(ctx, nn)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, dt, "nodeName", JS_DupValue(ctx, dname), IB_PROP_C_W); }
        }
        JS_FreeValue(ctx, nn);
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, dt, "parentNode", JS_DupValue(ctx, this_val), IB_PROP_C_W);
            * = JS_DefinePropertyValueStr(ctx, dt, "ownerDocument", JS_DupValue(ctx, this_val), IB_PROP_C_W);
            * = JS_DefinePropertyValueStr(ctx, dt, "previousSibling", jsNull(), IB_PROP_C_W);
        }
        const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
        let ns_init = if (jsToBool(ctx, de)) de else jsNull();
        if (jsIsNull(ns_init)) JS_FreeValue(ctx, de);
        let ns_data: [2]JSValue = [ns_init, this_val];
        const g = JS_NewCFunctionData2(ctx, qjs_ib_dt_next_sib_get, "get nextSibling", 0, 0, 2, &ns_data);
        const s = JS_NewCFunctionData2(ctx, qjs_ib_dt_next_sib_set, "set nextSibling", 1, 0, 2, &ns_data);
        ibDefineGetSet(ctx, dt, "nextSibling", g, s, JS_PROP_CONFIGURABLE);
        JS_FreeValue(ctx, ns_init);
    }
    JS_FreeValue(ctx, norm_flag);
    JS_FreeValue(ctx, dname);
    return dt;
}

@c fn qjs_ib_doc_first_child_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (jsToBool(ctx, JS_GetPropertyStr(ctx, this_val, "_isJsDocument"))) {
        const kids = JS_GetPropertyStr(ctx, this_val, "_children");
        defer JS_FreeValue(ctx, kids);
        if (ibGetArrayLen(ctx, kids) > 0) {
            return JS_GetPropertyUint32(ctx, kids, 0);
        }
        return jsNull();
    }
    const orig_get = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig_get)) {
        const orig = JS_Call(ctx, orig_get, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
        if (jsIsException(orig) || jsToBool(ctx, orig)) return orig;
        JS_FreeValue(ctx, orig);
        return jsNull();
    }
    const dt = JS_GetPropertyStr(ctx, this_val, "doctype");
    if (jsToBool(ctx, dt)) return dt;
    JS_FreeValue(ctx, dt);
    const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
    if (jsToBool(ctx, de)) return de;
    JS_FreeValue(ctx, de);
    return jsNull();
}

@c fn qjs_ib_doc_last_child_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (jsToBool(ctx, JS_GetPropertyStr(ctx, this_val, "_isJsDocument"))) {
        const kids = JS_GetPropertyStr(ctx, this_val, "_children");
        defer JS_FreeValue(ctx, kids);
        const klen = ibGetArrayLen(ctx, kids);
        if (klen > 0) {
            return JS_GetPropertyUint32(ctx, kids, @as(u32, klen - 1));
        }
        return jsNull();
    }
    const orig_get = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig_get)) {
        const orig = JS_Call(ctx, orig_get, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
        if (jsIsException(orig) || jsToBool(ctx, orig)) return orig;
        JS_FreeValue(ctx, orig);
        return jsNull();
    }
    const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
    if (jsToBool(ctx, de)) return de;
    JS_FreeValue(ctx, de);
    const dt = JS_GetPropertyStr(ctx, this_val, "doctype");
    if (jsToBool(ctx, dt)) return dt;
    JS_FreeValue(ctx, dt);
    return jsNull();
}

@c fn qjs_ib_doc_child_nodes_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    * = func_data;
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const make_nl = JS_GetPropertyStr(ctx, gt, "__capsurf_makeLiveNodeList");
    defer JS_FreeValue(ctx, make_nl);

    const is_js_doc_v = JS_GetPropertyStr(ctx, this_val, "_isJsDocument");
    const is_js_doc = jsToBool(ctx, is_js_doc_v);
    JS_FreeValue(ctx, is_js_doc_v);
    if (is_js_doc) {
        const cached = JS_GetPropertyStr(ctx, this_val, "_childNodesCache");
        if (ibIsObj(cached)) return cached;
        JS_FreeValue(ctx, cached);

        let kids = JS_GetPropertyStr(ctx, this_val, "_children");
        if (!JS_IsArray(kids)) {
            JS_FreeValue(ctx, kids);
            kids = JS_NewArray(ctx);
            * = JS_DefinePropertyValueStr(ctx, this_val, "_children", JS_DupValue(ctx, kids), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
        }
        let args: [1]JSValue = [kids];
        const res = if (JS_IsFunction(ctx, make_nl))
            JS_Call(ctx, make_nl, gt, 1, &args)
        else
            JS_DupValue(ctx, kids);
        JS_FreeValue(ctx, kids);
        if (ibIsObj(res)) {
            * = JS_DefinePropertyValueStr(ctx, this_val, "_childNodesCache", JS_DupValue(ctx, res), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
        }
        return res;
    }

    // Read underlying children directly from __capsurf_nodeChildrenMap or _children
    // instead of calling orig_get (qjs_node_get_child_nodes), which reads
    // _childNodesCache and recurses back into Document.prototype.childNodes.
    let base_arr = jsUndefined();
    const wm = JS_GetPropertyStr(ctx, gt, "__capsurf_nodeChildrenMap");
    if (ibIsObj(wm)) {
        const wm_get = JS_GetPropertyStr(ctx, wm, "get");
        if (JS_IsFunction(ctx, wm_get)) {
            let g_args: [1]JSValue = [this_val];
            const wk = JS_Call(ctx, wm_get, wm, 1, &g_args);
            if (JS_IsArray(wk)) {
                base_arr = wk;
            } else {
                JS_FreeValue(ctx, wk);
            }
        }
        JS_FreeValue(ctx, wm_get);
    }
    JS_FreeValue(ctx, wm);
    if (!JS_IsArray(base_arr)) {
        JS_FreeValue(ctx, base_arr);
        const kids = JS_GetPropertyStr(ctx, this_val, "_children");
        if (JS_IsArray(kids)) {
            base_arr = kids;
        } else {
            JS_FreeValue(ctx, kids);
            base_arr = jsUndefined();
        }
    }

    let arr = JS_NewArray(ctx);
    if (JS_IsArray(base_arr)) {
        const blen = ibGetArrayLen(ctx, base_arr);
        let bi: u32 = 0;
        while (bi < blen) : (bi += 1) {
            const item = JS_GetPropertyUint32(ctx, base_arr, bi);
            * = JS_SetPropertyUint32(ctx, arr, bi, item);
        }
    }
    JS_FreeValue(ctx, base_arr);

    const dt = JS_GetPropertyStr(ctx, this_val, "doctype");
    if (jsToBool(ctx, dt)) {
        const alen = ibGetArrayLen(ctx, arr);
        let has_dt_in_arr = false;
        let ai: u32 = 0;
        while (ai < alen) : (ai += 1) {
            const item = JS_GetPropertyUint32(ctx, arr, ai);
            const matched = ibSameObj(item, dt);
            JS_FreeValue(ctx, item);
            if (matched) {
                has_dt_in_arr = true;
                break;
            }
        }
        let dt_attached = true;
        const dt_norm = JS_GetPropertyStr(ctx, dt, "_capsurfDtNormalized");
        if (jsToBool(ctx, dt_norm)) {
            const dt_pn = JS_GetPropertyStr(ctx, dt, "parentNode");
            dt_attached = ibSameObj(dt_pn, this_val);
            JS_FreeValue(ctx, dt_pn);
        }
        JS_FreeValue(ctx, dt_norm);
        if (!has_dt_in_arr && dt_attached) {
            let insert_idx: u32 = 0;
            const cur_len = ibGetArrayLen(ctx, arr);
            while (insert_idx < cur_len) : (insert_idx += 1) {
                const it = JS_GetPropertyUint32(ctx, arr, insert_idx);
                const nt_v = JS_GetPropertyStr(ctx, it, "nodeType");
                let nt_i: i32 = 0;
                * = JS_ToInt32(ctx, &nt_i, nt_v);
                JS_FreeValue(ctx, nt_v);
                JS_FreeValue(ctx, it);
                if (nt_i == 1) break;
            }
            const sp_fn = JS_GetPropertyStr(ctx, arr, "splice");
            if (JS_IsFunction(ctx, sp_fn)) {
                let s_args: [3]JSValue = [jsInt(@as(i32, @intCast(insert_idx))), jsInt(0), dt];
                const sr = JS_Call(ctx, sp_fn, arr, 3, &s_args);
                JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, sp_fn);
        }
    }
    JS_FreeValue(ctx, dt);
    if (!JS_IsFunction(ctx, make_nl)) return arr;
    let n_args: [1]JSValue = [arr];
    const res = JS_Call(ctx, make_nl, gt, 1, &n_args);
    JS_FreeValue(ctx, arr);
    return res;
}

@c fn qjs_ib_doc_compat_mode_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const alloc = std.heap.c_allocator;

    if (ibIsObj(this_val)) {
        let ct = JS_GetPropertyStr(ctx, this_val, "_contentType");
        if (!jsToBool(ctx, ct)) {
            JS_FreeValue(ctx, ct);
            ct = JS_GetPropertyStr(ctx, this_val, "contentType");
        }
        if (jsToBool(ctx, ct)) {
            if (ct_s := ibToOwnedSlice(ctx, alloc, ct) catch null) {
                const is_html = ibAsciiEqlIgnoreCase(ct_s, "text/html");
                unsafe { alloc.free(ct_s); }
                if (!is_html) {
                    JS_FreeValue(ctx, ct);
                    return jsNewString(ctx, "CSS1Compat");
                }
            }
        }
        JS_FreeValue(ctx, ct);

        let url = JS_GetPropertyStr(ctx, this_val, "URL");
        if (!jsToBool(ctx, url)) {
            JS_FreeValue(ctx, url);
            url = JS_GetPropertyStr(ctx, this_val, "documentURI");
        }
        if (!jsToBool(ctx, url)) {
            JS_FreeValue(ctx, url);
            const gdoc = JS_GetPropertyStr(ctx, gt, "document");
            if (this_val.tag == gdoc.tag && this_val.u.uint64 == gdoc.u.uint64) {
                const gloc = JS_GetPropertyStr(ctx, gt, "location");
                if (ibIsObj(gloc)) {
                    url = JS_GetPropertyStr(ctx, gloc, "href");
                }
                JS_FreeValue(ctx, gloc);
            }
            JS_FreeValue(ctx, gdoc);
        }
        if (jsToBool(ctx, url)) {
            if (u_s := ibToOwnedSlice(ctx, alloc, url) catch null) {
                let path: []const u8 = u_s;
                if (q := ibIndexOfByte(path, '?')) path = path[0..q];
                if (h := ibIndexOfByte(path, '#')) path = path[0..h];
                const is_xml_ext = ibEndsWithIgnoreCase(path, ".xhtml") ||
                    ibEndsWithIgnoreCase(path, ".xht") ||
                    ibEndsWithIgnoreCase(path, ".xml") ||
                    ibEndsWithIgnoreCase(path, ".svg");
                unsafe { alloc.free(u_s); }
                if (is_xml_ext) {
                    JS_FreeValue(ctx, url);
                    return jsNewString(ctx, "CSS1Compat");
                }
            }
        }
        JS_FreeValue(ctx, url);
    }
    const orig_get = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig_get)) {
        return JS_Call(ctx, orig_get, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
    }
    return jsNewString(ctx, "CSS1Compat");
}

@c fn qjs_ib_create_raw_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    let doc = ibGetArg(argc, argv, 0);
    if (!jsToBool(ctx, doc)) {
        doc = JS_GetPropertyStr(ctx, gt, "document");
    } else {
        doc = JS_DupValue(ctx, doc);
    }
    defer JS_FreeValue(ctx, doc);
    if (!ibIsObj(doc)) return jsNull();

    const orig_ce = unsafe { func_data[0] };
    const tag_name = ibGetArg(argc, argv, 1);
    let c_args: [1]JSValue = [tag_name];
    let el = JS_Call(ctx, orig_ce, doc, 1, &c_args);
    if (jsIsException(el)) return el;
    if (jsToBool(ctx, el)) {
        const alloc = std.heap.c_allocator;
        const ct = JS_GetPropertyStr(ctx, doc, "contentType");
        let is_html_doc = !jsToBool(ctx, ct);
        if (!is_html_doc) {
            if (ct_s := ibToOwnedSlice(ctx, alloc, ct) catch null) {
                is_html_doc = std.mem.eql(u8, ct_s, "text/html");
                unsafe { alloc.free(ct_s); }
            }
        }
        JS_FreeValue(ctx, ct);

        const raw_tag = ibToOwnedSlice(ctx, alloc, tag_name) catch "";
        defer if (raw_tag.len > 0) unsafe { alloc.free(raw_tag); }

        if (is_html_doc) {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, el, "_namespaceURI", jsNewString(ctx, IB_HTML_NS), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "namespaceURI", jsNewString(ctx, IB_HTML_NS), IB_PROP_C_W);
            }
            const lower_tag = ibAsciiLowerAlloc(alloc, raw_tag) catch "";
            defer if (lower_tag.len > 0) unsafe { alloc.free(lower_tag); }
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, el, "_qname", jsNewString(ctx, lower_tag), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_localNameOverride", jsNewString(ctx, lower_tag), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_prefix", jsNull(), IB_PROP_C_W);
            }
        } else {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, el, "_namespaceURI", jsNull(), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "namespaceURI", jsNull(), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_qname", jsNewString(ctx, raw_tag), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_localNameOverride", jsNewString(ctx, raw_tag), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_prefix", jsNull(), IB_PROP_C_W);
            }
        }
        const up_fn = JS_GetPropertyStr(ctx, gt, "upgradeElement");
        if (JS_IsFunction(ctx, up_fn)) {
            let u_args: [1]JSValue = [el];
            const ur = JS_Call(ctx, up_fn, jsUndefined(), 1, &u_args);
            JS_FreeValue(ctx, el);
            el = ur;
        }
        JS_FreeValue(ctx, up_fn);
    }
    return el;
}

fn ibIsValidElementLocalName(s: []const u8): bool {
    if (s.len == 0) return false;
    let view = std.unicode.Utf8View.init(s) catch return false;
    let it = view.iterator();
    const first = it.nextCodepoint() orelse return false;
    const is_ascii_alpha = (first >= 'a' && first <= 'z') || (first >= 'A' && first <= 'Z');
    const is_other_start = first == '_' || first == ':' || first >= 0x80;
    if (!is_ascii_alpha && !is_other_start) return false;
    if (is_ascii_alpha) {
        while (cp := it.nextCodepoint()) {
            if (cp == 0 || cp == '\t' || cp == '\n' || cp == 0x0C || cp == '\r' || cp == ' ' || cp == '/' || cp == '>') return false;
        }
    } else {
        while (cp := it.nextCodepoint()) {
            const ok = (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || (cp >= '0' && cp <= '9') || cp == '-' || cp == '.' || cp == ':' || cp == '_' || cp >= 0x80;
            if (!ok) return false;
        }
    }
    return true;
}

@c fn qjs_ib_frame_element_has_instance(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (argc < 1) return jsBool(false);
    const inst = unsafe { argv[0] };
    if (!ibIsObj(inst)) return jsBool(false);
    const dv = unsafe { func_data[0] };
    const gt_el_proto = unsafe { func_data[1] };

    const proto = JS_GetPropertyStr(ctx, this_val, "prototype");
    if (ibIsObj(proto)) {
        let cur = JS_GetPrototype(ctx, inst);
        while (ibIsObj(cur)) {
            if (cur.tag == proto.tag && cur.u.uint64 == proto.u.uint64) {
                JS_FreeValue(ctx, cur);
                JS_FreeValue(ctx, proto);
                return jsBool(true);
            }
            const next = JS_GetPrototype(ctx, cur);
            JS_FreeValue(ctx, cur);
            cur = next;
        }
        JS_FreeValue(ctx, cur);
    }
    JS_FreeValue(ctx, proto);

    const od = JS_GetPropertyStr(ctx, inst, "ownerDocument");
    if (ibIsObj(od)) {
        const od_dv = JS_GetPropertyStr(ctx, od, "defaultView");
        const same_dv = ibIsObj(od_dv) && od_dv.tag == dv.tag && od_dv.u.uint64 == dv.u.uint64;
        JS_FreeValue(ctx, od_dv);
        if (same_dv && ibIsObj(gt_el_proto) && ibIsInstanceOf(ctx, gt_el_proto, inst)) {
            JS_FreeValue(ctx, od);
            return jsBool(true);
        }
    }
    JS_FreeValue(ctx, od);
    return jsBool(false);
}

fn ibPatchRealmCtorHasInstance(ctx: *JSContext, gt: JSValue, dv: JSValue, ctor_name: [*:0]const u8) {
    const dv_ctor = JS_GetPropertyStr(ctx, dv, ctor_name);
    defer JS_FreeValue(ctx, dv_ctor);
    const gt_ctor = JS_GetPropertyStr(ctx, gt, ctor_name);
    defer JS_FreeValue(ctx, gt_ctor);
    if (!JS_IsFunction(ctx, dv_ctor) || (dv_ctor.tag == gt_ctor.tag && dv_ctor.u.uint64 == gt_ctor.u.uint64)) return;

    const patched = JS_GetPropertyStr(ctx, dv_ctor, "__capsurfHasInstance");
    const is_patched = jsToBool(ctx, patched);
    JS_FreeValue(ctx, patched);
    if (is_patched) return;

    const sym_ctor = JS_GetPropertyStr(ctx, gt, "Symbol");
    const hi_sym = if (ibIsObj(sym_ctor) || JS_IsFunction(ctx, sym_ctor)) JS_GetPropertyStr(ctx, sym_ctor, "hasInstance") else jsUndefined();
    JS_FreeValue(ctx, sym_ctor);
    if (!jsIsUndefined(hi_sym)) {
        const gt_proto = JS_GetPropertyStr(ctx, gt_ctor, "prototype");
        let hi_data: [2]JSValue = [dv, gt_proto];
        const hi_fn = JS_NewCFunctionData2(ctx, qjs_ib_frame_element_has_instance, "Symbol.hasInstance", 1, 0, 2, unsafe { &hi_data });
        const hi_atom = JS_ValueToAtom(ctx, hi_sym);
        unsafe {
            * = JS_DefinePropertyValue(ctx, dv_ctor, hi_atom, hi_fn, JS_PROP_CONFIGURABLE);
            * = JS_DefinePropertyValueStr(ctx, dv_ctor, "__capsurfHasInstance", jsBool(true), JS_PROP_CONFIGURABLE);
        }
        JS_FreeAtom(ctx, hi_atom);
        JS_FreeValue(ctx, gt_proto);
    }
    JS_FreeValue(ctx, hi_sym);
}

fn ibApplyRealmElementProto(ctx: *JSContext, gt: JSValue, doc: JSValue, el: JSValue, set_proto_directly: bool) {
    if (!ibIsObj(doc) || !ibIsObj(el)) return;
    const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
    defer JS_FreeValue(ctx, dv);
    if (!ibIsObj(dv) || (dv.tag == gt.tag && dv.u.uint64 == gt.u.uint64)) return;

    const dv_el = JS_GetPropertyStr(ctx, dv, "Element");
    defer JS_FreeValue(ctx, dv_el);
    const gt_el = JS_GetPropertyStr(ctx, gt, "Element");
    defer JS_FreeValue(ctx, gt_el);
    if (!JS_IsFunction(ctx, dv_el) || (dv_el.tag == gt_el.tag && dv_el.u.uint64 == gt_el.u.uint64)) return;

    if (set_proto_directly) {
        const dv_proto = JS_GetPropertyStr(ctx, dv_el, "prototype");
        if (ibIsObj(dv_proto)) {
            unsafe { * = JS_SetPrototype(ctx, el, dv_proto); }
        }
        JS_FreeValue(ctx, dv_proto);
    }

    ibPatchRealmCtorHasInstance(ctx, gt, dv, "Element");
    ibPatchRealmCtorHasInstance(ctx, gt, dv, "Node");
}

@c fn qjs_ib_doc_create_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createElement' on 'Document': 1 argument required, but only 0 present.");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const orig_ce = unsafe { func_data[0] };
    const up_set = unsafe { func_data[1] };

    const tag_name = ibGetArg(argc, argv, 0);
    const options = ibGetArg(argc, argv, 1);
    const alloc = std.heap.c_allocator;
    const raw_tag = ibToOwnedSlice(ctx, alloc, tag_name) catch return jsException();
    defer unsafe { alloc.free(raw_tag); }

    let is_html_doc = false;
    let is_xhtml_doc = false;
    const ih_v = JS_GetPropertyStr(ctx, this_val, "_isHtml");
    if (!jsIsUndefined(ih_v)) {
        is_html_doc = jsToBool(ctx, ih_v);
    } else {
        const ct = JS_GetPropertyStr(ctx, this_val, "contentType");
        is_html_doc = !jsToBool(ctx, ct);
        JS_FreeValue(ctx, ct);
    }
    if (!is_html_doc) {
        const ct = JS_GetPropertyStr(ctx, this_val, "contentType");
        if (ct_s := ibToOwnedSlice(ctx, alloc, ct) catch null) {
            is_html_doc = std.mem.eql(u8, ct_s, "text/html");
            is_xhtml_doc = std.mem.eql(u8, ct_s, "application/xhtml+xml");
            unsafe { alloc.free(ct_s); }
        }
        JS_FreeValue(ctx, ct);
    }
    const inert_v = JS_GetPropertyStr(ctx, this_val, "_isInertTemplateDocument");
    const tpl_v = JS_GetPropertyStr(ctx, this_val, "_isTemplateDoc");
    const is_inert_tpl = jsToBool(ctx, inert_v) || jsToBool(ctx, tpl_v);
    JS_FreeValue(ctx, inert_v);
    JS_FreeValue(ctx, tpl_v);
    if (!is_html_doc && !is_xhtml_doc && jsIsUndefined(ih_v) && is_inert_tpl) {
        is_html_doc = true;
    }
    JS_FreeValue(ctx, ih_v);

    if (!ibIsValidElementLocalName(raw_tag)) {
        let msg = OwnedBytes.init(alloc);
        msg.appendSlice("Failed to execute 'createElement' on 'Document': The tag name provided ('") catch {};
        msg.appendSlice(raw_tag) catch {};
        msg.appendSlice("') is not a valid name.") catch {};
        return ibThrowDomExForDoc(ctx, this_val, msg.asSlice(), "InvalidCharacterError");
    }

    let c_args: [1]JSValue = [tag_name];
    let el = JS_Call(ctx, orig_ce, this_val, 1, &c_args);
    if (jsIsException(el)) return el;
    const gdoc = JS_GetPropertyStr(ctx, gt, "document");
    defer JS_FreeValue(ctx, gdoc);
    if (!jsToBool(ctx, el) && ibIsObj(this_val) && !(this_val.tag == gdoc.tag && this_val.u.uint64 == gdoc.u.uint64) && ibIsObj(gdoc)) {
        JS_FreeValue(ctx, el);
        el = JS_Call(ctx, orig_ce, gdoc, 1, &c_args);
        if (jsIsException(el)) return el;
    }
    if (jsToBool(ctx, el) && ibIsObj(this_val) && !(this_val.tag == gdoc.tag && this_val.u.uint64 == gdoc.u.uint64)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, el, "ownerDocument", JS_DupValue(ctx, this_val), IB_PROP_C_W); }
    }

    const lower_tag = ibAsciiLowerAlloc(alloc, raw_tag) catch return jsException();
    defer unsafe { alloc.free(lower_tag); }

    let is_xml_non_html_ns = false;
    if (ibIsObj(el)) {
        if (is_html_doc) {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, el, "_namespaceURI", jsNewString(ctx, IB_HTML_NS), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "namespaceURI", jsNewString(ctx, IB_HTML_NS), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_qname", jsNewString(ctx, lower_tag), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_localNameOverride", jsNewString(ctx, lower_tag), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_prefix", jsNull(), IB_PROP_C_W);
            }
        } else {
            const cens = JS_GetPropertyStr(ctx, this_val, "_createElementNs");
            let use_html_ns = is_xhtml_doc;
            if (!use_html_ns && ibIsStr(cens)) {
                if (cs := ibToOwnedSlice(ctx, alloc, cens) catch null) {
                    use_html_ns = std.mem.eql(u8, cs, IB_HTML_NS);
                    unsafe { alloc.free(cs); }
                }
            }
            JS_FreeValue(ctx, cens);
            const xml_ns = if (use_html_ns) jsNewString(ctx, IB_HTML_NS) else jsNull();
            is_xml_non_html_ns = !use_html_ns;
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, el, "_namespaceURI", JS_DupValue(ctx, xml_ns), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_prefix", jsNull(), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_qname", jsNewString(ctx, raw_tag), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_viaNS", jsBool(false), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_xmlOwned", jsBool(true), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_localNameOverride", jsNewString(ctx, raw_tag), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "namespaceURI", xml_ns, IB_PROP_C_W);
            }
        }

        let is_opt = jsNull();
        let has_opt_cer = false;
        let opt_cer = jsNull();
        defer JS_FreeValue(ctx, opt_cer);
        if (ibIsObj(options)) {
            const ov = JS_GetPropertyStr(ctx, options, "is");
            if (!jsIsUndefined(ov) && !jsIsNull(ov)) {
                if (os := ibToOwnedSlice(ctx, alloc, ov) catch null) {
                    JS_FreeValue(ctx, is_opt);
                    is_opt = jsNewString(ctx, os);
                    unsafe { alloc.free(os); }
                }
            }
            JS_FreeValue(ctx, ov);

            const cer_v = JS_GetPropertyStr(ctx, options, "customElementRegistry");
            if (jsIsException(cer_v)) {
                JS_FreeValue(ctx, is_opt);
                JS_FreeValue(ctx, el);
                return cer_v;
            }
            if (!jsIsUndefined(cer_v)) {
                if (jsIsNull(cer_v)) {
                    has_opt_cer = true;
                    opt_cer = jsNull();
                } else if (!ibIsObj(cer_v)) {
                    JS_FreeValue(ctx, cer_v);
                    JS_FreeValue(ctx, is_opt);
                    JS_FreeValue(ctx, el);
                    return webidlThrowTypeError(ctx, "Failed to execute 'createElement' on 'Document': Failed to read the 'customElementRegistry' property from 'ElementCreationOptions': Failed to convert value to 'CustomElementRegistry'.");
                } else {
                    const cer_ctor = JS_GetPropertyStr(ctx, gt, "CustomElementRegistry");
                    const cer_proto = JS_GetPropertyStr(ctx, cer_ctor, "prototype");
                    const is_cer_inst = ibIsInstanceOf(ctx, cer_proto, cer_v);
                    JS_FreeValue(ctx, cer_proto);
                    JS_FreeValue(ctx, cer_ctor);
                    if (!is_cer_inst) {
                        JS_FreeValue(ctx, cer_v);
                        JS_FreeValue(ctx, is_opt);
                        JS_FreeValue(ctx, el);
                        return webidlThrowTypeError(ctx, "Failed to execute 'createElement' on 'Document': Failed to read the 'customElementRegistry' property from 'ElementCreationOptions': Failed to convert value to 'CustomElementRegistry'.");
                    }
                    has_opt_cer = true;
                    opt_cer = JS_DupValue(ctx, cer_v);
                }
            }
            JS_FreeValue(ctx, cer_v);
        }
        if (has_opt_cer) {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, el, "_hasCustomElementRegistry", jsBool(true), IB_PROP_C_W);
                * = JS_DefinePropertyValueStr(ctx, el, "_customElementRegistry", JS_DupValue(ctx, opt_cer), IB_PROP_C_W);
            }
        } else {
            let doc_cer = JS_GetPropertyStr(ctx, this_val, "customElementRegistry");
            if (jsIsException(doc_cer)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                doc_cer = jsUndefined();
            }
            if (ibIsObj(doc_cer)) {
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, el, "_hasCustomElementRegistry", jsBool(true), IB_PROP_C_W);
                    * = JS_DefinePropertyValueStr(ctx, el, "_customElementRegistry", doc_cer, IB_PROP_C_W);
                }
            } else {
                const is_explicit_null = jsIsNull(doc_cer);
                JS_FreeValue(ctx, doc_cer);
                if (!is_explicit_null) {
                    const fallback_cer = ibResolveDocCeRegistry(ctx, this_val);
                    if (ibIsObj(fallback_cer)) {
                        unsafe {
                            * = JS_DefinePropertyValueStr(ctx, el, "_hasCustomElementRegistry", jsBool(true), IB_PROP_C_W);
                            * = JS_DefinePropertyValueStr(ctx, el, "_customElementRegistry", fallback_cer, IB_PROP_C_W);
                        }
                    } else {
                        JS_FreeValue(ctx, fallback_cer);
                    }
                }
            }
        }
        const has_hyphen = std.mem.indexOfScalar(u8, lower_tag, '-') != null;
        unsafe { * = JS_DefinePropertyValueStr(ctx, el, "_isValue", if (!has_hyphen) JS_DupValue(ctx, is_opt) else jsNull(), IB_PROP_C_W); }

        const get_def = JS_GetPropertyStr(ctx, gt, "__capsurf_getCustomElementDefinition");
        const ce_reg = if (has_opt_cer) JS_DupValue(ctx, opt_cer) else ibResolveDocCeRegistry(ctx, this_val);
        let skip_ce_lookup = has_opt_cer && jsIsNull(ce_reg);
        if (!has_opt_cer && !ibIsObj(ce_reg)) {
            const g_doc = JS_GetPropertyStr(ctx, gt, "document");
            if (this_val.tag != g_doc.tag || this_val.u.uint64 != g_doc.u.uint64) {
                skip_ce_lookup = true;
            }
            JS_FreeValue(ctx, g_doc);
        }
        let def = jsNull();
        if (is_html_doc && !is_inert_tpl && !skip_ce_lookup && JS_IsFunction(ctx, get_def)) {
            if (!jsIsNull(is_opt) && !has_hyphen) {
                let ed = jsNull();
                if (ibIsObj(ce_reg)) {
                    let d_args: [2]JSValue = [is_opt, ce_reg];
                    ed = JS_Call(ctx, get_def, jsUndefined(), 2, &d_args);
                } else {
                    let d_args: [1]JSValue = [is_opt];
                    ed = JS_Call(ctx, get_def, jsUndefined(), 1, &d_args);
                }
                if (!jsIsException(ed) && ibIsObj(ed)) {
                    const ext_v = JS_GetPropertyStr(ctx, ed, "extendsTag");
                    if (ibIsStr(ext_v)) {
                        if (es := ibToOwnedSlice(ctx, alloc, ext_v) catch null) {
                            if (std.mem.eql(u8, es, lower_tag)) {
                                JS_FreeValue(ctx, def);
                                def = JS_DupValue(ctx, ed);
                            }
                            unsafe { alloc.free(es); }
                        }
                    }
                    JS_FreeValue(ctx, ext_v);
                }
                JS_FreeValue(ctx, ed);
            }
            if (!ibIsObj(def)) {
                const lt_v = jsNewString(ctx, lower_tag);
                let ad = jsNull();
                if (ibIsObj(ce_reg)) {
                    let d_args: [2]JSValue = [lt_v, ce_reg];
                    ad = JS_Call(ctx, get_def, jsUndefined(), 2, &d_args);
                } else {
                    let d_args: [1]JSValue = [lt_v];
                    ad = JS_Call(ctx, get_def, jsUndefined(), 1, &d_args);
                }
                JS_FreeValue(ctx, lt_v);
                if (!jsIsException(ad) && ibIsObj(ad)) {
                    const ext_v = JS_GetPropertyStr(ctx, ad, "extendsTag");
                    if (!jsToBool(ctx, ext_v)) {
                        JS_FreeValue(ctx, def);
                        def = JS_DupValue(ctx, ad);
                    }
                    JS_FreeValue(ctx, ext_v);
                }
                JS_FreeValue(ctx, ad);
            }
        }
        JS_FreeValue(ctx, ce_reg);
        JS_FreeValue(ctx, get_def);
        JS_FreeValue(ctx, is_opt);

        if (ibIsObj(def)) {
            const ce_ctor = JS_GetPropertyStr(ctx, def, "constructor");
            if (JS_IsFunction(ctx, ce_ctor)) {
                const ce_proto = JS_GetPropertyStr(ctx, ce_ctor, "prototype");
                if (!ibIsInstanceOf(ctx, ce_proto, el)) {
                    ibWeakSetAdd(ctx, up_set, el);
                    const up_ce = JS_GetPropertyStr(ctx, gt, "upgradeCustomElement");
                    if (JS_IsFunction(ctx, up_ce)) {
                        const opts = JS_NewObject(ctx);
                        unsafe { * = JS_SetPropertyStr(ctx, opts, "tagName", JS_GetPropertyStr(ctx, def, "name")); }
                        if (ibIsObj(this_val) && std.mem.indexOfScalar(u8, lower_tag, '-') != null) {
                            unsafe {
                                * = JS_SetPropertyStr(ctx, opts, "checkCreateElementInvariants", jsBool(true));
                                * = JS_SetPropertyStr(ctx, opts, "ownerDocument", JS_DupValue(ctx, this_val));
                            }
                        }
                        let uc_args: [3]JSValue = [el, ce_ctor, opts];
                        const ur = JS_Call(ctx, up_ce, jsUndefined(), 3, &uc_args);
                        JS_FreeValue(ctx, ur);
                        JS_FreeValue(ctx, opts);
                    } else {
                        unsafe { * = JS_SetPrototype(ctx, el, ce_proto); }
                        const hel = JS_GetPropertyStr(ctx, gt, "HTMLElement");
                        if (ibIsObj(hel) || JS_IsFunction(ctx, hel)) {
                            unsafe { * = JS_SetPropertyStr(ctx, hel, "_upgradeTarget", JS_DupValue(ctx, el)); }
                        }
                        const cr = JS_CallConstructor(ctx, ce_ctor, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
                        if (jsIsException(cr)) {
                            const exc = JS_GetException(ctx);
                            JS_FreeValue(ctx, exc);
                        } else {
                            JS_FreeValue(ctx, cr);
                        }
                        if (ibIsObj(hel) || JS_IsFunction(ctx, hel)) {
                            unsafe { * = JS_SetPropertyStr(ctx, hel, "_upgradeTarget", jsNull()); }
                        }
                        JS_FreeValue(ctx, hel);
                    }
                    JS_FreeValue(ctx, up_ce);
                }
                JS_FreeValue(ctx, ce_proto);
            }
            JS_FreeValue(ctx, ce_ctor);
        }
        JS_FreeValue(ctx, def);
    }

    const up_fn = JS_GetPropertyStr(ctx, gt, "upgradeElement");
    if (JS_IsFunction(ctx, up_fn)) {
        let u_args: [1]JSValue = [el];
        const ur = JS_Call(ctx, up_fn, jsUndefined(), 1, &u_args);
        JS_FreeValue(ctx, el);
        el = ur;
    }
    JS_FreeValue(ctx, up_fn);

    ibApplyRealmElementProto(ctx, gt, this_val, el, is_xml_non_html_ns);

    if (is_html_doc && !is_inert_tpl && !is_xml_non_html_ns && ibIsObj(el)) {
        const st_v = JS_GetPropertyStr(ctx, el, "_customElementState");
        if (st_v.tag == JS_TAG_STRING) {
            let slen: usize = 0;
            const scs = JS_ToCStringLen2(ctx, &slen, st_v, 0);
            if (scs != null) {
                const failed = std.mem.eql(u8, unsafe { scs.?[0..slen] }, "failed");
                JS_FreeCString(ctx, scs);
                if (failed) {
                    const dv_fail = if (ibIsObj(this_val)) JS_GetPropertyStr(ctx, this_val, "defaultView") else jsUndefined();
                    const proto_host = if (ibIsObj(dv_fail)) dv_fail else gt;
                    if (std.mem.indexOfScalar(u8, lower_tag, '-') != null) {
                        const unk_ctor = JS_GetPropertyStr(ctx, proto_host, "HTMLUnknownElement");
                        if (ibIsObj(unk_ctor) || JS_IsFunction(ctx, unk_ctor)) {
                            const unk_proto = JS_GetPropertyStr(ctx, unk_ctor, "prototype");
                            if (ibIsObj(unk_proto)) {
                                unsafe { * = JS_SetPrototype(ctx, el, unk_proto); }
                            }
                            JS_FreeValue(ctx, unk_proto);
                        }
                        JS_FreeValue(ctx, unk_ctor);
                    } else {
                        const ctor_name = ibLookupHtmlCtor(lower_tag);
                        const bi_ctor = JS_GetPropertyStr(ctx, proto_host, ctor_name);
                        if (ibIsObj(bi_ctor) || JS_IsFunction(ctx, bi_ctor)) {
                            const bi_proto = JS_GetPropertyStr(ctx, bi_ctor, "prototype");
                            if (ibIsObj(bi_proto)) {
                                unsafe { * = JS_SetPrototype(ctx, el, bi_proto); }
                            }
                            JS_FreeValue(ctx, bi_proto);
                        }
                        JS_FreeValue(ctx, bi_ctor);
                    }
                    JS_FreeValue(ctx, dv_fail);
                }
            }
        }
        JS_FreeValue(ctx, st_v);
    }

    if (jsToBool(ctx, el) && std.mem.eql(u8, lower_tag, "script")) {
        const mfa = JS_GetPropertyStr(ctx, gt, "__capsurf_markScriptForceAsync");
        if (JS_IsFunction(ctx, mfa)) {
            let m_args: [1]JSValue = [el];
            const mr = JS_Call(ctx, mfa, jsUndefined(), 1, &m_args);
            JS_FreeValue(ctx, mr);
        }
        JS_FreeValue(ctx, mfa);
    }
    return el;
}

@c fn qjs_ib_parsed_doc_create_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createElement' on 'Document': 1 argument required, but only 0 present.");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const orig_pd_ce = unsafe { func_data[0] };

    const tag_name = ibGetArg(argc, argv, 0);
    const alloc = std.heap.c_allocator;
    const raw_tag = ibToOwnedSlice(ctx, alloc, tag_name) catch return jsException();
    defer unsafe { alloc.free(raw_tag); }

    if (!ibIsValidElementLocalName(raw_tag)) {
        let msg = OwnedBytes.init(alloc);
        msg.appendSlice("Failed to execute 'createElement' on 'Document': The tag name provided ('") catch {};
        msg.appendSlice(raw_tag) catch {};
        msg.appendSlice("') is not a valid name.") catch {};
        return ibThrowDomExForDoc(ctx, this_val, msg.asSlice(), "InvalidCharacterError");
    }

    let c_args: [1]JSValue = [tag_name];
    const el = JS_Call(ctx, orig_pd_ce, this_val, 1, &c_args);
    if (jsIsException(el) || !ibIsObj(el)) return el;

    let is_html_doc = false;
    let is_xhtml_doc = false;
    const ct = JS_GetPropertyStr(ctx, this_val, "contentType");
    if (ct_s := ibToOwnedSlice(ctx, alloc, ct) catch null) {
        is_html_doc = std.mem.eql(u8, ct_s, "text/html");
        is_xhtml_doc = std.mem.eql(u8, ct_s, "application/xhtml+xml");
        unsafe { alloc.free(ct_s); }
    }
    JS_FreeValue(ctx, ct);

    if (is_html_doc) {
        const lower_tag = ibAsciiLowerAlloc(alloc, raw_tag) catch return jsException();
        defer unsafe { alloc.free(lower_tag); }
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, el, "localName", jsNewString(ctx, lower_tag), JS_PROP_C_W_E);
            * = JS_DefinePropertyValueStr(ctx, el, "prefix", jsNull(), JS_PROP_C_W_E);
            * = JS_SetPropertyStr(ctx, el, "_qname", jsNewString(ctx, lower_tag));
            * = JS_DefinePropertyValueStr(ctx, el, "namespaceURI", jsNewString(ctx, IB_HTML_NS), JS_PROP_C_W_E);
        }
    } else {
        const xml_ns = if (is_xhtml_doc) jsNewString(ctx, IB_HTML_NS) else jsNull();
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, el, "localName", jsNewString(ctx, raw_tag), JS_PROP_C_W_E);
            * = JS_DefinePropertyValueStr(ctx, el, "prefix", jsNull(), JS_PROP_C_W_E);
            * = JS_SetPropertyStr(ctx, el, "_qname", jsNewString(ctx, raw_tag));
            * = JS_DefinePropertyValueStr(ctx, el, "namespaceURI", xml_ns, JS_PROP_C_W_E);
        }
        if (!is_xhtml_doc) {
            const el_ctor = JS_GetPropertyStr(ctx, gt, "Element");
            if (el_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, el_ctor)) {
                const el_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
                if (el_proto.tag == JS_TAG_OBJECT) {
                    * = unsafe { JS_SetPrototype(ctx, el, el_proto) };
                }
                JS_FreeValue(ctx, el_proto);
            }
            JS_FreeValue(ctx, el_ctor);
        }
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, el, "ownerDocument", JS_DupValue(ctx, this_val), IB_PROP_C_W); }
    ibApplyRealmElementProto(ctx, gt, this_val, el, false);
    return el;
}

@c fn qjs_ib_doc_create_doc_fragment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const is_js_doc_v = JS_GetPropertyStr(ctx, this_val, "_isJsDocument");
    const is_js_doc = jsToBool(ctx, is_js_doc_v);
    JS_FreeValue(ctx, is_js_doc_v);
    if (is_js_doc) {
        const df_ctor = JS_GetPropertyStr(ctx, gt, "DocumentFragment");
        defer JS_FreeValue(ctx, df_ctor);
        if (JS_IsFunction(ctx, df_ctor)) {
            const frag = JS_CallConstructor(ctx, df_ctor, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
            if (!jsIsException(frag) && ibIsObj(frag)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, frag, "ownerDocument", JS_DupValue(ctx, this_val), IB_PROP_C_W); }
            }
            return frag;
        }
    }
    const orig_fn = unsafe { func_data[0] };
    const frag = JS_Call(ctx, orig_fn, this_val, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
    if (jsIsException(frag)) return frag;
    const gdoc = JS_GetPropertyStr(ctx, gt, "document");
    defer JS_FreeValue(ctx, gdoc);
    if (!jsToBool(ctx, frag) && ibIsObj(this_val) && !(this_val.tag == gdoc.tag && this_val.u.uint64 == gdoc.u.uint64) && ibIsObj(gdoc)) {
        JS_FreeValue(ctx, frag);
        const f2 = JS_Call(ctx, orig_fn, gdoc, 0, unsafe { @ptrCast(&ib_dummy_argv[0]) });
        if (!jsIsException(f2) && ibIsObj(f2)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, f2, "ownerDocument", JS_DupValue(ctx, this_val), IB_PROP_C_W); }
        }
        return f2;
    }
    if (jsToBool(ctx, frag) && ibIsObj(this_val) && !(this_val.tag == gdoc.tag && this_val.u.uint64 == gdoc.u.uint64)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, frag, "ownerDocument", JS_DupValue(ctx, this_val), IB_PROP_C_W); }
    }
    return frag;
}

@c fn qjs_ib_doc_create_text_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!ibRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createTextNode' on 'Document': 1 argument required, but only 0 present.");
    }
    const alloc = std.heap.c_allocator;
    const s = ibToOwnedSlice(ctx, alloc, unsafe { argv[0] }) catch return jsException();
    const str_val = jsNewString(ctx, s);
    unsafe { alloc.free(s); }
    defer JS_FreeValue(ctx, str_val);

    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const is_js_doc_v = JS_GetPropertyStr(ctx, this_val, "_isJsDocument");
    const is_js_doc = jsToBool(ctx, is_js_doc_v);
    JS_FreeValue(ctx, is_js_doc_v);
    if (is_js_doc) {
        const t_ctor = JS_GetPropertyStr(ctx, gt, "Text");
        defer JS_FreeValue(ctx, t_ctor);
        if (JS_IsFunction(ctx, t_ctor)) {
            let t_args: [1]JSValue = [str_val];
            const tn = JS_CallConstructor(ctx, t_ctor, 1, &t_args);
            if (!jsIsException(tn) && ibIsObj(tn)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, tn, "ownerDocument", JS_DupValue(ctx, this_val), IB_PROP_C_W); }
            }
            return tn;
        }
    }
    const orig_fn = unsafe { func_data[0] };
    let o_args: [1]JSValue = [str_val];
    const tn = JS_Call(ctx, orig_fn, this_val, 1, &o_args);
    if (jsIsException(tn)) return tn;
    const gdoc = JS_GetPropertyStr(ctx, gt, "document");
    defer JS_FreeValue(ctx, gdoc);
    if (!jsToBool(ctx, tn) && ibIsObj(this_val) && !(this_val.tag == gdoc.tag && this_val.u.uint64 == gdoc.u.uint64) && ibIsObj(gdoc)) {
        JS_FreeValue(ctx, tn);
        const t2 = JS_Call(ctx, orig_fn, gdoc, 1, &o_args);
        if (!jsIsException(t2) && ibIsObj(t2)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, t2, "ownerDocument", JS_DupValue(ctx, this_val), IB_PROP_C_W); }
        }
        return t2;
    }
    if (jsToBool(ctx, tn) && ibIsObj(this_val) && !(this_val.tag == gdoc.tag && this_val.u.uint64 == gdoc.u.uint64)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, tn, "ownerDocument", JS_DupValue(ctx, this_val), IB_PROP_C_W); }
    }
    return tn;
}

@c fn qjs_ib_undef_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn qjs_ib_nt_nv_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const nt = ibGetNodeType(ctx, this_val);
    if (nt == 3 || nt == 4 || nt == 8) {
        return JS_GetPropertyStr(ctx, this_val, "data");
    }
    return jsNull();
}

@c fn qjs_ib_nt_nv_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const nt = ibGetNodeType(ctx, this_val);
    if (nt == 3 || nt == 4 || nt == 8) {
        const v = ibGetArg(argc, argv, 0);
        if (jsIsNull(v) || jsIsUndefined(v)) {
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "data", jsNewString(ctx, "")); }
        } else {
            const alloc = std.heap.c_allocator;
            const s = ibToOwnedSlice(ctx, alloc, v) catch return jsException();
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "data", jsNewString(ctx, s)); }
            unsafe { alloc.free(s); }
        }
    }
    return jsUndefined();
}

@c fn qjs_ib_text_has_instance(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsBool(false);
    const inst = unsafe { argv[0] };
    if (!ibIsObj(inst)) return jsBool(false);

    const proto = JS_GetPropertyStr(ctx, this_val, "prototype");
    if (ibIsObj(proto)) {
        let cur = JS_GetPrototype(ctx, inst);
        while (ibIsObj(cur)) {
            if (cur.tag == proto.tag && cur.u.uint64 == proto.u.uint64) {
                JS_FreeValue(ctx, cur);
                JS_FreeValue(ctx, proto);
                return jsBool(true);
            }
            const next = JS_GetPrototype(ctx, cur);
            JS_FreeValue(ctx, cur);
            cur = next;
        }
        JS_FreeValue(ctx, cur);
    }
    JS_FreeValue(ctx, proto);

    if (ibGetNodeType(ctx, inst) == 3) return jsBool(true);
    return jsBool(false);
}

fn ibPatchNativeTextProto(ctx: *JSContext, global: JSValue, doc_proto: JSValue) {
    const gdoc = JS_GetPropertyStr(ctx, global, "document");
    const text_ctor = JS_GetPropertyStr(ctx, global, "Text");
    defer JS_FreeValue(ctx, gdoc);
    defer JS_FreeValue(ctx, text_ctor);
    if (!ibIsObj(text_ctor) && !JS_IsFunction(ctx, text_ctor)) return;

    const patched_hi = JS_GetPropertyStr(ctx, text_ctor, "__capsurfHasInstance");
    const is_patched_hi = jsToBool(ctx, patched_hi);
    JS_FreeValue(ctx, patched_hi);
    if (!is_patched_hi) {
        const sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
        const hi_sym = if (ibIsObj(sym_ctor) || JS_IsFunction(ctx, sym_ctor)) JS_GetPropertyStr(ctx, sym_ctor, "hasInstance") else jsUndefined();
        JS_FreeValue(ctx, sym_ctor);
        if (!jsIsUndefined(hi_sym)) {
            const hi_fn = JS_NewCFunction2(ctx, qjs_ib_text_has_instance, "Symbol.hasInstance", 1, JS_CFUNC_generic, 0);
            const hi_atom = JS_ValueToAtom(ctx, hi_sym);
            unsafe {
                * = JS_DefinePropertyValue(ctx, text_ctor, hi_atom, hi_fn, JS_PROP_CONFIGURABLE);
                * = JS_DefinePropertyValueStr(ctx, text_ctor, "__capsurfHasInstance", jsBool(true), JS_PROP_CONFIGURABLE);
            }
            JS_FreeAtom(ctx, hi_atom);
        }
        JS_FreeValue(ctx, hi_sym);
    }

    if (!ibIsObj(gdoc)) return;
    const text_proto = JS_GetPropertyStr(ctx, text_ctor, "prototype");
    defer JS_FreeValue(ctx, text_proto);
    if (!ibIsObj(text_proto)) return;

    const ctn = JS_GetPropertyStr(ctx, doc_proto, "createTextNode");
    defer JS_FreeValue(ctx, ctn);
    if (!JS_IsFunction(ctx, ctn)) return;
    const empty = jsNewString(ctx, "");
    let args: [1]JSValue = [empty];
    const sample = JS_Call(ctx, ctn, gdoc, 1, &args);
    JS_FreeValue(ctx, empty);
    defer JS_FreeValue(ctx, sample);
    if (!ibIsObj(sample)) return;

    const ntp = JS_GetPrototype(ctx, sample);
    defer JS_FreeValue(ctx, ntp);
    if (!ibIsObj(ntp) || (ntp.tag == text_proto.tag && ntp.u.uint64 == text_proto.u.uint64)) return;
    if (jsToBool(ctx, JS_GetPropertyStr(ctx, ntp, "__capsurfPatched"))) return;

    unsafe { * = JS_SetPropertyStr(ctx, ntp, "__capsurfPatched", jsBool(true)); }
    const wt_desc = ibGetOwnPropDesc(ctx, global, text_proto, "wholeText");
    if (ibIsObj(wt_desc) && !ibHasOwnProp(ctx, global, ntp, "wholeText")) {
        ibDefinePropDesc(ctx, global, ntp, "wholeText", wt_desc);
    }
    JS_FreeValue(ctx, wt_desc);

    const ntp_st = JS_GetPropertyStr(ctx, ntp, "splitText");
    const tp_st = JS_GetPropertyStr(ctx, text_proto, "splitText");
    if (!JS_IsFunction(ctx, ntp_st) && JS_IsFunction(ctx, tp_st)) {
        unsafe { * = JS_SetPropertyStr(ctx, ntp, "splitText", JS_DupValue(ctx, tp_st)); }
    }
    JS_FreeValue(ctx, ntp_st);
    JS_FreeValue(ctx, tp_st);

    const tag_desc = ibGetOwnPropDesc(ctx, global, ntp, "tagName");
    if (ibIsObj(tag_desc)) {
        const tg = JS_GetPropertyStr(ctx, tag_desc, "get");
        if (JS_IsFunction(ctx, tg)) {
            let g_data: [1]JSValue = [tg];
            const g = JS_NewCFunctionData2(ctx, qjs_ib_el_tag_name_get, "get tagName", 0, 0, 1, &g_data);
            ibDefineGetSet(ctx, ntp, "tagName", g, jsUndefined(), JS_PROP_CONFIGURABLE);
        }
        JS_FreeValue(ctx, tg);
    } else {
        const g = JS_NewCFunction2(ctx, qjs_ib_undef_get, "get tagName", 0, JS_CFUNC_generic, 0);
        ibDefineGetSet(ctx, ntp, "tagName", g, jsUndefined(), JS_PROP_CONFIGURABLE);
    }
    JS_FreeValue(ctx, tag_desc);

    const cd_ctor = JS_GetPropertyStr(ctx, global, "CharacterData");
    defer JS_FreeValue(ctx, cd_ctor);
    if (ibIsObj(cd_ctor) || JS_IsFunction(ctx, cd_ctor)) {
        const cd_proto = JS_GetPropertyStr(ctx, cd_ctor, "prototype");
        defer JS_FreeValue(ctx, cd_proto);
        if (ibIsObj(cd_proto)) {
            const dg = JS_NewCFunction2(ctx, qjs_ib_tp_data_get, "get data", 0, JS_CFUNC_generic, 0);
            const ds = JS_NewCFunction2(ctx, qjs_ib_tp_data_set, "set data", 1, JS_CFUNC_generic, 0);
            ibDefineGetSet(ctx, ntp, "data", dg, ds, JS_PROP_CONFIGURABLE);

            const nvg = JS_NewCFunction2(ctx, qjs_ib_nt_nv_get, "get nodeValue", 0, JS_CFUNC_generic, 0);
            const nvs = JS_NewCFunction2(ctx, qjs_ib_nt_nv_set, "set nodeValue", 1, JS_CFUNC_generic, 0);
            ibDefineGetSet(ctx, ntp, "nodeValue", nvg, nvs, JS_PROP_CONFIGURABLE);

            let tc_desc = ibGetOwnPropDesc(ctx, global, ntp, "textContent");
            if (!ibIsObj(tc_desc)) {
                JS_FreeValue(ctx, tc_desc);
                const node_ctor = JS_GetPropertyStr(ctx, global, "Node");
                if (ibIsObj(node_ctor) || JS_IsFunction(ctx, node_ctor)) {
                    const np = JS_GetPropertyStr(ctx, node_ctor, "prototype");
                    tc_desc = ibGetOwnPropDesc(ctx, global, np, "textContent");
                    JS_FreeValue(ctx, np);
                }
                JS_FreeValue(ctx, node_ctor);
            }
            if (ibIsObj(tc_desc)) {
                const tcg = JS_GetPropertyStr(ctx, tc_desc, "get");
                const tcs = JS_GetPropertyStr(ctx, tc_desc, "set");
                if (JS_IsFunction(ctx, tcg) && JS_IsFunction(ctx, tcs)) {
                    let g_data: [1]JSValue = [tcg];
                    let s_data: [1]JSValue = [tcs];
                    const g = JS_NewCFunctionData2(ctx, qjs_ib_tp_text_content_get, "get textContent", 0, 0, 1, &g_data);
                    const s = JS_NewCFunctionData2(ctx, qjs_ib_tp_text_content_set, "set textContent", 1, 0, 1, &s_data);
                    ibDefineGetSet(ctx, ntp, "textContent", g, s, JS_PROP_CONFIGURABLE);
                }
                JS_FreeValue(ctx, tcg);
                JS_FreeValue(ctx, tcs);
            }
            JS_FreeValue(ctx, tc_desc);

            if (!ibHasOwnProp(ctx, global, ntp, "length")) {
                const lg = JS_NewCFunction2(ctx, qjs_ib_cd_length_get, "get length", 0, JS_CFUNC_generic, 0);
                ibDefineGetSet(ctx, ntp, "length", lg, jsUndefined(), JS_PROP_CONFIGURABLE);
            }
            const cd_methods: [5][:0]const u8 = [
                "substringData", "appendData", "insertData", "deleteData", "replaceData",
            ];
            let mi: usize = 0;
            while (mi < cd_methods.len) : (mi += 1) {
                const mname = cd_methods[mi].ptr;
                const nm = JS_GetPropertyStr(ctx, ntp, mname);
                const cm = JS_GetPropertyStr(ctx, cd_proto, mname);
                if (!JS_IsFunction(ctx, nm) && JS_IsFunction(ctx, cm)) {
                    unsafe { * = JS_SetPropertyStr(ctx, ntp, mname, JS_DupValue(ctx, cm)); }
                }
                JS_FreeValue(ctx, nm);
                JS_FreeValue(ctx, cm);
            }
            const pes = ibGetOwnPropDesc(ctx, global, cd_proto, "previousElementSibling");
            if (ibIsObj(pes) && !ibHasOwnProp(ctx, global, ntp, "previousElementSibling")) {
                ibDefinePropDesc(ctx, global, ntp, "previousElementSibling", pes);
            }
            JS_FreeValue(ctx, pes);
            const nes = ibGetOwnPropDesc(ctx, global, cd_proto, "nextElementSibling");
            if (ibIsObj(nes) && !ibHasOwnProp(ctx, global, ntp, "nextElementSibling")) {
                ibDefinePropDesc(ctx, global, ntp, "nextElementSibling", nes);
            }
            JS_FreeValue(ctx, nes);
        }
    }
}

fn ibInstallDocumentEnhancements(ctx: *JSContext, global: JSValue, up_set: JSValue) {
    const doc_ctor = JS_GetPropertyStr(ctx, global, "Document");
    defer JS_FreeValue(ctx, doc_ctor);
    if (!ibIsObj(doc_ctor) && !JS_IsFunction(ctx, doc_ctor)) return;
    const doc_proto = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
    defer JS_FreeValue(ctx, doc_proto);
    if (!ibIsObj(doc_proto)) return;

    const node_ctor = JS_GetPropertyStr(ctx, global, "Node");
    defer JS_FreeValue(ctx, node_ctor);
    const node_proto = JS_GetPropertyStr(ctx, node_ctor, "prototype");
    defer JS_FreeValue(ctx, node_proto);
    if (ibIsObj(node_proto)) {
        unsafe { * = JS_SetPrototype(ctx, doc_proto, node_proto); }
    }

    const d_gbtn = JS_GetPropertyStr(ctx, doc_proto, "getElementsByTagName");
    if (!JS_IsFunction(ctx, d_gbtn)) {
        const f = JS_NewCFunction2(ctx, qjs_ib_get_elements_by_tag_name, "getElementsByTagName", 1, JS_CFUNC_generic, 0);
        ibMarkNative(ctx, global, f, "getElementsByTagName");
        unsafe { * = JS_SetPropertyStr(ctx, doc_proto, "getElementsByTagName", f); }
    }
    JS_FreeValue(ctx, d_gbtn);

    const d_gbtn_ns = JS_GetPropertyStr(ctx, doc_proto, "getElementsByTagNameNS");
    if (!JS_IsFunction(ctx, d_gbtn_ns)) {
        const f = JS_NewCFunction2(ctx, qjs_ib_get_elements_by_tag_name_ns, "getElementsByTagNameNS", 2, JS_CFUNC_generic, 0);
        ibMarkNative(ctx, global, f, "getElementsByTagNameNS");
        unsafe { * = JS_SetPropertyStr(ctx, doc_proto, "getElementsByTagNameNS", f); }
    }
    JS_FreeValue(ctx, d_gbtn_ns);

    const d_gbcn = JS_GetPropertyStr(ctx, doc_proto, "getElementsByClassName");
    if (!JS_IsFunction(ctx, d_gbcn)) {
        const f = JS_NewCFunction2(ctx, qjs_ib_get_elements_by_class_name, "getElementsByClassName", 1, JS_CFUNC_generic, 0);
        ibMarkNative(ctx, global, f, "getElementsByClassName");
        unsafe { * = JS_SetPropertyStr(ctx, doc_proto, "getElementsByClassName", f); }
    }
    JS_FreeValue(ctx, d_gbcn);

    const gbn = JS_NewCFunction2(ctx, qjs_ib_doc_get_elements_by_name, "getElementsByName", 1, JS_CFUNC_generic, 0);
    ibMarkNative(ctx, global, gbn, "getElementsByName");
    unsafe { * = JS_SetPropertyStr(ctx, doc_proto, "getElementsByName", JS_DupValue(ctx, gbn)); }
    const gdoc = JS_GetPropertyStr(ctx, global, "document");
    if (ibIsObj(gdoc)) {
        unsafe { * = JS_SetPropertyStr(ctx, gdoc, "getElementsByName", JS_DupValue(ctx, gbn)); }
    }
    JS_FreeValue(ctx, gdoc);
    JS_FreeValue(ctx, gbn);

    // body, head, documentElement
    const elem_props: [3][:0]const u8 = ["body", "head", "documentElement"];
    let pi: i32 = 0;
    while (pi < 3) : (pi += 1) {
        const pname = elem_props[@as(usize, pi)].ptr;
        const pslice = if (pi == 0) "body" else if (pi == 1) "head" else "documentElement";
        const desc = ibGetOwnPropDesc(ctx, global, doc_proto, pslice);
        if (ibIsObj(desc)) {
            const og = JS_GetPropertyStr(ctx, desc, "get");
            const os = JS_GetPropertyStr(ctx, desc, "set");
            const ev = JS_GetPropertyStr(ctx, desc, "enumerable");
            const is_enum = !jsIsNull(ev) && jsToBool(ctx, ev);
            JS_FreeValue(ctx, ev);
            if (JS_IsFunction(ctx, og)) {
                let g_data: [1]JSValue = [og];
                const gname = if (pi == 0) "get body" else if (pi == 1) "get head" else "get documentElement";
                const g = JS_NewCFunctionData2(ctx, qjs_ib_doc_elem_prop_get, gname, 0, pi, 1, &g_data);
                const s = if (pi == 0)
                    JS_NewCFunction2(ctx, qjs_ib_doc_body_set, "set body", 1, JS_CFUNC_generic, 0)
                else
                    JS_DupValue(ctx, os);
                const flags = JS_PROP_CONFIGURABLE | (if (is_enum) JS_PROP_ENUMERABLE else 0);
                ibDefineGetSet(ctx, doc_proto, pname, g, s, flags);
            }
            JS_FreeValue(ctx, og);
            JS_FreeValue(ctx, os);
        }
        JS_FreeValue(ctx, desc);
    }

    // doctype
    const dt_desc = ibGetOwnPropDesc(ctx, global, doc_proto, "doctype");
    if (ibIsObj(dt_desc)) {
        const og = JS_GetPropertyStr(ctx, dt_desc, "get");
        if (JS_IsFunction(ctx, og)) {
            let g_data: [1]JSValue = [og];
            const g = JS_NewCFunctionData2(ctx, qjs_ib_doc_doctype_get, "get doctype", 0, 0, 1, &g_data);
            ibDefineGetSet(ctx, doc_proto, "doctype", g, jsUndefined(), IB_PROP_C_E);
        }
        JS_FreeValue(ctx, og);
    }
    JS_FreeValue(ctx, dt_desc);

    // firstChild
    let fc_desc = ibGetOwnPropDesc(ctx, global, doc_proto, "firstChild");
    if (!ibIsObj(fc_desc) && ibIsObj(node_proto)) {
        JS_FreeValue(ctx, fc_desc);
        fc_desc = ibGetOwnPropDesc(ctx, global, node_proto, "firstChild");
    }
    const fc_og = if (ibIsObj(fc_desc)) JS_GetPropertyStr(ctx, fc_desc, "get") else jsNull();
    let fc_data: [1]JSValue = [fc_og];
    const fc_g = JS_NewCFunctionData2(ctx, qjs_ib_doc_first_child_get, "get firstChild", 0, 0, 1, &fc_data);
    ibDefineGetSet(ctx, doc_proto, "firstChild", fc_g, jsUndefined(), IB_PROP_C_E);
    JS_FreeValue(ctx, fc_og);
    JS_FreeValue(ctx, fc_desc);

    // lastChild
    let lc_desc = ibGetOwnPropDesc(ctx, global, doc_proto, "lastChild");
    if (!ibIsObj(lc_desc) && ibIsObj(node_proto)) {
        JS_FreeValue(ctx, lc_desc);
        lc_desc = ibGetOwnPropDesc(ctx, global, node_proto, "lastChild");
    }
    const lc_og = if (ibIsObj(lc_desc)) JS_GetPropertyStr(ctx, lc_desc, "get") else jsNull();
    let lc_data: [1]JSValue = [lc_og];
    const lc_g = JS_NewCFunctionData2(ctx, qjs_ib_doc_last_child_get, "get lastChild", 0, 0, 1, &lc_data);
    ibDefineGetSet(ctx, doc_proto, "lastChild", lc_g, jsUndefined(), IB_PROP_C_E);
    JS_FreeValue(ctx, lc_og);
    JS_FreeValue(ctx, lc_desc);

    // childNodes
    let cn_desc = ibGetOwnPropDesc(ctx, global, doc_proto, "childNodes");
    if (!ibIsObj(cn_desc) && ibIsObj(node_proto)) {
        JS_FreeValue(ctx, cn_desc);
        cn_desc = ibGetOwnPropDesc(ctx, global, node_proto, "childNodes");
    }
    const cn_og = if (ibIsObj(cn_desc)) JS_GetPropertyStr(ctx, cn_desc, "get") else jsNull();
    let cn_data: [1]JSValue = [cn_og];
    const cn_g = JS_NewCFunctionData2(ctx, qjs_ib_doc_child_nodes_get, "get childNodes", 0, 0, 1, &cn_data);
    ibDefineGetSet(ctx, doc_proto, "childNodes", cn_g, jsUndefined(), IB_PROP_C_E);
    JS_FreeValue(ctx, cn_og);
    JS_FreeValue(ctx, cn_desc);

    // compatMode
    const cm_desc = ibGetOwnPropDesc(ctx, global, doc_proto, "compatMode");
    const cm_og = if (ibIsObj(cm_desc)) JS_GetPropertyStr(ctx, cm_desc, "get") else jsNull();
    let cm_data: [1]JSValue = [cm_og];
    const cm_g = JS_NewCFunctionData2(ctx, qjs_ib_doc_compat_mode_get, "get compatMode", 0, 0, 1, &cm_data);
    ibMarkNative(ctx, global, cm_g, "get compatMode");
    ibDefineGetSet(ctx, doc_proto, "compatMode", cm_g, jsUndefined(), IB_PROP_C_E);
    JS_FreeValue(ctx, cm_og);
    JS_FreeValue(ctx, cm_desc);

    // createElement, createDocumentFragment, createTextNode
    const orig_ce = JS_GetPropertyStr(ctx, doc_proto, "createElement");
    if (JS_IsFunction(ctx, orig_ce)) {
        let raw_data: [1]JSValue = [orig_ce];
        const raw_ce = JS_NewCFunctionData2(ctx, qjs_ib_create_raw_element, "__capsurf_createRawElement", 2, 0, 1, &raw_data);
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_createRawElement", raw_ce); }

        let ce_data: [2]JSValue = [orig_ce, up_set];
        const ce_fn = JS_NewCFunctionData2(ctx, qjs_ib_doc_create_element, "createElement", 1, 0, 2, &ce_data);
        ibMarkNative(ctx, global, ce_fn, "createElement");
        unsafe {
            * = JS_SetPropertyStr(ctx, doc_proto, "createElement", JS_DupValue(ctx, ce_fn));
            * = JS_SetPropertyStr(ctx, global, "__capsurf_native_createElement", ce_fn);
        }

        const orig_cdf = JS_GetPropertyStr(ctx, doc_proto, "createDocumentFragment");
        if (JS_IsFunction(ctx, orig_cdf)) {
            let cdf_data: [1]JSValue = [orig_cdf];
            const cdf_fn = JS_NewCFunctionData2(ctx, qjs_ib_doc_create_doc_fragment, "createDocumentFragment", 0, 0, 1, &cdf_data);
            ibMarkNative(ctx, global, cdf_fn, "createDocumentFragment");
            unsafe {
                * = JS_SetPropertyStr(ctx, doc_proto, "createDocumentFragment", JS_DupValue(ctx, cdf_fn));
                * = JS_SetPropertyStr(ctx, global, "__capsurf_native_createDocumentFragment", cdf_fn);
            }
        }
        JS_FreeValue(ctx, orig_cdf);

        const orig_ctn = JS_GetPropertyStr(ctx, doc_proto, "createTextNode");
        if (JS_IsFunction(ctx, orig_ctn)) {
            let ctn_data: [1]JSValue = [orig_ctn];
            const ctn_fn = JS_NewCFunctionData2(ctx, qjs_ib_doc_create_text_node, "createTextNode", 1, 0, 1, &ctn_data);
            ibMarkNative(ctx, global, ctn_fn, "createTextNode");
            unsafe {
                * = JS_SetPropertyStr(ctx, doc_proto, "createTextNode", JS_DupValue(ctx, ctn_fn));
                * = JS_SetPropertyStr(ctx, global, "__capsurf_native_createTextNode", ctn_fn);
            }
            ibPatchNativeTextProto(ctx, global, doc_proto);
        }
        JS_FreeValue(ctx, orig_ctn);
    }
    JS_FreeValue(ctx, orig_ce);

    // ParsedDocument.prototype.createElement
    const pd_ctor_ce = JS_GetPropertyStr(ctx, global, "ParsedDocument");
    if (ibIsObj(pd_ctor_ce) || JS_IsFunction(ctx, pd_ctor_ce)) {
        const pd_proto_ce = JS_GetPropertyStr(ctx, pd_ctor_ce, "prototype");
        if (ibIsObj(pd_proto_ce)) {
            const orig_pd_ce = JS_GetPropertyStr(ctx, pd_proto_ce, "createElement");
            if (JS_IsFunction(ctx, orig_pd_ce)) {
                let pd_ce_data: [1]JSValue = [orig_pd_ce];
                const pd_ce_fn = JS_NewCFunctionData2(ctx, qjs_ib_parsed_doc_create_element, "createElement", 1, 0, 1, &pd_ce_data);
                ibMarkNative(ctx, global, pd_ce_fn, "createElement");
                unsafe { * = JS_SetPropertyStr(ctx, pd_proto_ce, "createElement", pd_ce_fn); }
            }
            JS_FreeValue(ctx, orig_pd_ce);
        }
        JS_FreeValue(ctx, pd_proto_ce);
    }
    JS_FreeValue(ctx, pd_ctor_ce);

    // Align NodeList.prototype iterator methods with Array.prototype
    const nl_ctor2 = ibGetGlobalOrFallback(ctx, global, "NodeList");
    const arr_ctor2 = ibGetGlobalOrFallback(ctx, global, "Array");
    const sym_ctor2 = ibGetGlobalOrFallback(ctx, global, "Symbol");
    if (ibIsObj(nl_ctor2) && ibIsObj(arr_ctor2)) {
        const nl_proto = JS_GetPropertyStr(ctx, nl_ctor2, "prototype");
        const arr_proto = JS_GetPropertyStr(ctx, arr_ctor2, "prototype");
        if (ibIsObj(nl_proto) && ibIsObj(arr_proto)) {
            const keys_fn = JS_GetPropertyStr(ctx, arr_proto, "keys");
            if (JS_IsFunction(ctx, keys_fn)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, nl_proto, "keys", keys_fn, JS_PROP_C_W_E); }
            } else {
                JS_FreeValue(ctx, keys_fn);
            }
            const vals_fn = JS_GetPropertyStr(ctx, arr_proto, "values");
            if (JS_IsFunction(ctx, vals_fn)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, nl_proto, "values", vals_fn, JS_PROP_C_W_E); }
            } else {
                JS_FreeValue(ctx, vals_fn);
            }
            const ents_fn = JS_GetPropertyStr(ctx, arr_proto, "entries");
            if (JS_IsFunction(ctx, ents_fn)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, nl_proto, "entries", ents_fn, JS_PROP_C_W_E); }
            } else {
                JS_FreeValue(ctx, ents_fn);
            }
            const fe_fn = JS_GetPropertyStr(ctx, arr_proto, "forEach");
            if (JS_IsFunction(ctx, fe_fn)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, nl_proto, "forEach", fe_fn, JS_PROP_C_W_E); }
            } else {
                JS_FreeValue(ctx, fe_fn);
            }
            if (ibIsObj(sym_ctor2) || JS_IsFunction(ctx, sym_ctor2)) {
                const it_sym = JS_GetPropertyStr(ctx, sym_ctor2, "iterator");
                if (!jsIsUndefined(it_sym) && !jsIsException(it_sym)) {
                    const it_atom = JS_ValueToAtom(ctx, it_sym);
                    const arr_it = JS_GetProperty(ctx, arr_proto, it_atom);
                    if (JS_IsFunction(ctx, arr_it)) {
                        unsafe { * = JS_DefinePropertyValue(ctx, nl_proto, it_atom, arr_it, IB_PROP_C_W); }
                    } else {
                        JS_FreeValue(ctx, arr_it);
                    }
                    JS_FreeAtom(ctx, it_atom);
                }
                JS_FreeValue(ctx, it_sym);
            }
        }
        JS_FreeValue(ctx, nl_proto);
        JS_FreeValue(ctx, arr_proto);
    }
    JS_FreeValue(ctx, nl_ctor2);
    JS_FreeValue(ctx, arr_ctor2);
    JS_FreeValue(ctx, sym_ctor2);
}

// ============================================================================
// Entry point
// ============================================================================

@c fn installIndexBootFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const arg0 = ibGetArg(argc, argv, 0);
    const target_global = if (ibIsObj(arg0)) JS_DupValue(ctx, arg0) else JS_DupValue(ctx, gt);
    defer JS_FreeValue(ctx, target_global);

    const win = JS_GetPropertyStr(ctx, target_global, "window");
    defer JS_FreeValue(ctx, win);

    ibInstallGlobalExposures(ctx, target_global, gt, win);
    ibInstallNativeCtors(ctx, target_global, gt, win);
    ibInstallElementExtensions(ctx, target_global);
    ibInstallSpecializedAndWindow(ctx, target_global);

    const ue_fn = ibInstallUpgradeElement(ctx, target_global, gt);
    JS_FreeValue(ctx, ue_fn);

    const up_set = JS_GetPropertyStr(ctx, target_global, "__capsurf_upgradedElementsSet");
    ibInstallDocumentEnhancements(ctx, target_global, up_set);
    JS_FreeValue(ctx, up_set);

    return jsUndefined();
}

pub fn registerIndexBoot(ctx: *JSContext, global: JSValue) {
    const fn_val = JS_NewCFunction2(ctx, installIndexBootFn, "__capsurf_install_index_boot", 1, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_install_index_boot", fn_val); }
}
