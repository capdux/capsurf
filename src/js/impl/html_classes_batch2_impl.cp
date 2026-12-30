// src/js/impl/html_classes_batch2_impl.cp
// Native CP implementation for Batch 2 HTML Element classes:
// HTMLAnchorElement, HTMLAreaElement, HTMLBaseElement, HTMLImageElement (+ Image),
// HTMLCanvasElement, HTMLScriptElement, HTMLStyleElement, HTMLLinkElement

import { OwnedBytes } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSPropertyDescriptor,
    JSValue,
    JS_GetRuntime,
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
    JS_DefinePropertyGetSet,
    JS_DefinePropertyValueStr,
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
    JS_GetException,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_MarkValue,
    JS_GetGlobalObject,
    JS_NewArrayBufferCopy,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_NewPromiseCapability,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_UNDEFINED,
    JS_TAG_NULL,
    JS_TAG_BOOL,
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
    webidlRegisterDescriptor,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";
import {
    htmlReflectGetStr,
    htmlReflectSetStr,
    htmlReflectGetBool,
    htmlReflectSetBool,
} from "./html_reflect_impl.cp";
import {
    elementNativeGetAttr,
    elementNativeSetAttr,
    elementNativeRemoveAttr,
    elementNativeHasAttr,
} from "./element_core_impl.cp";
import { ttRequireAttrValue, ttRequireScript, ttSetBypassNextAttrCheck } from "./trusted_types_impl.cp";

@c {
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
}

pub let g_batch2_realm_state_class_id: u32 = 0;
pub let g_html_anchor_element_class_id: u32 = 0;
pub let g_html_area_element_class_id: u32 = 0;
pub let g_html_base_element_class_id: u32 = 0;
pub let g_html_image_element_class_id: u32 = 0;
pub let g_html_canvas_element_class_id: u32 = 0;
pub let g_html_script_element_class_id: u32 = 0;
pub let g_html_style_element_class_id: u32 = 0;
pub let g_html_link_element_class_id: u32 = 0;
pub let g_html_data_element_class_id: u32 = 0;
pub let g_html_directory_element_class_id: u32 = 0;
pub let g_html_font_element_class_id: u32 = 0;
pub let g_html_map_element_class_id: u32 = 0;
pub let g_html_object_element_class_id: u32 = 0;
pub let g_webgl_rendering_context_class_id: u32 = 0;
pub let g_webgl2_rendering_context_class_id: u32 = 0;

const VALID_PNG_DATA_URL: []const u8 = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAAC0lEQVQI12NgAAIAAAUAAeImBZsAAAAASUVORK5CYII=";

struct Batch2RealmState {
    dtl_cache: JSValue,
}

@c fn qjs_batch2_realm_state_gc_mark(
    rt: *JSRuntime,
    val: JSValue,
    mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?,
) {
    if (ptr := JS_GetOpaque(val, g_batch2_realm_state_class_id)) {
        const s = unsafe { @as(*Batch2RealmState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.dtl_cache, mark_func);
    }
}

@c fn qjs_batch2_realm_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_batch2_realm_state_class_id)) {
        const s = unsafe { @as(*Batch2RealmState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.dtl_cache);
        // QuickJS opaque realm state freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

// ============================================================================
// JS Call & Value Helpers
// ============================================================================

fn isObjectOrFunction(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn jsCall0(ctx: *JSContext, func: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, func, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn jsCall1(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, func, this_val, 1, unsafe { @ptrCast(&args[0]) });
}

fn jsCall2(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, func, this_val, 2, unsafe { @ptrCast(&args[0]) });
}

fn jsCall3(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    let args: [3]JSValue = [a0, a1, a2];
    return JS_Call(ctx, func, this_val, 3, unsafe { @ptrCast(&args[0]) });
}

fn jsNewGlobalInstance(ctx: *JSContext, ctor_name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_CallConstructor(ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn jsToOwnedBytes(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): OwnedBytes? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const src = unsafe { ptr.?[0..len] };
    return OwnedBytes.fromSlice(alloc, src) catch null;
}

fn callGetAttribute(ctx: *JSContext, el: JSValue, attr: []const u8): JSValue {
    return elementNativeGetAttr(ctx, el, attr);
}

fn callSetAttribute(ctx: *JSContext, el: JSValue, attr: []const u8, val: JSValue) {
    const res = elementNativeSetAttr(ctx, el, attr, val);
    JS_FreeValue(ctx, res);
}

fn callSetAttributeStr(ctx: *JSContext, el: JSValue, attr: []const u8, s: []const u8) {
    const v = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, v);
    callSetAttribute(ctx, el, attr, v);
}

fn callRemoveAttribute(ctx: *JSContext, el: JSValue, attr: []const u8) {
    const res = elementNativeRemoveAttr(ctx, el, attr);
    JS_FreeValue(ctx, res);
}

fn callHasAttribute(ctx: *JSContext, el: JSValue, attr: []const u8): bool {
    const res = elementNativeHasAttr(ctx, el, attr);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return JS_ToBool(ctx, res) > 0;
}

fn getJsArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!isObjectOrFunction(arr)) return 0;
    const lv = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, lv);
    let len: i32 = 0;
    * = JS_ToInt32(ctx, &len, lv);
    if (len <= 0) return 0;
    return @as(u32, @intCast(len));
}

fn asciiLowerEq(a: []const u8, b_lower: []const u8): bool {
    if (a.len != b_lower.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (std.ascii.toLower(a[i]) != b_lower[i]) return false;
    }
    return true;
}

fn hasWhitespaceTokenLower(haystack: []const u8, needle_lower: []const u8): bool {
    let i: usize = 0;
    while (i < haystack.len) {
        while (i < haystack.len && (haystack[i] == ' ' || haystack[i] == '\t' || haystack[i] == '\n' || haystack[i] == '\r' || haystack[i] == '\x0c')) : (i += 1) {}
        if (i >= haystack.len) break;
        const start = i;
        while (i < haystack.len && haystack[i] != ' ' && haystack[i] != '\t' && haystack[i] != '\n' && haystack[i] != '\r' && haystack[i] != '\x0c') : (i += 1) {}
        if (asciiLowerEq(haystack[start..i], needle_lower)) return true;
    }
    return false;
}

// ============================================================================
// URL Resolution & Referrer Policy Helpers
// ============================================================================

fn getBaseURIJS(ctx: *JSContext, el: JSValue, fallback_url: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (isObjectOrFunction(el)) {
        const owner_doc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
        if (isObjectOrFunction(owner_doc)) {
            const bu = unsafe { JS_GetPropertyStr(ctx, owner_doc, "baseURI") };
            JS_FreeValue(ctx, owner_doc);
            if (!jsIsUndefined(bu) && !jsIsNull(bu)) {
                let l: usize = 0;
                const p = JS_ToCStringLen2(ctx, &l, bu, 0);
                if (p != null) {
                    JS_FreeCString(ctx, p);
                    if (l > 0) return bu;
                }
            }
            JS_FreeValue(ctx, bu);
        } else {
            JS_FreeValue(ctx, owner_doc);
        }
    }
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (isObjectOrFunction(doc)) {
        const bu = unsafe { JS_GetPropertyStr(ctx, doc, "baseURI") };
        JS_FreeValue(ctx, doc);
        if (!jsIsUndefined(bu) && !jsIsNull(bu)) {
            let l: usize = 0;
            const p = JS_ToCStringLen2(ctx, &l, bu, 0);
            if (p != null) {
                JS_FreeCString(ctx, p);
                if (l > 0) return bu;
            }
        }
        JS_FreeValue(ctx, bu);
    } else {
        JS_FreeValue(ctx, doc);
    }
    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    if (isObjectOrFunction(loc)) {
        const lh = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        JS_FreeValue(ctx, loc);
        if (!jsIsUndefined(lh) && !jsIsNull(lh)) {
            let l: usize = 0;
            const p = JS_ToCStringLen2(ctx, &l, lh, 0);
            if (p != null) {
                JS_FreeCString(ctx, p);
                if (l > 0) return lh;
            }
        }
        JS_FreeValue(ctx, lh);
    } else {
        JS_FreeValue(ctx, loc);
    }
    return jsNewString(ctx, fallback_url);
}

fn newURLObject(ctx: *JSContext, raw_js: JSValue, base_js: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return jsUndefined();
    if (jsIsUndefined(base_js) || jsIsNull(base_js)) {
        let args: [1]JSValue = [raw_js];
        return JS_CallConstructor(ctx, url_ctor, 1, unsafe { @ptrCast(&args[0]) });
    }
    let args: [2]JSValue = [raw_js, base_js];
    return JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&args[0]) });
}

fn resolveUrlSimpleJS(ctx: *JSContext, el: JSValue, raw_js: JSValue, fallback_url: []const u8): JSValue {
    const base_js = getBaseURIJS(ctx, el, fallback_url);
    defer JS_FreeValue(ctx, base_js);
    const u = newURLObject(ctx, raw_js, base_js);
    if (jsIsException(u)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return JS_DupValue(ctx, raw_js);
    }
    defer JS_FreeValue(ctx, u);
    if (!isObjectOrFunction(u)) return JS_DupValue(ctx, raw_js);
    const href = unsafe { JS_GetPropertyStr(ctx, u, "href") };
    if (jsIsUndefined(href) || jsIsException(href)) {
        JS_FreeValue(ctx, href);
        return JS_DupValue(ctx, raw_js);
    }
    return href;
}

fn resolveHyperlinkHrefWithCharset(ctx: *JSContext, el: JSValue, raw_js: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const base_js = getBaseURIJS(ctx, el, "http://localhost/");
    defer JS_FreeValue(ctx, base_js);

    const parsed = newURLObject(ctx, raw_js, base_js);
    if (jsIsException(parsed) || !isObjectOrFunction(parsed)) {
        if (jsIsException(parsed)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, parsed);
        }
        return JS_DupValue(ctx, raw_js);
    }
    defer JS_FreeValue(ctx, parsed);

    const enc_non_ascii = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_encodeUtf8ComponentNonAscii") };
    defer JS_FreeValue(ctx, enc_non_ascii);
    const enc_query = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_encodeQueryInCharset") };
    defer JS_FreeValue(ctx, enc_query);

    const href_js = unsafe { JS_GetPropertyStr(ctx, parsed, "href") };
    if (!JS_IsFunction(ctx, enc_non_ascii) || !JS_IsFunction(ctx, enc_query)) {
        return href_js;
    }
    defer JS_FreeValue(ctx, href_js);

    const alloc = std.heap.c_allocator;
    let raw_opt = jsToOwnedBytes(ctx, raw_js, alloc);
    let href_opt = jsToOwnedBytes(ctx, href_js, alloc);
    if (raw_opt == null || href_opt == null) {
        return JS_DupValue(ctx, href_js);
    }
    const raw_s = raw_opt.?.asSlice();
    const href_s = href_opt.?.asSlice();

    // Determine query charset
    const proto_js = unsafe { JS_GetPropertyStr(ctx, parsed, "protocol") };
    defer JS_FreeValue(ctx, proto_js);
    let proto_len: usize = 0;
    const proto_ptr = JS_ToCStringLen2(ctx, &proto_len, proto_js, 0);
    let is_ws = false;
    let is_special = false;
    if (proto_ptr != null) {
        const ps = unsafe { proto_ptr.?[0..proto_len] };
        is_ws = asciiLowerEq(ps, "ws:") || asciiLowerEq(ps, "wss:");
        is_special = is_ws || asciiLowerEq(ps, "http:") || asciiLowerEq(ps, "https:") || asciiLowerEq(ps, "ftp:") || asciiLowerEq(ps, "file:");
        JS_FreeCString(ctx, proto_ptr);
    }

    if (!is_special || is_ws) {
        return JS_DupValue(ctx, href_js);
    }

    let charset_js = jsNewString(ctx, "UTF-8");
    const owner_doc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    let doc_obj = owner_doc;
    if (!isObjectOrFunction(doc_obj)) {
        JS_FreeValue(ctx, doc_obj);
        doc_obj = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    }
    if (isObjectOrFunction(doc_obj)) {
        const cs = unsafe { JS_GetPropertyStr(ctx, doc_obj, "characterSet") };
        if (!jsIsUndefined(cs) && !jsIsNull(cs)) {
            JS_FreeValue(ctx, charset_js);
            charset_js = cs;
        } else {
            JS_FreeValue(ctx, cs);
        }
    }
    JS_FreeValue(ctx, doc_obj);
    defer JS_FreeValue(ctx, charset_js);

    let is_utf8 = false;
    let cs_len: usize = 0;
    const cs_ptr = JS_ToCStringLen2(ctx, &cs_len, charset_js, 0);
    if (cs_ptr != null) {
        const cs_s = unsafe { cs_ptr.?[0..cs_len] };
        is_utf8 = asciiLowerEq(cs_s, "utf-8") || asciiLowerEq(cs_s, "utf8");
        JS_FreeCString(ctx, cs_ptr);
    }
    if (is_utf8) {
        return JS_DupValue(ctx, href_js);
    }

    // Extract rawQuery from raw_s (only needed for non-UTF-8 query re-encoding)
    let raw_no_hash = raw_s;
    if (h_idx := std.mem.indexOfScalar(u8, raw_s, '#')) {
        raw_no_hash = raw_s[0..h_idx];
    }
    let raw_query_opt: ([]const u8)? = null;
    if (q_idx := std.mem.indexOfScalar(u8, raw_no_hash, '?')) {
        raw_query_opt = raw_no_hash[(q_idx + 1)..];
    }

    // Extract basePart, hrefQuery, hrefHash from href_s
    let href_no_hash = href_s;
    let href_hash: []const u8 = "";
    if (hp := std.mem.indexOfScalar(u8, href_s, '#')) {
        href_hash = href_s[hp..];
        href_no_hash = href_s[0..hp];
    }
    let base_part = href_no_hash;
    let href_query_opt: ([]const u8)? = null;
    if (qp := std.mem.indexOfScalar(u8, href_no_hash, '?')) {
        base_part = href_no_hash[0..qp];
        href_query_opt = href_no_hash[(qp + 1)..];
    }

    let out = OwnedBytes.init(alloc);
    out.appendSlice(base_part) catch return JS_DupValue(ctx, href_js);

    const q_to_enc: ([]const u8)? = if (raw_query_opt != null) raw_query_opt else href_query_opt;
    if (qs := q_to_enc) {
        const qs_js = jsNewString(ctx, qs);
        defer JS_FreeValue(ctx, qs_js);
        const enc_q_js = jsCall3(ctx, enc_query, jsUndefined(), qs_js, charset_js, jsBool(false));
        defer JS_FreeValue(ctx, enc_q_js);
        if (enc_q_buf := jsToOwnedBytes(ctx, enc_q_js, alloc)) {
            out.appendByte('?') catch {};
            out.appendSlice(enc_q_buf.asSlice()) catch {};
        }
    }

    if (href_hash.len > 0) {
        out.appendSlice(href_hash) catch {};
    }

    return jsNewString(ctx, out.asSlice());
}

fn isValidReferrerPolicy(s: []const u8): bool {
    const policies: [8][]const u8 = [
        "no-referrer",
        "no-referrer-when-downgrade",
        "origin",
        "origin-when-cross-origin",
        "same-origin",
        "strict-origin",
        "strict-origin-when-cross-origin",
        "unsafe-url",
    ];
    for (p of policies) {
        if (std.mem.eql(u8, s, p)) return true;
    }
    return false;
}

// ============================================================================
// Generic Attribute Reflection & DOMTokenList Helpers
// ============================================================================

const REFLECT_STR_ATTRS: [12][]const u8 = [
    "target",         // 0
    "download",       // 1
    "ping",           // 2
    "rel",            // 3
    "hreflang",       // 4
    "type",           // 5
    "alt",            // 6
    "coords",         // 7
    "shape",          // 8
    "usemap",         // 9
    "media",          // 10
    "integrity",      // 11
];

const REFLECT_STR_ATTRS_2: [21][]const u8 = [
    "as",             // 0 (12)
    "srcset",         // 1 (13)
    "sizes",          // 2 (14)
    "charset",        // 3 (15)
    "rev",            // 4 (16)
    "event",          // 5 (17)
    "for",            // 6 (18)
    "align",          // 7 (19)
    "border",         // 8 (20)
    "width",          // 9 (21)
    "height",         // 10 (22)
    "archive",        // 11 (23)
    "code",           // 12 (24)
    "standby",        // 13 (25)
    "codetype",       // 14 (26)
    "name",           // 15 (27)
    "imagesrcset",    // 16 (28)
    "imagesizes",     // 17 (29)
    "value",          // 18 (30)
    "attributionsrc", // 19 (31)
    "fetchpriority",  // 20 (32)
];

const B2_BRAND_NONE: i32 = 0;
const B2_BRAND_A: i32 = 1;
const B2_BRAND_AREA: i32 = 2;
const B2_BRAND_IMG: i32 = 3;
const B2_BRAND_SCRIPT: i32 = 4;
const B2_BRAND_STYLE: i32 = 5;
const B2_BRAND_LINK: i32 = 6;
const B2_BRAND_OBJECT: i32 = 7;
const B2_BRAND_BASE: i32 = 8;
const B2_BRAND_DATA: i32 = 9;
const B2_BRAND_DIR: i32 = 10;
const B2_BRAND_MAP: i32 = 11;

fn b2ClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn b2HasOwnConstructor(ctx: *JSContext, this_val: JSValue): bool {
    const ctor_atom = unsafe { JS_NewAtom(ctx, "constructor") };
    let own_desc: JSPropertyDescriptor = undefined;
    const has_own_ctor = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, ctor_atom) };
    JS_FreeAtom(ctx, ctor_atom);
    if (has_own_ctor < 0) {
        b2ClearExc(ctx);
        return true;
    }
    if (has_own_ctor > 0) {
        JS_FreeValue(ctx, own_desc.value);
        JS_FreeValue(ctx, own_desc.getter);
        JS_FreeValue(ctx, own_desc.setter);
        return true;
    }
    return false;
}

fn b2RequireTagBrand(ctx: *JSContext, this_val: JSValue, expected_tag: []const u8): bool {
    if (!isObjectOrFunction(this_val)) return false;
    if (b2HasOwnConstructor(ctx, this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        b2ClearExc(ctx);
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
        b2ClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "tagName") };
    if (jsIsException(tv)) {
        b2ClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        b2ClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != expected_tag.len) return false;
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, expected_tag);
}

fn b2RequireLocalBrand(ctx: *JSContext, this_val: JSValue, expected_local: []const u8): bool {
    if (!isObjectOrFunction(this_val)) return false;
    if (b2HasOwnConstructor(ctx, this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        b2ClearExc(ctx);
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
        b2ClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        b2ClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        b2ClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != expected_local.len) return false;
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, expected_local);
}

fn b2CheckBrand(ctx: *JSContext, this_val: JSValue, brand: i32): bool {
    if (brand == B2_BRAND_A) return b2RequireTagBrand(ctx, this_val, "A");
    if (brand == B2_BRAND_AREA) return b2RequireTagBrand(ctx, this_val, "AREA");
    if (brand == B2_BRAND_IMG) return b2RequireTagBrand(ctx, this_val, "IMG");
    if (brand == B2_BRAND_SCRIPT) return b2RequireLocalBrand(ctx, this_val, "script");
    if (brand == B2_BRAND_STYLE) return b2RequireLocalBrand(ctx, this_val, "style");
    if (brand == B2_BRAND_LINK) return b2RequireLocalBrand(ctx, this_val, "link");
    if (brand == B2_BRAND_OBJECT) return b2RequireLocalBrand(ctx, this_val, "object");
    if (brand == B2_BRAND_BASE) return b2RequireLocalBrand(ctx, this_val, "base");
    if (brand == B2_BRAND_DATA) return b2RequireLocalBrand(ctx, this_val, "data");
    if (brand == B2_BRAND_DIR) return b2RequireLocalBrand(ctx, this_val, "dir");
    if (brand == B2_BRAND_MAP) return b2RequireLocalBrand(ctx, this_val, "map");
    return true;
}

@c fn qjs_b2_reflect_str_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!b2CheckBrand(ctx, this_val, magic >> 8)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx < REFLECT_STR_ATTRS.len) {
        return htmlReflectGetStr(ctx, this_val, REFLECT_STR_ATTRS[idx]);
    }
    const idx2 = idx - REFLECT_STR_ATTRS.len;
    if (idx2 < REFLECT_STR_ATTRS_2.len) {
        return htmlReflectGetStr(ctx, this_val, REFLECT_STR_ATTRS_2[idx2]);
    }
    return jsUndefined();
}

@c fn qjs_b2_reflect_str_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    if (!b2CheckBrand(ctx, this_val, magic >> 8)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = @as(usize, @intCast(magic & 0xFF));
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (idx < REFLECT_STR_ATTRS.len) {
        if (idx == 2) {
            const usv = b2ToUSVStringVal(ctx, v);
            if (jsIsException(usv)) return usv;
            defer JS_FreeValue(ctx, usv);
            return htmlReflectSetStr(ctx, this_val, REFLECT_STR_ATTRS[idx], usv);
        }
        return htmlReflectSetStr(ctx, this_val, REFLECT_STR_ATTRS[idx], v);
    }
    const idx2 = idx - REFLECT_STR_ATTRS.len;
    if (idx2 < REFLECT_STR_ATTRS_2.len) {
        if (idx == 20 && jsIsNull(v)) {
            const empty_s = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_s);
            return htmlReflectSetStr(ctx, this_val, REFLECT_STR_ATTRS_2[idx2], empty_s);
        }
        return htmlReflectSetStr(ctx, this_val, REFLECT_STR_ATTRS_2[idx2], v);
    }
    return jsUndefined();
}

const REFLECT_BOOL_ATTRS: [8][]const u8 = [
    "nohref",         // 0
    "ismap",          // 1
    "nomodule",       // 2
    "defer",          // 3
    "disabled",       // 4
    "compact",        // 5
    "declare",        // 6
    "controls",       // 7
];

@c fn qjs_b2_reflect_bool_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!b2CheckBrand(ctx, this_val, magic >> 8)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx >= REFLECT_BOOL_ATTRS.len) return jsUndefined();
    return htmlReflectGetBool(ctx, this_val, REFLECT_BOOL_ATTRS[idx]);
}

@c fn qjs_b2_reflect_bool_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    if (!b2CheckBrand(ctx, this_val, magic >> 8)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx >= REFLECT_BOOL_ATTRS.len) return jsUndefined();
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetBool(ctx, this_val, REFLECT_BOOL_ATTRS[idx], v);
}

fn defineReflectStrBranded(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32, brand: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    defer JS_FreeAtom(ctx, atom);
    const magic = (brand << 8) | (attr_idx & 0xFF);
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_b2_reflect_str_get, js_name, 0, magic, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_b2_reflect_str_set, js_name, 1, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

fn defineReflectStr(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32) {
    defineReflectStrBranded(ctx, proto, js_name, attr_idx, B2_BRAND_NONE);
}

fn defineReflectBoolBranded(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32, brand: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    defer JS_FreeAtom(ctx, atom);
    const magic = (brand << 8) | (attr_idx & 0xFF);
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_b2_reflect_bool_get, js_name, 0, magic, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_b2_reflect_bool_set, js_name, 1, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

fn defineReflectBool(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32) {
    defineReflectBoolBranded(ctx, proto, js_name, attr_idx, B2_BRAND_NONE);
}

const REFLECT_URL_ATTRS: [3][]const u8 = [
    "lowsrc",         // 0
    "longdesc",       // 1
    "codebase",       // 2
];

@c fn qjs_b2_reflect_url_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const brand = magic >> 8;
    if (brand != B2_BRAND_NONE) {
        if (!b2CheckBrand(ctx, this_val, brand)) return webidlThrowTypeError(ctx, "Illegal invocation");
    } else {
        if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx >= REFLECT_URL_ATTRS.len) return jsUndefined();
    const raw = callGetAttribute(ctx, this_val, REFLECT_URL_ATTRS[idx]);
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    return resolveUrlSimpleJS(ctx, this_val, raw, "http://localhost/");
}

@c fn qjs_b2_reflect_url_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    if (!b2CheckBrand(ctx, this_val, magic >> 8)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx >= REFLECT_URL_ATTRS.len) return jsUndefined();
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, REFLECT_URL_ATTRS[idx], v);
}

