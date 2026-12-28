// src/js/impl/index_doc_ext_impl.cp
// Native CP implementation for src/js/shim/index.js (lines 1550-3058):
// - Document.prototype creation/query/traversal/write/collection/property extensions
// - global.document bindings, window_page_ops & editingCommands dispatch
// - Document.prototype.implementation wrapper (createHTMLDocument, createDocument, createDocumentType)
// - markAllShimBuiltinsNative & __capsurf_install_index_tail dispatch

import { OwnedBytes } from "cap:col";
import { replaceChildrenOnParent, parentAppendOnNode, parentPrependOnNode } from "./fragment_shadow_impl.cp";
import { webidlBindReceiverRealmProto, webidlBindReceiverRealmProtoWithMark } from "./realm_proto_impl.cp";
import { ttRequireHtml, ttRequireScript, ttSetBypassInnerHtmlCheck, ttIsHtml, ttExtractHtmlValue, ttSetBypassDocWriteCheck } from "./trusted_types_impl.cp";
import {
    JSContext,
    JSValue,
    JSPropertyDescriptor,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_Eval,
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
    JS_SetIsHTMLDDA,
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

import { replaceChildrenOnParent, parentAppendOnNode, parentPrependOnNode } from "./fragment_shadow_impl.cp";
import {
    webidlThrowTypeError,
    webidlThrowDOMException,
} from "../webidl_runtime.cp";

@c {
    "quickjs.h",
    fn JS_GetPrototype(ctx: *JSContext, val: JSValue): JSValue;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_HasProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): i32;
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
}

const DE_PROP_C_W: i32 = JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE;
const DE_PROP_C_E: i32 = JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE;

const DE_HTML_NS: []const u8 = "http://www.w3.org/1999/xhtml";
const DE_SVG_NS: []const u8 = "http://www.w3.org/2000/svg";

// ============================================================================
// Common Helpers
// ============================================================================

fn deGetArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) return unsafe { argv[idx] };
    return jsUndefined();
}

let de_empty_u8: [0]u8 = [];

fn deIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v);
}

fn deIsStr(v: JSValue): bool {
    return v.tag == JS_TAG_STRING;
}

fn deIsNum(v: JSValue): bool {
    return v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64;
}

fn deClearException(ctx: *JSContext, v: JSValue): JSValue {
    if (jsIsException(v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return jsUndefined();
    }
    return v;
}

fn deAsciiLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []u8! {
    let out = unsafe { alloc.alloc(u8, s.len) }?;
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

fn deAsciiEqlIgnoreCase(a: []const u8, b: []const u8): bool {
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

fn deStartsWith(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.mem.eql(u8, s[0..prefix.len], prefix);
}

fn deStartsWithIgnoreCaseAt(s: []const u8, pos: usize, pat: []const u8): bool {
    if (pos + pat.len > s.len) return false;
    return deAsciiEqlIgnoreCase(s[pos .. pos + pat.len], pat);
}

fn deIndexOfByte(s: []const u8, needle: u8): usize? {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == needle) return i;
    }
    return null;
}

fn deIndexOfSubstr(hay: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (hay.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.mem.eql(u8, hay[i .. i + needle.len], needle)) return i;
    }
    return null;
}

fn deTrimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && (s[start] == ' ' || s[start] == '\t' || s[start] == '\n' || s[start] == '\r' || s[start] == '\x0c')) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\n' || s[end - 1] == '\r' || s[end - 1] == '\x0c')) : (end -= 1) {}
    return s[start..end];
}

fn deToOwnedSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8! {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return error.JsException;
    defer JS_FreeCString(ctx, ptr);
    const src = unsafe { ptr.?[0..len] };
    const out = unsafe { alloc.alloc(u8, len) }?;
    if (len > 0) {
        @memcpy(out, src);
    }
    return out;
}

fn deGetGlobalOrFallback(ctx: *JSContext, global: JSValue, name: [*:0]const u8): JSValue {
    const v = JS_GetPropertyStr(ctx, global, name);
    if (!jsIsUndefined(v) && !jsIsException(v)) return v;
    JS_FreeValue(ctx, v);
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    return JS_GetPropertyStr(ctx, gt, name);
}

fn deMarkNative(ctx: *JSContext, global: JSValue, val: JSValue, name: []const u8) {
    let mn = JS_GetPropertyStr(ctx, global, "__capsurf_markNative");
    if (!JS_IsFunction(ctx, mn)) {
        JS_FreeValue(ctx, mn);
        mn = JS_GetPropertyStr(ctx, global, "markNative");
    }
    if (!JS_IsFunction(ctx, mn)) {
        JS_FreeValue(ctx, mn);
        const gt = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, gt);
        mn = JS_GetPropertyStr(ctx, gt, "__capsurf_markNative");
        if (!JS_IsFunction(ctx, mn)) {
            JS_FreeValue(ctx, mn);
            mn = JS_GetPropertyStr(ctx, gt, "markNative");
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

fn deThrowDomEx(ctx: *JSContext, msg: []const u8, name: []const u8): JSValue {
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

fn deThrowDomExForDoc(ctx: *JSContext, doc: JSValue, msg: []const u8, name: []const u8): JSValue {
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    let ctor = jsUndefined();
    if (deIsObj(doc)) {
        const dv = JS_GetPropertyStr(ctx, doc, "defaultView");
        if (deIsObj(dv)) {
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

fn deGetOwnPropDesc(ctx: *JSContext, global: JSValue, obj: JSValue, prop: []const u8): JSValue {
    const obj_ctor = deGetGlobalOrFallback(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    if (!deIsObj(obj_ctor) && !JS_IsFunction(ctx, obj_ctor)) return jsUndefined();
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

fn deDefinePropDesc(ctx: *JSContext, global: JSValue, obj: JSValue, prop: []const u8, desc: JSValue) {
    const obj_ctor = deGetGlobalOrFallback(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    if (!deIsObj(obj_ctor) && !JS_IsFunction(ctx, obj_ctor)) return;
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

fn deDefineValuePropSafe(ctx: *JSContext, global: JSValue, obj: JSValue, prop: []const u8, val: JSValue, writable: bool, configurable: bool, enumerable: bool) {
    const desc = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, desc);
    * = JS_SetPropertyStr(ctx, desc, "value", JS_DupValue(ctx, val));
    * = JS_SetPropertyStr(ctx, desc, "writable", jsBool(writable));
    * = JS_SetPropertyStr(ctx, desc, "configurable", jsBool(configurable));
    if (enumerable) {
        * = JS_SetPropertyStr(ctx, desc, "enumerable", jsBool(true));
    }
    deDefinePropDesc(ctx, global, obj, prop, desc);
}

fn deDefineGetSet(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, getter: JSValue, setter: JSValue, flags: i32) {
    const atom = JS_NewAtom(ctx, prop);
    defer JS_FreeAtom(ctx, atom);
    * = JS_DefinePropertyGetSet(ctx, obj, atom, getter, setter, flags);
}

fn deHasOwnProp(ctx: *JSContext, global: JSValue, obj: JSValue, prop: []const u8): bool {
    const d = deGetOwnPropDesc(ctx, global, obj, prop);
    defer JS_FreeValue(ctx, d);
    return deIsObj(d);
}

fn deGetNodeType(ctx: *JSContext, obj: JSValue): i32 {
    if (!deIsObj(obj)) return 0;
    const nt = JS_GetPropertyStr(ctx, obj, "nodeType");
    defer JS_FreeValue(ctx, nt);
    let res: i32 = 0;
    if (JS_ToInt32(ctx, &res, nt) != 0) return 0;
    return res;
}

fn deGetArrayLen(ctx: *JSContext, arr: JSValue): i32 {
    if (!deIsObj(arr)) return 0;
    const lv = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) != 0) return 0;
    if (n < 0) return 0;
    return n;
}

fn deIsInstanceOf(ctx: *JSContext, proto: JSValue, obj: JSValue): bool {
    if (!deIsObj(proto) || !deIsObj(obj)) return false;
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

fn deCallUpgradeElement(ctx: *JSContext, global: JSValue, el: JSValue): JSValue {
    if (!deIsObj(el)) return JS_DupValue(ctx, el);
    const ue = deGetGlobalOrFallback(ctx, global, "__capsurf_upgradeElement");
    defer JS_FreeValue(ctx, ue);
    if (!JS_IsFunction(ctx, ue)) return JS_DupValue(ctx, el);
    let args: [1]JSValue = [el];
    const res = JS_Call(ctx, ue, jsUndefined(), 1, &args);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return JS_DupValue(ctx, el);
    }
    return res;
}

fn deObjectCreate(ctx: *JSContext, global: JSValue, proto: JSValue): JSValue {
    const obj_ctor = deGetGlobalOrFallback(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    if (!deIsObj(obj_ctor) && !JS_IsFunction(ctx, obj_ctor)) return JS_NewObject(ctx);
    const create_fn = JS_GetPropertyStr(ctx, obj_ctor, "create");
    defer JS_FreeValue(ctx, create_fn);
    if (!JS_IsFunction(ctx, create_fn)) return JS_NewObject(ctx);
    let args: [1]JSValue = [proto];
    const r = JS_Call(ctx, create_fn, obj_ctor, 1, &args);
    if (jsIsException(r)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return JS_NewObject(ctx);
    }
    return r;
}

fn deBindMethod(ctx: *JSContext, fn_val: JSValue, this_obj: JSValue): JSValue {
    const bind_fn = JS_GetPropertyStr(ctx, fn_val, "bind");
    defer JS_FreeValue(ctx, bind_fn);
    if (!JS_IsFunction(ctx, bind_fn)) return JS_DupValue(ctx, fn_val);
    let args: [1]JSValue = [this_obj];
    const r = JS_Call(ctx, bind_fn, fn_val, 1, &args);
    if (jsIsException(r)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return JS_DupValue(ctx, fn_val);
    }
    return r;
}

fn deNewWeakMap(ctx: *JSContext, global: JSValue): JSValue {
    const ctor = deGetGlobalOrFallback(ctx, global, "WeakMap");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return JS_NewObject(ctx);
    let empty: [0]JSValue = [];
    return JS_CallConstructor(ctx, ctor, 0, &empty);
}

fn deNewWeakSet(ctx: *JSContext, global: JSValue): JSValue {
    const ctor = deGetGlobalOrFallback(ctx, global, "WeakSet");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return JS_NewObject(ctx);
    let empty: [0]JSValue = [];
    return JS_CallConstructor(ctx, ctor, 0, &empty);
}

fn deWeakMapGet(ctx: *JSContext, wm: JSValue, key: JSValue): JSValue {
    if (!deIsObj(wm) || !deIsObj(key)) return jsUndefined();
    const get_fn = JS_GetPropertyStr(ctx, wm, "get");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsUndefined();
    let args: [1]JSValue = [key];
    return deClearException(ctx, JS_Call(ctx, get_fn, wm, 1, &args));
}

fn deWeakMapSet(ctx: *JSContext, wm: JSValue, key: JSValue, val: JSValue) {
    if (!deIsObj(wm) || !deIsObj(key)) return;
    const set_fn = JS_GetPropertyStr(ctx, wm, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    let args: [2]JSValue = [key, val];
    JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, set_fn, wm, 2, &args)));
}

fn deWeakSetHas(ctx: *JSContext, ws: JSValue, key: JSValue): bool {
    if (!deIsObj(ws) || !deIsObj(key)) return false;
    const has_fn = JS_GetPropertyStr(ctx, ws, "has");
    defer JS_FreeValue(ctx, has_fn);
    if (!JS_IsFunction(ctx, has_fn)) return false;
    let args: [1]JSValue = [key];
    const r = JS_Call(ctx, has_fn, ws, 1, &args);
    defer JS_FreeValue(ctx, r);
    if (jsIsException(r)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    return jsToBool(ctx, r);
}

fn deWeakSetAdd(ctx: *JSContext, ws: JSValue, key: JSValue) {
    if (!deIsObj(ws) || !deIsObj(key)) return;
    const add_fn = JS_GetPropertyStr(ctx, ws, "add");
    defer JS_FreeValue(ctx, add_fn);
    if (!JS_IsFunction(ctx, add_fn)) return;
    let args: [1]JSValue = [key];
    JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, add_fn, ws, 1, &args)));
}

fn deWeakSetDelete(ctx: *JSContext, ws: JSValue, key: JSValue) {
    if (!deIsObj(ws) || !deIsObj(key)) return;
    const del_fn = JS_GetPropertyStr(ctx, ws, "delete");
    defer JS_FreeValue(ctx, del_fn);
    if (!JS_IsFunction(ctx, del_fn)) return;
    let args: [1]JSValue = [key];
    JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, del_fn, ws, 1, &args)));
}

fn deSameObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn deIsJsDocument(ctx: *JSContext, obj: JSValue): bool {
    if (!deIsObj(obj)) return false;
    const v = JS_GetPropertyStr(ctx, obj, "_isJsDocument");
    defer JS_FreeValue(ctx, v);
    return jsToBool(ctx, v);
}

fn deRequireDocBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!deIsObj(this_val)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor_desc = deGetOwnPropDesc(ctx, g, this_val, "constructor");
    const has_own_ctor = !jsIsUndefined(ctor_desc) && !jsIsNull(ctor_desc);
    JS_FreeValue(ctx, ctor_desc);
    if (has_own_ctor) return false;
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    return nt == 9;
}

fn deHasTruthyProp(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): bool {
    if (!deIsObj(obj)) return false;
    const v = JS_GetPropertyStr(ctx, obj, prop);
    defer JS_FreeValue(ctx, v);
    return jsToBool(ctx, v);
}

fn deIndirectEval(ctx: *JSContext, global: JSValue, code: JSValue) {
    if (!deIsStr(code)) return;
    const top_g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, top_g);
    const is_subframe = deIsObj(global) && !(global.tag == top_g.tag && global.u.uint64 == top_g.u.uint64);
    if (is_subframe) {
        let fn_ctor = deGetGlobalOrFallback(ctx, top_g, "__capsurf_orig_Function");
        if (!JS_IsFunction(ctx, fn_ctor)) {
            JS_FreeValue(ctx, fn_ctor);
            fn_ctor = deGetGlobalOrFallback(ctx, top_g, "Function");
        }
        defer JS_FreeValue(ctx, fn_ctor);
        if (JS_IsFunction(ctx, fn_ctor)) {
            let clen: usize = 0;
            const cptr = JS_ToCStringLen2(ctx, &clen, code, 0);
            if (cptr != null) {
                const cstr = unsafe { cptr.?[0..clen] };
                const prefix = "with(__capsurf_doc_w){";
                const suffix = "\n}";
                let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
                defer arena.deinit();
                let tail = OwnedBytes.init(arena.allocator());
                let scan: usize = 0;
                while (scan + 9 <= cstr.len) : (scan += 1) {
                    if (std.mem.eql(u8, cstr[scan .. scan + 8], "function")) {
                        const prev_ok = (scan == 0) || !(std.ascii.isAlphanumeric(cstr[scan - 1]) || cstr[scan - 1] == '_' || cstr[scan - 1] == '$');
                        const next_ok = (cstr[scan + 8] == ' ' || cstr[scan + 8] == '\t' || cstr[scan + 8] == '\n' || cstr[scan + 8] == '\r');
                        if (prev_ok && next_ok) {
                            let ns = scan + 8;
                            while (ns < cstr.len && (cstr[ns] == ' ' || cstr[ns] == '\t' || cstr[ns] == '\n' || cstr[ns] == '\r')) : (ns += 1) {}
                            let ne = ns;
                            while (ne < cstr.len && (std.ascii.isAlphanumeric(cstr[ne]) || cstr[ne] == '_' || cstr[ne] == '$')) : (ne += 1) {}
                            if (ne > ns && !std.ascii.isDigit(cstr[ns])) {
                                let after = ne;
                                while (after < cstr.len && (cstr[after] == ' ' || cstr[after] == '\t' || cstr[after] == '\n' || cstr[after] == '\r')) : (after += 1) {}
                                if (after < cstr.len && cstr[after] == '(') {
                                    const fname = cstr[ns..ne];
                                    tail.appendSlice("\ntry{if(typeof ") catch {};
                                    tail.appendSlice(fname) catch {};
                                    tail.appendSlice("==='function')__capsurf_doc_w.") catch {};
                                    tail.appendSlice(fname) catch {};
                                    tail.appendSlice("=") catch {};
                                    tail.appendSlice(fname) catch {};
                                    tail.appendSlice(";}catch(_eExp){}") catch {};
                                }
                            }
                        }
                    }
                }
                const wrapped = std.fmt.allocPrint(arena.allocator(), "{s}{s}{s}{s}", .{ prefix, cstr, tail.items, suffix }) catch "";
                JS_FreeCString(ctx, cptr);
                if (wrapped.len > 0) {
                    const p0 = jsNewString(ctx, "__capsurf_doc_w");
                    const p1 = jsNewString(ctx, wrapped);
                    let fargs: [2]JSValue = [p0, p1];
                    const fobj = JS_CallConstructor(ctx, fn_ctor, 2, &fargs);
                    JS_FreeValue(ctx, p0);
                    JS_FreeValue(ctx, p1);
                    if (!jsIsException(fobj) && JS_IsFunction(ctx, fobj)) {
                        let cargs: [1]JSValue = [global];
                        const r = JS_Call(ctx, fobj, global, 1, &cargs);
                        if (jsIsException(r)) {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                        } else {
                            JS_FreeValue(ctx, r);
                        }
                        JS_FreeValue(ctx, fobj);
                        return;
                    }
                    if (jsIsException(fobj)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, fobj);
                }
            }
        }
    }
    let clen: usize = 0;
    const cptr = JS_ToCStringLen2(ctx, &clen, code, 0);
    if (cptr == null) return;
    const r = unsafe { JS_Eval(ctx, @ptrCast(cptr.?), clen, "<doc-write-script>", 0) };
    JS_FreeCString(ctx, cptr);
    if (jsIsException(r)) {
        const exc = JS_GetException(ctx);
        const cons = deGetGlobalOrFallback(ctx, global, "console");
        if (deIsObj(cons)) {
            const cerr = JS_GetPropertyStr(ctx, cons, "error");
            if (JS_IsFunction(ctx, cerr)) {
                let eargs: [1]JSValue = [exc];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, cerr, cons, 1, &eargs)));
            }
            JS_FreeValue(ctx, cerr);
        }
        JS_FreeValue(ctx, cons);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn deIsDynamicMarkupBlocked(ctx: *JSContext, doc: JSValue): bool {
    if (deIsObj(doc)) {
        const dv = JS_GetPropertyStr(ctx, doc, "_throwOnDynamicMarkupInsertionDepth");
        defer JS_FreeValue(ctx, dv);
        let d_depth: i32 = 0;
        if (JS_ToInt32(ctx, &d_depth, dv) == 0 && d_depth > 0) return true;
        if (!jsIsUndefined(dv) && !jsIsNull(dv)) return false;
    }
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const v = JS_GetPropertyStr(ctx, gt, "__capsurf_throwOnDynamicMarkupInsertionDepth");
    defer JS_FreeValue(ctx, v);
    let depth: i32 = 0;
    if (JS_ToInt32(ctx, &depth, v) != 0) return false;
    return depth > 0;
}

// ============================================================================
// Section 2: createComment, createEvent, createCDATASection, createProcessingInstruction
// ============================================================================

@c fn qjs_de_doc_create_comment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createComment' on 'Document': 1 argument required, but only 0 present.");
    }
    const orig = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };

    const arg0 = deGetArg(argc, argv, 0);
    const arena = std.heap.c_allocator;
    const str_slice = deToOwnedSlice(ctx, arena, arg0) catch return jsException();
    defer unsafe { arena.free(str_slice); }
    const str_val = jsNewString(ctx, str_slice);
    defer JS_FreeValue(ctx, str_val);

    if (deIsJsDocument(ctx, this_val)) {
        const cmt_ctor = deGetGlobalOrFallback(ctx, global, "Comment");
        defer JS_FreeValue(ctx, cmt_ctor);
        if (JS_IsFunction(ctx, cmt_ctor)) {
            let cargs: [1]JSValue = [str_val];
            const cm = JS_CallConstructor(ctx, cmt_ctor, 1, &cargs);
            if (jsIsException(cm)) return cm;
            * = JS_DefinePropertyValueStr(ctx, cm, "ownerDocument", JS_DupValue(ctx, this_val), DE_PROP_C_W);
            webidlBindReceiverRealmProto(ctx, cm, this_val, "Comment");
            return cm;
        }
    }

    let args: [1]JSValue = [str_val];
    const cm = JS_Call(ctx, orig, this_val, 1, &args);
    if (jsIsException(cm)) return cm;
    if (deIsObj(this_val)) {
        const gdoc = JS_GetPropertyStr(ctx, global, "document");
        defer JS_FreeValue(ctx, gdoc);
        if (!jsToBool(ctx, cm) && deIsObj(gdoc) && !deSameObj(this_val, gdoc)) {
            JS_FreeValue(ctx, cm);
            const c2 = JS_Call(ctx, orig, gdoc, 1, &args);
            if (jsIsException(c2)) return c2;
            if (deIsObj(c2)) {
                * = JS_DefinePropertyValueStr(ctx, c2, "ownerDocument", JS_DupValue(ctx, this_val), DE_PROP_C_W);
                webidlBindReceiverRealmProto(ctx, c2, this_val, "Comment");
            }
            return c2;
        }
        if (deIsObj(cm) && (!deIsObj(gdoc) || !deSameObj(this_val, gdoc))) {
            * = JS_DefinePropertyValueStr(ctx, cm, "ownerDocument", JS_DupValue(ctx, this_val), DE_PROP_C_W);
        }
    }
    if (deIsObj(cm)) webidlBindReceiverRealmProto(ctx, cm, this_val, "Comment");
    return cm;
}

fn deResolveEventCtorName(key: []const u8): [*:0]const u8 {
    if (std.mem.eql(u8, key, "beforeunloadevent")) return "BeforeUnloadEvent";
    if (std.mem.eql(u8, key, "compositionevent")) return "CompositionEvent";
    if (std.mem.eql(u8, key, "textevent")) return "TextEvent";
    if (std.mem.eql(u8, key, "customevent")) return "CustomEvent";
    if (std.mem.eql(u8, key, "devicemotionevent")) return "DeviceMotionEvent";
    if (std.mem.eql(u8, key, "deviceorientationevent")) return "DeviceOrientationEvent";
    if (std.mem.eql(u8, key, "event") ||
        std.mem.eql(u8, key, "events") ||
        std.mem.eql(u8, key, "htmlevents") ||
        std.mem.eql(u8, key, "svgevents")) return "Event";
    if (std.mem.eql(u8, key, "dragevent")) return "DragEvent";
    if (std.mem.eql(u8, key, "focusevent")) return "FocusEvent";
    if (std.mem.eql(u8, key, "hashchangeevent")) return "HashChangeEvent";
    if (std.mem.eql(u8, key, "keyboardevent")) return "KeyboardEvent";
    if (std.mem.eql(u8, key, "messageevent")) return "MessageEvent";
    if (std.mem.eql(u8, key, "mouseevent") || std.mem.eql(u8, key, "mouseevents")) return "MouseEvent";
    if (std.mem.eql(u8, key, "storageevent")) return "StorageEvent";
    if (std.mem.eql(u8, key, "touchevent")) return "TouchEvent";
    if (std.mem.eql(u8, key, "uievent") || std.mem.eql(u8, key, "uievents")) return "UIEvent";
    return "";
}

@c fn qjs_de_doc_create_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createEvent' on 'Document': 1 argument required, but only 0 present.");
    }
    const global = unsafe { func_data[0] };
    const arena = std.heap.c_allocator;
    const raw = deToOwnedSlice(ctx, arena, deGetArg(argc, argv, 0)) catch return jsException();
    defer unsafe { arena.free(raw); }
    const key = deAsciiLowerAlloc(arena, raw) catch return jsException();
    defer unsafe { arena.free(key); }

    if (std.mem.eql(u8, key, "touchevent")) {
        let has_touch = false;
        if (deIsObj(this_val)) {
            const touch_atom = JS_NewAtom(ctx, "ontouchstart");
            has_touch = JS_HasProperty(ctx, this_val, touch_atom) > 0;
            JS_FreeAtom(ctx, touch_atom);
        }
        if (!has_touch) {
            return deThrowDomEx(ctx, "The operation is not supported.", "NotSupportedError");
        }
    }

    const ctor_name = deResolveEventCtorName(key);
    const ctor_slice = std.mem.span(ctor_name);
    if (ctor_slice.len == 0) {
        return deThrowDomEx(ctx, "The operation is not supported.", "NotSupportedError");
    }

    const ev_ctor = deGetGlobalOrFallback(ctx, global, "Event");
    defer JS_FreeValue(ctx, ev_ctor);
    let target_ctor = deGetGlobalOrFallback(ctx, global, ctor_name);
    if (!JS_IsFunction(ctx, target_ctor)) {
        JS_FreeValue(ctx, target_ctor);
        if (std.mem.eql(u8, ctor_slice, "DragEvent")) {
            target_ctor = deGetGlobalOrFallback(ctx, global, "MouseEvent");
        } else if (std.mem.eql(u8, ctor_slice, "CompositionEvent") ||
            std.mem.eql(u8, ctor_slice, "TextEvent") ||
            std.mem.eql(u8, ctor_slice, "FocusEvent") ||
            std.mem.eql(u8, ctor_slice, "KeyboardEvent") ||
            std.mem.eql(u8, ctor_slice, "MouseEvent")) {
            target_ctor = deGetGlobalOrFallback(ctx, global, "UIEvent");
        } else {
            target_ctor = jsUndefined();
        }
    }
    if (!JS_IsFunction(ctx, target_ctor)) {
        JS_FreeValue(ctx, target_ctor);
        target_ctor = JS_DupValue(ctx, ev_ctor);
    }
    defer JS_FreeValue(ctx, target_ctor);

    if (!JS_IsFunction(ctx, target_ctor)) {
        return deThrowDomEx(ctx, "The operation is not supported.", "NotSupportedError");
    }

    const empty_s = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, empty_s);
    let cargs: [1]JSValue = [empty_s];
    const is_text_ev = std.mem.eql(u8, ctor_slice, "TextEvent");
    if (is_text_ev) {
        * = JS_SetPropertyStr(ctx, global, "__capsurf_allow_textevent_ctor", jsBool(true));
    }
    const created_ev = JS_CallConstructor(ctx, target_ctor, 1, &cargs);
    if (is_text_ev) {
        * = JS_SetPropertyStr(ctx, global, "__capsurf_allow_textevent_ctor", jsBool(false));
    }
    if (jsIsException(created_ev)) return created_ev;

    if (deIsObj(created_ev)) {
        const ev_state_map = deGetGlobalOrFallback(ctx, global, "_eventState");
        defer JS_FreeValue(ctx, ev_state_map);
        if (deIsObj(ev_state_map)) {
            const ev_st = deWeakMapGet(ctx, ev_state_map, created_ev);
            if (deIsObj(ev_st)) {
                * = JS_SetPropertyStr(ctx, ev_st, "initialized", jsBool(false));
            }
            JS_FreeValue(ctx, ev_st);
        }
        webidlBindReceiverRealmProto(ctx, created_ev, this_val, "Event");
        return created_ev;
    }
    JS_FreeValue(ctx, created_ev);
    return deThrowDomEx(ctx, "The operation is not supported.", "NotSupportedError");
}

@c fn qjs_de_doc_create_cdata(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createCDATASection' on 'Document': 1 argument required, but only 0 present.");
    }
    const global = unsafe { func_data[0] };
    const arena = std.heap.c_allocator;
    const s = deToOwnedSlice(ctx, arena, deGetArg(argc, argv, 0)) catch return jsException();
    defer unsafe { arena.free(s); }

    if (deIndexOfSubstr(s, "]]>") != null) {
        return deThrowDomEx(ctx, "String contains an invalid character", "InvalidCharacterError");
    }

    let is_html = false;
    if (deIsObj(this_val)) {
        const ct = JS_GetPropertyStr(ctx, this_val, "contentType");
        defer JS_FreeValue(ctx, ct);
        if (jsToBool(ctx, ct)) {
            const ct_str = deToOwnedSlice(ctx, arena, ct) catch return jsException();
            defer unsafe { arena.free(ct_str); }
            if (std.mem.eql(u8, ct_str, "text/html")) is_html = true;
        } else {
            const gdoc = JS_GetPropertyStr(ctx, global, "document");
            defer JS_FreeValue(ctx, gdoc);
            if (deSameObj(this_val, gdoc)) is_html = true;
        }
    }
    if (is_html) {
        return deThrowDomEx(ctx, "This operation is not supported for HTML documents.", "NotSupportedError");
    }

    const factory = deGetGlobalOrFallback(ctx, global, "__capsurf_createCDATASection");
    defer JS_FreeValue(ctx, factory);
    if (!JS_IsFunction(ctx, factory)) {
        return deThrowDomEx(ctx, "This operation is not supported.", "NotSupportedError");
    }
    const s_val = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, s_val);
    let args: [1]JSValue = [s_val];
    const node = JS_Call(ctx, factory, jsUndefined(), 1, &args);
    if (jsIsException(node)) return node;
    if (deIsObj(node)) {
        * = JS_DefinePropertyValueStr(ctx, node, "ownerDocument", JS_DupValue(ctx, this_val), DE_PROP_C_W);
        webidlBindReceiverRealmProto(ctx, node, this_val, "CDATASection");
    }
    return node;
}

fn deIsXmlNameStartChar(cp: u21): bool {
    return cp == ':' ||
        (cp >= 'A' && cp <= 'Z') ||
        cp == '_' ||
        (cp >= 'a' && cp <= 'z') ||
        (cp >= 0xC0 && cp <= 0xD6) ||
        (cp >= 0xD8 && cp <= 0xF6) ||
        (cp >= 0xF8 && cp <= 0x2FF) ||
        (cp >= 0x370 && cp <= 0x37D) ||
        (cp >= 0x37F && cp <= 0x1FFF) ||
        (cp >= 0x200C && cp <= 0x200D) ||
        (cp >= 0x2070 && cp <= 0x218F) ||
        (cp >= 0x2C00 && cp <= 0x2FEF) ||
        (cp >= 0x3001 && cp <= 0xD7FF) ||
        (cp >= 0xF900 && cp <= 0xFDCF) ||
        (cp >= 0xFDF0 && cp <= 0xFFFD) ||
        (cp >= 0x10000 && cp <= 0xEFFFF);
}

fn deIsXmlNameChar(cp: u21): bool {
    return deIsXmlNameStartChar(cp) ||
        cp == '-' ||
        cp == '.' ||
        (cp >= '0' && cp <= '9') ||
        cp == 0xB7 ||
        (cp >= 0x0300 && cp <= 0x036F) ||
        (cp >= 0x203F && cp <= 0x2040);
}

fn deIsValidPiTarget(t: []const u8): bool {
    if (t.len == 0) return false;
    let view = std.unicode.Utf8View.init(t) catch return false;
    let it = view.iterator();
    const first = it.nextCodepoint() orelse return false;
    if (!deIsXmlNameStartChar(first)) return false;
    while (cp := it.nextCodepoint()) {
        if (!deIsXmlNameChar(cp)) return false;
    }
    return true;
}

@c fn qjs_de_doc_create_pi(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createProcessingInstruction' on 'Document': 2 arguments required.");
    }
    const global = unsafe { func_data[0] };
    const arena = std.heap.c_allocator;
    const t = deToOwnedSlice(ctx, arena, deGetArg(argc, argv, 0)) catch return jsException();
    defer unsafe { arena.free(t); }
    const d = deToOwnedSlice(ctx, arena, deGetArg(argc, argv, 1)) catch return jsException();
    defer unsafe { arena.free(d); }

    if (!deIsValidPiTarget(t) || deIndexOfSubstr(d, "?>") != null) {
        return deThrowDomEx(ctx, "String contains an invalid character", "InvalidCharacterError");
    }

    const factory = deGetGlobalOrFallback(ctx, global, "__capsurf_createProcessingInstruction");
    defer JS_FreeValue(ctx, factory);
    if (!JS_IsFunction(ctx, factory)) {
        return deThrowDomEx(ctx, "This operation is not supported.", "NotSupportedError");
    }
    const tv = jsNewString(ctx, t);
    defer JS_FreeValue(ctx, tv);
    const dv = jsNewString(ctx, d);
    defer JS_FreeValue(ctx, dv);
    let args: [2]JSValue = [tv, dv];
    const node = JS_Call(ctx, factory, jsUndefined(), 2, &args);
    if (jsIsException(node)) return node;
    if (deIsObj(node)) {
        * = JS_DefinePropertyValueStr(ctx, node, "ownerDocument", JS_DupValue(ctx, this_val), DE_PROP_C_W);
        webidlBindReceiverRealmProto(ctx, node, this_val, "ProcessingInstruction");
    }
    return node;
}

// ============================================================================
// Section 3: createElementNS
// ============================================================================

fn deIsValidElementLocalName(s: []const u8): bool {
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

fn deIsValidNamespacePrefix(s: []const u8): bool {
    if (s.len == 0) return false;
    let view = std.unicode.Utf8View.init(s) catch return false;
    let it = view.iterator();
    while (cp := it.nextCodepoint()) {
        if (cp == 0 || cp == '\t' || cp == '\n' || cp == 0x0C || cp == '\r' || cp == ' ' || cp == '/' || cp == '>') return false;
    }
    return true;
}

@c fn qjs_de_orig_create_element_ns_fallback(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_ce = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };
    const tag_arg = deGetArg(argc, argv, 1);

    let el = jsNull();
    if (JS_IsFunction(ctx, orig_ce)) {
        const arena_fb = std.heap.c_allocator;
        const qn_fb = deToOwnedSlice(ctx, arena_fb, tag_arg) catch return jsException();
        defer arena_fb.free(qn_fb);
        if (colon_fb := deIndexOfByte(qn_fb, ':')) {
            const loc_fb = jsNewString(ctx, qn_fb[colon_fb + 1 .. qn_fb.len]);
            if (argc >= 3) {
                let args: [2]JSValue = [loc_fb, unsafe { argv[2] }];
                el = JS_Call(ctx, orig_ce, this_val, 2, &args);
            } else {
                let args: [1]JSValue = [loc_fb];
                el = JS_Call(ctx, orig_ce, this_val, 1, &args);
            }
            JS_FreeValue(ctx, loc_fb);
        } else {
            if (argc >= 3) {
                let args: [2]JSValue = [tag_arg, unsafe { argv[2] }];
                el = JS_Call(ctx, orig_ce, this_val, 2, &args);
            } else {
                let args: [1]JSValue = [tag_arg];
                el = JS_Call(ctx, orig_ce, this_val, 1, &args);
            }
        }
        if (jsIsException(el)) return el;
    }
    if (!jsToBool(ctx, el)) {
        JS_FreeValue(ctx, el);
        const el_ctor = deGetGlobalOrFallback(ctx, global, "Element");
        defer JS_FreeValue(ctx, el_ctor);
        const el_proto = if (deIsObj(el_ctor) || JS_IsFunction(ctx, el_ctor)) JS_GetPropertyStr(ctx, el_ctor, "prototype") else jsUndefined();
        defer JS_FreeValue(ctx, el_proto);
        if (deIsObj(el_proto)) {
            el = deObjectCreate(ctx, global, el_proto);
        } else {
            el = JS_NewObject(ctx);
        }
        const arena = std.heap.c_allocator;
        const tn = deToOwnedSlice(ctx, arena, tag_arg) catch return jsException();
        defer unsafe { arena.free(tn); }
        const lower = deAsciiLowerAlloc(arena, tn) catch return jsException();
        defer unsafe { arena.free(lower); }
        let upper = unsafe { arena.alloc(u8, tn.len) } catch return jsException();
        defer unsafe { arena.free(upper); }
        let i: usize = 0;
        while (i < tn.len) : (i += 1) {
            const ch = tn[i];
            upper[i] = if (ch >= 'a' && ch <= 'z') ch - 32 else ch;
        }
        * = JS_SetPropertyStr(ctx, el, "localName", jsNewString(ctx, lower));
        * = JS_SetPropertyStr(ctx, el, "tagName", jsNewString(ctx, upper));
    }
    return el;
}

struct DeValidatedNS {
    ok: bool,
    has_ns: bool,
    ns_slice: []u8,
    qname: []u8,
    has_prefix: bool,
    colon_idx: usize,
}

fn deValidateCreateElementNSArgs(ctx: *JSContext, doc: JSValue, arena: std.mem.Allocator, ns_arg: JSValue, tag_arg: JSValue): DeValidatedNS {
    let res = DeValidatedNS{
        ok: false,
        has_ns: false,
        ns_slice: de_empty_u8[0..0],
        qname: de_empty_u8[0..0],
        has_prefix: false,
        colon_idx: 0,
    };
    if (!jsIsUndefined(ns_arg) && !jsIsNull(ns_arg)) {
        const s = deToOwnedSlice(ctx, arena, ns_arg) catch return res;
        if (s.len > 0) {
            res.has_ns = true;
            res.ns_slice = s;
        } else {
            unsafe { arena.free(s); }
        }
    }
    const qname = deToOwnedSlice(ctx, arena, tag_arg) catch {
        if (res.has_ns) unsafe { arena.free(res.ns_slice); }
        res.has_ns = false;
        return res;
    };
    res.qname = qname;

    const colon_opt = deIndexOfByte(qname, ':');
    const prefix_slice: []const u8 = if (colon_opt != null) qname[0..colon_opt.?] else "";
    const local_slice: []const u8 = if (colon_opt != null) qname[colon_opt.? + 1 .. qname.len] else qname;
    const has_prefix = colon_opt != null;
    if (colon_opt != null) {
        res.has_prefix = true;
        res.colon_idx = colon_opt.?;
    }

    if (has_prefix) {
        if (!deIsValidNamespacePrefix(prefix_slice) || !deIsValidElementLocalName(local_slice)) {
            * = deThrowDomExForDoc(ctx, doc, "Failed to execute 'createElementNS' on 'Document': The qualified name provided contains an invalid character.", "InvalidCharacterError");
            return res;
        }
    } else {
        if (!deIsValidElementLocalName(qname)) {
            * = deThrowDomExForDoc(ctx, doc, "Failed to execute 'createElementNS' on 'Document': The qualified name provided contains an invalid character.", "InvalidCharacterError");
            return res;
        }
    }

    const XML_NS: []const u8 = "http://www.w3.org/XML/1998/namespace";
    const XMLNS_NS: []const u8 = "http://www.w3.org/2000/xmlns/";
    const is_xml_ns = res.has_ns && std.mem.eql(u8, res.ns_slice, XML_NS);
    const is_xmlns_ns = res.has_ns && std.mem.eql(u8, res.ns_slice, XMLNS_NS);
    if (has_prefix && !res.has_ns) {
        * = deThrowDomExForDoc(ctx, doc, "Failed to execute 'createElementNS' on 'Document': A prefix cannot be used when namespace is null.", "NamespaceError");
        return res;
    }
    if (has_prefix && std.mem.eql(u8, prefix_slice, "xml") && !is_xml_ns) {
        * = deThrowDomExForDoc(ctx, doc, "Failed to execute 'createElementNS' on 'Document': The 'xml' prefix requires the XML namespace.", "NamespaceError");
        return res;
    }
    if ((std.mem.eql(u8, qname, "xmlns") || (has_prefix && std.mem.eql(u8, prefix_slice, "xmlns"))) && !is_xmlns_ns) {
        * = deThrowDomExForDoc(ctx, doc, "Failed to execute 'createElementNS' on 'Document': The 'xmlns' prefix/name requires the XMLNS namespace.", "NamespaceError");
        return res;
    }
    if (is_xmlns_ns && !std.mem.eql(u8, qname, "xmlns") && !(has_prefix && std.mem.eql(u8, prefix_slice, "xmlns"))) {
        * = deThrowDomExForDoc(ctx, doc, "Failed to execute 'createElementNS' on 'Document': The XMLNS namespace requires 'xmlns'.", "NamespaceError");
        return res;
    }

    res.ok = true;
    return res;
}

struct DeOptCer {
    ok: bool,
    has_cer: bool,
    cer: JSValue,
}

fn deExtractOptCustomElementRegistry(ctx: *JSContext, global: JSValue, opts_arg: JSValue): DeOptCer {
    let res = DeOptCer{ ok: true, has_cer: false, cer: jsNull() };
    if (!deIsObj(opts_arg)) return res;
    const cer_v = JS_GetPropertyStr(ctx, opts_arg, "customElementRegistry");
    if (jsIsException(cer_v)) {
        res.ok = false;
        return res;
    }
    if (!jsIsUndefined(cer_v)) {
        if (jsIsNull(cer_v)) {
            res.has_cer = true;
            res.cer = jsNull();
        } else if (!deIsObj(cer_v)) {
            JS_FreeValue(ctx, cer_v);
            * = webidlThrowTypeError(ctx, "Failed to execute 'createElementNS' on 'Document': Failed to read the 'customElementRegistry' property from 'ElementCreationOptions': Failed to convert value to 'CustomElementRegistry'.");
            res.ok = false;
            return res;
        } else {
            const cer_ctor = deGetGlobalOrFallback(ctx, global, "CustomElementRegistry");
            const cer_proto = JS_GetPropertyStr(ctx, cer_ctor, "prototype");
            const is_cer_inst = deIsInstanceOf(ctx, cer_proto, cer_v);
            JS_FreeValue(ctx, cer_proto);
            JS_FreeValue(ctx, cer_ctor);
            if (!is_cer_inst) {
                JS_FreeValue(ctx, cer_v);
                * = webidlThrowTypeError(ctx, "Failed to execute 'createElementNS' on 'Document': Failed to read the 'customElementRegistry' property from 'ElementCreationOptions': Failed to convert value to 'CustomElementRegistry'.");
                res.ok = false;
                return res;
            }
            res.has_cer = true;
            res.cer = JS_DupValue(ctx, cer_v);
        }
    }
    JS_FreeValue(ctx, cer_v);
    return res;
}

@c fn qjs_de_doc_create_element_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'createElementNS' on 'Document': 2 arguments required.");
    const orig_ns = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };
    const up_set = unsafe { func_data[2] };

    const ns_arg = deGetArg(argc, argv, 0);
    const tag_arg = deGetArg(argc, argv, 1);
    const opts_arg = deGetArg(argc, argv, 2);

    const arena = std.heap.c_allocator;
    const v = deValidateCreateElementNSArgs(ctx, this_val, arena, ns_arg, tag_arg);
    defer if (v.has_ns) unsafe { arena.free(v.ns_slice); }
    defer if (v.qname.len > 0) unsafe { arena.free(v.qname); }
    if (!v.ok) return jsException();

    const opt_cer = deExtractOptCustomElementRegistry(ctx, global, opts_arg);
    defer if (opt_cer.has_cer) JS_FreeValue(ctx, opt_cer.cer);
    if (!opt_cer.ok) return jsException();

    const has_ns = v.has_ns;
    const ns_slice = v.ns_slice;
    const qname = v.qname;
    const has_prefix = v.has_prefix;
    const prefix_slice: []const u8 = if (has_prefix) qname[0..v.colon_idx] else "";
    const local_slice: []const u8 = if (has_prefix) qname[v.colon_idx + 1 .. qname.len] else qname;
    const ns_val = if (has_ns) jsNewString(ctx, ns_slice) else jsNull();
    defer JS_FreeValue(ctx, ns_val);

    const is_html_ns = has_ns && std.mem.eql(u8, ns_slice, DE_HTML_NS);
    const is_svg_ns = has_ns && std.mem.eql(u8, ns_slice, DE_SVG_NS);
    const is_mathml_ns = has_ns && std.mem.eql(u8, ns_slice, "http://www.w3.org/1998/Math/MathML");

    let has_is_opt = false;
    let is_opt_val = jsNull();
    defer if (has_is_opt) JS_FreeValue(ctx, is_opt_val);
    if (deIsObj(opts_arg)) {
        const is_v = JS_GetPropertyStr(ctx, opts_arg, "is");
        if (jsIsException(is_v)) return is_v;
        if (!jsIsUndefined(is_v) && !jsIsNull(is_v)) {
            const is_s = deToOwnedSlice(ctx, arena, is_v) catch {
                JS_FreeValue(ctx, is_v);
                return jsException();
            };
            has_is_opt = true;
            is_opt_val = jsNewString(ctx, is_s);
            unsafe { arena.free(is_s); }
        }
        JS_FreeValue(ctx, is_v);
    }

    let el = jsUndefined();
    if (argc >= 3 && is_html_ns && !has_is_opt) {
        let ns_args3: [3]JSValue = [ns_arg, tag_arg, opts_arg];
        el = JS_Call(ctx, orig_ns, this_val, 3, &ns_args3);
    } else {
        let ns_args: [2]JSValue = [ns_arg, tag_arg];
        el = JS_Call(ctx, orig_ns, this_val, 2, &ns_args);
    }
    if (jsIsException(el)) return el;

    const gdoc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, gdoc);
    if (!jsToBool(ctx, el) && deIsObj(this_val)) {
        if (deIsObj(gdoc) && !deSameObj(this_val, gdoc)) {
            JS_FreeValue(ctx, el);
            if (argc >= 3 && is_html_ns && !has_is_opt) {
                let ns_args3: [3]JSValue = [ns_arg, tag_arg, opts_arg];
                el = JS_Call(ctx, orig_ns, gdoc, 3, &ns_args3);
            } else {
                let ns_args: [2]JSValue = [ns_arg, tag_arg];
                el = JS_Call(ctx, orig_ns, gdoc, 2, &ns_args);
            }
            if (jsIsException(el)) return el;
        }
    }
    if (deIsObj(el) && deIsObj(this_val) && (!deIsObj(gdoc) || !deSameObj(this_val, gdoc))) {
        deSetOwnerDoc(ctx, global, el, this_val);
    }

    if (deIsObj(el)) {
        if (opt_cer.has_cer) {
            * = JS_DefinePropertyValueStr(ctx, el, "_hasCustomElementRegistry", jsBool(true), DE_PROP_C_W);
            * = JS_DefinePropertyValueStr(ctx, el, "_customElementRegistry", JS_DupValue(ctx, opt_cer.cer), DE_PROP_C_W);
        }
        const local_lower = deAsciiLowerAlloc(arena, local_slice) catch return jsException();
        defer unsafe { arena.free(local_lower); }
        const local_is_lower = std.mem.eql(u8, local_slice, local_lower);
        const defer_html_prefix = is_html_ns && local_is_lower && has_prefix;

        * = JS_SetPropertyStr(ctx, el, "_namespaceURI", JS_DupValue(ctx, ns_val));
        if (has_prefix && !defer_html_prefix) {
            * = JS_SetPropertyStr(ctx, el, "_prefix", jsNewString(ctx, prefix_slice));
        } else {
            * = JS_SetPropertyStr(ctx, el, "_prefix", jsNull());
        }
        if (defer_html_prefix) {
            * = JS_SetPropertyStr(ctx, el, "_qname", jsNewString(ctx, local_slice));
        } else {
            * = JS_SetPropertyStr(ctx, el, "_qname", jsNewString(ctx, qname));
        }
        * = JS_SetPropertyStr(ctx, el, "_viaNS", jsBool(true));
        * = JS_SetPropertyStr(ctx, el, "_localNameOverride", jsNewString(ctx, local_slice));
        deDefineValuePropSafe(ctx, global, el, "namespaceURI", ns_val, true, true, true);

        if (!is_html_ns || has_prefix || !local_is_lower) {
            deWeakSetDelete(ctx, up_set, el);
            let non_html_nid: i32 = -1;
            const nid_v = JS_GetPropertyStr(ctx, el, "_nid");
            if (deIsNum(nid_v)) {
                * = JS_ToInt32(ctx, &non_html_nid, nid_v);
            } else {
                const id_v = JS_GetPropertyStr(ctx, el, "_id");
                if (deIsNum(id_v)) {
                    * = JS_ToInt32(ctx, &non_html_nid, id_v);
                }
                JS_FreeValue(ctx, id_v);
            }
            JS_FreeValue(ctx, nid_v);
            if (non_html_nid > 0) {
                const up_nids = JS_GetPropertyStr(ctx, global, "__capsurf_upgradedCustomNodeIds");
                if (deIsObj(up_nids)) {
                    const del_fn = JS_GetPropertyStr(ctx, up_nids, "delete");
                    if (JS_IsFunction(ctx, del_fn)) {
                        let dargs: [1]JSValue = [jsInt(non_html_nid)];
                        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, del_fn, up_nids, 1, &dargs)));
                    }
                    JS_FreeValue(ctx, del_fn);
                }
                JS_FreeValue(ctx, up_nids);
            }

            if (!is_html_ns) {
                let target_el_proto = jsUndefined();
                if (deIsObj(this_val)) {
                    const dv = JS_GetPropertyStr(ctx, this_val, "defaultView");
                    if (deIsObj(dv) && !deSameObj(dv, global)) {
                        const dv_el = JS_GetPropertyStr(ctx, dv, "Element");
                        const gt_el = deGetGlobalOrFallback(ctx, global, "Element");
                        if ((deIsObj(dv_el) || JS_IsFunction(ctx, dv_el)) && !deSameObj(dv_el, gt_el)) {
                            target_el_proto = JS_GetPropertyStr(ctx, dv_el, "prototype");
                        }
                        JS_FreeValue(ctx, dv_el);
                        JS_FreeValue(ctx, gt_el);
                    }
                    JS_FreeValue(ctx, dv);
                }
                if (!deIsObj(target_el_proto)) {
                    JS_FreeValue(ctx, target_el_proto);
                    const el_ctor = deGetGlobalOrFallback(ctx, global, "Element");
                    if (deIsObj(el_ctor) || JS_IsFunction(ctx, el_ctor)) {
                        target_el_proto = JS_GetPropertyStr(ctx, el_ctor, "prototype");
                    }
                    JS_FreeValue(ctx, el_ctor);
                }
                if (deIsObj(target_el_proto)) {
                    * = JS_SetPrototype(ctx, el, target_el_proto);
                }
                JS_FreeValue(ctx, target_el_proto);
            } else if (has_prefix && local_is_lower) {
                const up_el = deCallUpgradeElement(ctx, global, el);
                JS_FreeValue(ctx, el);
                el = up_el;
            } else {
                const unk_ctor = deGetGlobalOrFallback(ctx, global, "HTMLUnknownElement");
                if (deIsObj(unk_ctor) || JS_IsFunction(ctx, unk_ctor)) {
                    const unk_proto = JS_GetPropertyStr(ctx, unk_ctor, "prototype");
                    if (deIsObj(unk_proto)) {
                        * = JS_SetPrototype(ctx, el, unk_proto);
                    }
                    JS_FreeValue(ctx, unk_proto);
                }
                JS_FreeValue(ctx, unk_ctor);
            }

            if (is_svg_ns || is_mathml_ns) {
                const up_el = deCallUpgradeElement(ctx, global, el);
                JS_FreeValue(ctx, el);
                el = up_el;
            }
        }

        let is_custom_el_ns = false;
        if (is_html_ns && local_is_lower) {
            deWeakSetDelete(ctx, up_set, el);
            const skip_ce_lookup = opt_cer.has_cer && jsIsNull(opt_cer.cer);
            let registry = jsNull();
            if (skip_ce_lookup) {
                registry = jsNull();
            } else if (opt_cer.has_cer) {
                registry = JS_DupValue(ctx, opt_cer.cer);
            } else {
                const dv = if (deIsObj(this_val)) JS_GetPropertyStr(ctx, this_val, "defaultView") else jsUndefined();
                if (deIsObj(dv)) {
                    const dv_ce = JS_GetPropertyStr(ctx, dv, "customElements");
                    if (deIsObj(dv_ce)) {
                        registry = dv_ce;
                    } else {
                        JS_FreeValue(ctx, dv_ce);
                    }
                }
                JS_FreeValue(ctx, dv);
                if (!deIsObj(registry) && deIsObj(this_val)) {
                    const g_doc = JS_GetPropertyStr(ctx, global, "document");
                    if (deSameObj(this_val, g_doc)) {
                        registry = deGetGlobalOrFallback(ctx, global, "customElements");
                    }
                    JS_FreeValue(ctx, g_doc);
                }
            }
            let upgraded_ce = false;
            if (has_is_opt) {
                * = JS_DefinePropertyValueStr(ctx, el, "_isValue", JS_DupValue(ctx, is_opt_val), DE_PROP_C_W);
            }
            if (!skip_ce_lookup && has_is_opt) {
                const get_def = deGetGlobalOrFallback(ctx, global, "__capsurf_getCustomElementDefinition");
                if (JS_IsFunction(ctx, get_def)) {
                    let ed = jsNull();
                    if (deIsObj(registry)) {
                        let d_args: [2]JSValue = [is_opt_val, registry];
                        ed = deClearException(ctx, JS_Call(ctx, get_def, jsUndefined(), 2, &d_args));
                    } else {
                        let d_args: [1]JSValue = [is_opt_val];
                        ed = deClearException(ctx, JS_Call(ctx, get_def, jsUndefined(), 1, &d_args));
                    }
                    if (deIsObj(ed)) {
                        const ext_v = JS_GetPropertyStr(ctx, ed, "extendsTag");
                        let ext_matches = false;
                        if (deIsStr(ext_v)) {
                            const es = deToOwnedSlice(ctx, arena, ext_v) catch "";
                            if (es.len > 0) {
                                ext_matches = std.mem.eql(u8, es, local_slice);
                                unsafe { arena.free(es); }
                            }
                        }
                        JS_FreeValue(ctx, ext_v);
                        if (ext_matches) {
                            const ctor = JS_GetPropertyStr(ctx, ed, "constructor");
                            if (JS_IsFunction(ctx, ctor)) {
                                const cproto = JS_GetPropertyStr(ctx, ctor, "prototype");
                                const already = deIsObj(cproto) && deIsInstanceOf(ctx, cproto, el);
                                if (!already) {
                                    deWeakSetAdd(ctx, up_set, el);
                                    const up_ce = deGetGlobalOrFallback(ctx, global, "upgradeCustomElement");
                                    if (JS_IsFunction(ctx, up_ce)) {
                                        const orig_proto = JS_GetPrototype(ctx, el);
                                        defer JS_FreeValue(ctx, orig_proto);
                                        webidlBindReceiverRealmProto(ctx, el, this_val, "Element");
                                        const opts = JS_NewObject(ctx);
                                        * = JS_SetPropertyStr(ctx, opts, "tagName", JS_GetPropertyStr(ctx, ed, "name"));
                                        * = JS_SetPropertyStr(ctx, opts, "is", JS_DupValue(ctx, is_opt_val));
                                        let uargs: [3]JSValue = [el, ctor, opts];
                                        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, up_ce, jsUndefined(), 3, &uargs)));
                                        JS_FreeValue(ctx, opts);
                                        const st_v = JS_GetPropertyStr(ctx, el, "_customElementState");
                                        if (st_v.tag == JS_TAG_STRING) {
                                            let slen: usize = 0;
                                            const scs = JS_ToCStringLen2(ctx, &slen, st_v, 0);
                                            if (scs != null) {
                                                const failed = std.mem.eql(u8, unsafe { scs.?[0..slen] }, "failed");
                                                JS_FreeCString(ctx, scs);
                                                if (failed && deIsObj(orig_proto)) {
                                                    * = JS_SetPrototype(ctx, el, orig_proto);
                                                }
                                            }
                                        }
                                        JS_FreeValue(ctx, st_v);
                                    } else {
                                        if (deIsObj(cproto)) {
                                            * = JS_SetPrototype(ctx, el, cproto);
                                        }
                                        const hel = deGetGlobalOrFallback(ctx, global, "HTMLElement");
                                        if (deIsObj(hel) || JS_IsFunction(ctx, hel)) {
                                            * = JS_SetPropertyStr(ctx, hel, "_upgradeTarget", JS_DupValue(ctx, el));
                                        }
                                        let empty: [0]JSValue = [];
                                        JS_FreeValue(ctx, deClearException(ctx, JS_CallConstructor(ctx, ctor, 0, &empty)));
                                        if (deIsObj(hel) || JS_IsFunction(ctx, hel)) {
                                            * = JS_SetPropertyStr(ctx, hel, "_upgradeTarget", jsNull());
                                        }
                                        JS_FreeValue(ctx, hel);
                                    }
                                    JS_FreeValue(ctx, up_ce);
                                }
                                upgraded_ce = true;
                                is_custom_el_ns = true;
                                JS_FreeValue(ctx, cproto);
                            }
                            JS_FreeValue(ctx, ctor);
                        }
                    }
                    JS_FreeValue(ctx, ed);
                }
                JS_FreeValue(ctx, get_def);
            } else if (!skip_ce_lookup && deIsObj(registry)) {
                const get_fn = JS_GetPropertyStr(ctx, registry, "get");
                if (JS_IsFunction(ctx, get_fn)) {
                    const tag_js = jsNewString(ctx, local_slice);
                    let gargs: [1]JSValue = [tag_js];
                    const ctor = deClearException(ctx, JS_Call(ctx, get_fn, registry, 1, &gargs));
                    if (JS_IsFunction(ctx, ctor)) {
                        const cproto = JS_GetPropertyStr(ctx, ctor, "prototype");
                        const already = deIsObj(cproto) && deIsInstanceOf(ctx, cproto, el);
                        if (!already) {
                            deWeakSetAdd(ctx, up_set, el);
                            const up_ce = deGetGlobalOrFallback(ctx, global, "upgradeCustomElement");
                            if (JS_IsFunction(ctx, up_ce)) {
                                const opts = JS_NewObject(ctx);
                                * = JS_SetPropertyStr(ctx, opts, "tagName", JS_DupValue(ctx, tag_js));
                                if (deIsObj(this_val)) {
                                    * = JS_SetPropertyStr(ctx, opts, "checkCreateElementInvariants", jsBool(true));
                                    * = JS_SetPropertyStr(ctx, opts, "ownerDocument", JS_DupValue(ctx, this_val));
                                }
                                let uargs: [3]JSValue = [el, ctor, opts];
                                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, up_ce, jsUndefined(), 3, &uargs)));
                                JS_FreeValue(ctx, opts);
                                const st_v = JS_GetPropertyStr(ctx, el, "_customElementState");
                                if (st_v.tag == JS_TAG_STRING) {
                                    let slen: usize = 0;
                                    const scs = JS_ToCStringLen2(ctx, &slen, st_v, 0);
                                    if (scs != null) {
                                        const failed = std.mem.eql(u8, unsafe { scs.?[0..slen] }, "failed");
                                        JS_FreeCString(ctx, scs);
                                        if (failed) {
                                            const unk_ctor = deGetGlobalOrFallback(ctx, global, "HTMLUnknownElement");
                                            if (deIsObj(unk_ctor) || JS_IsFunction(ctx, unk_ctor)) {
                                                const unk_proto = JS_GetPropertyStr(ctx, unk_ctor, "prototype");
                                                if (deIsObj(unk_proto)) {
                                                    * = JS_SetPrototype(ctx, el, unk_proto);
                                                }
                                                JS_FreeValue(ctx, unk_proto);
                                            }
                                            JS_FreeValue(ctx, unk_ctor);
                                        }
                                    }
                                }
                                JS_FreeValue(ctx, st_v);
                            } else {
                                if (deIsObj(cproto)) {
                                    * = JS_SetPrototype(ctx, el, cproto);
                                }
                                const hel = deGetGlobalOrFallback(ctx, global, "HTMLElement");
                                if (deIsObj(hel) || JS_IsFunction(ctx, hel)) {
                                    * = JS_SetPropertyStr(ctx, hel, "_upgradeTarget", JS_DupValue(ctx, el));
                                }
                                let empty: [0]JSValue = [];
                                JS_FreeValue(ctx, deClearException(ctx, JS_CallConstructor(ctx, ctor, 0, &empty)));
                                if (deIsObj(hel) || JS_IsFunction(ctx, hel)) {
                                    * = JS_SetPropertyStr(ctx, hel, "_upgradeTarget", jsNull());
                                }
                                JS_FreeValue(ctx, hel);
                            }
                            JS_FreeValue(ctx, up_ce);
                        }
                        upgraded_ce = true;
                        is_custom_el_ns = true;
                        JS_FreeValue(ctx, cproto);
                    }
                    JS_FreeValue(ctx, ctor);
                    JS_FreeValue(ctx, tag_js);
                }
                JS_FreeValue(ctx, get_fn);
            }
            JS_FreeValue(ctx, registry);

            if (!upgraded_ce) {
                const up_el = deCallUpgradeElement(ctx, global, el);
                JS_FreeValue(ctx, el);
                el = up_el;
            }
        }

        if (defer_html_prefix) {
            * = JS_SetPropertyStr(ctx, el, "_prefix", jsNewString(ctx, prefix_slice));
            * = JS_SetPropertyStr(ctx, el, "_qname", jsNewString(ctx, qname));
        }

        if (is_html_ns && std.mem.eql(u8, local_slice, "script")) {
            const gt = JS_GetGlobalObject(ctx);
            const mark_fn = JS_GetPropertyStr(ctx, gt, "__capsurf_markScriptForceAsync");
            if (JS_IsFunction(ctx, mark_fn)) {
                let margs: [1]JSValue = [el];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, mark_fn, jsUndefined(), 1, &margs)));
            }
            JS_FreeValue(ctx, mark_fn);
            JS_FreeValue(ctx, gt);
        }
        if (!is_custom_el_ns) {
            webidlBindReceiverRealmProto(ctx, el, this_val, "Element");
        }
    }
    return el;
}

@c fn qjs_de_parsed_doc_create_element_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'createElementNS' on 'Document': 2 arguments required.");
    const orig_pd_ns = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };

    const ns_arg = deGetArg(argc, argv, 0);
    const tag_arg = deGetArg(argc, argv, 1);
    const opts_arg = deGetArg(argc, argv, 2);

    const arena = std.heap.c_allocator;
    const v = deValidateCreateElementNSArgs(ctx, this_val, arena, ns_arg, tag_arg);
    defer if (v.has_ns) unsafe { arena.free(v.ns_slice); }
    defer if (v.qname.len > 0) unsafe { arena.free(v.qname); }
    if (!v.ok) return jsException();

    const opt_cer = deExtractOptCustomElementRegistry(ctx, global, opts_arg);
    defer if (opt_cer.has_cer) JS_FreeValue(ctx, opt_cer.cer);
    if (!opt_cer.ok) return jsException();

    const ns_val = if (v.has_ns) jsNewString(ctx, v.ns_slice) else jsNull();
    defer JS_FreeValue(ctx, ns_val);

    let el = jsUndefined();
    if (argc >= 3) {
        let ns_args3: [3]JSValue = [ns_arg, tag_arg, opts_arg];
        el = JS_Call(ctx, orig_pd_ns, this_val, 3, &ns_args3);
    } else {
        let ns_args: [2]JSValue = [ns_arg, tag_arg];
        el = JS_Call(ctx, orig_pd_ns, this_val, 2, &ns_args);
    }
    if (jsIsException(el) || !deIsObj(el)) return el;

    if (opt_cer.has_cer) {
        * = JS_DefinePropertyValueStr(ctx, el, "_hasCustomElementRegistry", jsBool(true), DE_PROP_C_W);
        * = JS_DefinePropertyValueStr(ctx, el, "_customElementRegistry", JS_DupValue(ctx, opt_cer.cer), DE_PROP_C_W);
    }

    const prefix_slice: []const u8 = if (v.has_prefix) v.qname[0..v.colon_idx] else "";
    const local_slice: []const u8 = if (v.has_prefix) v.qname[v.colon_idx + 1 .. v.qname.len] else v.qname;
    const pfx_val = if (v.has_prefix) jsNewString(ctx, prefix_slice) else jsNull();
    defer JS_FreeValue(ctx, pfx_val);
    const local_val = jsNewString(ctx, local_slice);
    defer JS_FreeValue(ctx, local_val);

    deSetOwnerDoc(ctx, global, el, this_val);
    deDefineValuePropSafe(ctx, global, el, "namespaceURI", ns_val, true, true, true);
    deDefineValuePropSafe(ctx, global, el, "prefix", pfx_val, true, true, true);
    deDefineValuePropSafe(ctx, global, el, "localName", local_val, true, true, true);
    * = JS_SetPropertyStr(ctx, el, "_qname", jsNewString(ctx, v.qname));
    webidlBindReceiverRealmProto(ctx, el, this_val, "Element");
    return el;
}

// ============================================================================
// Section 4: adoptNode
// ============================================================================

fn deBumpCssomEpoch(ctx: *JSContext, global: JSValue) {
    if (!deIsObj(global)) return;
    const ep_v = JS_GetPropertyStr(ctx, global, "__capsurf_cssom_epoch");
    let ep_n: f64 = 0.0;
    if (deIsNum(ep_v)) {
        * = JS_ToFloat64(ctx, &ep_n, ep_v);
    }
    JS_FreeValue(ctx, ep_v);
    * = JS_SetPropertyStr(ctx, global, "__capsurf_cssom_epoch", jsFloat(ep_n + 1.0));
}

fn deIsInertTemplateDocOf(ctx: *JSContext, host_doc: JSValue, maybe_inert: JSValue): bool {
    if (!deIsObj(host_doc) || !deIsObj(maybe_inert)) return false;
    let cur = JS_DupValue(ctx, host_doc);
    let step: i32 = 0;
    while (step < 4) : (step += 1) {
        const next = JS_GetPropertyStr(ctx, cur, "_inertTemplateDoc");
        JS_FreeValue(ctx, cur);
        if (!deIsObj(next)) {
            JS_FreeValue(ctx, next);
            return false;
        }
        if (deSameObj(next, maybe_inert)) {
            JS_FreeValue(ctx, next);
            return true;
        }
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn deAdoptSubtree(ctx: *JSContext, global: JSValue, n: JSValue, old_doc: JSValue, new_doc: JSValue) {
    if (!deIsObj(n)) return;
    deDefineValuePropSafe(ctx, global, n, "ownerDocument", new_doc, true, true, false);
    const nt = deGetNodeType(ctx, n);
    if (nt == 11) {
        const host = JS_GetPropertyStr(ctx, n, "host");
        const has_host = jsToBool(ctx, host);
        JS_FreeValue(ctx, host);
        if (has_host) {
            let eff_old = if (deIsObj(old_doc)) JS_GetPropertyStr(ctx, old_doc, "_hostDoc") else jsUndefined();
            if (!jsToBool(ctx, eff_old)) {
                JS_FreeValue(ctx, eff_old);
                eff_old = JS_DupValue(ctx, old_doc);
            }
            let eff_new = if (deIsObj(new_doc)) JS_GetPropertyStr(ctx, new_doc, "_hostDoc") else jsUndefined();
            if (!jsToBool(ctx, eff_new)) {
                JS_FreeValue(ctx, eff_new);
                eff_new = JS_DupValue(ctx, new_doc);
            }
            const same_doc_family =
                deIsObj(eff_old) &&
                deIsObj(eff_new) &&
                (deSameObj(eff_old, eff_new) || deIsInertTemplateDocOf(ctx, eff_old, eff_new) || deIsInertTemplateDocOf(ctx, eff_new, eff_old));
            if (deIsObj(eff_old) && deIsObj(eff_new) && !same_doc_family) {
                const ass = JS_GetPropertyStr(ctx, n, "adoptedStyleSheets");
                if (JS_IsArray(ass)) {
                    const prev_len = deGetArrayLen(ctx, ass);
                    * = JS_SetPropertyStr(ctx, ass, "length", jsInt(0));
                    if (prev_len > 0) {
                        deBumpCssomEpoch(ctx, global);
                    }
                }
                JS_FreeValue(ctx, ass);
            }
            JS_FreeValue(ctx, eff_old);
            JS_FreeValue(ctx, eff_new);
        }
    }
    if (nt == 1) {
        const attrs = JS_GetPropertyStr(ctx, n, "attributes");
        if (deIsObj(attrs)) {
            const alen = deGetArrayLen(ctx, attrs);
            let ai: i32 = 0;
            while (ai < alen) : (ai += 1) {
                const a = JS_GetPropertyUint32(ctx, attrs, @as(u32, ai));
                if (deIsObj(a)) {
                    deDefineValuePropSafe(ctx, global, a, "ownerDocument", new_doc, true, true, false);
                }
                JS_FreeValue(ctx, a);
            }
        }
        JS_FreeValue(ctx, attrs);

        if (!deSameObj(old_doc, new_doc)) {
            let acb = JS_GetPropertyStr(ctx, n, "adoptedCallback");
            if (!JS_IsFunction(ctx, acb)) {
                JS_FreeValue(ctx, acb);
                acb = jsUndefined();
                const get_cb = deGetGlobalOrFallback(ctx, global, "__capsurf_getCustomElementCallback");
                if (JS_IsFunction(ctx, get_cb)) {
                    const name_val = jsNewString(ctx, "adoptedCallback");
                    let args_cb: [2]JSValue = [n, name_val];
                    acb = deClearException(ctx, unsafe { JS_Call(ctx, get_cb, global, 2, @ptrCast(&args_cb[0])) });
                    JS_FreeValue(ctx, name_val);
                }
                JS_FreeValue(ctx, get_cb);
            }
            if (JS_IsFunction(ctx, acb)) {
                const rq_ad = JS_GetPropertyStr(ctx, global, "__capsurf_ce_rq");
                if (deIsObj(rq_ad)) {
                    const ef_ad = JS_GetPropertyStr(ctx, rq_ad, "enqueueAndFlushEl");
                    if (JS_IsFunction(ctx, ef_ad)) {
                        const k_ad = jsNewString(ctx, "adopted");
                        let eargs_ad: [5]JSValue = [n, k_ad, acb, old_doc, new_doc];
                        JS_FreeValue(ctx, deClearException(ctx, unsafe { JS_Call(ctx, ef_ad, rq_ad, 5, @ptrCast(&eargs_ad[0])) }));
                        JS_FreeValue(ctx, k_ad);
                        JS_FreeValue(ctx, ef_ad);
                        JS_FreeValue(ctx, rq_ad);
                    } else {
                        JS_FreeValue(ctx, ef_ad);
                        JS_FreeValue(ctx, rq_ad);
                        let args: [2]JSValue = [old_doc, new_doc];
                        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, acb, n, 2, &args)));
                    }
                } else {
                    JS_FreeValue(ctx, rq_ad);
                    let args: [2]JSValue = [old_doc, new_doc];
                    JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, acb, n, 2, &args)));
                }
            }
            JS_FreeValue(ctx, acb);
        }
    }

    let sr = JS_GetPropertyStr(ctx, n, "_shadowRoot");
    if (!deIsObj(sr)) {
        JS_FreeValue(ctx, sr);
        sr = JS_GetPropertyStr(ctx, n, "shadowRoot");
    }
    if (deIsObj(sr)) {
        deAdoptSubtree(ctx, global, sr, old_doc, new_doc);
    }
    JS_FreeValue(ctx, sr);

    let kids = JS_GetPropertyStr(ctx, n, "childNodes");
    if (!deIsObj(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, n, "_children");
    }
    if (deIsObj(kids)) {
        const klen = deGetArrayLen(ctx, kids);
        let i: i32 = 0;
        while (i < klen) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, i));
            deAdoptSubtree(ctx, global, k, old_doc, new_doc);
            JS_FreeValue(ctx, k);
        }
    }
    JS_FreeValue(ctx, kids);
}

@c fn qjs_de_doc_adopt_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'adoptNode' on 'Document': 1 argument required, but only 0 present.");
    const global = unsafe { func_data[0] };
    const node = deGetArg(argc, argv, 0);
    if (!deIsObj(node)) return JS_DupValue(ctx, node);

    const nt = deGetNodeType(ctx, node);
    if (nt == 9) {
        return deThrowDomEx(ctx, "Failed to execute 'adoptNode' on 'Document': The node provided is of type 'DOCUMENT_NODE', which may not be adopted.", "NotSupportedError");
    }

    const sr_ctor = deGetGlobalOrFallback(ctx, global, "ShadowRoot");
    let is_shadow = false;
    if (JS_IsFunction(ctx, sr_ctor)) {
        const sr_proto = JS_GetPropertyStr(ctx, sr_ctor, "prototype");
        if (deIsObj(sr_proto) && deIsInstanceOf(ctx, sr_proto, node)) is_shadow = true;
        JS_FreeValue(ctx, sr_proto);
    }
    JS_FreeValue(ctx, sr_ctor);
    if (!is_shadow && nt == 11) {
        const h = JS_GetPropertyStr(ctx, node, "host");
        const m = JS_GetPropertyStr(ctx, node, "mode");
        if (!jsIsUndefined(h) && !jsIsUndefined(m)) is_shadow = true;
        JS_FreeValue(ctx, h);
        JS_FreeValue(ctx, m);
    }
    if (is_shadow) {
        return deThrowDomEx(ctx, "Failed to execute 'adoptNode' on 'Document': The node provided is a shadow root, which may not be adopted.", "HierarchyRequestError");
    }

    let old_doc = JS_GetPropertyStr(ctx, node, "ownerDocument");
    if (!jsToBool(ctx, old_doc)) {
        JS_FreeValue(ctx, old_doc);
        old_doc = jsNull();
    }
    defer JS_FreeValue(ctx, old_doc);

    const pnode = JS_GetPropertyStr(ctx, node, "parentNode");
    if (deIsObj(pnode)) {
        const rm = JS_GetPropertyStr(ctx, pnode, "removeChild");
        if (JS_IsFunction(ctx, rm)) {
            let rargs: [1]JSValue = [node];
            JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, rm, pnode, 1, &rargs)));
        }
        JS_FreeValue(ctx, rm);
    }
    JS_FreeValue(ctx, pnode);

    deAdoptSubtree(ctx, global, node, old_doc, this_val);
    return JS_DupValue(ctx, node);
}

// ============================================================================
// Section 5: isInShadowTree, getElementById, checkDirSelector, querySelector/All
// ============================================================================

fn deIsInShadowTree(ctx: *JSContext, node: JSValue): bool {
    let cur = JS_DupValue(ctx, node);
    let guard: i32 = 0;
    while (deIsObj(cur) && guard < 4096) : (guard += 1) {
        if (deGetNodeType(ctx, cur) == 11) {
            const host = JS_GetPropertyStr(ctx, cur, "host");
            const has_host = jsToBool(ctx, host);
            JS_FreeValue(ctx, host);
            if (has_host) {
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        const next = JS_GetPropertyStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn deElemMatchesId(ctx: *JSContext, el: JSValue, target_id: []const u8): bool {
    const arena = std.heap.c_allocator;
    let matched = false;
    const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
    if (JS_IsFunction(ctx, ga)) {
        const id_key = jsNewString(ctx, "id");
        let gargs: [1]JSValue = [id_key];
        const attr_id = deClearException(ctx, JS_Call(ctx, ga, el, 1, &gargs));
        JS_FreeValue(ctx, id_key);
        if (!jsIsNull(attr_id) && !jsIsUndefined(attr_id)) {
            const s = deToOwnedSlice(ctx, arena, attr_id) catch "";
            if (s.len > 0 || deIsStr(attr_id)) {
                if (std.mem.eql(u8, s, target_id)) matched = true;
                unsafe { arena.free(s); }
            }
        } else if (jsIsUndefined(attr_id)) {
            const kid = JS_GetPropertyStr(ctx, el, "id");
            if (deIsStr(kid)) {
                const ks = deToOwnedSlice(ctx, arena, kid) catch "";
                if (std.mem.eql(u8, ks, target_id)) matched = true;
                unsafe { arena.free(ks); }
            }
            JS_FreeValue(ctx, kid);
        }
        JS_FreeValue(ctx, attr_id);
    } else {
        const kid = JS_GetPropertyStr(ctx, el, "id");
        if (deIsStr(kid)) {
            const ks = deToOwnedSlice(ctx, arena, kid) catch "";
            if (std.mem.eql(u8, ks, target_id)) matched = true;
            unsafe { arena.free(ks); }
        }
        JS_FreeValue(ctx, kid);
    }
    JS_FreeValue(ctx, ga);
    return matched;
}

fn deFindLightElementById(ctx: *JSContext, global: JSValue, root: JSValue, target_id: []const u8): JSValue {
    if (!deIsObj(root)) return jsNull();
    if (deGetNodeType(ctx, root) == 1 && deElemMatchesId(ctx, root, target_id)) {
        return JS_DupValue(ctx, root);
    }

    let use_cn = false;
    if (!deIsJsDocument(ctx, root)) {
        const nid_v = JS_GetPropertyStr(ctx, root, "_nid");
        if (deIsNum(nid_v)) {
            let nid: i32 = 0;
            * = JS_ToInt32(ctx, &nid, nid_v);
            if (nid > 0) use_cn = true;
        }
        JS_FreeValue(ctx, nid_v);
    }

    let kids = jsUndefined();
    if (use_cn) {
        kids = JS_GetPropertyStr(ctx, root, "childNodes");
    }
    if (!deIsObj(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, root, "_children");
        if (!deIsObj(kids)) {
            JS_FreeValue(ctx, kids);
            kids = JS_GetPropertyStr(ctx, root, "childNodes");
        }
    }
    defer JS_FreeValue(ctx, kids);
    if (!deIsObj(kids)) return jsNull();

    const klen = deGetArrayLen(ctx, kids);
    let i: i32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, @as(u32, i));
        if (!deIsObj(k) || deGetNodeType(ctx, k) != 1) {
            JS_FreeValue(ctx, k);
            continue;
        }
        const found = deFindLightElementById(ctx, global, k, target_id);
        JS_FreeValue(ctx, k);
        if (deIsObj(found)) return found;
        JS_FreeValue(ctx, found);
    }
    return jsNull();
}

@c fn qjs_de_doc_get_element_by_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getElementById' on 'Document': 1 argument required, but only 0 present.");
    const orig = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };
    const id_arg = deGetArg(argc, argv, 0);

    const arena = std.heap.c_allocator;
    const id_str = deToOwnedSlice(ctx, arena, id_arg) catch return jsException();
    defer unsafe { arena.free(id_str); }

    let raw = jsNull();
    if (deIsJsDocument(ctx, this_val) || deHasTruthyProp(ctx, this_val, "_capsurfIdDirty")) {
        const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
        const root = if (jsToBool(ctx, de)) JS_DupValue(ctx, de) else JS_DupValue(ctx, this_val);
        JS_FreeValue(ctx, de);
        raw = deFindLightElementById(ctx, global, root, id_str);
        JS_FreeValue(ctx, root);
    } else {
        let args: [1]JSValue = [id_arg];
        raw = JS_Call(ctx, orig, this_val, 1, &args);
        if (jsIsException(raw)) return raw;
    }

    if (jsToBool(ctx, raw) && deIsInShadowTree(ctx, raw)) {
        JS_FreeValue(ctx, raw);
        const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
        const root = if (jsToBool(ctx, de)) JS_DupValue(ctx, de) else JS_DupValue(ctx, this_val);
        JS_FreeValue(ctx, de);
        raw = deFindLightElementById(ctx, global, root, id_str);
        JS_FreeValue(ctx, root);
    }

    const el = deCallUpgradeElement(ctx, global, raw);
    JS_FreeValue(ctx, raw);
    if (jsToBool(ctx, el)) {
        const set_last = JS_GetPropertyStr(ctx, global, "__capsurf_setLastQueriedNode");
        if (JS_IsFunction(ctx, set_last)) {
            let sargs: [1]JSValue = [el];
            JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, set_last, jsUndefined(), 1, &sargs)));
        }
        JS_FreeValue(ctx, set_last);
    }
    return el;
}

fn deIsValidDirArg(s: []const u8): bool {
    const t = deTrimAscii(s);
    if (t.len == 0) return false;
    const c0 = t[0];
    const ok0 = (c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z') || c0 == '_' || c0 == '-';
    if (!ok0) return false;
    let i: usize = 1;
    while (i < t.len) : (i += 1) {
        const ch = t[i];
        const ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
        if (!ok) return false;
    }
    return true;
}

fn deCheckDirSelector(ctx: *JSContext, sel: []const u8): bool {
    let i: usize = 0;
    while (i + 5 <= sel.len) : (i += 1) {
        if (deStartsWithIgnoreCaseAt(sel, i, ":dir(")) {
            const start = i + 5;
            let end = start;
            while (end < sel.len && sel[end] != ')') : (end += 1) {}
            if (end < sel.len) {
                if (!deIsValidDirArg(sel[start..end])) {
                    * = deThrowDomEx(ctx, "The provided selector is invalid.", "SyntaxError");
                    return false;
                }
                i = end;
            }
        }
    }
    return true;
}

fn deIsSimpleIdSelector(sel: []const u8): ([]const u8)? {
    const t = deTrimAscii(sel);
    if (t.len < 2 || t[0] != '#') return null;
    const id = t[1..t.len];
    const c0 = id[0];
    const ok0 = (c0 >= 'a' && c0 <= 'z') || (c0 >= 'A' && c0 <= 'Z') || c0 == '_' || c0 == '-';
    if (!ok0) return null;
    let i: usize = 1;
    while (i < id.len) : (i += 1) {
        const ch = id[i];
        const ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-';
        if (!ok) return null;
    }
    return id;
}

@c fn qjs_de_doc_tagname_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn qjs_de_doc_query_selector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) return webidlThrowTypeError(ctx, "querySelector: 1 argument required");
    const orig = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };
    const sel_arg = JS_ToString(ctx, unsafe { argv[0] });
    if (jsIsException(sel_arg)) return sel_arg;
    defer JS_FreeValue(ctx, sel_arg);

    const arena = std.heap.c_allocator;
    let sel_str: []u8 = de_empty_u8[0..0];
    let has_sel = false;
    if (!jsIsUndefined(sel_arg) && !jsIsNull(sel_arg)) {
        sel_str = deToOwnedSlice(ctx, arena, sel_arg) catch return jsException();
        has_sel = true;
    }
    defer if (has_sel) unsafe { arena.free(sel_str); }

    if (has_sel && !deCheckDirSelector(ctx, sel_str)) return jsException();

    if (deIsStr(sel_arg) && (deIsJsDocument(ctx, this_val) || deHasTruthyProp(ctx, this_val, "_capsurfIdDirty"))) {
        if (id_part := deIsSimpleIdSelector(sel_str)) {
            const gebi = JS_GetPropertyStr(ctx, this_val, "getElementById");
            if (JS_IsFunction(ctx, gebi)) {
                const id_js = jsNewString(ctx, id_part);
                let gargs: [1]JSValue = [id_js];
                const res = JS_Call(ctx, gebi, this_val, 1, &gargs);
                JS_FreeValue(ctx, id_js);
                JS_FreeValue(ctx, gebi);
                return res;
            }
            JS_FreeValue(ctx, gebi);
        }
    }

    if (deIsJsDocument(ctx, this_val)) {
        const doc_el = JS_GetPropertyStr(ctx, this_val, "documentElement");
        if (!deIsObj(doc_el)) {
            JS_FreeValue(ctx, doc_el);
            return jsNull();
        }
        let sargs: [1]JSValue = [sel_arg];
        const matches_fn = JS_GetPropertyStr(ctx, doc_el, "matches");
        if (JS_IsFunction(ctx, matches_fn)) {
            const m_res = JS_Call(ctx, matches_fn, doc_el, 1, &sargs);
            JS_FreeValue(ctx, matches_fn);
            if (jsIsException(m_res)) {
                JS_FreeValue(ctx, doc_el);
                return m_res;
            }
            const matched = jsToBool(ctx, m_res);
            JS_FreeValue(ctx, m_res);
            if (matched) return doc_el;
        } else {
            JS_FreeValue(ctx, matches_fn);
        }
        const qs_fn = JS_GetPropertyStr(ctx, doc_el, "querySelector");
        if (JS_IsFunction(ctx, qs_fn)) {
            const q_res = JS_Call(ctx, qs_fn, doc_el, 1, &sargs);
            JS_FreeValue(ctx, qs_fn);
            JS_FreeValue(ctx, doc_el);
            return q_res;
        }
        JS_FreeValue(ctx, qs_fn);
        JS_FreeValue(ctx, doc_el);
        return jsNull();
    }

    let args: [1]JSValue = [sel_arg];
    let raw = JS_Call(ctx, orig, this_val, 1, &args);
    if (jsIsException(raw)) return raw;

    if (jsToBool(ctx, raw) && deIsInShadowTree(ctx, raw)) {
        const qsa = JS_GetPropertyStr(ctx, this_val, "querySelectorAll");
        if (JS_IsFunction(ctx, qsa)) {
            const all = JS_Call(ctx, qsa, this_val, 1, &args);
            if (!jsIsException(all) && deIsObj(all) && deGetArrayLen(ctx, all) > 0) {
                JS_FreeValue(ctx, raw);
                raw = JS_GetPropertyUint32(ctx, all, 0);
            } else {
                JS_FreeValue(ctx, raw);
                raw = jsNull();
            }
            JS_FreeValue(ctx, all);
        }
        JS_FreeValue(ctx, qsa);
    }

    const el = deCallUpgradeElement(ctx, global, raw);
    JS_FreeValue(ctx, raw);
    if (jsToBool(ctx, el)) {
        const set_last = JS_GetPropertyStr(ctx, global, "__capsurf_setLastQueriedNode");
        if (JS_IsFunction(ctx, set_last)) {
            let sargs: [1]JSValue = [el];
            JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, set_last, jsUndefined(), 1, &sargs)));
        }
        JS_FreeValue(ctx, set_last);
    }
    return el;
}

fn deHasFormPseudo(sel: []const u8): bool {
    const pats: [4][]const u8 = [":disabled", ":enabled", ":read-write", ":read-only"];
    let pi: usize = 0;
    while (pi < pats.len) : (pi += 1) {
        const p = pats[pi];
        let i: usize = 0;
        while (i + p.len <= sel.len) : (i += 1) {
            if (deStartsWithIgnoreCaseAt(sel, i, p)) {
                const after = i + p.len;
                if (after == sel.len) return true;
                const ch = sel[after];
                const is_word = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
                if (!is_word) return true;
            }
        }
    }
    return false;
}

@c fn qjs_de_form_pseudo_pred(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const match_fn = unsafe { func_data[0] };
    const sel_val = unsafe { func_data[1] };
    const root_el = unsafe { func_data[2] };
    const el = deGetArg(argc, argv, 0);
    let args: [4]JSValue = [el, sel_val, root_el, jsBool(true)];
    return JS_Call(ctx, match_fn, jsUndefined(), 4, &args);
}

fn deWrapSelectorMethod(ctx: *JSContext, global: JSValue, wrapper_name: [*:0]const u8, inner_fn: JSValue): JSValue {
    const wrap_fn = deGetGlobalOrFallback(ctx, global, wrapper_name);
    defer JS_FreeValue(ctx, wrap_fn);
    if (JS_IsFunction(ctx, wrap_fn)) {
        let wargs: [1]JSValue = [inner_fn];
        const wrapped = JS_Call(ctx, wrap_fn, global, 1, &wargs);
        if (!jsIsException(wrapped) && JS_IsFunction(ctx, wrapped)) {
            JS_FreeValue(ctx, inner_fn);
            return wrapped;
        }
        if (jsIsException(wrapped)) {
            JS_FreeValue(ctx, deClearException(ctx, wrapped));
        } else {
            JS_FreeValue(ctx, wrapped);
        }
    }
    return inner_fn;
}

fn deWrapNodeList(ctx: *JSContext, global: JSValue, arr: JSValue): JSValue {
    const make_fn = deGetGlobalOrFallback(ctx, global, "__capsurf_makeLiveNodeList");
    defer JS_FreeValue(ctx, make_fn);
    if (JS_IsFunction(ctx, make_fn)) {
        let args: [1]JSValue = [arr];
        const nl = JS_Call(ctx, make_fn, global, 1, &args);
        if (!jsIsException(nl)) return nl;
        JS_FreeValue(ctx, nl);
    }
    return JS_DupValue(ctx, arr);
}

@c fn qjs_de_doc_query_selector_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc == 0) return webidlThrowTypeError(ctx, "querySelectorAll: 1 argument required");
    const orig = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };
    const sel_arg = JS_ToString(ctx, unsafe { argv[0] });
    if (jsIsException(sel_arg)) return sel_arg;
    defer JS_FreeValue(ctx, sel_arg);

    const arena = std.heap.c_allocator;
    let sel_str: []u8 = de_empty_u8[0..0];
    let has_sel = false;
    if (!jsIsUndefined(sel_arg) && !jsIsNull(sel_arg)) {
        sel_str = deToOwnedSlice(ctx, arena, sel_arg) catch return jsException();
        has_sel = true;
    }
    defer if (has_sel) unsafe { arena.free(sel_str); }

    if (has_sel && !deCheckDirSelector(ctx, sel_str)) return jsException();

    if (deIsStr(sel_arg) && deHasFormPseudo(sel_str)) {
        const find_fn = deGetGlobalOrFallback(ctx, global, "findInSubtree");
        const match_fn = deGetGlobalOrFallback(ctx, global, "matchesElementSelector");
        if (JS_IsFunction(ctx, find_fn) && JS_IsFunction(ctx, match_fn)) {
            const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
            const root_el = if (jsToBool(ctx, de)) JS_DupValue(ctx, de) else JS_DupValue(ctx, this_val);
            JS_FreeValue(ctx, de);
            let pdata: [3]JSValue = [match_fn, sel_arg, root_el];
            const pred = JS_NewCFunctionData2(ctx, qjs_de_form_pseudo_pred, "pred", 1, 0, 3, &pdata);
            let fargs: [3]JSValue = [root_el, pred, jsBool(false)];
            const matched = JS_Call(ctx, find_fn, jsUndefined(), 3, &fargs);
            JS_FreeValue(ctx, pred);
            JS_FreeValue(ctx, root_el);
            JS_FreeValue(ctx, find_fn);
            JS_FreeValue(ctx, match_fn);
            if (jsIsException(matched)) return matched;
            const upgraded = JS_NewArray(ctx);
            const mlen = deGetArrayLen(ctx, matched);
            let ui: u32 = 0;
            let i: i32 = 0;
            while (i < mlen) : (i += 1) {
                const item = JS_GetPropertyUint32(ctx, matched, @as(u32, i));
                if (!deIsInShadowTree(ctx, item)) {
                    const up = deCallUpgradeElement(ctx, global, item);
                    * = JS_SetPropertyUint32(ctx, upgraded, ui, up);
                    ui += 1;
                }
                JS_FreeValue(ctx, item);
            }
            JS_FreeValue(ctx, matched);
            const out = deWrapNodeList(ctx, global, upgraded);
            JS_FreeValue(ctx, upgraded);
            webidlBindReceiverRealmProto(ctx, out, this_val, "NodeList");
            return out;
        }
        JS_FreeValue(ctx, find_fn);
        JS_FreeValue(ctx, match_fn);
    }

    let args: [1]JSValue = [sel_arg];
    const nodes = JS_Call(ctx, orig, this_val, 1, &args);
    if (jsIsException(nodes)) return nodes;
    if (deIsObj(nodes)) {
        const len = deGetArrayLen(ctx, nodes);
        let has_shadow = false;
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, nodes, @as(u32, i));
            if (deIsInShadowTree(ctx, item)) {
                has_shadow = true;
                JS_FreeValue(ctx, item);
                break;
            }
            JS_FreeValue(ctx, item);
        }
        if (has_shadow) {
            const filtered = JS_NewArray(ctx);
            let fi: u32 = 0;
            i = 0;
            while (i < len) : (i += 1) {
                const item = JS_GetPropertyUint32(ctx, nodes, @as(u32, i));
                if (!deIsInShadowTree(ctx, item)) {
                    const up = deCallUpgradeElement(ctx, global, item);
                    * = JS_SetPropertyUint32(ctx, filtered, fi, up);
                    fi += 1;
                }
                JS_FreeValue(ctx, item);
            }
            JS_FreeValue(ctx, nodes);
            const out = deWrapNodeList(ctx, global, filtered);
            JS_FreeValue(ctx, filtered);
            webidlBindReceiverRealmProto(ctx, out, this_val, "NodeList");
            return out;
        }
        i = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, nodes, @as(u32, i));
            JS_FreeValue(ctx, deCallUpgradeElement(ctx, global, item));
            JS_FreeValue(ctx, item);
        }
        const out = deWrapNodeList(ctx, global, nodes);
        JS_FreeValue(ctx, nodes);
        webidlBindReceiverRealmProto(ctx, out, this_val, "NodeList");
        return out;
    }
    return nodes;
}

// ============================================================================
// Section 6: createRange, open, close, write, writeln & ParsedDocument
// ============================================================================

@c fn qjs_de_doc_create_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    const ctor = deGetGlobalOrFallback(ctx, global, "Range");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [1]JSValue = [this_val];
    const r = JS_CallConstructor(ctx, ctor, 1, &args);
    if (!jsIsException(r)) webidlBindReceiverRealmProtoWithMark(ctx, r, this_val, "Range");
    return r;
}

fn deNotifyAndClearChildren(ctx: *JSContext, container: JSValue) {
    if (!deIsObj(container)) return;
    const kids = JS_GetPropertyStr(ctx, container, "_children");
    defer JS_FreeValue(ctx, kids);
    if (!deIsObj(kids)) return;
    const len = deGetArrayLen(ctx, kids);
    if (len > 0) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const fn_v = JS_GetPropertyStr(ctx, global, "notifyDisconnectedCustomElements");
        if (JS_IsFunction(ctx, fn_v)) {
            let i: i32 = 0;
            while (i < len) : (i += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
                if (deIsObj(k)) {
                    let args: [1]JSValue = [k];
                    JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, fn_v, global, 1, &args)));
                }
                JS_FreeValue(ctx, k);
            }
        }
        JS_FreeValue(ctx, fn_v);
    }
    * = JS_SetPropertyStr(ctx, kids, "length", jsInt(0));
}

@c fn qjs_de_doc_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    {
        let fe = JS_GetPropertyStr(ctx, this_val, "_iframeElement");
        if (!deIsObj(fe)) {
            JS_FreeValue(ctx, fe);
            const dv_c = JS_GetPropertyStr(ctx, this_val, "defaultView");
            if (deIsObj(dv_c)) {
                fe = JS_GetPropertyStr(ctx, dv_c, "frameElement");
            } else {
                fe = jsUndefined();
            }
            JS_FreeValue(ctx, dv_c);
        }
        if (deIsObj(fe)) {
            const ns_v = JS_GetPropertyStr(ctx, fe, "_navSeq");
            let ns_i: i32 = 0;
            if (!jsIsException(ns_v) && !jsIsUndefined(ns_v) && !jsIsNull(ns_v)) {
                * = JS_ToInt32(ctx, &ns_i, ns_v);
            }
            if (jsIsException(ns_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ns_v);
            * = JS_SetPropertyStr(ctx, fe, "_navSeq", jsInt(ns_i + 1));
        }
        JS_FreeValue(ctx, fe);
    }
    if (argc > 2) {
        const dv = JS_GetPropertyStr(ctx, this_val, "defaultView");
        defer JS_FreeValue(ctx, dv);
        if (deIsObj(dv)) {
            let resolved_url = JS_DupValue(ctx, unsafe { argv[0] });
            const base_v = JS_GetPropertyStr(ctx, this_val, "baseURI");
            defer JS_FreeValue(ctx, base_v);
            const gt = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, gt);
            const url_ctor = JS_GetPropertyStr(ctx, gt, "URL");
            defer JS_FreeValue(ctx, url_ctor);
            if (base_v.tag == JS_TAG_STRING && JS_IsFunction(ctx, url_ctor)) {
                let u_args: [2]JSValue = [unsafe { argv[0] }, base_v];
                const u_obj = deClearException(ctx, JS_CallConstructor(ctx, url_ctor, 2, &u_args));
                if (deIsObj(u_obj)) {
                    const href_v = JS_GetPropertyStr(ctx, u_obj, "href");
                    if (href_v.tag == JS_TAG_STRING) {
                        JS_FreeValue(ctx, resolved_url);
                        resolved_url = href_v;
                    } else {
                        JS_FreeValue(ctx, href_v);
                    }
                }
                JS_FreeValue(ctx, u_obj);
            }
            defer JS_FreeValue(ctx, resolved_url);

            let is_self_target = false;
            if (unsafe { argv[1] }.tag == JS_TAG_STRING) {
                let tlen: usize = 0;
                const tcs = JS_ToCStringLen2(ctx, &tlen, unsafe { argv[1] }, 0);
                if (tcs != null) {
                    const ts = unsafe { tcs.?[0..tlen] };
                    is_self_target = (ts.len == 0) || std.ascii.eqlIgnoreCase(ts, "_self");
                    JS_FreeCString(ctx, tcs);
                }
            }
            if (is_self_target) {
                const loc = JS_GetPropertyStr(ctx, dv, "location");
                defer JS_FreeValue(ctx, loc);
                if (deIsObj(loc)) {
                    const assign = JS_GetPropertyStr(ctx, loc, "assign");
                    defer JS_FreeValue(ctx, assign);
                    if (JS_IsFunction(ctx, assign)) {
                        let a0: [1]JSValue = [resolved_url];
                        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, assign, loc, 1, &a0)));
                        return JS_DupValue(ctx, dv);
                    }
                    * = JS_SetPropertyStr(ctx, loc, "href", JS_DupValue(ctx, resolved_url));
                    return JS_DupValue(ctx, dv);
                }
            }

            const w_open = JS_GetPropertyStr(ctx, dv, "open");
            defer JS_FreeValue(ctx, w_open);
            if (JS_IsFunction(ctx, w_open)) {
                let open_args: [3]JSValue = [resolved_url, unsafe { argv[1] }, unsafe { argv[2] }];
                return JS_Call(ctx, w_open, dv, 3, &open_args);
            }
        }
        return jsNull();
    }
    if (deIsDynamicMarkupBlocked(ctx, this_val)) {
        return deThrowDomEx(ctx, "Failed to execute 'open' on 'Document': Cannot call open() during custom element reactions.", "InvalidStateError");
    }
    if (deIsObj(this_val)) {
        * = JS_SetPropertyStr(ctx, this_val, "_reopened", jsBool(true));
        const wa = JS_GetPropertyStr(ctx, this_val, "_writeAnchors");
        if (deIsObj(wa)) {
            const clr = JS_GetPropertyStr(ctx, wa, "clear");
            if (JS_IsFunction(ctx, clr)) {
                let empty: [0]JSValue = [];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, clr, wa, 0, &empty)));
            }
            JS_FreeValue(ctx, clr);
        }
        JS_FreeValue(ctx, wa);
        const head = JS_GetPropertyStr(ctx, this_val, "head");
        deNotifyAndClearChildren(ctx, head);
        JS_FreeValue(ctx, head);
        const body = JS_GetPropertyStr(ctx, this_val, "body");
        deNotifyAndClearChildren(ctx, body);
        JS_FreeValue(ctx, body);
    }
    const orig = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig)) {
        return JS_Call(ctx, orig, this_val, argc, argv);
    }
    return JS_DupValue(ctx, this_val);
}

fn deSyncIframeNamedGlobals(ctx: *JSContext, doc: JSValue) {
    if (!deIsObj(doc)) return;
    const iframe_el = JS_GetPropertyStr(ctx, doc, "_iframeElement");
    defer JS_FreeValue(ctx, iframe_el);
    if (!deIsObj(iframe_el)) return;
    const nwin = JS_GetPropertyStr(ctx, iframe_el, "_contentWindow");
    defer JS_FreeValue(ctx, nwin);
    if (!deIsObj(nwin)) return;

    const qsa = JS_GetPropertyStr(ctx, doc, "querySelectorAll");
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return;

    const sel = jsNewString(ctx, "[id], embed[name], form[name], iframe[name], img[name], object[name]");
    defer JS_FreeValue(ctx, sel);
    let qargs: [1]JSValue = [sel];
    const named_els = deClearException(ctx, JS_Call(ctx, qsa, doc, 1, &qargs));
    defer JS_FreeValue(ctx, named_els);
    if (!deIsObj(named_els)) return;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = JS_GetPropertyStr(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const obj_proto = JS_GetPropertyStr(ctx, obj_ctor, "prototype");
    defer JS_FreeValue(ctx, obj_proto);
    const hop = JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty");
    defer JS_FreeValue(ctx, hop);
    const has_hop = JS_IsFunction(ctx, hop);

    const len = deGetArrayLen(ctx, named_els);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, named_els, @as(u32, @intCast(i)));
        if (deIsObj(el)) {
            const get_attr = JS_GetPropertyStr(ctx, el, "getAttribute");
            if (JS_IsFunction(ctx, get_attr)) {
                const id_k = jsNewString(ctx, "id");
                let ia: [1]JSValue = [id_k];
                const id_v = deClearException(ctx, JS_Call(ctx, get_attr, el, 1, &ia));
                JS_FreeValue(ctx, id_k);
                if (id_v.tag == JS_TAG_STRING) {
                    let id_len: usize = 0;
                    const id_cs = JS_ToCStringLen2(ctx, &id_len, id_v, 0);
                    if (id_cs != null && id_len > 0) {
                        let exists = false;
                        if (has_hop) {
                            let hargs: [1]JSValue = [id_v];
                            const hr = deClearException(ctx, JS_Call(ctx, hop, nwin, 1, &hargs));
                            exists = jsToBool(ctx, hr);
                            JS_FreeValue(ctx, hr);
                        }
                        if (!exists) {
                            * = JS_SetPropertyStr(ctx, nwin, unsafe { id_cs.? }, JS_DupValue(ctx, el));
                        }
                    }
                    if (id_cs != null) JS_FreeCString(ctx, id_cs);
                }
                JS_FreeValue(ctx, id_v);
            }
            JS_FreeValue(ctx, get_attr);
        }
        JS_FreeValue(ctx, el);
    }
}

@c fn qjs_de_doc_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (deIsDynamicMarkupBlocked(ctx, this_val)) {
        return deThrowDomEx(ctx, "Failed to execute 'close' on 'Document': Cannot call close() during custom element reactions.", "InvalidStateError");
    }
    if (deIsObj(this_val)) {
        * = JS_SetPropertyStr(ctx, this_val, "_reopened", jsBool(false));
        const wa = JS_GetPropertyStr(ctx, this_val, "_writeAnchors");
        if (deIsObj(wa)) {
            const clr = JS_GetPropertyStr(ctx, wa, "clear");
            if (JS_IsFunction(ctx, clr)) {
                let empty: [0]JSValue = [];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, clr, wa, 0, &empty)));
            }
            JS_FreeValue(ctx, clr);
        }
        JS_FreeValue(ctx, wa);
    }
    const orig = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig)) {
        const ret = JS_Call(ctx, orig, this_val, argc, argv);
        if (!jsIsException(ret)) deSyncIframeNamedGlobals(ctx, this_val);
        return ret;
    }
    deSyncIframeNamedGlobals(ctx, this_val);
    return jsUndefined();
}

@c fn qjs_de_doc_write_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (deIsDynamicMarkupBlocked(ctx, this_val)) {
        return deThrowDomEx(ctx, "Failed to execute 'write' on 'Document': Cannot call write() during custom element reactions.", "InvalidStateError");
    }
    if (argc > 0) {
        let len: usize = 0;
        const cs = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
        if (cs != null) {
            defer JS_FreeCString(ctx, cs);
            deUpdateCompatModeFromWrite(ctx, this_val, unsafe { cs.?[0..len] });
        }
    }
    const orig = unsafe { func_data[0] };
    return JS_Call(ctx, orig, this_val, argc, argv);
}

fn deArrayShift(ctx: *JSContext, arr: JSValue): JSValue {
    const shift_fn = JS_GetPropertyStr(ctx, arr, "shift");
    defer JS_FreeValue(ctx, shift_fn);
    if (!JS_IsFunction(ctx, shift_fn)) return jsUndefined();
    let empty: [0]JSValue = [];
    return deClearException(ctx, JS_Call(ctx, shift_fn, arr, 0, &empty));
}

fn deArrayPush(ctx: *JSContext, arr: JSValue, val: JSValue) {
    const push_fn = JS_GetPropertyStr(ctx, arr, "push");
    defer JS_FreeValue(ctx, push_fn);
    if (!JS_IsFunction(ctx, push_fn)) return;
    let args: [1]JSValue = [val];
    JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, push_fn, arr, 1, &args)));
}

fn deFlushWrittenQueue(ctx: *JSContext, global: JSValue, state: JSValue) {
    if (deHasTruthyProp(ctx, state, "running")) return;
    const queue = JS_GetPropertyStr(ctx, state, "queue");
    defer JS_FreeValue(ctx, queue);
    const qlen = deGetArrayLen(ctx, queue);
    if (qlen == 0) {
        * = JS_SetPropertyStr(ctx, global, "__capsurf_written_script_queue_pending", jsBool(false));
        const flush_lc = JS_GetPropertyStr(ctx, global, "__capsurf_flush_deferred_lifecycle");
        if (JS_IsFunction(ctx, flush_lc)) {
            let empty: [0]JSValue = [];
            JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, flush_lc, jsUndefined(), 0, &empty)));
        }
        JS_FreeValue(ctx, flush_lc);
        return;
    }

    const head = JS_GetPropertyUint32(ctx, queue, 0);
    defer JS_FreeValue(ctx, head);
    if (!deIsObj(head)) return;

    const kind_v = JS_GetPropertyStr(ctx, head, "kind");
    const arena = std.heap.c_allocator;
    const kind_s = deToOwnedSlice(ctx, arena, kind_v) catch "";
    JS_FreeValue(ctx, kind_v);
    defer if (kind_s.len > 0) unsafe { arena.free(kind_s); }

    const is_ext = std.mem.eql(u8, kind_s, "external");
    const is_inl = std.mem.eql(u8, kind_s, "inline");
    if (is_ext && !deHasTruthyProp(ctx, head, "ready")) {
        return;
    }
    if (!is_ext && !is_inl) return;

    JS_FreeValue(ctx, deArrayShift(ctx, queue));
    * = JS_SetPropertyStr(ctx, state, "running", jsBool(true));
    const prev_in_writer = deHasTruthyProp(ctx, state, "inWriter");
    * = JS_SetPropertyStr(ctx, state, "inWriter", jsBool(true));

    const saved = JS_NewArray(ctx);
    while (deGetArrayLen(ctx, queue) > 0) {
        const it = deArrayShift(ctx, queue);
        deArrayPush(ctx, saved, it);
        JS_FreeValue(ctx, it);
    }

    const doc = JS_GetPropertyStr(ctx, global, "document");
    const has_doc = deIsObj(doc);
    const prev_script = if (has_doc) JS_GetPropertyStr(ctx, doc, "_currentScript") else jsNull();
    const script_el = JS_GetPropertyStr(ctx, head, "scriptEl");
    if (has_doc) {
        * = JS_SetPropertyStr(ctx, doc, "_currentScript", if (deIsObj(script_el)) JS_DupValue(ctx, script_el) else jsNull());
    }
    JS_FreeValue(ctx, script_el);

    const code = JS_GetPropertyStr(ctx, head, "code");
    if (jsToBool(ctx, code)) {
        deIndirectEval(ctx, global, code);
    }
    JS_FreeValue(ctx, code);

    if (has_doc) {
        * = JS_SetPropertyStr(ctx, doc, "_currentScript", prev_script);
    } else {
        JS_FreeValue(ctx, prev_script);
    }
    JS_FreeValue(ctx, doc);

    const slen = deGetArrayLen(ctx, saved);
    let si: i32 = 0;
    while (si < slen) : (si += 1) {
        const it = JS_GetPropertyUint32(ctx, saved, @as(u32, si));
        deArrayPush(ctx, queue, it);
        JS_FreeValue(ctx, it);
    }
    JS_FreeValue(ctx, saved);

    * = JS_SetPropertyStr(ctx, state, "inWriter", jsBool(prev_in_writer));
    * = JS_SetPropertyStr(ctx, state, "running", jsBool(false));
    deFlushWrittenQueue(ctx, global, state);
}

@c fn qjs_de_fetch_res_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const res = deGetArg(argc, argv, 0);
    if (!deIsObj(res)) return jsNewString(ctx, "");
    const tf = JS_GetPropertyStr(ctx, res, "text");
    defer JS_FreeValue(ctx, tf);
    if (!JS_IsFunction(ctx, tf)) return jsNewString(ctx, "");
    let empty: [0]JSValue = [];
    return JS_Call(ctx, tf, res, 0, &empty);
}

@c fn qjs_de_fetch_ok(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const entry = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };
    const state = unsafe { func_data[2] };
    const txt = deGetArg(argc, argv, 0);
    * = JS_SetPropertyStr(ctx, entry, "code", JS_DupValue(ctx, txt));
    * = JS_SetPropertyStr(ctx, entry, "ready", jsBool(true));
    deFlushWrittenQueue(ctx, global, state);
    return jsUndefined();
}

@c fn qjs_de_fetch_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const entry = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };
    const state = unsafe { func_data[2] };
    * = JS_SetPropertyStr(ctx, entry, "code", jsNewString(ctx, ""));
    * = JS_SetPropertyStr(ctx, entry, "ready", jsBool(true));
    deFlushWrittenQueue(ctx, global, state);
    return jsUndefined();
}

fn deExtractAttrValue(attrs: []const u8, attr_name: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i < attrs.len) : (i += 1) {
        if (deStartsWithIgnoreCaseAt(attrs, i, attr_name)) {
            if (i > 0) {
                const prev = attrs[i - 1];
                const is_word = (prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') || (prev >= '0' && prev <= '9') || prev == '_' || prev == '-';
                if (is_word) continue;
            }
            let j = i + attr_name.len;
            while (j < attrs.len && (attrs[j] == ' ' || attrs[j] == '\t' || attrs[j] == '\n' || attrs[j] == '\r')) : (j += 1) {}
            if (j >= attrs.len || attrs[j] != '=') continue;
            j += 1;
            while (j < attrs.len && (attrs[j] == ' ' || attrs[j] == '\t' || attrs[j] == '\n' || attrs[j] == '\r')) : (j += 1) {}
            if (j >= attrs.len) return null;
            if (attrs[j] == '"' || attrs[j] == '\'') {
                const q = attrs[j];
                j += 1;
                const vs = j;
                while (j < attrs.len && attrs[j] != q) : (j += 1) {}
                return attrs[vs..j];
            } else {
                const vs = j;
                while (j < attrs.len && attrs[j] != ' ' && attrs[j] != '\t' && attrs[j] != '\n' && attrs[j] != '\r' && attrs[j] != '>') : (j += 1) {}
                return attrs[vs..j];
            }
        }
    }
    return null;
}

fn deCheckScriptCsp(ctx: *JSContext, global: JSValue, is_inline: bool, target_or_code: JSValue, nonce_v: JSValue, integrity_v: JSValue, is_parser_inserted: bool, target_el: JSValue): bool {
    let csp_fn = JS_GetPropertyStr(ctx, global, "__capsurf_native_check_script_csp");
    if (!JS_IsFunction(ctx, csp_fn)) {
        JS_FreeValue(ctx, csp_fn);
        csp_fn = deGetGlobalOrFallback(ctx, global, "__capsurf_native_check_script_csp");
    }
    if (!JS_IsFunction(ctx, csp_fn)) {
        JS_FreeValue(ctx, csp_fn);
        return true;
    }
    defer JS_FreeValue(ctx, csp_fn);
    let cargs: [6]JSValue = [jsBool(is_inline), target_or_code, nonce_v, integrity_v, jsBool(is_parser_inserted), target_el];
    const cr = deClearException(ctx, JS_Call(ctx, csp_fn, global, 6, &cargs));
    if (jsIsUndefined(cr)) return true;
    const allowed = jsToBool(ctx, cr);
    JS_FreeValue(ctx, cr);
    return allowed;
}

fn deEnqueueWrittenScripts(ctx: *JSContext, global: JSValue, state: JSValue, markup: []const u8): bool {
    const queue = JS_GetPropertyStr(ctx, state, "queue");
    defer JS_FreeValue(ctx, queue);

    let items_count: usize = 0;
    const items = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, items);

    let pos: usize = 0;
    while (pos < markup.len) {
        let open_pos: usize? = null;
        let scan = pos;
        while (scan + 7 <= markup.len) : (scan += 1) {
            if (deStartsWithIgnoreCaseAt(markup, scan, "<script")) {
                const after = scan + 7;
                if (after == markup.len || markup[after] == '>' || markup[after] == ' ' || markup[after] == '\t' || markup[after] == '\n' || markup[after] == '\r' || markup[after] == '/') {
                    open_pos = scan;
                    break;
                }
            }
        }
        if (open_pos == null) break;
        const op = open_pos.?;
        let gt_pos = op + 7;
        while (gt_pos < markup.len && markup[gt_pos] != '>') : (gt_pos += 1) {}
        if (gt_pos >= markup.len) break;
        const attrs = markup[op + 7 .. gt_pos];
        const body_start = gt_pos + 1;

        let close_pos: usize? = null;
        let cscan = body_start;
        while (cscan + 9 <= markup.len) : (cscan += 1) {
            if (deStartsWithIgnoreCaseAt(markup, cscan, "</script>")) {
                close_pos = cscan;
                break;
            }
        }
        if (close_pos == null) break;
        const cp = close_pos.?;
        const body = markup[body_start..cp];

        const nonce_val = deExtractAttrValue(attrs, "nonce") ?? "";
        const integrity_val = deExtractAttrValue(attrs, "integrity") ?? "";
        const id_val = deExtractAttrValue(attrs, "id") ?? "";
        const src_trimmed = deTrimAscii(deExtractAttrValue(attrs, "src") ?? "");

        const item = JS_NewObject(ctx);
        const script_el = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, script_el, "tagName", jsNewString(ctx, "SCRIPT"));
        * = JS_SetPropertyStr(ctx, script_el, "nodeName", jsNewString(ctx, "SCRIPT"));
        * = JS_SetPropertyStr(ctx, script_el, "id", jsNewString(ctx, id_val));
        * = JS_SetPropertyStr(ctx, script_el, "nonce", jsNewString(ctx, nonce_val));
        * = JS_SetPropertyStr(ctx, script_el, "integrity", jsNewString(ctx, integrity_val));
        if (src_trimmed.len > 0) {
            * = JS_SetPropertyStr(ctx, script_el, "src", jsNewString(ctx, src_trimmed));
            * = JS_SetPropertyStr(ctx, item, "kind", jsNewString(ctx, "external"));
            * = JS_SetPropertyStr(ctx, item, "src", jsNewString(ctx, src_trimmed));
            * = JS_SetPropertyStr(ctx, item, "ready", jsBool(false));
            * = JS_SetPropertyStr(ctx, item, "code", jsNewString(ctx, ""));
        } else {
            * = JS_SetPropertyStr(ctx, item, "kind", jsNewString(ctx, "inline"));
            * = JS_SetPropertyStr(ctx, item, "code", jsNewString(ctx, body));
        }
        * = JS_SetPropertyStr(ctx, item, "nonce", jsNewString(ctx, nonce_val));
        * = JS_SetPropertyStr(ctx, item, "integrity", jsNewString(ctx, integrity_val));
        * = JS_SetPropertyStr(ctx, item, "id", jsNewString(ctx, id_val));
        * = JS_SetPropertyStr(ctx, item, "scriptEl", script_el);
        * = JS_SetPropertyUint32(ctx, items, @as(u32, items_count), item);
        items_count += 1;
        pos = cp + 9;
    }

    if (items_count == 0) return false;

    let native_fetch = JS_GetPropertyStr(ctx, global, "__capsurf_native_fetch");
    if (!JS_IsFunction(ctx, native_fetch)) {
        JS_FreeValue(ctx, native_fetch);
        native_fetch = deGetGlobalOrFallback(ctx, global, "__capsurf_native_fetch");
    }
    if (!JS_IsFunction(ctx, native_fetch)) {
        JS_FreeValue(ctx, native_fetch);
        native_fetch = deGetGlobalOrFallback(ctx, global, "fetch");
    }
    defer JS_FreeValue(ctx, native_fetch);

    let i: u32 = 0;
    while (i < @as(u32, items_count)) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, items, i);
        const kind_v = JS_GetPropertyStr(ctx, item, "kind");
        const arena = std.heap.c_allocator;
        const kind_s = deToOwnedSlice(ctx, arena, kind_v) catch "";
        JS_FreeValue(ctx, kind_v);
        const is_inl = std.mem.eql(u8, kind_s, "inline");
        const is_ext = std.mem.eql(u8, kind_s, "external");
        if (kind_s.len > 0) unsafe { arena.free(kind_s); }

        if (is_ext) {
            const src_v = JS_GetPropertyStr(ctx, item, "src");
            const nonce_v = JS_GetPropertyStr(ctx, item, "nonce");
            const integrity_v = JS_GetPropertyStr(ctx, item, "integrity");
            const script_el = JS_GetPropertyStr(ctx, item, "scriptEl");
            const allowed = deCheckScriptCsp(ctx, global, false, src_v, nonce_v, integrity_v, true, script_el);
            JS_FreeValue(ctx, script_el);
            JS_FreeValue(ctx, integrity_v);
            JS_FreeValue(ctx, nonce_v);
            JS_FreeValue(ctx, src_v);
            if (!allowed) {
                JS_FreeValue(ctx, item);
                continue;
            }
        } else if (is_inl) {
            const code_v = JS_GetPropertyStr(ctx, item, "code");
            const nonce_v = JS_GetPropertyStr(ctx, item, "nonce");
            const empty_int = jsNewString(ctx, "");
            const script_el = JS_GetPropertyStr(ctx, item, "scriptEl");
            const allowed = deCheckScriptCsp(ctx, global, true, code_v, nonce_v, empty_int, true, script_el);
            JS_FreeValue(ctx, script_el);
            JS_FreeValue(ctx, empty_int);
            JS_FreeValue(ctx, nonce_v);
            JS_FreeValue(ctx, code_v);
            if (!allowed) {
                JS_FreeValue(ctx, item);
                continue;
            }
        }

        if (is_inl && deGetArrayLen(ctx, queue) == 0) {
            const doc = JS_GetPropertyStr(ctx, global, "document");
            const has_doc = deIsObj(doc);
            const prev_script = if (has_doc) JS_GetPropertyStr(ctx, doc, "_currentScript") else jsNull();
            const script_el = JS_GetPropertyStr(ctx, item, "scriptEl");
            if (has_doc) {
                * = JS_SetPropertyStr(ctx, doc, "_currentScript", if (deIsObj(script_el)) JS_DupValue(ctx, script_el) else jsNull());
            }
            JS_FreeValue(ctx, script_el);

            const code = JS_GetPropertyStr(ctx, item, "code");
            if (jsToBool(ctx, code)) {
                deIndirectEval(ctx, global, code);
            }
            JS_FreeValue(ctx, code);

            if (has_doc) {
                * = JS_SetPropertyStr(ctx, doc, "_currentScript", prev_script);
            } else {
                JS_FreeValue(ctx, prev_script);
            }
            JS_FreeValue(ctx, doc);
        } else {
            deArrayPush(ctx, queue, item);
            * = JS_SetPropertyStr(ctx, global, "__capsurf_written_script_queue_pending", jsBool(true));
            if (is_ext && JS_IsFunction(ctx, native_fetch)) {
                const src_v = JS_GetPropertyStr(ctx, item, "src");
                const opts = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, opts, "_resourceType", jsNewString(ctx, "script"));
                let fargs: [2]JSValue = [src_v, opts];
                const prom = deClearException(ctx, JS_Call(ctx, native_fetch, jsUndefined(), 2, &fargs));
                JS_FreeValue(ctx, opts);
                JS_FreeValue(ctx, src_v);
                if (deIsObj(prom)) {
                    const then1 = JS_GetPropertyStr(ctx, prom, "then");
                    if (JS_IsFunction(ctx, then1)) {
                        const txt_cb = JS_NewCFunction2(ctx, qjs_de_fetch_res_text, "text", 1, JS_CFUNC_generic, 0);
                        let t1args: [1]JSValue = [txt_cb];
                        const prom2 = deClearException(ctx, JS_Call(ctx, then1, prom, 1, &t1args));
                        JS_FreeValue(ctx, txt_cb);
                        if (deIsObj(prom2)) {
                            const then2 = JS_GetPropertyStr(ctx, prom2, "then");
                            if (JS_IsFunction(ctx, then2)) {
                                let cdata: [3]JSValue = [item, global, state];
                                const ok_cb = JS_NewCFunctionData2(ctx, qjs_de_fetch_ok, "ok", 1, 0, 3, &cdata);
                                let t2args: [1]JSValue = [ok_cb];
                                const prom3 = deClearException(ctx, JS_Call(ctx, then2, prom2, 1, &t2args));
                                JS_FreeValue(ctx, ok_cb);
                                if (deIsObj(prom3)) {
                                    const catch_fn = JS_GetPropertyStr(ctx, prom3, "catch");
                                    if (JS_IsFunction(ctx, catch_fn)) {
                                        const err_cb = JS_NewCFunctionData2(ctx, qjs_de_fetch_err, "err", 1, 0, 3, &cdata);
                                        let cargs: [1]JSValue = [err_cb];
                                        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, catch_fn, prom3, 1, &cargs)));
                                        JS_FreeValue(ctx, err_cb);
                                    }
                                    JS_FreeValue(ctx, catch_fn);
                                }
                                JS_FreeValue(ctx, prom3);
                            }
                            JS_FreeValue(ctx, then2);
                        }
                        JS_FreeValue(ctx, prom2);
                    }
                    JS_FreeValue(ctx, then1);
                }
                JS_FreeValue(ctx, prom);
            }
        }
        JS_FreeValue(ctx, item);
    }

    if (!deHasTruthyProp(ctx, state, "inWriter")) {
        deFlushWrittenQueue(ctx, global, state);
    }
    return true;
}

fn deStripScriptsAlloc(alloc: std.mem.Allocator, markup: []const u8): []u8! {
    let out = OwnedBytes.init(alloc);
    let pos: usize = 0;
    while (pos < markup.len) {
        let open_pos: usize? = null;
        let scan = pos;
        while (scan + 7 <= markup.len) : (scan += 1) {
            if (deStartsWithIgnoreCaseAt(markup, scan, "<script")) {
                const after = scan + 7;
                if (after == markup.len || markup[after] == '>' || markup[after] == ' ' || markup[after] == '\t' || markup[after] == '\n' || markup[after] == '\r' || markup[after] == '/') {
                    open_pos = scan;
                    break;
                }
            }
        }
        if (open_pos == null) {
            out.appendSlice(markup[pos..markup.len])?;
            break;
        }
        const op = open_pos.?;
        let gt_pos = op + 7;
        while (gt_pos < markup.len && markup[gt_pos] != '>') : (gt_pos += 1) {}
        if (gt_pos >= markup.len) {
            out.appendSlice(markup[pos..markup.len])?;
            break;
        }
        let close_pos: usize? = null;
        let cscan = gt_pos + 1;
        while (cscan + 9 <= markup.len) : (cscan += 1) {
            if (deStartsWithIgnoreCaseAt(markup, cscan, "</script>")) {
                close_pos = cscan;
                break;
            }
        }
        if (close_pos == null) {
            out.appendSlice(markup[pos..markup.len])?;
            break;
        }
        out.appendSlice(markup[pos..op])?;
        out.appendSlice(markup[op .. gt_pos + 1])?;
        out.appendSlice("</script>")?;
        pos = close_pos.? + 9;
    }
    return out.toOwnedSlice();
}

fn deApplyBodyOpenAttrs(ctx: *JSContext, doc: JSValue, markup: []const u8) {
    const body = JS_GetPropertyStr(ctx, doc, "body");
    defer JS_FreeValue(ctx, body);
    if (!deIsObj(body)) return;
    const set_attr = JS_GetPropertyStr(ctx, body, "setAttribute");
    defer JS_FreeValue(ctx, set_attr);
    if (!JS_IsFunction(ctx, set_attr)) return;

    let pos: usize = 0;
    while (pos + 5 <= markup.len) : (pos += 1) {
        if (deStartsWithIgnoreCaseAt(markup, pos, "<body")) {
            const after = pos + 5;
            if (after < markup.len && (markup[after] == ' ' || markup[after] == '\t' || markup[after] == '\n' || markup[after] == '\r')) {
                let gt_pos = after;
                while (gt_pos < markup.len && markup[gt_pos] != '>') : (gt_pos += 1) {}
                if (gt_pos >= markup.len) return;
                const attrs = markup[after..gt_pos];
                let i: usize = 0;
                while (i < attrs.len) {
                    while (i < attrs.len && (attrs[i] == ' ' || attrs[i] == '\t' || attrs[i] == '\n' || attrs[i] == '\r')) : (i += 1) {}
                    if (i >= attrs.len) break;
                    const ns = i;
                    while (i < attrs.len && attrs[i] != '=' && attrs[i] != ' ' && attrs[i] != '\t' && attrs[i] != '\n' && attrs[i] != '\r') : (i += 1) {}
                    const name = attrs[ns..i];
                    while (i < attrs.len && (attrs[i] == ' ' || attrs[i] == '\t' || attrs[i] == '\n' || attrs[i] == '\r')) : (i += 1) {}
                    if (i >= attrs.len || attrs[i] != '=') continue;
                    i += 1;
                    while (i < attrs.len && (attrs[i] == ' ' || attrs[i] == '\t' || attrs[i] == '\n' || attrs[i] == '\r')) : (i += 1) {}
                    let val: []const u8 = "";
                    if (i < attrs.len && (attrs[i] == '"' || attrs[i] == '\'')) {
                        const q = attrs[i];
                        i += 1;
                        const vs = i;
                        while (i < attrs.len && attrs[i] != q) : (i += 1) {}
                        val = attrs[vs..i];
                        if (i < attrs.len) i += 1;
                    } else {
                        const vs = i;
                        while (i < attrs.len && attrs[i] != ' ' && attrs[i] != '\t' && attrs[i] != '\n' && attrs[i] != '\r') : (i += 1) {}
                        val = attrs[vs..i];
                    }
                    if (name.len > 0) {
                        const nj = jsNewString(ctx, name);
                        const vj = jsNewString(ctx, val);
                        let args: [2]JSValue = [nj, vj];
                        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, set_attr, body, 2, &args)));
                        JS_FreeValue(ctx, nj);
                        JS_FreeValue(ctx, vj);
                    }
                }
                return;
            }
        }
    }
}

fn deResolveWriteInsertionPoint(ctx: *JSContext, global: JSValue, doc: JSValue, out_host: *JSValue, out_before: *JSValue): bool {
    if (!deIsObj(doc)) return false;
    const body = JS_GetPropertyStr(ctx, doc, "body");
    defer JS_FreeValue(ctx, body);

    let script = jsNull();
    if (!deHasTruthyProp(ctx, doc, "_reopened")) {
        script = JS_GetPropertyStr(ctx, doc, "_currentScript");
        if (!jsToBool(ctx, script)) {
            JS_FreeValue(ctx, script);
            script = JS_GetPropertyStr(ctx, doc, "currentScript");
        }
    }
    defer JS_FreeValue(ctx, script);

    const parent = if (deIsObj(script)) JS_GetPropertyStr(ctx, script, "parentNode") else jsNull();
    defer JS_FreeValue(ctx, parent);

    let parent_in_body = false;
    if (deIsObj(body) && deIsObj(script) && deIsObj(parent)) {
        if (deSameObj(parent, body)) {
            parent_in_body = true;
        } else {
            const contains_fn = JS_GetPropertyStr(ctx, body, "contains");
            if (JS_IsFunction(ctx, contains_fn)) {
                let cargs: [1]JSValue = [parent];
                const cr = deClearException(ctx, JS_Call(ctx, contains_fn, body, 1, &cargs));
                parent_in_body = jsToBool(ctx, cr);
                JS_FreeValue(ctx, cr);
            }
            JS_FreeValue(ctx, contains_fn);
        }
    }

    let parent_in_head = false;
    if (!parent_in_body && deIsObj(script) && deIsObj(parent)) {
        const head = JS_GetPropertyStr(ctx, doc, "head");
        defer JS_FreeValue(ctx, head);
        if (deIsObj(head)) {
            if (deSameObj(parent, head)) {
                parent_in_head = true;
            } else {
                const contains_fn = JS_GetPropertyStr(ctx, head, "contains");
                if (JS_IsFunction(ctx, contains_fn)) {
                    let cargs: [1]JSValue = [parent];
                    const cr = deClearException(ctx, JS_Call(ctx, contains_fn, head, 1, &cargs));
                    parent_in_head = jsToBool(ctx, cr);
                    JS_FreeValue(ctx, cr);
                }
                JS_FreeValue(ctx, contains_fn);
            }
        }
    }

    if (!parent_in_body && !parent_in_head && deIsObj(script) && deIsObj(parent)) {
        const tn = JS_GetPropertyStr(ctx, parent, "tagName");
        defer JS_FreeValue(ctx, tn);
        if (!jsIsNull(tn) && !jsIsUndefined(tn)) {
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tn, 0);
            if (tptr != null) {
                defer JS_FreeCString(ctx, tptr);
                const ts = unsafe { tptr.?[0..tlen] };
                if (std.ascii.eqlIgnoreCase(ts, "head")) {
                    parent_in_head = true;
                }
            }
        }
    }

    if (parent_in_body || parent_in_head) {
        let wa = JS_GetPropertyStr(ctx, doc, "_writeAnchors");
        if (!deIsObj(wa)) {
            JS_FreeValue(ctx, wa);
            const map_ctor = deGetGlobalOrFallback(ctx, global, "Map");
            if (JS_IsFunction(ctx, map_ctor)) {
                let empty: [0]JSValue = [];
                wa = JS_CallConstructor(ctx, map_ctor, 0, &empty);
            } else {
                wa = JS_NewObject(ctx);
            }
            JS_FreeValue(ctx, map_ctor);
            * = JS_SetPropertyStr(ctx, doc, "_writeAnchors", JS_DupValue(ctx, wa));
        }
        defer JS_FreeValue(ctx, wa);

        const has_fn = JS_GetPropertyStr(ctx, wa, "has");
        let has_anchor = false;
        if (JS_IsFunction(ctx, has_fn)) {
            let hargs: [1]JSValue = [script];
            const hr = deClearException(ctx, JS_Call(ctx, has_fn, wa, 1, &hargs));
            has_anchor = jsToBool(ctx, hr);
            JS_FreeValue(ctx, hr);
        }
        JS_FreeValue(ctx, has_fn);

        let anchor = jsNull();
        if (has_anchor) {
            const get_fn = JS_GetPropertyStr(ctx, wa, "get");
            if (JS_IsFunction(ctx, get_fn)) {
                let gargs: [1]JSValue = [script];
                const gr = deClearException(ctx, JS_Call(ctx, get_fn, wa, 1, &gargs));
                if (jsToBool(ctx, gr)) anchor = gr else JS_FreeValue(ctx, gr);
            }
            JS_FreeValue(ctx, get_fn);
        } else {
            const ns = JS_GetPropertyStr(ctx, script, "nextSibling");
            if (jsToBool(ctx, ns)) anchor = ns else JS_FreeValue(ctx, ns);
        }

        if (deIsObj(anchor)) {
            const ap = JS_GetPropertyStr(ctx, anchor, "parentNode");
            const same_p = deSameObj(ap, parent);
            JS_FreeValue(ctx, ap);
            if (!same_p) {
                JS_FreeValue(ctx, anchor);
                const ns = JS_GetPropertyStr(ctx, script, "nextSibling");
                anchor = if (jsToBool(ctx, ns)) ns else jsNull();
                if (!jsToBool(ctx, ns)) JS_FreeValue(ctx, ns);
            }
        }

        const set_fn = JS_GetPropertyStr(ctx, wa, "set");
        if (JS_IsFunction(ctx, set_fn)) {
            let sargs: [2]JSValue = [script, anchor];
            JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, set_fn, wa, 2, &sargs)));
        }
        JS_FreeValue(ctx, set_fn);

        out_host.* = JS_DupValue(ctx, parent);
        out_before.* = anchor;
        return true;
    }

    if (deIsObj(body)) {
        out_host.* = JS_DupValue(ctx, body);
        out_before.* = jsNull();
        return true;
    }
    const de = JS_GetPropertyStr(ctx, doc, "documentElement");
    if (deIsObj(de)) {
        out_host.* = de;
        out_before.* = jsNull();
        return true;
    }
    JS_FreeValue(ctx, de);
    return false;
}

fn deUpdateCompatModeFromWrite(ctx: *JSContext, doc: JSValue, markup: []const u8) {
    let i: usize = 0;
    while (i < markup.len && (markup[i] == ' ' || markup[i] == '\t' || markup[i] == '\r' || markup[i] == '\n')) : (i += 1) {}
    if (i + 9 > markup.len || !std.ascii.eqlIgnoreCase(markup[i .. i + 9], "<!doctype")) return;
    let end = i + 9;
    while (end < markup.len && markup[end] != '>') : (end += 1) {}
    if (end >= markup.len) return;
    let rest = std.mem.trim(u8, markup[i + 9 .. end], " \t\r\n");
    if (rest.len < 4 || !std.ascii.eqlIgnoreCase(rest[0..4], "html")) return;
    if (rest.len > 4 && rest[4] != ' ' && rest[4] != '\t' && rest[4] != '\r' && rest[4] != '\n') return;
    const after_html = std.mem.trim(u8, rest[4..], " \t\r\n");
    let pub_id: []const u8 = "";
    let sys_id: []const u8 = "";
    let is_strict = false;
    if (after_html.len == 0) {
        is_strict = true;
    } else if (after_html.len >= 6 && std.ascii.eqlIgnoreCase(after_html[0..6], "public")) {
        const pub_rest = std.mem.trim(u8, after_html[6..], " \t\r\n");
        if (pub_rest.len > 0 && (pub_rest[0] == '"' || pub_rest[0] == '\'')) {
            const q = pub_rest[0];
            let p_end: usize = 1;
            while (p_end < pub_rest.len && pub_rest[p_end] != q) : (p_end += 1) {}
            pub_id = pub_rest[1..p_end];
            const sys_rest = if (p_end < pub_rest.len) std.mem.trim(u8, pub_rest[p_end + 1 ..], " \t\r\n") else "";
            const has_sys = sys_rest.len > 0 && (sys_rest[0] == '"' || sys_rest[0] == '\'');
            if (has_sys) {
                const sq = sys_rest[0];
                let s_end: usize = 1;
                while (s_end < sys_rest.len && sys_rest[s_end] != sq) : (s_end += 1) {}
                sys_id = sys_rest[1..s_end];
            }
            if (std.ascii.startsWithIgnoreCase(pub_id, "-//W3C//DTD HTML 4.01//") ||
                std.ascii.startsWithIgnoreCase(pub_id, "-//W3C//DTD HTML 4.0//") ||
                std.ascii.startsWithIgnoreCase(pub_id, "-//W3C//DTD XHTML 1.0 Strict//") ||
                std.ascii.startsWithIgnoreCase(pub_id, "-//W3C//DTD XHTML 1.1//")) {
                is_strict = true;
            } else if ((std.ascii.startsWithIgnoreCase(pub_id, "-//W3C//DTD HTML 4.01 Transitional//") ||
                std.ascii.startsWithIgnoreCase(pub_id, "-//W3C//DTD HTML 4.01 Frameset//")) && has_sys) {
                is_strict = true;
            } else if (std.ascii.startsWithIgnoreCase(pub_id, "-//W3C//DTD XHTML 1.0 Transitional//") ||
                std.ascii.startsWithIgnoreCase(pub_id, "-//W3C//DTD XHTML 1.0 Frameset//")) {
                is_strict = true;
            }
        }
    } else if (after_html.len >= 6 && std.ascii.eqlIgnoreCase(after_html[0..6], "system")) {
        const sys_rest = std.mem.trim(u8, after_html[6..], " \t\r\n");
        if (sys_rest.len > 0 && (sys_rest[0] == '"' || sys_rest[0] == '\'')) {
            const q = sys_rest[0];
            let s_end: usize = 1;
            while (s_end < sys_rest.len && sys_rest[s_end] != q) : (s_end += 1) {}
            sys_id = sys_rest[1..s_end];
            if (std.ascii.eqlIgnoreCase(sys_id, "about:legacy-compat")) is_strict = true;
        }
    }
    if (!deIsObj(doc)) return;
    const mode_s = if (is_strict) "CSS1Compat" else "BackCompat";
    unsafe { * = JS_DefinePropertyValueStr(ctx, doc, "compatMode", jsNewString(ctx, mode_s), JS_PROP_C_W_E); }
    const dt_obj = JS_NewObject(ctx);
    if (deIsObj(dt_obj)) {
        * = JS_SetPropertyStr(ctx, dt_obj, "nodeType", jsInt(10));
        * = JS_SetPropertyStr(ctx, dt_obj, "name", jsNewString(ctx, rest[0..4]));
        * = JS_SetPropertyStr(ctx, dt_obj, "publicId", jsNewString(ctx, pub_id));
        * = JS_SetPropertyStr(ctx, dt_obj, "systemId", jsNewString(ctx, sys_id));
        * = JS_SetPropertyStr(ctx, doc, "_reopenDoctype", dt_obj);
    } else {
        JS_FreeValue(ctx, dt_obj);
    }
}

fn deIsVoidTagName(name: []const u8): bool {
    if (std.ascii.eqlIgnoreCase(name, "area")) return true;
    if (std.ascii.eqlIgnoreCase(name, "base")) return true;
    if (std.ascii.eqlIgnoreCase(name, "br")) return true;
    if (std.ascii.eqlIgnoreCase(name, "col")) return true;
    if (std.ascii.eqlIgnoreCase(name, "embed")) return true;
    if (std.ascii.eqlIgnoreCase(name, "hr")) return true;
    if (std.ascii.eqlIgnoreCase(name, "img")) return true;
    if (std.ascii.eqlIgnoreCase(name, "input")) return true;
    if (std.ascii.eqlIgnoreCase(name, "link")) return true;
    if (std.ascii.eqlIgnoreCase(name, "meta")) return true;
    if (std.ascii.eqlIgnoreCase(name, "param")) return true;
    if (std.ascii.eqlIgnoreCase(name, "source")) return true;
    if (std.ascii.eqlIgnoreCase(name, "track")) return true;
    if (std.ascii.eqlIgnoreCase(name, "wbr")) return true;
    return false;
}

fn deIsTagNameChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == ':' || c == '_';
}

fn deWriteBufNeedsMore(buf: []const u8, already_buffering: bool): bool {
    let i: usize = 0;
    let in_comment = false;
    let in_tag = false;
    let in_script = false;
    let quote: u8 = 0;
    let depth: i32 = 0;

    while (i < buf.len) {
        if (in_comment) {
            if (i + 2 < buf.len && buf[i] == '-' && buf[i + 1] == '-' && buf[i + 2] == '>') {
                in_comment = false;
                i += 3;
            } else {
                i += 1;
            }
            continue;
        }
        if (in_tag) {
            const tc = buf[i];
            if (quote != 0) {
                if (tc == quote) quote = 0;
            } else if (tc == '"' || tc == '\'') {
                quote = tc;
            } else if (tc == '>') {
                in_tag = false;
            }
            i += 1;
            continue;
        }
        if (in_script) {
            if (buf[i] == '<' && i + 8 < buf.len && deStartsWithIgnoreCaseAt(buf, i, "</script")) {
                const after = i + 8;
                const ch = buf[after];
                if (ch == '>' || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '/') {
                    in_script = false;
                    in_tag = true;
                    i = after;
                    continue;
                }
            }
            i += 1;
            continue;
        }
        if (buf[i] == '<') {
            if (i + 3 < buf.len && buf[i + 1] == '!' && buf[i + 2] == '-' && buf[i + 3] == '-') {
                in_comment = true;
                i += 4;
                continue;
            }
            if (i + 1 >= buf.len) {
                return true;
            }
            const next_c = buf[i + 1];
            if (next_c == '!' || next_c == '?') {
                in_tag = true;
                i += 2;
                continue;
            }
            let is_close = false;
            let name_start = i + 1;
            if (next_c == '/') {
                is_close = true;
                name_start = i + 2;
            }
            let name_end = name_start;
            while (name_end < buf.len && deIsTagNameChar(buf[name_end])) : (name_end += 1) {}
            const tag_name = buf[name_start..name_end];
            // Find closing '>' honoring quotes
            let j = name_end;
            let q: u8 = 0;
            let found_gt = false;
            while (j < buf.len) : (j += 1) {
                const cj = buf[j];
                if (q != 0) {
                    if (cj == q) q = 0;
                } else if (cj == '"' || cj == '\'') {
                    q = cj;
                } else if (cj == '>') {
                    found_gt = true;
                    break;
                }
            }
            if (!found_gt) {
                return true;
            }
            if (tag_name.len > 0) {
                if (is_close) {
                    if (depth > 0) depth -= 1;
                } else {
                    let prev_idx = j;
                    while (prev_idx > name_end && (buf[prev_idx - 1] == ' ' || buf[prev_idx - 1] == '\t' || buf[prev_idx - 1] == '\r' || buf[prev_idx - 1] == '\n')) : (prev_idx -= 1) {}
                    const self_closing = prev_idx > name_end && buf[prev_idx - 1] == '/';
                    if (std.ascii.eqlIgnoreCase(tag_name, "script") && !self_closing) {
                        in_script = true;
                    } else if (!self_closing && !deIsVoidTagName(tag_name)) {
                        depth += 1;
                    }
                }
            }
            i = j + 1;
            continue;
        }
        i += 1;
    }

    if (in_comment || in_tag || in_script) return true;
    if (already_buffering && depth > 0) return true;
    return false;
}

fn deIsHeadMetadataNode(ctx: *JSContext, arena: std.mem.Allocator, node: JSValue): bool {
    const nt = deGetNodeType(ctx, node);
    if (nt == 8) return true; // Comment
    if (nt == 3) {
        const tv = JS_GetPropertyStr(ctx, node, "nodeValue");
        defer JS_FreeValue(ctx, tv);
        if (jsIsNull(tv) || jsIsUndefined(tv)) return true;
        const ts = deToOwnedSlice(ctx, arena, tv) catch return false;
        defer unsafe { arena.free(ts); }
        for (c of ts) {
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0C) return false;
        }
        return true;
    }
    if (nt != 1) return false;
    const tn = JS_GetPropertyStr(ctx, node, "tagName");
    defer JS_FreeValue(ctx, tn);
    const ts = deToOwnedSlice(ctx, arena, tn) catch return false;
    defer unsafe { arena.free(ts); }
    return std.ascii.eqlIgnoreCase(ts, "style") ||
        std.ascii.eqlIgnoreCase(ts, "meta") ||
        std.ascii.eqlIgnoreCase(ts, "link") ||
        std.ascii.eqlIgnoreCase(ts, "title") ||
        std.ascii.eqlIgnoreCase(ts, "base") ||
        std.ascii.eqlIgnoreCase(ts, "template");
}

fn deBodyHasElementChild(ctx: *JSContext, body: JSValue): bool {
    if (!deIsObj(body)) return false;
    const fec = JS_GetPropertyStr(ctx, body, "firstElementChild");
    defer JS_FreeValue(ctx, fec);
    return deIsObj(fec);
}

fn deAppendCheckedWriteArgs(
    ctx: *JSContext,
    arena: std.mem.Allocator,
    argc: i32,
    argv: [*]const JSValue!,
    sink_name: []const u8,
    out_buf: *OwnedBytes,
): bool {
    let all_trusted = true;
    let j: i32 = 0;
    while (j < argc) : (j += 1) {
        if (!ttIsHtml(ctx, unsafe { argv[j] })) {
            all_trusted = false;
            break;
        }
    }
    let joined_buf = OwnedBytes.init(arena);
    let i: i32 = 0;
    while (i < argc) : (i += 1) {
        const raw_arg = unsafe { argv[i] };
        const part_val = if (ttIsHtml(ctx, raw_arg)) ttExtractHtmlValue(ctx, raw_arg) else JS_DupValue(ctx, raw_arg);
        defer JS_FreeValue(ctx, part_val);
        const part = deToOwnedSlice(ctx, arena, part_val) catch return false;
        joined_buf.appendSlice(part) catch {
            unsafe { arena.free(part); }
            return false;
        };
        unsafe { arena.free(part); }
    }
    if (all_trusted) {
        out_buf.appendSlice(joined_buf.items) catch return false;
        return true;
    }
    const joined_js = jsNewString(ctx, joined_buf.items);
    defer JS_FreeValue(ctx, joined_js);
    const checked = ttRequireHtml(ctx, joined_js, sink_name);
    if (jsIsException(checked)) return false;
    defer JS_FreeValue(ctx, checked);
    const checked_slice = deToOwnedSlice(ctx, arena, checked) catch return false;
    defer unsafe { arena.free(checked_slice); }
    out_buf.appendSlice(checked_slice) catch return false;
    return true;
}

fn deElementIsCustomCandidate(ctx: *JSContext, node: JSValue): bool {
    if (!deIsObj(node) || deGetNodeType(ctx, node) != 1) return false;
    const ln_v = JS_GetPropertyStr(ctx, node, "localName");
    defer JS_FreeValue(ctx, ln_v);
    let ln_len: usize = 0;
    const ln_ptr = JS_ToCStringLen2(ctx, &ln_len, ln_v, 0);
    if (ln_ptr == null) return false;
    defer JS_FreeCString(ctx, ln_ptr);
    const ln_slice = unsafe { ln_ptr.?[0..ln_len] };
    return std.mem.indexOfScalar(u8, ln_slice, '-') != null;
}

fn deSubtreeHasCustomElement(ctx: *JSContext, node: JSValue): bool {
    if (!deIsObj(node) || deGetNodeType(ctx, node) != 1) return false;
    if (deElementIsCustomCandidate(ctx, node)) return true;
    const ch = JS_GetPropertyStr(ctx, node, "childNodes");
    defer JS_FreeValue(ctx, ch);
    const len = deGetArrayLen(ctx, ch);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const kid = JS_GetPropertyUint32(ctx, ch, @as(u32, @intCast(i)));
        const found = deSubtreeHasCustomElement(ctx, kid);
        JS_FreeValue(ctx, kid);
        if (found) return true;
    }
    return false;
}

fn deSetParserBlockingLinkEntry(ctx: *JSContext, doc: JSValue, href_raw: []const u8) {
    const href_trim = std.mem.trim(u8, href_raw, " \t\r\n");
    if (href_trim.len == 0 || href_trim.len >= 2048 || !deIsObj(doc)) return;
    let pb_map = JS_GetPropertyStr(ctx, doc, "_capsurf_parser_blocking_links");
    if (!deIsObj(pb_map)) {
        JS_FreeValue(ctx, pb_map);
        pb_map = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, doc, "_capsurf_parser_blocking_links", JS_DupValue(ctx, pb_map));
    }
    defer JS_FreeValue(ctx, pb_map);
    if (deIsObj(pb_map)) {
        let key_buf: [2049]u8 = undefined;
        @memcpy(key_buf[0..href_trim.len], href_trim);
        key_buf[href_trim.len] = 0;
        * = JS_SetPropertyStr(ctx, pb_map, key_buf[0..href_trim.len :0].ptr, jsBool(true));
    }
}

fn deMarkParserInsertedLinks(ctx: *JSContext, doc: JSValue, in_head: bool, node: JSValue, depth: u32) {
    if (depth > 64 || !deIsObj(node)) return;
    if (deGetNodeType(ctx, node) != 1) return;
    const tn = JS_GetPropertyStr(ctx, node, "tagName");
    defer JS_FreeValue(ctx, tn);
    if (!jsIsNull(tn) && !jsIsUndefined(tn)) {
        let tlen: usize = 0;
        const tptr = JS_ToCStringLen2(ctx, &tlen, tn, 0);
        if (tptr != null) {
            const ts = unsafe { tptr.?[0..tlen] };
            if (std.ascii.eqlIgnoreCase(ts, "link")) {
                * = JS_SetPropertyStr(ctx, node, "_isParserInserted", jsBool(true));
                if (in_head && deIsObj(doc)) {
                    const ga = JS_GetPropertyStr(ctx, node, "getAttribute");
                    defer JS_FreeValue(ctx, ga);
                    let is_disabled = false;
                    let is_stylesheet = false;
                    let has_alternate = false;
                    let is_media_print = false;
                    if (JS_IsFunction(ctx, ga)) {
                        const dis_k = jsNewString(ctx, "disabled");
                        let dis_args: [1]JSValue = [dis_k];
                        const dis_v = deClearException(ctx, JS_Call(ctx, ga, node, 1, &dis_args));
                        JS_FreeValue(ctx, dis_k);
                        if (!jsIsNull(dis_v) && !jsIsUndefined(dis_v)) is_disabled = true;
                        JS_FreeValue(ctx, dis_v);

                        if (!is_disabled) {
                            const rel_k = jsNewString(ctx, "rel");
                            let rel_args: [1]JSValue = [rel_k];
                            const rel_v = deClearException(ctx, JS_Call(ctx, ga, node, 1, &rel_args));
                            JS_FreeValue(ctx, rel_k);
                            if (!jsIsNull(rel_v) && !jsIsUndefined(rel_v)) {
                                let rlen: usize = 0;
                                const rptr = JS_ToCStringLen2(ctx, &rlen, rel_v, 0);
                                if (rptr != null) {
                                    const rs = unsafe { rptr.?[0..rlen] };
                                    let rit = std.mem.tokenizeAny(u8, rs, " \t\r\n");
                                    while (rt := rit.next()) {
                                        if (std.ascii.eqlIgnoreCase(rt, "alternate")) {
                                            has_alternate = true;
                                        } else if (std.ascii.eqlIgnoreCase(rt, "stylesheet")) {
                                            is_stylesheet = true;
                                        }
                                    }
                                    JS_FreeCString(ctx, rptr);
                                }
                            }
                            JS_FreeValue(ctx, rel_v);
                        }
                        if (!is_disabled && is_stylesheet && !has_alternate) {
                            const med_k = jsNewString(ctx, "media");
                            let med_args: [1]JSValue = [med_k];
                            const med_v = deClearException(ctx, JS_Call(ctx, ga, node, 1, &med_args));
                            JS_FreeValue(ctx, med_k);
                            if (!jsIsNull(med_v) && !jsIsUndefined(med_v)) {
                                let mlen: usize = 0;
                                const mptr = JS_ToCStringLen2(ctx, &mlen, med_v, 0);
                                if (mptr != null) {
                                    const ms = std.mem.trim(u8, unsafe { mptr.?[0..mlen] }, " \t\r\n");
                                    if (std.ascii.eqlIgnoreCase(ms, "print")) is_media_print = true;
                                    JS_FreeCString(ctx, mptr);
                                }
                            }
                            JS_FreeValue(ctx, med_v);
                        }
                        if (!is_disabled && is_stylesheet && !has_alternate && !is_media_print) {
                            const href_k = jsNewString(ctx, "href");
                            let href_args: [1]JSValue = [href_k];
                            const href_v = deClearException(ctx, JS_Call(ctx, ga, node, 1, &href_args));
                            JS_FreeValue(ctx, href_k);
                            if (!jsIsNull(href_v) && !jsIsUndefined(href_v)) {
                                let hlen: usize = 0;
                                const hptr = JS_ToCStringLen2(ctx, &hlen, href_v, 0);
                                if (hptr != null) {
                                    deSetParserBlockingLinkEntry(ctx, doc, unsafe { hptr.?[0..hlen] });
                                    JS_FreeCString(ctx, hptr);
                                }
                            }
                            JS_FreeValue(ctx, href_v);
                            const abs_v = JS_GetPropertyStr(ctx, node, "href");
                            if (!jsIsNull(abs_v) && !jsIsUndefined(abs_v)) {
                                let alen: usize = 0;
                                const aptr = JS_ToCStringLen2(ctx, &alen, abs_v, 0);
                                if (aptr != null) {
                                    deSetParserBlockingLinkEntry(ctx, doc, unsafe { aptr.?[0..alen] });
                                    JS_FreeCString(ctx, aptr);
                                }
                            }
                            JS_FreeValue(ctx, abs_v);
                        }
                    }
                }
            } else if (std.ascii.eqlIgnoreCase(ts, "style")) {
                * = JS_SetPropertyStr(ctx, node, "_isParserInserted", jsBool(true));
                let is_print = false;
                const ga_st = JS_GetPropertyStr(ctx, node, "getAttribute");
                if (JS_IsFunction(ctx, ga_st)) {
                    const mk_st = jsNewString(ctx, "media");
                    let ma_st: [1]JSValue = [mk_st];
                    const mv_st = deClearException(ctx, JS_Call(ctx, ga_st, node, 1, &ma_st));
                    JS_FreeValue(ctx, mk_st);
                    if (!jsIsNull(mv_st) && !jsIsUndefined(mv_st)) {
                        let mlen: usize = 0;
                        const mptr = JS_ToCStringLen2(ctx, &mlen, mv_st, 0);
                        if (mptr != null) {
                            const mt = std.mem.trim(u8, unsafe { mptr.?[0..mlen] }, " \t\r\n");
                            if (std.ascii.eqlIgnoreCase(mt, "print")) is_print = true;
                            JS_FreeCString(ctx, mptr);
                        }
                    }
                    JS_FreeValue(ctx, mv_st);
                }
                JS_FreeValue(ctx, ga_st);
                if (!is_print) {
                    const tc_v = JS_GetPropertyStr(ctx, node, "textContent");
                    if (!jsIsNull(tc_v) && !jsIsUndefined(tc_v)) {
                        let tlen_st: usize = 0;
                        const tptr_st = JS_ToCStringLen2(ctx, &tlen_st, tc_v, 0);
                        if (tptr_st != null) {
                            const trimmed_st = std.mem.trim(u8, unsafe { tptr_st.?[0..tlen_st] }, " \t\r\n");
                            if (trimmed_st.len > 0 && trimmed_st.len + 10 < 1024) {
                                let sp_buf: [1025]u8 = undefined;
                                const pfx = "__style__:";
                                @memcpy(sp_buf[0..pfx.len], pfx);
                                @memcpy(sp_buf[pfx.len .. pfx.len + trimmed_st.len], trimmed_st);
                                deSetParserBlockingLinkEntry(ctx, doc, sp_buf[0 .. pfx.len + trimmed_st.len]);
                            }
                            JS_FreeCString(ctx, tptr_st);
                        }
                    }
                    JS_FreeValue(ctx, tc_v);
                }
            }
            JS_FreeCString(ctx, tptr);
        }
    }
    let child = JS_GetPropertyStr(ctx, node, "firstChild");
    let guard: u32 = 0;
    while (deIsObj(child) && guard < 4096) : (guard += 1) {
        deMarkParserInsertedLinks(ctx, doc, in_head, child, depth + 1);
        const next = JS_GetPropertyStr(ctx, child, "nextSibling");
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
}

fn deInsertParsedNode(ctx: *JSContext, parent: JSValue, before: JSValue, node: JSValue, use_ib: bool) {
    if (!deIsObj(node)) return;
    const has_ce = deSubtreeHasCustomElement(ctx, node);
    const saved = if (has_ce) JS_NewArray(ctx) else jsUndefined();
    defer if (has_ce) JS_FreeValue(ctx, saved);
    let saved_len: u32 = 0;
    if (has_ce) {
        const rm = JS_GetPropertyStr(ctx, node, "removeChild");
        if (JS_IsFunction(ctx, rm)) {
            let guard: i32 = 0;
            while (guard < 4096) : (guard += 1) {
                const fc = JS_GetPropertyStr(ctx, node, "firstChild");
                if (!deIsObj(fc)) {
                    JS_FreeValue(ctx, fc);
                    break;
                }
                let rargs: [1]JSValue = [fc];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, rm, node, 1, &rargs)));
                * = JS_SetPropertyUint32(ctx, saved, saved_len, JS_DupValue(ctx, fc));
                saved_len += 1;
                JS_FreeValue(ctx, fc);
            }
        }
        JS_FreeValue(ctx, rm);
    }

    if (use_ib) {
        const ib = JS_GetPropertyStr(ctx, parent, "insertBefore");
        if (JS_IsFunction(ctx, ib)) {
            let iargs: [2]JSValue = [node, before];
            JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, ib, parent, 2, &iargs)));
        } else {
            const ac = JS_GetPropertyStr(ctx, parent, "appendChild");
            if (JS_IsFunction(ctx, ac)) {
                let aargs: [1]JSValue = [node];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, ac, parent, 1, &aargs)));
            }
            JS_FreeValue(ctx, ac);
        }
        JS_FreeValue(ctx, ib);
    } else {
        const ac = JS_GetPropertyStr(ctx, parent, "appendChild");
        if (JS_IsFunction(ctx, ac)) {
            let aargs: [1]JSValue = [node];
            JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, ac, parent, 1, &aargs)));
        }
        JS_FreeValue(ctx, ac);
    }

    if (has_ce && saved_len > 0) {
        let idx: u32 = 0;
        while (idx < saved_len) : (idx += 1) {
            const kid = JS_GetPropertyUint32(ctx, saved, idx);
            deInsertParsedNode(ctx, node, jsNull(), kid, false);
            JS_FreeValue(ctx, kid);
        }
    }
}

@c fn qjs_de_doc_write_impl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (deIsDynamicMarkupBlocked(ctx, this_val)) {
        return deThrowDomEx(ctx, "Failed to execute 'write' on 'Document': Cannot call write() during custom element reactions.", "InvalidStateError");
    }
    const global = unsafe { func_data[0] };
    const state = unsafe { func_data[1] };

    const arena = std.heap.c_allocator;
    let buf = OwnedBytes.init(arena);

    let was_buffering = false;
    if (deIsObj(this_val)) {
        const pending_val = JS_GetPropertyStr(ctx, this_val, "_writePendingBuf");
        if (jsToBool(ctx, pending_val)) {
            const prev = deToOwnedSlice(ctx, arena, pending_val) catch "";
            if (prev.len > 0) {
                was_buffering = true;
                buf.appendSlice(prev) catch {
                    unsafe { arena.free(prev); }
                    JS_FreeValue(ctx, pending_val);
                    return jsException();
                };
                unsafe { arena.free(prev); }
            }
        }
        JS_FreeValue(ctx, pending_val);
    }

    if (!deAppendCheckedWriteArgs(ctx, arena, argc, argv, "Document write", &buf)) {
        return jsException();
    }
    const markup = buf.items;

    if (deIsObj(this_val) && deWriteBufNeedsMore(markup, was_buffering)) {
        * = JS_SetPropertyStr(ctx, this_val, "_writePendingBuf", jsNewString(ctx, markup));
        if (!was_buffering) {
            // If an unclosed <script> (or <svg><script>) was written, insert the open
            // element into document.body now with its [[ScriptText]] snapshot so DOM API
            // mutations during loading are observable before </script> closes it.
            let scr_pos: (usize)? = null;
            let k: usize = 0;
            while (k + 7 <= markup.len) : (k += 1) {
                if (deStartsWithIgnoreCaseAt(markup, k, "<script")) {
                    const next_c = if (k + 7 < markup.len) markup[k + 7] else '>';
                    if (next_c == '>' || next_c == ' ' || next_c == '\t' || next_c == '\n' || next_c == '\r' || next_c == '/') {
                        scr_pos = k;
                        break;
                    }
                }
            }
            if (sp := scr_pos) {
                let gt_pos: (usize)? = null;
                let g_i = sp + 7;
                while (g_i < markup.len) : (g_i += 1) {
                    if (markup[g_i] == '>') {
                        gt_pos = g_i;
                        break;
                    }
                }
                if (gp := gt_pos) {
                    let is_svg_script = false;
                    let sv_i: usize = 0;
                    while (sv_i + 4 <= sp) : (sv_i += 1) {
                        if (deStartsWithIgnoreCaseAt(markup, sv_i, "<svg")) {
                            is_svg_script = true;
                            break;
                        }
                    }
                    const init_text = markup[gp + 1 ..];
                    const body_v = JS_GetPropertyStr(ctx, this_val, "body");
                    if (deIsObj(body_v)) {
                        const create_ns_fn = JS_GetPropertyStr(ctx, this_val, "createElementNS");
                        const create_el_fn = JS_GetPropertyStr(ctx, this_val, "createElement");
                        const create_txt_fn = JS_GetPropertyStr(ctx, this_val, "createTextNode");
                        const append_fn = JS_GetPropertyStr(ctx, body_v, "appendChild");
                        if (JS_IsFunction(ctx, create_el_fn) && JS_IsFunction(ctx, append_fn)) {
                            let scr_el = jsUndefined();
                            let container = body_v;
                            let owns_container = false;
                            if (is_svg_script && JS_IsFunction(ctx, create_ns_fn)) {
                                const svg_ns = jsNewString(ctx, "http://www.w3.org/2000/svg");
                                const svg_tag = jsNewString(ctx, "svg");
                                let sa: [2]JSValue = [svg_ns, svg_tag];
                                const svg_el = JS_Call(ctx, create_ns_fn, this_val, 2, unsafe { @ptrCast(&sa[0]) });
                                JS_FreeValue(ctx, svg_tag);
                                const scr_tag = jsNewString(ctx, "script");
                                let ska: [2]JSValue = [svg_ns, scr_tag];
                                scr_el = JS_Call(ctx, create_ns_fn, this_val, 2, unsafe { @ptrCast(&ska[0]) });
                                JS_FreeValue(ctx, scr_tag);
                                JS_FreeValue(ctx, svg_ns);
                                if (deIsObj(svg_el)) {
                                    let ba: [1]JSValue = [svg_el];
                                    const br = JS_Call(ctx, append_fn, body_v, 1, unsafe { @ptrCast(&ba[0]) });
                                    if (jsIsException(br)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, br);
                                    container = svg_el;
                                    owns_container = true;
                                } else {
                                    if (jsIsException(svg_el)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, svg_el);
                                }
                            } else {
                                const scr_tag = jsNewString(ctx, "script");
                                let ca: [1]JSValue = [scr_tag];
                                scr_el = JS_Call(ctx, create_el_fn, this_val, 1, unsafe { @ptrCast(&ca[0]) });
                                JS_FreeValue(ctx, scr_tag);
                            }
                            if (deIsObj(scr_el)) {
                                * = JS_SetPropertyStr(ctx, scr_el, "_alreadyStarted", jsBool(true));
                                * = JS_SetPropertyStr(ctx, scr_el, "_capsurf_tt_script_trusted_text", jsNewString(ctx, init_text));
                                if (init_text.len > 0 && JS_IsFunction(ctx, create_txt_fn)) {
                                    const tn_arg = jsNewString(ctx, init_text);
                                    let ta: [1]JSValue = [tn_arg];
                                    const tn = JS_Call(ctx, create_txt_fn, this_val, 1, unsafe { @ptrCast(&ta[0]) });
                                    JS_FreeValue(ctx, tn_arg);
                                    if (deIsObj(tn)) {
                                        const s_app = JS_GetPropertyStr(ctx, scr_el, "appendChild");
                                        if (JS_IsFunction(ctx, s_app)) {
                                            let taa: [1]JSValue = [tn];
                                            const tr = JS_Call(ctx, s_app, scr_el, 1, unsafe { @ptrCast(&taa[0]) });
                                            if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, tr);
                                        }
                                        JS_FreeValue(ctx, s_app);
                                    }
                                    if (jsIsException(tn)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, tn);
                                }
                                const c_app = JS_GetPropertyStr(ctx, container, "appendChild");
                                if (JS_IsFunction(ctx, c_app)) {
                                    let ca2: [1]JSValue = [scr_el];
                                    const cr = JS_Call(ctx, c_app, container, 1, unsafe { @ptrCast(&ca2[0]) });
                                    if (jsIsException(cr)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, cr);
                                }
                                JS_FreeValue(ctx, c_app);
                                * = JS_SetPropertyStr(ctx, this_val, "_writePendingScriptEl", JS_DupValue(ctx, scr_el));
                                * = JS_SetPropertyStr(ctx, this_val, "_writePendingScriptText", jsNewString(ctx, init_text));
                            }
                            if (jsIsException(scr_el)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, scr_el);
                            if (owns_container) JS_FreeValue(ctx, container);
                        }
                        JS_FreeValue(ctx, append_fn);
                        JS_FreeValue(ctx, create_txt_fn);
                        JS_FreeValue(ctx, create_el_fn);
                        JS_FreeValue(ctx, create_ns_fn);
                    }
                    JS_FreeValue(ctx, body_v);
                }
            }
        }
        return jsUndefined();
    }
    let effective_markup = markup;
    if (was_buffering && deIsObj(this_val)) {
        * = JS_SetPropertyStr(ctx, this_val, "_writePendingBuf", jsNewString(ctx, ""));
        const pending_scr = JS_GetPropertyStr(ctx, this_val, "_writePendingScriptEl");
        if (deIsObj(pending_scr)) {
            const trusted_val = JS_GetPropertyStr(ctx, this_val, "_writePendingScriptText");
            const cur_tc = JS_GetPropertyStr(ctx, pending_scr, "textContent");
            const t_s = deToOwnedSlice(ctx, arena, trusted_val) catch "";
            const c_s = deToOwnedSlice(ctx, arena, cur_tc) catch "";
            const mutated = !std.mem.eql(u8, t_s, c_s);
            if (t_s.len > 0) unsafe { arena.free(t_s); }
            if (c_s.len > 0) unsafe { arena.free(c_s); }
            JS_FreeValue(ctx, cur_tc);
            JS_FreeValue(ctx, trusted_val);
            * = JS_SetPropertyStr(ctx, this_val, "_writePendingScriptEl", jsNull());
            * = JS_SetPropertyStr(ctx, this_val, "_writePendingScriptText", jsNewString(ctx, ""));
            if (mutated) {
                // Element was mutated via DOM API before </script>: validate via Trusted Types.
                // If ttRequireScript rejects (no defaultPolicy.createScript), skip the mutated script.
                let allow_mutated = true;
                const check_arg = jsNewString(ctx, "");
                const chk_res = ttRequireScript(ctx, check_arg, "HTMLScriptElement text");
                JS_FreeValue(ctx, check_arg);
                if (jsIsException(chk_res)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                    allow_mutated = false;
                } else {
                    JS_FreeValue(ctx, chk_res);
                }
                if (!allow_mutated) {
                    // Advance effective_markup past the first </script> so the mutated script is skipped
                    // while any subsequent <script> elements in the write execute normally.
                    let ci: usize = 0;
                    while (ci + 9 <= markup.len) : (ci += 1) {
                        if (deStartsWithIgnoreCaseAt(markup, ci, "</script>")) {
                            effective_markup = markup[ci + 9 ..];
                            break;
                        }
                    }
                }
            }
        }
        JS_FreeValue(ctx, pending_scr);
    }

    deUpdateCompatModeFromWrite(ctx, this_val, effective_markup);

    let defer_scripts = false;
    let sr_scan: usize = 0;
    while (sr_scan + 14 <= effective_markup.len) : (sr_scan += 1) {
        if (deStartsWithIgnoreCaseAt(effective_markup, sr_scan, "shadowrootmode")) {
            defer_scripts = true;
            break;
        }
    }
    let had_scripts = false;
    if (!defer_scripts) {
        const dv_scr = JS_GetPropertyStr(ctx, this_val, "defaultView");
        defer JS_FreeValue(ctx, dv_scr);
        const target_scr_global = if (deIsObj(dv_scr)) dv_scr else global;
        had_scripts = deEnqueueWrittenScripts(ctx, target_scr_global, state, effective_markup);
    }
    const should_strip = had_scripts || defer_scripts;
    const non_script = if (should_strip) (deStripScriptsAlloc(arena, effective_markup) catch return jsException()) else effective_markup;
    defer if (should_strip) unsafe { arena.free(non_script); }

    if (non_script.len > 0) {
        deApplyBodyOpenAttrs(ctx, this_val, non_script);
        let host = jsNull();
        let before = jsNull();
        if (deResolveWriteInsertionPoint(ctx, global, this_val, &host, &before)) {
            defer JS_FreeValue(ctx, host);
            defer JS_FreeValue(ctx, before);
            const ce = JS_GetPropertyStr(ctx, this_val, "createElement");
            if (JS_IsFunction(ctx, ce)) {
                const div_s = jsNewString(ctx, "div");
                let cargs: [1]JSValue = [div_s];
                const temp = deClearException(ctx, JS_Call(ctx, ce, this_val, 1, &cargs));
                JS_FreeValue(ctx, div_s);
                if (deIsObj(temp)) {
                    const prev_bypass = ttSetBypassInnerHtmlCheck(true);
                    const set_ret = JS_SetPropertyStr(ctx, temp, "innerHTML", jsNewString(ctx, non_script));
                    * = ttSetBypassInnerHtmlCheck(prev_bypass);
                    if (set_ret < 0) {
                        JS_FreeValue(ctx, temp);
                        JS_FreeValue(ctx, ce);
                        return jsException();
                    }
                    const head = JS_GetPropertyStr(ctx, this_val, "head");
                    defer JS_FreeValue(ctx, head);
                    const body = JS_GetPropertyStr(ctx, this_val, "body");
                    defer JS_FreeValue(ctx, body);
                    if (deIsObj(this_val) &&
                        !deHasTruthyProp(ctx, this_val, "_reopened") &&
                        !deHasTruthyProp(ctx, this_val, "_currentScript") &&
                        !deHasTruthyProp(ctx, this_val, "currentScript") &&
                        deIsObj(body) && deSameObj(host, body) && jsIsNull(before))
                    {
                        const body_rm = JS_GetPropertyStr(ctx, body, "removeChild");
                        if (JS_IsFunction(ctx, body_rm)) {
                            let clr_guard: i32 = 0;
                            while (clr_guard < 4096) : (clr_guard += 1) {
                                const bfc = JS_GetPropertyStr(ctx, body, "firstChild");
                                if (!deIsObj(bfc)) {
                                    JS_FreeValue(ctx, bfc);
                                    break;
                                }
                                let bargs: [1]JSValue = [bfc];
                                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, body_rm, body, 1, &bargs)));
                                JS_FreeValue(ctx, bfc);
                            }
                        }
                        JS_FreeValue(ctx, body_rm);
                        * = JS_SetPropertyStr(ctx, this_val, "_reopened", jsBool(true));
                    }
                    let in_reopen_head = deHasTruthyProp(ctx, this_val, "_reopened") &&
                        deIsObj(head) && deIsObj(body) &&
                        deSameObj(host, body) && !deSameObj(head, body) &&
                        jsIsNull(before) && !deBodyHasElementChild(ctx, body);
                    const head_ac = if (in_reopen_head) JS_GetPropertyStr(ctx, head, "appendChild") else jsUndefined();
                    defer JS_FreeValue(ctx, head_ac);
                    const host_is_head = deIsObj(head) && deSameObj(host, head);
                    let inserted_into_head = false;
                    const ib = JS_GetPropertyStr(ctx, host, "insertBefore");
                    const ac = JS_GetPropertyStr(ctx, host, "appendChild");
                    const rm = JS_GetPropertyStr(ctx, temp, "removeChild");
                    let guard: i32 = 0;
                    while (guard < 4096) : (guard += 1) {
                        const fc = JS_GetPropertyStr(ctx, temp, "firstChild");
                        if (!deIsObj(fc)) {
                            JS_FreeValue(ctx, fc);
                            break;
                        }
                        if (JS_IsFunction(ctx, rm)) {
                            let rargs: [1]JSValue = [fc];
                            JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, rm, temp, 1, &rargs)));
                        }
                        const link_in_head = host_is_head || (in_reopen_head && JS_IsFunction(ctx, head_ac) && deIsHeadMetadataNode(ctx, arena, fc));
                        deMarkParserInsertedLinks(ctx, this_val, link_in_head, fc, 0);
                        if (in_reopen_head && JS_IsFunction(ctx, head_ac) && deIsHeadMetadataNode(ctx, arena, fc)) {
                            let hargs: [1]JSValue = [fc];
                            JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, head_ac, head, 1, &hargs)));
                            inserted_into_head = true;
                        } else {
                            if (in_reopen_head) in_reopen_head = false;
                            if (deSubtreeHasCustomElement(ctx, fc)) {
                                deInsertParsedNode(ctx, host, before, fc, JS_IsFunction(ctx, ib));
                            } else if (JS_IsFunction(ctx, ib)) {
                                let iargs: [2]JSValue = [fc, before];
                                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, ib, host, 2, &iargs)));
                            } else if (JS_IsFunction(ctx, ac)) {
                                let aargs: [1]JSValue = [fc];
                                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, ac, host, 1, &aargs)));
                            }
                        }
                        JS_FreeValue(ctx, fc);
                    }
                    if (inserted_into_head && deIsObj(this_val)) {
                        * = JS_SetPropertyStr(ctx, this_val, "_capsurfIdDirty", jsBool(true));
                    }
                    JS_FreeValue(ctx, ib);
                    JS_FreeValue(ctx, ac);
                    JS_FreeValue(ctx, rm);
                }
                JS_FreeValue(ctx, temp);
            }
            JS_FreeValue(ctx, ce);
        }
        deSyncIframeNamedGlobals(ctx, this_val);
    } else if (!had_scripts && !defer_scripts &&
        deIsObj(this_val) &&
        !deHasTruthyProp(ctx, this_val, "_reopened") &&
        !deHasTruthyProp(ctx, this_val, "_currentScript") &&
        !deHasTruthyProp(ctx, this_val, "currentScript"))
    {
        const body = JS_GetPropertyStr(ctx, this_val, "body");
        defer JS_FreeValue(ctx, body);
        if (deIsObj(body)) {
            const body_rm = JS_GetPropertyStr(ctx, body, "removeChild");
            if (JS_IsFunction(ctx, body_rm)) {
                let clr_guard: i32 = 0;
                while (clr_guard < 4096) : (clr_guard += 1) {
                    const bfc = JS_GetPropertyStr(ctx, body, "firstChild");
                    if (!deIsObj(bfc)) {
                        JS_FreeValue(ctx, bfc);
                        break;
                    }
                    let bargs: [1]JSValue = [bfc];
                    JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, body_rm, body, 1, &bargs)));
                    JS_FreeValue(ctx, bfc);
                }
            } else {
                deNotifyAndClearChildren(ctx, body);
            }
            JS_FreeValue(ctx, body_rm);
        }
    }
    if (defer_scripts) {
        const dv = JS_GetPropertyStr(ctx, this_val, "defaultView");
        defer JS_FreeValue(ctx, dv);
        const target_global = if (deIsObj(dv)) dv else global;
        * = deEnqueueWrittenScripts(ctx, target_global, state, markup);
    }
    return jsUndefined();
}

@c fn qjs_de_doc_writeln(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const arena = std.heap.c_allocator;
    let buf = OwnedBytes.init(arena);
    if (!deAppendCheckedWriteArgs(ctx, arena, argc, argv, "Document writeln", &buf)) {
        return jsException();
    }
    buf.appendByte('\n') catch return jsException();
    const w_fn = JS_GetPropertyStr(ctx, this_val, "write");
    defer JS_FreeValue(ctx, w_fn);
    if (!JS_IsFunction(ctx, w_fn)) return jsUndefined();
    const arg = jsNewString(ctx, buf.items);
    defer JS_FreeValue(ctx, arg);
    let args: [1]JSValue = [arg];
    const prev_bypass = ttSetBypassDocWriteCheck(true);
    const res = JS_Call(ctx, w_fn, this_val, 1, &args);
    * = ttSetBypassDocWriteCheck(prev_bypass);
    return res;
}

@c fn qjs_de_parsed_doc_open(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const doc_open = unsafe { func_data[0] };
    if (deIsObj(this_val)) {
        * = JS_SetPropertyStr(ctx, this_val, "_reopenActive", jsBool(true));
        const head = JS_GetPropertyStr(ctx, this_val, "head");
        deNotifyAndClearChildren(ctx, head);
        JS_FreeValue(ctx, head);
        const body = JS_GetPropertyStr(ctx, this_val, "body");
        deNotifyAndClearChildren(ctx, body);
        JS_FreeValue(ctx, body);
    }
    return JS_Call(ctx, doc_open, this_val, argc, argv);
}

@c fn qjs_de_parsed_doc_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const doc_close = unsafe { func_data[0] };
    if (deHasTruthyProp(ctx, this_val, "_reopenActive")) {
        * = JS_SetPropertyStr(ctx, this_val, "_reopenActive", jsBool(false));
        const dv = JS_GetPropertyStr(ctx, this_val, "defaultView");
        const fe = if (deIsObj(dv)) JS_GetPropertyStr(ctx, dv, "frameElement") else jsNull();
        if (deIsObj(fe)) {
            const gt = JS_GetGlobalObject(ctx);
            const fire_fn = JS_GetPropertyStr(ctx, gt, "__capsurf_fire_iframe_load");
            if (JS_IsFunction(ctx, fire_fn)) {
                let fargs: [1]JSValue = [fe];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, fire_fn, jsUndefined(), 1, &fargs)));
            }
            JS_FreeValue(ctx, fire_fn);

            let fid = JS_GetPropertyStr(ctx, dv, "__capsurf_frame_id");
            if (!jsToBool(ctx, fid)) {
                JS_FreeValue(ctx, fid);
                fid = JS_GetPropertyStr(ctx, fe, "_capsurf_frame_id");
            }
            if (jsToBool(ctx, fid)) {
                let arr = JS_GetPropertyStr(ctx, gt, "__capsurf_reopen_child_frames");
                if (!JS_IsArray(arr)) {
                    JS_FreeValue(ctx, arr);
                    arr = JS_NewArray(ctx);
                    * = JS_SetPropertyStr(ctx, gt, "__capsurf_reopen_child_frames", JS_DupValue(ctx, arr));
                }
                const arena = std.heap.c_allocator;
                const fid_s = deToOwnedSlice(ctx, arena, fid) catch "";
                const fid_js = jsNewString(ctx, fid_s);
                if (fid_s.len > 0) unsafe { arena.free(fid_s); }
                deArrayPush(ctx, arr, fid_js);
                JS_FreeValue(ctx, fid_js);
                JS_FreeValue(ctx, arr);
            }
            JS_FreeValue(ctx, fid);
            JS_FreeValue(ctx, gt);
        }
        JS_FreeValue(ctx, fe);
        JS_FreeValue(ctx, dv);
    }
    return JS_Call(ctx, doc_close, this_val, argc, argv);
}

// ============================================================================
// Section 7: createAttribute, createAttributeNS, createTreeWalker, createNodeIterator,
//            getSelection, getAnimations, hasFocus
// ============================================================================

fn deIsInvalidAttrName(name: []const u8): bool {
    if (name.len == 0) return true;
    let i: usize = 0;
    while (i < name.len) : (i += 1) {
        const ch = name[i];
        if (ch == '\t' || ch == '\n' || ch == '\x0c' || ch == '\r' || ch == ' ' || ch == 0 || ch == '=' || ch == '/' || ch == '>') {
            return true;
        }
    }
    return false;
}

@c fn qjs_de_doc_create_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createAttribute' on 'Document': 1 argument required, but only 0 present.");
    const global = unsafe { func_data[0] };
    const arena = std.heap.c_allocator;
    const name = deToOwnedSlice(ctx, arena, deGetArg(argc, argv, 0)) catch return jsException();
    defer unsafe { arena.free(name); }

    if (deIsInvalidAttrName(name)) {
        const msg = std.fmt.allocPrint(arena, "Failed to execute 'createAttribute' on 'Document': The string provided ('{s}') is not a valid attribute name.", .{name}) catch return jsException();
        defer unsafe { arena.free(msg); }
        * = deThrowDomEx(ctx, msg, "InvalidCharacterError");
        const exc = JS_GetException(ctx);
        if (deIsObj(exc)) {
            deDefineValuePropSafe(ctx, global, exc, "code", jsInt(5), false, true, false);
        }
        return JS_Throw(ctx, exc);
    }

    let is_html_doc = true;
    if (deIsObj(this_val)) {
        const ct = JS_GetPropertyStr(ctx, this_val, "contentType");
        if (jsToBool(ctx, ct)) {
            const cts = deToOwnedSlice(ctx, arena, ct) catch return jsException();
            const lower = deAsciiLowerAlloc(arena, cts) catch return jsException();
            is_html_doc = std.mem.eql(u8, lower, "text/html");
            unsafe { arena.free(lower); }
            unsafe { arena.free(cts); }
        }
        JS_FreeValue(ctx, ct);
    }

    const final_name = if (is_html_doc) (deAsciiLowerAlloc(arena, name) catch return jsException()) else name;
    defer if (is_html_doc) unsafe { arena.free(final_name); }

    const factory = JS_GetPropertyStr(ctx, global, "__capsurf_createAttr");
    defer JS_FreeValue(ctx, factory);
    if (!JS_IsFunction(ctx, factory)) return jsUndefined();
    const fn_js = jsNewString(ctx, final_name);
    const empty_s = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, fn_js);
    defer JS_FreeValue(ctx, empty_s);
    let args: [6]JSValue = [fn_js, empty_s, jsNull(), jsNull(), fn_js, jsNull()];
    const attr = JS_Call(ctx, factory, jsUndefined(), 6, &args);
    if (jsIsException(attr)) return attr;
    if (deIsObj(attr)) {
        * = JS_DefinePropertyValueStr(ctx, attr, "ownerDocument", JS_DupValue(ctx, this_val), DE_PROP_C_W);
        webidlBindReceiverRealmProto(ctx, attr, this_val, "Attr");
    }
    return attr;
}

@c fn qjs_de_doc_create_attribute_ns(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'createAttributeNS' on 'Document': 2 arguments required.");
    const global = unsafe { func_data[0] };
    const ns_arg = deGetArg(argc, argv, 0);
    const qn_arg = deGetArg(argc, argv, 1);

    const arena = std.heap.c_allocator;
    const qn = deToOwnedSlice(ctx, arena, qn_arg) catch return jsException();
    defer unsafe { arena.free(qn); }

    let ns_js = jsNull();
    let ns_slice: []u8 = de_empty_u8[0..0];
    let has_ns = false;
    if (jsToBool(ctx, ns_arg)) {
        ns_slice = deToOwnedSlice(ctx, arena, ns_arg) catch return jsException();
        has_ns = true;
        ns_js = jsNewString(ctx, ns_slice);
    }
    defer if (has_ns) unsafe { arena.free(ns_slice); }
    defer JS_FreeValue(ctx, ns_js);

    const colon_opt = deIndexOfByte(qn, ':');
    const has_prefix = colon_opt != null;
    const prefix_slice: []const u8 = if (colon_opt != null) qn[0..colon_opt.?] else "";
    const local_slice: []const u8 = if (colon_opt != null) qn[colon_opt.? + 1 .. qn.len] else qn;

    if (has_prefix) {
        if (!deIsValidNamespacePrefix(prefix_slice) || deIsInvalidAttrName(local_slice) || deIndexOfByte(local_slice, ':') != null) {
            const msg = std.fmt.allocPrint(arena, "Failed to execute 'createAttributeNS' on 'Document': '{s}' is not a valid qualified name.", .{qn}) catch return jsException();
            defer unsafe { arena.free(msg); }
            * = deThrowDomEx(ctx, msg, "InvalidCharacterError");
            const exc = JS_GetException(ctx);
            if (deIsObj(exc)) deDefineValuePropSafe(ctx, global, exc, "code", jsInt(5), false, true, false);
            return JS_Throw(ctx, exc);
        }
    } else {
        if (deIsInvalidAttrName(qn)) {
            const msg = std.fmt.allocPrint(arena, "Failed to execute 'createAttributeNS' on 'Document': '{s}' is not a valid attribute name.", .{qn}) catch return jsException();
            defer unsafe { arena.free(msg); }
            * = deThrowDomEx(ctx, msg, "InvalidCharacterError");
            const exc = JS_GetException(ctx);
            if (deIsObj(exc)) deDefineValuePropSafe(ctx, global, exc, "code", jsInt(5), false, true, false);
            return JS_Throw(ctx, exc);
        }
    }

    const XML_NS: []const u8 = "http://www.w3.org/XML/1998/namespace";
    const XMLNS_NS: []const u8 = "http://www.w3.org/2000/xmlns/";
    const is_xml_ns = has_ns && std.mem.eql(u8, ns_slice, XML_NS);
    const is_xmlns_ns = has_ns && std.mem.eql(u8, ns_slice, XMLNS_NS);
    if (has_prefix && !has_ns) {
        * = deThrowDomEx(ctx, "Failed to execute 'createAttributeNS' on 'Document': A prefix cannot be used when namespace is null.", "NamespaceError");
        const exc = JS_GetException(ctx);
        if (deIsObj(exc)) deDefineValuePropSafe(ctx, global, exc, "code", jsInt(14), false, true, false);
        return JS_Throw(ctx, exc);
    }
    if (has_prefix && std.mem.eql(u8, prefix_slice, "xml") && !is_xml_ns) {
        * = deThrowDomEx(ctx, "Failed to execute 'createAttributeNS' on 'Document': The 'xml' prefix requires the XML namespace.", "NamespaceError");
        const exc = JS_GetException(ctx);
        if (deIsObj(exc)) deDefineValuePropSafe(ctx, global, exc, "code", jsInt(14), false, true, false);
        return JS_Throw(ctx, exc);
    }
    if ((std.mem.eql(u8, qn, "xmlns") || (has_prefix && std.mem.eql(u8, prefix_slice, "xmlns"))) && !is_xmlns_ns) {
        * = deThrowDomEx(ctx, "Failed to execute 'createAttributeNS' on 'Document': The 'xmlns' prefix/name requires the XMLNS namespace.", "NamespaceError");
        const exc = JS_GetException(ctx);
        if (deIsObj(exc)) deDefineValuePropSafe(ctx, global, exc, "code", jsInt(14), false, true, false);
        return JS_Throw(ctx, exc);
    }
    if (is_xmlns_ns && !std.mem.eql(u8, qn, "xmlns") && !(has_prefix && std.mem.eql(u8, prefix_slice, "xmlns"))) {
        * = deThrowDomEx(ctx, "Failed to execute 'createAttributeNS' on 'Document': The XMLNS namespace requires 'xmlns'.", "NamespaceError");
        const exc = JS_GetException(ctx);
        if (deIsObj(exc)) deDefineValuePropSafe(ctx, global, exc, "code", jsInt(14), false, true, false);
        return JS_Throw(ctx, exc);
    }

    const prefix_js = if (has_prefix) jsNewString(ctx, prefix_slice) else jsNull();
    const local_js = jsNewString(ctx, local_slice);
    const qn_js = jsNewString(ctx, qn);
    const empty_s = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, prefix_js);
    defer JS_FreeValue(ctx, local_js);
    defer JS_FreeValue(ctx, qn_js);
    defer JS_FreeValue(ctx, empty_s);

    const factory = JS_GetPropertyStr(ctx, global, "__capsurf_createAttr");
    defer JS_FreeValue(ctx, factory);
    if (!JS_IsFunction(ctx, factory)) return jsUndefined();
    let args: [6]JSValue = [qn_js, empty_s, jsNull(), ns_js, local_js, prefix_js];
    const attr = JS_Call(ctx, factory, jsUndefined(), 6, &args);
    if (jsIsException(attr)) return attr;
    if (deIsObj(attr)) {
        * = JS_DefinePropertyValueStr(ctx, attr, "ownerDocument", JS_DupValue(ctx, this_val), DE_PROP_C_W);
        webidlBindReceiverRealmProto(ctx, attr, this_val, "Attr");
    }
    return attr;
}

@c fn qjs_de_doc_create_tree_walker(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createTreeWalker' on 'Document': 1 argument required, but only 0 present.");
    const global = unsafe { func_data[0] };
    const ctor = deGetGlobalOrFallback(ctx, global, "TreeWalker");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [3]JSValue = [deGetArg(argc, argv, 0), deGetArg(argc, argv, 1), deGetArg(argc, argv, 2)];
    const tw = JS_CallConstructor(ctx, ctor, 3, &args);
    if (!jsIsException(tw)) webidlBindReceiverRealmProto(ctx, tw, this_val, "TreeWalker");
    return tw;
}

@c fn qjs_de_doc_create_node_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'createNodeIterator' on 'Document': 1 argument required, but only 0 present.");
    const global = unsafe { func_data[0] };
    const ctor = deGetGlobalOrFallback(ctx, global, "NodeIterator");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [3]JSValue = [deGetArg(argc, argv, 0), deGetArg(argc, argv, 1), deGetArg(argc, argv, 2)];
    const ni = JS_CallConstructor(ctx, ctor, 3, &args);
    if (!jsIsException(ni)) webidlBindReceiverRealmProto(ctx, ni, this_val, "NodeIterator");
    return ni;
}

@c fn qjs_de_doc_get_selection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global = unsafe { func_data[0] };
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");

    const dv = JS_GetPropertyStr(ctx, this_val, "defaultView");
    if (jsIsException(dv)) return dv;
    const has_dv = !jsIsNull(dv) && !jsIsUndefined(dv);
    JS_FreeValue(ctx, dv);
    if (!has_dv) return jsNull();

    let sel = JS_GetPropertyStr(ctx, this_val, "_selection");
    if (jsToBool(ctx, sel)) return sel;
    JS_FreeValue(ctx, sel);
    const get_sel_fn = deGetGlobalOrFallback(ctx, global, "__capsurf_getSelection");
    defer JS_FreeValue(ctx, get_sel_fn);
    if (!JS_IsFunction(ctx, get_sel_fn)) return jsNull();
    let args: [1]JSValue = [this_val];
    sel = JS_Call(ctx, get_sel_fn, global, 1, &args);
    if (jsIsException(sel)) return sel;
    * = JS_SetPropertyStr(ctx, this_val, "_selection", JS_DupValue(ctx, sel));
    return sel;
}

@c fn qjs_de_doc_get_animations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const anim_for = JS_GetPropertyStr(ctx, gt, "__capsurf_animationsFor");
    defer JS_FreeValue(ctx, anim_for);
    if (!JS_IsFunction(ctx, anim_for)) return JS_NewArray(ctx);
    let args: [1]JSValue = [this_val];
    return JS_Call(ctx, anim_for, jsUndefined(), 1, &args);
}

@c fn qjs_de_doc_has_focus(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const focused_win = deClearException(ctx, JS_GetPropertyStr(ctx, global, "__capsurf_focused_window"));
    defer JS_FreeValue(ctx, focused_win);
    if (!deIsObj(focused_win)) return jsBool(true);
    const my_win = deClearException(ctx, JS_GetPropertyStr(ctx, this_val, "defaultView"));
    defer JS_FreeValue(ctx, my_win);
    if (!deIsObj(my_win)) return jsBool(false);
    let cur = JS_DupValue(ctx, focused_win);
    let depth: i32 = 0;
    while (depth < 16) : (depth += 1) {
        if (deSameObj(cur, my_win)) {
            JS_FreeValue(ctx, cur);
            return jsBool(true);
        }
        let next = deClearException(ctx, JS_GetPropertyStr(ctx, cur, "parent"));
        if (!deIsObj(next) || deSameObj(next, cur)) {
            JS_FreeValue(ctx, next);
            next = jsUndefined();
            const fe = deClearException(ctx, JS_GetPropertyStr(ctx, cur, "frameElement"));
            if (deIsObj(fe)) {
                const od = deClearException(ctx, JS_GetPropertyStr(ctx, fe, "ownerDocument"));
                if (deIsObj(od)) {
                    next = deClearException(ctx, JS_GetPropertyStr(ctx, od, "defaultView"));
                }
                JS_FreeValue(ctx, od);
            }
            JS_FreeValue(ctx, fe);
        }
        if (!deIsObj(next) || deSameObj(next, cur)) {
            JS_FreeValue(ctx, next);
            JS_FreeValue(ctx, cur);
            return jsBool(false);
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsBool(false);
}

@c fn qjs_de_doc_custom_element_registry_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const has_cer = JS_GetPropertyStr(ctx, this_val, "_hasCustomElementRegistry");
    if (jsIsException(has_cer)) return has_cer;
    const has_explicit = jsToBool(ctx, has_cer);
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
    const dv = JS_GetPropertyStr(ctx, this_val, "defaultView");
    if (jsIsException(dv)) return dv;
    if (jsIsNull(dv) || jsIsUndefined(dv)) {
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

// ============================================================================
// Section 8: append, prepend, replaceChildren
// ============================================================================

fn deConvertNodesArg(ctx: *JSContext, global: JSValue, doc: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const arr = JS_NewArray(ctx);
    const gdoc = JS_GetPropertyStr(ctx, global, "document");
    const ctn = if (deIsObj(gdoc)) JS_GetPropertyStr(ctx, gdoc, "createTextNode") else jsUndefined();
    const text_ctor = deGetGlobalOrFallback(ctx, global, "Text");
    defer JS_FreeValue(ctx, gdoc);
    defer JS_FreeValue(ctx, ctn);
    defer JS_FreeValue(ctx, text_ctor);

    let i: i32 = 0;
    while (i < argc) : (i += 1) {
        const n = unsafe { argv[i] };
        let node = jsUndefined();
        if (deIsObj(n)) {
            const nt = JS_GetPropertyStr(ctx, n, "nodeType");
            const is_num = deIsNum(nt);
            JS_FreeValue(ctx, nt);
            if (is_num) {
                node = JS_DupValue(ctx, n);
            }
        }
        if (jsIsUndefined(node)) {
            const arena = std.heap.c_allocator;
            const s = deToOwnedSlice(ctx, arena, n) catch "";
            const s_js = jsNewString(ctx, s);
            if (s.len > 0) unsafe { arena.free(s); }
            let targs: [1]JSValue = [s_js];
            if (JS_IsFunction(ctx, ctn)) {
                node = deClearException(ctx, JS_Call(ctx, ctn, gdoc, 1, &targs));
            } else if (JS_IsFunction(ctx, text_ctor)) {
                node = deClearException(ctx, JS_CallConstructor(ctx, text_ctor, 1, &targs));
            }
            JS_FreeValue(ctx, s_js);
        }
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, i), node);
    }
    * = doc;
    return arr;
}

fn deDocChildrenEnsure(ctx: *JSContext, doc: JSValue): JSValue {
    const kids = JS_GetPropertyStr(ctx, doc, "_children");
    if (JS_IsArray(kids)) return kids;
    JS_FreeValue(ctx, kids);
    const arr = JS_NewArray(ctx);
    * = JS_DefinePropertyValueStr(ctx, doc, "_children", JS_DupValue(ctx, arr), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
    return arr;
}

fn deDocChildrenIndexOf(ctx: *JSContext, kids: JSValue, target: JSValue): i32 {
    const len = deGetArrayLen(ctx, kids);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
        const same = deSameObj(item, target);
        JS_FreeValue(ctx, item);
        if (same) return i;
    }
    return -1;
}

fn deDocChildrenRemove(ctx: *JSContext, kids: JSValue, target: JSValue) {
    const idx = deDocChildrenIndexOf(ctx, kids, target);
    if (idx < 0) return;
    const len = deGetArrayLen(ctx, kids);
    let i: i32 = idx;
    while (i + 1 < len) : (i += 1) {
        const next = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i + 1)));
        * = JS_SetPropertyUint32(ctx, kids, @as(u32, @intCast(i)), next);
    }
    * = JS_SetPropertyStr(ctx, kids, "length", jsInt(len - 1));
}

fn deDocChildrenInsertBefore(ctx: *JSContext, kids: JSValue, new_node: JSValue, ref_node: JSValue) {
    deDocChildrenRemove(ctx, kids, new_node);
    const len = deGetArrayLen(ctx, kids);
    let ins_idx: i32 = len;
    if (deIsObj(ref_node)) {
        const r_idx = deDocChildrenIndexOf(ctx, kids, ref_node);
        if (r_idx >= 0) ins_idx = r_idx;
    }
    let i: i32 = len;
    while (i > ins_idx) : (i -= 1) {
        const prev = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i - 1)));
        * = JS_SetPropertyUint32(ctx, kids, @as(u32, @intCast(i)), prev);
    }
    * = JS_SetPropertyUint32(ctx, kids, @as(u32, @intCast(ins_idx)), JS_DupValue(ctx, new_node));
}

fn deDocRemoveFromParentCache(ctx: *JSContext, old_parent: JSValue, child: JSValue) {
    if (!deIsObj(old_parent) || !deIsObj(child)) return;
    const old_kids = JS_GetPropertyStr(ctx, old_parent, "_children");
    if (JS_IsArray(old_kids)) {
        deDocChildrenRemove(ctx, old_kids, child);
    }
    JS_FreeValue(ctx, old_kids);

    const global = JS_GetGlobalObject(ctx);
    const ncm = JS_GetPropertyStr(ctx, global, "__capsurf_nodeChildrenMap");
    if (deIsObj(ncm)) {
        const wm_get = JS_GetPropertyStr(ctx, ncm, "get");
        if (JS_IsFunction(ctx, wm_get)) {
            let gargs: [1]JSValue = [old_parent];
            const wm_kids = deClearException(ctx, JS_Call(ctx, wm_get, ncm, 1, &gargs));
            if (JS_IsArray(wm_kids)) {
                deDocChildrenRemove(ctx, wm_kids, child);
            }
            JS_FreeValue(ctx, wm_kids);
        }
        JS_FreeValue(ctx, wm_get);
    }
    JS_FreeValue(ctx, ncm);
    JS_FreeValue(ctx, global);
}

fn deDocSyncChildMeta(ctx: *JSContext, doc: JSValue, child: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    deSetParentNode(ctx, global, child, doc);
    deSetSubtreeOwner(ctx, global, child, doc);
}

@c fn qjs_de_doc_append_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'appendChild' on 'Node': 1 argument required, but only 0 present.");
    }
    const orig = unsafe { func_data[0] };
    const old_parent = if (deIsObj(this_val) && argc >= 1 && deIsObj(unsafe { argv[0] })) JS_GetPropertyStr(ctx, unsafe { argv[0] }, "parentNode") else jsUndefined();
    defer JS_FreeValue(ctx, old_parent);
    let res = jsUndefined();
    if (JS_IsFunction(ctx, orig)) {
        res = JS_Call(ctx, orig, this_val, argc, argv);
        if (jsIsException(res)) return res;
    }
    if (deIsObj(this_val) && argc >= 1) {
        const child = unsafe { argv[0] };
        if (deIsObj(child)) {
            const kids = deDocChildrenEnsure(ctx, this_val);
            if (deGetNodeType(ctx, child) == 11) {
                const fkids = JS_GetPropertyStr(ctx, child, "childNodes");
                if (deIsObj(fkids)) {
                    const flen = deGetArrayLen(ctx, fkids);
                    let fi: i32 = 0;
                    while (fi < flen) : (fi += 1) {
                        const fk = JS_GetPropertyUint32(ctx, fkids, @as(u32, @intCast(fi)));
                        if (deIsObj(fk)) {
                            deDocRemoveFromParentCache(ctx, child, fk);
                            if (deDocChildrenIndexOf(ctx, kids, fk) < 0) {
                                deArrayPush(ctx, kids, fk);
                                deDocSyncChildMeta(ctx, this_val, fk);
                            }
                        }
                        JS_FreeValue(ctx, fk);
                    }
                }
                JS_FreeValue(ctx, fkids);
            } else {
                if (deIsObj(old_parent) && !deSameObj(old_parent, this_val)) {
                    deDocRemoveFromParentCache(ctx, old_parent, child);
                }
                if (deDocChildrenIndexOf(ctx, kids, child) < 0) {
                    deArrayPush(ctx, kids, child);
                }
                deDocSyncChildMeta(ctx, this_val, child);
            }
            JS_FreeValue(ctx, kids);
            if (jsIsUndefined(res)) {
                return JS_DupValue(ctx, child);
            }
        }
    }
    return res;
}

@c fn qjs_de_doc_remove_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeChild' on 'Node': 1 argument required, but only 0 present.");
    }
    const orig = unsafe { func_data[0] };
    let res = jsUndefined();
    if (JS_IsFunction(ctx, orig)) {
        res = JS_Call(ctx, orig, this_val, argc, argv);
        if (jsIsException(res)) return res;
    }
    if (deIsObj(this_val) && argc >= 1) {
        const child = unsafe { argv[0] };
        if (deIsObj(child)) {
            const kids = JS_GetPropertyStr(ctx, this_val, "_children");
            if (JS_IsArray(kids)) {
                deDocChildrenRemove(ctx, kids, child);
            }
            JS_FreeValue(ctx, kids);
            const pn = JS_GetPropertyStr(ctx, child, "parentNode");
            const same_p = deSameObj(pn, this_val);
            JS_FreeValue(ctx, pn);
            if (same_p) {
                const global = JS_GetGlobalObject(ctx);
                deSetParentNode(ctx, global, child, jsNull());
                JS_FreeValue(ctx, global);
            }
            const dt = JS_GetPropertyStr(ctx, this_val, "_doctype");
            if (deSameObj(dt, child)) {
                * = JS_SetPropertyStr(ctx, this_val, "_doctype", jsNull());
            }
            JS_FreeValue(ctx, dt);
            if (jsIsUndefined(res) || res.tag == 1) {
                JS_FreeValue(ctx, res);
                return JS_DupValue(ctx, child);
            }
        }
    }
    return res;
}

@c fn qjs_de_doc_insert_before(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        if (argc <= 0) {
            return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': 2 arguments required, but only 0 present.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'insertBefore' on 'Node': 2 arguments required, but only 1 present.");
    }
    const orig = unsafe { func_data[0] };
    const old_parent = if (deIsObj(this_val) && argc >= 1 && deIsObj(unsafe { argv[0] })) JS_GetPropertyStr(ctx, unsafe { argv[0] }, "parentNode") else jsUndefined();
    defer JS_FreeValue(ctx, old_parent);
    let res = jsUndefined();
    if (JS_IsFunction(ctx, orig)) {
        res = JS_Call(ctx, orig, this_val, argc, argv);
        if (jsIsException(res)) return res;
    }
    if (deIsObj(this_val) && argc >= 1) {
        const child = unsafe { argv[0] };
        const ref_child = if (argc >= 2) unsafe { argv[1] } else jsNull();
        if (deIsObj(child)) {
            if (deIsObj(old_parent) && !deSameObj(old_parent, this_val)) {
                deDocRemoveFromParentCache(ctx, old_parent, child);
            }
            const kids = deDocChildrenEnsure(ctx, this_val);
            deDocChildrenInsertBefore(ctx, kids, child, ref_child);
            deDocSyncChildMeta(ctx, this_val, child);
            JS_FreeValue(ctx, kids);
            if (jsIsUndefined(res)) {
                return JS_DupValue(ctx, child);
            }
        }
    }
    return res;
}

fn deIsNamedWinTag(tag: []const u8): bool {
    return deAsciiEqlIgnoreCase(tag, "embed") ||
        deAsciiEqlIgnoreCase(tag, "form") ||
        deAsciiEqlIgnoreCase(tag, "iframe") ||
        deAsciiEqlIgnoreCase(tag, "img") ||
        deAsciiEqlIgnoreCase(tag, "object");
}

fn deGetElAttrStrVal(ctx: *JSContext, el: JSValue, attr_name: []const u8): JSValue {
    const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, ga);
    if (JS_IsFunction(ctx, ga)) {
        const key = jsNewString(ctx, attr_name);
        let args: [1]JSValue = [key];
        const res = deClearException(ctx, JS_Call(ctx, ga, el, 1, &args));
        JS_FreeValue(ctx, key);
        if (deIsStr(res)) return res;
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

fn deApplyWinNamedProp(ctx: *JSContext, win: JSValue, el: JSValue, key_val: JSValue, is_remove: bool) {
    if (!deIsStr(key_val)) return;
    let klen: usize = 0;
    const kptr = JS_ToCStringLen2(ctx, &klen, key_val, 0);
    if (kptr == null) return;
    JS_FreeCString(ctx, kptr);
    if (klen == 0) return;
    const atom = JS_ValueToAtom(ctx, key_val);
    defer JS_FreeAtom(ctx, atom);
    if (is_remove) {
        let desc: JSPropertyDescriptor = undefined;
        if (JS_GetOwnProperty(ctx, &desc, win, atom) > 0) {
            const is_getter = (desc.flags & @as(i32, 1 << 4)) != 0;
            const is_cfg = (desc.flags & JS_PROP_CONFIGURABLE) != 0;
            if (!is_getter && is_cfg && deSameObj(desc.value, el)) {
                * = JS_DeleteProperty(ctx, win, atom, 0);
            }
            JS_FreeValue(ctx, desc.value);
            JS_FreeValue(ctx, desc.getter);
            JS_FreeValue(ctx, desc.setter);
        }
    } else {
        if (JS_HasProperty(ctx, win, atom) == 0) {
            * = JS_DefinePropertyValue(ctx, win, atom, JS_DupValue(ctx, el), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE | JS_PROP_WRITABLE);
        }
    }
}

fn deSyncWinNamedPropsSubtree(ctx: *JSContext, win: JSValue, node: JSValue, is_remove: bool, depth: i32) {
    if (depth > 64 || !deIsObj(node)) return;
    if (deGetNodeType(ctx, node) == 1) {
        const id_val = deGetElAttrStrVal(ctx, node, "id");
        deApplyWinNamedProp(ctx, win, node, id_val, is_remove);
        JS_FreeValue(ctx, id_val);

        let tv = JS_GetPropertyStr(ctx, node, "localName");
        if (!deIsStr(tv)) {
            JS_FreeValue(ctx, tv);
            tv = JS_GetPropertyStr(ctx, node, "tagName");
        }
        if (deIsStr(tv)) {
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tv, 0);
            if (tptr != null) {
                const tslice = unsafe { tptr.?[0..tlen] };
                if (deIsNamedWinTag(tslice)) {
                    const name_val = deGetElAttrStrVal(ctx, node, "name");
                    deApplyWinNamedProp(ctx, win, node, name_val, is_remove);
                    JS_FreeValue(ctx, name_val);
                }
                JS_FreeCString(ctx, tptr);
            }
        }
        JS_FreeValue(ctx, tv);
    }
    let kids = JS_GetPropertyStr(ctx, node, "childNodes");
    if (!deIsObj(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "_children");
    }
    if (deIsObj(kids)) {
        const klen = deGetArrayLen(ctx, kids);
        let i: i32 = 0;
        while (i < klen) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
            deSyncWinNamedPropsSubtree(ctx, win, ch, is_remove, depth + 1);
            JS_FreeValue(ctx, ch);
        }
    }
    JS_FreeValue(ctx, kids);
}

fn deSyncWinNamedPropsForReplace(ctx: *JSContext, doc: JSValue, old_child: JSValue, new_child: JSValue) {
    const win = JS_GetPropertyStr(ctx, doc, "defaultView");
    defer JS_FreeValue(ctx, win);
    if (!deIsObj(win)) return;
    deSyncWinNamedPropsSubtree(ctx, win, old_child, true, 0);
    deSyncWinNamedPropsSubtree(ctx, win, new_child, false, 0);
}

fn deDocChildrenReplace(ctx: *JSContext, kids: JSValue, new_child: JSValue, old_child: JSValue) {
    if (deGetNodeType(ctx, old_child) == 1 && deGetNodeType(ctx, new_child) == 1 && deDocChildrenIndexOf(ctx, kids, old_child) < 0) {
        deDocChildrenRemove(ctx, kids, new_child);
        const len = deGetArrayLen(ctx, kids);
        let i: i32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, kids, @as(u32, @intCast(i)));
            const is_el = deGetNodeType(ctx, item) == 1;
            JS_FreeValue(ctx, item);
            if (is_el) {
                * = JS_SetPropertyUint32(ctx, kids, @as(u32, @intCast(i)), JS_DupValue(ctx, new_child));
                return;
            }
        }
        * = JS_SetPropertyUint32(ctx, kids, @as(u32, @intCast(len)), JS_DupValue(ctx, new_child));
        return;
    }
    deDocChildrenInsertBefore(ctx, kids, new_child, old_child);
    deDocChildrenRemove(ctx, kids, old_child);
}

fn deDocReplaceInChildrenMap(ctx: *JSContext, doc: JSValue, new_child: JSValue, old_child: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ncm = JS_GetPropertyStr(ctx, global, "__capsurf_nodeChildrenMap");
    defer JS_FreeValue(ctx, ncm);
    if (!deIsObj(ncm)) return;
    const wm_get = JS_GetPropertyStr(ctx, ncm, "get");
    defer JS_FreeValue(ctx, wm_get);
    if (!JS_IsFunction(ctx, wm_get)) return;
    let gargs: [1]JSValue = [doc];
    const wm_kids = deClearException(ctx, JS_Call(ctx, wm_get, ncm, 1, &gargs));
    defer JS_FreeValue(ctx, wm_kids);
    if (JS_IsArray(wm_kids)) {
        deDocChildrenReplace(ctx, wm_kids, new_child, old_child);
    }
}

@c fn qjs_de_doc_replace_child(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        if (argc <= 0) {
            return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': 2 arguments required, but only 0 present.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'replaceChild' on 'Node': 2 arguments required, but only 1 present.");
    }
    const orig = unsafe { func_data[0] };
    const old_parent = if (deIsObj(this_val) && argc >= 2 && deIsObj(unsafe { argv[0] })) JS_GetPropertyStr(ctx, unsafe { argv[0] }, "parentNode") else jsUndefined();
    defer JS_FreeValue(ctx, old_parent);
    let res = jsUndefined();
    if (JS_IsFunction(ctx, orig)) {
        res = JS_Call(ctx, orig, this_val, argc, argv);
        if (jsIsException(res)) return res;
    }
    if (deIsObj(this_val) && argc >= 2) {
        const new_child = unsafe { argv[0] };
        const old_child = unsafe { argv[1] };
        if (deIsObj(new_child) && deIsObj(old_child)) {
            if (deIsObj(old_parent) && !deSameObj(old_parent, this_val)) {
                deDocRemoveFromParentCache(ctx, old_parent, new_child);
            }
            const kids = deDocChildrenEnsure(ctx, this_val);
            deDocChildrenReplace(ctx, kids, new_child, old_child);
            JS_FreeValue(ctx, kids);
            deDocReplaceInChildrenMap(ctx, this_val, new_child, old_child);
            deDocSyncChildMeta(ctx, this_val, new_child);
            * = JS_SetPropertyStr(ctx, this_val, "_capsurfIdDirty", jsBool(true));
            const de_atom = JS_NewAtom(ctx, "documentElement");
            const is_el_replace = deGetNodeType(ctx, old_child) == 1 && deGetNodeType(ctx, new_child) == 1;
            let de_desc: JSPropertyDescriptor = undefined;
            const has_own_de = JS_GetOwnProperty(ctx, &de_desc, this_val, de_atom);
            if (has_own_de > 0) {
                const is_getter = (de_desc.flags & @as(i32, 1 << 4)) != 0;
                if ((!is_getter && deSameObj(de_desc.value, old_child)) || (is_getter && is_el_replace)) {
                    * = JS_DefinePropertyValue(ctx, this_val, de_atom, JS_DupValue(ctx, new_child), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE | JS_PROP_WRITABLE);
                }
                JS_FreeValue(ctx, de_desc.value);
                JS_FreeValue(ctx, de_desc.getter);
                JS_FreeValue(ctx, de_desc.setter);
            } else if (is_el_replace) {
                const cur_de = JS_GetProperty(ctx, this_val, de_atom);
                const same_de = deSameObj(cur_de, old_child);
                JS_FreeValue(ctx, cur_de);
                if (same_de) {
                    * = JS_DefinePropertyValue(ctx, this_val, de_atom, JS_DupValue(ctx, new_child), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE | JS_PROP_WRITABLE);
                }
            }
            JS_FreeAtom(ctx, de_atom);
            const pn = JS_GetPropertyStr(ctx, old_child, "parentNode");
            const same_p = deSameObj(pn, this_val);
            JS_FreeValue(ctx, pn);
            if (same_p) {
                const global = JS_GetGlobalObject(ctx);
                deSetParentNode(ctx, global, old_child, jsNull());
                JS_FreeValue(ctx, global);
            }
            deSyncWinNamedPropsForReplace(ctx, this_val, old_child, new_child);
            if (jsIsUndefined(res)) {
                return JS_DupValue(ctx, old_child);
            }
        }
    }
    return res;
}

@c fn qjs_de_doc_append(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    * = func_data;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return parentAppendOnNode(ctx, this_val, argc, argv);
}

@c fn qjs_de_doc_prepend(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    * = func_data;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return parentPrependOnNode(ctx, this_val, argc, argv);
}

@c fn qjs_de_doc_child_nodes_eval(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const doc_obj = unsafe { func_data[0] };
    const orig_get = unsafe { func_data[1] };
    if (!JS_IsFunction(ctx, orig_get)) {
        const kids = JS_GetPropertyStr(ctx, doc_obj, "_children");
        if (JS_IsArray(kids)) return kids;
        JS_FreeValue(ctx, kids);
        const out = JS_NewArray(ctx);
        if (!deIsJsDocument(ctx, doc_obj)) {
            const dt = JS_GetPropertyStr(ctx, doc_obj, "doctype");
            if (deIsObj(dt)) deArrayPush(ctx, out, dt);
            JS_FreeValue(ctx, dt);
            const de = JS_GetPropertyStr(ctx, doc_obj, "documentElement");
            if (deIsObj(de)) deArrayPush(ctx, out, de);
            JS_FreeValue(ctx, de);
        }
        return out;
    }
    let dummy: [1]JSValue = [jsUndefined()];
    const raw = JS_Call(ctx, orig_get, doc_obj, 0, unsafe { @ptrCast(&dummy[0]) });
    if (jsIsException(raw)) return raw;
    defer JS_FreeValue(ctx, raw);

    const arr = JS_NewArray(ctx);
    const len_v = JS_GetPropertyStr(ctx, raw, "length");
    let len_i: i32 = 0;
    * = JS_ToInt32(ctx, &len_i, len_v);
    JS_FreeValue(ctx, len_v);
    if (len_i > 0) {
        let i: i32 = 0;
        while (i < len_i) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, raw, @as(u32, @intCast(i)));
            * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), item);
        }
    }
    return arr;
}

@c fn qjs_de_doc_child_nodes_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cached = JS_GetPropertyStr(ctx, this_val, "_childNodesCache");
    if (cached.tag == JS_TAG_OBJECT) return cached;
    JS_FreeValue(ctx, cached);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const make_nl = deGetGlobalOrFallback(ctx, global, "__capsurf_makeLiveNodeList");
    defer JS_FreeValue(ctx, make_nl);

    if (deIsJsDocument(ctx, this_val)) {
        let kids = JS_GetPropertyStr(ctx, this_val, "_children");
        if (!JS_IsArray(kids)) {
            JS_FreeValue(ctx, kids);
            kids = JS_NewArray(ctx);
            * = JS_DefinePropertyValueStr(ctx, this_val, "_children", JS_DupValue(ctx, kids), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
        }
        defer JS_FreeValue(ctx, kids);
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

    const orig_get = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, make_nl)) {
        let eval_data: [2]JSValue = [this_val, orig_get];
        const eval_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_de_doc_child_nodes_eval, "evalChildNodes", 0, 0, 2, @ptrCast(&eval_data[0])) };
        defer JS_FreeValue(ctx, eval_fn);
        let args: [1]JSValue = [eval_fn];
        const nl = unsafe { JS_Call(ctx, make_nl, global, 1, @ptrCast(&args[0])) };
        if (nl.tag == JS_TAG_OBJECT) {
            * = JS_DefinePropertyValueStr(ctx, this_val, "_childNodesCache", JS_DupValue(ctx, nl), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
        }
        return nl;
    }
    return JS_NewArray(ctx);
}

@c fn qjs_de_doc_replace_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    * = func_data;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return replaceChildrenOnParent(ctx, this_val, argc, argv);
}

// ============================================================================
// Section 9: docProto.all, children, firstElementChild, lastElementChild,
//            childElementCount & live collections
// ============================================================================

@c fn qjs_de_all_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'namedItem' on 'HTMLAllCollection': 1 argument required, but only 0 present.");
    const doc_ref = unsafe { func_data[0] };
    const qsa = JS_GetPropertyStr(ctx, doc_ref, "querySelectorAll");
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return jsNull();
    const star = jsNewString(ctx, "*");
    let qargs: [1]JSValue = [star];
    const list = JS_Call(ctx, qsa, doc_ref, 1, &qargs);
    JS_FreeValue(ctx, star);
    if (jsIsException(list)) return list;
    defer JS_FreeValue(ctx, list);

    const arena = std.heap.c_allocator;
    const k = deToOwnedSlice(ctx, arena, deGetArg(argc, argv, 0)) catch return jsException();
    defer unsafe { arena.free(k); }

    const id_s = jsNewString(ctx, "id");
    const name_s = jsNewString(ctx, "name");
    defer JS_FreeValue(ctx, id_s);
    defer JS_FreeValue(ctx, name_s);

    const len = deGetArrayLen(ctx, list);
    let i: i32 = 0;
    while (i < len) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, list, @as(u32, i));
        const ga = JS_GetPropertyStr(ctx, el, "getAttribute");
        if (JS_IsFunction(ctx, ga)) {
            let a1: [1]JSValue = [id_s];
            const v1 = deClearException(ctx, JS_Call(ctx, ga, el, 1, &a1));
            let m = false;
            if (deIsStr(v1)) {
                const s1 = deToOwnedSlice(ctx, arena, v1) catch "";
                if (std.mem.eql(u8, s1, k)) m = true;
                unsafe { arena.free(s1); }
            }
            JS_FreeValue(ctx, v1);
            if (!m) {
                const name_exposed = deMatchElemTag(ctx, el, "a") ||
                    deMatchElemTag(ctx, el, "button") ||
                    deMatchElemTag(ctx, el, "embed") ||
                    deMatchElemTag(ctx, el, "form") ||
                    deMatchElemTag(ctx, el, "frame") ||
                    deMatchElemTag(ctx, el, "frameset") ||
                    deMatchElemTag(ctx, el, "iframe") ||
                    deMatchElemTag(ctx, el, "img") ||
                    deMatchElemTag(ctx, el, "input") ||
                    deMatchElemTag(ctx, el, "map") ||
                    deMatchElemTag(ctx, el, "meta") ||
                    deMatchElemTag(ctx, el, "object") ||
                    deMatchElemTag(ctx, el, "select") ||
                    deMatchElemTag(ctx, el, "textarea");
                if (name_exposed) {
                    let a2: [1]JSValue = [name_s];
                    const v2 = deClearException(ctx, JS_Call(ctx, ga, el, 1, &a2));
                    if (deIsStr(v2)) {
                        const s2 = deToOwnedSlice(ctx, arena, v2) catch "";
                        if (std.mem.eql(u8, s2, k)) m = true;
                        unsafe { arena.free(s2); }
                    }
                    JS_FreeValue(ctx, v2);
                }
            }
            if (m) {
                JS_FreeValue(ctx, ga);
                return el;
            }
        }
        JS_FreeValue(ctx, ga);
        JS_FreeValue(ctx, el);
    }
    return jsNull();
}

@c fn qjs_de_all_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const doc_ref = unsafe { func_data[0] };
    const base = unsafe { func_data[1] };
    const idx_or_name = deGetArg(argc, argv, 0);
    if (deIsNum(idx_or_name)) {
        const qsa = JS_GetPropertyStr(ctx, doc_ref, "querySelectorAll");
        defer JS_FreeValue(ctx, qsa);
        if (!JS_IsFunction(ctx, qsa)) return jsNull();
        const star = jsNewString(ctx, "*");
        let qargs: [1]JSValue = [star];
        const list = JS_Call(ctx, qsa, doc_ref, 1, &qargs);
        JS_FreeValue(ctx, star);
        if (jsIsException(list)) return list;
        defer JS_FreeValue(ctx, list);
        let idx: i32 = 0;
        * = JS_ToInt32(ctx, &idx, idx_or_name);
        if (idx < 0 || idx >= deGetArrayLen(ctx, list)) return jsNull();
        const item = JS_GetPropertyUint32(ctx, list, @as(u32, idx));
        if (jsIsUndefined(item)) {
            JS_FreeValue(ctx, item);
            return jsNull();
        }
        return item;
    }
    const ni = JS_GetPropertyStr(ctx, base, "namedItem");
    defer JS_FreeValue(ctx, ni);
    if (!JS_IsFunction(ctx, ni)) return jsNull();
    let args: [1]JSValue = [idx_or_name];
    return JS_Call(ctx, ni, base, 1, &args);
}

@c fn qjs_de_all_proxy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const doc_ref = unsafe { func_data[0] };
    const target = deGetArg(argc, argv, 0);
    const prop = deGetArg(argc, argv, 1);

    if (deIsStr(prop)) {
        const arena = std.heap.c_allocator;
        const pstr = deToOwnedSlice(ctx, arena, prop) catch return jsException();
        defer unsafe { arena.free(pstr); }

        if (std.mem.eql(u8, pstr, "length")) {
            const qsa = JS_GetPropertyStr(ctx, doc_ref, "querySelectorAll");
            defer JS_FreeValue(ctx, qsa);
            if (!JS_IsFunction(ctx, qsa)) return jsInt(0);
            const star = jsNewString(ctx, "*");
            let qargs: [1]JSValue = [star];
            const list = JS_Call(ctx, qsa, doc_ref, 1, &qargs);
            JS_FreeValue(ctx, star);
            if (jsIsException(list)) return list;
            const len = deGetArrayLen(ctx, list);
            JS_FreeValue(ctx, list);
            return jsInt(len);
        }

        if (std.mem.eql(u8, pstr, "namedItem")) {
            let bdata: [1]JSValue = [doc_ref];
            return JS_NewCFunctionData2(ctx, qjs_de_all_named_item, "namedItem", 1, 0, 1, &bdata);
        }

        if (std.mem.eql(u8, pstr, "item")) {
            let bdata: [2]JSValue = [doc_ref, target];
            return JS_NewCFunctionData2(ctx, qjs_de_all_item, "item", 1, 0, 2, &bdata);
        }

        const atom = JS_ValueToAtom(ctx, prop);
        const tval = JS_GetProperty(ctx, target, atom);
        JS_FreeAtom(ctx, atom);
        if (!jsIsUndefined(tval)) return tval;
        JS_FreeValue(ctx, tval);

        let all_digits = pstr.len > 0;
        let di: usize = 0;
        while (di < pstr.len) : (di += 1) {
            if (pstr[di] < '0' || pstr[di] > '9') {
                all_digits = false;
                break;
            }
        }
        if (all_digits) {
            const idx = std.fmt.parseInt(u32, pstr, 10) catch 0;
            const qsa = JS_GetPropertyStr(ctx, doc_ref, "querySelectorAll");
            defer JS_FreeValue(ctx, qsa);
            if (!JS_IsFunction(ctx, qsa)) return jsUndefined();
            const star = jsNewString(ctx, "*");
            let qargs: [1]JSValue = [star];
            const list = JS_Call(ctx, qsa, doc_ref, 1, &qargs);
            JS_FreeValue(ctx, star);
            if (jsIsException(list)) return list;
            const item = JS_GetPropertyUint32(ctx, list, idx);
            JS_FreeValue(ctx, list);
            return item;
        }

        let ndata: [1]JSValue = [doc_ref];
        let nargs: [1]JSValue = [prop];
        const res = qjs_de_all_named_item(ctx, target, 1, &nargs, 0, &ndata);
        if (jsToBool(ctx, res)) return res;
        JS_FreeValue(ctx, res);
        return jsUndefined();
    }

    const atom = JS_ValueToAtom(ctx, prop);
    const tv = JS_GetProperty(ctx, target, atom);
    JS_FreeAtom(ctx, atom);
    return tv;
}

@c fn qjs_de_all_proxy_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const target = deGetArg(argc, argv, 0);
    const prop = deGetArg(argc, argv, 1);
    const atom = JS_ValueToAtom(ctx, prop);
    const rc = JS_HasProperty(ctx, target, atom);
    JS_FreeAtom(ctx, atom);
    if (rc < 0) return jsException();
    return jsBool(rc > 0);
}

@c fn qjs_de_doc_all_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    const base = JS_NewObject(ctx);
    const all_ctor = deGetGlobalOrFallback(ctx, global, "HTMLAllCollection");
    if (deIsObj(all_ctor) || JS_IsFunction(ctx, all_ctor)) {
        const all_proto = JS_GetPropertyStr(ctx, all_ctor, "prototype");
        if (deIsObj(all_proto)) {
            * = JS_SetPrototype(ctx, base, all_proto);
        }
        JS_FreeValue(ctx, all_proto);
    }
    JS_FreeValue(ctx, all_ctor);

    const handler = JS_NewObject(ctx);
    let hdata: [1]JSValue = [this_val];
    const get_trap = JS_NewCFunctionData2(ctx, qjs_de_all_proxy_get, "get", 2, 0, 1, &hdata);
    const has_trap = JS_NewCFunction2(ctx, qjs_de_all_proxy_has, "has", 2, JS_CFUNC_generic, 0);
    * = JS_SetPropertyStr(ctx, handler, "get", get_trap);
    * = JS_SetPropertyStr(ctx, handler, "has", has_trap);

    const proxy_ctor = deGetGlobalOrFallback(ctx, global, "Proxy");
    defer JS_FreeValue(ctx, proxy_ctor);
    let pargs: [2]JSValue = [base, handler];
    const px = JS_CallConstructor(ctx, proxy_ctor, 2, &pargs);
    JS_FreeValue(ctx, base);
    JS_FreeValue(ctx, handler);
    if (!jsIsException(px)) {
        unsafe { JS_SetIsHTMLDDA(ctx, px); }
    }
    return px;
}

@c fn qjs_de_doc_children_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    const fn_val = deGetGlobalOrFallback(ctx, global, "getElementChildrenCollection");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return JS_NewArray(ctx);
    let args: [1]JSValue = [this_val];
    return JS_Call(ctx, fn_val, jsUndefined(), 1, &args);
}

@c fn qjs_de_doc_first_elem_child_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const kids = JS_GetPropertyStr(ctx, this_val, "children");
    defer JS_FreeValue(ctx, kids);
    if (deIsObj(kids) && deGetArrayLen(ctx, kids) > 0) {
        return JS_GetPropertyUint32(ctx, kids, 0);
    }
    return jsNull();
}

@c fn qjs_de_doc_last_elem_child_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const kids = JS_GetPropertyStr(ctx, this_val, "children");
    defer JS_FreeValue(ctx, kids);
    const len = deGetArrayLen(ctx, kids);
    if (deIsObj(kids) && len > 0) {
        return JS_GetPropertyUint32(ctx, kids, @as(u32, len - 1));
    }
    return jsNull();
}

@c fn qjs_de_doc_child_elem_count_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const kids = JS_GetPropertyStr(ctx, this_val, "children");
    defer JS_FreeValue(ctx, kids);
    return jsInt(deGetArrayLen(ctx, kids));
}

fn deMatchElemTag(ctx: *JSContext, el: JSValue, tag: []const u8): bool {
    let tn = JS_GetPropertyStr(ctx, el, "localName");
    if (!jsToBool(ctx, tn)) {
        JS_FreeValue(ctx, tn);
        tn = JS_GetPropertyStr(ctx, el, "tagName");
    }
    defer JS_FreeValue(ctx, tn);
    if (!deIsStr(tn)) return false;
    const arena = std.heap.c_allocator;
    const s = deToOwnedSlice(ctx, arena, tn) catch return false;
    defer unsafe { arena.free(s); }
    return deAsciiEqlIgnoreCase(s, tag);
}

fn deElemHasAttr(ctx: *JSContext, el: JSValue, attr: []const u8): bool {
    const ha = JS_GetPropertyStr(ctx, el, "hasAttribute");
    defer JS_FreeValue(ctx, ha);
    if (!JS_IsFunction(ctx, ha)) return false;
    const a_js = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, a_js);
    let args: [1]JSValue = [a_js];
    const r = deClearException(ctx, JS_Call(ctx, ha, el, 1, &args));
    defer JS_FreeValue(ctx, r);
    return jsToBool(ctx, r);
}

fn deCollectLiveElements(ctx: *JSContext, global: JSValue, parent: JSValue, magic: i32, out: JSValue, start_oi: u32, depth: i32): u32 {
    if (!deIsObj(parent) || depth > 256) return start_oi;
    let oi = start_oi;
    let cur = JS_GetPropertyStr(ctx, parent, "firstChild");
    let guard: i32 = 0;
    while (deIsObj(cur) && guard < 16384) : (guard += 1) {
        if (deGetNodeType(ctx, cur) == 1) {
            let keep = false;
            if (magic == 0) {
                keep = deMatchElemTag(ctx, cur, "img");
            } else if (magic == 1) {
                keep = deMatchElemTag(ctx, cur, "form");
            } else if (magic == 2) {
                keep = deMatchElemTag(ctx, cur, "script");
            } else if (magic == 3) {
                keep = deMatchElemTag(ctx, cur, "embed");
            } else if (magic == 4) {
                keep = (deMatchElemTag(ctx, cur, "a") || deMatchElemTag(ctx, cur, "area")) && deElemHasAttr(ctx, cur, "href");
            } else if (magic == 5) {
                keep = deMatchElemTag(ctx, cur, "a") && deElemHasAttr(ctx, cur, "name");
            }
            if (keep) {
                const up = deCallUpgradeElement(ctx, global, cur);
                * = JS_SetPropertyUint32(ctx, out, oi, up);
                oi += 1;
            }
            oi = deCollectLiveElements(ctx, global, cur, magic, out, oi, depth + 1);
        }
        const next = JS_GetPropertyStr(ctx, cur, "nextSibling");
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return oi;
}

// magic: 0=img, 1=form, 2=script, 3=embed(embeds/plugins), 4=links, 5=anchors, 6=applets(empty)
@c fn qjs_de_live_col_compute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    if (magic == 6) return JS_NewArray(ctx);
    const global = unsafe { func_data[0] };
    const doc = unsafe { func_data[1] };

    const out = JS_NewArray(ctx);
    * = deCollectLiveElements(ctx, global, doc, magic, out, 0, 0);
    return out;
}

@c fn qjs_de_live_col_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    const mhc = deGetGlobalOrFallback(ctx, global, "makeHtmlCollection");
    defer JS_FreeValue(ctx, mhc);
    if (!JS_IsFunction(ctx, mhc)) return JS_NewArray(ctx);
    let cdata: [2]JSValue = [global, this_val];
    const comp_fn = JS_NewCFunctionData2(ctx, qjs_de_live_col_compute, "compute", 0, magic, 2, &cdata);
    let margs: [1]JSValue = [comp_fn];
    const res = JS_Call(ctx, mhc, jsUndefined(), 1, &margs);
    JS_FreeValue(ctx, comp_fn);
    return res;
}

// ============================================================================
// Section 10: styleSheets, title, timeline, defaultView, URL, documentURI,
//             activeElement, cookie, evaluate/XPath, modelContext
// ============================================================================

@c fn qjs_de_doc_stylesheets_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    let fn_val = JS_GetPropertyStr(ctx, global, "getOrCreateStyleSheetList");
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        fn_val = deGetGlobalOrFallback(ctx, global, "getOrCreateStyleSheetList");
    }
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        let args: [1]JSValue = [this_val];
        return JS_Call(ctx, fn_val, jsUndefined(), 1, &args);
    }
    return JS_NewArray(ctx);
}

@c fn qjs_de_doc_title_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const state = unsafe { func_data[0] };
    const orig_get = unsafe { func_data[1] };
    if (JS_IsFunction(ctx, orig_get)) {
        let empty: [0]JSValue = [];
        const res = JS_Call(ctx, orig_get, this_val, 0, &empty);
        if (!jsIsException(res)) return res;
        JS_FreeValue(ctx, deClearException(ctx, res));
    }
    const qs = JS_GetPropertyStr(ctx, this_val, "querySelector");
    defer JS_FreeValue(ctx, qs);
    if (JS_IsFunction(ctx, qs)) {
        const t_js = jsNewString(ctx, "title");
        let qargs: [1]JSValue = [t_js];
        const el = deClearException(ctx, JS_Call(ctx, qs, this_val, 1, &qargs));
        JS_FreeValue(ctx, t_js);
        if (deIsObj(el)) {
            const tc = JS_GetPropertyStr(ctx, el, "textContent");
            JS_FreeValue(ctx, el);
            if (jsToBool(ctx, tc)) return tc;
            JS_FreeValue(ctx, tc);
            return jsNewString(ctx, "");
        }
        JS_FreeValue(ctx, el);
    }
    return JS_GetPropertyStr(ctx, state, "title");
}

@c fn qjs_de_doc_title_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const state = unsafe { func_data[0] };
    const orig_set = unsafe { func_data[2] };
    const arena = std.heap.c_allocator;
    const s = deToOwnedSlice(ctx, arena, deGetArg(argc, argv, 0)) catch return jsException();
    const s_js = jsNewString(ctx, s);
    unsafe { arena.free(s); }
    * = JS_SetPropertyStr(ctx, state, "title", JS_DupValue(ctx, s_js));
    if (JS_IsFunction(ctx, orig_set)) {
        let sargs: [1]JSValue = [s_js];
        const r = JS_Call(ctx, orig_set, this_val, 1, &sargs);
        if (jsIsException(r)) {
            JS_FreeValue(ctx, s_js);
            return r;
        }
        JS_FreeValue(ctx, r);
    }
    const qs = JS_GetPropertyStr(ctx, this_val, "querySelector");
    if (JS_IsFunction(ctx, qs)) {
        const t_js = jsNewString(ctx, "title");
        let qargs: [1]JSValue = [t_js];
        const el = deClearException(ctx, JS_Call(ctx, qs, this_val, 1, &qargs));
        JS_FreeValue(ctx, t_js);
        if (deIsObj(el)) {
            * = JS_SetPropertyStr(ctx, el, "textContent", JS_DupValue(ctx, s_js));
        }
        JS_FreeValue(ctx, el);
    }
    JS_FreeValue(ctx, qs);
    JS_FreeValue(ctx, s_js);
    return jsUndefined();
}

@c fn qjs_de_doc_timeline_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    let tl = JS_GetPropertyStr(ctx, this_val, "_defaultTimeline");
    if (!jsToBool(ctx, tl)) {
        JS_FreeValue(ctx, tl);
        const ctor = deGetGlobalOrFallback(ctx, global, "DocumentTimeline");
        if (JS_IsFunction(ctx, ctor)) {
            let empty: [0]JSValue = [];
            tl = deClearException(ctx, JS_CallConstructor(ctx, ctor, 0, &empty));
            if (jsToBool(ctx, tl)) {
                * = JS_SetPropertyStr(ctx, this_val, "_defaultTimeline", JS_DupValue(ctx, tl));
            }
        } else {
            tl = jsNull();
        }
        JS_FreeValue(ctx, ctor);
    }
    if (jsToBool(ctx, tl)) return tl;
    JS_FreeValue(ctx, tl);
    return jsNull();
}

@c fn qjs_de_doc_default_view_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    if (deIsObj(this_val)) {
        const gdoc = JS_GetPropertyStr(ctx, global, "document");
        const is_main = deIsObj(gdoc) && deSameObj(this_val, gdoc);
        JS_FreeValue(ctx, gdoc);
        if (is_main) {
            return JS_DupValue(ctx, global);
        }
    }
    return jsNull();
}

fn deIsNotBlankStr(ctx: *JSContext, v: JSValue): bool {
    if (!deIsStr(v)) return false;
    const arena = std.heap.c_allocator;
    const s = deToOwnedSlice(ctx, arena, v) catch return false;
    defer unsafe { arena.free(s); }
    return s.len > 0 && !std.mem.eql(u8, s, "about:blank");
}

// magic: 0=URL (_url), 1=documentURI (_documentURI)
@c fn qjs_de_doc_url_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    const orig_get = unsafe { func_data[1] };
    const orig_val = unsafe { func_data[2] };
    const field: [:0]const u8 = if (magic == 0) "_url" else "_documentURI";

    if (deIsObj(this_val)) {
        const dv = deClearException(ctx, JS_GetPropertyStr(ctx, this_val, "defaultView"));
        if (deIsObj(dv) && !deSameObj(dv, global)) {
            const dv_doc = deClearException(ctx, JS_GetPropertyStr(ctx, dv, "document"));
            const is_active_iframe_doc = deIsObj(dv_doc) && deSameObj(dv_doc, this_val);
            JS_FreeValue(ctx, dv_doc);
            if (is_active_iframe_doc) {
                const dv_loc = deClearException(ctx, JS_GetPropertyStr(ctx, dv, "location"));
                if (deIsObj(dv_loc)) {
                    const dv_href = deClearException(ctx, JS_GetPropertyStr(ctx, dv_loc, "href"));
                    JS_FreeValue(ctx, dv_loc);
                    if (deIsStr(dv_href) && jsToBool(ctx, dv_href)) {
                        JS_FreeValue(ctx, dv);
                        return dv_href;
                    }
                    JS_FreeValue(ctx, dv_href);
                } else {
                    JS_FreeValue(ctx, dv_loc);
                }
            }
        }
        JS_FreeValue(ctx, dv);

        const cached = JS_GetPropertyStr(ctx, this_val, field.ptr);
        if (!jsIsUndefined(cached)) return cached;
        JS_FreeValue(ctx, cached);
    }

    let orig = jsUndefined();
    if (JS_IsFunction(ctx, orig_get)) {
        let empty: [0]JSValue = [];
        orig = deClearException(ctx, JS_Call(ctx, orig_get, this_val, 0, &empty));
    } else if (!jsIsUndefined(orig_val)) {
        orig = JS_DupValue(ctx, orig_val);
    }
    if (deIsNotBlankStr(ctx, orig)) return orig;

    const gdoc = JS_GetPropertyStr(ctx, global, "document");
    const is_gdoc = deIsObj(this_val) && deSameObj(this_val, gdoc);
    JS_FreeValue(ctx, gdoc);
    if (is_gdoc) {
        const base = JS_GetPropertyStr(ctx, global, "__capsurfWptBaseUrl");
        if (jsToBool(ctx, base)) {
            JS_FreeValue(ctx, orig);
            return base;
        }
        JS_FreeValue(ctx, base);
    }

    if (deIsObj(this_val)) {
        const loc = JS_GetPropertyStr(ctx, this_val, "location");
        if (deIsObj(loc)) {
            const href = JS_GetPropertyStr(ctx, loc, "href");
            if (deIsNotBlankStr(ctx, href)) {
                JS_FreeValue(ctx, loc);
                JS_FreeValue(ctx, orig);
                return href;
            }
            JS_FreeValue(ctx, href);
        }
        JS_FreeValue(ctx, loc);
    }

    if (is_gdoc) {
        const gloc = deGetGlobalOrFallback(ctx, global, "location");
        if (deIsObj(gloc)) {
            const href = JS_GetPropertyStr(ctx, gloc, "href");
            if (deIsNotBlankStr(ctx, href)) {
                JS_FreeValue(ctx, gloc);
                JS_FreeValue(ctx, orig);
                return href;
            }
            JS_FreeValue(ctx, href);
        }
        JS_FreeValue(ctx, gloc);
    }

    if (jsToBool(ctx, orig)) return orig;
    JS_FreeValue(ctx, orig);
    return jsNewString(ctx, "about:blank");
}

@c fn qjs_de_doc_active_elem_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ae = JS_GetPropertyStr(ctx, this_val, "_activeElement");
    if (deIsObj(ae)) {
        const ic = JS_GetPropertyStr(ctx, ae, "isConnected");
        const is_conn = !jsIsNull(ic) && (jsIsUndefined(ic) || jsToBool(ctx, ic));
        JS_FreeValue(ctx, ic);
        if (is_conn) {
            let cur = ae;
            let guard: i32 = 0;
            while (deIsObj(cur) && guard < 4096) : (guard += 1) {
                const grn = JS_GetPropertyStr(ctx, cur, "getRootNode");
                if (!JS_IsFunction(ctx, grn)) {
                    JS_FreeValue(ctx, grn);
                    break;
                }
                let empty: [0]JSValue = [];
                const rn = deClearException(ctx, JS_Call(ctx, grn, cur, 0, &empty));
                JS_FreeValue(ctx, grn);
                if (deIsObj(rn) && !deSameObj(rn, this_val)) {
                    const host = JS_GetPropertyStr(ctx, rn, "host");
                    if (jsToBool(ctx, host)) {
                        JS_FreeValue(ctx, rn);
                        JS_FreeValue(ctx, cur);
                        cur = host;
                        continue;
                    }
                    JS_FreeValue(ctx, host);
                }
                JS_FreeValue(ctx, rn);
                break;
            }
            return cur;
        }
    }
    JS_FreeValue(ctx, ae);

    const body = JS_GetPropertyStr(ctx, this_val, "body");
    if (jsToBool(ctx, body)) return body;
    JS_FreeValue(ctx, body);
    const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
    if (jsToBool(ctx, de)) return de;
    JS_FreeValue(ctx, de);
    return jsNull();
}

@c fn qjs_de_doc_active_elem_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (deIsObj(this_val)) {
        const v = deGetArg(argc, argv, 0);
        * = JS_SetPropertyStr(ctx, this_val, "_activeElement", if (jsToBool(ctx, v)) JS_DupValue(ctx, v) else jsNull());
    }
    return jsUndefined();
}

@c fn qjs_de_clear_doc_cookie(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const state = unsafe { func_data[0] };
    * = JS_SetPropertyStr(ctx, state, "docCookie", jsNewString(ctx, ""));
    return jsUndefined();
}

fn deIsCookieAverseDoc(ctx: *JSContext, global: JSValue, doc: JSValue): bool {
    if (!deIsObj(doc)) return true;
    if (deHasTruthyProp(ctx, doc, "_cookieAverse")) return true;
    const gdoc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, gdoc);
    const is_gdoc = deSameObj(doc, gdoc);
    if (deIsJsDocument(ctx, doc) && !is_gdoc) return true;
    if (deIsObj(gdoc) && !is_gdoc && !deHasTruthyProp(ctx, doc, "_hasBrowsingContext")) return true;
    return false;
}

fn deGetDocUrlAlloc(ctx: *JSContext, alloc: std.mem.Allocator, global: JSValue, doc: JSValue): []u8! {
    if (deIsObj(doc)) {
        const u = JS_GetPropertyStr(ctx, doc, "URL");
        if (jsToBool(ctx, u)) {
            const s = deToOwnedSlice(ctx, alloc, u)?;
            JS_FreeValue(ctx, u);
            return s;
        }
        JS_FreeValue(ctx, u);
    }
    const gdoc = JS_GetPropertyStr(ctx, global, "document");
    if (deIsObj(gdoc)) {
        const u = JS_GetPropertyStr(ctx, gdoc, "URL");
        if (jsToBool(ctx, u)) {
            const s = deToOwnedSlice(ctx, alloc, u)?;
            JS_FreeValue(ctx, u);
            JS_FreeValue(ctx, gdoc);
            return s;
        }
        JS_FreeValue(ctx, u);
    }
    JS_FreeValue(ctx, gdoc);

    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const gtdoc = JS_GetPropertyStr(ctx, gt, "document");
    if (deIsObj(gtdoc)) {
        const u = JS_GetPropertyStr(ctx, gtdoc, "URL");
        if (jsToBool(ctx, u)) {
            const s = deToOwnedSlice(ctx, alloc, u)?;
            JS_FreeValue(ctx, u);
            JS_FreeValue(ctx, gtdoc);
            return s;
        }
        JS_FreeValue(ctx, u);
    }
    JS_FreeValue(ctx, gtdoc);

    const gloc = JS_GetPropertyStr(ctx, global, "location");
    if (deIsObj(gloc)) {
        const h = JS_GetPropertyStr(ctx, gloc, "href");
        if (jsToBool(ctx, h)) {
            const s = deToOwnedSlice(ctx, alloc, h)?;
            JS_FreeValue(ctx, h);
            JS_FreeValue(ctx, gloc);
            return s;
        }
        JS_FreeValue(ctx, h);
    }
    JS_FreeValue(ctx, gloc);

    const gtloc = JS_GetPropertyStr(ctx, gt, "location");
    if (deIsObj(gtloc)) {
        const h = JS_GetPropertyStr(ctx, gtloc, "href");
        if (jsToBool(ctx, h)) {
            const s = deToOwnedSlice(ctx, alloc, h)?;
            JS_FreeValue(ctx, h);
            JS_FreeValue(ctx, gtloc);
            return s;
        }
        JS_FreeValue(ctx, h);
    }
    JS_FreeValue(ctx, gtloc);

    const fb = unsafe { alloc.alloc(u8, 11) }?;
    @memcpy(fb, "about:blank");
    return fb;
}

@c fn qjs_de_doc_cookie_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    const state = unsafe { func_data[1] };
    if (deIsCookieAverseDoc(ctx, global, this_val)) return jsNewString(ctx, "");

    const arena = std.heap.c_allocator;
    const doc_url = deGetDocUrlAlloc(ctx, arena, global, this_val) catch return jsException();
    defer unsafe { arena.free(doc_url); }

    const gt = JS_GetGlobalObject(ctx);
    const get_fn = JS_GetPropertyStr(ctx, gt, "__capsurf_get_cookie_header");
    JS_FreeValue(ctx, gt);
    if (JS_IsFunction(ctx, get_fn)) {
        const u_js = jsNewString(ctx, doc_url);
        let args: [1]JSValue = [u_js];
        const hdr = JS_Call(ctx, get_fn, jsUndefined(), 1, &args);
        JS_FreeValue(ctx, u_js);
        JS_FreeValue(ctx, get_fn);
        if (jsIsException(hdr)) return hdr;
        if (!jsIsNull(hdr) && !jsIsUndefined(hdr)) {
            const hs = deToOwnedSlice(ctx, arena, hdr) catch return jsException();
            JS_FreeValue(ctx, hdr);
            const r = jsNewString(ctx, hs);
            unsafe { arena.free(hs); }
            return r;
        }
        JS_FreeValue(ctx, hdr);
    } else {
        JS_FreeValue(ctx, get_fn);
    }

    if (deStartsWith(doc_url, "http://") || deStartsWith(doc_url, "https://")) {
        return jsNewString(ctx, "");
    }
    return JS_GetPropertyStr(ctx, state, "docCookie");
}

fn deHasCookieControlChars(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch <= 0x08 || (ch >= 0x0A && ch <= 0x1F) || ch == 0x7F) return true;
    }
    return false;
}

@c fn qjs_de_doc_cookie_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    const state = unsafe { func_data[1] };
    if (deIsCookieAverseDoc(ctx, global, this_val)) return jsUndefined();

    const v = deGetArg(argc, argv, 0);
    const arena = std.heap.c_allocator;
    const raw: []u8 = if (jsIsUndefined(v)) blk: {
        const tmp = unsafe { arena.alloc(u8, 9) } catch return jsException();
        @memcpy(tmp, "undefined");
        break :blk tmp;
    } else (deToOwnedSlice(ctx, arena, v) catch return jsException());
    defer unsafe { arena.free(raw); }

    if (deHasCookieControlChars(raw)) return jsUndefined();
    const str = deTrimAscii(raw);
    if (str.len == 0) return jsUndefined();

    const doc_url = deGetDocUrlAlloc(ctx, arena, global, this_val) catch return jsException();
    defer unsafe { arena.free(doc_url); }

    const gt = JS_GetGlobalObject(ctx);
    const set_fn = JS_GetPropertyStr(ctx, gt, "__capsurf_set_cookie");
    JS_FreeValue(ctx, gt);
    if (JS_IsFunction(ctx, set_fn)) {
        const u_js = jsNewString(ctx, doc_url);
        const s_js = jsNewString(ctx, str);
        let args: [2]JSValue = [u_js, s_js];
        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, set_fn, jsUndefined(), 2, &args)));
        JS_FreeValue(ctx, u_js);
        JS_FreeValue(ctx, s_js);
    }
    JS_FreeValue(ctx, set_fn);

    let first_end = str.len;
    if (semi := deIndexOfByte(str, ';')) {
        first_end = semi;
    }
    const pair = deTrimAscii(str[0..first_end]);
    if (eq := deIndexOfByte(pair, '=')) {
        const k = deTrimAscii(pair[0..eq]);
        const val = deTrimAscii(pair[eq + 1 .. pair.len]);
        let expired = false;

        let pos = first_end;
        while (pos < str.len) {
            if (str[pos] == ';') pos += 1;
            let next_semi = str.len;
            if (ns := deIndexOfByte(str[pos..str.len], ';')) {
                next_semi = pos + ns;
            }
            const attr = deTrimAscii(str[pos..next_semi]);
            if (attr.len > 0) {
                let a_name = attr;
                let a_val: []const u8 = "";
                if (aeq := deIndexOfByte(attr, '=')) {
                    a_name = deTrimAscii(attr[0..aeq]);
                    a_val = deTrimAscii(attr[aeq + 1 .. attr.len]);
                }
                if (deAsciiEqlIgnoreCase(a_name, "max-age")) {
                    const num = std.fmt.parseFloat(f64, a_val) catch std.math.nan(f64);
                    if (!std.math.isNan(num) && num <= 0.0) expired = true;
                } else if (deAsciiEqlIgnoreCase(a_name, "expires")) {
                    const date_ctor = deGetGlobalOrFallback(ctx, global, "Date");
                    if (deIsObj(date_ctor) || JS_IsFunction(ctx, date_ctor)) {
                        const parse_fn = JS_GetPropertyStr(ctx, date_ctor, "parse");
                        const now_fn = JS_GetPropertyStr(ctx, date_ctor, "now");
                        if (JS_IsFunction(ctx, parse_fn) && JS_IsFunction(ctx, now_fn)) {
                            const av_js = jsNewString(ctx, a_val);
                            let pargs: [1]JSValue = [av_js];
                            const ts_v = deClearException(ctx, JS_Call(ctx, parse_fn, date_ctor, 1, &pargs));
                            let empty: [0]JSValue = [];
                            const now_v = deClearException(ctx, JS_Call(ctx, now_fn, date_ctor, 0, &empty));
                            let ts_f: f64 = 0.0;
                            let now_f: f64 = 0.0;
                            if (JS_ToFloat64(ctx, &ts_f, ts_v) == 0 && JS_ToFloat64(ctx, &now_f, now_v) == 0) {
                                if (!std.math.isNan(ts_f) && ts_f <= now_f) expired = true;
                            }
                            JS_FreeValue(ctx, av_js);
                            JS_FreeValue(ctx, ts_v);
                            JS_FreeValue(ctx, now_v);
                        }
                        JS_FreeValue(ctx, parse_fn);
                        JS_FreeValue(ctx, now_fn);
                    }
                    JS_FreeValue(ctx, date_ctor);
                }
            }
            pos = next_semi;
        }

        const cur_v = JS_GetPropertyStr(ctx, state, "docCookie");
        const cur_s = deToOwnedSlice(ctx, arena, cur_v) catch "";
        JS_FreeValue(ctx, cur_v);
        defer if (cur_s.len > 0) unsafe { arena.free(cur_s); }

        let out = OwnedBytes.init(arena);
        if (cur_s.len > 0) {
            let cp: usize = 0;
            while (cp < cur_s.len) {
                let nsep = cur_s.len;
                if (si := deIndexOfSubstr(cur_s[cp..cur_s.len], "; ")) {
                    nsep = cp + si;
                }
                const entry = cur_s[cp..nsep];
                const match_k = entry.len > k.len && std.mem.eql(u8, entry[0..k.len], k) && entry[k.len] == '=';
                if (!match_k && entry.len > 0) {
                    if (out.items.len > 0) out.appendSlice("; ") catch return jsException();
                    out.appendSlice(entry) catch return jsException();
                }
                cp = if (nsep + 2 <= cur_s.len) nsep + 2 else cur_s.len;
            }
        }
        if (!expired) {
            if (out.items.len > 0) out.appendSlice("; ") catch return jsException();
            out.appendSlice(k) catch return jsException();
            out.appendByte('=') catch return jsException();
            out.appendSlice(val) catch return jsException();
        }
        * = JS_SetPropertyStr(ctx, state, "docCookie", jsNewString(ctx, out.items));
    }
    return jsUndefined();
}

@c fn qjs_de_doc_evaluate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'evaluate' on 'Document': 2 arguments required.");
    }
    const global = unsafe { func_data[0] };
    const eval_xp = deGetGlobalOrFallback(ctx, global, "evaluateXPath");
    defer JS_FreeValue(ctx, eval_xp);
    if (!JS_IsFunction(ctx, eval_xp)) return jsUndefined();
    const a1 = deGetArg(argc, argv, 1);
    const ctx_node = if (jsToBool(ctx, a1)) a1 else this_val;
    let args: [5]JSValue = [deGetArg(argc, argv, 0), ctx_node, deGetArg(argc, argv, 2), deGetArg(argc, argv, 3), deGetArg(argc, argv, 4)];
    return JS_Call(ctx, eval_xp, jsUndefined(), 5, &args);
}

@c fn qjs_de_doc_create_expression(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createExpression' on 'Document': 1 argument required, but only 0 present.");
    }
    const global = unsafe { func_data[0] };
    const ce = deGetGlobalOrFallback(ctx, global, "createExpression");
    defer JS_FreeValue(ctx, ce);
    if (!JS_IsFunction(ctx, ce)) return jsUndefined();
    let args: [2]JSValue = [deGetArg(argc, argv, 0), deGetArg(argc, argv, 1)];
    return JS_Call(ctx, ce, jsUndefined(), 2, &args);
}

@c fn qjs_de_doc_create_ns_resolver(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createNSResolver' on 'Document': 1 argument required, but only 0 present.");
    }
    return JS_DupValue(ctx, deGetArg(argc, argv, 0));
}

@c fn qjs_de_doc_model_context_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deIsObj(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    const doc_proto = unsafe { func_data[1] };
    if (deIsObj(doc_proto) && deSameObj(this_val, doc_proto)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (deHasOwnProp(ctx, global, this_val, "constructor")) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(nt_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    let nt: i32 = 0;
    const nt_ok = JS_ToInt32(ctx, &nt, nt_v) == 0;
    JS_FreeValue(ctx, nt_v);
    if (!nt_ok || nt != 9) return webidlThrowTypeError(ctx, "Illegal invocation");
    const fn_val = JS_GetPropertyStr(ctx, global, "__capsurf_getOrCreateDocModelContext");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [this_val];
    return JS_Call(ctx, fn_val, jsUndefined(), 1, &args);
}

// ============================================================================
// Section 11: global.document extensions (location, elementsFromPoint, caretRangeFromPoint)
// ============================================================================

@c fn qjs_de_gdoc_location_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    return JS_GetPropertyStr(ctx, unsafe { func_data[0] }, "location");
}

@c fn qjs_de_gdoc_location_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const loc = JS_GetPropertyStr(ctx, unsafe { func_data[0] }, "location");
    if (deIsObj(loc)) {
        * = JS_SetPropertyStr(ctx, loc, "href", JS_DupValue(ctx, deGetArg(argc, argv, 0)));
    }
    JS_FreeValue(ctx, loc);
    return jsUndefined();
}

@c fn qjs_de_gdoc_create_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const ctor = deGetGlobalOrFallback(ctx, unsafe { func_data[0] }, "Range");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let empty: [0]JSValue = [];
    return JS_CallConstructor(ctx, ctor, 0, &empty);
}

@c fn qjs_de_gdoc_get_selection(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global = unsafe { func_data[0] };
    const target = if (deIsObj(this_val)) JS_DupValue(ctx, this_val) else JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, target);
    if (!deIsObj(target)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const nt_v = JS_GetPropertyStr(ctx, target, "nodeType");
    if (jsIsException(nt_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    let nt: i32 = 0;
    const nt_ok = JS_ToInt32(ctx, &nt, nt_v) == 0;
    JS_FreeValue(ctx, nt_v);
    if (!nt_ok || nt != 9) return webidlThrowTypeError(ctx, "Illegal invocation");

    const dv = JS_GetPropertyStr(ctx, target, "defaultView");
    if (jsIsException(dv)) return dv;
    const has_dv = !jsIsNull(dv) && !jsIsUndefined(dv);
    JS_FreeValue(ctx, dv);
    if (!has_dv) return jsNull();

    let sel = JS_GetPropertyStr(ctx, target, "_selection");
    if (jsToBool(ctx, sel)) return sel;
    JS_FreeValue(ctx, sel);
    const get_sel_fn = deGetGlobalOrFallback(ctx, global, "__capsurf_getSelection");
    defer JS_FreeValue(ctx, get_sel_fn);
    if (!JS_IsFunction(ctx, get_sel_fn)) return jsNull();
    let args: [1]JSValue = [target];
    sel = JS_Call(ctx, get_sel_fn, global, 1, &args);
    if (jsIsException(sel)) return sel;
    * = JS_SetPropertyStr(ctx, target, "_selection", JS_DupValue(ctx, sel));
    return sel;
}

@c fn qjs_de_doc_elements_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const out = JS_NewArray(ctx);
    const efp = JS_GetPropertyStr(ctx, this_val, "elementFromPoint");
    defer JS_FreeValue(ctx, efp);
    let top = jsNull();
    if (JS_IsFunction(ctx, efp)) {
        let args: [2]JSValue = [deGetArg(argc, argv, 0), deGetArg(argc, argv, 1)];
        top = deClearException(ctx, JS_Call(ctx, efp, this_val, 2, &args));
    }
    let cur = top;
    let oi: u32 = 0;
    let guard: i32 = 0;
    while (deIsObj(cur) && deGetNodeType(ctx, cur) == 1 && guard < 4096) : (guard += 1) {
        * = JS_SetPropertyUint32(ctx, out, oi, cur);
        oi += 1;
        cur = JS_GetPropertyStr(ctx, cur, "parentElement");
    }
    JS_FreeValue(ctx, cur);
    return out;
}

@c fn qjs_de_doc_caret_range_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const global = unsafe { func_data[0] };
    let xf: f64 = 0.0;
    let yf: f64 = 0.0;
    * = JS_ToFloat64(ctx, &xf, deGetArg(argc, argv, 0));
    * = JS_ToFloat64(ctx, &yf, deGetArg(argc, argv, 1));
    if (std.math.isNan(xf)) xf = 0.0;
    if (std.math.isNan(yf)) yf = 0.0;

    let hit = jsNull();
    const efp = JS_GetPropertyStr(ctx, this_val, "elementFromPoint");
    if (JS_IsFunction(ctx, efp)) {
        let args: [2]JSValue = [jsFloat(xf), jsFloat(yf)];
        hit = deClearException(ctx, JS_Call(ctx, efp, this_val, 2, &args));
    }
    JS_FreeValue(ctx, efp);
    if (!jsToBool(ctx, hit)) {
        JS_FreeValue(ctx, hit);
        hit = JS_GetPropertyStr(ctx, this_val, "documentElement");
    }
    if (!jsToBool(ctx, hit)) {
        JS_FreeValue(ctx, hit);
        hit = JS_GetPropertyStr(ctx, this_val, "body");
    }
    defer JS_FreeValue(ctx, hit);
    if (!jsToBool(ctx, hit)) return jsNull();

    let r = jsNull();
    const cr = JS_GetPropertyStr(ctx, this_val, "createRange");
    if (JS_IsFunction(ctx, cr)) {
        let empty: [0]JSValue = [];
        r = JS_Call(ctx, cr, this_val, 0, &empty);
    } else {
        const r_ctor = deGetGlobalOrFallback(ctx, global, "Range");
        if (JS_IsFunction(ctx, r_ctor)) {
            let empty: [0]JSValue = [];
            r = JS_CallConstructor(ctx, r_ctor, 0, &empty);
        }
        JS_FreeValue(ctx, r_ctor);
    }
    JS_FreeValue(ctx, cr);
    if (jsIsException(r)) return r;
    if (deIsObj(r)) {
        const ss = JS_GetPropertyStr(ctx, r, "setStart");
        const se = JS_GetPropertyStr(ctx, r, "setEnd");
        let sargs: [2]JSValue = [hit, jsInt(0)];
        if (JS_IsFunction(ctx, ss)) { * = deClearException(ctx, JS_Call(ctx, ss, r, 2, &sargs)); }
        if (JS_IsFunction(ctx, se)) { * = deClearException(ctx, JS_Call(ctx, se, r, 2, &sargs)); }
        JS_FreeValue(ctx, ss);
        JS_FreeValue(ctx, se);
    }
    return r;
}

// ============================================================================
// Section 12: Document.prototype.implementation wrapper
// ============================================================================

fn deSetOwnerDoc(ctx: *JSContext, global: JSValue, node: JSValue, doc: JSValue) {
    if (!deIsObj(node)) return;
    deDefineValuePropSafe(ctx, global, node, "ownerDocument", doc, true, true, false);
}

fn deSetParentNode(ctx: *JSContext, global: JSValue, node: JSValue, parent: JSValue) {
    if (!deIsObj(node)) return;
    const val = if (deIsObj(parent)) parent else jsNull();
    * = JS_DefinePropertyValueStr(ctx, node, "_parentNode", JS_DupValue(ctx, val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    if (deHasOwnProp(ctx, global, node, "parentNode")) {
        const pn_atom = JS_NewAtom(ctx, "parentNode");
        * = JS_DeleteProperty(ctx, node, pn_atom, 0);
        JS_FreeAtom(ctx, pn_atom);
    }
}

fn deSetSubtreeOwner(ctx: *JSContext, global: JSValue, node: JSValue, doc: JSValue) {
    if (!deIsObj(node)) return;
    deSetOwnerDoc(ctx, global, node, doc);
    let kids = JS_GetPropertyStr(ctx, node, "_children");
    if (!deIsObj(kids)) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, node, "childNodes");
    }
    if (deIsObj(kids) && deGetArrayLen(ctx, kids) > 0) {
        const klen = deGetArrayLen(ctx, kids);
        let i: i32 = 0;
        while (i < klen) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, i));
            deSetSubtreeOwner(ctx, global, k, doc);
            JS_FreeValue(ctx, k);
        }
    } else {
        let cur_ch = JS_GetPropertyStr(ctx, node, "firstChild");
        let guard: i32 = 0;
        while (deIsObj(cur_ch) && guard < 4096) : (guard += 1) {
            deSetSubtreeOwner(ctx, global, cur_ch, doc);
            const next = JS_GetPropertyStr(ctx, cur_ch, "nextSibling");
            JS_FreeValue(ctx, cur_ch);
            cur_ch = next;
        }
        JS_FreeValue(ctx, cur_ch);
    }
    JS_FreeValue(ctx, kids);
}

@c fn qjs_de_html_doc_el_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global = unsafe { func_data[0] };
    const cached_de = unsafe { func_data[1] };
    const state = unsafe { func_data[2] };

    const kids = JS_GetPropertyStr(ctx, this_val, "_children");
    if (deIsObj(kids)) {
        const klen = deGetArrayLen(ctx, kids);
        let i: i32 = 0;
        while (i < klen) : (i += 1) {
            const k = JS_GetPropertyUint32(ctx, kids, @as(u32, i));
            if (deGetNodeType(ctx, k) == 1) {
                const up = deCallUpgradeElement(ctx, global, k);
                JS_FreeValue(ctx, k);
                JS_FreeValue(ctx, kids);
                return up;
            }
            JS_FreeValue(ctx, k);
        }
    }
    JS_FreeValue(ctx, kids);

    const ncm = JS_GetPropertyStr(ctx, global, "__capsurf_nodeChildrenMap");
    if (deIsObj(ncm)) {
        const wm_get = JS_GetPropertyStr(ctx, ncm, "get");
        if (JS_IsFunction(ctx, wm_get)) {
            let gargs: [1]JSValue = [this_val];
            const wm_kids = deClearException(ctx, JS_Call(ctx, wm_get, ncm, 1, &gargs));
            if (deIsObj(wm_kids)) {
                const wlen = deGetArrayLen(ctx, wm_kids);
                let wi: i32 = 0;
                while (wi < wlen) : (wi += 1) {
                    const wk = JS_GetPropertyUint32(ctx, wm_kids, @as(u32, wi));
                    if (deGetNodeType(ctx, wk) == 1) {
                        const up = deCallUpgradeElement(ctx, global, wk);
                        JS_FreeValue(ctx, wk);
                        JS_FreeValue(ctx, wm_kids);
                        JS_FreeValue(ctx, wm_get);
                        JS_FreeValue(ctx, ncm);
                        return up;
                    }
                    JS_FreeValue(ctx, wk);
                }
            }
            JS_FreeValue(ctx, wm_kids);
        }
        JS_FreeValue(ctx, wm_get);
    }
    JS_FreeValue(ctx, ncm);

    if (!deHasTruthyProp(ctx, state, "removed") && deIsObj(cached_de)) {
        const pn = JS_GetPropertyStr(ctx, cached_de, "parentNode");
        const same = deSameObj(pn, this_val);
        JS_FreeValue(ctx, pn);
        if (same) return JS_DupValue(ctx, cached_de);
    }
    return jsNull();
}

@c fn qjs_de_html_doc_el_remove(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const state = unsafe { func_data[0] };
    const orig_rm = unsafe { func_data[1] };
    * = JS_SetPropertyStr(ctx, state, "removed", jsBool(true));
    if (JS_IsFunction(ctx, orig_rm)) {
        return JS_Call(ctx, orig_rm, this_val, argc, argv);
    }
    return jsUndefined();
}

fn deHasOwnCtor(ctx: *JSContext, this_val: JSValue): bool {
    const ctor_atom = unsafe { JS_NewAtom(ctx, "constructor") };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, ctor_atom) };
    JS_FreeAtom(ctx, ctor_atom);
    if (rc < 0) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return true;
    }
    if (rc > 0) {
        JS_FreeValue(ctx, own_desc.value);
        JS_FreeValue(ctx, own_desc.getter);
        JS_FreeValue(ctx, own_desc.setter);
        return true;
    }
    return false;
}

@c fn qjs_de_html_doc_body_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global = unsafe { func_data[0] };
    const state = unsafe { func_data[1] };
    if (!deIsObj(this_val) || deHasOwnCtor(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const this_nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(this_nt_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    let this_nt: i32 = 0;
    if (!jsIsUndefined(this_nt_v) && !jsIsNull(this_nt_v)) {
        * = JS_ToInt32(ctx, &this_nt, this_nt_v);
    }
    JS_FreeValue(ctx, this_nt_v);
    if (this_nt != 9) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }

    const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
    if (deIsObj(de)) {
        const kids = JS_GetPropertyStr(ctx, de, "children");
        if (deIsObj(kids)) {
            const klen = deGetArrayLen(ctx, kids);
            let i: i32 = 0;
            while (i < klen) : (i += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, @as(u32, i));
                if (deMatchElemTag(ctx, k, "body") || deMatchElemTag(ctx, k, "frameset")) {
                    const up = deCallUpgradeElement(ctx, global, k);
                    JS_FreeValue(ctx, k);
                    JS_FreeValue(ctx, kids);
                    JS_FreeValue(ctx, de);
                    return up;
                }
                JS_FreeValue(ctx, k);
            }
        }
        JS_FreeValue(ctx, kids);
        JS_FreeValue(ctx, de);
        return jsNull();
    }
    JS_FreeValue(ctx, de);
    return JS_GetPropertyStr(ctx, state, "cachedBody");
}

@c fn qjs_de_html_doc_body_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = unsafe { func_data[0] };
    const state = unsafe { func_data[1] };
    if (!deIsObj(this_val) || deHasOwnCtor(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const this_nt_v = JS_GetPropertyStr(ctx, this_val, "nodeType");
    if (jsIsException(this_nt_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    let this_nt: i32 = 0;
    if (!jsIsUndefined(this_nt_v) && !jsIsNull(this_nt_v)) {
        * = JS_ToInt32(ctx, &this_nt, this_nt_v);
    }
    JS_FreeValue(ctx, this_nt_v);
    if (this_nt != 9) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const val = deGetArg(argc, argv, 0);

    if (jsIsNull(val)) {
        return deThrowDomEx(ctx, "Failed to set the 'body' property on 'Document': The new body element is of an invalid type.", "HierarchyRequestError");
    }
    if (!deIsObj(val)) {
        return webidlThrowTypeError(ctx, "Failed to set the 'body' property on 'Document': Failed to convert value to 'HTMLElement'.");
    }
    const nt_v = JS_GetPropertyStr(ctx, val, "nodeType");
    if (jsIsUndefined(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return webidlThrowTypeError(ctx, "Failed to set the 'body' property on 'Document': Failed to convert value to 'HTMLElement'.");
    }
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt != 1) {
        return webidlThrowTypeError(ctx, "Failed to set the 'body' property on 'Document': Failed to convert value to 'HTMLElement'.");
    }
    if (!deMatchElemTag(ctx, val, "body") && !deMatchElemTag(ctx, val, "frameset")) {
        return deThrowDomEx(ctx, "Failed to set the 'body' property on 'Document': The new body element is of an invalid type.", "HierarchyRequestError");
    }

    const current = JS_GetPropertyStr(ctx, this_val, "body");
    defer JS_FreeValue(ctx, current);
    if (deSameObj(current, val)) return jsUndefined();

    const de = JS_GetPropertyStr(ctx, this_val, "documentElement");
    defer JS_FreeValue(ctx, de);
    if (!deIsObj(de)) {
        return deThrowDomEx(ctx, "Failed to set the 'body' property on 'Document': No documentElement.", "HierarchyRequestError");
    }

    deSetOwnerDoc(ctx, global, val, this_val);
    let replaced = false;
    if (deIsObj(current)) {
        const pn = JS_GetPropertyStr(ctx, current, "parentNode");
        const same = deSameObj(pn, de);
        JS_FreeValue(ctx, pn);
        if (same) {
            const rc = JS_GetPropertyStr(ctx, de, "replaceChild");
            if (JS_IsFunction(ctx, rc)) {
                let rargs: [2]JSValue = [val, current];
                const rr = JS_Call(ctx, rc, de, 2, &rargs);
                JS_FreeValue(ctx, rc);
                if (jsIsException(rr)) return rr;
                JS_FreeValue(ctx, rr);
                replaced = true;
            } else {
                JS_FreeValue(ctx, rc);
            }
        }
    }
    if (!replaced) {
        const ac = JS_GetPropertyStr(ctx, de, "appendChild");
        if (JS_IsFunction(ctx, ac)) {
            let aargs: [1]JSValue = [val];
            const ar = JS_Call(ctx, ac, de, 1, &aargs);
            JS_FreeValue(ctx, ac);
            if (jsIsException(ar)) return ar;
            JS_FreeValue(ctx, ar);
        } else {
            JS_FreeValue(ctx, ac);
        }
    }
    * = JS_SetPropertyStr(ctx, state, "cachedBody", JS_DupValue(ctx, val));
    return jsUndefined();
}

@c fn qjs_de_html_doc_create_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_ce = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };
    const el = JS_Call(ctx, orig_ce, this_val, argc, argv);
    if (jsIsException(el)) return el;
    if (deIsObj(el)) {
        deSetOwnerDoc(ctx, global, el, this_val);
        const upgraded = deCallUpgradeElement(ctx, global, el);
        JS_FreeValue(ctx, el);
        deSetOwnerDoc(ctx, global, upgraded, this_val);
        return upgraded;
    }
    return el;
}

@c fn qjs_de_html_doc_get_elem_by_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getElementById' on 'Document': 1 argument required, but only 0 present.");
    const global = unsafe { func_data[0] };
    const root = unsafe { func_data[1] };
    const arena = std.heap.c_allocator;
    const target_id = deToOwnedSlice(ctx, arena, deGetArg(argc, argv, 0)) catch return jsException();
    defer unsafe { arena.free(target_id); }
    const live_de = JS_GetPropertyStr(ctx, this_val, "documentElement");
    defer JS_FreeValue(ctx, live_de);
    const start = if (deIsObj(live_de)) live_de else if (deIsObj(root)) root else this_val;
    const raw = deFindLightElementById(ctx, global, start, target_id);
    if (deIsObj(raw)) {
        const up = deCallUpgradeElement(ctx, global, raw);
        JS_FreeValue(ctx, raw);
        return up;
    }
    JS_FreeValue(ctx, raw);
    return jsNull();
}

fn deAttachDoctype(ctx: *JSContext, global: JSValue, doc: JSValue, dt: JSValue) {
    if (!deIsObj(dt)) return;
    deSetParentNode(ctx, global, dt, doc);
    deSetOwnerDoc(ctx, global, dt, doc);
    * = JS_SetPropertyStr(ctx, dt, "_capsurfDtNormalized", jsBool(true));
    * = JS_SetPropertyStr(ctx, doc, "_doctype", JS_DupValue(ctx, dt));
    const ch = JS_GetPropertyStr(ctx, doc, "_children");
    if (JS_IsArray(ch)) {
        let found = false;
        const len_v = JS_GetPropertyStr(ctx, ch, "length");
        let clen: i32 = 0;
        * = JS_ToInt32(ctx, &clen, len_v);
        JS_FreeValue(ctx, len_v);
        let ci: i32 = 0;
        while (ci < clen) : (ci += 1) {
            const item = JS_GetPropertyUint32(ctx, ch, @as(u32, @intCast(ci)));
            const same = deSameObj(item, dt);
            JS_FreeValue(ctx, item);
            if (same) {
                found = true;
                break;
            }
        }
        if (!found) {
            const unshift = JS_GetPropertyStr(ctx, ch, "unshift");
            if (JS_IsFunction(ctx, unshift)) {
                let uargs: [1]JSValue = [dt];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, unshift, ch, 1, &uargs)));
            }
            JS_FreeValue(ctx, unshift);
        }
    }
    JS_FreeValue(ctx, ch);
}

@c fn qjs_de_impl_create_html_doc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const holder = unsafe { func_data[0] };
    const global = unsafe { func_data[1] };
    const impl_owner_map = unsafe { func_data[2] };
    const owner_doc = deWeakMapGet(ctx, impl_owner_map, this_val);
    if (!deIsObj(owner_doc)) {
        JS_FreeValue(ctx, owner_doc);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    defer JS_FreeValue(ctx, owner_doc);
    const orig = JS_GetPropertyStr(ctx, holder, "fn");
    defer JS_FreeValue(ctx, orig);
    if (!JS_IsFunction(ctx, orig)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const doc = JS_Call(ctx, orig, this_val, argc, argv);
    if (jsIsException(doc)) return doc;
    if (deIsObj(doc)) {
        * = JS_SetPropertyStr(ctx, doc, "_isHtml", jsBool(true));
        * = JS_SetPropertyStr(ctx, doc, "_cookieAverse", jsBool(true));
        * = JS_SetPropertyStr(ctx, doc, "_createElementNs", jsNewString(ctx, DE_HTML_NS));
        * = JS_SetPropertyStr(ctx, doc, "_contentType", jsNewString(ctx, "text/html"));
        deDefineValuePropSafe(ctx, global, doc, "location", jsNull(), false, true, false);

        const raw_body = JS_GetPropertyStr(ctx, doc, "body");
        const cached_body = if (jsToBool(ctx, raw_body)) deCallUpgradeElement(ctx, global, raw_body) else jsNull();
        JS_FreeValue(ctx, raw_body);

        const raw_head = JS_GetPropertyStr(ctx, doc, "head");
        const cached_head = if (jsToBool(ctx, raw_head)) deCallUpgradeElement(ctx, global, raw_head) else jsNull();
        JS_FreeValue(ctx, raw_head);

        const raw_de = JS_GetPropertyStr(ctx, doc, "documentElement");
        const cached_de = if (jsToBool(ctx, raw_de)) deCallUpgradeElement(ctx, global, raw_de) else jsNull();

        if (deIsObj(cached_de)) {
            deSetOwnerDoc(ctx, global, cached_de, doc);
            deSetParentNode(ctx, global, cached_de, doc);
            const ch = JS_GetPropertyStr(ctx, doc, "_children");
            if (JS_IsArray(ch)) {
                let found = false;
                const len_v = JS_GetPropertyStr(ctx, ch, "length");
                let clen: i32 = 0;
                * = JS_ToInt32(ctx, &clen, len_v);
                JS_FreeValue(ctx, len_v);
                let ci: i32 = 0;
                while (ci < clen) : (ci += 1) {
                    const item = JS_GetPropertyUint32(ctx, ch, @as(u32, @intCast(ci)));
                    if (deSameObj(item, cached_de)) {
                        found = true;
                        JS_FreeValue(ctx, item);
                        break;
                    } else if (deIsObj(raw_de) && deSameObj(item, raw_de)) {
                        * = JS_SetPropertyUint32(ctx, ch, @as(u32, @intCast(ci)), JS_DupValue(ctx, cached_de));
                        found = true;
                        JS_FreeValue(ctx, item);
                        break;
                    }
                    JS_FreeValue(ctx, item);
                }
                if (!found) {
                    const push_fn = JS_GetPropertyStr(ctx, ch, "push");
                    if (JS_IsFunction(ctx, push_fn)) {
                        let pargs: [1]JSValue = [cached_de];
                        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, push_fn, ch, 1, &pargs)));
                    }
                    JS_FreeValue(ctx, push_fn);
                }
            } else {
                const new_ch = JS_NewArray(ctx);
                * = JS_SetPropertyUint32(ctx, new_ch, 0, JS_DupValue(ctx, cached_de));
                * = JS_SetPropertyStr(ctx, doc, "_children", new_ch);
            }
            JS_FreeValue(ctx, ch);

            const de_state = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, de_state, "removed", jsBool(false));
            let gdata: [3]JSValue = [global, cached_de, de_state];
            const de_get = JS_NewCFunctionData2(ctx, qjs_de_html_doc_el_get, "get documentElement", 0, 0, 3, &gdata);
            deDefineGetSet(ctx, doc, "documentElement", de_get, jsUndefined(), JS_PROP_CONFIGURABLE);

            const orig_rm = JS_GetPropertyStr(ctx, cached_de, "remove");
            let rdata: [2]JSValue = [de_state, orig_rm];
            const rm_fn = JS_NewCFunctionData2(ctx, qjs_de_html_doc_el_remove, "remove", 0, 0, 2, &rdata);
            * = JS_SetPropertyStr(ctx, cached_de, "remove", rm_fn);
            JS_FreeValue(ctx, orig_rm);
            JS_FreeValue(ctx, de_state);
        }
        JS_FreeValue(ctx, raw_de);

        if (deIsObj(cached_head)) {
            deSetOwnerDoc(ctx, global, cached_head, doc);
            deSetParentNode(ctx, global, cached_head, if (deIsObj(cached_de)) cached_de else doc);
            deDefineValuePropSafe(ctx, global, doc, "head", cached_head, false, true, false);
            deSetSubtreeOwner(ctx, global, cached_head, doc);
        }

        if (deIsObj(cached_body)) {
            deSetOwnerDoc(ctx, global, cached_body, doc);
            deSetParentNode(ctx, global, cached_body, if (deIsObj(cached_de)) cached_de else doc);
        }

        const bstate = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, bstate, "cachedBody", JS_DupValue(ctx, cached_body));
        let bdata: [2]JSValue = [global, bstate];
        const bget = JS_NewCFunctionData2(ctx, qjs_de_html_doc_body_get, "get body", 0, 0, 2, &bdata);
        const bset = JS_NewCFunctionData2(ctx, qjs_de_html_doc_body_set, "set body", 1, 0, 2, &bdata);
        deDefineGetSet(ctx, doc, "body", bget, bset, JS_PROP_CONFIGURABLE);
        JS_FreeValue(ctx, bstate);

        const orig_ce = JS_GetPropertyStr(ctx, doc, "createElement");
        if (JS_IsFunction(ctx, orig_ce)) {
            let cedata: [2]JSValue = [orig_ce, global];
            const ce_fn = JS_NewCFunctionData2(ctx, qjs_de_html_doc_create_element, "createElement", 1, 0, 2, &cedata);
            * = JS_SetPropertyStr(ctx, doc, "createElement", ce_fn);
        }
        JS_FreeValue(ctx, orig_ce);

        const walk_root = if (deIsObj(cached_de)) cached_de else if (deIsObj(cached_body)) cached_body else doc;
        let iddata: [2]JSValue = [global, walk_root];
        const gebi = JS_NewCFunctionData2(ctx, qjs_de_html_doc_get_elem_by_id, "getElementById", 1, 0, 2, &iddata);
        * = JS_SetPropertyStr(ctx, doc, "getElementById", gebi);

        JS_FreeValue(ctx, cached_body);
        JS_FreeValue(ctx, cached_head);
        JS_FreeValue(ctx, cached_de);

        const dt = JS_GetPropertyStr(ctx, doc, "doctype");
        deAttachDoctype(ctx, global, doc, dt);
        JS_FreeValue(ctx, dt);
    }
    if (deIsObj(doc)) {
        const rs = jsNewString(ctx, "complete");
        deDefineValuePropSafe(ctx, global, doc, "readyState", rs, true, true, false);
        JS_FreeValue(ctx, rs);
        webidlBindReceiverRealmProtoWithMark(ctx, doc, owner_doc, "Document");
    }
    return doc;
}

@c fn qjs_de_impl_create_doc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const create_html_doc = unsafe { func_data[0] };
    const doc_proto = unsafe { func_data[1] };
    const global = unsafe { func_data[2] };
    const impl_owner_map = unsafe { func_data[3] };
    const owner_doc = deWeakMapGet(ctx, impl_owner_map, this_val);
    if (!deIsObj(owner_doc)) {
        JS_FreeValue(ctx, owner_doc);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    defer JS_FreeValue(ctx, owner_doc);
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createDocument' on 'DOMImplementation': 2 arguments required.");
    }

    const ns_arg = deGetArg(argc, argv, 0);
    const qn_arg = deGetArg(argc, argv, 1);
    const dt_arg = deGetArg(argc, argv, 2);

    const has_dt = argc >= 3 && !jsIsNull(dt_arg) && !jsIsUndefined(dt_arg);
    if (has_dt) {
        if (!deIsObj(dt_arg)) {
            return webidlThrowTypeError(ctx, "Failed to execute 'createDocument' on 'DOMImplementation': parameter 3 is not of type 'DocumentType'.");
        }
        let is_dt = false;
        let checked_proto = false;
        const dt_ctor = deGetGlobalOrFallback(ctx, global, "DocumentType");
        if (deIsObj(dt_ctor) || JS_IsFunction(ctx, dt_ctor)) {
            const dt_proto = JS_GetPropertyStr(ctx, dt_ctor, "prototype");
            if (deIsObj(dt_proto)) {
                checked_proto = true;
                is_dt = deIsInstanceOf(ctx, dt_proto, dt_arg);
            }
            JS_FreeValue(ctx, dt_proto);
        }
        JS_FreeValue(ctx, dt_ctor);
        if (!is_dt) {
            const nt_v = JS_GetPropertyStr(ctx, dt_arg, "nodeType");
            let nt: i32 = 0;
            if (JS_ToInt32(ctx, &nt, nt_v) == 0 && nt == 10) {
                is_dt = true;
            }
            JS_FreeValue(ctx, nt_v);
        }
        * = checked_proto;
        if (!is_dt) {
            return webidlThrowTypeError(ctx, "Failed to execute 'createDocument' on 'DOMImplementation': parameter 3 is not of type 'DocumentType'.");
        }
    }

    const arena = std.heap.c_allocator;
    let ns_slice: []u8 = de_empty_u8[0..0];
    let has_ns = false;
    if (!jsIsUndefined(ns_arg) && !jsIsNull(ns_arg)) {
        const s = deToOwnedSlice(ctx, arena, ns_arg) catch return jsException();
        if (s.len > 0) {
            ns_slice = s;
            has_ns = true;
        } else {
            unsafe { arena.free(s); }
        }
    }
    defer if (has_ns) unsafe { arena.free(ns_slice); }

    let qn_s: []u8 = de_empty_u8[0..0];
    let has_qn = false;
    if (!jsIsNull(qn_arg)) {
        const s = deToOwnedSlice(ctx, arena, qn_arg) catch return jsException();
        if (s.len > 0) {
            qn_s = s;
            has_qn = true;
        } else {
            unsafe { arena.free(s); }
        }
    }
    defer if (has_qn) unsafe { arena.free(qn_s); }

    let doc = jsUndefined();
    if (JS_IsFunction(ctx, create_html_doc)) {
        const empty_s = jsNewString(ctx, "");
        let args: [1]JSValue = [empty_s];
        doc = JS_Call(ctx, create_html_doc, this_val, 1, &args);
        JS_FreeValue(ctx, empty_s);
        if (jsIsException(doc)) return doc;
    } else {
        doc = deObjectCreate(ctx, global, doc_proto);
    }

    if (deIsObj(doc)) {
        const init_ch = JS_GetPropertyStr(ctx, doc, "_children");
        if (!JS_IsArray(init_ch)) {
            * = JS_SetPropertyStr(ctx, doc, "_children", JS_NewArray(ctx));
        }
        JS_FreeValue(ctx, init_ch);

        const de = JS_GetPropertyStr(ctx, doc, "documentElement");
        if (deIsObj(de)) {
            const rm = JS_GetPropertyStr(ctx, de, "remove");
            if (JS_IsFunction(ctx, rm)) {
                let empty: [0]JSValue = [];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, rm, de, 0, &empty)));
            }
            JS_FreeValue(ctx, rm);
        }
        JS_FreeValue(ctx, de);

        const ch = JS_GetPropertyStr(ctx, doc, "_children");
        if (JS_IsArray(ch)) {
            * = JS_SetPropertyStr(ctx, ch, "length", jsInt(0));
        } else {
            * = JS_SetPropertyStr(ctx, doc, "_children", JS_NewArray(ctx));
        }
        JS_FreeValue(ctx, ch);

        const rm_child = JS_GetPropertyStr(ctx, doc, "removeChild");
        if (JS_IsFunction(ctx, rm_child)) {
            let rm_guard: i32 = 0;
            while (rm_guard < 64) : (rm_guard += 1) {
                const fc = JS_GetPropertyStr(ctx, doc, "firstChild");
                if (!deIsObj(fc)) {
                    JS_FreeValue(ctx, fc);
                    break;
                }
                let rargs: [1]JSValue = [fc];
                const rr = JS_Call(ctx, rm_child, doc, 1, &rargs);
                if (jsIsException(rr)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                    JS_FreeValue(ctx, fc);
                    break;
                }
                JS_FreeValue(ctx, rr);
                const fc2 = JS_GetPropertyStr(ctx, doc, "firstChild");
                const same = deSameObj(fc2, fc);
                JS_FreeValue(ctx, fc2);
                JS_FreeValue(ctx, fc);
                if (same) break;
            }
        }
        JS_FreeValue(ctx, rm_child);

        deDefineValuePropSafe(ctx, global, doc, "head", jsNull(), true, true, false);
        deDefineValuePropSafe(ctx, global, doc, "body", jsNull(), true, true, false);

        const is_html_ns = has_ns && std.mem.eql(u8, ns_slice, DE_HTML_NS);
        const is_svg_ns = has_ns && std.mem.eql(u8, ns_slice, DE_SVG_NS);
        * = JS_SetPropertyStr(ctx, doc, "_isHtml", jsBool(false));
        * = JS_SetPropertyStr(ctx, doc, "_isJsDocument", jsBool(true));
        * = JS_SetPropertyStr(ctx, doc, "_cookieAverse", jsBool(true));
        if (is_html_ns) {
            * = JS_SetPropertyStr(ctx, doc, "_createElementNs", jsNewString(ctx, DE_HTML_NS));
        } else {
            * = JS_SetPropertyStr(ctx, doc, "_createElementNs", jsNull());
        }

        const ct_str: []const u8 = if (is_html_ns) "application/xhtml+xml" else if (is_svg_ns) "image/svg+xml" else "application/xml";
        const ct_js = jsNewString(ctx, ct_str);
        * = JS_SetPropertyStr(ctx, doc, "_contentType", JS_DupValue(ctx, ct_js));
        deDefineValuePropSafe(ctx, global, doc, "contentType", ct_js, true, true, false);
        JS_FreeValue(ctx, ct_js);

        let root_el = jsNull();
        if (has_qn) {
            let native_ns = JS_GetPropertyStr(ctx, global, "__capsurf_native_createElementNS");
            if (!JS_IsFunction(ctx, native_ns)) {
                JS_FreeValue(ctx, native_ns);
                native_ns = JS_GetPropertyStr(ctx, doc, "createElementNS");
            }
            if (JS_IsFunction(ctx, native_ns)) {
                const ns_js = if (has_ns) jsNewString(ctx, ns_slice) else jsNull();
                const qn_js = jsNewString(ctx, qn_s);
                let cargs: [2]JSValue = [ns_js, qn_js];
                JS_FreeValue(ctx, root_el);
                root_el = JS_Call(ctx, native_ns, doc, 2, &cargs);
                JS_FreeValue(ctx, ns_js);
                if (jsIsException(root_el)) {
                    JS_FreeValue(ctx, qn_js);
                    JS_FreeValue(ctx, native_ns);
                    JS_FreeValue(ctx, doc);
                    return root_el;
                }
                if (deIsObj(root_el)) {
                    deSetOwnerDoc(ctx, global, root_el, doc);
                    if (is_html_ns) {
                        * = JS_SetPropertyStr(ctx, root_el, "_xmlOwned", jsBool(true));
                        * = JS_SetPropertyStr(ctx, root_el, "_viaNS", jsBool(true));
                        * = JS_SetPropertyStr(ctx, root_el, "_namespaceURI", jsNewString(ctx, DE_HTML_NS));
                        * = JS_SetPropertyStr(ctx, root_el, "_qname", JS_DupValue(ctx, qn_js));
                    }
                }
                JS_FreeValue(ctx, qn_js);
            }
            JS_FreeValue(ctx, native_ns);
        }

        if (has_dt) {
            deAttachDoctype(ctx, global, doc, dt_arg);
        } else {
            * = JS_SetPropertyStr(ctx, doc, "_doctype", jsNull());
        }
        if (deIsObj(root_el)) {
            const ac = JS_GetPropertyStr(ctx, doc, "appendChild");
            if (JS_IsFunction(ctx, ac)) {
                let aargs: [1]JSValue = [root_el];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, ac, doc, 1, &aargs)));
            }
            JS_FreeValue(ctx, ac);
        }
        const de_atom = JS_NewAtom(ctx, "documentElement");
        * = JS_DeleteProperty(ctx, doc, de_atom, 0);
        JS_FreeAtom(ctx, de_atom);
        JS_FreeValue(ctx, root_el);
        const xml_ctor_cd = deGetGlobalOrFallback(ctx, global, "XMLDocument");
        if (deIsObj(xml_ctor_cd) || JS_IsFunction(ctx, xml_ctor_cd)) {
            const xml_proto_cd = JS_GetPropertyStr(ctx, xml_ctor_cd, "prototype");
            if (deIsObj(xml_proto_cd)) {
                const spr = JS_SetPrototype(ctx, doc, xml_proto_cd);
                if (spr < 0) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                }
            }
            JS_FreeValue(ctx, xml_proto_cd);
        }
        JS_FreeValue(ctx, xml_ctor_cd);
        webidlBindReceiverRealmProtoWithMark(ctx, doc, owner_doc, "XMLDocument");
    }
    return doc;
}

@c fn qjs_de_impl_create_doctype(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = unsafe { func_data[0] };
    const impl_owner_map = unsafe { func_data[1] };
    const owner_doc = deWeakMapGet(ctx, impl_owner_map, this_val);
    if (!deIsObj(owner_doc)) {
        JS_FreeValue(ctx, owner_doc);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    defer JS_FreeValue(ctx, owner_doc);
    if (argc < 3) {
        return webidlThrowTypeError(ctx, "Failed to execute 'createDocumentType' on 'DOMImplementation': 3 arguments required.");
    }

    const arena = std.heap.c_allocator;
    const qn_v = deGetArg(argc, argv, 0);
    const pid_v = deGetArg(argc, argv, 1);
    const sid_v = deGetArg(argc, argv, 2);

    const qn_s = deToOwnedSlice(ctx, arena, qn_v) catch return jsException();
    defer if (qn_s.len > 0) unsafe { arena.free(qn_s); }
    const pid_s = deToOwnedSlice(ctx, arena, pid_v) catch return jsException();
    defer if (pid_s.len > 0) unsafe { arena.free(pid_s); }
    const sid_s = deToOwnedSlice(ctx, arena, sid_v) catch return jsException();
    defer if (sid_s.len > 0) unsafe { arena.free(sid_s); }

    for (ch of qn_s) {
        if (ch == 0 || ch == '>' || ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0c) {
            return deThrowDomEx(ctx, "Failed to execute 'createDocumentType' on 'DOMImplementation': The qualified name provided contains an invalid character.", "InvalidCharacterError");
        }
    }

    let proto = jsNull();
    const dt_ctor = deGetGlobalOrFallback(ctx, global, "DocumentType");
    if (deIsObj(dt_ctor) || JS_IsFunction(ctx, dt_ctor)) {
        proto = JS_GetPropertyStr(ctx, dt_ctor, "prototype");
    }
    JS_FreeValue(ctx, dt_ctor);
    if (!deIsObj(proto)) {
        JS_FreeValue(ctx, proto);
        const n_ctor = deGetGlobalOrFallback(ctx, global, "Node");
        if (deIsObj(n_ctor) || JS_IsFunction(ctx, n_ctor)) {
            proto = JS_GetPropertyStr(ctx, n_ctor, "prototype");
        }
        JS_FreeValue(ctx, n_ctor);
    }
    const dt = if (deIsObj(proto)) deObjectCreate(ctx, global, proto) else JS_NewObject(ctx);
    JS_FreeValue(ctx, proto);

    * = JS_DefinePropertyValueStr(ctx, dt, "nodeType", jsInt(10), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, dt, "nodeName", jsNewString(ctx, qn_s), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, dt, "_dtName", jsNewString(ctx, qn_s), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, dt, "_dtPublicId", jsNewString(ctx, pid_s), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, dt, "_dtSystemId", jsNewString(ctx, sid_s), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, dt, "ownerDocument", JS_DupValue(ctx, owner_doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    * = JS_DefinePropertyValueStr(ctx, dt, "parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);

    webidlBindReceiverRealmProto(ctx, dt, owner_doc, "DocumentType");
    return dt;
}

@c fn qjs_de_impl_has_feature(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const impl_owner_map = unsafe { func_data[0] };
    const owner_doc = deWeakMapGet(ctx, impl_owner_map, this_val);
    if (!deIsObj(owner_doc)) {
        JS_FreeValue(ctx, owner_doc);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    JS_FreeValue(ctx, owner_doc);
    return jsBool(true);
}

@c fn qjs_de_dom_impl_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_de_doc_implementation_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!deRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const orig_get = unsafe { func_data[0] };
    const impl_cache = unsafe { func_data[1] };
    const impl_proto = unsafe { func_data[2] };
    const impl_owner_map = unsafe { func_data[3] };
    const chd_holder = unsafe { func_data[4] };

    const cached = deWeakMapGet(ctx, impl_cache, this_val);
    if (jsToBool(ctx, cached)) return cached;
    JS_FreeValue(ctx, cached);

    let empty: [0]JSValue = [];
    const impl_obj = JS_Call(ctx, orig_get, this_val, 0, &empty);
    if (jsIsException(impl_obj)) return impl_obj;
    if (!deIsObj(impl_obj)) return impl_obj;

    const chd = JS_GetPropertyStr(ctx, impl_obj, "createHTMLDocument");
    if (JS_IsFunction(ctx, chd)) {
        const cur_fn = JS_GetPropertyStr(ctx, chd_holder, "fn");
        if (!JS_IsFunction(ctx, cur_fn)) {
            * = JS_SetPropertyStr(ctx, chd_holder, "fn", JS_DupValue(ctx, chd));
        }
        JS_FreeValue(ctx, cur_fn);
        const atom_chd = JS_NewAtom(ctx, "createHTMLDocument");
        * = JS_DeleteProperty(ctx, impl_obj, atom_chd, 0);
        JS_FreeAtom(ctx, atom_chd);
    }
    JS_FreeValue(ctx, chd);

    if (deIsObj(impl_proto)) {
        * = JS_SetPrototype(ctx, impl_obj, impl_proto);
    }
    * = JS_DefinePropertyValueStr(ctx, impl_obj, "__capsurfXmlPatched", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);

    deWeakMapSet(ctx, impl_owner_map, impl_obj, this_val);
    deWeakMapSet(ctx, impl_cache, this_val, impl_obj);
    return impl_obj;
}

// ============================================================================
// Section 13: markAllShimBuiltinsNative
// ============================================================================

fn deMarkObjMembers(ctx: *JSContext, global: JSValue, visited: JSValue, mark_fn: JSValue, native_map: JSValue, obj: JSValue) {
    if (!deIsObj(obj) && !JS_IsFunction(ctx, obj)) return;
    if (deWeakSetHas(ctx, visited, obj)) return;
    deWeakSetAdd(ctx, visited, obj);

    const obj_ctor = deGetGlobalOrFallback(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    if (!deIsObj(obj_ctor) && !JS_IsFunction(ctx, obj_ctor)) return;
    const gopn = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyNames");
    const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
    defer JS_FreeValue(ctx, gopn);
    defer JS_FreeValue(ctx, gopd);
    if (!JS_IsFunction(ctx, gopn) || !JS_IsFunction(ctx, gopd)) return;

    let nargs: [1]JSValue = [obj];
    const keys = deClearException(ctx, JS_Call(ctx, gopn, obj_ctor, 1, &nargs));
    defer JS_FreeValue(ctx, keys);
    if (!deIsObj(keys)) return;

    const has_fn = if (deIsObj(native_map)) JS_GetPropertyStr(ctx, native_map, "has") else jsUndefined();
    defer JS_FreeValue(ctx, has_fn);

    const arena = std.heap.c_allocator;
    const klen = deGetArrayLen(ctx, keys);
    let i: i32 = 0;
    while (i < klen) : (i += 1) {
        const k_js = JS_GetPropertyUint32(ctx, keys, @as(u32, i));
        const k = deToOwnedSlice(ctx, arena, k_js) catch {
            JS_FreeValue(ctx, k_js);
            continue;
        };
        if (std.mem.eql(u8, k, "constructor") ||
            std.mem.eql(u8, k, "prototype") ||
            std.mem.eql(u8, k, "__proto__") ||
            deStartsWith(k, "__capsurf_")) {
            unsafe { arena.free(k); }
            JS_FreeValue(ctx, k_js);
            continue;
        }

        let dargs: [2]JSValue = [obj, k_js];
        const desc = deClearException(ctx, JS_Call(ctx, gopd, obj_ctor, 2, &dargs));
        if (deIsObj(desc)) {
            const val = JS_GetPropertyStr(ctx, desc, "value");
            if (JS_IsFunction(ctx, val)) {
                let is_marked = false;
                if (JS_IsFunction(ctx, has_fn)) {
                    let hargs: [1]JSValue = [val];
                    const hr = deClearException(ctx, JS_Call(ctx, has_fn, native_map, 1, &hargs));
                    is_marked = jsToBool(ctx, hr);
                    JS_FreeValue(ctx, hr);
                }
                if (!is_marked) {
                    let margs: [2]JSValue = [val, k_js];
                    JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, mark_fn, jsUndefined(), 2, &margs)));
                }
                const vp = JS_GetPropertyStr(ctx, val, "prototype");
                if (deIsObj(vp)) {
                    deMarkObjMembers(ctx, global, visited, mark_fn, native_map, vp);
                }
                JS_FreeValue(ctx, vp);
            }
            JS_FreeValue(ctx, val);

            const getter = JS_GetPropertyStr(ctx, desc, "get");
            if (JS_IsFunction(ctx, getter)) {
                let is_marked = false;
                if (JS_IsFunction(ctx, has_fn)) {
                    let hargs: [1]JSValue = [getter];
                    const hr = deClearException(ctx, JS_Call(ctx, has_fn, native_map, 1, &hargs));
                    is_marked = jsToBool(ctx, hr);
                    JS_FreeValue(ctx, hr);
                }
                if (!is_marked) {
                    const gname = std.fmt.allocPrint(arena, "get {s}", .{k}) catch "";
                    if (gname.len > 0) {
                        const gn_js = jsNewString(ctx, gname);
                        let margs: [2]JSValue = [getter, gn_js];
                        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, mark_fn, jsUndefined(), 2, &margs)));
                        JS_FreeValue(ctx, gn_js);
                        unsafe { arena.free(gname); }
                    }
                }
            }
            JS_FreeValue(ctx, getter);

            const setter = JS_GetPropertyStr(ctx, desc, "set");
            if (JS_IsFunction(ctx, setter)) {
                let is_marked = false;
                if (JS_IsFunction(ctx, has_fn)) {
                    let hargs: [1]JSValue = [setter];
                    const hr = deClearException(ctx, JS_Call(ctx, has_fn, native_map, 1, &hargs));
                    is_marked = jsToBool(ctx, hr);
                    JS_FreeValue(ctx, hr);
                }
                if (!is_marked) {
                    const sname = std.fmt.allocPrint(arena, "set {s}", .{k}) catch "";
                    if (sname.len > 0) {
                        const sn_js = jsNewString(ctx, sname);
                        let margs: [2]JSValue = [setter, sn_js];
                        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, mark_fn, jsUndefined(), 2, &margs)));
                        JS_FreeValue(ctx, sn_js);
                        unsafe { arena.free(sname); }
                    }
                }
            }
            JS_FreeValue(ctx, setter);
        }
        JS_FreeValue(ctx, desc);
        unsafe { arena.free(k); }
        JS_FreeValue(ctx, k_js);
    }
}

fn deMarkAllShimBuiltinsNative(ctx: *JSContext, global: JSValue) {
    let mark_fn = JS_GetPropertyStr(ctx, global, "__capsurf_markNative");
    if (!JS_IsFunction(ctx, mark_fn)) {
        JS_FreeValue(ctx, mark_fn);
        mark_fn = JS_GetPropertyStr(ctx, global, "markNative");
    }
    if (!JS_IsFunction(ctx, mark_fn)) {
        JS_FreeValue(ctx, mark_fn);
        const gt = JS_GetGlobalObject(ctx);
        mark_fn = JS_GetPropertyStr(ctx, gt, "__capsurf_markNative");
        JS_FreeValue(ctx, gt);
    }
    defer JS_FreeValue(ctx, mark_fn);
    if (!JS_IsFunction(ctx, mark_fn)) return;

    const native_map = deGetGlobalOrFallback(ctx, global, "__capsurf_nativeFunctionNames");
    defer JS_FreeValue(ctx, native_map);

    const visited = deNewWeakSet(ctx, global);
    defer JS_FreeValue(ctx, visited);

    deMarkObjMembers(ctx, global, visited, mark_fn, native_map, global);

    const gt = JS_GetGlobalObject(ctx);
    if (deIsObj(gt) && !deSameObj(gt, global)) {
        deMarkObjMembers(ctx, global, visited, mark_fn, native_map, gt);
    }
    JS_FreeValue(ctx, gt);

    const win = JS_GetPropertyStr(ctx, global, "window");
    if (deIsObj(win) && !deSameObj(win, global)) {
        deMarkObjMembers(ctx, global, visited, mark_fn, native_map, win);
    }
    JS_FreeValue(ctx, win);

    const gdoc = JS_GetPropertyStr(ctx, global, "document");
    if (deIsObj(gdoc)) {
        deMarkObjMembers(ctx, global, visited, mark_fn, native_map, gdoc);
        const dp = JS_GetPrototype(ctx, gdoc);
        if (deIsObj(dp)) {
            deMarkObjMembers(ctx, global, visited, mark_fn, native_map, dp);
        }
        JS_FreeValue(ctx, dp);
    }
    JS_FreeValue(ctx, gdoc);

    const ctor_names: [4][:0]const u8 = ["Node", "Element", "HTMLElement", "EventTarget"];
    let ci: usize = 0;
    while (ci < ctor_names.len) : (ci += 1) {
        const ctor_v = deGetGlobalOrFallback(ctx, global, ctor_names[ci].ptr);
        if (deIsObj(ctor_v) || JS_IsFunction(ctx, ctor_v)) {
            const p = JS_GetPropertyStr(ctx, ctor_v, "prototype");
            if (deIsObj(p)) {
                deMarkObjMembers(ctx, global, visited, mark_fn, native_map, p);
            }
            JS_FreeValue(ctx, p);
        }
        JS_FreeValue(ctx, ctor_v);
    }
}

// ============================================================================
// Section 14: Main Installation & Entry Point
// ============================================================================

fn deInstallDocProtoExtensions(ctx: *JSContext, global: JSValue, doc_proto: JSValue, gdoc: JSValue, up_set: JSValue) {
    // createComment
    const orig_cc = JS_GetPropertyStr(ctx, doc_proto, "createComment");
    if (JS_IsFunction(ctx, orig_cc)) {
        let ccdata: [2]JSValue = [orig_cc, global];
        const cc_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_comment, "createComment", 1, 0, 2, &ccdata);
        deMarkNative(ctx, global, cc_fn, "createComment");
        * = JS_SetPropertyStr(ctx, doc_proto, "createComment", JS_DupValue(ctx, cc_fn));
        * = JS_SetPropertyStr(ctx, global, "__capsurf_native_createComment", cc_fn);
    }
    JS_FreeValue(ctx, orig_cc);

    // createEvent
    let ce_data: [1]JSValue = [global];
    const cev_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_event, "createEvent", 1, 0, 1, &ce_data);
    deMarkNative(ctx, global, cev_fn, "createEvent");
    * = JS_SetPropertyStr(ctx, doc_proto, "createEvent", cev_fn);

    // createCDATASection
    const cur_cdata = JS_GetPropertyStr(ctx, doc_proto, "createCDATASection");
    if (!JS_IsFunction(ctx, cur_cdata)) {
        const cdata_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_cdata, "createCDATASection", 1, 0, 1, &ce_data);
        deMarkNative(ctx, global, cdata_fn, "createCDATASection");
        * = JS_SetPropertyStr(ctx, doc_proto, "createCDATASection", cdata_fn);
    }
    JS_FreeValue(ctx, cur_cdata);

    // createProcessingInstruction
    const cpi_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_pi, "createProcessingInstruction", 2, 0, 1, &ce_data);
    deMarkNative(ctx, global, cpi_fn, "createProcessingInstruction");
    * = JS_SetPropertyStr(ctx, doc_proto, "createProcessingInstruction", cpi_fn);

    if (deIsObj(gdoc)) {
        const dp_ce = JS_GetPropertyStr(ctx, doc_proto, "createElement");
        * = JS_SetPropertyStr(ctx, gdoc, "createElement", dp_ce);

        const gd_cev = JS_GetPropertyStr(ctx, gdoc, "createEvent");
        if (!JS_IsFunction(ctx, gd_cev)) {
            * = JS_SetPropertyStr(ctx, gdoc, "createEvent", JS_GetPropertyStr(ctx, doc_proto, "createEvent"));
        }
        JS_FreeValue(ctx, gd_cev);

        const gd_cdata = JS_GetPropertyStr(ctx, gdoc, "createCDATASection");
        if (!JS_IsFunction(ctx, gd_cdata)) {
            * = JS_SetPropertyStr(ctx, gdoc, "createCDATASection", JS_GetPropertyStr(ctx, doc_proto, "createCDATASection"));
        }
        JS_FreeValue(ctx, gd_cdata);

        * = JS_SetPropertyStr(ctx, gdoc, "createProcessingInstruction", JS_GetPropertyStr(ctx, doc_proto, "createProcessingInstruction"));
    }

    // createElementNS
    const orig_ce = JS_GetPropertyStr(ctx, doc_proto, "createElement");
    let orig_ns = JS_GetPropertyStr(ctx, doc_proto, "createElementNS");
    if (!JS_IsFunction(ctx, orig_ns)) {
        JS_FreeValue(ctx, orig_ns);
        let fbdata: [2]JSValue = [orig_ce, global];
        orig_ns = JS_NewCFunctionData2(ctx, qjs_de_orig_create_element_ns_fallback, "createElementNS", 2, 0, 2, &fbdata);
    }
    let nsdata: [3]JSValue = [orig_ns, global, up_set];
    const cens_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_element_ns, "createElementNS", 2, 0, 3, &nsdata);
    deMarkNative(ctx, global, cens_fn, "createElementNS");
    * = JS_SetPropertyStr(ctx, doc_proto, "createElementNS", JS_DupValue(ctx, cens_fn));
    * = JS_SetPropertyStr(ctx, global, "__capsurf_native_createElementNS", JS_DupValue(ctx, cens_fn));
    if (deIsObj(gdoc)) {
        * = JS_SetPropertyStr(ctx, gdoc, "createElementNS", cens_fn);
    } else {
        JS_FreeValue(ctx, cens_fn);
    }
    JS_FreeValue(ctx, orig_ns);
    JS_FreeValue(ctx, orig_ce);

    // adoptNode
    const cur_adopt = JS_GetPropertyStr(ctx, doc_proto, "adoptNode");
    if (!JS_IsFunction(ctx, cur_adopt)) {
        const adopt_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_adopt_node, "adoptNode", 1, 0, 1, &ce_data);
        deMarkNative(ctx, global, adopt_fn, "adoptNode");
        * = JS_SetPropertyStr(ctx, doc_proto, "adoptNode", JS_DupValue(ctx, adopt_fn));
        if (deIsObj(gdoc)) {
            const gd_adopt = JS_GetPropertyStr(ctx, gdoc, "adoptNode");
            if (!jsToBool(ctx, gd_adopt)) {
                * = JS_SetPropertyStr(ctx, gdoc, "adoptNode", JS_DupValue(ctx, adopt_fn));
            }
            JS_FreeValue(ctx, gd_adopt);
        }
        JS_FreeValue(ctx, adopt_fn);
    }
    JS_FreeValue(ctx, cur_adopt);

    // getElementById
    const orig_gebi = JS_GetPropertyStr(ctx, doc_proto, "getElementById");
    if (JS_IsFunction(ctx, orig_gebi)) {
        let gebidata: [2]JSValue = [orig_gebi, global];
        const gebi_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_get_element_by_id, "getElementById", 1, 0, 2, &gebidata);
        deMarkNative(ctx, global, gebi_fn, "getElementById");
        * = JS_SetPropertyStr(ctx, doc_proto, "getElementById", JS_DupValue(ctx, gebi_fn));
        if (deIsObj(gdoc) && deHasOwnProp(ctx, global, gdoc, "getElementById")) {
            * = JS_SetPropertyStr(ctx, gdoc, "getElementById", JS_DupValue(ctx, gebi_fn));
        }
        JS_FreeValue(ctx, gebi_fn);
    }
    JS_FreeValue(ctx, orig_gebi);

    // tagName getter -> undefined
    const tn_get = JS_NewCFunction2(ctx, qjs_de_doc_tagname_get, "get tagName", 0, JS_CFUNC_generic, 0);
    deDefineGetSet(ctx, doc_proto, "tagName", tn_get, jsUndefined(), JS_PROP_CONFIGURABLE);

    // querySelector
    const orig_qs = JS_GetPropertyStr(ctx, doc_proto, "querySelector");
    if (JS_IsFunction(ctx, orig_qs)) {
        let qsdata: [2]JSValue = [orig_qs, global];
        const qs_fn = deWrapSelectorMethod(
            ctx,
            global,
            "wrapQuerySelector",
            JS_NewCFunctionData2(ctx, qjs_de_doc_query_selector, "querySelector", 1, 0, 2, &qsdata),
        );
        deMarkNative(ctx, global, qs_fn, "querySelector");
        * = JS_SetPropertyStr(ctx, doc_proto, "querySelector", qs_fn);
    }
    JS_FreeValue(ctx, orig_qs);

    // querySelectorAll
    const orig_qsa = JS_GetPropertyStr(ctx, doc_proto, "querySelectorAll");
    if (JS_IsFunction(ctx, orig_qsa)) {
        let qsadata: [2]JSValue = [orig_qsa, global];
        const qsa_fn = deWrapSelectorMethod(
            ctx,
            global,
            "wrapQuerySelectorAll",
            JS_NewCFunctionData2(ctx, qjs_de_doc_query_selector_all, "querySelectorAll", 1, 0, 2, &qsadata),
        );
        deMarkNative(ctx, global, qsa_fn, "querySelectorAll");
        * = JS_SetPropertyStr(ctx, doc_proto, "querySelectorAll", qsa_fn);
    }
    JS_FreeValue(ctx, orig_qsa);

    // createRange
    const cr_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_range, "createRange", 0, 0, 1, &ce_data);
    deMarkNative(ctx, global, cr_fn, "createRange");
    * = JS_SetPropertyStr(ctx, doc_proto, "createRange", cr_fn);

    // open, close
    const orig_open = JS_GetPropertyStr(ctx, doc_proto, "open");
    let odata: [1]JSValue = [orig_open];
    const open_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_open, "open", 0, 0, 1, &odata);
    deMarkNative(ctx, global, open_fn, "open");
    * = JS_SetPropertyStr(ctx, doc_proto, "open", JS_DupValue(ctx, open_fn));
    JS_FreeValue(ctx, orig_open);

    const orig_close = JS_GetPropertyStr(ctx, doc_proto, "close");
    let cldata: [1]JSValue = [orig_close];
    const close_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_close, "close", 0, 0, 1, &cldata);
    deMarkNative(ctx, global, close_fn, "close");
    * = JS_SetPropertyStr(ctx, doc_proto, "close", JS_DupValue(ctx, close_fn));
    JS_FreeValue(ctx, orig_close);

    if (deIsObj(gdoc)) {
        * = JS_SetPropertyStr(ctx, gdoc, "open", JS_DupValue(ctx, open_fn));
        * = JS_SetPropertyStr(ctx, gdoc, "close", JS_DupValue(ctx, close_fn));
    }

    // write
    const orig_write = JS_GetPropertyStr(ctx, doc_proto, "write");
    if (!jsToBool(ctx, orig_write)) {
        const wstate = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, wstate, "queue", JS_NewArray(ctx));
        * = JS_SetPropertyStr(ctx, wstate, "running", jsBool(false));
        * = JS_SetPropertyStr(ctx, wstate, "inWriter", jsBool(false));
        let wdata: [2]JSValue = [global, wstate];
        const w_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_write_impl, "write", 0, 0, 2, &wdata);
        deMarkNative(ctx, global, w_fn, "write");
        * = JS_SetPropertyStr(ctx, doc_proto, "write", JS_DupValue(ctx, w_fn));
        if (deIsObj(gdoc)) {
            * = JS_SetPropertyStr(ctx, gdoc, "write", w_fn);
        } else {
            JS_FreeValue(ctx, w_fn);
        }
        JS_FreeValue(ctx, wstate);
    } else {
        let wdata: [1]JSValue = [orig_write];
        const w_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_write_wrap, "write", 0, 0, 1, &wdata);
        deMarkNative(ctx, global, w_fn, "write");
        * = JS_SetPropertyStr(ctx, doc_proto, "write", JS_DupValue(ctx, w_fn));
        if (deIsObj(gdoc)) {
            * = JS_SetPropertyStr(ctx, gdoc, "write", w_fn);
        } else {
            JS_FreeValue(ctx, w_fn);
        }
    }
    JS_FreeValue(ctx, orig_write);

    // writeln
    const cur_writeln = JS_GetPropertyStr(ctx, doc_proto, "writeln");
    if (!jsToBool(ctx, cur_writeln)) {
        const wl_fn = JS_NewCFunction2(ctx, qjs_de_doc_writeln, "writeln", 0, JS_CFUNC_generic, 0);
        deMarkNative(ctx, global, wl_fn, "writeln");
        * = JS_SetPropertyStr(ctx, doc_proto, "writeln", JS_DupValue(ctx, wl_fn));
        if (deIsObj(gdoc)) {
            * = JS_SetPropertyStr(ctx, gdoc, "writeln", wl_fn);
        } else {
            JS_FreeValue(ctx, wl_fn);
        }
    }
    JS_FreeValue(ctx, cur_writeln);

    // ParsedDocument.prototype open/close/write/writeln
    const pd_ctor = deGetGlobalOrFallback(ctx, global, "ParsedDocument");
    const pd_proto = if (deIsObj(pd_ctor) || JS_IsFunction(ctx, pd_ctor)) JS_GetPropertyStr(ctx, pd_ctor, "prototype") else jsUndefined();
    if (deIsObj(pd_proto)) {
        const pd_open = JS_GetPropertyStr(ctx, pd_proto, "open");
        if (!jsToBool(ctx, pd_open)) {
            let podata: [1]JSValue = [open_fn];
            const po_fn = JS_NewCFunctionData2(ctx, qjs_de_parsed_doc_open, "open", 0, 0, 1, &podata);
            deMarkNative(ctx, global, po_fn, "open");
            * = JS_SetPropertyStr(ctx, pd_proto, "open", po_fn);
        }
        JS_FreeValue(ctx, pd_open);

        const pd_close = JS_GetPropertyStr(ctx, pd_proto, "close");
        if (!jsToBool(ctx, pd_close)) {
            let pcdata: [1]JSValue = [close_fn];
            const pc_fn = JS_NewCFunctionData2(ctx, qjs_de_parsed_doc_close, "close", 0, 0, 1, &pcdata);
            deMarkNative(ctx, global, pc_fn, "close");
            * = JS_SetPropertyStr(ctx, pd_proto, "close", pc_fn);
        }
        JS_FreeValue(ctx, pd_close);

        const pd_write = JS_GetPropertyStr(ctx, pd_proto, "write");
        if (!jsToBool(ctx, pd_write)) {
            * = JS_SetPropertyStr(ctx, pd_proto, "write", JS_GetPropertyStr(ctx, doc_proto, "write"));
        }
        JS_FreeValue(ctx, pd_write);

        const pd_writeln = JS_GetPropertyStr(ctx, pd_proto, "writeln");
        if (!jsToBool(ctx, pd_writeln)) {
            * = JS_SetPropertyStr(ctx, pd_proto, "writeln", JS_GetPropertyStr(ctx, doc_proto, "writeln"));
        }
        JS_FreeValue(ctx, pd_writeln);

        const orig_pd_ns = JS_GetPropertyStr(ctx, pd_proto, "createElementNS");
        if (JS_IsFunction(ctx, orig_pd_ns)) {
            let pnsdata: [2]JSValue = [orig_pd_ns, global];
            const pns_fn = JS_NewCFunctionData2(ctx, qjs_de_parsed_doc_create_element_ns, "createElementNS", 2, 0, 2, &pnsdata);
            deMarkNative(ctx, global, pns_fn, "createElementNS");
            * = JS_SetPropertyStr(ctx, pd_proto, "createElementNS", pns_fn);
        }
        JS_FreeValue(ctx, orig_pd_ns);
    }
    JS_FreeValue(ctx, open_fn);
    JS_FreeValue(ctx, close_fn);

    // createAttribute, createAttributeNS, createTreeWalker, createNodeIterator, getSelection, getAnimations
    const ca_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_attribute, "createAttribute", 1, 0, 1, &ce_data);
    deMarkNative(ctx, global, ca_fn, "createAttribute");
    * = JS_SetPropertyStr(ctx, doc_proto, "createAttribute", JS_DupValue(ctx, ca_fn));

    const cans_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_attribute_ns, "createAttributeNS", 2, 0, 1, &ce_data);
    deMarkNative(ctx, global, cans_fn, "createAttributeNS");
    * = JS_SetPropertyStr(ctx, doc_proto, "createAttributeNS", JS_DupValue(ctx, cans_fn));

    const ctw_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_tree_walker, "createTreeWalker", 1, 0, 1, &ce_data);
    deMarkNative(ctx, global, ctw_fn, "createTreeWalker");
    * = JS_SetPropertyStr(ctx, doc_proto, "createTreeWalker", JS_DupValue(ctx, ctw_fn));

    const cni_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_node_iterator, "createNodeIterator", 1, 0, 1, &ce_data);
    deMarkNative(ctx, global, cni_fn, "createNodeIterator");
    * = JS_SetPropertyStr(ctx, doc_proto, "createNodeIterator", JS_DupValue(ctx, cni_fn));

    const gs_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_get_selection, "getSelection", 0, 0, 1, &ce_data);
    deMarkNative(ctx, global, gs_fn, "getSelection");
    * = JS_SetPropertyStr(ctx, doc_proto, "getSelection", JS_DupValue(ctx, gs_fn));

    const ga_fn = JS_NewCFunction2(ctx, qjs_de_doc_get_animations, "getAnimations", 0, JS_CFUNC_generic, 0);
    deMarkNative(ctx, global, ga_fn, "getAnimations");
    * = JS_SetPropertyStr(ctx, doc_proto, "getAnimations", JS_DupValue(ctx, ga_fn));

    if (deIsObj(pd_proto)) {
        const pd_fwd_names: [6][:0]const u8 = [
            "createAttribute", "createAttributeNS", "createTreeWalker",
            "createNodeIterator", "getSelection", "getAnimations",
        ];
        const pd_fwd_fns: [6]JSValue = [ca_fn, cans_fn, ctw_fn, cni_fn, gs_fn, ga_fn];
        let pfi: usize = 0;
        while (pfi < 6) : (pfi += 1) {
            const cur_p = JS_GetPropertyStr(ctx, pd_proto, pd_fwd_names[pfi].ptr);
            if (!jsToBool(ctx, cur_p)) {
                * = JS_SetPropertyStr(ctx, pd_proto, pd_fwd_names[pfi].ptr, JS_DupValue(ctx, pd_fwd_fns[pfi]));
            }
            JS_FreeValue(ctx, cur_p);
        }
    }
    JS_FreeValue(ctx, ca_fn);
    JS_FreeValue(ctx, cans_fn);
    JS_FreeValue(ctx, ctw_fn);
    JS_FreeValue(ctx, cni_fn);
    JS_FreeValue(ctx, gs_fn);
    JS_FreeValue(ctx, ga_fn);
    JS_FreeValue(ctx, pd_proto);
    JS_FreeValue(ctx, pd_ctor);

    // hasFocus
    const hf_fn = JS_NewCFunction2(ctx, qjs_de_doc_has_focus, "hasFocus", 0, JS_CFUNC_generic, 0);
    deMarkNative(ctx, global, hf_fn, "hasFocus");
    * = JS_SetPropertyStr(ctx, doc_proto, "hasFocus", JS_DupValue(ctx, hf_fn));
    if (deIsObj(gdoc)) {
        const gd_hf = JS_GetPropertyStr(ctx, gdoc, "hasFocus");
        if (!JS_IsFunction(ctx, gd_hf)) {
            * = JS_SetPropertyStr(ctx, gdoc, "hasFocus", JS_DupValue(ctx, hf_fn));
        }
        JS_FreeValue(ctx, gd_hf);
    }
    JS_FreeValue(ctx, hf_fn);

    // Sync Document.prototype child mutation methods with _children
    const orig_doc_ac = JS_GetPropertyStr(ctx, doc_proto, "appendChild");
    let ac_data: [1]JSValue = [orig_doc_ac];
    const ac_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_append_child, "appendChild", 1, 0, 1, &ac_data);
    deMarkNative(ctx, global, ac_fn, "appendChild");
    * = JS_SetPropertyStr(ctx, doc_proto, "appendChild", ac_fn);
    JS_FreeValue(ctx, orig_doc_ac);

    const orig_doc_rc = JS_GetPropertyStr(ctx, doc_proto, "removeChild");
    let rc_child_data: [1]JSValue = [orig_doc_rc];
    const rc_child_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_remove_child, "removeChild", 1, 0, 1, &rc_child_data);
    deMarkNative(ctx, global, rc_child_fn, "removeChild");
    * = JS_SetPropertyStr(ctx, doc_proto, "removeChild", rc_child_fn);
    JS_FreeValue(ctx, orig_doc_rc);

    const orig_doc_ib = JS_GetPropertyStr(ctx, doc_proto, "insertBefore");
    let ib_data: [1]JSValue = [orig_doc_ib];
    const ib_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_insert_before, "insertBefore", 2, 0, 1, &ib_data);
    deMarkNative(ctx, global, ib_fn, "insertBefore");
    * = JS_SetPropertyStr(ctx, doc_proto, "insertBefore", ib_fn);
    JS_FreeValue(ctx, orig_doc_ib);

    const orig_doc_rep = JS_GetPropertyStr(ctx, doc_proto, "replaceChild");
    let rep_data: [1]JSValue = [orig_doc_rep];
    const rep_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_replace_child, "replaceChild", 2, 0, 1, &rep_data);
    deMarkNative(ctx, global, rep_fn, "replaceChild");
    * = JS_SetPropertyStr(ctx, doc_proto, "replaceChild", rep_fn);
    JS_FreeValue(ctx, orig_doc_rep);

    // append, prepend, replaceChildren
    const ap_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_append, "append", 0, 0, 1, &ce_data);
    deMarkNative(ctx, global, ap_fn, "append");
    * = JS_SetPropertyStr(ctx, doc_proto, "append", ap_fn);

    const pp_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_prepend, "prepend", 0, 0, 1, &ce_data);
    deMarkNative(ctx, global, pp_fn, "prepend");
    * = JS_SetPropertyStr(ctx, doc_proto, "prepend", pp_fn);

    const rc_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_replace_children, "replaceChildren", 0, 0, 1, &ce_data);
    deMarkNative(ctx, global, rc_fn, "replaceChildren");
    * = JS_SetPropertyStr(ctx, doc_proto, "replaceChildren", rc_fn);

    // Document.prototype[Symbol.unscopables] (ParentNode mixin)
    {
        const sym_ctor = JS_GetPropertyStr(ctx, global, "Symbol");
        const unsc_sym = JS_GetPropertyStr(ctx, sym_ctor, "unscopables");
        if (!jsIsUndefined(unsc_sym) && !jsIsNull(unsc_sym)) {
            const unsc_atom = JS_ValueToAtom(ctx, unsc_sym);
            const existing_unsc = JS_GetProperty(ctx, doc_proto, unsc_atom);
            if (existing_unsc.tag == JS_TAG_OBJECT) {
                * = JS_SetPropertyStr(ctx, existing_unsc, "prepend", jsBool(true));
                * = JS_SetPropertyStr(ctx, existing_unsc, "append", jsBool(true));
                * = JS_SetPropertyStr(ctx, existing_unsc, "replaceChildren", jsBool(true));
                * = JS_SetPropertyStr(ctx, existing_unsc, "fullscreen", jsBool(true));
                JS_FreeValue(ctx, existing_unsc);
            } else {
                JS_FreeValue(ctx, existing_unsc);
                const unsc_obj = JS_NewObject(ctx);
                * = JS_SetPrototype(ctx, unsc_obj, jsNull());
                * = JS_SetPropertyStr(ctx, unsc_obj, "prepend", jsBool(true));
                * = JS_SetPropertyStr(ctx, unsc_obj, "append", jsBool(true));
                * = JS_SetPropertyStr(ctx, unsc_obj, "replaceChildren", jsBool(true));
                * = JS_SetPropertyStr(ctx, unsc_obj, "fullscreen", jsBool(true));
                * = JS_DefinePropertyValue(ctx, doc_proto, unsc_atom, unsc_obj, JS_PROP_CONFIGURABLE);
            }
            JS_FreeAtom(ctx, unsc_atom);
        }
        JS_FreeValue(ctx, unsc_sym);
        JS_FreeValue(ctx, sym_ctor);
    }

    // childNodes (cached live NodeList on Document.prototype)
    const cn_desc = deGetOwnPropDesc(ctx, global, doc_proto, "childNodes");
    const cn_orig_get = if (deIsObj(cn_desc)) JS_GetPropertyStr(ctx, cn_desc, "get") else jsNull();
    let cn_data: [1]JSValue = [cn_orig_get];
    const cn_get = JS_NewCFunctionData2(ctx, qjs_de_doc_child_nodes_get, "get childNodes", 0, 0, 1, &cn_data);
    deDefineGetSet(ctx, doc_proto, "childNodes", cn_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeValue(ctx, cn_orig_get);
    JS_FreeValue(ctx, cn_desc);

    // all
    if (!deHasOwnProp(ctx, global, doc_proto, "all")) {
        const all_get = JS_NewCFunctionData2(ctx, qjs_de_doc_all_get, "get all", 0, 0, 1, &ce_data);
        deDefineGetSet(ctx, doc_proto, "all", all_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }

    // customElementRegistry
    if (!deHasOwnProp(ctx, global, doc_proto, "customElementRegistry")) {
        const cer_get = JS_NewCFunction2(ctx, qjs_de_doc_custom_element_registry_get, "get customElementRegistry", 0, JS_CFUNC_generic, 0);
        deDefineGetSet(ctx, doc_proto, "customElementRegistry", cer_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }

    // children, firstElementChild, lastElementChild, childElementCount
    const cur_ch = JS_GetPropertyStr(ctx, doc_proto, "children");
    if (!jsToBool(ctx, cur_ch)) {
        const ch_get = JS_NewCFunctionData2(ctx, qjs_de_doc_children_get, "get children", 0, 0, 1, &ce_data);
        deDefineGetSet(ctx, doc_proto, "children", ch_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }
    JS_FreeValue(ctx, cur_ch);

    const cur_fec = JS_GetPropertyStr(ctx, doc_proto, "firstElementChild");
    if (!jsToBool(ctx, cur_fec)) {
        const fec_get = JS_NewCFunction2(ctx, qjs_de_doc_first_elem_child_get, "get firstElementChild", 0, JS_CFUNC_generic, 0);
        deDefineGetSet(ctx, doc_proto, "firstElementChild", fec_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }
    JS_FreeValue(ctx, cur_fec);

    const cur_lec = JS_GetPropertyStr(ctx, doc_proto, "lastElementChild");
    if (!jsToBool(ctx, cur_lec)) {
        const lec_get = JS_NewCFunction2(ctx, qjs_de_doc_last_elem_child_get, "get lastElementChild", 0, JS_CFUNC_generic, 0);
        deDefineGetSet(ctx, doc_proto, "lastElementChild", lec_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }
    JS_FreeValue(ctx, cur_lec);

    const cur_cec = JS_GetPropertyStr(ctx, doc_proto, "childElementCount");
    if (!jsToBool(ctx, cur_cec)) {
        const cec_get = JS_NewCFunction2(ctx, qjs_de_doc_child_elem_count_get, "get childElementCount", 0, JS_CFUNC_generic, 0);
        deDefineGetSet(ctx, doc_proto, "childElementCount", cec_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }
    JS_FreeValue(ctx, cur_cec);

    // Live collections: images, forms, scripts, embeds, plugins, links, anchors, applets
    const col_names: [8][:0]const u8 = ["images", "forms", "scripts", "embeds", "plugins", "links", "anchors", "applets"];
    const col_magics: [8]i32 = [0, 1, 2, 3, 3, 4, 5, 6];
    let lci: usize = 0;
    while (lci < 8) : (lci += 1) {
        const g = JS_NewCFunctionData2(ctx, qjs_de_live_col_get, col_names[lci].ptr, 0, col_magics[lci], 1, &ce_data);
        deDefineGetSet(ctx, doc_proto, col_names[lci].ptr, g, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }

    // styleSheets
    if (!deHasOwnProp(ctx, global, doc_proto, "styleSheets")) {
        const ss_get = JS_NewCFunctionData2(ctx, qjs_de_doc_stylesheets_get, "get styleSheets", 0, 0, 1, &ce_data);
        deDefineGetSet(ctx, doc_proto, "styleSheets", ss_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }

    // title
    {
        const tdesc = deGetOwnPropDesc(ctx, global, doc_proto, "title");
        let should_def = !deIsObj(tdesc);
        let orig_get = jsUndefined();
        let orig_set = jsUndefined();
        if (deIsObj(tdesc)) {
            const cfg = JS_GetPropertyStr(ctx, tdesc, "configurable");
            if (jsToBool(ctx, cfg)) should_def = true;
            JS_FreeValue(ctx, cfg);
            orig_get = JS_GetPropertyStr(ctx, tdesc, "get");
            orig_set = JS_GetPropertyStr(ctx, tdesc, "set");
        }
        if (should_def) {
            const tstate = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, tstate, "title", jsNewString(ctx, ""));
            let tdata: [3]JSValue = [tstate, orig_get, orig_set];
            const tg = JS_NewCFunctionData2(ctx, qjs_de_doc_title_get, "get title", 0, 0, 3, &tdata);
            const ts = JS_NewCFunctionData2(ctx, qjs_de_doc_title_set, "set title", 1, 0, 3, &tdata);
            deDefineGetSet(ctx, doc_proto, "title", tg, ts, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
            JS_FreeValue(ctx, tstate);
        }
        JS_FreeValue(ctx, orig_get);
        JS_FreeValue(ctx, orig_set);
        JS_FreeValue(ctx, tdesc);
    }

    // timeline
    const tl_get = JS_NewCFunctionData2(ctx, qjs_de_doc_timeline_get, "get timeline", 0, 0, 1, &ce_data);
    deDefineGetSet(ctx, doc_proto, "timeline", tl_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);

    // defaultView
    const dv_get = JS_NewCFunctionData2(ctx, qjs_de_doc_default_view_get, "get defaultView", 0, 0, 1, &ce_data);
    deDefineGetSet(ctx, doc_proto, "defaultView", dv_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);

    // URL & documentURI
    const url_props: [2][:0]const u8 = ["URL", "documentURI"];
    const url_slices: [2][]const u8 = ["URL", "documentURI"];
    let upi: usize = 0;
    while (upi < 2) : (upi += 1) {
        const desc = deGetOwnPropDesc(ctx, global, doc_proto, url_slices[upi]);
        let should_def = !deIsObj(desc);
        let orig_get = jsUndefined();
        let orig_val = jsUndefined();
        if (deIsObj(desc)) {
            const cfg = JS_GetPropertyStr(ctx, desc, "configurable");
            if (jsToBool(ctx, cfg)) should_def = true;
            JS_FreeValue(ctx, cfg);
            orig_get = JS_GetPropertyStr(ctx, desc, "get");
            if (deHasOwnProp(ctx, global, desc, "value")) {
                orig_val = JS_GetPropertyStr(ctx, desc, "value");
            }
        }
        if (should_def) {
            let udata: [3]JSValue = [global, orig_get, orig_val];
            const url_get_name: [:0]const u8 = if (upi == 0) "get URL" else "get documentURI";
            const ug = JS_NewCFunctionData2(ctx, qjs_de_doc_url_get, url_get_name.ptr, 0, @as(i32, upi), 3, &udata);
            deDefineGetSet(ctx, doc_proto, url_props[upi].ptr, ug, jsUndefined(), DE_PROP_C_E);
        }
        JS_FreeValue(ctx, orig_get);
        JS_FreeValue(ctx, orig_val);
        JS_FreeValue(ctx, desc);
    }

    // activeElement (readonly getter per WebIDL)
    const ae_get = JS_NewCFunction2(ctx, qjs_de_doc_active_elem_get, "get activeElement", 0, JS_CFUNC_generic, 0);
    deDefineGetSet(ctx, doc_proto, "activeElement", ae_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);

    // cookie
    const cstate = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, cstate, "docCookie", jsNewString(ctx, ""));
    let cs_data: [1]JSValue = [cstate];
    const clr_fn = JS_NewCFunctionData2(ctx, qjs_de_clear_doc_cookie, "clearDocCookie", 0, 0, 1, &cs_data);
    * = JS_SetPropertyStr(ctx, global, "__capsurf_clear_doc_cookie", JS_DupValue(ctx, clr_fn));
    const gt = JS_GetGlobalObject(ctx);
    if (deIsObj(gt) && !deSameObj(gt, global)) {
        * = JS_SetPropertyStr(ctx, gt, "__capsurf_clear_doc_cookie", JS_DupValue(ctx, clr_fn));
    }
    JS_FreeValue(ctx, gt);
    JS_FreeValue(ctx, clr_fn);

    let ck_data: [2]JSValue = [global, cstate];
    const ck_get = JS_NewCFunctionData2(ctx, qjs_de_doc_cookie_get, "get cookie", 0, 0, 2, &ck_data);
    const ck_set = JS_NewCFunctionData2(ctx, qjs_de_doc_cookie_set, "set cookie", 1, 0, 2, &ck_data);
    deDefineGetSet(ctx, doc_proto, "cookie", ck_get, ck_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeValue(ctx, cstate);

    // XPath evaluate / createExpression / createNSResolver
    const eval_xp = deGetGlobalOrFallback(ctx, global, "evaluateXPath");
    if (!jsIsUndefined(eval_xp)) {
        const ev_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_evaluate, "evaluate", 2, 0, 1, &ce_data);
        deMarkNative(ctx, global, ev_fn, "evaluate");
        * = JS_SetPropertyStr(ctx, doc_proto, "evaluate", ev_fn);

        const cex_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_create_expression, "createExpression", 1, 0, 1, &ce_data);
        deMarkNative(ctx, global, cex_fn, "createExpression");
        * = JS_SetPropertyStr(ctx, doc_proto, "createExpression", cex_fn);

        const cnsr_fn = JS_NewCFunction2(ctx, qjs_de_doc_create_ns_resolver, "createNSResolver", 1, JS_CFUNC_generic, 0);
        deMarkNative(ctx, global, cnsr_fn, "createNSResolver");
        * = JS_SetPropertyStr(ctx, doc_proto, "createNSResolver", cnsr_fn);
    }
    JS_FreeValue(ctx, eval_xp);

    // modelContext
    let mc_data: [2]JSValue = [global, doc_proto];
    const mc_get = JS_NewCFunctionData2(ctx, qjs_de_doc_model_context_get, "get modelContext", 0, 0, 2, &mc_data);
    deDefineGetSet(ctx, doc_proto, "modelContext", mc_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
}

fn deInstallGlobalDocBindings(ctx: *JSContext, global: JSValue, doc_proto: JSValue, gdoc: JSValue) {
    let gdata: [1]JSValue = [global];
    let mc_gdata: [2]JSValue = [global, doc_proto];

    const cur_mc = JS_GetPropertyStr(ctx, gdoc, "modelContext");
    if (!jsToBool(ctx, cur_mc)) {
        const mc_get = JS_NewCFunctionData2(ctx, qjs_de_doc_model_context_get, "get modelContext", 0, 0, 2, &mc_gdata);
        deDefineGetSet(ctx, gdoc, "modelContext", mc_get, jsUndefined(), JS_PROP_CONFIGURABLE);
    }
    JS_FreeValue(ctx, cur_mc);

    const loc_desc = deGetOwnPropDesc(ctx, global, gdoc, "location");
    let loc_cfg = !deIsObj(loc_desc);
    if (deIsObj(loc_desc)) {
        const cfg = JS_GetPropertyStr(ctx, loc_desc, "configurable");
        if (jsToBool(ctx, cfg)) loc_cfg = true;
        JS_FreeValue(ctx, cfg);
    }
    JS_FreeValue(ctx, loc_desc);
    if (loc_cfg) {
        const lg = JS_NewCFunctionData2(ctx, qjs_de_gdoc_location_get, "get location", 0, 0, 1, &gdata);
        const ls = JS_NewCFunctionData2(ctx, qjs_de_gdoc_location_set, "set location", 1, 0, 1, &gdata);
        deDefineGetSet(ctx, gdoc, "location", lg, ls, JS_PROP_ENUMERABLE);
    }

    const cur_cr = JS_GetPropertyStr(ctx, gdoc, "createRange");
    if (!jsToBool(ctx, cur_cr)) {
        * = JS_SetPropertyStr(ctx, gdoc, "createRange", JS_NewCFunctionData2(ctx, qjs_de_gdoc_create_range, "createRange", 0, 0, 1, &gdata));
    }
    JS_FreeValue(ctx, cur_cr);

    const cur_gs = JS_GetPropertyStr(ctx, gdoc, "getSelection");
    if (!jsToBool(ctx, cur_gs)) {
        * = JS_SetPropertyStr(ctx, gdoc, "getSelection", JS_NewCFunctionData2(ctx, qjs_de_gdoc_get_selection, "getSelection", 0, 0, 1, &gdata));
    }
    JS_FreeValue(ctx, cur_gs);

    if (deIsObj(doc_proto)) {
        const cur_efp = JS_GetPropertyStr(ctx, doc_proto, "elementsFromPoint");
        if (!jsToBool(ctx, cur_efp)) {
            const efp_fn = JS_NewCFunction2(ctx, qjs_de_doc_elements_from_point, "elementsFromPoint", 2, JS_CFUNC_generic, 0);
            deMarkNative(ctx, global, efp_fn, "elementsFromPoint");
            * = JS_SetPropertyStr(ctx, doc_proto, "elementsFromPoint", efp_fn);
        }
        JS_FreeValue(ctx, cur_efp);

        const cur_crf = JS_GetPropertyStr(ctx, doc_proto, "caretRangeFromPoint");
        if (!jsToBool(ctx, cur_crf)) {
            const crf_fn = JS_NewCFunctionData2(ctx, qjs_de_doc_caret_range_from_point, "caretRangeFromPoint", 2, 0, 1, &gdata);
            deMarkNative(ctx, global, crf_fn, "caretRangeFromPoint");
            * = JS_SetPropertyStr(ctx, doc_proto, "caretRangeFromPoint", crf_fn);
        }
        JS_FreeValue(ctx, cur_crf);

        const bind_pt_names: [3][:0]const u8 = ["elementFromPoint", "elementsFromPoint", "caretRangeFromPoint"];
        let bpi: usize = 0;
        while (bpi < 3) : (bpi += 1) {
            const gd_m = JS_GetPropertyStr(ctx, gdoc, bind_pt_names[bpi].ptr);
            if (!jsToBool(ctx, gd_m)) {
                const dp_m = JS_GetPropertyStr(ctx, doc_proto, bind_pt_names[bpi].ptr);
                if (JS_IsFunction(ctx, dp_m)) {
                    * = JS_SetPropertyStr(ctx, gdoc, bind_pt_names[bpi].ptr, deBindMethod(ctx, dp_m, gdoc));
                }
                JS_FreeValue(ctx, dp_m);
            }
            JS_FreeValue(ctx, gd_m);
        }

        const eval_xp = deGetGlobalOrFallback(ctx, global, "evaluateXPath");
        if (!jsIsUndefined(eval_xp)) {
            const xp_names: [3][:0]const u8 = ["evaluate", "createExpression", "createNSResolver"];
            let xpi: usize = 0;
            while (xpi < 3) : (xpi += 1) {
                const gd_m = JS_GetPropertyStr(ctx, gdoc, xp_names[xpi].ptr);
                if (!jsToBool(ctx, gd_m)) {
                    const dp_m = JS_GetPropertyStr(ctx, doc_proto, xp_names[xpi].ptr);
                    if (JS_IsFunction(ctx, dp_m)) {
                        * = JS_SetPropertyStr(ctx, gdoc, xp_names[xpi].ptr, deBindMethod(ctx, dp_m, gdoc));
                    }
                    JS_FreeValue(ctx, dp_m);
                }
                JS_FreeValue(ctx, gd_m);
            }
        }
        JS_FreeValue(ctx, eval_xp);
    }

    const pst = deGetGlobalOrFallback(ctx, global, "__capsurf_processSubtreeTemplates");
    if (JS_IsFunction(ctx, pst)) {
        let pargs: [1]JSValue = [gdoc];
        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, pst, jsUndefined(), 1, &pargs)));
    }
    JS_FreeValue(ctx, pst);
}

@c fn installIndexDocExtFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const gt = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, gt);
    const arg0 = deGetArg(argc, argv, 0);
    const global = if (deIsObj(arg0)) JS_DupValue(ctx, arg0) else JS_DupValue(ctx, gt);
    defer JS_FreeValue(ctx, global);

    const gdoc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, gdoc);

    let doc_proto = jsUndefined();
    const doc_ctor = deGetGlobalOrFallback(ctx, global, "Document");
    if (deIsObj(doc_ctor) || JS_IsFunction(ctx, doc_ctor)) {
        doc_proto = JS_GetPropertyStr(ctx, doc_ctor, "prototype");
    }
    JS_FreeValue(ctx, doc_ctor);
    if (!deIsObj(doc_proto) && deIsObj(gdoc)) {
        JS_FreeValue(ctx, doc_proto);
        doc_proto = JS_GetPrototype(ctx, gdoc);
    }
    defer JS_FreeValue(ctx, doc_proto);

    const up_set = JS_GetPropertyStr(ctx, global, "__capsurf_upgradedElementsSet");
    defer JS_FreeValue(ctx, up_set);

    if (deIsObj(doc_proto)) {
        deInstallDocProtoExtensions(ctx, global, doc_proto, gdoc, up_set);
    }

    if (deIsObj(gdoc)) {
        deInstallGlobalDocBindings(ctx, global, doc_proto, gdoc);
    }

    // 14-15 & HTML*Element/HTMLDocument -> native CP (window_page_ops_impl.cp)
    const wpo_fn = JS_GetPropertyStr(ctx, global, "__capsurf_install_window_page_ops");
    if (JS_IsFunction(ctx, wpo_fn)) {
        let empty: [0]JSValue = [];
        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, wpo_fn, jsUndefined(), 0, &empty)));
    }
    JS_FreeValue(ctx, wpo_fn);

    // Editing commands (editing_modelcontext_impl.cp)
    const ed_fn = JS_GetPropertyStr(ctx, global, "__capsurf_installEditingCommands");
    if (JS_IsFunction(ctx, ed_fn)) {
        if (deIsObj(doc_proto)) {
            let eargs: [1]JSValue = [doc_proto];
            JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, ed_fn, jsUndefined(), 1, &eargs)));
        }
        if (deIsObj(gdoc)) {
            const gd_ec = JS_GetPropertyStr(ctx, gdoc, "execCommand");
            if (!JS_IsFunction(ctx, gd_ec)) {
                let eargs: [1]JSValue = [gdoc];
                JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, ed_fn, jsUndefined(), 1, &eargs)));
            }
            JS_FreeValue(ctx, gd_ec);
        }
    }
    JS_FreeValue(ctx, ed_fn);

    // Install WebIDL XMLDocument & DOMImplementation interfaces and wrap Document.prototype.implementation getter
    if (deIsObj(doc_proto)) {
        const existing_xml_ctor = JS_GetPropertyStr(ctx, global, "XMLDocument");
        if (jsIsUndefined(existing_xml_ctor)) {
            const xml_proto = deObjectCreate(ctx, global, doc_proto);
            const xml_ctor = JS_NewCFunction2(ctx, qjs_de_dom_impl_ctor, "XMLDocument", 0, JS_CFUNC_constructor, 0);
            deMarkNative(ctx, global, xml_ctor, "XMLDocument");
            const doc_ctor_xml = JS_GetPropertyStr(ctx, global, "Document");
            if (JS_IsFunction(ctx, doc_ctor_xml)) {
                * = JS_SetPrototype(ctx, xml_ctor, doc_ctor_xml);
            }
            JS_FreeValue(ctx, doc_ctor_xml);
            * = JS_DefinePropertyValueStr(ctx, xml_proto, "constructor", JS_DupValue(ctx, xml_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
            const sym_ctor_xml = JS_GetPropertyStr(ctx, global, "Symbol");
            if (deIsObj(sym_ctor_xml) || JS_IsFunction(ctx, sym_ctor_xml)) {
                const tag_sym_xml = JS_GetPropertyStr(ctx, sym_ctor_xml, "toStringTag");
                if (!jsIsUndefined(tag_sym_xml) && !jsIsException(tag_sym_xml)) {
                    const tag_atom_xml = JS_ValueToAtom(ctx, tag_sym_xml);
                    * = JS_DefinePropertyValue(ctx, xml_proto, tag_atom_xml, jsNewString(ctx, "XMLDocument"), JS_PROP_CONFIGURABLE);
                    JS_FreeAtom(ctx, tag_atom_xml);
                }
                JS_FreeValue(ctx, tag_sym_xml);
            }
            JS_FreeValue(ctx, sym_ctor_xml);
            * = JS_DefinePropertyValueStr(ctx, xml_ctor, "prototype", JS_DupValue(ctx, xml_proto), 0);
            * = JS_DefinePropertyValueStr(ctx, global, "XMLDocument", xml_ctor, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
            JS_FreeValue(ctx, xml_proto);
        }
        JS_FreeValue(ctx, existing_xml_ctor);

        const impl_cache = deNewWeakMap(ctx, global);
        const impl_owner_map = deNewWeakMap(ctx, global);
        const chd_holder = JS_NewObject(ctx);

        const impl_proto = JS_NewObject(ctx);
        const dom_impl_ctor = JS_NewCFunction2(ctx, qjs_de_dom_impl_ctor, "DOMImplementation", 0, JS_CFUNC_constructor, 0);
        deMarkNative(ctx, global, dom_impl_ctor, "DOMImplementation");

        * = JS_DefinePropertyValueStr(ctx, impl_proto, "constructor", JS_DupValue(ctx, dom_impl_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);
        const sym_ctor_di = JS_GetPropertyStr(ctx, global, "Symbol");
        if (deIsObj(sym_ctor_di) || JS_IsFunction(ctx, sym_ctor_di)) {
            const tag_sym_di = JS_GetPropertyStr(ctx, sym_ctor_di, "toStringTag");
            if (!jsIsUndefined(tag_sym_di) && !jsIsException(tag_sym_di)) {
                const tag_atom_di = JS_ValueToAtom(ctx, tag_sym_di);
                * = JS_DefinePropertyValue(ctx, impl_proto, tag_atom_di, jsNewString(ctx, "DOMImplementation"), JS_PROP_CONFIGURABLE);
                JS_FreeAtom(ctx, tag_atom_di);
            }
            JS_FreeValue(ctx, tag_sym_di);
        }
        JS_FreeValue(ctx, sym_ctor_di);

        let wdata: [3]JSValue = [chd_holder, global, impl_owner_map];
        const wrapped_chd = JS_NewCFunctionData2(ctx, qjs_de_impl_create_html_doc, "createHTMLDocument", 0, 0, 3, &wdata);
        deMarkNative(ctx, global, wrapped_chd, "createHTMLDocument");
        * = JS_DefinePropertyValueStr(ctx, impl_proto, "createHTMLDocument", JS_DupValue(ctx, wrapped_chd), JS_PROP_C_W_E);

        let ddata: [4]JSValue = [wrapped_chd, doc_proto, global, impl_owner_map];
        const cd_fn = JS_NewCFunctionData2(ctx, qjs_de_impl_create_doc, "createDocument", 2, 0, 4, &ddata);
        deMarkNative(ctx, global, cd_fn, "createDocument");
        * = JS_DefinePropertyValueStr(ctx, impl_proto, "createDocument", cd_fn, JS_PROP_C_W_E);
        JS_FreeValue(ctx, wrapped_chd);

        let dtdata: [2]JSValue = [global, impl_owner_map];
        const cdt_fn = JS_NewCFunctionData2(ctx, qjs_de_impl_create_doctype, "createDocumentType", 3, 0, 2, &dtdata);
        deMarkNative(ctx, global, cdt_fn, "createDocumentType");
        * = JS_DefinePropertyValueStr(ctx, impl_proto, "createDocumentType", cdt_fn, JS_PROP_C_W_E);

        let hdata: [1]JSValue = [impl_owner_map];
        const hf_fn = JS_NewCFunctionData2(ctx, qjs_de_impl_has_feature, "hasFeature", 0, 0, 1, &hdata);
        deMarkNative(ctx, global, hf_fn, "hasFeature");
        * = JS_DefinePropertyValueStr(ctx, impl_proto, "hasFeature", hf_fn, JS_PROP_C_W_E);

        * = JS_DefinePropertyValueStr(ctx, dom_impl_ctor, "prototype", JS_DupValue(ctx, impl_proto), 0);
        * = JS_DefinePropertyValueStr(ctx, global, "DOMImplementation", dom_impl_ctor, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE);

        const impl_desc = deGetOwnPropDesc(ctx, global, doc_proto, "implementation");
        if (deIsObj(impl_desc)) {
            const orig_impl_get = JS_GetPropertyStr(ctx, impl_desc, "get");
            if (JS_IsFunction(ctx, orig_impl_get)) {
                let idata: [5]JSValue = [orig_impl_get, impl_cache, impl_proto, impl_owner_map, chd_holder];
                const impl_get = JS_NewCFunctionData2(ctx, qjs_de_doc_implementation_get, "get implementation", 0, 0, 5, &idata);
                deDefineGetSet(ctx, doc_proto, "implementation", impl_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
            }
            JS_FreeValue(ctx, orig_impl_get);
        }
        JS_FreeValue(ctx, impl_desc);

        JS_FreeValue(ctx, impl_proto);
        JS_FreeValue(ctx, chd_holder);
        JS_FreeValue(ctx, impl_owner_map);
        JS_FreeValue(ctx, impl_cache);
    }

    // Mark all built-in / shim functions and prototype accessors as native
    deMarkAllShimBuiltinsNative(ctx, global);

    // Tail globals dispatch
    const tail_fn = JS_GetPropertyStr(ctx, global, "__capsurf_install_index_tail");
    if (JS_IsFunction(ctx, tail_fn)) {
        let empty: [0]JSValue = [];
        JS_FreeValue(ctx, deClearException(ctx, JS_Call(ctx, tail_fn, jsUndefined(), 0, &empty)));
    }
    JS_FreeValue(ctx, tail_fn);

    return jsUndefined();
}

pub fn registerIndexDocExt(ctx: *JSContext, global: JSValue) {
    const fn_val = JS_NewCFunction2(ctx, installIndexDocExtFn, "__capsurf_install_index_doc_ext", 1, JS_CFUNC_generic, 0);
    * = JS_SetPropertyStr(ctx, global, "__capsurf_install_index_doc_ext", fn_val);
}