fn defineReflectUrlBranded(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32, brand: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    defer JS_FreeAtom(ctx, atom);
    const magic = (brand << 8) | (attr_idx & 0xFF);
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_b2_reflect_url_get, js_name, 0, magic, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_b2_reflect_url_set, js_name, 1, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

fn defineReflectUrl(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32) {
    defineReflectUrlBranded(ctx, proto, js_name, attr_idx, B2_BRAND_NONE);
}

const REFLECT_UINT_ATTRS: [2][]const u8 = [
    "hspace",         // 0
    "vspace",         // 1
];

fn b2IsAsciiWhitespace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == 0x0c || c == '\r';
}

fn b2ParseReflectUint(s: []const u8): u32 {
    let i: usize = 0;
    while (i < s.len && b2IsAsciiWhitespace(s[i])) : (i += 1) {}
    if (i >= s.len) return 0;
    let neg = false;
    if (s[i] == '-') {
        neg = true;
        i += 1;
    } else if (s[i] == '+') {
        i += 1;
    }
    if (i >= s.len || s[i] < '0' || s[i] > '9') return 0;
    let acc: u64 = 0;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        const d: u64 = s[i] - '0';
        acc = acc * 10 + d;
        if (acc > 2147483647) return 0;
    }
    if (neg) return 0;
    return @as(u32, @intCast(acc));
}

@c fn qjs_b2_reflect_uint_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const brand = magic >> 8;
    if (brand != B2_BRAND_NONE) {
        if (!b2CheckBrand(ctx, this_val, brand)) return webidlThrowTypeError(ctx, "Illegal invocation");
    } else {
        if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx >= REFLECT_UINT_ATTRS.len) return jsUndefined();
    const raw = callGetAttribute(ctx, this_val, REFLECT_UINT_ATTRS[idx]);
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsInt(0);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, raw, 0);
    if (ptr == null) return jsInt(0);
    defer JS_FreeCString(ctx, ptr);
    const val = b2ParseReflectUint(unsafe { ptr.?[0..len] });
    return jsInt(@as(i32, @intCast(val)));
}

@c fn qjs_b2_reflect_uint_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const brand = magic >> 8;
    if (brand != B2_BRAND_NONE) {
        if (!b2CheckBrand(ctx, this_val, brand)) return webidlThrowTypeError(ctx, "Illegal invocation");
    } else {
        if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx >= REFLECT_UINT_ATTRS.len) return jsUndefined();
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, v) != 0) return jsException();
    let u: u32 = 0;
    if (!std.math.isNan(f) && !std.math.isInf(f) && f != 0.0) {
        let t = if (f < 0.0) -@floor(-f) else @floor(f);
        t = @mod(t, 4294967296.0);
        if (t < 0.0) t += 4294967296.0;
        u = @as(u32, @intFromFloat(t));
    }
    if (u > 2147483647) u = 0;
    let buf: [24]u8 = undefined;
    const s = std.fmt.bufPrint(&buf, "{d}", .{u}) catch "0";
    const js_s = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, js_s);
    callSetAttribute(ctx, this_val, REFLECT_UINT_ATTRS[idx], js_s);
    return jsUndefined();
}

fn defineReflectUintBranded(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32, brand: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    defer JS_FreeAtom(ctx, atom);
    const magic = (brand << 8) | (attr_idx & 0xFF);
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_b2_reflect_uint_get, js_name, 0, magic, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_b2_reflect_uint_set, js_name, 1, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

fn defineReflectUint(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_idx: i32) {
    defineReflectUintBranded(ctx, proto, js_name, attr_idx, B2_BRAND_NONE);
}

@c fn qjs_cross_origin_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = callGetAttribute(ctx, this_val, "crossorigin");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsNewString(ctx, "anonymous");
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (asciiLowerEq(s, "use-credentials")) {
        return jsNewString(ctx, "use-credentials");
    }
    return jsNewString(ctx, "anonymous");
}

@c fn qjs_cross_origin_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (jsIsNull(v) || jsIsUndefined(v)) {
        callRemoveAttribute(ctx, this_val, "crossorigin");
    } else {
        callSetAttribute(ctx, this_val, "crossorigin", v);
    }
    return jsUndefined();
}

@c fn qjs_referrer_policy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = callGetAttribute(ctx, this_val, "referrerpolicy");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNewString(ctx, "");
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    const alloc = std.heap.c_allocator;
    let lower = OwnedBytes.init(alloc);
    lower.reserve(len) catch return jsNewString(ctx, "");
    let i: usize = 0;
    while (i < len) : (i += 1) {
        lower.appendByte(std.ascii.toLower(s[i])) catch return jsNewString(ctx, "");
    }
    if (isValidReferrerPolicy(lower.asSlice())) {
        return jsNewString(ctx, lower.asSlice());
    }
    return jsNewString(ctx, "");
}

@c fn qjs_referrer_policy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "referrerpolicy", v);
}

// ============================================================================
// DOMTokenList Property Helper (relList, sizes, blocking)
// ============================================================================

const DTL_ATTRS: [4][]const u8 = [
    "rel",      // 0 (a, area)
    "sizes",    // 1
    "blocking", // 2
    "rel",      // 3 (link)
];

const DTL_SLOT_NAMES: [4]cstring = [
    "_dtl_relList",
    "_dtl_sizes",
    "_dtl_blocking",
    "_dtl_relList",
];

@c fn qjs_dtl_cb_get(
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
    const idx = @as(usize, @intCast(magic));
    if (idx >= DTL_ATTRS.len) return jsNewString(ctx, "");
    const el = unsafe { func_data[0] };
    return htmlReflectGetStr(ctx, el, DTL_ATTRS[idx]);
}

@c fn qjs_dtl_cb_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    const idx = @as(usize, @intCast(magic));
    if (idx >= DTL_ATTRS.len) return jsUndefined();
    const el = unsafe { func_data[0] };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, el, DTL_ATTRS[idx], v);
}

@c fn qjs_dtl_prop_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!b2CheckBrand(ctx, this_val, magic >> 8)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx >= DTL_SLOT_NAMES.len) return jsUndefined();
    const slot_name = DTL_SLOT_NAMES[idx];
    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, slot_name.ptr) };
    if (!jsIsUndefined(cached) && !jsIsNull(cached)) return cached;
    JS_FreeValue(ctx, cached);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dtl_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMTokenList") };
    defer JS_FreeValue(ctx, dtl_ctor);
    if (!JS_IsFunction(ctx, dtl_ctor)) return jsUndefined();

    let fd: [1]JSValue = [this_val];
    const idx_i32 = @as(i32, @intCast(idx));
    const getter_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_dtl_cb_get, "get", 0, idx_i32, 1, @ptrCast(&fd[0])) };
    defer JS_FreeValue(ctx, getter_fn);
    const setter_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_dtl_cb_set, "set", 1, idx_i32, 1, @ptrCast(&fd[0])) };
    defer JS_FreeValue(ctx, setter_fn);

    let sup_set = jsNull();
    if (idx == 0 || idx == 2 || idx == 3) {
        const set_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Set") };
        defer JS_FreeValue(ctx, set_ctor);
        if (JS_IsFunction(ctx, set_ctor)) {
            const arr = JS_NewArray(ctx);
            if (idx == 0) {
                * = JS_SetPropertyUint32(ctx, arr, 0, jsNewString(ctx, "noopener"));
                * = JS_SetPropertyUint32(ctx, arr, 1, jsNewString(ctx, "noreferrer"));
                * = JS_SetPropertyUint32(ctx, arr, 2, jsNewString(ctx, "opener"));
            } else if (idx == 3) {
                * = JS_SetPropertyUint32(ctx, arr, 0, jsNewString(ctx, "stylesheet"));
                * = JS_SetPropertyUint32(ctx, arr, 1, jsNewString(ctx, "icon"));
                * = JS_SetPropertyUint32(ctx, arr, 2, jsNewString(ctx, "preload"));
                * = JS_SetPropertyUint32(ctx, arr, 3, jsNewString(ctx, "prefetch"));
                * = JS_SetPropertyUint32(ctx, arr, 4, jsNewString(ctx, "preconnect"));
                * = JS_SetPropertyUint32(ctx, arr, 5, jsNewString(ctx, "dns-prefetch"));
                * = JS_SetPropertyUint32(ctx, arr, 6, jsNewString(ctx, "modulepreload"));
                * = JS_SetPropertyUint32(ctx, arr, 7, jsNewString(ctx, "canonical"));
                * = JS_SetPropertyUint32(ctx, arr, 8, jsNewString(ctx, "manifest"));
                * = JS_SetPropertyUint32(ctx, arr, 9, jsNewString(ctx, "alternate"));
                * = JS_SetPropertyUint32(ctx, arr, 10, jsNewString(ctx, "pingback"));
            } else {
                * = JS_SetPropertyUint32(ctx, arr, 0, jsNewString(ctx, "render"));
            }
            let sargs: [1]JSValue = [arr];
            sup_set = JS_CallConstructor(ctx, set_ctor, 1, unsafe { @ptrCast(&sargs[0]) });
            JS_FreeValue(ctx, arr);
        }
    }
    defer JS_FreeValue(ctx, sup_set);

    let dargs: [3]JSValue = [getter_fn, setter_fn, sup_set];
    const dtl = JS_CallConstructor(ctx, dtl_ctor, 3, unsafe { @ptrCast(&dargs[0]) });
    if (jsIsException(dtl)) return dtl;
    unsafe { * = JS_SetPropertyStr(ctx, this_val, slot_name.ptr, JS_DupValue(ctx, dtl)); }
    return dtl;
}

@c fn qjs_dtl_prop_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!b2CheckBrand(ctx, this_val, magic >> 8)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx >= DTL_ATTRS.len) return jsUndefined();
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, DTL_ATTRS[idx], v);
}

fn defineAttrTokenListBranded(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, dtl_idx: i32, brand: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    defer JS_FreeAtom(ctx, atom);
    const magic = (brand << 8) | (dtl_idx & 0xFF);
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_dtl_prop_get, js_name, 0, magic, 0, @ptrCast(&dummy[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_dtl_prop_set, js_name, 1, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
}

fn defineAttrTokenList(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, dtl_idx: i32) {
    defineAttrTokenListBranded(ctx, proto, js_name, dtl_idx, B2_BRAND_NONE);
}

// ============================================================================
// Hyperlink URL Decomposition (HTMLAnchorElement, HTMLAreaElement, HTMLLinkElement)
// ============================================================================

const URL_DECOMP_PROPS: [10]cstring = [
    "origin",   // 0
    "protocol", // 1
    "username", // 2
    "password", // 3
    "host",     // 4
    "hostname", // 5
    "port",     // 6
    "pathname", // 7
    "search",   // 8
    "hash",     // 9
];

@c fn qjs_hyperlink_href_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "href");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    return resolveHyperlinkHrefWithCharset(ctx, this_val, raw);
}

fn b2HasCesu8Surrogate(s: []const u8): bool {
    let i: usize = 0;
    while (i + 2 < s.len) : (i += 1) {
        if (s[i] == 0xED && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            return true;
        }
    }
    return false;
}

fn b2SanitizeUSVAlloc(s: []const u8, alloc: std.mem.Allocator): OwnedBytes? {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == 0xED && i + 2 < s.len && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            if (s[i + 1] <= 0xAF && i + 5 < s.len && s[i + 3] == 0xED && s[i + 4] >= 0xB0 && s[i + 4] <= 0xBF && s[i + 5] >= 0x80 && s[i + 5] <= 0xBF) {
                out.appendSlice(s[i .. i + 6]) catch return null;
                i += 6;
                continue;
            }
            out.appendSlice("\xEF\xBF\xBD") catch return null;
            i += 3;
            continue;
        }
        out.appendByte(s[i]) catch return null;
        i += 1;
    }
    return out;
}

fn b2ToUSVStringVal(ctx: *JSContext, val: JSValue): JSValue {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return jsException();
    defer JS_FreeCString(ctx, cstr);
    const slice = unsafe { cstr.?[0..len] };
    if (!b2HasCesu8Surrogate(slice)) return jsNewString(ctx, slice);
    const alloc = std.heap.c_allocator;
    const san = b2SanitizeUSVAlloc(slice, alloc) orelse return jsNewString(ctx, slice);
    return jsNewString(ctx, san.asSlice());
}

@c fn qjs_hyperlink_href_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const usv = b2ToUSVStringVal(ctx, v);
    if (jsIsException(usv)) return usv;
    defer JS_FreeValue(ctx, usv);
    return htmlReflectSetStr(ctx, this_val, "href", usv);
}

@c fn qjs_hyperlink_tostring(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return unsafe { JS_GetPropertyStr(ctx, this_val, "href") };
}

@c fn qjs_hyperlink_part_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!b2CheckBrand(ctx, this_val, magic >> 8)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx >= URL_DECOMP_PROPS.len) return jsNewString(ctx, "");

    const raw = callGetAttribute(ctx, this_val, "href");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        if (idx == 1) return jsNewString(ctx, ":");
        return jsNewString(ctx, "");
    }

    const resolved = unsafe { JS_GetPropertyStr(ctx, this_val, "href") };
    defer JS_FreeValue(ctx, resolved);

    if (idx == 8 || idx == 9) {
        const alloc = std.heap.c_allocator;
        if (rs_buf := jsToOwnedBytes(ctx, resolved, alloc)) {
            const rs = rs_buf.asSlice();
            if (idx == 8) {
                const no_hash = if (hi := std.mem.indexOfScalar(u8, rs, '#')) rs[0..hi] else rs;
                if (qi := std.mem.indexOfScalar(u8, no_hash, '?')) {
                    if (qi + 1 < no_hash.len) return jsNewString(ctx, no_hash[qi..]);
                }
                return jsNewString(ctx, "");
            } else {
                if (hi := std.mem.indexOfScalar(u8, rs, '#')) {
                    if (hi + 1 < rs.len) return jsNewString(ctx, rs[hi..]);
                }
                return jsNewString(ctx, "");
            }
        }
    }

    const u = newURLObject(ctx, resolved, jsUndefined());
    if (jsIsException(u) || !isObjectOrFunction(u)) {
        if (jsIsException(u)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, u);
        }
        if (idx == 1) return jsNewString(ctx, ":");
        if (idx == 0) return jsNewString(ctx, "null");
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, u);
    const prop_val = unsafe { JS_GetPropertyStr(ctx, u, URL_DECOMP_PROPS[idx]) };
    if (jsIsException(prop_val) || jsIsUndefined(prop_val)) {
        JS_FreeValue(ctx, prop_val);
        return jsNewString(ctx, "");
    }
    return prop_val;
}

@c fn qjs_hyperlink_part_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!b2CheckBrand(ctx, this_val, magic >> 8)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const idx = @as(usize, @intCast(magic & 0xFF));
    if (idx == 0 || idx >= URL_DECOMP_PROPS.len) return jsUndefined(); // origin is readonly
    const raw = callGetAttribute(ctx, this_val, "href");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsUndefined();

    const cur_href = unsafe { JS_GetPropertyStr(ctx, this_val, "href") };
    defer JS_FreeValue(ctx, cur_href);
    const u = newURLObject(ctx, cur_href, jsUndefined());
    if (jsIsException(u) || !isObjectOrFunction(u)) {
        if (jsIsException(u)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, u);
        }
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, u);

    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, u, URL_DECOMP_PROPS[idx], JS_DupValue(ctx, v)); }
    const next_href = unsafe { JS_GetPropertyStr(ctx, u, "href") };
    defer JS_FreeValue(ctx, next_href);
    if (!jsIsException(next_href) && !jsIsUndefined(next_href)) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "href", JS_DupValue(ctx, next_href)); }
    }
    return jsUndefined();
}

@c fn qjs_a_href_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "A")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hyperlink_href_get(ctx, this_val, argc, argv);
}
@c fn qjs_a_href_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "A")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hyperlink_href_set(ctx, this_val, argc, argv);
}
@c fn qjs_a_tostring(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "A")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hyperlink_tostring(ctx, this_val, argc, argv);
}
@c fn qjs_a_text_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "A")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_anchor_text_get(ctx, this_val, argc, argv);
}
@c fn qjs_a_text_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "A")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_anchor_text_set(ctx, this_val, argc, argv);
}
@c fn qjs_a_referrer_policy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "A")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_referrer_policy_get(ctx, this_val, argc, argv);
}
@c fn qjs_a_referrer_policy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "A")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_referrer_policy_set(ctx, this_val, argc, argv);
}

fn b2CallMethod0(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, fn_val, obj, 0, &dummy);
}

fn b2CallMethod1(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue): JSValue {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, fn_val, obj, 1, &args);
}

fn b2CallMethod2(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, fn_val, obj, 2, &args);
}

fn b2GetInterestForElement(ctx: *JSContext, this_val: JSValue): JSValue {
    const stored = unsafe { JS_GetPropertyStr(ctx, this_val, "_interestForElement") };
    if (!jsIsException(stored) && !jsIsUndefined(stored)) {
        if (jsIsNull(stored)) return stored;
        if (stored.tag == JS_TAG_OBJECT) return stored;
        JS_FreeValue(ctx, stored);
        return jsNull();
    }
    if (jsIsException(stored)) b2ClearExc(ctx) else JS_FreeValue(ctx, stored);

    const k = jsNewString(ctx, "interestfor");
    const id_v = b2CallMethod1(ctx, this_val, "getAttribute", k);
    JS_FreeValue(ctx, k);
    defer JS_FreeValue(ctx, id_v);
    if (jsIsNull(id_v) || jsIsUndefined(id_v) || JS_ToBool(ctx, id_v) <= 0) return jsNull();

    let root = b2CallMethod0(ctx, this_val, "getRootNode");
    if (jsIsUndefined(root) || jsIsNull(root)) {
        JS_FreeValue(ctx, root);
        root = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    }
    defer JS_FreeValue(ctx, root);
    if (root.tag == JS_TAG_OBJECT) {
        const r = b2CallMethod1(ctx, root, "getElementById", id_v);
        if (!jsIsNull(r) && !jsIsUndefined(r)) return r;
        JS_FreeValue(ctx, r);
    }
    const od = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    defer JS_FreeValue(ctx, od);
    if (od.tag == JS_TAG_OBJECT) {
        const r = b2CallMethod1(ctx, od, "getElementById", id_v);
        if (!jsIsNull(r) && !jsIsUndefined(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsNull();
}

fn b2SetInterestForElement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, iface: []const u8): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (jsIsNull(v) || jsIsUndefined(v)) {
        * = JS_SetPropertyStr(ctx, this_val, "_interestForElement", jsNull());
        const k = jsNewString(ctx, "interestfor");
        const r = b2CallMethod1(ctx, this_val, "removeAttribute", k);
        JS_FreeValue(ctx, k);
        if (jsIsException(r)) b2ClearExc(ctx) else JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    const g = JS_GetGlobalObject(ctx);
    const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
    JS_FreeValue(ctx, g);
    const is_el_fn = JS_IsFunction(ctx, el_ctor);
    const is_inst = if (is_el_fn) (JS_IsInstanceOf(ctx, v, el_ctor) > 0) else true;
    JS_FreeValue(ctx, el_ctor);
    if (is_el_fn && !is_inst) {
        return webidlThrowTypeError(ctx, if (iface.len == 17)
            "Failed to set the 'interestForElement' property on 'HTMLAnchorElement': parameter 1 is not of type 'Element'."
        else
            "Failed to set the 'interestForElement' property on 'HTMLAreaElement': parameter 1 is not of type 'Element'.");
    }
    * = JS_SetPropertyStr(ctx, this_val, "_interestForElement", JS_DupValue(ctx, v));
    const k = jsNewString(ctx, "interestfor");
    const empty = jsNewString(ctx, "");
    const r = b2CallMethod2(ctx, this_val, "setAttribute", k, empty);
    JS_FreeValue(ctx, k);
    JS_FreeValue(ctx, empty);
    if (jsIsException(r)) b2ClearExc(ctx) else JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_a_get_interest_for_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "A")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return b2GetInterestForElement(ctx, this_val);
}
@c fn qjs_a_set_interest_for_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "A")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return b2SetInterestForElement(ctx, this_val, argc, argv, "HTMLAnchorElement");
}
@c fn qjs_area_get_interest_for_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "AREA")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return b2GetInterestForElement(ctx, this_val);
}
@c fn qjs_area_set_interest_for_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "AREA")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return b2SetInterestForElement(ctx, this_val, argc, argv, "HTMLAreaElement");
}

@c fn qjs_area_href_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "AREA")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hyperlink_href_get(ctx, this_val, argc, argv);
}
@c fn qjs_area_href_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "AREA")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hyperlink_href_set(ctx, this_val, argc, argv);
}
@c fn qjs_area_tostring(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "AREA")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hyperlink_tostring(ctx, this_val, argc, argv);
}
@c fn qjs_area_referrer_policy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "AREA")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_referrer_policy_get(ctx, this_val, argc, argv);
}
@c fn qjs_area_referrer_policy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "AREA")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_referrer_policy_set(ctx, this_val, argc, argv);
}

@c fn qjs_link_href_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hyperlink_href_get(ctx, this_val, argc, argv);
}
@c fn qjs_link_href_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hyperlink_href_set(ctx, this_val, argc, argv);
}
@c fn qjs_link_disabled_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_reflect_bool_disabled_get(ctx, this_val, argc, argv);
}
@c fn qjs_link_cross_origin_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_cross_origin_get(ctx, this_val, argc, argv);
}
@c fn qjs_link_cross_origin_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_cross_origin_set(ctx, this_val, argc, argv);
}
@c fn qjs_link_referrer_policy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_referrer_policy_get(ctx, this_val, argc, argv);
}
@c fn qjs_link_referrer_policy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_referrer_policy_set(ctx, this_val, argc, argv);
}

@c fn qjs_script_cross_origin_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_cross_origin_get(ctx, this_val, argc, argv);
}
@c fn qjs_script_cross_origin_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_cross_origin_set(ctx, this_val, argc, argv);
}
@c fn qjs_script_text_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_anchor_text_get(ctx, this_val, argc, argv);
}
@c fn qjs_script_text_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const checked_v = ttRequireScript(ctx, raw_v, "HTMLScriptElement text");
    if (jsIsException(checked_v)) return jsException();
    defer JS_FreeValue(ctx, checked_v);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, checked_v, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    const text_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, text_js);
    unsafe {
        * = JS_SetPropertyStr(ctx, this_val, "_capsurf_tt_script_trusted_text", JS_DupValue(ctx, text_js));
    }
    const r = scriptCallProtoSetter(ctx, this_val, "Node", "textContent", text_js);
    if (!jsIsException(r) && s.len > 0) scriptMaybeExecuteConnected(ctx, this_val);
    return r;
}
fn scriptMaybeExecuteConnected(ctx: *JSContext, script_el: JSValue) {
    const conn_v = unsafe { JS_GetPropertyStr(ctx, script_el, "isConnected") };
    const is_conn = JS_ToBool(ctx, conn_v) > 0;
    JS_FreeValue(ctx, conn_v);
    const started_v = unsafe { JS_GetPropertyStr(ctx, script_el, "_alreadyStarted") };
    const already = JS_ToBool(ctx, started_v) > 0;
    JS_FreeValue(ctx, started_v);
    if (!is_conn || already) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const exec_fn = unsafe { JS_GetPropertyStr(ctx, g, "executeConnectedScripts") };
    if (JS_IsFunction(ctx, exec_fn)) {
        let a: [1]JSValue = [script_el];
        const er = unsafe { JS_Call(ctx, exec_fn, g, 1, @ptrCast(&a[0])) };
        if (jsIsException(er)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, er);
    }
    JS_FreeValue(ctx, exec_fn);
}
fn scriptCallProtoGetter(ctx: *JSContext, this_val: JSValue, ctor_name: [*:0]const u8, prop_name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    defer JS_FreeValue(ctx, gopd);
    const base_ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, base_ctor);
    const base_proto = unsafe { JS_GetPropertyStr(ctx, base_ctor, "prototype") };
    defer JS_FreeValue(ctx, base_proto);
    if (JS_IsFunction(ctx, gopd) && isObjectOrFunction(base_proto)) {
        const pn = jsNewString(ctx, std.mem.span(prop_name));
        defer JS_FreeValue(ctx, pn);
        let a: [2]JSValue = [base_proto, pn];
        const desc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&a[0])) };
        if (!jsIsException(desc) && isObjectOrFunction(desc)) {
            const gf = unsafe { JS_GetPropertyStr(ctx, desc, "get") };
            JS_FreeValue(ctx, desc);
            if (JS_IsFunction(ctx, gf)) {
                let d: [1]JSValue = [jsUndefined()];
                const r = unsafe { JS_Call(ctx, gf, this_val, 0, @ptrCast(&d[0])) };
                JS_FreeValue(ctx, gf);
                return r;
            }
            JS_FreeValue(ctx, gf);
        } else if (jsIsException(desc)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, desc);
        }
    }
    return jsNewString(ctx, "");
}
fn scriptCallProtoSetter(ctx: *JSContext, this_val: JSValue, ctor_name: [*:0]const u8, prop_name: [*:0]const u8, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    defer JS_FreeValue(ctx, gopd);
    const base_ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, base_ctor);
    const base_proto = unsafe { JS_GetPropertyStr(ctx, base_ctor, "prototype") };
    defer JS_FreeValue(ctx, base_proto);
    if (JS_IsFunction(ctx, gopd) && isObjectOrFunction(base_proto)) {
        const pn = jsNewString(ctx, std.mem.span(prop_name));
        defer JS_FreeValue(ctx, pn);
        let a: [2]JSValue = [base_proto, pn];
        const desc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&a[0])) };
        if (!jsIsException(desc) && isObjectOrFunction(desc)) {
            const sf = unsafe { JS_GetPropertyStr(ctx, desc, "set") };
            JS_FreeValue(ctx, desc);
            if (JS_IsFunction(ctx, sf)) {
                let sa: [1]JSValue = [val];
                const r = unsafe { JS_Call(ctx, sf, this_val, 1, @ptrCast(&sa[0])) };
                JS_FreeValue(ctx, sf);
                return r;
            }
            JS_FreeValue(ctx, sf);
        } else if (jsIsException(desc)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, desc);
        }
    }
    return jsUndefined();
}
@c fn qjs_script_tc_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return scriptCallProtoGetter(ctx, this_val, "Node", "textContent");
}
@c fn qjs_script_tc_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const checked_v = ttRequireScript(ctx, raw_v, "HTMLScriptElement textContent");
    if (jsIsException(checked_v)) return jsException();
    defer JS_FreeValue(ctx, checked_v);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, checked_v, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    const text_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, text_js);
    unsafe {
        * = JS_SetPropertyStr(ctx, this_val, "_capsurf_tt_script_trusted_text", JS_DupValue(ctx, text_js));
    }
    const r = scriptCallProtoSetter(ctx, this_val, "Node", "textContent", text_js);
    if (!jsIsException(r) && s.len > 0) scriptMaybeExecuteConnected(ctx, this_val);
    return r;
}
@c fn qjs_script_it_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return scriptCallProtoGetter(ctx, this_val, "HTMLElement", "innerText");
}
@c fn qjs_script_it_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const checked_v = ttRequireScript(ctx, raw_v, "HTMLScriptElement innerText");
    if (jsIsException(checked_v)) return jsException();
    defer JS_FreeValue(ctx, checked_v);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, checked_v, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    const text_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, text_js);
    unsafe {
        * = JS_SetPropertyStr(ctx, this_val, "_capsurf_tt_script_trusted_text", JS_DupValue(ctx, text_js));
    }
    const r = scriptCallProtoSetter(ctx, this_val, "HTMLElement", "innerText", text_js);
    if (!jsIsException(r) && s.len > 0) scriptMaybeExecuteConnected(ctx, this_val);
    return r;
}
@c fn qjs_script_referrer_policy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_referrer_policy_get(ctx, this_val, argc, argv);
}
@c fn qjs_script_referrer_policy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_referrer_policy_set(ctx, this_val, argc, argv);
}

fn installHyperlinkDecompositionBranded(ctx: *JSContext, proto: JSValue, brand: i32) {
    if (brand == B2_BRAND_A) {
        webidlDefineGetterSetter(ctx, proto, "href", qjs_a_href_get, qjs_a_href_set);
    } else if (brand == B2_BRAND_AREA) {
        webidlDefineGetterSetter(ctx, proto, "href", qjs_area_href_get, qjs_area_href_set);
    } else if (brand == B2_BRAND_LINK) {
        webidlDefineGetterSetter(ctx, proto, "href", qjs_link_href_get, qjs_link_href_set);
    } else {
        webidlDefineGetterSetter(ctx, proto, "href", qjs_hyperlink_href_get, qjs_hyperlink_href_set);
    }
    let dummy: [1]JSValue = [jsUndefined()];
    let i: usize = 0;
    while (i < URL_DECOMP_PROPS.len) : (i += 1) {
        const pname = URL_DECOMP_PROPS[i].ptr;
        const atom = unsafe { JS_NewAtom(ctx, pname) };
        const magic = (brand << 8) | (@as(i32, @intCast(i)) & 0xFF);
        const g = unsafe { JS_NewCFunctionData2(ctx, qjs_hyperlink_part_get, pname, 0, magic, 0, @ptrCast(&dummy[0])) };
        const s = if (i == 0) jsUndefined() else unsafe { JS_NewCFunctionData2(ctx, qjs_hyperlink_part_set, pname, 1, magic, 0, @ptrCast(&dummy[0])) };
        * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_C_W_E);
        JS_FreeAtom(ctx, atom);
    }
    if (brand == B2_BRAND_A) {
        webidlDefineMethod(ctx, proto, "toString", qjs_a_tostring, 0);
    } else if (brand == B2_BRAND_AREA) {
        webidlDefineMethod(ctx, proto, "toString", qjs_area_tostring, 0);
    } else if (brand == B2_BRAND_LINK) {
        // HTMLLinkElement has no stringifier in the HTML spec; inherit Object.prototype.toString.
    } else {
        webidlDefineMethod(ctx, proto, "toString", qjs_hyperlink_tostring, 0);
    }
}

fn installHyperlinkDecomposition(ctx: *JSContext, proto: JSValue) {
    installHyperlinkDecompositionBranded(ctx, proto, B2_BRAND_NONE);
}

// ============================================================================
// Anchor & Base & Script & Style & Link Specific Accessors
// ============================================================================

@c fn qjs_anchor_text_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const tc = unsafe { JS_GetPropertyStr(ctx, this_val, "textContent") };
    if (jsIsNull(tc) || jsIsUndefined(tc)) {
        JS_FreeValue(ctx, tc);
        return jsNewString(ctx, "");
    }
    return tc;
}

@c fn qjs_anchor_text_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!isObjectOrFunction(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "textContent", jsNewString(ctx, s)); }
    return jsUndefined();
}

@c fn qjs_base_href_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "base")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let doc_url = jsUndefined();
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (isObjectOrFunction(doc)) {
        const u = unsafe { JS_GetPropertyStr(ctx, doc, "URL") };
        if (!jsIsUndefined(u) && !jsIsNull(u)) {
            doc_url = u;
        } else {
            JS_FreeValue(ctx, u);
            const loc = unsafe { JS_GetPropertyStr(ctx, doc, "location") };
            if (isObjectOrFunction(loc)) {
                doc_url = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
            }
            JS_FreeValue(ctx, loc);
        }
    }
    JS_FreeValue(ctx, doc);
    if (jsIsUndefined(doc_url) || jsIsNull(doc_url)) {
        doc_url = jsNewString(ctx, "about:blank");
    }
    defer JS_FreeValue(ctx, doc_url);

    const raw = callGetAttribute(ctx, this_val, "href");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        return JS_DupValue(ctx, doc_url);
    }
    const alloc = std.heap.c_allocator;
    if (rs_buf := jsToOwnedBytes(ctx, raw, alloc)) {
        const rs = rs_buf.asSlice();
        const trimmed = std.mem.trim(u8, rs, " \t\n\r\x0c");
        if (trimmed.len == 0) return JS_DupValue(ctx, doc_url);
        const tr_js = jsNewString(ctx, trimmed);
        defer JS_FreeValue(ctx, tr_js);
        const u = newURLObject(ctx, tr_js, doc_url);
        if (!jsIsException(u) && isObjectOrFunction(u)) {
            defer JS_FreeValue(ctx, u);
            const h = unsafe { JS_GetPropertyStr(ctx, u, "href") };
            if (!jsIsUndefined(h) && !jsIsException(h)) return h;
            JS_FreeValue(ctx, h);
        } else {
            if (jsIsException(u)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                JS_FreeValue(ctx, u);
            }
        }
    }
    return JS_DupValue(ctx, raw);
}

@c fn qjs_base_href_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "base")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "href", v);
}

// ============================================================================
// HTMLImageElement & Image Constructor
// ============================================================================

fn parsePngDimensions(bytes: []const u8): struct { ok: bool, w: u32, h: u32 } {
    if (bytes.len >= 24 &&
        bytes[0] == 0x89 && bytes[1] == 0x50 && bytes[2] == 0x4e && bytes[3] == 0x47 &&
        bytes[4] == 0x0d && bytes[5] == 0x0a && bytes[6] == 0x1a && bytes[7] == 0x0a &&
        bytes[12] == 0x49 && bytes[13] == 0x48 && bytes[14] == 0x44 && bytes[15] == 0x52) {
        const w = (@as(u32, bytes[16]) << 24) | (@as(u32, bytes[17]) << 16) | (@as(u32, bytes[18]) << 8) | @as(u32, bytes[19]);
        const h = (@as(u32, bytes[20]) << 24) | (@as(u32, bytes[21]) << 16) | (@as(u32, bytes[22]) << 8) | @as(u32, bytes[23]);
        return .{ ok: true, w: w, h: h };
    }
    return .{ ok: false, w: 0, h: 0 };
}

fn decodeBase64Prefix(b64: []const u8, out: []u8): usize {
    let tbl: [256]u8 = undefined;
    let k: usize = 0;
    while (k < 256) : (k += 1) tbl[k] = 255;
    const alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let ai: u8 = 0;
    while (ai < 64) : (ai += 1) tbl[alpha[ai]] = ai;

    let p: usize = 0;
    let buf: u32 = 0;
    let bits: u5 = 0;
    for (ch of b64) {
        if (ch == '=') break;
        const v = tbl[ch];
        if (v == 255) continue;
        buf = (buf << 6) | @as(u32, v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (p < out.len) {
                out[p] = @as(u8, @truncate(buf >> bits));
                p += 1;
            } else {
                break;
            }
        }
    }
    return p;
}

fn asciiContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(haystack[i..(i + needle.len)], needle)) return true;
    }
    return false;
}

fn b2AsciiStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn b2AsciiEndsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return std.ascii.eqlIgnoreCase(s[(s.len - suffix.len)..], suffix);
}

fn b2IsBase64Char(c: u8): bool {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/';
}

fn b2DecodeBase64ToBytes(b64: []const u8, alloc: std.mem.Allocator): OwnedBytes? {
    let tbl: [256]u8 = undefined;
    let k: usize = 0;
    while (k < 256) : (k += 1) tbl[k] = 0;
    const alpha = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let ai: u8 = 0;
    while (ai < 64) : (ai += 1) tbl[alpha[ai]] = ai;

    let clean_len: usize = 0;
    for (ch of b64) {
        if (b2IsBase64Char(ch)) clean_len += 1;
    }
    if (clean_len == 0) return null;
    const max_out = (clean_len * 3) / 4 + 4;
    let out = OwnedBytes.init(alloc);
    out.reserve(max_out) catch return null;
    let buf: u32 = 0;
    let bits: u5 = 0;
    for (ch of b64) {
        if (ch == '=') break;
        if (!b2IsBase64Char(ch)) continue;
        buf = (buf << 6) | @as(u32, tbl[ch]);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.appendByte(@as(u8, @truncate(buf >> bits))) catch return null;
        }
    }
    return out;
}

fn b2HexVal(c: u8): u8? {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return null;
}

fn b2DecodeUriComponentAlloc(s: []const u8, alloc: std.mem.Allocator): OwnedBytes? {
    let out = OwnedBytes.init(alloc);
    out.reserve(s.len) catch return null;
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == '%' && i + 2 < s.len) {
            if (hi := b2HexVal(s[i + 1])) {
                if (lo := b2HexVal(s[i + 2])) {
                    out.appendByte(@as(u8, @intCast((hi << 4) | lo))) catch return null;
                    i += 3;
                    continue;
                }
            }
        }
        out.appendByte(s[i]) catch return null;
        i += 1;
    }
    return out;
}

fn b2FindSvgOpenTag(svg: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i + 4 <= svg.len) : (i += 1) {
        if (svg[i] == '<' && b2AsciiStartsWithIgnoreCase(svg[(i + 1)..], "svg")) {
            const after = if (i + 4 < svg.len) svg[i + 4] else ' ';
            if (after <= 32 || after == '>' || after == '/') {
                let j = i + 4;
                while (j < svg.len && svg[j] != '>') : (j += 1) {}
                if (j < svg.len) {
                    return svg[i..(j + 1)];
                }
            }
        }
    }
    return null;
}

fn b2IsWordChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

fn b2ExtractSvgAttrValue(tag: []const u8, attr_name: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i + attr_name.len <= tag.len) : (i += 1) {
        if (b2AsciiStartsWithIgnoreCase(tag[i..], attr_name)) {
            if (i > 0 && b2IsWordChar(tag[i - 1])) continue;
            let j = i + attr_name.len;
            while (j < tag.len && tag[j] <= 32) : (j += 1) {}
            if (j >= tag.len || tag[j] != '=') continue;
            j += 1;
            while (j < tag.len && tag[j] <= 32) : (j += 1) {}
            if (j >= tag.len) return null;
            const q = tag[j];
            if (q == '"' || q == '\'') {
                j += 1;
                const start = j;
                while (j < tag.len && tag[j] != q) : (j += 1) {}
                return std.mem.trim(u8, tag[start..j], " \t\r\n");
            } else {
                const start = j;
                while (j < tag.len && tag[j] > 32 && tag[j] != '>') : (j += 1) {}
                return std.mem.trim(u8, tag[start..j], " \t\r\n");
            }
        }
    }
    return null;
}

fn b2ParsePxFloat(s: []const u8): f64? {
    let t = std.mem.trim(u8, s, " \t\r\n");
    if (b2AsciiEndsWithIgnoreCase(t, "px")) {
        t = std.mem.trim(u8, t[0..(t.len - 2)], " \t\r\n");
    }
    if (t.len == 0) return null;
    const v = std.fmt.parseFloat(f64, t) catch return null;
    if (std.math.isNan(v) || std.math.isInf(v)) return null;
    return v;
}

fn b2RoundPositive(v: f64): u32 {
    if (v <= 0.0) return 0;
    return @as(u32, @intFromFloat(@round(v)));
}

fn sniffDataUrlImageDims(url: []const u8): struct { ok: bool, w: u32, h: u32 } {
    if (!std.mem.startsWith(u8, url, "data:")) return .{ ok: false, w: 0, h: 0 };
    const comma = std.mem.indexOfScalar(u8, url, ',') orelse return .{ ok: false, w: 0, h: 0 };
    const meta = url[5..comma];
    const raw = url[(comma + 1)..];
    if (asciiContainsIgnoreCase(meta, "image/png") || asciiContainsIgnoreCase(meta, ";base64")) {
        let decoded: [48]u8 = undefined;
        const n = decodeBase64Prefix(raw[0..@min(raw.len, 64)], decoded[0..]);
        const pd = parsePngDimensions(decoded[0..n]);
        if (pd.ok) return .{ ok: true, w: pd.w, h: pd.h };
    }
    if (asciiContainsIgnoreCase(meta, "image/svg+xml")) {
        const alloc = std.heap.c_allocator;
        let owned_svg: OwnedBytes? = null;
        let svg_text: []const u8 = raw;
        if (asciiContainsIgnoreCase(meta, ";base64")) {
            if (dec_bytes := b2DecodeBase64ToBytes(raw, alloc)) {
                owned_svg = dec_bytes;
                svg_text = owned_svg.?.asSlice();
            } else {
                return .{ ok: false, w: 0, h: 0 };
            }
        } else {
            if (dec_str := b2DecodeUriComponentAlloc(raw, alloc)) {
                owned_svg = dec_str;
                svg_text = owned_svg.?.asSlice();
            }
        }

        const svg_tag = b2FindSvgOpenTag(svg_text) orelse {
            return .{ ok: false, w: 0, h: 0 };
        };

        let has_w = false;
        let w_attr: f64 = 0.0;
        if (ws := b2ExtractSvgAttrValue(svg_tag, "width")) {
            if (wv := b2ParsePxFloat(ws)) {
                if (wv > 0.0) {
                    has_w = true;
                    w_attr = wv;
                }
            }
        }
        let has_h = false;
        let h_attr: f64 = 0.0;
        if (hs := b2ExtractSvgAttrValue(svg_tag, "height")) {
            if (hv := b2ParsePxFloat(hs)) {
                if (hv > 0.0) {
                    has_h = true;
                    h_attr = hv;
                }
            }
        }
        let has_vb = false;
        let vb_w: f64 = 0.0;
        let vb_h: f64 = 0.0;
        if (vbs := b2ExtractSvgAttrValue(svg_tag, "viewBox")) {
            let nums: [4]f64 = [0.0, 0.0, 0.0, 0.0];
            let nc: usize = 0;
            let vi: usize = 0;
            while (vi < vbs.len && nc < 4) {
                while (vi < vbs.len && (vbs[vi] <= 32 || vbs[vi] == ',')) : (vi += 1) {}
                if (vi >= vbs.len) break;
                const ns = vi;
                while (vi < vbs.len && vbs[vi] > 32 && vbs[vi] != ',') : (vi += 1) {}
                if (nv := std.fmt.parseFloat(f64, vbs[ns..vi]) catch null) {
                    nums[nc] = nv;
                    nc += 1;
                } else {
                    break;
                }
            }
            if (nc == 4 && nums[2] > 0.0 && nums[3] > 0.0) {
                has_vb = true;
                vb_w = nums[2];
                vb_h = nums[3];
            }
        }

        if (has_w && has_h) {
            return .{ ok: true, w: b2RoundPositive(w_attr), h: b2RoundPositive(h_attr) };
        }
        if (has_w && has_vb) {
            return .{ ok: true, w: b2RoundPositive(w_attr), h: b2RoundPositive((w_attr * vb_h) / vb_w) };
        }
        if (has_h && has_vb) {
            return .{ ok: true, w: b2RoundPositive((h_attr * vb_w) / vb_h), h: b2RoundPositive(h_attr) };
        }
        if (has_w) {
            return .{ ok: true, w: b2RoundPositive(w_attr), h: 150 };
        }
        if (has_h) {
            return .{ ok: true, w: 300, h: b2RoundPositive(h_attr) };
        }
        if (has_vb) {
            if (vb_w * 150.0 >= vb_h * 300.0) {
                return .{ ok: true, w: 300, h: b2RoundPositive((300.0 * vb_h) / vb_w) };
            }
            return .{ ok: true, w: b2RoundPositive((150.0 * vb_w) / vb_h), h: 150 };
        }
        return .{ ok: true, w: 300, h: 150 };
    }
    return .{ ok: false, w: 0, h: 0 };
}

fn getImageResolvedDims(ctx: *JSContext, img: JSValue): struct { w: i32, h: i32 } {
    const ld = unsafe { JS_GetPropertyStr(ctx, img, "_lastDims") };
    defer JS_FreeValue(ctx, ld);
    if (isObjectOrFunction(ld)) {
        const wv = unsafe { JS_GetPropertyStr(ctx, ld, "width") };
        const hv = unsafe { JS_GetPropertyStr(ctx, ld, "height") };
        defer JS_FreeValue(ctx, wv);
        defer JS_FreeValue(ctx, hv);
        let w: i32 = 0;
        let h: i32 = 0;
        * = JS_ToInt32(ctx, &w, wv);
        * = JS_ToInt32(ctx, &h, hv);
        if (w > 0 || h > 0) return .{ w: w, h: h };
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const get_dims_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getImageResolvedDimensions") };
    defer JS_FreeValue(ctx, get_dims_fn);
    if (JS_IsFunction(ctx, get_dims_fn)) {
        let args: [1]JSValue = [img];
        const res = JS_Call(ctx, get_dims_fn, g, 1, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, res);
        if (jsIsException(res)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else if (isObjectOrFunction(res)) {
            const wv = unsafe { JS_GetPropertyStr(ctx, res, "width") };
            const hv = unsafe { JS_GetPropertyStr(ctx, res, "height") };
            defer JS_FreeValue(ctx, wv);
            defer JS_FreeValue(ctx, hv);
            let w: i32 = 0;
            let h: i32 = 0;
            * = JS_ToInt32(ctx, &w, wv);
            * = JS_ToInt32(ctx, &h, hv);
            return .{ w: w, h: h };
        }
    }
    const raw_src = callGetAttribute(ctx, img, "src");
    defer JS_FreeValue(ctx, raw_src);
    if (!jsIsNull(raw_src) && !jsIsUndefined(raw_src)) {
        const alloc = std.heap.c_allocator;
        if (s_buf := jsToOwnedBytes(ctx, raw_src, alloc)) {
            const sd = sniffDataUrlImageDims(s_buf.asSlice());
            if (sd.ok) return .{ w: @as(i32, @intCast(sd.w)), h: @as(i32, @intCast(sd.h)) };
        }
    }
    return .{ w: 0, h: 0 };
}

@c fn qjs_img_cross_origin_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_cross_origin_get(ctx, this_val, argc, argv);
}
@c fn qjs_img_cross_origin_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_cross_origin_set(ctx, this_val, argc, argv);
}
@c fn qjs_img_referrer_policy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_referrer_policy_get(ctx, this_val, argc, argv);
}
@c fn qjs_img_referrer_policy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_referrer_policy_set(ctx, this_val, argc, argv);
}

@c fn qjs_img_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "src");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    return resolveUrlSimpleJS(ctx, this_val, raw, "http://localhost/");
}

@c fn qjs_img_src_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    const js_s = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, js_s);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_lastCandidate", jsUndefined()); }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_lastDims", jsUndefined()); }
    callSetAttribute(ctx, this_val, "src", js_s);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const loader = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_triggerImageLoad") };
    defer JS_FreeValue(ctx, loader);
    if (JS_IsFunction(ctx, loader)) {
        const res = jsCall3(ctx, loader, jsUndefined(), this_val, js_s, jsBool(true));
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

@c fn qjs_img_srcset_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    * = htmlReflectSetStr(ctx, this_val, "srcset", v);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const loader = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_triggerImageLoad") };
    defer JS_FreeValue(ctx, loader);
    if (JS_IsFunction(ctx, loader)) {
        const cur = unsafe { JS_GetPropertyStr(ctx, this_val, "currentSrc") };
        defer JS_FreeValue(ctx, cur);
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, cur, 0);
        if (ptr != null) {
            JS_FreeCString(ctx, ptr);
            if (len > 0) {
                const res = jsCall3(ctx, loader, jsUndefined(), this_val, cur, jsBool(true));
                JS_FreeValue(ctx, res);
                return jsUndefined();
            }
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_imgComplete", jsBool(true)); }
    return jsUndefined();
}

@c fn qjs_img_current_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sel_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_selectImageSource") };
    defer JS_FreeValue(ctx, sel_fn);
    if (JS_IsFunction(ctx, sel_fn)) {
        const cand = jsCall1(ctx, sel_fn, jsUndefined(), this_val);
        defer JS_FreeValue(ctx, cand);
        if (!jsIsNull(cand) && !jsIsUndefined(cand)) {
            return resolveUrlSimpleJS(ctx, this_val, cand, "http://localhost/");
        }
        return jsNewString(ctx, "");
    }
    return qjs_img_src_get(ctx, this_val, 0, argv);
}

@c fn qjs_img_natural_width_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = getImageResolvedDims(ctx, this_val);
    return jsInt(if (d.w > 0) d.w else 0);
}

@c fn qjs_img_natural_height_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const d = getImageResolvedDims(ctx, this_val);
    return jsInt(if (d.h > 0) d.h else 0);
}

@c fn qjs_img_width_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const attr = callGetAttribute(ctx, this_val, "width");
    defer JS_FreeValue(ctx, attr);
    if (!jsIsNull(attr) && !jsIsUndefined(attr)) {
        let len: usize = 0;
        const p = JS_ToCStringLen2(ctx, &len, attr, 0);
        if (p == null) return jsInt(0);
        defer unsafe { JS_FreeCString(ctx, @ptrCast(p)); }
        return jsInt(@as(i32, @intCast(b2ParseReflectUint(unsafe { p.?[0..len] }))));
    }
    return qjs_img_natural_width_get(ctx, this_val, 0, argv);
}

@c fn qjs_img_width_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let n: i32 = 0;
    const ret = unsafe { JS_ToInt32(ctx, &n, v) };
    if (ret < 0) return jsException();
    const u: u32 = @bitCast(n);
    const out_u: u32 = if (u > 2147483647) 0 else u;
    let buf: [24]u8 = @splat(0);
    const s = std.fmt.bufPrint(buf[0..], "{d}", .{out_u}) catch "0";
    const s_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, s_js);
    callSetAttribute(ctx, this_val, "width", s_js);
    return jsUndefined();
}

@c fn qjs_img_height_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const attr = callGetAttribute(ctx, this_val, "height");
    defer JS_FreeValue(ctx, attr);
    if (!jsIsNull(attr) && !jsIsUndefined(attr)) {
        let len: usize = 0;
        const p = JS_ToCStringLen2(ctx, &len, attr, 0);
        if (p == null) return jsInt(0);
        defer unsafe { JS_FreeCString(ctx, @ptrCast(p)); }
        return jsInt(@as(i32, @intCast(b2ParseReflectUint(unsafe { p.?[0..len] }))));
    }
    return qjs_img_natural_height_get(ctx, this_val, 0, argv);
}

@c fn qjs_img_height_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let n: i32 = 0;
    const ret = unsafe { JS_ToInt32(ctx, &n, v) };
    if (ret < 0) return jsException();
    const u: u32 = @bitCast(n);
    const out_u: u32 = if (u > 2147483647) 0 else u;
    let buf: [24]u8 = @splat(0);
    const s = std.fmt.bufPrint(buf[0..], "{d}", .{out_u}) catch "0";
    const s_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, s_js);
    callSetAttribute(ctx, this_val, "height", s_js);
    return jsUndefined();
}

@c fn qjs_img_complete_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!callHasAttribute(ctx, this_val, "srcset")) {
        const src = callGetAttribute(ctx, this_val, "src");
        defer JS_FreeValue(ctx, src);
        if (jsIsNull(src) || jsIsUndefined(src)) return jsBool(true);
        let l: usize = 0;
        const p = JS_ToCStringLen2(ctx, &l, src, 0);
        if (p != null) {
            JS_FreeCString(ctx, p);
            if (l == 0) return jsBool(true);
        }
    }
    const ic = unsafe { JS_GetPropertyStr(ctx, this_val, "_imgComplete") };
    defer JS_FreeValue(ctx, ic);
    if (!jsIsUndefined(ic)) {
        return jsBool(JS_ToBool(ctx, ic) > 0);
    }
    return jsBool(true);
}

@c fn qjs_img_decoding_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = callGetAttribute(ctx, this_val, "decoding");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNewString(ctx, "auto");
    let l: usize = 0;
    const p = JS_ToCStringLen2(ctx, &l, v, 0);
    if (p == null) return jsNewString(ctx, "auto");
    defer JS_FreeCString(ctx, p);
    const s = unsafe { p.?[0..l] };
    if (asciiLowerEq(s, "sync")) return jsNewString(ctx, "sync");
    if (asciiLowerEq(s, "async")) return jsNewString(ctx, "async");
    return jsNewString(ctx, "auto");
}

@c fn qjs_img_decoding_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "decoding", v);
}

@c fn qjs_img_loading_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = callGetAttribute(ctx, this_val, "loading");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNewString(ctx, "eager");
    let l: usize = 0;
    const p = JS_ToCStringLen2(ctx, &l, v, 0);
    if (p == null) return jsNewString(ctx, "eager");
    defer JS_FreeCString(ctx, p);
    const s = unsafe { p.?[0..l] };
    if (asciiLowerEq(s, "lazy")) return jsNewString(ctx, "lazy");
    return jsNewString(ctx, "eager");
}

@c fn qjs_img_loading_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "loading", v);
}

@c fn qjs_img_decode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) {
        let resolvers: [2]JSValue = [jsUndefined(), jsUndefined()];
        const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&resolvers[0]) });
        if (jsIsException(promise)) return promise;
        const resolve_fn = resolvers[0];
        const reject_fn = resolvers[1];
        defer JS_FreeValue(ctx, resolve_fn);
        defer JS_FreeValue(ctx, reject_fn);

        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const te_ctor = unsafe { JS_GetPropertyStr(ctx, g, "TypeError") };
        defer JS_FreeValue(ctx, te_ctor);
        let err_obj = jsNewString(ctx, "Illegal invocation");
        if (JS_IsFunction(ctx, te_ctor)) {
            let eargs: [1]JSValue = [err_obj];
            const constructed = JS_CallConstructor(ctx, te_ctor, 1, unsafe { @ptrCast(&eargs[0]) });
            JS_FreeValue(ctx, err_obj);
            err_obj = constructed;
        }
        const rres = jsCall1(ctx, reject_fn, jsUndefined(), err_obj);
        JS_FreeValue(ctx, err_obj);
        JS_FreeValue(ctx, rres);
        return promise;
    }

    let resolvers: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&resolvers[0]) });
    if (jsIsException(promise)) return promise;
    const resolve_fn = resolvers[0];
    const reject_fn = resolvers[1];
    defer JS_FreeValue(ctx, resolve_fn);
    defer JS_FreeValue(ctx, reject_fn);

    const cur = qjs_img_current_src_get(ctx, this_val, 0, argv);
    defer JS_FreeValue(ctx, cur);
    let cur_len: usize = 0;
    const cur_ptr = JS_ToCStringLen2(ctx, &cur_len, cur, 0);
    if (cur_ptr != null) {
        JS_FreeCString(ctx, cur_ptr);
    }
    if (cur_len == 0) {
        const derr = webidlThrowDOMException(ctx, "The source image cannot be decoded.", "EncodingError");
        * = derr;
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const de_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMException") };
        defer JS_FreeValue(ctx, de_ctor);
        let err_obj = jsUndefined();
        if (JS_IsFunction(ctx, de_ctor)) {
            let eargs: [2]JSValue = [jsNewString(ctx, "The source image cannot be decoded."), jsNewString(ctx, "EncodingError")];
            err_obj = JS_CallConstructor(ctx, de_ctor, 2, unsafe { @ptrCast(&eargs[0]) });
            JS_FreeValue(ctx, eargs[0]);
            JS_FreeValue(ctx, eargs[1]);
        }
        const rres = jsCall1(ctx, reject_fn, jsUndefined(), err_obj);
        JS_FreeValue(ctx, err_obj);
        JS_FreeValue(ctx, rres);
        return promise;
    }

    const ic = unsafe { JS_GetPropertyStr(ctx, this_val, "_imgComplete") };
    const is_incomplete = ic.tag == JS_TAG_BOOL && JS_ToBool(ctx, ic) == 0;
    JS_FreeValue(ctx, ic);
    if (is_incomplete) {
        let waiters = unsafe { JS_GetPropertyStr(ctx, this_val, "_decodeWaiters") };
        if (!JS_IsArray(waiters)) {
            JS_FreeValue(ctx, waiters);
            waiters = JS_NewArray(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_decodeWaiters", JS_DupValue(ctx, waiters)); }
        }
        const wobj = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, wobj, "resolve", JS_DupValue(ctx, resolve_fn)); }
        unsafe { * = JS_SetPropertyStr(ctx, wobj, "reject", JS_DupValue(ctx, reject_fn)); }
        const wlen = getJsArrayLen(ctx, waiters);
        * = JS_SetPropertyUint32(ctx, waiters, wlen, wobj);
        JS_FreeValue(ctx, waiters);
        return promise;
    }

    const ie = unsafe { JS_GetPropertyStr(ctx, this_val, "_imgError") };
    const has_err = JS_ToBool(ctx, ie) > 0;
    JS_FreeValue(ctx, ie);
    const dims = getImageResolvedDims(ctx, this_val);
    if (!has_err && dims.w > 0 && dims.h > 0) {
        const rres = jsCall1(ctx, resolve_fn, jsUndefined(), jsUndefined());
        JS_FreeValue(ctx, rres);
        return promise;
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const de_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMException") };
    defer JS_FreeValue(ctx, de_ctor);
    let err_obj = jsUndefined();
    if (JS_IsFunction(ctx, de_ctor)) {
        let eargs: [2]JSValue = [jsNewString(ctx, "The source image cannot be decoded."), jsNewString(ctx, "EncodingError")];
        err_obj = JS_CallConstructor(ctx, de_ctor, 2, unsafe { @ptrCast(&eargs[0]) });
        JS_FreeValue(ctx, eargs[0]);
        JS_FreeValue(ctx, eargs[1]);
    }
    const rres = jsCall1(ctx, reject_fn, jsUndefined(), err_obj);
    JS_FreeValue(ctx, err_obj);
    JS_FreeValue(ctx, rres);
    return promise;
}

@c fn qjs_image_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);

    let img = jsUndefined();
    if (isObjectOrFunction(doc)) {
        const ce = unsafe { JS_GetPropertyStr(ctx, doc, "createElement") };
        defer JS_FreeValue(ctx, ce);
        if (JS_IsFunction(ctx, ce)) {
            const tag = jsNewString(ctx, "img");
            defer JS_FreeValue(ctx, tag);
            img = jsCall1(ctx, ce, doc, tag);
        }
    }
    if (jsIsUndefined(img) || jsIsException(img)) {
        if (!jsIsException(img)) {
            img = JS_NewObjectClass(ctx, g_html_image_element_class_id);
        } else {
            return img;
        }
    }
    if (!jsIsUndefined(new_target) && !jsIsNull(new_target)) {
        const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
        if (jsIsException(nt_proto)) {
            JS_FreeValue(ctx, img);
            return jsException();
        }
        if (isObjectOrFunction(nt_proto)) {
            * = JS_SetPrototype(ctx, img, nt_proto);
        }
        JS_FreeValue(ctx, nt_proto);
    }
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        unsafe { * = JS_SetPropertyStr(ctx, img, "width", JS_DupValue(ctx, argv[0])); }
    }
    if (argc >= 2 && !jsIsUndefined(unsafe { argv[1] })) {
        unsafe { * = JS_SetPropertyStr(ctx, img, "height", JS_DupValue(ctx, argv[1])); }
    }
    return img;
}

// ============================================================================
// HTMLCanvasElement
// ============================================================================

fn b2RequireCanvasBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!isObjectOrFunction(this_val)) return false;
    if (b2HasOwnConstructor(ctx, this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        b2ClearExc(ctx);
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
        b2ClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        b2ClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        b2ClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != 6) return false;
    const s = unsafe { ptr.?[0..6] };
    return std.ascii.eqlIgnoreCase(s, "canvas");
}

@c fn qjs_canvas_width_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireCanvasBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const attr = callGetAttribute(ctx, this_val, "width");
    defer JS_FreeValue(ctx, attr);
    if (jsIsNull(attr) || jsIsUndefined(attr)) return jsInt(300);
    let len: usize = 0;
    const p = JS_ToCStringLen2(ctx, &len, attr, 0);
    if (p == null) return jsInt(300);
    defer unsafe { JS_FreeCString(ctx, @ptrCast(p)); }
    const s = unsafe { p.?[0..len] };
    let i: usize = 0;
    while (i < s.len && b2IsAsciiWhitespace(s[i])) : (i += 1) {}
    if (i >= s.len) return jsInt(300);
    let neg = false;
    if (s[i] == '-') {
        neg = true;
        i += 1;
    } else if (s[i] == '+') {
        i += 1;
    }
    if (i >= s.len || s[i] < '0' || s[i] > '9') return jsInt(300);
    let acc: u64 = 0;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        const d: u64 = s[i] - '0';
        acc = acc * 10 + d;
        if (acc > 2147483647) return jsInt(300);
    }
    if (neg && acc != 0) return jsInt(300);
    return jsInt(@as(i32, @intCast(acc)));
}

fn canvasReflectSetUInt(ctx: *JSContext, this_val: JSValue, attr: []const u8, val: JSValue, default_val: i32): JSValue {
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, val) < 0) return jsException();
    let u_val: i32 = 0;
    if (!std.math.isNan(f) && !std.math.isInf(f)) {
        const trunc = @trunc(f);
        const mod_val = @mod(trunc, 4294967296.0);
        const norm_u: i64 = if (mod_val < 0.0) @as(i64, @intFromFloat(mod_val + 4294967296.0)) else @as(i64, @intFromFloat(mod_val));
        if (norm_u >= 0 && norm_u <= 2147483647) {
            u_val = @as(i32, @intCast(norm_u));
        } else {
            u_val = default_val;
        }
    }
    let buf: [32]u8 = undefined;
    const formatted = std.fmt.bufPrint(buf[0..], "{d}", .{u_val}) catch return jsUndefined();
    const js_s = jsNewString(ctx, formatted);
    defer JS_FreeValue(ctx, js_s);
    const res = elementNativeSetAttr(ctx, this_val, attr, js_s);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_canvas_width_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireCanvasBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const set_res = canvasReflectSetUInt(ctx, this_val, "width", v, 300);
    if (jsIsException(set_res)) return set_res;
    const ctx2d = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctx2d") };
    defer JS_FreeValue(ctx, ctx2d);
    if (isObjectOrFunction(ctx2d)) {
        unsafe { * = JS_SetPropertyStr(ctx, ctx2d, "_bitmap", jsNull()); }
        unsafe { * = JS_SetPropertyStr(ctx, ctx2d, "_bitmapWidth", jsInt(0)); }
        unsafe { * = JS_SetPropertyStr(ctx, ctx2d, "_bitmapHeight", jsInt(0)); }
        unsafe { * = JS_SetPropertyStr(ctx, ctx2d, "_originClean", jsBool(true)); }
    }
    return jsUndefined();
}

@c fn qjs_canvas_height_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireCanvasBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const attr = callGetAttribute(ctx, this_val, "height");
    defer JS_FreeValue(ctx, attr);
    if (jsIsNull(attr) || jsIsUndefined(attr)) return jsInt(150);
    let len: usize = 0;
    const p = JS_ToCStringLen2(ctx, &len, attr, 0);
    if (p == null) return jsInt(150);
    defer unsafe { JS_FreeCString(ctx, @ptrCast(p)); }
    const s = unsafe { p.?[0..len] };
    let i: usize = 0;
    while (i < s.len && b2IsAsciiWhitespace(s[i])) : (i += 1) {}
    if (i >= s.len) return jsInt(150);
    let neg = false;
    if (s[i] == '-') {
        neg = true;
        i += 1;
    } else if (s[i] == '+') {
        i += 1;
    }
    if (i >= s.len || s[i] < '0' || s[i] > '9') return jsInt(150);
    let acc: u64 = 0;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        const d: u64 = s[i] - '0';
        acc = acc * 10 + d;
        if (acc > 2147483647) return jsInt(150);
    }
    if (neg && acc != 0) return jsInt(150);
    return jsInt(@as(i32, @intCast(acc)));
}

@c fn qjs_canvas_height_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireCanvasBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const set_res = canvasReflectSetUInt(ctx, this_val, "height", v, 150);
    if (jsIsException(set_res)) return set_res;
    const ctx2d = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctx2d") };
    defer JS_FreeValue(ctx, ctx2d);
    if (isObjectOrFunction(ctx2d)) {
        unsafe { * = JS_SetPropertyStr(ctx, ctx2d, "_bitmap", jsNull()); }
        unsafe { * = JS_SetPropertyStr(ctx, ctx2d, "_bitmapWidth", jsInt(0)); }
        unsafe { * = JS_SetPropertyStr(ctx, ctx2d, "_bitmapHeight", jsInt(0)); }
        unsafe { * = JS_SetPropertyStr(ctx, ctx2d, "_originClean", jsBool(true)); }
    }
    return jsUndefined();
}

@c fn qjs_canvas_get_context(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireCanvasBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getContext' on 'HTMLCanvasElement': 1 argument required, but only 0 present.");
    const t_val = unsafe { argv[0] };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, t_val, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    const attrs = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    if (asciiLowerEq(s, "2d")) {
        const wgl1 = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctxWebGL") };
        const has_wgl1 = isObjectOrFunction(wgl1);
        JS_FreeValue(ctx, wgl1);
        if (has_wgl1) return jsNull();
        const wgl2 = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctxWebGL2") };
        const has_wgl2 = isObjectOrFunction(wgl2);
        JS_FreeValue(ctx, wgl2);
        if (has_wgl2) return jsNull();

        const existing = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctx2d") };
        if (isObjectOrFunction(existing)) return existing;
        JS_FreeValue(ctx, existing);

        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const factory = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_createCanvasRenderingContext2D") };
        defer JS_FreeValue(ctx, factory);
        if (!JS_IsFunction(ctx, factory)) return jsNull();
        const ctx2d = jsCall1(ctx, factory, jsUndefined(), this_val);
        if (!jsIsException(ctx2d) && isObjectOrFunction(ctx2d)) {
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_ctx2d", JS_DupValue(ctx, ctx2d)); }
        }
        return ctx2d;
    }

    if (asciiLowerEq(s, "webgl") || asciiLowerEq(s, "experimental-webgl")) {
        const existing_2d = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctx2d") };
        const has_2d = isObjectOrFunction(existing_2d);
        JS_FreeValue(ctx, existing_2d);
        if (has_2d) return jsNull();
        const existing_wgl2 = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctxWebGL2") };
        const has_wgl2 = isObjectOrFunction(existing_wgl2);
        JS_FreeValue(ctx, existing_wgl2);
        if (has_wgl2) return jsNull();

        const existing_wgl = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctxWebGL") };
        if (isObjectOrFunction(existing_wgl)) return existing_wgl;
        JS_FreeValue(ctx, existing_wgl);

        const gl = createWebGLContext(ctx, this_val, false, attrs);
        if (!jsIsException(gl) && isObjectOrFunction(gl)) {
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_ctxWebGL", JS_DupValue(ctx, gl)); }
        }
        return gl;
    }

    if (asciiLowerEq(s, "webgl2")) {
        const existing_2d = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctx2d") };
        const has_2d = isObjectOrFunction(existing_2d);
        JS_FreeValue(ctx, existing_2d);
        if (has_2d) return jsNull();
        const existing_wgl1 = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctxWebGL") };
        const has_wgl1 = isObjectOrFunction(existing_wgl1);
        JS_FreeValue(ctx, existing_wgl1);
        if (has_wgl1) return jsNull();

        const existing_wgl2 = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctxWebGL2") };
        if (isObjectOrFunction(existing_wgl2)) return existing_wgl2;
        JS_FreeValue(ctx, existing_wgl2);

        const gl2 = createWebGLContext(ctx, this_val, true, attrs);
        if (!jsIsException(gl2) && isObjectOrFunction(gl2)) {
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_ctxWebGL2", JS_DupValue(ctx, gl2)); }
        }
        return gl2;
    }

    return jsNull();
}

@c fn qjs_canvas_to_data_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireCanvasBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const wv = qjs_canvas_width_get(ctx, this_val, 0, argv);
    const hv = qjs_canvas_height_get(ctx, this_val, 0, argv);
    defer JS_FreeValue(ctx, wv);
    defer JS_FreeValue(ctx, hv);
    let w: i32 = 300;
    let h: i32 = 150;
    * = JS_ToInt32(ctx, &w, wv);
    * = JS_ToInt32(ctx, &h, hv);
    if (w <= 0 || h <= 0) return jsNewString(ctx, "data:,");

    const ctx2d = unsafe { JS_GetPropertyStr(ctx, this_val, "_ctx2d") };
    defer JS_FreeValue(ctx, ctx2d);
    if (isObjectOrFunction(ctx2d)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const enc = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_encode_png_base64") };
        defer JS_FreeValue(ctx, enc);
        let bm = unsafe { JS_GetPropertyStr(ctx, ctx2d, "_bitmap") };
        if (jsIsNull(bm) || jsIsUndefined(bm)) {
            JS_FreeValue(ctx, bm);
            const get_bm = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_canvas2d_get_bitmap") };
            defer JS_FreeValue(ctx, get_bm);
            if (JS_IsFunction(ctx, get_bm)) {
                bm = jsCall1(ctx, get_bm, jsUndefined(), ctx2d);
            } else {
                bm = jsNull();
            }
        }
        defer JS_FreeValue(ctx, bm);
        if (JS_IsFunction(ctx, enc) && !jsIsNull(bm) && !jsIsUndefined(bm)) {
            return jsCall3(ctx, enc, jsUndefined(), jsInt(w), jsInt(h), bm);
        }
    }
    return jsNewString(ctx, VALID_PNG_DATA_URL);
}

@c fn qjs_canvas_to_blob_cb(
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
    const cb = unsafe { func_data[0] };
    const data_url_js = unsafe { func_data[1] };

    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, data_url_js, 0);
    if (ptr == null) {
        const res = jsCall1(ctx, cb, jsUndefined(), jsNull());
        JS_FreeValue(ctx, res);
        return jsUndefined();
    }
    defer JS_FreeCString(ctx, ptr);
    const du = unsafe { ptr.?[0..len] };
    if (std.mem.eql(u8, du, "data:,")) {
        const res = jsCall1(ctx, cb, jsUndefined(), jsNull());
        JS_FreeValue(ctx, res);
        return jsUndefined();
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const blob_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Blob") };
    defer JS_FreeValue(ctx, blob_ctor);
    if (!JS_IsFunction(ctx, blob_ctor)) {
        const res = jsCall1(ctx, cb, jsUndefined(), jsNull());
        JS_FreeValue(ctx, res);
        return jsUndefined();
    }

    const comma = std.mem.indexOfScalar(u8, du, ',');
    const b64 = if (ci := comma) du[(ci + 1)..] else "";
    const alloc = std.heap.c_allocator;
    const max_bytes = (b64.len * 3) / 4 + 4;
    let buf_vec = OwnedBytes.init(alloc);
    buf_vec.reserve(max_bytes) catch {
        const err_res = jsCall1(ctx, cb, jsUndefined(), jsNull());
        JS_FreeValue(ctx, err_res);
        return jsUndefined();
    };
    const buf = buf_vec.buf[0..max_bytes];
    const n = decodeBase64Prefix(b64, buf);

    const ab = unsafe { JS_NewArrayBufferCopy(ctx, @ptrCast(buf.ptr), n) };
    defer JS_FreeValue(ctx, ab);
    const parts = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, parts);
    * = JS_SetPropertyUint32(ctx, parts, 0, JS_DupValue(ctx, ab));
    const opts = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, opts);
    unsafe { * = JS_SetPropertyStr(ctx, opts, "type", jsNewString(ctx, "image/png")); }
    let bargs: [2]JSValue = [parts, opts];
    const blob = JS_CallConstructor(ctx, blob_ctor, 2, unsafe { @ptrCast(&bargs[0]) });
    defer JS_FreeValue(ctx, blob);
    const cb_res = jsCall1(ctx, cb, jsUndefined(), blob);
    JS_FreeValue(ctx, cb_res);
    return jsUndefined();
}

@c fn qjs_canvas_to_blob(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireCanvasBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cb = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!JS_IsFunction(ctx, cb)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'toBlob' on 'HTMLCanvasElement': parameter 1 is not of type 'Function'.");
    }
    const du = qjs_canvas_to_data_url(ctx, this_val, 0, argv);
    if (jsIsException(du)) return du;
    defer JS_FreeValue(ctx, du);

    let fd: [2]JSValue = [cb, du];
    const runner = unsafe { JS_NewCFunctionData2(ctx, qjs_canvas_to_blob_cb, "toBlobCb", 0, 0, 2, @ptrCast(&fd[0])) };
    defer JS_FreeValue(ctx, runner);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const st = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
    defer JS_FreeValue(ctx, st);
    if (JS_IsFunction(ctx, st)) {
        const res = jsCall2(ctx, st, jsUndefined(), runner, jsInt(0));
        JS_FreeValue(ctx, res);
    } else {
        const res = jsCall0(ctx, runner, jsUndefined());
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

@c fn qjs_canvas_transfer_control(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireCanvasBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const oc_ctor = unsafe { JS_GetPropertyStr(ctx, g, "OffscreenCanvas") };
    defer JS_FreeValue(ctx, oc_ctor);
    if (!JS_IsFunction(ctx, oc_ctor)) {
        return webidlThrowDOMException(ctx, "OffscreenCanvas is not supported", "NotSupportedError");
    }
    const wv = qjs_canvas_width_get(ctx, this_val, 0, argv);
    const hv = qjs_canvas_height_get(ctx, this_val, 0, argv);
    let args: [2]JSValue = [wv, hv];
    const oc = JS_CallConstructor(ctx, oc_ctor, 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, wv);
    JS_FreeValue(ctx, hv);
    if (!jsIsException(oc) && isObjectOrFunction(oc)) {
        unsafe { * = JS_SetPropertyStr(ctx, oc, "__backingCanvas", JS_DupValue(ctx, this_val)); }
    }
    return oc;
}

// ============================================================================
// HTMLScriptElement
// ============================================================================

@c fn qjs_script_src_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "src");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    return resolveUrlSimpleJS(ctx, this_val, raw, "http://localhost/");
}

@c fn qjs_script_src_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const v = ttRequireAttrValue(ctx, "SCRIPT", "src", raw_val);
    if (jsIsException(v)) return jsException();
    defer JS_FreeValue(ctx, v);
    ttSetBypassNextAttrCheck(true);
    defer ttSetBypassNextAttrCheck(false);
    return htmlReflectSetStr(ctx, this_val, "src", v);
}

@c fn qjs_script_async_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const is_fa_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_isScriptForceAsync") };
    defer JS_FreeValue(ctx, is_fa_fn);
    if (JS_IsFunction(ctx, is_fa_fn)) {
        const fa_res = jsCall1(ctx, is_fa_fn, g, this_val);
        const is_fa = !jsIsException(fa_res) && JS_ToBool(ctx, fa_res) > 0;
        if (jsIsException(fa_res)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
        JS_FreeValue(ctx, fa_res);
        if (is_fa) return jsBool(true);
    }
    return jsBool(callHasAttribute(ctx, this_val, "async"));
}

@c fn qjs_script_async_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "script")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const clr_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_clearScriptForceAsync") };
    defer JS_FreeValue(ctx, clr_fn);
    if (JS_IsFunction(ctx, clr_fn)) {
        const res = jsCall1(ctx, clr_fn, g, this_val);
        if (jsIsException(res)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
        JS_FreeValue(ctx, res);
    }
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetBool(ctx, this_val, "async", v);
}

@c fn qjs_script_supports(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'supports' on 'HTMLScriptElement': 1 argument required, but only 0 present.");
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return jsBool(std.mem.eql(u8, s, "classic") || std.mem.eql(u8, s, "module") || std.mem.eql(u8, s, "importmap"));
}

// ============================================================================
// HTMLStyleElement & HTMLLinkElement (sheet & disabled)
// ============================================================================

fn getSheetForElement(ctx: *JSContext, el: JSValue): JSValue {
    if (!isObjectOrFunction(el)) return jsNull();
    const csp_dis = callGetAttribute(ctx, el, "data-capsurf-style-disabled");
    defer JS_FreeValue(ctx, csp_dis);
    if (!jsIsNull(csp_dis) && !jsIsUndefined(csp_dis)) {
        unsafe { * = JS_SetPropertyStr(ctx, el, "_sheet", jsNull()); }
        return jsNull();
    }
    const conn = unsafe { JS_GetPropertyStr(ctx, el, "isConnected") };
    const is_conn = JS_ToBool(ctx, conn) > 0;
    JS_FreeValue(ctx, conn);
    if (!is_conn) {
        unsafe { * = JS_SetPropertyStr(ctx, el, "_sheet", jsNull()); }
        return jsNull();
    }

    const raw_type = callGetAttribute(ctx, el, "type");
    defer JS_FreeValue(ctx, raw_type);
    if (!jsIsNull(raw_type) && !jsIsUndefined(raw_type)) {
        const alloc = std.heap.c_allocator;
        if (ts_buf := jsToOwnedBytes(ctx, raw_type, alloc)) {
            const trimmed = std.mem.trim(u8, ts_buf.asSlice(), " \t\n\r\x0c");
            if (trimmed.len > 0 && !asciiLowerEq(trimmed, "text/css")) {
                unsafe { * = JS_SetPropertyStr(ctx, el, "_sheet", jsNull()); }
                return jsNull();
            }
        }
    }

    const existing = unsafe { JS_GetPropertyStr(ctx, el, "_sheet") };
    if (isObjectOrFunction(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let sheet = jsNull();
    const factory = unsafe { JS_GetPropertyStr(ctx, g, "getOrCreateStyleSheet") };
    defer JS_FreeValue(ctx, factory);
    if (JS_IsFunction(ctx, factory)) {
        sheet = jsCall1(ctx, factory, jsUndefined(), el);
    } else {
        const css_ctor = unsafe { JS_GetPropertyStr(ctx, g, "CSSStyleSheet") };
        defer JS_FreeValue(ctx, css_ctor);
        if (JS_IsFunction(ctx, css_ctor)) {
            let sargs: [1]JSValue = [el];
            sheet = JS_CallConstructor(ctx, css_ctor, 1, unsafe { @ptrCast(&sargs[0]) });
        }
    }
    if (!jsIsException(sheet) && isObjectOrFunction(sheet)) {
        unsafe { * = JS_SetPropertyStr(ctx, el, "_sheet", JS_DupValue(ctx, sheet)); }
        return sheet;
    }
    JS_FreeValue(ctx, sheet);
    return jsNull();
}

@c fn qjs_style_sheet_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "style")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return getSheetForElement(ctx, this_val);
}

@c fn qjs_style_disabled_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "style")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const s = getSheetForElement(ctx, this_val);
    defer JS_FreeValue(ctx, s);
    if (!isObjectOrFunction(s)) return jsBool(false);
    const dv = unsafe { JS_GetPropertyStr(ctx, s, "disabled") };
    defer JS_FreeValue(ctx, dv);
    return jsBool(JS_ToBool(ctx, dv) > 0);
}

@c fn qjs_style_disabled_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "style")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const s = getSheetForElement(ctx, this_val);
    defer JS_FreeValue(ctx, s);
    if (isObjectOrFunction(s)) {
        const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        unsafe { * = JS_SetPropertyStr(ctx, s, "disabled", jsBool(JS_ToBool(ctx, v) > 0)); }
    }
    return jsUndefined();
}

@c fn qjs_link_sheet_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (callHasAttribute(ctx, this_val, "disabled")) return jsNull();
    const rel = callGetAttribute(ctx, this_val, "rel");
    defer JS_FreeValue(ctx, rel);
    if (jsIsNull(rel) || jsIsUndefined(rel)) return jsNull();
    const alloc = std.heap.c_allocator;
    if (rs_buf := jsToOwnedBytes(ctx, rel, alloc)) {
        if (hasWhitespaceTokenLower(rs_buf.asSlice(), "stylesheet")) {
            return getSheetForElement(ctx, this_val);
        }
    }
    return jsNull();
}

@c fn qjs_link_disabled_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const bool_val = JS_ToBool(ctx, v) > 0;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    if (bool_val) {
        callSetAttributeStr(ctx, this_val, "disabled", "");
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_explicitlyEnabled", jsBool(false)); }
        const sh = unsafe { JS_GetPropertyStr(ctx, this_val, "_sheet") };
        if (isObjectOrFunction(sh)) {
            const detach = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_detachStyleSheet") };
            if (JS_IsFunction(ctx, detach)) {
                const res = jsCall1(ctx, detach, jsUndefined(), sh);
                JS_FreeValue(ctx, res);
            }
            JS_FreeValue(ctx, detach);
            unsafe { * = JS_SetPropertyStr(ctx, sh, "_ownerNode", jsNull()); }
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_sheet", jsNull()); }
        }
        JS_FreeValue(ctx, sh);
        const sync_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_syncAdoptedAndInvalidate") };
        if (JS_IsFunction(ctx, sync_fn)) {
            const od = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
            const res = jsCall1(ctx, sync_fn, jsUndefined(), od);
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, od);
        }
        JS_FreeValue(ctx, sync_fn);
    } else {
        if (!callHasAttribute(ctx, this_val, "disabled")) return jsUndefined();
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_explicitlyEnabled", jsBool(true)); }
        callRemoveAttribute(ctx, this_val, "disabled");
        const sync_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_syncAdoptedAndInvalidate") };
        if (JS_IsFunction(ctx, sync_fn)) {
            const od = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
            const res = jsCall1(ctx, sync_fn, jsUndefined(), od);
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, od);
        }
        JS_FreeValue(ctx, sync_fn);
        const conn = unsafe { JS_GetPropertyStr(ctx, this_val, "isConnected") };
        const is_conn = JS_ToBool(ctx, conn) > 0;
        JS_FreeValue(ctx, conn);
        if (is_conn) {
            const load_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_triggerLinkLoad") };
            if (JS_IsFunction(ctx, load_fn)) {
                const res = jsCall1(ctx, load_fn, jsUndefined(), this_val);
                JS_FreeValue(ctx, res);
            }
            JS_FreeValue(ctx, load_fn);
        }
    }
    return jsUndefined();
}

@c fn qjs_link_fetch_priority_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = callGetAttribute(ctx, this_val, "fetchpriority");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNewString(ctx, "auto");
    let l: usize = 0;
    const p = JS_ToCStringLen2(ctx, &l, v, 0);
    if (p == null) return jsNewString(ctx, "auto");
    defer JS_FreeCString(ctx, p);
    const s = unsafe { p.?[0..l] };
    if (asciiLowerEq(s, "high")) return jsNewString(ctx, "high");
    if (asciiLowerEq(s, "low")) return jsNewString(ctx, "low");
    return jsNewString(ctx, "auto");
}

@c fn qjs_link_fetch_priority_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "fetchpriority", v);
}

const LINK_AS_DESTS: [24][]const u8 = [
    "audio", "audioworklet", "document", "embed", "fetch", "font", "frame",
    "iframe", "image", "json", "manifest", "object", "paintworklet", "report",
    "script", "serviceworker", "sharedworker", "style", "text", "track", "video",
    "webidentity", "worker", "xslt",
];

@c fn qjs_link_as_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = callGetAttribute(ctx, this_val, "as");
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return jsNewString(ctx, "");
    let l: usize = 0;
    const p = JS_ToCStringLen2(ctx, &l, v, 0);
    if (p == null) return jsNewString(ctx, "");
    defer JS_FreeCString(ctx, p);
    const s = unsafe { p.?[0..l] };
    for (dest of LINK_AS_DESTS) {
        if (asciiLowerEq(s, dest)) return jsNewString(ctx, dest);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_link_as_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "link")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return htmlReflectSetStr(ctx, this_val, "as", v);
}

// ============================================================================
// Class Constructor & Registration Helper
// ============================================================================

@c fn qjs_html_batch2_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    if (isObjectOrFunction(new_target)) {
        const stacks = unsafe { JS_GetPropertyStr(ctx, g, "_constructionStacks") };
        defer JS_FreeValue(ctx, stacks);
        if (isObjectOrFunction(stacks)) {
            const get_fn = unsafe { JS_GetPropertyStr(ctx, stacks, "get") };
            defer JS_FreeValue(ctx, get_fn);
            if (JS_IsFunction(ctx, get_fn)) {
                let gargs: [1]JSValue = [new_target];
                const stack = unsafe { JS_Call(ctx, get_fn, stacks, 1, @ptrCast(&gargs[0])) };
                defer JS_FreeValue(ctx, stack);
                if (jsIsException(stack)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else if (isObjectOrFunction(stack)) {
                    const len_v = unsafe { JS_GetPropertyStr(ctx, stack, "length") };
                    let slen: i32 = 0;
                    * = JS_ToInt32(ctx, &slen, len_v);
                    JS_FreeValue(ctx, len_v);
                    if (slen > 0) {
                        const pop_fn = unsafe { JS_GetPropertyStr(ctx, stack, "pop") };
                        defer JS_FreeValue(ctx, pop_fn);
                        if (JS_IsFunction(ctx, pop_fn)) {
                            let dummy: [1]JSValue = [jsUndefined()];
                            const el = unsafe { JS_Call(ctx, pop_fn, stack, 0, @ptrCast(&dummy[0])) };
                            if (jsIsException(el)) {
                                JS_FreeValue(ctx, JS_GetException(ctx));
                                JS_FreeValue(ctx, el);
                            } else {
                                const up_targets = unsafe { JS_GetPropertyStr(ctx, g, "_upgradeTargets") };
                                defer JS_FreeValue(ctx, up_targets);
                                if (isObjectOrFunction(up_targets)) {
                                    const idx_fn = unsafe { JS_GetPropertyStr(ctx, up_targets, "indexOf") };
                                    defer JS_FreeValue(ctx, idx_fn);
                                    if (JS_IsFunction(ctx, idx_fn)) {
                                        let iargs: [1]JSValue = [el];
                                        const idx_v = unsafe { JS_Call(ctx, idx_fn, up_targets, 1, @ptrCast(&iargs[0])) };
                                        let uidx: i32 = -1;
                                        if (!jsIsException(idx_v) && JS_ToInt32(ctx, &uidx, idx_v) == 0 && uidx >= 0) {
                                            const sp_fn = unsafe { JS_GetPropertyStr(ctx, up_targets, "splice") };
                                            if (JS_IsFunction(ctx, sp_fn)) {
                                                let sargs: [2]JSValue = [jsInt(uidx), jsInt(1)];
                                                const sr = unsafe { JS_Call(ctx, sp_fn, up_targets, 2, @ptrCast(&sargs[0])) };
                                                if (jsIsException(sr)) JS_FreeValue(ctx, JS_GetException(ctx));
                                                JS_FreeValue(ctx, sr);
                                            }
                                            JS_FreeValue(ctx, sp_fn);
                                        } else if (jsIsException(idx_v)) {
                                            JS_FreeValue(ctx, JS_GetException(ctx));
                                        }
                                        JS_FreeValue(ctx, idx_v);
                                    }
                                }
                                return el;
                            }
                        }
                    }
                }
            }
        }

        const html_ctor = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
        defer JS_FreeValue(ctx, html_ctor);
        if (isObjectOrFunction(html_ctor)) {
            const target = unsafe { JS_GetPropertyStr(ctx, html_ctor, "_upgradeTarget") };
            if (isObjectOrFunction(target)) {
                unsafe { * = JS_SetPropertyStr(ctx, html_ctor, "_upgradeTarget", jsNull()); }
                return target;
            }
            JS_FreeValue(ctx, target);
        }

        const get_ce = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getCustomElementByCtor") };
        defer JS_FreeValue(ctx, get_ce);
        if (JS_IsFunction(ctx, get_ce)) {
            let cargs: [1]JSValue = [new_target];
            const def = unsafe { JS_Call(ctx, get_ce, g, 1, @ptrCast(&cargs[0])) };
            defer JS_FreeValue(ctx, def);
            if (jsIsException(def)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (isObjectOrFunction(def)) {
                const ext_tag = unsafe { JS_GetPropertyStr(ctx, def, "extendsTag") };
                defer JS_FreeValue(ctx, ext_tag);
                if (!jsIsNull(ext_tag) && !jsIsUndefined(ext_tag) && JS_ToBool(ctx, ext_tag) > 0) {
                    const create_raw = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_createRawElement") };
                    defer JS_FreeValue(ctx, create_raw);
                    if (JS_IsFunction(ctx, create_raw)) {
                        const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
                        defer JS_FreeValue(ctx, doc);
                        const name_v = unsafe { JS_GetPropertyStr(ctx, def, "name") };
                        defer JS_FreeValue(ctx, name_v);
                        let rargs: [2]JSValue = [doc, ext_tag];
                        const el = unsafe { JS_Call(ctx, create_raw, g, 2, @ptrCast(&rargs[0])) };
                        if (jsIsException(el)) {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                            JS_FreeValue(ctx, el);
                        } else if (isObjectOrFunction(el)) {
                            const target_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
                            defer JS_FreeValue(ctx, target_proto);
                            if (isObjectOrFunction(target_proto)) {
                                * = JS_SetPrototype(ctx, el, target_proto);
                            }
                            unsafe {
                                * = JS_SetPropertyStr(ctx, el, "_isValue", JS_DupValue(ctx, name_v));
                                * = JS_SetPropertyStr(ctx, el, "_customElementState", jsNewString(ctx, "custom"));
                            }
                            return el;
                        } else {
                            JS_FreeValue(ctx, el);
                        }
                    }
                }
            }
        }
    }

    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn initBatch2Class(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    cid: *u32,
    name: [*:0]const u8,
    name_slice: []const u8,
    html_el_ctor: JSValue,
    html_el_proto: JSValue,
): JSValue {
    if (cid.* == 0) {
        * = JS_NewClassID(rt, cid);
    }
    let class_def = JSClassDef {
        class_name: name,
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, cid.*, &class_def);
    webidlRegisterDescriptor(cid.*, 0, name_slice);

    const proto = JS_NewObject(ctx);
    if (isObjectOrFunction(html_el_proto)) {
        * = JS_SetPrototype(ctx, proto, html_el_proto);
    }
    webidlDefineToStringTag(ctx, proto, name_slice);

    JS_SetClassProto(ctx, cid.*, JS_DupValue(ctx, proto));
    const ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_batch2_ctor, name, 0, JS_CFUNC_constructor, 0) };
    if (isObjectOrFunction(html_el_ctor)) {
        * = JS_SetPrototype(ctx, ctor, html_el_ctor);
    }
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name, JS_DupValue(ctx, ctor), JS_PROP_C_W_E); }
    const win = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (isObjectOrFunction(win)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, name, ctor, JS_PROP_C_W_E); }
    } else {
        JS_FreeValue(ctx, ctor);
    }
    JS_FreeValue(ctx, win);
    return proto;
}

fn isImgDisplayNone(ctx: *JSContext, el: JSValue): bool {
    let cur = JS_DupValue(ctx, el);
    while (isObjectOrFunction(cur)) {
        const nt_v = unsafe { JS_GetPropertyStr(ctx, cur, "nodeType") };
        let nt: i32 = 0;
        * = JS_ToInt32(ctx, &nt, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt != 1) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const st = unsafe { JS_GetPropertyStr(ctx, cur, "style") };
        if (isObjectOrFunction(st)) {
            const disp = unsafe { JS_GetPropertyStr(ctx, st, "display") };
            let dlen: usize = 0;
            const dptr = JS_ToCStringLen2(ctx, &dlen, disp, 0);
            const is_none = if (dptr != null) std.mem.eql(u8, unsafe { dptr.?[0..dlen] }, "none") else false;
            if (dptr != null) JS_FreeCString(ctx, dptr);
            JS_FreeValue(ctx, disp);
            if (is_none) {
                JS_FreeValue(ctx, st);
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        JS_FreeValue(ctx, st);
        const next = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn makeDOMRectJS(ctx: *JSContext, x: f64, y: f64, w: f64, h: f64): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMRect") };
    defer JS_FreeValue(ctx, dr_ctor);
    if (JS_IsFunction(ctx, dr_ctor)) {
        let args: [4]JSValue = [jsFloat(x), jsFloat(y), jsFloat(w), jsFloat(h)];
        const inst = JS_CallConstructor(ctx, dr_ctor, 4, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
        JS_FreeValue(ctx, args[2]);
        JS_FreeValue(ctx, args[3]);
        return inst;
    }
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(x));
        * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(y));
        * = JS_SetPropertyStr(ctx, obj, "left", jsFloat(x));
        * = JS_SetPropertyStr(ctx, obj, "top", jsFloat(y));
        * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(w));
        * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(h));
        * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(x + w));
        * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(y + h));
    }
    return obj;
}

fn stylePropNonAuto(ctx: *JSContext, el: JSValue, prop: [*:0]const u8): bool {
    const st = unsafe { JS_GetPropertyStr(ctx, el, "style") };
    defer JS_FreeValue(ctx, st);
    if (!isObjectOrFunction(st)) return false;
    const v = unsafe { JS_GetPropertyStr(ctx, st, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return s.len > 0 && !std.mem.eql(u8, s, "auto");
}

@c fn qjs_img_get_bounding_client_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireTagBrand(ctx, this_val, "IMG")) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (isImgDisplayNone(ctx, this_val)) {
        return makeDOMRectJS(ctx, 0.0, 0.0, 0.0, 0.0);
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let r = jsUndefined();
    const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
    if (isObjectOrFunction(el_ctor)) {
        const el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
        if (isObjectOrFunction(el_proto)) {
            const gbr = unsafe { JS_GetPropertyStr(ctx, el_proto, "getBoundingClientRect") };
            if (JS_IsFunction(ctx, gbr)) {
                r = jsCall0(ctx, gbr, this_val);
            }
            JS_FreeValue(ctx, gbr);
        }
        JS_FreeValue(ctx, el_proto);
    }
    JS_FreeValue(ctx, el_ctor);
    if (jsIsException(r)) return r;
    defer JS_FreeValue(ctx, r);

    let x: f64 = 0.0;
    let y: f64 = 0.0;
    let w: f64 = 0.0;
    let h: f64 = 0.0;
    if (isObjectOrFunction(r)) {
        const xv = unsafe { JS_GetPropertyStr(ctx, r, "x") };
        const yv = unsafe { JS_GetPropertyStr(ctx, r, "y") };
        const wv = unsafe { JS_GetPropertyStr(ctx, r, "width") };
        const hv = unsafe { JS_GetPropertyStr(ctx, r, "height") };
        * = JS_ToFloat64(ctx, &x, xv);
        * = JS_ToFloat64(ctx, &y, yv);
        * = JS_ToFloat64(ctx, &w, wv);
        * = JS_ToFloat64(ctx, &h, hv);
        JS_FreeValue(ctx, xv);
        JS_FreeValue(ctx, yv);
        JS_FreeValue(ctx, wv);
        JS_FreeValue(ctx, hv);
        if (std.math.isNan(x)) x = 0.0;
        if (std.math.isNan(y)) y = 0.0;
        if (std.math.isNan(w)) w = 0.0;
        if (std.math.isNan(h)) h = 0.0;
    }

    const has_style_w = stylePropNonAuto(ctx, this_val, "width");
    const has_style_h = stylePropNonAuto(ctx, this_val, "height");
    const has_attr_w = callHasAttribute(ctx, this_val, "width");
    const has_attr_h = callHasAttribute(ctx, this_val, "height");

    const dims = getImageResolvedDims(ctx, this_val);
    const nw = @as(f64, @floatFromInt(dims.w));
    const nh = @as(f64, @floatFromInt(dims.h));

    let has_srcset_or_picture = callHasAttribute(ctx, this_val, "srcset");
    if (!has_srcset_or_picture) {
        const parent = unsafe { JS_GetPropertyStr(ctx, this_val, "parentElement") };
        if (isObjectOrFunction(parent)) {
            const ptag = unsafe { JS_GetPropertyStr(ctx, parent, "tagName") };
            let ptlen: usize = 0;
            const ptptr = JS_ToCStringLen2(ctx, &ptlen, ptag, 0);
            const is_pic = if (ptptr != null) asciiLowerEq(unsafe { ptptr.?[0..ptlen] }, "picture") else false;
            if (ptptr != null) JS_FreeCString(ctx, ptptr);
            JS_FreeValue(ctx, ptag);
            if (is_pic) {
                const kids = unsafe { JS_GetPropertyStr(ctx, parent, "children") };
                if (isObjectOrFunction(kids)) {
                    const klen = getJsArrayLen(ctx, kids);
                    let ki: u32 = 0;
                    while (ki < klen) : (ki += 1) {
                        const child = JS_GetPropertyUint32(ctx, kids, ki);
                        defer JS_FreeValue(ctx, child);
                        // Compare object pointer equality via tag check? In QJS JS_IsStrictEqual or tag check:
                        const ctag = unsafe { JS_GetPropertyStr(ctx, child, "tagName") };
                        let clen: usize = 0;
                        const cptr = JS_ToCStringLen2(ctx, &clen, ctag, 0);
                        const is_img = if (cptr != null) asciiLowerEq(unsafe { cptr.?[0..clen] }, "img") else false;
                        const is_src = if (cptr != null) asciiLowerEq(unsafe { cptr.?[0..clen] }, "source") else false;
                        if (cptr != null) JS_FreeCString(ctx, cptr);
                        JS_FreeValue(ctx, ctag);
                        if (is_img) break;
                        if (is_src) {
                            has_srcset_or_picture = true;
                            break;
                        }
                    }
                }
                JS_FreeValue(ctx, kids);
            }
        }
        JS_FreeValue(ctx, parent);
    }

    if (!has_style_w) {
        if (has_attr_w) {
            if (w == 0.0) {
                const awv = callGetAttribute(ctx, this_val, "width");
                defer JS_FreeValue(ctx, awv);
                let aw: f64 = 0.0;
                if (JS_ToFloat64(ctx, &aw, awv) == 0 && !std.math.isNan(aw) && aw >= 0.0) w = aw;
            }
        } else if ((w == 0.0 || has_srcset_or_picture) && nw > 0.0) {
            w = nw;
        }
    } else if (w == 0.0 && nw > 0.0) {
        w = nw;
    }

    if (!has_style_h) {
        if (has_attr_h) {
            if (h == 0.0) {
                const ahv = callGetAttribute(ctx, this_val, "height");
                defer JS_FreeValue(ctx, ahv);
                let ah: f64 = 0.0;
                if (JS_ToFloat64(ctx, &ah, ahv) == 0 && !std.math.isNan(ah) && ah >= 0.0) h = ah;
            }
        } else if ((h == 0.0 || has_srcset_or_picture) && nh > 0.0) {
            h = nh;
        }
    } else if (h == 0.0 && nh > 0.0) {
        h = nh;
    }

    return makeDOMRectJS(ctx, x, y, w, h);
}

// ============================================================================
// Public Entry Point
// ============================================================================

fn registerHtmlClassesBatch2Impl(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 0. Realm state with gc_mark & finalizer
    if (g_batch2_realm_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_batch2_realm_state_class_id);
    }
    let state_def = JSClassDef {
        class_name: "__CapsurfBatch2RealmState",
        finalizer: qjs_batch2_realm_state_finalizer,
        gc_mark: qjs_batch2_realm_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_batch2_realm_state_class_id, &state_def);
    // QuickJS opaque realm state owned by JS GC finalizer.
    const rs = unsafe { std.heap.c_allocator.create(Batch2RealmState) } catch null;
    if (state_ptr := rs) {
        state_ptr.* = Batch2RealmState {
            dtl_cache: jsNewGlobalInstance(ctx, "WeakMap"),
        };
        const holder = JS_NewObjectClass(ctx, g_batch2_realm_state_class_id);
        if (!jsIsUndefined(holder) && !jsIsException(holder)) {
            * = unsafe { JS_SetOpaque(holder, @ptrCast(state_ptr)) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_batch2_realm_state", holder, 0); }
        } else {
            JS_FreeValue(ctx, state_ptr.dtl_cache);
            unsafe { std.heap.c_allocator.destroy(state_ptr); }
        }
    }

    // Resolve HTMLElement & HTMLElement.prototype
    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el_ctor);
    let html_el_proto = jsUndefined();
    if (!jsIsUndefined(html_el_ctor) && !jsIsNull(html_el_ctor)) {
        html_el_proto = unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "prototype") };
    } else {
        const el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Element") };
        if (!jsIsUndefined(el_ctor) && !jsIsNull(el_ctor)) {
            html_el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
        }
        JS_FreeValue(ctx, el_ctor);
    }
    defer JS_FreeValue(ctx, html_el_proto);

    // 1. HTMLAnchorElement
    const a_proto = initBatch2Class(ctx, rt, global_obj, &g_html_anchor_element_class_id, "HTMLAnchorElement", "HTMLAnchorElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, a_proto);
    installHyperlinkDecompositionBranded(ctx, a_proto, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "target", 0, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "download", 1, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "ping", 2, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "rel", 3, B2_BRAND_A);
    defineAttrTokenListBranded(ctx, a_proto, "relList", 0, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "hreflang", 4, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "type", 5, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "coords", 7, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "shape", 8, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "charset", 15, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "rev", 16, B2_BRAND_A);
    defineReflectStrBranded(ctx, a_proto, "name", 27, B2_BRAND_A);
    webidlDefineGetterSetter(ctx, a_proto, "text", qjs_a_text_get, qjs_a_text_set);
    webidlDefineGetterSetter(ctx, a_proto, "referrerPolicy", qjs_a_referrer_policy_get, qjs_a_referrer_policy_set);
    webidlDefineGetterSetter(ctx, a_proto, "interestForElement", qjs_a_get_interest_for_element, qjs_a_set_interest_for_element);

    // 2. HTMLAreaElement
    const area_proto = initBatch2Class(ctx, rt, global_obj, &g_html_area_element_class_id, "HTMLAreaElement", "HTMLAreaElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, area_proto);
    installHyperlinkDecompositionBranded(ctx, area_proto, B2_BRAND_AREA);
    defineReflectStrBranded(ctx, area_proto, "alt", 6, B2_BRAND_AREA);
    defineReflectStrBranded(ctx, area_proto, "coords", 7, B2_BRAND_AREA);
    defineReflectStrBranded(ctx, area_proto, "shape", 8, B2_BRAND_AREA);
    defineReflectStrBranded(ctx, area_proto, "target", 0, B2_BRAND_AREA);
    defineReflectStrBranded(ctx, area_proto, "type", 5, B2_BRAND_AREA);
    defineReflectStrBranded(ctx, area_proto, "download", 1, B2_BRAND_AREA);
    defineReflectStrBranded(ctx, area_proto, "ping", 2, B2_BRAND_AREA);
    defineReflectStrBranded(ctx, area_proto, "rel", 3, B2_BRAND_AREA);
    defineAttrTokenListBranded(ctx, area_proto, "relList", 0, B2_BRAND_AREA);
    defineReflectStrBranded(ctx, area_proto, "hreflang", 4, B2_BRAND_AREA);
    webidlDefineGetterSetter(ctx, area_proto, "referrerPolicy", qjs_area_referrer_policy_get, qjs_area_referrer_policy_set);
    webidlDefineGetterSetter(ctx, area_proto, "interestForElement", qjs_area_get_interest_for_element, qjs_area_set_interest_for_element);
    defineReflectBoolBranded(ctx, area_proto, "noHref", 0, B2_BRAND_AREA);

    // 3. HTMLBaseElement
    const base_proto = initBatch2Class(ctx, rt, global_obj, &g_html_base_element_class_id, "HTMLBaseElement", "HTMLBaseElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, base_proto);
    webidlDefineGetterSetter(ctx, base_proto, "href", qjs_base_href_get, qjs_base_href_set);
    defineReflectStrBranded(ctx, base_proto, "target", 0, B2_BRAND_BASE);

    // 4. HTMLImageElement & Image constructor
    const img_proto = initBatch2Class(ctx, rt, global_obj, &g_html_image_element_class_id, "HTMLImageElement", "HTMLImageElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, img_proto);
    defineReflectStrBranded(ctx, img_proto, "alt", 6, B2_BRAND_IMG);
    webidlDefineGetterSetter(ctx, img_proto, "src", qjs_img_src_get, qjs_img_src_set);
    // srcset getter (branded) + setter triggering image load
    {
        const ss_atom = unsafe { JS_NewAtom(ctx, "srcset") };
        defer JS_FreeAtom(ctx, ss_atom);
        let dummy_ss: [1]JSValue = [jsUndefined()];
        const ss_g = unsafe { JS_NewCFunctionData2(ctx, qjs_b2_reflect_str_get, "srcset", 0, (B2_BRAND_IMG << 8) | 13, 0, @ptrCast(&dummy_ss[0])) };
        const ss_s = unsafe { JS_NewCFunction2(ctx, qjs_img_srcset_set, "srcset", 1, JS_CFUNC_generic, 0) };
        * = JS_DefinePropertyGetSet(ctx, img_proto, ss_atom, ss_g, ss_s, JS_PROP_C_W_E);
    }
    defineReflectStrBranded(ctx, img_proto, "sizes", 14, B2_BRAND_IMG);
    webidlDefineGetterSetter(ctx, img_proto, "crossOrigin", qjs_img_cross_origin_get, qjs_img_cross_origin_set);
    defineReflectStrBranded(ctx, img_proto, "useMap", 9, B2_BRAND_IMG);
    defineReflectBoolBranded(ctx, img_proto, "isMap", 1, B2_BRAND_IMG);
    defineReflectBoolBranded(ctx, img_proto, "controls", 7, B2_BRAND_IMG);
    webidlDefineGetterSetter(ctx, img_proto, "width", qjs_img_width_get, qjs_img_width_set);
    webidlDefineGetterSetter(ctx, img_proto, "height", qjs_img_height_get, qjs_img_height_set);
    webidlDefineGetterSetter(ctx, img_proto, "naturalWidth", qjs_img_natural_width_get, null);
    webidlDefineGetterSetter(ctx, img_proto, "naturalHeight", qjs_img_natural_height_get, null);
    webidlDefineGetterSetter(ctx, img_proto, "complete", qjs_img_complete_get, null);
    webidlDefineGetterSetter(ctx, img_proto, "currentSrc", qjs_img_current_src_get, null);
    webidlDefineGetterSetter(ctx, img_proto, "decoding", qjs_img_decoding_get, qjs_img_decoding_set);
    webidlDefineGetterSetter(ctx, img_proto, "loading", qjs_img_loading_get, qjs_img_loading_set);
    webidlDefineGetterSetter(ctx, img_proto, "referrerPolicy", qjs_img_referrer_policy_get, qjs_img_referrer_policy_set);
    defineReflectStrBranded(ctx, img_proto, "align", 19, B2_BRAND_IMG);
    defineReflectStrBranded(ctx, img_proto, "border", 20, B2_BRAND_IMG);
    defineReflectStrBranded(ctx, img_proto, "name", 27, B2_BRAND_IMG);
    defineReflectUrlBranded(ctx, img_proto, "lowsrc", 0, B2_BRAND_IMG);
    defineReflectUrlBranded(ctx, img_proto, "longDesc", 1, B2_BRAND_IMG);
    defineReflectUintBranded(ctx, img_proto, "hspace", 0, B2_BRAND_IMG);
    defineReflectUintBranded(ctx, img_proto, "vspace", 1, B2_BRAND_IMG);
    defineReflectStrBranded(ctx, img_proto, "attributionSrc", 31, B2_BRAND_IMG);
    defineReflectStrBranded(ctx, img_proto, "fetchPriority", 32, B2_BRAND_IMG);
    webidlDefineMethod(ctx, img_proto, "decode", qjs_img_decode, 0);
    webidlDefineMethod(ctx, img_proto, "getBoundingClientRect", qjs_img_get_bounding_client_rect, 0);

    const image_ctor = unsafe { JS_NewCFunction2(ctx, qjs_image_ctor, "Image", 0, JS_CFUNC_constructor, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, image_ctor, "prototype", JS_DupValue(ctx, img_proto), 0); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Image", JS_DupValue(ctx, image_ctor), JS_PROP_C_W_E); }
    const win_img = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (isObjectOrFunction(win_img)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win_img, "Image", image_ctor, JS_PROP_C_W_E); }
    } else {
        JS_FreeValue(ctx, image_ctor);
    }
    JS_FreeValue(ctx, win_img);

    // 5. HTMLCanvasElement
    const canvas_proto = initBatch2Class(ctx, rt, global_obj, &g_html_canvas_element_class_id, "HTMLCanvasElement", "HTMLCanvasElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, canvas_proto);
    webidlDefineGetterSetter(ctx, canvas_proto, "width", qjs_canvas_width_get, qjs_canvas_width_set);
    webidlDefineGetterSetter(ctx, canvas_proto, "height", qjs_canvas_height_get, qjs_canvas_height_set);
    webidlDefineMethod(ctx, canvas_proto, "getContext", qjs_canvas_get_context, 1);
    webidlDefineMethod(ctx, canvas_proto, "toDataURL", qjs_canvas_to_data_url, 0);
    webidlDefineMethod(ctx, canvas_proto, "toBlob", qjs_canvas_to_blob, 1);
    webidlDefineMethod(ctx, canvas_proto, "transferControlToOffscreen", qjs_canvas_transfer_control, 0);

    // 6. HTMLScriptElement
    const script_proto = initBatch2Class(ctx, rt, global_obj, &g_html_script_element_class_id, "HTMLScriptElement", "HTMLScriptElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, script_proto);
    webidlDefineGetterSetter(ctx, script_proto, "src", qjs_script_src_get, qjs_script_src_set);
    defineReflectStrBranded(ctx, script_proto, "type", 5, B2_BRAND_SCRIPT);
    defineReflectBoolBranded(ctx, script_proto, "noModule", 2, B2_BRAND_SCRIPT);
    webidlDefineGetterSetter(ctx, script_proto, "async", qjs_script_async_get, qjs_script_async_set);
    defineReflectBoolBranded(ctx, script_proto, "defer", 3, B2_BRAND_SCRIPT);
    webidlDefineGetterSetter(ctx, script_proto, "crossOrigin", qjs_script_cross_origin_get, qjs_script_cross_origin_set);
    webidlDefineGetterSetter(ctx, script_proto, "text", qjs_script_text_get, qjs_script_text_set);
    webidlDefineGetterSetter(ctx, script_proto, "textContent", qjs_script_tc_get, qjs_script_tc_set);
    webidlDefineGetterSetter(ctx, script_proto, "innerText", qjs_script_it_get, qjs_script_it_set);
    defineReflectStrBranded(ctx, script_proto, "integrity", 11, B2_BRAND_SCRIPT);
    defineReflectStrBranded(ctx, script_proto, "charset", 15, B2_BRAND_SCRIPT);
    defineReflectStrBranded(ctx, script_proto, "event", 17, B2_BRAND_SCRIPT);
    defineReflectStrBranded(ctx, script_proto, "htmlFor", 18, B2_BRAND_SCRIPT);
    webidlDefineGetterSetter(ctx, script_proto, "referrerPolicy", qjs_script_referrer_policy_get, qjs_script_referrer_policy_set);
    defineAttrTokenListBranded(ctx, script_proto, "blocking", 2, B2_BRAND_SCRIPT);
    defineReflectStrBranded(ctx, script_proto, "attributionSrc", 31, B2_BRAND_SCRIPT);
    defineReflectStrBranded(ctx, script_proto, "fetchPriority", 32, B2_BRAND_SCRIPT);
    const script_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLScriptElement") };
    defer JS_FreeValue(ctx, script_ctor);
    if (isObjectOrFunction(script_ctor)) {
        webidlDefineMethod(ctx, script_ctor, "supports", qjs_script_supports, 1);
    }

    // 7. HTMLStyleElement
    const style_proto = initBatch2Class(ctx, rt, global_obj, &g_html_style_element_class_id, "HTMLStyleElement", "HTMLStyleElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, style_proto);
    webidlDefineGetterSetter(ctx, style_proto, "disabled", qjs_style_disabled_get, qjs_style_disabled_set);
    defineReflectStrBranded(ctx, style_proto, "media", 10, B2_BRAND_STYLE);
    defineReflectStrBranded(ctx, style_proto, "type", 5, B2_BRAND_STYLE);
    webidlDefineGetterSetter(ctx, style_proto, "sheet", qjs_style_sheet_get, null);
    defineAttrTokenListBranded(ctx, style_proto, "blocking", 2, B2_BRAND_STYLE);

    // 8. HTMLLinkElement
    const link_proto = initBatch2Class(ctx, rt, global_obj, &g_html_link_element_class_id, "HTMLLinkElement", "HTMLLinkElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, link_proto);
    installHyperlinkDecompositionBranded(ctx, link_proto, B2_BRAND_LINK);
    webidlDefineGetterSetter(ctx, link_proto, "disabled", qjs_link_disabled_get, qjs_link_disabled_set);
    webidlDefineGetterSetter(ctx, link_proto, "crossOrigin", qjs_link_cross_origin_get, qjs_link_cross_origin_set);
    defineReflectStrBranded(ctx, link_proto, "rel", 3, B2_BRAND_LINK);
    defineAttrTokenListBranded(ctx, link_proto, "relList", 3, B2_BRAND_LINK);
    defineReflectStrBranded(ctx, link_proto, "media", 10, B2_BRAND_LINK);
    defineReflectStrBranded(ctx, link_proto, "hreflang", 4, B2_BRAND_LINK);
    defineReflectStrBranded(ctx, link_proto, "type", 5, B2_BRAND_LINK);
    webidlDefineGetterSetter(ctx, link_proto, "as", qjs_link_as_get, qjs_link_as_set);
    defineReflectStrBranded(ctx, link_proto, "integrity", 11, B2_BRAND_LINK);
    defineReflectStrBranded(ctx, link_proto, "charset", 15, B2_BRAND_LINK);
    defineReflectStrBranded(ctx, link_proto, "rev", 16, B2_BRAND_LINK);
    defineReflectStrBranded(ctx, link_proto, "target", 0, B2_BRAND_LINK);
    webidlDefineGetterSetter(ctx, link_proto, "referrerPolicy", qjs_link_referrer_policy_get, qjs_link_referrer_policy_set);
    defineAttrTokenListBranded(ctx, link_proto, "sizes", 1, B2_BRAND_LINK);
    defineReflectStrBranded(ctx, link_proto, "imageSrcset", 28, B2_BRAND_LINK);
    defineReflectStrBranded(ctx, link_proto, "imageSizes", 29, B2_BRAND_LINK);
    webidlDefineGetterSetter(ctx, link_proto, "sheet", qjs_link_sheet_get, null);
    defineAttrTokenListBranded(ctx, link_proto, "blocking", 2, B2_BRAND_LINK);
    webidlDefineGetterSetter(ctx, link_proto, "fetchPriority", qjs_link_fetch_priority_get, qjs_link_fetch_priority_set);

    // 9. HTMLDataElement
    const data_proto = initBatch2Class(ctx, rt, global_obj, &g_html_data_element_class_id, "HTMLDataElement", "HTMLDataElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, data_proto);
    defineReflectStrBranded(ctx, data_proto, "value", 30, B2_BRAND_DATA);

    // 10. HTMLDirectoryElement
    const dir_proto = initBatch2Class(ctx, rt, global_obj, &g_html_directory_element_class_id, "HTMLDirectoryElement", "HTMLDirectoryElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, dir_proto);
    defineReflectBoolBranded(ctx, dir_proto, "compact", 5, B2_BRAND_DIR);

    // 11. HTMLFontElement
    const font_proto = initBatch2Class(ctx, rt, global_obj, &g_html_font_element_class_id, "HTMLFontElement", "HTMLFontElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, font_proto);

    // 12. HTMLMapElement
    const map_proto = initBatch2Class(ctx, rt, global_obj, &g_html_map_element_class_id, "HTMLMapElement", "HTMLMapElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, map_proto);
    defineReflectStrBranded(ctx, map_proto, "name", 27, B2_BRAND_MAP);
    const map_areas_atom = unsafe { JS_NewAtom(ctx, "areas") };
    const map_areas_get = unsafe { JS_NewCFunction2(ctx, qjs_map_areas_get, "get areas", 0, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyGetSet(ctx, map_proto, map_areas_atom, map_areas_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
    JS_FreeAtom(ctx, map_areas_atom);

    // 13. HTMLObjectElement
    const obj_proto = initBatch2Class(ctx, rt, global_obj, &g_html_object_element_class_id, "HTMLObjectElement", "HTMLObjectElement", html_el_ctor, html_el_proto);
    defer JS_FreeValue(ctx, obj_proto);
    webidlDefineGetterSetter(ctx, obj_proto, "data", qjs_object_data_get, qjs_object_data_set);
    defineReflectStrBranded(ctx, obj_proto, "type", 5, B2_BRAND_OBJECT);
    defineReflectStrBranded(ctx, obj_proto, "name", 27, B2_BRAND_OBJECT);
    defineReflectStrBranded(ctx, obj_proto, "useMap", 9, B2_BRAND_OBJECT);
    defineReflectStrBranded(ctx, obj_proto, "align", 19, B2_BRAND_OBJECT);
    defineReflectStrBranded(ctx, obj_proto, "border", 20, B2_BRAND_OBJECT);
    defineReflectStrBranded(ctx, obj_proto, "width", 21, B2_BRAND_OBJECT);
    defineReflectStrBranded(ctx, obj_proto, "height", 22, B2_BRAND_OBJECT);
    defineReflectStrBranded(ctx, obj_proto, "archive", 23, B2_BRAND_OBJECT);
    defineReflectStrBranded(ctx, obj_proto, "code", 24, B2_BRAND_OBJECT);
    defineReflectStrBranded(ctx, obj_proto, "standby", 25, B2_BRAND_OBJECT);
    defineReflectStrBranded(ctx, obj_proto, "codeType", 26, B2_BRAND_OBJECT);
    defineReflectBoolBranded(ctx, obj_proto, "declare", 6, B2_BRAND_OBJECT);
    defineReflectUrlBranded(ctx, obj_proto, "codeBase", 2, B2_BRAND_OBJECT);
    defineReflectUintBranded(ctx, obj_proto, "hspace", 0, B2_BRAND_OBJECT);
    defineReflectUintBranded(ctx, obj_proto, "vspace", 1, B2_BRAND_OBJECT);
    webidlDefineGetterSetter(ctx, obj_proto, "contentWindow", qjs_object_content_window_get, null);
    webidlDefineGetterSetter(ctx, obj_proto, "contentDocument", qjs_object_content_document_get, null);
    webidlDefineMethod(ctx, obj_proto, "getSVGDocument", qjs_object_get_svg_document, 0);
    webidlDefineGetterSetter(ctx, obj_proto, "form", qjs_object_form_get, null);
    webidlDefineGetterSetter(ctx, obj_proto, "willValidate", qjs_object_will_validate_get, null);
    webidlDefineGetterSetter(ctx, obj_proto, "validity", qjs_object_validity_get, null);
    webidlDefineGetterSetter(ctx, obj_proto, "validationMessage", qjs_object_validation_message_get, null);
    webidlDefineMethod(ctx, obj_proto, "checkValidity", qjs_object_check_validity, 0);
    webidlDefineMethod(ctx, obj_proto, "reportValidity", qjs_object_report_validity, 0);
    webidlDefineMethod(ctx, obj_proto, "setCustomValidity", qjs_object_set_custom_validity, 1);

    // 14. WebGLRenderingContext & WebGL2RenderingContext
    registerWebGLClasses(ctx, rt, global_obj);
}

@c fn qjs_map_areas_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "map")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const get_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "getElementsByTagName") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return JS_NewArray(ctx);
    const tag_js = jsNewString(ctx, "area");
    defer JS_FreeValue(ctx, tag_js);
    let args: [1]JSValue = [tag_js];
    return unsafe { JS_Call(ctx, get_fn, this_val, 1, @ptrCast(&args[0])) };
}

@c fn qjs_object_form_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "findAssociatedForm") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    let args: [1]JSValue = [this_val];
    return unsafe { JS_Call(ctx, fn_val, jsUndefined(), 1, @ptrCast(&args[0])) };
}

@c fn qjs_object_will_validate_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(false);
}

@c fn qjs_object_validity_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "makeValidityState") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    let args: [1]JSValue = [this_val];
    return unsafe { JS_Call(ctx, fn_val, jsUndefined(), 1, @ptrCast(&args[0])) };
}

@c fn qjs_object_validation_message_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, "");
}

@c fn qjs_object_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(true);
}

@c fn qjs_object_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(true);
}

@c fn qjs_object_set_custom_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'setCustomValidity' on 'HTMLObjectElement': 1 argument required, but only 0 present.");
    const v = unsafe { argv[0] };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const msg = jsNewString(ctx, unsafe { ptr.?[0..len] });
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_customValidityMessage", msg); }
    return jsUndefined();
}

@c fn qjs_object_data_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = callGetAttribute(ctx, this_val, "data");
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    return resolveUrlSimpleJS(ctx, this_val, raw, "http://localhost/");
}

@c fn qjs_object_data_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const js_s = jsNewString(ctx, unsafe { ptr.?[0..len] });
    defer JS_FreeValue(ctx, js_s);
    callSetAttribute(ctx, this_val, "data", js_s);
    return jsUndefined();
}

fn isNestedBCDocMime(raw: []const u8): bool {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (trimmed.len == 0) return false;
    const semi = std.mem.indexOfScalar(u8, trimmed, ';') ?? trimmed.len;
    const mime = std.mem.trim(u8, trimmed[0..semi], " \t\r\n");
    return std.ascii.eqlIgnoreCase(mime, "text/html") ||
        std.ascii.eqlIgnoreCase(mime, "application/xhtml+xml") ||
        std.ascii.eqlIgnoreCase(mime, "text/plain") ||
        std.ascii.eqlIgnoreCase(mime, "text/xml") ||
        std.ascii.eqlIgnoreCase(mime, "application/xml") ||
        std.ascii.eqlIgnoreCase(mime, "image/svg+xml");
}

@c fn qjs_object_content_window_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, "_contentWindow") };
    if (cached.tag == JS_TAG_OBJECT) {
        return cached;
    }
    JS_FreeValue(ctx, cached);

    const conn_v = unsafe { JS_GetPropertyStr(ctx, this_val, "isConnected") };
    const is_conn = JS_ToBool(ctx, conn_v) > 0;
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return jsNull();

    const data_v = callGetAttribute(ctx, this_val, "data");
    defer JS_FreeValue(ctx, data_v);
    if (data_v.tag != JS_TAG_STRING) return jsNull();
    let data_len: usize = 0;
    const data_c = JS_ToCStringLen2(ctx, &data_len, data_v, 0);
    if (data_c == null) return jsNull();
    defer JS_FreeCString(ctx, data_c);
    const data_s = unsafe { data_c.?[0..data_len] };
    if (std.mem.trim(u8, data_s, " \t\r\n").len == 0) return jsNull();

    let type_ok = true;
    const type_v = callGetAttribute(ctx, this_val, "type");
    defer JS_FreeValue(ctx, type_v);
    if (type_v.tag == JS_TAG_STRING) {
        let type_len: usize = 0;
        const type_c = JS_ToCStringLen2(ctx, &type_len, type_v, 0);
        if (type_c != null) {
            defer JS_FreeCString(ctx, type_c);
            const type_s = std.mem.trim(u8, unsafe { type_c.?[0..type_len] }, " \t\r\n");
            if (type_s.len > 0) type_ok = isNestedBCDocMime(type_s);
        }
    }
    if (!type_ok) return jsNull();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const get_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getOrCreateIframeWindow") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsNull();
    let args: [1]JSValue = [ this_val ];
    const cw = unsafe { JS_Call(ctx, get_fn, g, 1, @ptrCast(&args[0])) };
    if (jsIsException(cw)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsNull();
    }
    return cw;
}

fn b2IsCrossDomainDoc(ctx: *JSContext, elem: JSValue, target_doc: JSValue): bool {
    const owner_doc = unsafe { JS_GetPropertyStr(ctx, elem, "ownerDocument") };
    defer JS_FreeValue(ctx, owner_doc);
    if (owner_doc.tag != JS_TAG_OBJECT) return false;
    const od_set_v = unsafe { JS_GetPropertyStr(ctx, owner_doc, "_capsurf_domain_set") };
    const wd_set_v = unsafe { JS_GetPropertyStr(ctx, target_doc, "_capsurf_domain_set") };
    const od_set = JS_ToBool(ctx, od_set_v) > 0;
    const wd_set = JS_ToBool(ctx, wd_set_v) > 0;
    JS_FreeValue(ctx, od_set_v);
    JS_FreeValue(ctx, wd_set_v);
    if (od_set != wd_set) return true;
    if (od_set && wd_set) {
        const od_dv = unsafe { JS_GetPropertyStr(ctx, owner_doc, "_capsurf_domain") };
        defer JS_FreeValue(ctx, od_dv);
        const wd_dv = unsafe { JS_GetPropertyStr(ctx, target_doc, "_capsurf_domain") };
        defer JS_FreeValue(ctx, wd_dv);
        if (od_dv.tag != JS_TAG_STRING || wd_dv.tag != JS_TAG_STRING) return true;
        let od_len: usize = 0;
        let wd_len: usize = 0;
        const od_c = JS_ToCStringLen2(ctx, &od_len, od_dv, 0);
        if (od_c == null) return true;
        defer JS_FreeCString(ctx, od_c);
        const wd_c = JS_ToCStringLen2(ctx, &wd_len, wd_dv, 0);
        if (wd_c == null) return true;
        defer JS_FreeCString(ctx, wd_c);
        if (!std.mem.eql(u8, unsafe { od_c.?[0..od_len] }, unsafe { wd_c.?[0..wd_len] })) return true;
    }
    return false;
}

@c fn qjs_object_content_document_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!b2RequireLocalBrand(ctx, this_val, "object")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cached_doc = unsafe { JS_GetPropertyStr(ctx, this_val, "_contentDocument") };
    if (cached_doc.tag == JS_TAG_OBJECT) {
        if (b2IsCrossDomainDoc(ctx, this_val, cached_doc)) {
            JS_FreeValue(ctx, cached_doc);
            return jsNull();
        }
        return cached_doc;
    }
    JS_FreeValue(ctx, cached_doc);
    const cw = qjs_object_content_window_get(ctx, this_val, argc, argv);
    defer JS_FreeValue(ctx, cw);
    if (cw.tag != JS_TAG_OBJECT) return jsNull();
    const doc = unsafe { JS_GetPropertyStr(ctx, cw, "document") };
    if (jsIsException(doc)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsNull();
    }
    if (doc.tag == JS_TAG_OBJECT) {
        if (b2IsCrossDomainDoc(ctx, this_val, doc)) {
            JS_FreeValue(ctx, doc);
            return jsNull();
        }
        return doc;
    }
    JS_FreeValue(ctx, doc);
    return jsNull();
}

@c fn qjs_object_get_svg_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return qjs_object_content_document_get(ctx, this_val, argc, argv);
}

@c fn qjs_reflect_bool_disabled_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return htmlReflectGetBool(ctx, this_val, "disabled");
}

// ============================================================================
// WebGLRenderingContext / WebGL2RenderingContext Lightweight Probe & Constants
// ============================================================================

@c fn qjs_webgl_illegal_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn webglGetCanvasDim(ctx: *JSContext, gl_obj: JSValue, prop_name: [*:0]const u8, fallback: i32): i32 {
    const canvas = unsafe { JS_GetPropertyStr(ctx, gl_obj, "_canvas") };
    defer JS_FreeValue(ctx, canvas);
    if (!isObjectOrFunction(canvas)) return fallback;
    const dim_v = unsafe { JS_GetPropertyStr(ctx, canvas, prop_name) };
    defer JS_FreeValue(ctx, dim_v);
    if (jsIsUndefined(dim_v) || jsIsNull(dim_v)) return fallback;
    let out: i32 = fallback;
    if (JS_ToInt32(ctx, &out, dim_v) != 0) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return fallback;
    }
    if (out < 0) return 0;
    return out;
}

fn webglNewInt32Array2(ctx: *JSContext, a: i32, b: i32): JSValue {
    const arr = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, arr, 0, jsInt(a));
    * = JS_SetPropertyUint32(ctx, arr, 1, jsInt(b));
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "Int32Array") };
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        let args: [1]JSValue = [arr];
        const ta = JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, arr);
        if (!jsIsException(ta)) return ta;
        JS_FreeValue(ctx, JS_GetException(ctx));
        const fb = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, fb, 0, jsInt(a));
        * = JS_SetPropertyUint32(ctx, fb, 1, jsInt(b));
        return fb;
    }
    return arr;
}

fn webglNewInt32Array4(ctx: *JSContext, a: i32, b: i32, c: i32, d: i32): JSValue {
    const arr = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, arr, 0, jsInt(a));
    * = JS_SetPropertyUint32(ctx, arr, 1, jsInt(b));
    * = JS_SetPropertyUint32(ctx, arr, 2, jsInt(c));
    * = JS_SetPropertyUint32(ctx, arr, 3, jsInt(d));
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "Int32Array") };
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        let args: [1]JSValue = [arr];
        const ta = JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, arr);
        if (!jsIsException(ta)) return ta;
        JS_FreeValue(ctx, JS_GetException(ctx));
        const fb = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, fb, 0, jsInt(a));
        * = JS_SetPropertyUint32(ctx, fb, 1, jsInt(b));
        * = JS_SetPropertyUint32(ctx, fb, 2, jsInt(c));
        * = JS_SetPropertyUint32(ctx, fb, 3, jsInt(d));
        return fb;
    }
    return arr;
}

fn webglNewFloat32Array2(ctx: *JSContext, a: f64, b: f64): JSValue {
    const arr = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, arr, 0, jsFloat(a));
    * = JS_SetPropertyUint32(ctx, arr, 1, jsFloat(b));
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "Float32Array") };
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        let args: [1]JSValue = [arr];
        const ta = JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, arr);
        if (!jsIsException(ta)) return ta;
        JS_FreeValue(ctx, JS_GetException(ctx));
        const fb = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, fb, 0, jsFloat(a));
        * = JS_SetPropertyUint32(ctx, fb, 1, jsFloat(b));
        return fb;
    }
    return arr;
}

fn webglGetDeviceProfileStr(ctx: *JSContext, prop_name: [*:0]const u8, fallback: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const prof = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_device_profile") };
    defer JS_FreeValue(ctx, prof);
    if (isObjectOrFunction(prof)) {
        const v = unsafe { JS_GetPropertyStr(ctx, prof, prop_name) };
        if (v.tag == JS_TAG_STRING) {
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(ctx, &slen, v, 0);
            if (sptr != null) {
                JS_FreeCString(ctx, sptr);
                if (slen > 0) return v;
            }
        }
        JS_FreeValue(ctx, v);
    }
    return jsNewString(ctx, fallback);
}

fn webglCopyBoolAttr(ctx: *JSContext, dst: JSValue, src: JSValue, name: [*:0]const u8, default_val: bool) {
    let val = default_val;
    if (isObjectOrFunction(src)) {
        const v = unsafe { JS_GetPropertyStr(ctx, src, name) };
        if (!jsIsUndefined(v)) {
            val = JS_ToBool(ctx, v) > 0;
        }
        JS_FreeValue(ctx, v);
    }
    unsafe { * = JS_SetPropertyStr(ctx, dst, name, jsBool(val)); }
}

@c fn qjs_webgl_canvas_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return unsafe { JS_GetPropertyStr(ctx, this_val, "_canvas") };
}

@c fn qjs_webgl_drawing_buffer_width_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return jsInt(webglGetCanvasDim(ctx, this_val, "width", 300));
}

@c fn qjs_webgl_drawing_buffer_height_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return jsInt(webglGetCanvasDim(ctx, this_val, "height", 150));
}

@c fn qjs_webgl_get_context_attributes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const saved = unsafe { JS_GetPropertyStr(ctx, this_val, "_attrs") };
    defer JS_FreeValue(ctx, saved);
    const out = JS_NewObject(ctx);
    webglCopyBoolAttr(ctx, out, saved, "alpha", true);
    webglCopyBoolAttr(ctx, out, saved, "antialias", true);
    webglCopyBoolAttr(ctx, out, saved, "depth", true);
    webglCopyBoolAttr(ctx, out, saved, "desynchronized", false);
    webglCopyBoolAttr(ctx, out, saved, "failIfMajorPerformanceCaveat", false);
    webglCopyBoolAttr(ctx, out, saved, "premultipliedAlpha", true);
    webglCopyBoolAttr(ctx, out, saved, "preserveDrawingBuffer", false);
    webglCopyBoolAttr(ctx, out, saved, "stencil", false);
    webglCopyBoolAttr(ctx, out, saved, "xrCompatible", false);
    let pp_set = false;
    if (isObjectOrFunction(saved)) {
        const pp = unsafe { JS_GetPropertyStr(ctx, saved, "powerPreference") };
        if (pp.tag == JS_TAG_STRING) {
            unsafe { * = JS_SetPropertyStr(ctx, out, "powerPreference", pp); }
            pp_set = true;
        } else {
            JS_FreeValue(ctx, pp);
        }
    }
    if (!pp_set) {
        unsafe { * = JS_SetPropertyStr(ctx, out, "powerPreference", jsNewString(ctx, "default")); }
    }
    return out;
}

@c fn qjs_webgl_is_context_lost(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const lost_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_lost") };
    const is_lost = JS_ToBool(ctx, lost_v) > 0;
    JS_FreeValue(ctx, lost_v);
    return jsBool(is_lost);
}

@c fn qjs_webgl_get_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsInt(0);
}

@c fn qjs_webgl_get_parameter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsNull();
    let pname: i32 = 0;
    if (JS_ToInt32(ctx, &pname, unsafe { argv[0] }) != 0) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsNull();
    }
    const is_gl2_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_isWebGL2") };
    const is_gl2 = JS_ToBool(ctx, is_gl2_v) > 0;
    JS_FreeValue(ctx, is_gl2_v);

    switch (pname) {
        0x1F00 => return jsNewString(ctx, "WebKit"),
        0x1F01 => return jsNewString(ctx, "WebKit WebGL"),
        0x1F02 => return jsNewString(ctx, if (is_gl2) "WebGL 2.0 (OpenGL ES 3.0 Chromium)" else "WebGL 1.0 (OpenGL ES 2.0 Chromium)"),
        0x8B8C => return jsNewString(ctx, if (is_gl2) "WebGL GLSL ES 3.00 (OpenGL ES GLSL ES 3.0 Chromium)" else "WebGL GLSL ES 1.00 (OpenGL ES GLSL ES 1.0 Chromium)"),
        0x9245 => return webglGetDeviceProfileStr(ctx, "webglVendor", "Google Inc. (Intel)"),
        0x9246 => return webglGetDeviceProfileStr(ctx, "webglRenderer", "ANGLE (Intel, Mesa Intel(R) UHD Graphics, OpenGL 4.6)"),
        0x0D33 => return jsInt(16384),
        0x851C => return jsInt(16384),
        0x84E8 => return jsInt(16384),
        0x0D3A => return webglNewInt32Array2(ctx, 32767, 32767),
        0x8869 => return jsInt(16),
        0x8DFB => return jsInt(4096),
        0x8DFC => return jsInt(30),
        0x8DFD => return jsInt(1024),
        0x8B4C => return jsInt(16),
        0x8872 => return jsInt(16),
        0x8B4D => return jsInt(32),
        0x8D57 => return jsInt(4),
        0x8073 => return jsInt(2048),
        0x88FF => return jsInt(2048),
        0x8CDF => return jsInt(8),
        0x8824 => return jsInt(8),
        0x8A2F => return jsInt(72),
        0x8A30 => return jsInt(65536),
        0x84FF => return jsInt(16),
        0x846E => return webglNewFloat32Array2(ctx, 1.0, 1.0),
        0x846D => return webglNewFloat32Array2(ctx, 1.0, 1024.0),
        0x0D50 => return jsInt(8),
        0x0D52 => return jsInt(8),
        0x0D53 => return jsInt(8),
        0x0D54 => return jsInt(8),
        0x0D55 => return jsInt(8),
        0x0D56 => return jsInt(24),
        0x0D57 => return jsInt(0),
        0x80A9 => return jsInt(4),
        0x80A8 => return jsInt(1),
        0x0BA2 => {
            const w = webglGetCanvasDim(ctx, this_val, "width", 300);
            const h = webglGetCanvasDim(ctx, this_val, "height", 150);
            return webglNewInt32Array4(ctx, 0, 0, w, h);
        },
        0x0C10 => {
            const w = webglGetCanvasDim(ctx, this_val, "width", 300);
            const h = webglGetCanvasDim(ctx, this_val, "height", 150);
            return webglNewInt32Array4(ctx, 0, 0, w, h);
        },
        else => return jsNull(),
    }
}

@c fn qjs_webgl_get_supported_extensions(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const exts: [25][]const u8 = [
        "ANGLE_instanced_arrays",
        "EXT_blend_minmax",
        "EXT_color_buffer_half_float",
        "EXT_float_blend",
        "EXT_frag_depth",
        "EXT_shader_texture_lod",
        "EXT_sRGB",
        "EXT_texture_compression_bptc",
        "EXT_texture_compression_rgtc",
        "EXT_texture_filter_anisotropic",
        "OES_element_index_uint",
        "OES_fbo_render_mipmap",
        "OES_standard_derivatives",
        "OES_texture_float",
        "OES_texture_float_linear",
        "OES_texture_half_float",
        "OES_texture_half_float_linear",
        "OES_vertex_array_object",
        "WEBGL_color_buffer_float",
        "WEBGL_compressed_texture_s3tc",
        "WEBGL_debug_renderer_info",
        "WEBGL_debug_shaders",
        "WEBGL_depth_texture",
        "WEBGL_draw_buffers",
        "WEBGL_lose_context",
    ];
    const arr = JS_NewArray(ctx);
    let i: u32 = 0;
    while (i < 25) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, i, jsNewString(ctx, exts[i]));
    }
    return arr;
}

@c fn qjs_webgl_lose_context_cb(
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
    const gl_obj = unsafe { func_data[0] };
    if (isObjectOrFunction(gl_obj)) {
        unsafe { * = JS_SetPropertyStr(ctx, gl_obj, "_lost", jsBool(magic != 0)); }
    }
    return jsUndefined();
}

@c fn qjs_webgl_get_extension(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsNull();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return jsNull();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };

    if (asciiLowerEq(s, "webgl_debug_renderer_info")) {
        const ext = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, ext, "UNMASKED_VENDOR_WEBGL", jsInt(0x9245)); }
        unsafe { * = JS_SetPropertyStr(ctx, ext, "UNMASKED_RENDERER_WEBGL", jsInt(0x9246)); }
        return ext;
    }
    if (asciiLowerEq(s, "ext_texture_filter_anisotropic") ||
        asciiLowerEq(s, "moz_ext_texture_filter_anisotropic") ||
        asciiLowerEq(s, "webkit_ext_texture_filter_anisotropic")) {
        const ext = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, ext, "TEXTURE_MAX_ANISOTROPY_EXT", jsInt(0x84FE)); }
        unsafe { * = JS_SetPropertyStr(ctx, ext, "MAX_TEXTURE_MAX_ANISOTROPY_EXT", jsInt(0x84FF)); }
        return ext;
    }
    if (asciiLowerEq(s, "webgl_lose_context")) {
        const ext = JS_NewObject(ctx);
        let fd: [1]JSValue = [this_val];
        const lose_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_webgl_lose_context_cb, "loseContext", 0, 1, 1, @ptrCast(&fd[0])) };
        const restore_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_webgl_lose_context_cb, "restoreContext", 0, 0, 1, @ptrCast(&fd[0])) };
        unsafe { * = JS_SetPropertyStr(ctx, ext, "loseContext", lose_fn); }
        unsafe { * = JS_SetPropertyStr(ctx, ext, "restoreContext", restore_fn); }
        return ext;
    }
    if (asciiLowerEq(s, "oes_vertex_array_object")) {
        const ext = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, ext, "VERTEX_ARRAY_BINDING_OES", jsInt(0x85B5)); }
        webidlDefineMethod(ctx, ext, "createVertexArrayOES", qjs_webgl_ret_obj, 0);
        webidlDefineMethod(ctx, ext, "deleteVertexArrayOES", qjs_webgl_noop, 1);
        webidlDefineMethod(ctx, ext, "isVertexArrayOES", qjs_webgl_ret_true, 1);
        webidlDefineMethod(ctx, ext, "bindVertexArrayOES", qjs_webgl_noop, 1);
        return ext;
    }
    if (asciiLowerEq(s, "angle_instanced_arrays")) {
        const ext = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, ext, "VERTEX_ATTRIB_ARRAY_DIVISOR_ANGLE", jsInt(0x88FE)); }
        webidlDefineMethod(ctx, ext, "drawArraysInstancedANGLE", qjs_webgl_noop, 4);
        webidlDefineMethod(ctx, ext, "drawElementsInstancedANGLE", qjs_webgl_noop, 5);
        webidlDefineMethod(ctx, ext, "vertexAttribDivisorANGLE", qjs_webgl_noop, 2);
        return ext;
    }
    if (asciiLowerEq(s, "webgl_debug_shaders")) {
        const ext = JS_NewObject(ctx);
        webidlDefineMethod(ctx, ext, "getTranslatedShaderSource", qjs_webgl_ret_empty_str, 1);
        return ext;
    }
    if (asciiLowerEq(s, "oes_texture_half_float")) {
        const ext = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, ext, "HALF_FLOAT_OES", jsInt(0x8D61)); }
        return ext;
    }
    if (asciiLowerEq(s, "ext_blend_minmax")) {
        const ext = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, ext, "MIN_EXT", jsInt(0x8007)); }
        unsafe { * = JS_SetPropertyStr(ctx, ext, "MAX_EXT", jsInt(0x8008)); }
        return ext;
    }
    if (asciiLowerEq(s, "webgl_draw_buffers")) {
        const ext = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, ext, "COLOR_ATTACHMENT0_WEBGL", jsInt(0x8CE0)); }
        unsafe { * = JS_SetPropertyStr(ctx, ext, "MAX_COLOR_ATTACHMENTS_WEBGL", jsInt(0x8CDF)); }
        unsafe { * = JS_SetPropertyStr(ctx, ext, "MAX_DRAW_BUFFERS_WEBGL", jsInt(0x8824)); }
        webidlDefineMethod(ctx, ext, "drawBuffersWEBGL", qjs_webgl_noop, 1);
        return ext;
    }
    if (asciiLowerEq(s, "oes_texture_float") ||
        asciiLowerEq(s, "oes_texture_float_linear") ||
        asciiLowerEq(s, "oes_texture_half_float_linear") ||
        asciiLowerEq(s, "oes_standard_derivatives") ||
        asciiLowerEq(s, "oes_element_index_uint") ||
        asciiLowerEq(s, "oes_fbo_render_mipmap") ||
        asciiLowerEq(s, "ext_color_buffer_half_float") ||
        asciiLowerEq(s, "ext_float_blend") ||
        asciiLowerEq(s, "ext_frag_depth") ||
        asciiLowerEq(s, "ext_shader_texture_lod") ||
        asciiLowerEq(s, "ext_srgb") ||
        asciiLowerEq(s, "ext_texture_compression_bptc") ||
        asciiLowerEq(s, "ext_texture_compression_rgtc") ||
        asciiLowerEq(s, "webgl_color_buffer_float") ||
        asciiLowerEq(s, "webgl_compressed_texture_s3tc") ||
        asciiLowerEq(s, "webgl_depth_texture")) {
        return JS_NewObject(ctx);
    }
    return jsNull();
}

@c fn qjs_webgl_get_shader_precision_format(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    let prec_type: i32 = 0x8DF2;
    if (argc >= 2) {
        if (JS_ToInt32(ctx, &prec_type, unsafe { argv[1] }) != 0) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            prec_type = 0x8DF2;
        }
    }
    const out = JS_NewObject(ctx);
    if (prec_type == 0x8DF3 || prec_type == 0x8DF4 || prec_type == 0x8DF5) {
        unsafe { * = JS_SetPropertyStr(ctx, out, "rangeMin", jsInt(31)); }
        unsafe { * = JS_SetPropertyStr(ctx, out, "rangeMax", jsInt(30)); }
        unsafe { * = JS_SetPropertyStr(ctx, out, "precision", jsInt(0)); }
    } else {
        unsafe { * = JS_SetPropertyStr(ctx, out, "rangeMin", jsInt(127)); }
        unsafe { * = JS_SetPropertyStr(ctx, out, "rangeMax", jsInt(127)); }
        unsafe { * = JS_SetPropertyStr(ctx, out, "precision", jsInt(23)); }
    }
    return out;
}

@c fn qjs_webgl_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn qjs_webgl_ret_obj(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return JS_NewObject(ctx);
}

@c fn qjs_webgl_ret_true(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsBool(true);
}

@c fn qjs_webgl_ret_empty_str(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return jsNewString(ctx, "");
}

@c fn qjs_webgl_ret_zero(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsInt(0);
}

@c fn qjs_webgl_check_framebuffer_status(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsInt(0x8CD5);
}

@c fn qjs_webgl_read_pixels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 7) return jsUndefined();
    const pixels = unsafe { argv[6] };
    if (!isObjectOrFunction(pixels)) return jsUndefined();
    let byte_offset: usize = 0;
    let byte_len: usize = 0;
    let bpe: usize = 0;
    const ab = JS_GetTypedArrayBuffer(ctx, pixels, &byte_offset, &byte_len, &bpe);
    if (jsIsException(ab)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, ab);
    let total_len: usize = 0;
    if (raw_ptr := JS_GetArrayBuffer(ctx, &total_len, ab)) {
        if (byte_offset <= total_len) {
            const avail = total_len - byte_offset;
            const n = if (byte_len < avail) byte_len else avail;
            unsafe {
                let dst = raw_ptr[byte_offset .. byte_offset + n];
                let i: usize = 0;
                while (i < n) : (i += 1) {
                    dst[i] = 0;
                }
            }
        }
    }
    return jsUndefined();
}

fn webglDefineConstants(ctx: *JSContext, ctor: JSValue, proto: JSValue, is_webgl2: bool) {
    webidlDefineConstant(ctx, ctor, proto, "NO_ERROR", 0);
    webidlDefineConstant(ctx, ctor, proto, "INVALID_ENUM", 0x0500);
    webidlDefineConstant(ctx, ctor, proto, "INVALID_VALUE", 0x0501);
    webidlDefineConstant(ctx, ctor, proto, "INVALID_OPERATION", 0x0502);
    webidlDefineConstant(ctx, ctor, proto, "OUT_OF_MEMORY", 0x0505);
    webidlDefineConstant(ctx, ctor, proto, "CONTEXT_LOST_WEBGL", 0x9242);

    webidlDefineConstant(ctx, ctor, proto, "DEPTH_BUFFER_BIT", 0x0100);
    webidlDefineConstant(ctx, ctor, proto, "STENCIL_BUFFER_BIT", 0x0400);
    webidlDefineConstant(ctx, ctor, proto, "COLOR_BUFFER_BIT", 0x4000);

    webidlDefineConstant(ctx, ctor, proto, "POINTS", 0x0000);
    webidlDefineConstant(ctx, ctor, proto, "LINES", 0x0001);
    webidlDefineConstant(ctx, ctor, proto, "LINE_LOOP", 0x0002);
    webidlDefineConstant(ctx, ctor, proto, "LINE_STRIP", 0x0003);
    webidlDefineConstant(ctx, ctor, proto, "TRIANGLES", 0x0004);
    webidlDefineConstant(ctx, ctor, proto, "TRIANGLE_STRIP", 0x0005);
    webidlDefineConstant(ctx, ctor, proto, "TRIANGLE_FAN", 0x0006);

    webidlDefineConstant(ctx, ctor, proto, "ZERO", 0);
    webidlDefineConstant(ctx, ctor, proto, "ONE", 1);
    webidlDefineConstant(ctx, ctor, proto, "SRC_ALPHA", 0x0302);
    webidlDefineConstant(ctx, ctor, proto, "ONE_MINUS_SRC_ALPHA", 0x0303);
    webidlDefineConstant(ctx, ctor, proto, "BLEND", 0x0BE2);
    webidlDefineConstant(ctx, ctor, proto, "CULL_FACE", 0x0B44);
    webidlDefineConstant(ctx, ctor, proto, "DEPTH_TEST", 0x0B71);
    webidlDefineConstant(ctx, ctor, proto, "SCISSOR_TEST", 0x0C11);
    webidlDefineConstant(ctx, ctor, proto, "STENCIL_TEST", 0x0B90);
    webidlDefineConstant(ctx, ctor, proto, "DITHER", 0x0BD0);

    webidlDefineConstant(ctx, ctor, proto, "ARRAY_BUFFER", 0x8892);
    webidlDefineConstant(ctx, ctor, proto, "ELEMENT_ARRAY_BUFFER", 0x8893);
    webidlDefineConstant(ctx, ctor, proto, "STATIC_DRAW", 0x88E4);
    webidlDefineConstant(ctx, ctor, proto, "DYNAMIC_DRAW", 0x88E8);
    webidlDefineConstant(ctx, ctor, proto, "STREAM_DRAW", 0x88E0);

    webidlDefineConstant(ctx, ctor, proto, "TEXTURE_2D", 0x0DE1);
    webidlDefineConstant(ctx, ctor, proto, "TEXTURE_CUBE_MAP", 0x8513);
    webidlDefineConstant(ctx, ctor, proto, "TEXTURE0", 0x84C0);
    webidlDefineConstant(ctx, ctor, proto, "TEXTURE_MAG_FILTER", 0x2800);
    webidlDefineConstant(ctx, ctor, proto, "TEXTURE_MIN_FILTER", 0x2801);
    webidlDefineConstant(ctx, ctor, proto, "TEXTURE_WRAP_S", 0x2802);
    webidlDefineConstant(ctx, ctor, proto, "TEXTURE_WRAP_T", 0x2803);
    webidlDefineConstant(ctx, ctor, proto, "NEAREST", 0x2600);
    webidlDefineConstant(ctx, ctor, proto, "LINEAR", 0x2601);
    webidlDefineConstant(ctx, ctor, proto, "CLAMP_TO_EDGE", 0x812F);
    webidlDefineConstant(ctx, ctor, proto, "REPEAT", 0x2901);

    webidlDefineConstant(ctx, ctor, proto, "BYTE", 0x1400);
    webidlDefineConstant(ctx, ctor, proto, "UNSIGNED_BYTE", 0x1401);
    webidlDefineConstant(ctx, ctor, proto, "SHORT", 0x1402);
    webidlDefineConstant(ctx, ctor, proto, "UNSIGNED_SHORT", 0x1403);
    webidlDefineConstant(ctx, ctor, proto, "INT", 0x1404);
    webidlDefineConstant(ctx, ctor, proto, "UNSIGNED_INT", 0x1405);
    webidlDefineConstant(ctx, ctor, proto, "FLOAT", 0x1406);
    webidlDefineConstant(ctx, ctor, proto, "ALPHA", 0x1906);
    webidlDefineConstant(ctx, ctor, proto, "RGB", 0x1907);
    webidlDefineConstant(ctx, ctor, proto, "RGBA", 0x1908);
    webidlDefineConstant(ctx, ctor, proto, "LUMINANCE", 0x1909);
    webidlDefineConstant(ctx, ctor, proto, "LUMINANCE_ALPHA", 0x190A);

    webidlDefineConstant(ctx, ctor, proto, "FRAGMENT_SHADER", 0x8B30);
    webidlDefineConstant(ctx, ctor, proto, "VERTEX_SHADER", 0x8B31);
    webidlDefineConstant(ctx, ctor, proto, "DELETE_STATUS", 0x8B80);
    webidlDefineConstant(ctx, ctor, proto, "COMPILE_STATUS", 0x8B81);
    webidlDefineConstant(ctx, ctor, proto, "LINK_STATUS", 0x8B82);
    webidlDefineConstant(ctx, ctor, proto, "VALIDATE_STATUS", 0x8B83);
    webidlDefineConstant(ctx, ctor, proto, "LOW_FLOAT", 0x8DF0);
    webidlDefineConstant(ctx, ctor, proto, "MEDIUM_FLOAT", 0x8DF1);
    webidlDefineConstant(ctx, ctor, proto, "HIGH_FLOAT", 0x8DF2);
    webidlDefineConstant(ctx, ctor, proto, "LOW_INT", 0x8DF3);
    webidlDefineConstant(ctx, ctor, proto, "MEDIUM_INT", 0x8DF4);
    webidlDefineConstant(ctx, ctor, proto, "HIGH_INT", 0x8DF5);

    webidlDefineConstant(ctx, ctor, proto, "FRAMEBUFFER", 0x8D40);
    webidlDefineConstant(ctx, ctor, proto, "RENDERBUFFER", 0x8D41);
    webidlDefineConstant(ctx, ctor, proto, "FRAMEBUFFER_COMPLETE", 0x8CD5);
    webidlDefineConstant(ctx, ctor, proto, "COLOR_ATTACHMENT0", 0x8CE0);
    webidlDefineConstant(ctx, ctor, proto, "DEPTH_ATTACHMENT", 0x8D00);
    webidlDefineConstant(ctx, ctor, proto, "STENCIL_ATTACHMENT", 0x8D20);

    webidlDefineConstant(ctx, ctor, proto, "VENDOR", 0x1F00);
    webidlDefineConstant(ctx, ctor, proto, "RENDERER", 0x1F01);
    webidlDefineConstant(ctx, ctor, proto, "VERSION", 0x1F02);
    webidlDefineConstant(ctx, ctor, proto, "SHADING_LANGUAGE_VERSION", 0x8B8C);
    webidlDefineConstant(ctx, ctor, proto, "MAX_TEXTURE_SIZE", 0x0D33);
    webidlDefineConstant(ctx, ctor, proto, "MAX_VIEWPORT_DIMS", 0x0D3A);
    webidlDefineConstant(ctx, ctor, proto, "MAX_VERTEX_ATTRIBS", 0x8869);
    webidlDefineConstant(ctx, ctor, proto, "MAX_VERTEX_UNIFORM_VECTORS", 0x8DFB);
    webidlDefineConstant(ctx, ctor, proto, "MAX_VARYING_VECTORS", 0x8DFC);
    webidlDefineConstant(ctx, ctor, proto, "MAX_FRAGMENT_UNIFORM_VECTORS", 0x8DFD);
    webidlDefineConstant(ctx, ctor, proto, "MAX_VERTEX_TEXTURE_IMAGE_UNITS", 0x8B4C);
    webidlDefineConstant(ctx, ctor, proto, "MAX_TEXTURE_IMAGE_UNITS", 0x8872);
    webidlDefineConstant(ctx, ctor, proto, "MAX_COMBINED_TEXTURE_IMAGE_UNITS", 0x8B4D);
    webidlDefineConstant(ctx, ctor, proto, "MAX_CUBE_MAP_TEXTURE_SIZE", 0x851C);
    webidlDefineConstant(ctx, ctor, proto, "MAX_RENDERBUFFER_SIZE", 0x84E8);
    webidlDefineConstant(ctx, ctor, proto, "MAX_SAMPLES", 0x8D57);
    webidlDefineConstant(ctx, ctor, proto, "ALIASED_LINE_WIDTH_RANGE", 0x846E);
    webidlDefineConstant(ctx, ctor, proto, "ALIASED_POINT_SIZE_RANGE", 0x846D);
    webidlDefineConstant(ctx, ctor, proto, "SUBPIXEL_BITS", 0x0D50);
    webidlDefineConstant(ctx, ctor, proto, "RED_BITS", 0x0D52);
    webidlDefineConstant(ctx, ctor, proto, "GREEN_BITS", 0x0D53);
    webidlDefineConstant(ctx, ctor, proto, "BLUE_BITS", 0x0D54);
    webidlDefineConstant(ctx, ctor, proto, "ALPHA_BITS", 0x0D55);
    webidlDefineConstant(ctx, ctor, proto, "DEPTH_BITS", 0x0D56);
    webidlDefineConstant(ctx, ctor, proto, "STENCIL_BITS", 0x0D57);
    webidlDefineConstant(ctx, ctor, proto, "SAMPLES", 0x80A9);
    webidlDefineConstant(ctx, ctor, proto, "SAMPLE_BUFFERS", 0x80A8);
    webidlDefineConstant(ctx, ctor, proto, "VIEWPORT", 0x0BA2);
    webidlDefineConstant(ctx, ctor, proto, "SCISSOR_BOX", 0x0C10);

    if (is_webgl2) {
        webidlDefineConstant(ctx, ctor, proto, "MAX_3D_TEXTURE_SIZE", 0x8073);
        webidlDefineConstant(ctx, ctor, proto, "MAX_ARRAY_TEXTURE_LAYERS", 0x88FF);
        webidlDefineConstant(ctx, ctor, proto, "MAX_COLOR_ATTACHMENTS", 0x8CDF);
        webidlDefineConstant(ctx, ctor, proto, "MAX_DRAW_BUFFERS", 0x8824);
        webidlDefineConstant(ctx, ctor, proto, "MAX_UNIFORM_BUFFER_BINDINGS", 0x8A2F);
        webidlDefineConstant(ctx, ctor, proto, "MAX_UNIFORM_BLOCK_SIZE", 0x8A30);
    }
}

fn webglDefineMethods(ctx: *JSContext, proto: JSValue, is_webgl2: bool) {
    webidlDefineGetterSetter(ctx, proto, "canvas", qjs_webgl_canvas_get, null);
    webidlDefineGetterSetter(ctx, proto, "drawingBufferWidth", qjs_webgl_drawing_buffer_width_get, null);
    webidlDefineGetterSetter(ctx, proto, "drawingBufferHeight", qjs_webgl_drawing_buffer_height_get, null);

    webidlDefineMethod(ctx, proto, "getContextAttributes", qjs_webgl_get_context_attributes, 0);
    webidlDefineMethod(ctx, proto, "isContextLost", qjs_webgl_is_context_lost, 0);
    webidlDefineMethod(ctx, proto, "getError", qjs_webgl_get_error, 0);
    webidlDefineMethod(ctx, proto, "getParameter", qjs_webgl_get_parameter, 1);
    webidlDefineMethod(ctx, proto, "getSupportedExtensions", qjs_webgl_get_supported_extensions, 0);
    webidlDefineMethod(ctx, proto, "getExtension", qjs_webgl_get_extension, 1);
    webidlDefineMethod(ctx, proto, "getShaderPrecisionFormat", qjs_webgl_get_shader_precision_format, 2);

    webidlDefineMethod(ctx, proto, "createShader", qjs_webgl_ret_obj, 1);
    webidlDefineMethod(ctx, proto, "shaderSource", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "compileShader", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "getShaderParameter", qjs_webgl_ret_true, 2);
    webidlDefineMethod(ctx, proto, "getShaderInfoLog", qjs_webgl_ret_empty_str, 1);
    webidlDefineMethod(ctx, proto, "getShaderSource", qjs_webgl_ret_empty_str, 1);
    webidlDefineMethod(ctx, proto, "deleteShader", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "isShader", qjs_webgl_ret_true, 1);

    webidlDefineMethod(ctx, proto, "createProgram", qjs_webgl_ret_obj, 0);
    webidlDefineMethod(ctx, proto, "attachShader", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "detachShader", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "linkProgram", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "validateProgram", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "getProgramParameter", qjs_webgl_ret_true, 2);
    webidlDefineMethod(ctx, proto, "getProgramInfoLog", qjs_webgl_ret_empty_str, 1);
    webidlDefineMethod(ctx, proto, "useProgram", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "deleteProgram", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "isProgram", qjs_webgl_ret_true, 1);

    webidlDefineMethod(ctx, proto, "createBuffer", qjs_webgl_ret_obj, 0);
    webidlDefineMethod(ctx, proto, "bindBuffer", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "bufferData", qjs_webgl_noop, 3);
    webidlDefineMethod(ctx, proto, "bufferSubData", qjs_webgl_noop, 3);
    webidlDefineMethod(ctx, proto, "deleteBuffer", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "isBuffer", qjs_webgl_ret_true, 1);

    webidlDefineMethod(ctx, proto, "createTexture", qjs_webgl_ret_obj, 0);
    webidlDefineMethod(ctx, proto, "activeTexture", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "bindTexture", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "texParameteri", qjs_webgl_noop, 3);
    webidlDefineMethod(ctx, proto, "texParameterf", qjs_webgl_noop, 3);
    webidlDefineMethod(ctx, proto, "texImage2D", qjs_webgl_noop, 6);
    webidlDefineMethod(ctx, proto, "texSubImage2D", qjs_webgl_noop, 7);
    webidlDefineMethod(ctx, proto, "generateMipmap", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "pixelStorei", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "deleteTexture", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "isTexture", qjs_webgl_ret_true, 1);

    webidlDefineMethod(ctx, proto, "createFramebuffer", qjs_webgl_ret_obj, 0);
    webidlDefineMethod(ctx, proto, "bindFramebuffer", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "framebufferTexture2D", qjs_webgl_noop, 5);
    webidlDefineMethod(ctx, proto, "framebufferRenderbuffer", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "checkFramebufferStatus", qjs_webgl_check_framebuffer_status, 1);
    webidlDefineMethod(ctx, proto, "deleteFramebuffer", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "isFramebuffer", qjs_webgl_ret_true, 1);

    webidlDefineMethod(ctx, proto, "createRenderbuffer", qjs_webgl_ret_obj, 0);
    webidlDefineMethod(ctx, proto, "bindRenderbuffer", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "renderbufferStorage", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "deleteRenderbuffer", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "isRenderbuffer", qjs_webgl_ret_true, 1);

    webidlDefineMethod(ctx, proto, "getAttribLocation", qjs_webgl_ret_zero, 2);
    webidlDefineMethod(ctx, proto, "getUniformLocation", qjs_webgl_ret_obj, 2);
    webidlDefineMethod(ctx, proto, "enableVertexAttribArray", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "disableVertexAttribArray", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "vertexAttribPointer", qjs_webgl_noop, 6);

    webidlDefineMethod(ctx, proto, "uniform1f", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "uniform1fv", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "uniform1i", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "uniform1iv", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "uniform2f", qjs_webgl_noop, 3);
    webidlDefineMethod(ctx, proto, "uniform2fv", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "uniform2i", qjs_webgl_noop, 3);
    webidlDefineMethod(ctx, proto, "uniform2iv", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "uniform3f", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "uniform3fv", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "uniform3i", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "uniform3iv", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "uniform4f", qjs_webgl_noop, 5);
    webidlDefineMethod(ctx, proto, "uniform4fv", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "uniform4i", qjs_webgl_noop, 5);
    webidlDefineMethod(ctx, proto, "uniform4iv", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "uniformMatrix2fv", qjs_webgl_noop, 3);
    webidlDefineMethod(ctx, proto, "uniformMatrix3fv", qjs_webgl_noop, 3);
    webidlDefineMethod(ctx, proto, "uniformMatrix4fv", qjs_webgl_noop, 3);

    webidlDefineMethod(ctx, proto, "viewport", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "scissor", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "enable", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "disable", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "blendFunc", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "blendFuncSeparate", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "blendEquation", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "blendColor", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "cullFace", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "frontFace", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "depthFunc", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "depthMask", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "colorMask", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "lineWidth", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "clearColor", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "clearDepth", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "clearStencil", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "clear", qjs_webgl_noop, 1);
    webidlDefineMethod(ctx, proto, "drawArrays", qjs_webgl_noop, 3);
    webidlDefineMethod(ctx, proto, "drawElements", qjs_webgl_noop, 4);
    webidlDefineMethod(ctx, proto, "flush", qjs_webgl_noop, 0);
    webidlDefineMethod(ctx, proto, "finish", qjs_webgl_noop, 0);
    webidlDefineMethod(ctx, proto, "hint", qjs_webgl_noop, 2);
    webidlDefineMethod(ctx, proto, "readPixels", qjs_webgl_read_pixels, 7);

    if (is_webgl2) {
        webidlDefineMethod(ctx, proto, "createVertexArray", qjs_webgl_ret_obj, 0);
        webidlDefineMethod(ctx, proto, "bindVertexArray", qjs_webgl_noop, 1);
        webidlDefineMethod(ctx, proto, "deleteVertexArray", qjs_webgl_noop, 1);
        webidlDefineMethod(ctx, proto, "isVertexArray", qjs_webgl_ret_true, 1);
        webidlDefineMethod(ctx, proto, "drawArraysInstanced", qjs_webgl_noop, 4);
        webidlDefineMethod(ctx, proto, "drawElementsInstanced", qjs_webgl_noop, 5);
        webidlDefineMethod(ctx, proto, "vertexAttribDivisor", qjs_webgl_noop, 2);
        webidlDefineMethod(ctx, proto, "drawBuffers", qjs_webgl_noop, 1);
    }
}

fn createWebGLContext(ctx: *JSContext, canvas_val: JSValue, is_webgl2: bool, attrs_val: JSValue): JSValue {
    const cid = if (is_webgl2) g_webgl2_rendering_context_class_id else g_webgl_rendering_context_class_id;
    const obj = if (cid != 0) JS_NewObjectClass(ctx, cid) else JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;
    unsafe { * = JS_SetPropertyStr(ctx, obj, "_canvas", JS_DupValue(ctx, canvas_val)); }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "_isWebGL2", jsBool(is_webgl2)); }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "_lost", jsBool(false)); }
    const saved_attrs = JS_NewObject(ctx);
    webglCopyBoolAttr(ctx, saved_attrs, attrs_val, "alpha", true);
    webglCopyBoolAttr(ctx, saved_attrs, attrs_val, "antialias", true);
    webglCopyBoolAttr(ctx, saved_attrs, attrs_val, "depth", true);
    webglCopyBoolAttr(ctx, saved_attrs, attrs_val, "desynchronized", false);
    webglCopyBoolAttr(ctx, saved_attrs, attrs_val, "failIfMajorPerformanceCaveat", false);
    webglCopyBoolAttr(ctx, saved_attrs, attrs_val, "premultipliedAlpha", true);
    webglCopyBoolAttr(ctx, saved_attrs, attrs_val, "preserveDrawingBuffer", false);
    webglCopyBoolAttr(ctx, saved_attrs, attrs_val, "stencil", false);
    webglCopyBoolAttr(ctx, saved_attrs, attrs_val, "xrCompatible", false);
    let pp_set = false;
    if (isObjectOrFunction(attrs_val)) {
        const pp = unsafe { JS_GetPropertyStr(ctx, attrs_val, "powerPreference") };
        if (pp.tag == JS_TAG_STRING) {
            unsafe { * = JS_SetPropertyStr(ctx, saved_attrs, "powerPreference", pp); }
            pp_set = true;
        } else {
            JS_FreeValue(ctx, pp);
        }
    }
    if (!pp_set) {
        unsafe { * = JS_SetPropertyStr(ctx, saved_attrs, "powerPreference", jsNewString(ctx, "default")); }
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "_attrs", saved_attrs); }
    return obj;
}

@c fn qjs_create_webgl_context_factory(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const canvas_val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const is_webgl2 = if (argc >= 2) (JS_ToBool(ctx, unsafe { argv[1] }) > 0) else false;
    const attrs_val = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    return createWebGLContext(ctx, canvas_val, is_webgl2, attrs_val);
}

fn initWebGLClass(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    cid: *u32,
    name: [*:0]const u8,
    name_slice: []const u8,
    is_webgl2: bool,
) {
    if (cid.* == 0) {
        * = JS_NewClassID(rt, cid);
    }
    let class_def = JSClassDef {
        class_name: name,
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, cid.*, &class_def);
    webidlRegisterDescriptor(cid.*, 0, name_slice);

    const proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, proto);
    webidlDefineToStringTag(ctx, proto, name_slice);
    JS_SetClassProto(ctx, cid.*, JS_DupValue(ctx, proto));

    const ctor = unsafe { JS_NewCFunction2(ctx, qjs_webgl_illegal_ctor, name, 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctor, proto);
    webglDefineConstants(ctx, ctor, proto, is_webgl2);
    webglDefineMethods(ctx, proto, is_webgl2);

    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name, JS_DupValue(ctx, ctor), JS_PROP_C_W_E); }
    const win = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (isObjectOrFunction(win)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, name, ctor, JS_PROP_C_W_E); }
    } else {
        JS_FreeValue(ctx, ctor);
    }
    JS_FreeValue(ctx, win);
}

fn registerWebGLClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    initWebGLClass(ctx, rt, global_obj, &g_webgl_rendering_context_class_id, "WebGLRenderingContext", "WebGLRenderingContext", false);
    initWebGLClass(ctx, rt, global_obj, &g_webgl2_rendering_context_class_id, "WebGL2RenderingContext", "WebGL2RenderingContext", true);
    webidlDefineMethod(ctx, global_obj, "__capsurf_createWebGLRenderingContext", qjs_create_webgl_context_factory, 3);
}

@c fn qjs_register_html_classes_batch2(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    registerHtmlClassesBatch2Impl(ctx, rt, g);
    return jsUndefined();
}

pub fn registerHtmlClassesBatch2(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_register_html_classes_batch2", qjs_register_html_classes_batch2, 0);
}
